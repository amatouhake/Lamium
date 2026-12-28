#include "features/information/ServerPerformance.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "features/information/PerformanceQuery.h"
#include "features/information/ServerLink.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <atomic>
#include <mutex>

namespace lamium::information::serverPerformance {
namespace {
using Clock = std::chrono::steady_clock;
std::atomic<bool> running{false};
std::mutex lock; // Guards the query: replies arrive outside the frame.
PerformanceQuery query;
ll::event::ListenerPtr exitListener;
TraceBudget problems;

void forget() {
    std::scoped_lock guard(lock);
    query.reset();
}
class ReplyHandler : public ll::network::PacketHandlerBase<ReplyHandler, common::PerformanceReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::PerformanceReplyPacket const& packet) const {
        if (!running) return;
        try {
            auto reply = common::decodePerformanceReply(packet.bytes);
            if (!reply) return traceLog(problems, 20, "Server performance: a malformed reply was dropped");
            std::scoped_lock guard(lock);
            query.accept(*reply, Clock::now());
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
View read() {
    View view;
    if (!running) return view;
    try {
        auto const support = serverLink::support(common::serverPerformanceFeature, true);
        if (support == Support::Asking) view.state = State::Waiting;
        if (support != Support::Works) return view;
        std::optional<common::PerformanceRequest> request;
        {
            std::scoped_lock guard(lock);
            request = query.ask(Clock::now());
        }
        // Sent without the lock: in single player the answer may come at once.
        if (request) common::PerformanceRequestPacket{common::encode(*request)}.sendToServer();
        std::scoped_lock guard(lock);
        switch (query.state(Clock::now())) {
        case PerformanceQuery::State::Waiting: view.state = State::Waiting; break;
        case PerformanceQuery::State::NoAnswer: view.state = State::NoAnswer; break;
        case PerformanceQuery::State::Values:
            view.state = State::Values;
            view.values = *query.values();
            break;
        }
    } catch (...) { traceLog(problems, 20, "Server performance: the values could not be asked for"); }
    return view;
}
}
