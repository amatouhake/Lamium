#include "server/Waypoints.h"
#include "common/AtomicFile.h"
#include "common/Packets.h"
#include "server/WaypointBook.h"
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

namespace lamium::server::waypoints {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto editsWait = std::chrono::seconds(2);
std::mutex lock; // stop() comes from another thread in a client's own world.
WaypointBook book;
std::filesystem::path file;
bool loaded = false, unsaved = false;
int saveProblems = 0;
Clock::time_point savedAt{};
std::unordered_set<std::int64_t> listening; // Players whose client asked for the list
ll::event::ListenerPtr stopping;

auto& logger() { return ll::mod::NativeMod::current()->getLogger(); }
std::int64_t unixNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
// The caller holds the lock. What could not be saved is tried again.
void save() {
    if (!loaded || !unsaved) return;
    savedAt = Clock::now();
    try {
        writeFileReplacing(file, book.encode(), "the shared waypoints");
        unsaved = false;
    } catch (std::exception const& error) {
        if (saveProblems++ < 20) logger().warn("The shared waypoints could not be saved: {}", error.what());
    }
}
void forget() {
    save();
    book = {};
    file.clear();
    listening.clear();
    loaded = unsaved = false;
}
void send(Player& player, common::WaypointReply const& reply) {
    common::WaypointReplyPacket packet{common::encode(reply)};
    if (packet.canSendTo(player)) packet.sendTo(player);
}
// Adds what is over to the news. The caller holds the lock.
void takeOver(std::int64_t now, common::WaypointReply& news) {
    for (auto const id : book.prune(now)) {
        unsaved = true;
        // The rest is told by the list, asked for on the next visit.
        if (news.entries.size() + common::maxWaypointOps < common::waypointEntriesPerMessage) news.entries.push_back(book.entry(id, now));
    }
}
// Tells everyone who asked for the list. Without the lock: in single player the client may act on it at once.
void tell(Level& level, common::WaypointReply const& news, std::unordered_set<std::int64_t> const& told, Sees const& maySee) {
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
}
void start() {
    if (stopping) return;
    stopping = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerStoppingEvent>([](auto&) {
        std::scoped_lock guard(lock);
        save();
    });
}
void stop() {
    if (stopping) ll::event::EventBus::getInstance().removeListener(stopping);
    stopping.reset();
    std::scoped_lock guard(lock);
    forget();
}
void newWorld() {
    std::scoped_lock guard(lock);
    forget();
}
bool load(Level& level) {
    std::scoped_lock guard(lock);
    forget();
    try {
        auto const folder = lamiumFolder(level);
        if (folder.empty()) throw std::runtime_error("the world's folder was not found");
        file = folder / "shared" / "waypoints.json";
        if (std::filesystem::exists(file)) {
            std::ifstream in(file, std::ios::binary);
            if (!in) throw std::runtime_error("the file could not be opened");
            std::string const text{std::istreambuf_iterator<char>(in), {}};
            if (in.bad()) throw std::runtime_error("the file could not be read to its end");
            book = WaypointBook::decode(text);
            unsaved = !book.prune(unixNow()).empty();
        }
        loaded = true;
        logger().info("Shared waypoints: {} here, {} deleted lately", book.here(), book.all().size() - book.here());
    } catch (std::exception const& error) {
        // Left as it is, never written over: its owner may mend it.
        logger().error("The shared waypoints are not offered here: {}", error.what());
        book = {};
        file.clear();
    }
    return loaded;
}
bool ready() {
    std::scoped_lock guard(lock);
    return loaded;
}
void tick(Level& level, Sees const& maySee) {
    common::WaypointReply news;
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
void answer(Player& player, common::WaypointRequest const& request, Rights rights, Sees const& maySee) {
    common::WaypointReply reply, news;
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
                bool const may = rights.change && (op.act != common::WaypointAct::Forget || rights.forget);
                auto const result = may ? book.apply(op, by, now) : WaypointBook::Result{common::WaypointOutcome::NotAllowed};
                reply.outcomes.push_back(result.outcome);
                if (result.changed) {
                    news.entries.push_back(book.entry(op.id, now));
                    unsaved = true;
                    atOnce = atOnce || op.act != common::WaypointAct::Edit;
                } else reply.entries.push_back(book.entry(op.id, now)); // What stands instead, for this client alone
            }
            if (unsaved && (atOnce || Clock::now() - savedAt >= editsWait)) save();
        }
        told = listening;
    }
    tell(player.getLevel(), news, told, maySee);
    send(player, reply);
}
}
