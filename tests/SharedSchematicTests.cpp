#include "common/ContentName.h"
#include "features/schematic/SharedPlacements.h"
#include "features/sharing/FileQueue.h"
#include "features/sharing/SharedList.h"
#include "server/SharedBook.h"
#include "server/SharedFiles.h"
#include <string>
void check(bool, char const*);
namespace {
using namespace lamium;
using namespace std::chrono_literals;
using common::FileAsk;
using common::FileStatus;
using common::SharedSchematic;
using schematic::PlacementSet;
using schematic::SavedPlacement;
using Act = common::SharedAct;
using Request = common::SharedRequest<SharedSchematic>;
using Reply = common::SharedReply<SharedSchematic>;
using Clock = std::chrono::steady_clock;
constexpr std::uint64_t id(std::uint64_t n) { return common::sharedIdBit | n; }
SharedSchematic hall(int x = 10) {
    SharedSchematic s;
    s.name = "Hall";
    s.file = std::string(32, '\x9c');
    s.fileName = "storage_hall";
    s.bytes = 31500;
    s.dimension = 1;
    s.x = x; s.y = -60; s.z = -7;
    s.rotation = 3;
    s.mirror = 2;
    s.sizeX = 9; s.sizeY = 5; s.sizeZ = 30;
    return s;
}
std::string sample(std::size_t size, std::uint32_t seed = 7) {
    std::string bytes(size, '\0');
    for (auto& byte : bytes) byte = static_cast<char>((seed = seed * 1664525u + 1013904223u) >> 24);
    return bytes;
}

void wire() {
    Request const request{3, 0, {{Act::Add, id(1), hall()}}};
    check(common::decodeSharedRequest<SharedSchematic>(common::encode(request)) == request, "a shared placement survives the wire");
    auto const bad = [](auto change) {
        auto s = hall();
        change(s);
        return !common::sound(s) && !common::decodeSharedRequest<SharedSchematic>(common::encode(Request{1, 0, {{Act::Add, id(1), s}}}));
    };
    check(bad([](auto& s) { s.file = "short"; }) && bad([](auto& s) { s.bytes = 0; }) && bad([](auto& s) { s.bytes = common::maxFile + 1; })
              && bad([](auto& s) { s.rotation = 4; }) && bad([](auto& s) { s.mirror = 3; }) && bad([](auto& s) { s.sizeY = 0; })
              && bad([](auto& s) { s.x = 40'000'000; }) && bad([](auto& s) { s.name = " "; }),
          "one with a value out of its range is refused");
    check(bad([](auto& s) { s.fileName = "..\\x"; }) && bad([](auto& s) { s.fileName = "a/b"; }) && bad([](auto& s) { s.fileName = "NUL"; })
              && bad([](auto& s) { s.fileName = "a."; }) && bad([](auto& s) { s.fileName = ""; }),
          "a file name that is a path or that Windows keeps for itself is refused");
    check(common::fittedFileName("a:b?") == "a_b_" && common::fittedFileName("con") == "schematic" && common::fittedFileName("...") == "schematic"
              && common::plainFileName(common::fittedFileName(std::string(300, 'x'))),
          "any own file's name is made one that can be shared");
    check(common::nameFromHex(common::hexName(hall().file)) == hall().file && !common::nameFromHex("12") && !common::nameFromHex(std::string(64, 'G')),
          "a content name goes to text and back");
    Reply full;
    auto longest = hall();
    longest.name = std::string(common::maxSchematicName, 'n');
    longest.fileName = std::string(common::maxSchematicFileName, 'f');
    for (std::size_t i = 0; i < common::entriesPerMessage<SharedSchematic>; ++i)
        full.entries.push_back({id(i), common::SharedState::Here, longest, std::string(common::maxPlayerName, 'p'), 0});
    full.outcomes.assign(common::maxSharedOps, common::SharedOutcome::NoFile);
    auto const bytes = common::encode(full);
    check(bytes.size() <= common::maxMessage && common::decodeSharedReply<SharedSchematic>(bytes) == full, "the longest entries fit one message");
}
void book() {
    server::SchematicBook book;
    book.apply({Act::Add, id(1), hall()}, "Alex", 1000);
    auto moved = hall(99);
    moved.file = std::string(32, 'x');
    moved.bytes = 5;
    moved.sizeX = 1;
    book.apply({Act::Edit, id(1), moved}, "Sam", 1001);
    check(book.all().at(id(1)).thing == hall(99) && book.all().at(id(1)).by == "Sam", "a change moves a placement and never what it stands for");
    book.apply({Act::Add, id(2), hall(5)}, "Alex", 1000);
    book.apply({Act::Delete, id(2), {}}, "Sam", 1002);
    check(server::SchematicBook::decode(book.encode()) == book, "its file keeps them, and what was deleted");
}
void files() {
    auto const folder = std::filesystem::temp_directory_path() / "lamium-shared-files-test";
    std::filesystem::remove_all(folder);
    Clock::time_point now{1h};
    auto const bytes = sample(common::filePart * 2 + 100);
    auto const name = *common::contentName(bytes);
    auto const part = [&](std::uint32_t offset) {
        return common::FileRequest{FileAsk::Put, name, static_cast<std::uint32_t>(bytes.size()), offset, bytes.substr(offset, common::filePart)};
    };
    constexpr auto step = static_cast<std::uint32_t>(common::filePart);
    {
        server::SharedFiles files;
        check(files.answer(1, part(0), now).status == FileStatus::Refused, "no world, no files");
        files.open(folder, now);
        check(files.answer(1, part(0), now).offset == step && files.answer(1, part(2 * step), now).offset == step, "a part out of order waits for the one before it");
        check(files.sizeOf(name) == 0 && files.answer(1, part(step), now).status == FileStatus::More, "a file halfway is not there");
        check(files.answer(1, part(2 * step), now).status == FileStatus::Whole && files.sizeOf(name) == bytes.size(), "with its last part it is");
        check(files.answer(2, part(0), now).status == FileStatus::Whole, "the same file is not taken twice");
        auto wrong = common::FileRequest{FileAsk::Put, std::string(32, 'w'), 10, 0, sample(10)};
        check(files.answer(1, wrong, now).status == FileStatus::Refused && files.sizeOf(wrong.name) == 0, "one that is not what it is called is refused");
        auto const got = files.answer(2, {FileAsk::Get, name, 0, step, {}}, now);
        check(got.status == FileStatus::Part && got.total == bytes.size() && got.bytes == bytes.substr(step, common::filePart), "a receiver gets any part");
        check(files.answer(2, {FileAsk::Get, name, 0, static_cast<std::uint32_t>(bytes.size()), {}}, now).status == FileStatus::Refused, "but none past the end");
    }
    server::SharedFiles files;
    files.open(folder, now);
    check(files.sizeOf(name) == bytes.size(), "it is there again when the world is");
    check(files.sweep({}, now + 1min) == 0 && files.sweep({name}, now + 1h) == 0 && files.sweep({}, now + 1h) == 1 && files.sizeOf(name) == 0,
          "one nothing stands for goes after a while");
    files.close();
    std::filesystem::remove_all(folder);
    // A world's folder as deep as Windows allows for a folder, and past it.
    for (std::size_t const depth : {225, 330}) {
        auto deep = std::filesystem::absolute(folder).native();
        while (deep.size() < depth) deep += L"\\" + std::wstring(std::min<std::size_t>(60, depth - deep.size()), L'w');
        files.open(deep, now);
        for (std::uint32_t offset = 0; offset < bytes.size(); offset += step) files.answer(1, part(offset), now);
        auto const got = files.answer(2, {FileAsk::Get, name, 0, 0, {}}, now);
        files.close();
        files.open(deep, now);
        check(got.status == FileStatus::Part && files.sizeOf(name) == bytes.size() && files.sweep({}, now + 1h) == 1, "a world deep in the folders keeps files too");
        files.close();
        std::filesystem::remove_all(L"\\\\?\\" + std::filesystem::absolute(folder).native());
    }
}
void queue() {
    using sharing::FileQueue;
    auto const folder = std::filesystem::temp_directory_path() / "lamium-file-queue-test";
    std::filesystem::remove_all(folder);
    Clock::time_point now{1h};
    server::SharedFiles server;
    server.open(folder, now);
    auto const mine = sample(common::filePart * 9 + 5), theirs = sample(300, 9);
    auto const mineName = *common::contentName(mine), theirsName = *common::contentName(theirs);
    server.answer(9, {FileAsk::Put, theirsName, 300, 0, theirs}, now);
    FileQueue queue;
    std::vector<FileQueue::Ended> ended;
    int asked = 0;
    auto const run = [&](FileQueue& queue, int lose) {
        for (int i = 0; i < 4000; ++i) {
            now += 10ms;
            if (auto const request = queue.next(now))
                if (++asked; !lose || asked % lose) queue.accept(server.answer(1, *request, now), now);
            for (auto& one : queue.takeEnded()) ended.push_back(std::move(one));
        }
    };
    queue.get(theirsName, 300);
    queue.get(theirsName, 300);
    queue.put(mineName, mine);
    run(queue, 0);
    check(ended.size() == 2 && ended[0].ask == FileAsk::Put && ended[0].end == FileQueue::End::Done && server.sizeOf(mineName) == mine.size(),
          "what the player shares goes first, whole");
    check(ended.size() == 2 && ended[1].name == theirsName && ended[1].bytes == theirs, "then what others share arrives, asked for once");
    ended.clear();
    queue.get(mineName, static_cast<std::uint32_t>(mine.size()));
    run(queue, 5);
    check(ended.size() == 1 && ended[0].bytes == mine, "with messages lost it still arrives whole");
    ended.clear();
    queue.get(std::string(32, 'q'), 10);
    run(queue, 0);
    check(ended.size() == 1 && ended[0].end == FileQueue::End::Refused, "one the server does not have ends");
    ended.clear();
    queue.get(theirsName, 300);
    run(queue, 1);
    check(ended.size() == 1 && ended[0].end == FileQueue::End::Lost, "with no answers it ends");
    queue.get(theirsName, 300);
    queue.keepGets([](std::string const&) { return false; });
    check(!queue.has(FileAsk::Get, theirsName) && !queue.next(now + 1s), "one no longer wanted is not asked for");
    server.close();
    std::filesystem::remove_all(folder);
}
void resting() {
    sharing::SharedList<SharedSchematic> list(500ms);
    Clock::time_point now{1h};
    auto const first = list.next(now);
    Reply reply;
    reply.request = first ? first->id : 0;
    reply.entries.push_back({id(1), common::SharedState::Here, hall(), "Alex", 0});
    list.accept(reply, now);
    for (int i = 0; i < 20; ++i) {
        now += 100ms;
        list.queue({Act::Edit, id(1), hall(11 + i)}, now);
        check(!list.next(now), "a placement on the move is not sent at every step");
    }
    auto const sent = list.next(now + 600ms);
    check(sent && sent->ops.size() == 1 && sent->ops[0].thing.x == 30, "but once, where it came to rest");
}
SavedPlacement own(std::uint64_t n, std::string name) {
    SavedPlacement p;
    p.id = n;
    p.name = std::move(name);
    p.file = "a.mcstructure";
    return p;
}
void merging() {
    PlacementSet mine;
    mine.placements = {own(1, "A"), own(2, "B")};
    mine.selected = 1;
    auto const shared = [] { return std::vector{schematic::placementFrom(id(5), hall(), "Alex"), schematic::placementFrom(id(6), hall(50), "Sam")}; };
    auto const nothing = [](std::uint64_t) { return false; };
    auto set = schematic::merged(mine, shared());
    check(set.placements.size() == 4 && set.selected == 1 && !schematic::isShared(set.placements[1]) && schematic::isShared(set.placements[2]),
          "one's own come first, then the shared ones");
    check(schematic::sharedForm(set.placements[2], *set.placements[2].shared) == hall(), "a shared one goes back to the server as it came");
    check(schematic::sharedFileOf(set.placements[2].file) == hall().file && !schematic::sharedFileOf("a.mcstructure"), "its file is known by its content");

    auto after = set;
    after.placements[2].visible = false;
    after.placements[2].layers.cut = 3;
    auto split = schematic::splitChange(mine, set, after, nothing);
    check(split.ops.empty() && split.own.placements.size() == 2 && split.own.selected == 1, "how one sees a shared one is not sent");
    auto again = schematic::merged(split.own, shared());
    check(!again.placements[2].visible && again.placements[2].layers.cut == 3 && again.placements[3].visible, "but stays with the player");

    after = set;
    after.placements[2].placement.origin.x = 77;
    after.placements[3].name = "Other";
    after.selected = 2;
    split = schematic::splitChange(mine, set, after, nothing);
    check(split.ops.size() == 2 && split.ops[0].act == Act::Edit && split.ops[0].thing.x == 77 && split.ops[1].thing.name == "Other", "a move and a new name are");
    check(split.own.selected == -1 && split.own.selectedShared == id(5) && schematic::merged(split.own, shared()).selected == 2, "a shared one can be the chosen one");
    split = schematic::splitChange(mine, set, after, [](std::uint64_t which) { return which == id(5); });
    check(split.ops.size() == 1 && split.ops[0].id == id(6), "a locked one stays where it is");

    after = set;
    schematic::removePlacements(after, {1, id(6)});
    split = schematic::splitChange(mine, set, after, nothing);
    check(split.ops.size() == 1 && split.ops[0].act == Act::Delete && split.ops[0].id == id(6) && split.own.placements.size() == 1 && split.own.selected == 0
              && split.own.placements[0].id == 2,
          "deleting several asks the server for its own, and the chosen one stays chosen");

    after = set;
    after.placements.push_back(own(0, "New"));
    after.selected = 4;
    split = schematic::splitChange(mine, set, after, nothing);
    check(split.own.placements.size() == 3 && split.own.selected == 2 && split.own.placements[2].name == "New", "a new one is the player's own");
}
void document() {
    PlacementSet mine;
    mine.placements = {own(1, "A")};
    auto const before = schematic::encodePlacements(mine);
    schematic::keepView(mine.sharedViews, id(5), schematic::placementFrom(id(5), hall(), "Alex"));
    check(schematic::encodePlacements(mine) == before, "a shared one seen as it comes is not written down");
    mine.sharedViews[0].entities = false;
    mine.sharedViews[0].layers = {.axis = schematic::LayerAxis::X, .mode = schematic::LayerMode::Only, .cut = 4};
    mine.selectedShared = id(5);
    auto const back = schematic::decodePlacements(schematic::encodePlacements(mine));
    check(back.sharedViews.size() == 1 && back.sharedViews[0].id == id(5) && !back.sharedViews[0].entities && back.sharedViews[0].layers.cut == 4
              && back.selectedShared == id(5) && back.placements.size() == 1,
          "else it is, beside the player's own");
}
}
void sharedSchematicTests() {
    wire();
    book();
    files();
    queue();
    resting();
    merging();
    document();
}
