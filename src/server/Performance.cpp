#include "server/Performance.h"
#include "server/TickMeter.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "ll/api/service/Bedrock.h"
#include "mc/server/ServerInstance.h"
#include "mc/server/ServerPerformanceData.h"
#include "mc/legacy/ActorUniqueID.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"
#include <algorithm>
#include <limits>

namespace lamium::server::performance {
namespace {
TickMeter meter; // The server's thread only
ll::event::ListenerPtr ticks;
}
void start(bool pausable) {
    if (ticks) return;
    ticks = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>(
        [pausable](auto&) { meter.tick(std::chrono::steady_clock::now(), pausable); });
}
void stop() {
    if (ticks) ll::event::EventBus::getInstance().removeListener(ticks);
    ticks.reset();
}
void newWorld() { meter.clear(); }
std::optional<common::PerformanceReply> read(common::PerformanceRequest const& request) {
    auto const perSecond = meter.perSecond();
    auto server = ll::service::getServerInstance();
    auto const* data = server ? server->mServerPerformanceData.get() : nullptr;
    if (!perSecond || !data) return std::nullopt;
    // The game's own times of its last 20 ticks.
    RollingAverageTracker const& level = *data->mServerLevelTickTime;
    std::chrono::nanoseconds longest{0};
    for (auto const& sample : level.mSampleBuffer) longest = std::max(longest, *sample);
    auto const ms = [](std::chrono::nanoseconds time) { return std::chrono::duration<double, std::milli>(time).count(); };
    return common::PerformanceReply{request.id, common::hundredths(*perSecond), common::hundredths(ms(*level.mSampleAverage)),
                                    common::hundredths(ms(longest))};
}
common::PingsReply pings(Level& level, common::PingsRequest const& request) {
    common::PingsReply reply{request.id, {}};
    level.forEachPlayer([&](Player& player) {
        auto const status = player.getNetworkStatus();
        // Negative: not measured.
        if (auto const ms = status ? static_cast<std::int64_t>(status->mCurrentPing->count()) : -1; ms >= 0)
            reply.pings.push_back({player.getOrCreateUniqueID().rawID,
                                   static_cast<std::uint16_t>(std::min<std::int64_t>(ms, std::numeric_limits<std::uint16_t>::max()))});
        return reply.pings.size() < common::maxPings;
    });
    return reply;
}
}
