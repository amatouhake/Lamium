#include "server/SharedMapKeeper.h"
#include "common/Packets.h"
#include "server/SharedMap.h"
#include "server/WorldFolder.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/server/ServerStoppingEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "mc/legacy/ActorUniqueID.h"
#include "mc/platform/UUID.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"
#include <atomic>
#include <condition_variable>
#include <thread>
#include <unordered_set>

namespace lamium::server::map {
namespace {
SharedMap shared;
std::mutex gate; // load, leave: stop() comes from another thread in a client's own world.
std::thread worker;
std::mutex sleep;
std::condition_variable wake;
bool leaving = false; // Under `sleep`
std::mutex listeners; // What follows
std::unordered_set<std::int64_t> listening; // Players whose client asked for the list
std::uint64_t told = 0;                     // The last change they were told
std::atomic<int> problems{0};
ll::event::ListenerPtr stopping;

auto& logger() { return ll::mod::NativeMod::current()->getLogger(); }
void logProblem(char const* what) noexcept {
    if (problems.fetch_add(1) >= 20) return;
    try { logger().warn("The shared map: {}", what); } catch (...) {}
}
SharedMap::Time timeNow() {
    return {std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(),
            SharedMap::Clock::now()};
}
void run(std::filesystem::path const& folder) noexcept {
    try {
        shared.open(folder);
        logger().info("Shared map: {} regions, {} MB", shared.regions(), (shared.bytes() + 512 * 1024) / (1024 * 1024));
    } catch (std::exception const& error) {
        try { logger().error("The shared map is not offered here: {}", error.what()); } catch (...) {}
        return;
    } catch (...) { return logProblem("it could not be listed"); }
    for (;;) {
        bool busy = false;
        try { busy = shared.work(timeNow()); }
        catch (std::exception const& error) { logProblem(error.what()); }
        catch (...) { logProblem("a file could not be read or written"); }
        if (int const damaged = shared.takeDamaged()) {
            try { logger().warn("The shared map: {} damaged files put aside", damaged); } catch (...) {}
        }
        std::unique_lock guard(sleep);
        // A short rest also between two files: a disk is shared with the world.
        if (wake.wait_for(guard, std::chrono::milliseconds(busy ? 5 : 250), [] { return leaving; })) return;
    }
}
void leave() {
    std::scoped_lock one(gate);
    if (worker.joinable()) {
        {
            std::scoped_lock guard(sleep);
            leaving = true;
        }
        wake.notify_all();
        worker.join();
        try { shared.saveAll(timeNow()); }
        catch (std::exception const& error) { logProblem(error.what()); }
        catch (...) { logProblem("a file could not be written"); }
        leaving = false;
    }
    shared.close();
    std::scoped_lock guard(listeners);
    listening.clear();
    told = 0;
}
void send(Player& player, common::MapReply const& reply) {
    common::MapReplyPacket packet{common::encode(reply)};
    if (packet.canSendTo(player)) packet.sendTo(player);
}
}
void start() {
    if (stopping) return;
    // The thread ends here, not only in stop(): a dedicated server may leave without one.
    stopping = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerStoppingEvent>([](auto&) { leave(); });
}
void stop() {
    if (stopping) ll::event::EventBus::getInstance().removeListener(stopping);
    stopping.reset();
    leave();
}
void newWorld() { leave(); }
void load(Level& level) {
    leave();
    std::filesystem::path folder;
    try { folder = lamiumFolder(level); } catch (std::exception const& error) { logProblem(error.what()); }
    if (folder.empty()) return logger().error("The shared map is not offered here: the world's folder was not found");
    std::scoped_lock one(gate);
    worker = std::thread(run, folder / "shared" / "map");
}
bool ready() { return shared.ready(); }
void tick(Level& level, std::function<bool(Player&)> const& maySee) {
    std::unordered_set<std::int64_t> to;
    common::MapReply news;
    {
        std::scoped_lock guard(listeners);
        if (listening.empty()) {
            told = shared.latest();
            return;
        }
        news = shared.news(told); // What does not fit is told the next second.
        if (news.regions.empty()) return;
        told = news.regions.back().latest;
        to = listening;
    }
    news.more = false; // Nobody has to ask on.
    std::unordered_set<std::int64_t> here;
    level.forEachPlayer([&](Player& player) {
        auto const id = player.getOrCreateUniqueID().rawID;
        if (!to.contains(id)) return true;
        here.insert(id);
        if (maySee(player)) send(player, news);
        return true;
    });
    // Players who left are forgotten; one who has just asked is not among `to`.
    std::scoped_lock guard(listeners);
    std::erase_if(listening, [&](std::int64_t id) { return to.contains(id) && !here.contains(id); });
}
void answer(Player& player, common::MapRequest const& request, bool mayChange) {
    MapRegion::Author const author{player.getUuid().asString(), common::plainPart(player.getRealName(), common::maxPlayerName)};
    if (request.ask == common::MapAsk::List) {
        std::scoped_lock guard(listeners);
        listening.insert(player.getOrCreateUniqueID().rawID);
    }
    send(player, shared.answer(author, request, mayChange, timeNow()));
}
}
