#include "features/map/SharedWaypoints.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "features/information/ServerLink.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <atomic>
#include <mutex>
#include <random>

namespace lamium::map::shared {
namespace {
std::atomic<bool> running{false};
std::mutex lock; // Guards the list: replies arrive outside the frame.
SharedList list;
bool active = false; // The server side offers them, as of the last frame.
ll::event::ListenerPtr exitListener;
TraceBudget problems;

void forget() {
    std::scoped_lock guard(lock);
    list.reset();
    active = false;
}
class ReplyHandler : public ll::network::PacketHandlerBase<ReplyHandler, common::WaypointReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::WaypointReplyPacket const& packet) const {
        if (!running) return;
        try {
            auto reply = common::decodeWaypointReply(packet.bytes);
            if (!reply) return traceLog(problems, 20, "Shared waypoints: a malformed reply was dropped");
            std::scoped_lock guard(lock);
            if (active) list.accept(*reply, SharedList::Clock::now());
        } catch (...) {}
    }
};
}
void start() {
    if (!exitListener)
        exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>(
            [](auto&) { forget(); });
    running = true;
}
void stop() {
    running = false;
    if (exitListener) ll::event::EventBus::getInstance().removeListener(exitListener);
    exitListener.reset();
    forget();
}
information::Support seeing() { return information::serverLink::support(common::sharedWaypointsFeature, running); }
information::Support changing() {
    auto const see = seeing();
    return see == information::Support::Works ? information::serverLink::support(common::changeWaypointsFeature, running) : see;
}
information::Support forgetting() {
    auto const change = changing();
    return change == information::Support::Works ? information::serverLink::support(common::forgetWaypointsFeature, running) : change;
}
void frame() {
    if (!running) return;
    try {
        bool const works = seeing() == information::Support::Works;
        std::optional<common::WaypointRequest> request;
        {
            std::scoped_lock guard(lock);
            if (works != active) {
                list.reset();
                active = works;
            }
            if (active) request = list.next(SharedList::Clock::now());
        }
        // Sent without the lock: in single player the answer may come at once.
        if (request) common::WaypointRequestPacket{common::encode(*request)}.sendToServer();
    } catch (...) { traceLog(problems, 20, "Shared waypoints: a request could not be sent"); }
}
bool complete() {
    std::scoped_lock guard(lock);
    return list.complete();
}
std::uint64_t revision() {
    std::scoped_lock guard(lock);
    return list.revision();
}
std::vector<SharedList::Item> items() {
    std::scoped_lock guard(lock);
    return list.items(SharedList::Clock::now());
}
void queue(common::WaypointOp op) {
    std::scoped_lock guard(lock);
    if (active) list.queue(std::move(op));
}
bool busyWith(std::uint64_t id) {
    std::scoped_lock guard(lock);
    return list.busyWith(id);
}
std::vector<SharedList::Ended> takeEnded() {
    std::scoped_lock guard(lock);
    return list.takeEnded();
}
std::uint64_t newId() {
    static std::mt19937_64 random{(std::uint64_t{std::random_device{}()} << 32) ^ std::random_device{}()};
    return random() | common::sharedIdBit;
}
}
