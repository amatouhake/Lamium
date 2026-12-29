#include "features/sharing/SharedLink.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "features/information/ServerLink.h"
#include "features/sharing/FileLink.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <random>

namespace lamium::sharing {
SharedLink<common::SharedWaypoint> waypoints{common::sharedWaypointsFeature, common::changeWaypointsFeature, common::forgetWaypointsFeature};
SharedLink<common::SharedShape> shapes{common::sharedShapesFeature, common::changeShapesFeature, common::forgetShapesFeature};
SharedLink<common::SharedSchematic> schematics{common::sharedSchematicsFeature, common::changeSchematicsFeature, common::forgetSchematicsFeature,
                                               std::chrono::milliseconds(500)};
namespace {
using Clock = std::chrono::steady_clock;
ll::event::ListenerPtr exitListener;
TraceBudget problems;
// When any kind sent last: the server counts the requests of all together. Client thread.
Clock::time_point lastSent{};

class WaypointHandler : public ll::network::PacketHandlerBase<WaypointHandler, common::WaypointReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::WaypointReplyPacket const& packet) const { waypoints.receive(packet.bytes); }
};
class ShapeHandler : public ll::network::PacketHandlerBase<ShapeHandler, common::ShapeReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::ShapeReplyPacket const& packet) const { shapes.receive(packet.bytes); }
};
class SchematicHandler : public ll::network::PacketHandlerBase<SchematicHandler, common::SchematicReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::SchematicReplyPacket const& packet) const { schematics.receive(packet.bytes); }
};
}
template <class Thing>
void SharedLink<Thing>::leave() {
    std::scoped_lock guard(lock);
    list.reset();
    active = false;
}
template <class Thing>
void SharedLink<Thing>::receive(std::string_view bytes) {
    if (!running) return;
    try {
        auto reply = common::decodeSharedReply<Thing>(bytes);
        if (!reply) return traceLog(problems, 20, "What is shared: a malformed reply was dropped");
        std::scoped_lock guard(lock);
        if (active) list.accept(*reply, Clock::now());
    } catch (...) {}
}
template <class Thing>
information::Support SharedLink<Thing>::seeing() const { return information::serverLink::support(see, running); }
template <class Thing>
information::Support SharedLink<Thing>::changing() const {
    auto const first = seeing();
    return first == information::Support::Works ? information::serverLink::support(change, running) : first;
}
template <class Thing>
information::Support SharedLink<Thing>::forgetting() const {
    auto const first = changing();
    return first == information::Support::Works ? information::serverLink::support(forgetForGood, running) : first;
}
template <class Thing>
void SharedLink<Thing>::frame() {
    if (!running) return;
    try {
        bool const works = seeing() == information::Support::Works;
        std::optional<common::SharedRequest<Thing>> request;
        auto const now = Clock::now();
        {
            std::scoped_lock guard(lock);
            if (works != active) {
                list.restart();
                active = works;
            }
            if (active && now - lastSent >= List::spacing) request = list.next(now);
        }
        if (!request) return;
        lastSent = now;
        // Sent without the lock: in single player the answer may come at once.
        typename common::SharedPackets<Thing>::Request{common::encode(*request)}.sendToServer();
    } catch (...) { traceLog(problems, 20, "What is shared: a request could not be sent"); }
}
template <class Thing>
bool SharedLink<Thing>::complete() const {
    std::scoped_lock guard(lock);
    return list.complete();
}
template <class Thing>
std::uint64_t SharedLink<Thing>::revision() const {
    std::scoped_lock guard(lock);
    return list.revision();
}
template <class Thing>
std::vector<typename SharedList<Thing>::Item> SharedLink<Thing>::items() const {
    std::scoped_lock guard(lock);
    return list.items(Clock::now());
}
template <class Thing>
bool SharedLink<Thing>::queue(common::SharedOp<Thing> op) {
    std::scoped_lock guard(lock);
    if (active) list.queue(std::move(op));
    return active;
}
template <class Thing>
std::vector<typename SharedList<Thing>::Ended> SharedLink<Thing>::takeEnded() {
    std::scoped_lock guard(lock);
    return list.takeEnded();
}
template class SharedLink<common::SharedWaypoint>;
template class SharedLink<common::SharedShape>;
template class SharedLink<common::SharedSchematic>;

void start() {
    if (!exitListener)
        exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) {
            waypoints.leave();
            shapes.leave();
            schematics.leave();
            files::leave();
        });
    waypoints.start();
    shapes.start();
    schematics.start();
    files::start();
}
void stop() {
    if (exitListener) ll::event::EventBus::getInstance().removeListener(exitListener);
    exitListener.reset();
    waypoints.stop();
    shapes.stop();
    schematics.stop();
    files::stop();
}
std::uint64_t newId() {
    static std::mt19937_64 random{(std::uint64_t{std::random_device{}()} << 32) ^ std::random_device{}()};
    auto const now = std::chrono::system_clock::now().time_since_epoch();
    return common::sharedIdAt(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count()), random());
}
}
