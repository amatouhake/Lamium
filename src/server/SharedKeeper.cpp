#include "server/SharedKeeper.h"
#include "common/AtomicFile.h"
#include "common/Packets.h"
#include "server/SharedBook.h"
#include "server/SharedFiles.h"
#include "server/WorldFolder.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/server/ServerStoppingEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "mc/legacy/ActorUniqueID.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"
#include <chrono>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <unordered_set>

namespace lamium::server::shared {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto editsWait = std::chrono::seconds(2);

auto& logger() { return ll::mod::NativeMod::current()->getLogger(); }
std::int64_t unixNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
SharedFiles files;
template <class Thing>
bool standsForSomething(Thing const&) { return true; }
bool standsForSomething(common::SharedSchematic const& s) { return files.sizeOf(s.file) == s.bytes; }
template <class Thing>
class Keeper {
    using Reply = common::SharedReply<Thing>;
    std::string_view name; // The file's, and the word for them in the log
    std::mutex lock; // stop() comes from another thread in a client's own world.
    SharedBook<Thing> book;
    std::filesystem::path file;
    bool loaded = false, unsaved = false;
    int saveProblems = 0;
    Clock::time_point savedAt{};
    std::unordered_set<std::int64_t> listening; // Players whose client asked for the list

    // The caller holds the lock, here and in the next two. What could not be saved is tried again.
    void save() {
        if (!loaded || !unsaved) return;
        savedAt = Clock::now();
        try {
            writeFileReplacing(file, book.encode(), (std::string("the shared ") + std::string(name)).c_str());
            unsaved = false;
        } catch (std::exception const& error) {
            if (saveProblems++ < 20) logger().warn("The shared {} could not be saved: {}", name, error.what());
        }
    }
    void forget() {
        save();
        book = {};
        file.clear();
        listening.clear();
        loaded = unsaved = false;
    }
    // Adds what is over to the news.
    void takeOver(std::int64_t now, Reply& news) {
        for (auto const id : book.prune(now)) {
            unsaved = true;
            // The rest is told by the list, asked for on the next visit.
            if (news.entries.size() + common::maxSharedOps < common::entriesPerMessage<Thing>) news.entries.push_back(book.entry(id, now));
        }
    }
    static void send(Player& player, Reply const& reply) {
        typename common::SharedPackets<Thing>::Reply packet{common::encode(reply)};
        if (packet.canSendTo(player)) packet.sendTo(player);
    }
    // Tells everyone who asked for the list. Without the lock: in single player the client may act on it at once.
    void tell(Level& level, Reply const& news, std::unordered_set<std::int64_t> const& told, Sees const& maySee) {
        if (news.entries.empty()) return;
        std::unordered_set<std::int64_t> here;
        level.forEachPlayer([&](Player& other) {
            auto const id = other.getOrCreateUniqueID().rawID;
            if (!told.contains(id)) return true;
            here.insert(id);
            if (maySee(other)) send(other, news);
            return true;
        });
        // Players who left are forgotten; one who has just asked is not among `told`.
        std::scoped_lock guard(lock);
        std::erase_if(listening, [&](std::int64_t id) { return told.contains(id) && !here.contains(id); });
    }
public:
    explicit Keeper(std::string_view name) : name(name) {}
    void saveNow() {
        std::scoped_lock guard(lock);
        save();
    }
    void leave() {
        std::scoped_lock guard(lock);
        forget();
    }
    void load(std::filesystem::path const& folder) {
        std::scoped_lock guard(lock);
        forget();
        try {
            if (folder.empty()) throw std::runtime_error("the world's folder was not found");
            file = folder / "shared" / (std::string(name) + ".json");
            if (std::filesystem::exists(file)) {
                std::ifstream in(file, std::ios::binary);
                if (!in) throw std::runtime_error("the file could not be opened");
                std::string const text{std::istreambuf_iterator<char>(in), {}};
                if (in.bad()) throw std::runtime_error("the file could not be read to its end");
                book = SharedBook<Thing>::decode(text);
                unsaved = !book.prune(unixNow()).empty();
            }
            loaded = true;
            logger().info("Shared {}: {} here, {} deleted lately", name, book.here(), book.all().size() - book.here());
        } catch (std::exception const& error) {
            // Left as it is, never written over: its owner may mend it.
            logger().error("The shared {} are not offered here: {}", name, error.what());
            book = {};
            file.clear();
        }
    }
    bool ready() {
        std::scoped_lock guard(lock);
        return loaded;
    }
    // Calls `each` with every one kept, the deleted ones too; false when nothing is loaded.
    template <class Each>
    bool forAll(Each each) {
        std::scoped_lock guard(lock);
        if (!loaded) return false;
        for (auto const& [id, at] : book.all()) each(at.thing);
        return true;
    }
    void tick(Level& level, Sees const& maySee) {
        Reply news;
        std::unordered_set<std::int64_t> told;
        {
            std::scoped_lock guard(lock);
            if (!loaded) return;
            takeOver(unixNow(), news);
            if (unsaved && Clock::now() - savedAt >= editsWait) save();
            if (!news.entries.empty()) told = listening;
        }
        tell(level, news, told, maySee);
    }
    void answer(Player& player, common::SharedRequest<Thing> const& request, Rights rights, Sees const& maySee) {
        Reply reply, news;
        reply.request = request.id;
        std::unordered_set<std::int64_t> told;
        {
            std::scoped_lock guard(lock);
            if (!loaded) return;
            auto const now = unixNow();
            takeOver(now, news);
            if (request.ops.empty()) {
                listening.insert(player.getOrCreateUniqueID().rawID);
                reply.entries = book.page(request.after, now, reply.more);
            } else {
                auto const by = common::plainPart(player.getRealName(), common::maxPlayerName);
                bool atOnce = false;
                for (auto const& op : request.ops) {
                    bool const may = rights.change && (op.act != common::SharedAct::Forget || rights.forget);
                    using Result = typename SharedBook<Thing>::Result;
                    auto const result = !may ? Result{common::SharedOutcome::NotAllowed}
                        : op.act == common::SharedAct::Add && !book.all().contains(op.id) && !standsForSomething(op.thing) ? Result{common::SharedOutcome::NoFile}
                        : book.apply(op, by, now);
                    reply.outcomes.push_back(result.outcome);
                    if (result.changed) {
                        news.entries.push_back(book.entry(op.id, now));
                        unsaved = true;
                        atOnce = atOnce || op.act != common::SharedAct::Edit;
                    } else reply.entries.push_back(book.entry(op.id, now)); // What stands instead, for this client alone
                }
                if (unsaved && (atOnce || Clock::now() - savedAt >= editsWait)) save();
            }
            told = listening;
        }
        tell(player.getLevel(), news, told, maySee);
        send(player, reply);
    }
};
Keeper<common::SharedWaypoint> waypoints{"waypoints"};
Keeper<common::SharedShape> shapes{"shapes"};
Keeper<common::SharedSchematic> schematics{"schematics"};
auto& keeper(common::Kind<common::SharedWaypoint>) { return waypoints; }
auto& keeper(common::Kind<common::SharedShape>) { return shapes; }
auto& keeper(common::Kind<common::SharedSchematic>) { return schematics; }
template <class Do>
void forEach(Do action) {
    action(waypoints);
    action(shapes);
    action(schematics);
}
ll::event::ListenerPtr stopping;
}
void start() {
    if (stopping) return;
    stopping = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerStoppingEvent>(
        [](auto&) { forEach([](auto& kind) { kind.saveNow(); }); });
}
void stop() {
    if (stopping) ll::event::EventBus::getInstance().removeListener(stopping);
    stopping.reset();
    newWorld();
}
void newWorld() {
    forEach([](auto& kind) { kind.leave(); });
    files.close();
}
void load(Level& level) {
    std::filesystem::path folder;
    try { folder = lamiumFolder(level); } catch (std::exception const& error) { logger().error("The world's folder: {}", error.what()); }
    forEach([&](auto& kind) { kind.load(folder); });
    files.close();
    if (!schematics.ready()) return;
    try { files.open(folder / "shared" / "schematics", Clock::now()); }
    catch (std::exception const& error) { logger().error("The shared schematics' files could not be listed: {}", error.what()); }
}
common::FileReply file(Player& player, common::FileRequest const& request) {
    try { return files.answer(player.getOrCreateUniqueID().rawID, request, Clock::now()); }
    catch (std::exception const& error) {
        logger().warn("A shared schematic's file: {}", error.what());
        return {request.ask, common::FileStatus::Refused, request.name, 0, 0, {}};
    }
}
void sweepFiles() {
    std::set<std::string> used;
    if (!schematics.forAll([&](common::SharedSchematic const& s) { used.insert(s.file); })) return;
    if (int const gone = files.sweep(used, Clock::now())) logger().info("Shared schematics: {} files no placement stands for deleted", gone);
}
template <class Thing>
bool ready() { return keeper(common::Kind<Thing>{}).ready(); }
template <class Thing>
void tick(Level& level, Sees const& maySee) { keeper(common::Kind<Thing>{}).tick(level, maySee); }
template <class Thing>
void answer(Player& player, common::SharedRequest<Thing> const& request, Rights rights, Sees const& maySee) {
    keeper(common::Kind<Thing>{}).answer(player, request, rights, maySee);
}
template bool ready<common::SharedWaypoint>();
template bool ready<common::SharedShape>();
template bool ready<common::SharedSchematic>();
template void tick<common::SharedWaypoint>(Level&, Sees const&);
template void tick<common::SharedShape>(Level&, Sees const&);
template void tick<common::SharedSchematic>(Level&, Sees const&);
template void answer<common::SharedWaypoint>(Player&, common::SharedRequest<common::SharedWaypoint> const&, Rights, Sees const&);
template void answer<common::SharedShape>(Player&, common::SharedRequest<common::SharedShape> const&, Rights, Sees const&);
template void answer<common::SharedSchematic>(Player&, common::SharedRequest<common::SharedSchematic> const&, Rights, Sees const&);
}
