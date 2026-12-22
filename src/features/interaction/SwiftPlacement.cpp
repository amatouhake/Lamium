#include "features/interaction/SwiftPlacementHooks.h"
#include "features/interaction/SwiftPlacement.h"
#include "features/interaction/HeldBlock.h"
#include "app/Capabilities.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "app/Versions.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/item/HandSlot.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include <chrono>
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
// delay scale is shortened (direction lock, bridging, interactive blocks,
// adding to a block of the held kind).
LL_TYPE_INSTANCE_HOOK(SwiftPlacementContinue, ll::memory::HookPriority::Normal, GameMode, &GameMode::$continueBuildBlock,
                      void, BlockPos const& pos, uchar face, HandSlot hand, float delayScale) {
    bool called = false;
    try {
        if (!clientPlayer(mPlayer) || !wanted()) {
            called = true;
            return origin(pos, face, hand, delayScale);
        }
        auto& source = mPlayer.getDimensionBlockSource();
        bool const interactive = source.getBlock(pos).getBlockType().isInteractiveBlock();
        bool const stacks = hand == HandSlot::Mainhand && stacksOnto(source, pos, face, mPlayer.getSelectedItem().mBlock);
        float const scaled = swiftPlacementDelayScale(delayScale, interactive, stacks);
        auto const before = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        called = true;
        origin(pos, face, hand, scaled);
        auto const after = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        if (after != before)
            traceLog(logBudget, 20, "Swift placement: scale {:.2f} -> {:.2f}, dt={} ms", delayScale, scaled,
                     std::chrono::duration_cast<std::chrono::milliseconds>(after - before).count());
    } catch (...) {
        traceLog(caughtBudget, 20, "Swift placement hook threw");
        // A second call after the game's own could place twice.
        if (!called) try { origin(pos, face, hand, delayScale); } catch (...) {}
    }
}
bool installed = false;
}
bool wanted() {
    auto s = Runtime::instance().snapshot();
    return s && s->interaction.swiftPlacement && versionSensitiveAllowed(capabilities::Id::SwiftPlacement);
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
