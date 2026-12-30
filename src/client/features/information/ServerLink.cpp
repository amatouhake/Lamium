#include "features/information/ServerLink.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>

namespace lamium::information::serverLink {
namespace {
using Clock = std::chrono::steady_clock;
constexpr int helloTries = 5;
std::atomic<bool> running{false};
std::mutex lock; // Guards all below: replies arrive outside the frame.
std::optional<common::Hello> server;
int hellos = 0;
Clock::time_point lastHello{};
ll::event::ListenerPtr exitListener;
TraceBudget problems;

void forget() {
    std::scoped_lock guard(lock);
    server.reset();
    hellos = 0;
}
// Whether the other end takes the feature's messages as this client writes them.
bool sameVersion(std::uint32_t feature) {
    if (feature & (common::sharedWaypointsFeature | common::changeWaypointsFeature | common::forgetWaypointsFeature))
        return common::WaypointRequestPacket::canSendToServer();
    if (feature & (common::sharedShapesFeature | common::changeShapesFeature | common::forgetShapesFeature))
        return common::ShapeRequestPacket::canSendToServer();
    if (feature & (common::sharedSchematicsFeature | common::changeSchematicsFeature | common::forgetSchematicsFeature))
        return common::SchematicRequestPacket::canSendToServer() && common::SchematicFileRequestPacket::canSendToServer();
    if (feature & (common::sharedMapFeature | common::changeMapFeature)) return common::MapRequestPacket::canSendToServer();
    if (feature == common::playerPingsFeature) return common::PingsRequestPacket::canSendToServer();
    return feature == common::serverPerformanceFeature ? common::PerformanceRequestPacket::canSendToServer()
                                                       : common::ContainerRequestPacket::canSendToServer();
}
class HelloHandler : public ll::network::PacketHandlerBase<HelloHandler, common::HelloToClient> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::HelloToClient const& packet) const {
        if (!running) return;
        try {
            auto hello = common::decodeHello(packet.bytes);
            if (!hello) return traceLog(problems, 20, "Server link: a malformed hello was dropped");
            std::scoped_lock guard(lock);
            if (!server)
                Runtime::instance().self().getLogger().info("Lamium server side answered: protocol {}, features {:#x}",
                                                            hello->protocol, hello->features);
            server = *hello;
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
void frame() {
    if (!running) return;
    try {
        {
            std::scoped_lock guard(lock);
            auto const now = Clock::now();
            if (server || hellos >= helloTries || (hellos > 0 && now - lastHello < std::chrono::seconds(2))) return;
            if (!common::HelloToServer::canSendToServer()) return;
            ++hellos;
            lastHello = now;
        }
        // Sent without the lock: in single player the answer may come at once.
        common::HelloToServer{common::encode(common::Hello{})}.sendToServer();
    } catch (...) { traceLog(problems, 20, "Server link: the hello could not be sent"); }
}
Support support(std::uint32_t feature, bool inWorld) {
    if (!running) return Support::Outside;
    try {
        SupportFacts facts{inWorld, common::HelloToServer::canSendToServer()};
        facts.sameVersion = sameVersion(feature);
        std::scoped_lock guard(lock);
        facts.answered = server.has_value();
        facts.gaveUp = hellos >= helloTries && Clock::now() - lastHello > std::chrono::seconds(2);
        facts.offered = server && (server->features & feature);
        facts.operatorsOnly = server && (server->features & common::operatorsOnly(feature));
        return supportOf(facts);
    } catch (...) { return Support::Outside; }
}
}
