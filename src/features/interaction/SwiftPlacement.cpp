#include "features/interaction/SwiftPlacementHooks.h"
#include "features/interaction/SwiftPlacement.h"
#include "features/interaction/HeldBlock.h"
#include "features/interaction/PeriodicInput.h"
#include "app/Capabilities.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "app/Versions.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/SurvivalMode.h"
#include "mc/world/item/HandSlot.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include <chrono>
#include <optional>
#include <stdexcept>

namespace lamium::interaction::swiftPlacement {
namespace {
// Touched only for the client's own player, on the client thread.
bool clientPlayer(Player const& player) {
    auto client = ll::service::getClientInstance();
    return client && client->getLocalPlayer() == &player;
}
TraceBudget caughtBudget, logBudget, stackBudget;
StackedPress stackedPress; // the client thread's
void noteStacked(char const* how) {
    auto const button = periodic::useButton();
    stackedPress.note(button.held, button.press);
    traceLog(stackBudget, 20, "Swift placement: added to its kind ({}), the game's pace until the release", how);
}
// The clicked block and the one on its face, to see which a press changed.
struct Cells {
    Block const* clicked;
    Block const* onFace;
    bool operator==(Cells const&) const = default;
};
Cells cellsAt(BlockSource& source, BlockPos const& pos, uchar face) {
    auto const& o = faceOffsets[face];
    return {&source.getBlock(pos), &source.getBlock(BlockPos{pos.x + o[0], pos.y + o[1], pos.z + o[2]})};
}
// The press's own placement stays vanilla's; only whether it went into a block
// of its kind is noted. A press Placement assist took (Highest) never gets here.
#define START_HOOK(Mode) \
LL_TYPE_INSTANCE_HOOK(SwiftPlacement##Mode##Start, ll::memory::HookPriority::Normal, Mode, \
    &Mode::$startBuildBlock, void, BlockPos const& pos, uchar face, HandSlot hand) { \
    std::optional<Cells> before; \
    BlockPos const at = pos; \
    try { \
        if (hand == HandSlot::Mainhand && clientPlayer(mPlayer) && wanted()) { \
            auto& source = mPlayer.getDimensionBlockSource(); \
            if (stacksOnto(source, at, face, mPlayer.getSelectedItem().mBlock)) before = cellsAt(source, at, face); \
        } \
    } catch (...) { traceLog(caughtBudget, 20, "Swift placement start threw"); before.reset(); } \
    origin(pos, face, hand); \
    if (!before) return; \
    try { \
        if (cellsAt(mPlayer.getDimensionBlockSource(), at, face) != *before) noteStacked("press"); \
    } catch (...) { traceLog(caughtBudget, 20, "Swift placement start threw"); } \
}
START_HOOK(GameMode)
START_HOOK(SurvivalMode)
#undef START_HOOK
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
        auto const button = periodic::useButton();
        float const scaled = swiftPlacementDelayScale(delayScale, interactive, stacks || stackedPress.slows(button.held, button.press));
        auto const before = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        called = true;
        origin(pos, face, hand, scaled);
        auto const after = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        if (after != before && stacks) noteStacked("held");
        if (after != before)
            traceLog(logBudget, 20, "Swift placement: scale {:.2f} -> {:.2f}, dt={} ms", delayScale, scaled,
                     std::chrono::duration_cast<std::chrono::milliseconds>(after - before).count());
    } catch (...) {
        traceLog(caughtBudget, 20, "Swift placement hook threw");
        // A second call after the game's own could place twice.
        if (!called) try { origin(pos, face, hand, delayScale); } catch (...) {}
    }
}
struct Hook { int (*install)(bool); bool (*remove)(bool); bool installed = false; };
Hook hooks[]{
    {SwiftPlacementGameModeStart::hook, SwiftPlacementGameModeStart::unhook},
    {SwiftPlacementSurvivalModeStart::hook, SwiftPlacementSurvivalModeStart::unhook},
    {SwiftPlacementContinue::hook, SwiftPlacementContinue::unhook},
};
}
bool wanted() {
    auto s = Runtime::instance().snapshot();
    return s && s->interaction.swiftPlacement && versionSensitiveAllowed(capabilities::Id::SwiftPlacement);
}
void start() {
    for (auto& hook : hooks) if (!hook.installed) {
        if (hook.install(true) != 0) { stop(); throw std::runtime_error("Could not install the swift placement hooks"); }
        hook.installed = true;
    }
}
void stop() {
    stackedPress.reset();
    for (auto& hook : hooks) if (hook.installed && hook.remove(true)) hook.installed = false;
}
}
