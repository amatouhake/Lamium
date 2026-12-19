#include "features/interaction/SwiftPlacementHooks.h"
#include "features/interaction/SwiftPlacement.h"
#include "app/Capabilities.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "app/Versions.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/gamemode/GameMode.h"
#include <chrono>
#include <format>
#include <stdexcept>

namespace lamium::interaction::swiftPlacement {
namespace {
// Touched only for the client's own player, on the client thread.
bool clientPlayer(Player const& player) {
    auto client = ll::service::getClientInstance();
    return client && client->getLocalPlayer() == &player;
}
TraceBudget caughtBudget, logBudget;
// L-59: vanilla's held build rules all stay with the game's call; only its
// delay scale is shortened (direction lock, bridging, interactive blocks).
LL_TYPE_INSTANCE_HOOK(SwiftPlacementContinue, ll::memory::HookPriority::Normal, GameMode, &GameMode::$continueBuildBlock,
                      void, BlockPos const& pos, uchar face, HandSlot hand, float delayScale) {
    try {
        auto s = Runtime::instance().snapshot();
        bool const active = clientPlayer(mPlayer) && s && s->interaction.swiftPlacement
            && versionSensitiveAllowed(capabilities::Id::SwiftPlacement);
        if (!active) return origin(pos, face, hand, delayScale);
        float const scaled = swiftPlacementDelayScale(s->interaction.swiftPlacementTicks, delayScale);
        auto const before = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        origin(pos, face, hand, scaled);
        auto const after = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        if (after != before)
            traceLog(logBudget, 20, "Swift placement: interval {} ticks (scale {:.2f} -> {:.2f}), dt={} ms, dir={}",
                     s->interaction.swiftPlacementTicks, delayScale, scaled,
                     std::chrono::duration_cast<std::chrono::milliseconds>(after - before).count(),
                     static_cast<int>(mBuildContext->mHasBuildDirection));
    } catch (...) {
        traceLog(caughtBudget, 20, "Swift placement hook threw");
        try { origin(pos, face, hand, delayScale); } catch (...) {}
    }
}
bool installed = false;
}
void start() {
    if (installed) return;
    if (SwiftPlacementContinue::hook() != 0) throw std::runtime_error("Could not install the swift placement hook");
    installed = true;
}
void stop() {
    if (installed && SwiftPlacementContinue::unhook()) installed = false;
}
}
