#include "features/interaction/PlacementRestriction.h"
#include "features/interaction/PeriodicInput.h"
#include "app/Capabilities.h"
#include "app/PlayerEye.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "app/Versions.h"
#include "input/Actions.h"
#include "ui/SettingsScreen.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/SurvivalMode.h"
#include "mc/world/item/HandSlot.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/phys/AABB.h"
#include "mc/world/phys/HitResult.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <stdexcept>

namespace lamium::interaction::placement {
namespace {
std::mutex mutex;
PressAnchor anchor;
unsigned shownAnchors = 0;
std::chrono::steady_clock::time_point anchoredAt;
ll::event::ListenerPtr exitListener;
TraceBudget caughtBudget, logBudget;
std::chrono::steady_clock::time_point idleSince; // the client thread's: since the last redirected placement or press
bool idleLogged = false;

bool wanted() {
    auto& runtime = Runtime::instance();
    if (!runtime.enabled()) return false;
    auto s = runtime.snapshot();
    return s && s->interaction.placement && versionSensitiveAllowed(capabilities::Id::PlacementRestriction);
}
// Only the client's own player, in gameplay, using the main hand with a block
// to place: the integrated server's player runs the same calls in a local world.
bool restricted(Player& player, HandSlot hand) {
    if (hand != HandSlot::Mainhand || !wanted()) return false;
    auto client = ll::service::getClientInstance();
    if (!client || client->getLocalPlayer() != &player || ui::ownsInput() || !gameplayScreen(client->getScreenName()))
        return false;
    auto const& item = player.getSelectedItem();
    return !item.isNull() && item.mItem && (item.mBlock || item.mItem->isBlockPlanterItem());
}
bool builtOver(BlockSource& region, BlockPos const& pos) {
    auto const& block = region.getBlock(pos);
    return block.getBlockType().canBeBuiltOver(block, region, pos);
}
RestrictionRegion regionAt(Player& player, overlay::Cell cell) {
    auto settings = Runtime::instance().snapshot();
    // Placement covers one row: a layer is the floor being laid (L-15).
    return {settings->interaction.restrictionShape, cell, viewAxis(player.getRotation().z), 1};
}
// Where a press's first block goes: the clicked block when it can be built
// over, otherwise the cell on the clicked face. Empty for an interactive block
// clicked without sneaking (its own use: nothing placed, nothing anchored).
std::optional<overlay::Cell> firstCell(Player& player, BlockPos const& pos, uchar face) {
    if (face > 5) return std::nullopt;
    auto& source = player.getDimensionBlockSource();
    if (!player.isSneaking() && source.getBlock(pos).getBlockType().isInteractiveBlock()) return std::nullopt;
    auto const& o = faceOffsets[face];
    if (builtOver(source, pos)) return overlay::Cell{pos.x, pos.y, pos.z};
    return overlay::Cell{pos.x + o[0], pos.y + o[1], pos.z + o[2]};
}
void anchorPress(Player& player, overlay::Cell cell) {
    auto button = periodic::useButton();
    std::lock_guard lock(mutex);
    anchor.allows(cell, button.held, button.press, [&] { return regionAt(player, cell); });
    if (anchor.anchors() != shownAnchors) {
        shownAnchors = anchor.anchors();
        idleSince = anchoredAt = std::chrono::steady_clock::now();
        idleLogged = false;
    }
}
std::optional<RestrictionRegion> current() {
    auto button = periodic::useButton();
    std::lock_guard lock(mutex);
    anchor.follow(button.held, button.press);
    return anchor.region();
}
// The cells the player stands in take no block.
bool inPlayer(Player& player, overlay::Cell cell) {
    auto const& box = player.getAABB();
    return cell.x + 1 > box.min.x && cell.x < box.max.x && cell.y + 1 > box.min.y && cell.y < box.max.y
        && cell.z + 1 > box.min.z && cell.z < box.max.z;
}
std::optional<PlacementTarget> targetIn(Player& player, RestrictionRegion const& region) {
    auto& source = player.getDimensionBlockSource();
    Vec3 const eye = playerEye(player);
    auto const rotation = player.getRotation();
    auto const dir = lookDirection(rotation.x, rotation.z);
    auto at = [](overlay::Cell c) { return BlockPos{c.x, c.y, c.z}; };
    // restricted() found this to be the client's own player.
    double const reach = static_cast<LocalPlayer&>(player).getPickRange();
    return placementTarget(region, {eye.x, eye.y, eye.z}, dir, reach,
        [&](overlay::Cell c) { return builtOver(source, at(c)) && !inPlayer(player, c); },
        [&](overlay::Cell c) { return !builtOver(source, at(c)); },
        [&](overlay::Cell c) {
            auto const pos = at(c);
            auto const& block = source.getBlock(pos);
            return !block.getBlockType().canBeBuiltOver(block, source, pos) && !block.getBlockType().isInteractiveBlock();
        });
}
// The level's hit result and the build context as a press on the target, for
// the one held call: vanilla then places there with no direction lock, at its
// own pace (Placement assist does the same for its placements, L-265).
class AsTarget {
    HitResult& hit;
    HitResult hitWas;
    GameMode& mode;
    GameMode::BuildContext contextWas;

public:
    AsTarget(Player& player, GameMode& m, PlacementTarget const& at)
        : hit(player.getLevel().getHitResult()), hitWas(hit), mode(m), contextWas(*m.mBuildContext) {
        hit.mType = HitResultType::Tile;
        hit.mBlock = BlockPos{at.neighbor.x, at.neighbor.y, at.neighbor.z};
        hit.mFacing = at.face;
        hit.mPos = Vec3{static_cast<float>(at.neighbor.x) + at.click[0], static_cast<float>(at.neighbor.y) + at.click[1],
                        static_cast<float>(at.neighbor.z) + at.click[2]};
        hit.mIndirectHit = false;
        hit.mIsHitLiquid = false;
        mode.mBuildContext->mHasBuildDirection = false;
        mode.mBuildContext->mHasLastBuiltPosition = false;
        mode.mBuildContext->mInitialClickPos = hit.mPos;
    }
    ~AsTarget() {
        hit = hitWas;
        *mode.mBuildContext = contextWas;
    }
    AsTarget(AsTarget const&) = delete;
    AsTarget& operator=(AsTarget const&) = delete;
};
// After Placement assist (Highest), which takes a press aimed at a ghost first:
// a press it took never anchors here.
// A block that merged into the clicked one (a slab on a slab) changed the
// clicked cell, not the one on its face: the region anchors there.
#define START_HOOK(Mode) \
LL_TYPE_INSTANCE_HOOK(PlacementRestriction##Mode##Start, ll::memory::HookPriority::High, Mode, \
    &Mode::$startBuildBlock, void, BlockPos const& pos, uchar face, HandSlot hand) { \
    std::optional<overlay::Cell> cell; \
    Block const* clicked = nullptr; \
    try { \
        if (restricted(mPlayer, hand)) cell = firstCell(mPlayer, pos, face); \
        if (cell) clicked = &mPlayer.getDimensionBlockSource().getBlock(pos); \
    } catch (...) { traceLog(caughtBudget, 20, "Placement restriction start threw"); cell.reset(); } \
    origin(pos, face, hand); \
    if (!cell) return; \
    try { \
        auto& source = mPlayer.getDimensionBlockSource(); \
        BlockPos const there{cell->x, cell->y, cell->z}; \
        if (there != pos && &source.getBlock(pos) != clicked && builtOver(source, there)) cell = overlay::Cell{pos.x, pos.y, pos.z}; \
        anchorPress(mPlayer, *cell); \
    } catch (...) { traceLog(caughtBudget, 20, "Placement restriction start threw"); } \
}
START_HOOK(GameMode)
START_HOOK(SurvivalMode)
#undef START_HOOK
// Outside Swift placement's hook (Normal), so its pace applies to the target.
LL_TYPE_INSTANCE_HOOK(PlacementRestrictionContinue, ll::memory::HookPriority::High, GameMode, &GameMode::$continueBuildBlock,
                      void, BlockPos const& pos, uchar face, HandSlot hand, float delayScale) {
    std::optional<RestrictionRegion> region;
    std::optional<PlacementTarget> target;
    try {
        if (restricted(mPlayer, hand)) region = current();
        if (region) target = targetIn(mPlayer, *region);
    } catch (...) {
        traceLog(caughtBudget, 20, "Placement restriction target threw");
        region.reset();
    }
    if (!region) return origin(pos, face, hand, delayScale);
    if (!target) return; // nothing to place inside the region along the view
    bool called = false;
    try {
        auto const before = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        {
            AsTarget const aimed(mPlayer, *this, *target);
            called = true;
            origin(BlockPos{target->neighbor.x, target->neighbor.y, target->neighbor.z}, target->face, hand, delayScale);
        }
        // For the in-game check: whether the redirected call places, and a
        // hold that stays without a placement for a second.
        auto const now = std::chrono::steady_clock::now();
        auto const after = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        if (after != before) {
            idleSince = now;
            idleLogged = false;
            traceLog(logBudget, 20, "Placement restriction: placed toward {},{},{} on face {} of {},{},{}", target->cell.x,
                     target->cell.y, target->cell.z, static_cast<int>(target->face), target->neighbor.x, target->neighbor.y,
                     target->neighbor.z);
        } else if (!idleLogged && now - std::max(idleSince, after) > std::chrono::seconds(1)) {
            idleLogged = true;
            traceLog(logBudget, 20, "Placement restriction: no placement for 1 s toward {},{},{}", target->cell.x, target->cell.y,
                     target->cell.z);
        }
    } catch (...) {
        traceLog(caughtBudget, 20, "Placement restriction build threw");
        // A second call after the game's own could place twice.
        if (!called) try { origin(pos, face, hand, delayScale); } catch (...) {}
    }
}
LL_TYPE_INSTANCE_HOOK(PlacementRestrictionDimension, ll::memory::HookPriority::Normal, LevelRendererPlayer,
    &LevelRendererPlayer::$onWillChangeDimension, void, Player& player) {
    reset();
    origin(player);
}
struct Hook { int (*install)(bool); bool (*remove)(bool); bool installed = false; };
Hook hooks[]{
    {PlacementRestrictionGameModeStart::hook, PlacementRestrictionGameModeStart::unhook},
    {PlacementRestrictionSurvivalModeStart::hook, PlacementRestrictionSurvivalModeStart::unhook},
    {PlacementRestrictionContinue::hook, PlacementRestrictionContinue::unhook},
    {PlacementRestrictionDimension::hook, PlacementRestrictionDimension::unhook},
};
}
void reset() { std::lock_guard lock(mutex); anchor.reset(); }
std::optional<RestrictionRegion> region() { return current(); }
std::optional<std::pair<RestrictionRegion, float>> faces() {
    auto button = periodic::useButton();
    std::lock_guard lock(mutex);
    anchor.follow(button.held, button.press);
    if (!anchor.region()) return std::nullopt;
    float opacity = facesOpacity(std::chrono::duration<float>(std::chrono::steady_clock::now() - anchoredAt).count());
    if (opacity <= 0) return std::nullopt;
    return std::pair{*anchor.region(), opacity};
}
void start() {
    capabilities::begin(capabilities::Id::PlacementRestriction);
    try {
        for (auto& hook : hooks) if (!hook.installed) {
            if (hook.install(true) != 0) throw std::runtime_error("Could not install placement restriction hooks");
            hook.installed = true;
        }
        if (!exitListener)
            exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { reset(); });
        capabilities::ready(capabilities::Id::PlacementRestriction);
    } catch (...) {
        capabilities::hooks(capabilities::Id::PlacementRestriction, false);
        stop();
        throw;
    }
}
void stop() {
    capabilities::stop(capabilities::Id::PlacementRestriction);
    reset();
    if (exitListener) ll::event::EventBus::getInstance().removeListener(exitListener);
    exitListener.reset();
    for (auto& hook : hooks) if (hook.installed && hook.remove(true)) hook.installed = false;
}
}
