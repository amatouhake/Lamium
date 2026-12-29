#include "server/SharedMap.h"
#include <fstream>
#include <string>
void check(bool, char const*);
namespace {
using namespace lamium;
using namespace std::chrono_literals;
using common::MapAsk;
using common::MapRegionAt;
using common::MapReply;
using common::MapRequest;
using common::MapStatus;
using server::MapRegion;
using server::SharedMap;
MapRegion::Author const alex{"id-a", "Alex"}, sam{"id-s", "Sam"};
constexpr MapRegionAt home{0, MapRegionAt::noBand, -1, 2}, cave{0, -4, -1, 2}, nether{1, 3, 0, 0};
struct World {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "lamium-shared-map-test";
    SharedMap::Time now{1'800'000'000'000, SharedMap::Clock::time_point{1h}};
    World() { std::filesystem::remove_all(folder); }
    ~World() { std::filesystem::remove_all(folder); }
    void pass(std::chrono::milliseconds time) {
        now.unixMilliseconds += time.count();
        now.steady += time;
    }
    std::size_t files() const {
        std::size_t count = 0;
        if (std::filesystem::exists(folder))
            for (auto const& entry : std::filesystem::recursive_directory_iterator(folder)) count += entry.path().extension() == ".lsm";
        return count;
    }
};
MapRequest put(MapRegionAt at, std::vector<common::MapChunk> chunks) { return {1, MapAsk::Put, at, 0, std::move(chunks)}; }
MapRequest ask(MapAsk what, MapRegionAt at = {}, std::uint64_t after = 0) { return {1, what, at, after, {}}; }
std::vector<std::string> bodies(MapReply const& reply) {
    std::vector<std::string> out;
    for (auto const& chunk : reply.chunks) out.push_back(chunk.bytes);
    return out;
}

void wire() {
    auto const request = put(cave, {{3, 60, 6, "abc"}, {255, common::unknownAge, 0, std::string(common::maxMapChunk, '\x80')}});
    check(common::decodeMapRequest(common::encode(request)) == request, "map chunks survive the wire, the largest too");
    for (auto const what : {MapAsk::List, MapAsk::Get, MapAsk::TakeBack}) {
        auto const other = ask(what, what == MapAsk::Get ? nether : MapRegionAt{}, 77);
        check(common::decodeMapRequest(common::encode(other)) == other, "each question survives the wire");
    }
    auto const refused = [](MapRequest const& bad) { return !common::decodeMapRequest(common::encode(bad)); };
    check(refused(put(home, {})) && refused(put(home, {{1, 0, 0, ""}})) && refused(put(home, {{2, 0, 0, "a"}, {2, 0, 0, "b"}}))
              && refused(put({0, 200, 0, 0}, {{1, 0, 0, "a"}})) && refused(put({0, 0, 200'000, 0}, {{1, 0, 0, "a"}}))
              && refused(put({-1, 0, 0, 0}, {{1, 0, 0, "a"}})),
          "no chunk, an empty one, one twice and a region outside the world are refused");
    MapReply list{0, MapAsk::List, MapStatus::Done, true, {}, {}, 0, {}, {}};
    for (int i = 0; i < static_cast<int>(common::mapRegionsPerMessage); ++i) list.regions.push_back({{0, 1, i, -i}, 10u + static_cast<unsigned>(i)});
    auto const bytes = common::encode(list);
    check(bytes.size() <= common::maxMessage && common::decodeMapReply(bytes) == list, "a full list fits one message");
    list.regions.clear();
    check(!common::decodeMapReply(common::encode(list)), "more after nothing would ask on for ever");
    MapReply got{4, MapAsk::Get, MapStatus::Done, false, {}, home, 9, {"Alex"}, {{7, 8, 60, 6, 0, "abc"}, {1, 9, common::unknownAge, 0, 0, ""}}};
    check(common::decodeMapReply(common::encode(got)) == got, "a region's chunks survive the wire, one taken back too");
    got.chunks[0].by = 1;
    check(!common::decodeMapReply(common::encode(got)), "one by nobody named is refused");
}
void newest() {
    World w;
    SharedMap map;
    check(map.answer(alex, put(home, {{1, 0, 6, "a"}}), true, w.now).status == MapStatus::Refused, "no world, no map");
    map.open(w.folder);
    check(map.answer(alex, put(home, {{1, 0, 6, "a"}}), false, w.now).status == MapStatus::Refused && map.regions() == 0, "who may not share does not");
    map.answer(alex, put(home, {{1, 100, 6, "alex"}, {2, common::unknownAge, 0, "old"}}), true, w.now);
    map.answer(sam, put(home, {{1, 200, 6, "older"}, {2, 50, 0, "sam"}}), true, w.now);
    auto got = map.answer(sam, ask(MapAsk::Get, home), true, w.now);
    check(bodies(got) == std::vector<std::string>{"alex", "sam"} && got.names == std::vector<std::string>{"Alex", "Sam"} && got.chunks[0].age == 100,
          "the newer record of a chunk stands, one of unknown age gives way");
    map.answer(sam, put(home, {{1, 9999, 7, "new colors"}}), true, w.now);
    map.answer(alex, put(home, {{1, 0, 6, "old colors"}}), true, w.now);
    auto const later = map.answer(sam, ask(MapAsk::Get, home, got.latest), true, w.now);
    check(bodies(later) == std::vector<std::string>{"new colors"}, "a newer way to record wins over a later time, and only what changed is sent");
    auto const latest = map.latest();
    w.pass(2500ms);
    map.answer(sam, put(home, {{1, 10002, 7, "new colors"}, {2, 52, 0, "sam"}}), true, w.now);
    check(map.latest() == latest, "the same sent once more changes nothing");
    check(map.answer(sam, ask(MapAsk::Get, nether), true, w.now).latest == 0, "nothing shared, nothing sent");
}
void pages() {
    World w;
    SharedMap map;
    map.open(w.folder);
    std::vector<common::MapChunk> chunks;
    for (int i = 0; i < 256; ++i) chunks.push_back({static_cast<std::uint8_t>(i), 5, 6, std::string(500, static_cast<char>('a' + i % 20))});
    for (int part = 0; part < 256; part += 32) map.answer(alex, put(home, {chunks.begin() + part, chunks.begin() + part + 32}), true, w.now);
    std::size_t count = 0, messages = 0;
    bool fits = true;
    for (std::uint64_t after = 0;;) {
        auto const page = map.answer(sam, ask(MapAsk::Get, home, after), true, w.now);
        auto const bytes = common::encode(page);
        fits = fits && bytes.size() <= common::maxMessage && common::decodeMapReply(bytes) == page;
        count += page.chunks.size();
        ++messages;
        if (!page.more) break;
        after = page.chunks.back().change;
    }
    check(fits && count == 256 && messages == 5, "a full region goes in messages that fit, each chunk once");
    std::uint64_t const before = map.latest();
    for (int i = 0; i < 1100; ++i) {
        map.answer(alex, put({2, MapRegionAt::noBand, i, 0}, {{1, 5, 6, "x"}}), true, w.now);
        w.pass(6s);
        while (map.work(w.now)) {}
    }
    auto const first = map.news(0), rest = map.news(first.regions.back().latest);
    check(first.more && !rest.more && first.regions.size() + rest.regions.size() == 1101 && first.regions[0].region == home, "the list goes in parts, by change");
    check(map.news(before).regions.size() == 1000 && map.news(map.latest()).regions.empty(), "news are what came after");
}
void files() {
    World w;
    std::uint64_t latest = 0;
    {
        SharedMap map;
        map.open(w.folder);
        map.answer(alex, put(home, {{1, 10, 6, "a"}}), true, w.now);
        check(!map.work(w.now) && w.files() == 0, "an explorer's region is not written at every chunk");
        w.pass(6s);
        check(map.work(w.now) && !map.work(w.now) && w.files() == 1, "but once after a while");
        map.answer(sam, put(cave, {{2, 10, 6, "c"}}), true, w.now);
        map.answer(sam, put(home, {{2, 10, 6, "b"}}), true, w.now);
        map.saveAll(w.now);
        check(w.files() == 2 && !map.work(w.now), "leaving writes the rest");
        latest = map.latest();
    }
    auto const damagedOne = w.folder / "1y3" / "0.0.lsm";
    std::filesystem::create_directories(damagedOne.parent_path());
    std::ofstream(damagedOne) << "not a region";
    std::ofstream(w.folder / "notes.txt") << "mine";
    SharedMap map;
    map.open(w.folder);
    check(map.regions() == 2 && map.latest() == latest && map.bytes() == 2 * SharedMap::leastFile, "the regions are there again when the world is");
    check(map.takeDamaged() == 1 && !std::filesystem::exists(damagedOne) && std::filesystem::exists(w.folder / "notes.txt"),
          "a damaged file is put aside, a file of another kind left alone");
    w.pass(60s);
    auto const got = map.answer(alex, ask(MapAsk::Get, home), true, w.now);
    check(bodies(got) == std::vector<std::string>{"a", "b"} && got.chunks[0].age == 76 && got.names[1] == "Sam", "with whose they are and how old");
    map.answer(alex, put(nether, {{1, 10, 6, "n"}}), true, w.now);
    check(map.latest() > latest, "changes are counted on from there");
    // Cut off in the middle, its head whole.
    map.saveAll(w.now);
    map.close();
    std::filesystem::resize_file(w.folder / "0y-4" / "-1.2.lsm", 20);
    map.open(w.folder);
    check(map.answer(alex, ask(MapAsk::Get, cave), true, w.now).chunks.empty() && map.takeDamaged() == 1 && map.regions() == 2, "one damaged further in is put aside when it is read");
}
void takingBack() {
    World w;
    SharedMap map;
    map.open(w.folder);
    map.answer(alex, put(home, {{1, 10, 6, "a"}, {2, 10, 6, "b"}}), true, w.now);
    map.answer(sam, put(home, {{3, 10, 6, "c"}}), true, w.now);
    map.answer(alex, put(cave, {{1, 10, 6, "d"}}), true, w.now);
    auto const seen = map.answer(sam, ask(MapAsk::Get, home), true, w.now).latest;
    check(map.answer(alex, ask(MapAsk::TakeBack, {}, 1), false, w.now).status == MapStatus::Working, "taking back is allowed to who may no longer share");
    map.answer(alex, put(nether, {{1, 10, 6, "later"}}), true, w.now);
    while (map.work(w.now)) {}
    check(bodies(map.answer(sam, ask(MapAsk::Get, home), true, w.now)) == std::vector<std::string>{"c"}
              && map.answer(sam, ask(MapAsk::Get, cave), true, w.now).chunks.empty(),
          "what a player takes back goes everywhere, the others' stays");
    check(bodies(map.answer(sam, ask(MapAsk::Get, home, seen), true, w.now)) == std::vector<std::string>{"", ""}, "who had it is told that it is gone");
    check(bodies(map.answer(sam, ask(MapAsk::Get, nether), true, w.now)) == std::vector<std::string>{"later"}, "what is shared after that stays");
    check(map.answer(alex, ask(MapAsk::TakeBack, {}, 1), true, w.now).status == MapStatus::Done && !map.work(w.now), "also when the same is asked once more");
    check(map.answer(alex, ask(MapAsk::TakeBack, {}, 2), true, w.now).status == MapStatus::Working, "and can be taken back in turn");
    while (map.work(w.now)) {}
    check(map.answer(alex, ask(MapAsk::TakeBack, {}, 2), true, w.now).status == MapStatus::Done, "asked again once done, it says so");
    map.saveAll(w.now);
    std::ifstream in(w.folder / "0" / "-1.2.lsm", std::ios::binary);
    std::string const bytes{std::istreambuf_iterator<char>(in), {}};
    in.close();
    check(bytes.find("Sam") != std::string::npos && bytes.find("Alex") == std::string::npos && bytes.find("id-a") == std::string::npos, "the file names the player no more");
    map.close();
    map.open(w.folder);
    check(map.regions() == 1 && w.files() == 1, "regions with nothing left go when the world opens again");
    check(map.answer(sam, put(home, {{1, 5000, 1, "back"}}), true, w.now).status == MapStatus::Done
              && map.answer(sam, ask(MapAsk::Get, home), true, w.now).chunks.size() == 2,
          "an older record may fill the place again");
}
void takingBackSafely() {
    auto const wish = [](std::uint64_t number) { return ask(MapAsk::TakeBack, {}, number); };
    World w;
    {
        SharedMap map;
        map.open(w.folder);
        for (int i = 0; i < 3; ++i) map.answer(alex, put({0, MapRegionAt::noBand, i, 0}, {{1, 10, 6, "a"}}), true, w.now);
        map.answer(sam, put(home, {{1, 10, 6, "s"}}), true, w.now);
        map.saveAll(w.now);
        // Somebody else's newer record replaces one that is still in the file.
        map.answer(sam, put({0, MapRegionAt::noBand, 0, 0}, {{1, 1, 6, "newer"}}), true, w.now);
        map.answer(alex, wish(1), true, w.now);
        int steps = 0;
        while (map.answer(alex, wish(1), true, w.now).status == MapStatus::Working && ++steps < 50) map.work(w.now);
        check(steps > 3 && steps < 50, "taking back comes to its end");
        map.close(); // As in a crash: nothing more is written.
    }
    {
        SharedMap map;
        map.open(w.folder);
        bool gone = true;
        for (int i = 0; i < 3; ++i)
            for (auto const& chunk : map.answer(sam, ask(MapAsk::Get, {0, MapRegionAt::noBand, i, 0}), true, w.now).chunks) gone = gone && chunk.bytes != "a";
        check(gone, "once it is said to be done, a crash does not bring the land back");
        // Another device shares, and takes back, while the first one's wish is under way.
        map.answer(alex, put(cave, {{1, 10, 6, "one"}}), true, w.now);
        map.answer(alex, wish(2), true, w.now);
        map.answer(alex, put(nether, {{1, 10, 6, "two"}}), true, w.now);
        check(map.answer(alex, wish(3), true, w.now).status == MapStatus::Working, "a new wish is no old one");
        while (map.work(w.now)) {}
        check(map.answer(alex, wish(2), true, w.now).status == MapStatus::Done && map.answer(alex, wish(3), true, w.now).status == MapStatus::Done
                  && map.answer(sam, ask(MapAsk::Get, nether), true, w.now).chunks.empty(),
              "both end, and what was shared before the second goes too");
    }
    // A file that cannot be read.
    World other;
    SharedMap map;
    map.open(other.folder);
    map.answer(alex, put(home, {{1, 10, 6, "a"}}), true, other.now);
    map.answer(sam, put(cave, {{1, 10, 6, "s"}}), true, other.now);
    map.saveAll(other.now);
    map.close();
    map.open(other.folder);
    auto const file = other.folder / "0" / "-1.2.lsm";
    auto const aside = other.folder / "kept";
    std::filesystem::rename(file, aside);
    std::filesystem::create_directory(file);
    map.answer(alex, wish(4), true, other.now);
    map.answer(sam, wish(5), true, other.now);
    map.answer(sam, put(nether, {{1, 10, 6, "n"}}), true, other.now);
    int failures = 0;
    auto const pass = [&](int seconds) {
        for (int i = 0; i < seconds; ++i) {
            other.pass(1s);
            try { while (map.work(other.now)) {} } catch (std::exception const&) { ++failures; }
        }
    };
    pass(60);
    check(failures >= 2 && failures <= 8 && std::filesystem::exists(other.folder / "1y3" / "0.0.lsm"), "a file that cannot be read does not hold up the saving");
    check(map.answer(alex, wish(4), true, other.now).status == MapStatus::Working && map.answer(sam, ask(MapAsk::Get, cave), true, other.now).chunks.empty(),
          "nor what another player takes back, and is itself not said to be done");
    std::filesystem::remove(file);
    std::filesystem::rename(aside, file);
    pass(30);
    check(map.answer(alex, wish(4), true, other.now).status == MapStatus::Done && map.answer(sam, wish(5), true, other.now).status == MapStatus::Done,
          "until it can be read again");
}
void bounds() {
    World w;
    SharedMap map(3 * SharedMap::leastFile);
    map.open(w.folder);
    for (int i = 0; i < 3; ++i) map.answer(alex, put({0, MapRegionAt::noBand, i, 0}, {{1, 10, 6, "a"}}), true, w.now);
    check(map.answer(alex, put(cave, {{1, 10, 6, "a"}}), true, w.now).status == MapStatus::Full && map.regions() == 3, "past the limit nothing more is kept");
    check(map.answer(alex, put({0, MapRegionAt::noBand, 0, 0}, {{2, 10, 6, "b"}}), true, w.now).status == MapStatus::Done
              && map.answer(alex, put({0, MapRegionAt::noBand, 0, 0}, {{2, 1, 6, std::string(5000, 'b')}}), true, w.now).status == MapStatus::Full,
          "what takes no more room is still taken");
    map.close();
    World other;
    SharedMap busy;
    busy.open(other.folder);
    int taken = 0;
    for (int i = 0; i < 200; ++i) taken += busy.answer(alex, put({0, MapRegionAt::noBand, i, 0}, {{1, 10, 6, "a"}}), true, other.now).status == MapStatus::Done;
    check(taken == static_cast<int>(SharedMap::mostUnsaved), "a sender waits for the disk");
    check(busy.work(other.now) && busy.answer(alex, put({0, MapRegionAt::noBand, 199, 0}, {{1, 10, 6, "a"}}), true, other.now).status == MapStatus::Done,
          "and goes on once a region is written");
}
void unwritable() {
    World w;
    SharedMap map;
    map.open(w.folder);
    map.answer(alex, put(home, {{1, 10, 6, "a"}}), true, w.now);
    map.answer(alex, put(cave, {{1, 10, 6, "b"}}), true, w.now);
    std::filesystem::create_directories(w.folder);
    std::ofstream(w.folder / "0") << "in the way"; // Where the surface's folder has to be
    bool threw = false;
    try { map.saveAll(w.now); } catch (std::exception const&) { threw = true; }
    check(threw && std::filesystem::exists(w.folder / "0y-4" / "-1.2.lsm"), "one that cannot be written does not hold the others");
    std::filesystem::remove(w.folder / "0");
    map.saveAll(w.now);
    check(w.files() == 2, "it is tried again");
}
}
void sharedMapTests() {
    wire();
    newest();
    pages();
    files();
    takingBack();
    takingBackSafely();
    bounds();
    unwritable();
}
