#include "features/interaction/PlacementRestriction.h"
#include "features/interaction/HeldBlock.h"
#include "features/interaction/PeriodicInput.h"
#include "features/interaction/PlacementTrace.h"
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
#include <array>
#include <chrono>
#include <cmath>
#ifdef LAMIUM_PLACEMENT_TRACE
#include <format>
#endif
#include <mutex>
#include <stdexcept>

namespace lamium::interaction::placement {
namespace {
std::mutex mutex;
PressAnchor anchor;
FacesTimer facesTimer;
unsigned loggedAnchors = 0;
ll::event::ListenerPtr exitListener;
TraceBudget caughtBudget, logBudget;
std::chrono::steady_clock::time_point idleSince; // the client thread's: since the last redirected placement or press
bool idleLogged = false;
// The game calls a held build once a frame but runs a tick's calls together,
// all with the hit result from before the first: seen up to eight at once, the
// later ones adding to the block just placed (L-15, 2026-12-21). So a block
// that counts its pieces goes in once a tick; others only fill free cells and
// keep every call (maintainer 2026-12-21: the speed must not drop). The client
// thread's.
uint64_t spentTick = ~uint64_t{};
uint64_t tickOf(Player& player) { return player.getLevel().getCurrentTick().tickID; }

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
// The shape and height are breaking's too (maintainer 2026-12-21); the face
// is kept with Keep to the first face on.
RestrictionRegion regionAt(Player& player, overlay::Cell cell, unsigned char face, bool upper) {
    auto settings = Runtime::instance().snapshot();
    float const yaw = player.getRotation().z;
    RestrictionRegion region{settings->interaction.restrictionShape, cell, viewAxis(yaw),
                             static_cast<int>(settings->interaction.restrictionHeight), viewSign(yaw)};
    if (settings->interaction.placementFace) region.face = face;
    region.upper = upper;
    return region;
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
void anchorPress(Player& player, overlay::Cell cell, unsigned char face, bool upper) {
    auto button = periodic::useButton();
    std::lock_guard lock(mutex);
    anchor.allows(cell, button.held, button.press, [&] { return regionAt(player, cell, face, upper); });
    if (anchor.anchors() != loggedAnchors) {
        loggedAnchors = anchor.anchors();
        spentTick = tickOf(player);
        idleSince = std::chrono::steady_clock::now();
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
// The game's own target and how far the view reaches: the block face the
// crosshair hits, from the game's hit test (it knows slabs and other shapes),
// and the distance to that point; the game's reach without one. An interactive
// block hit without sneaking would be used, not built on: no target there.
struct Aim { std::optional<PlacementTarget> target; double limit = 0; };
Aim aimOf(Player& player, BlockSource& source) {
    // restricted() found this to be the client's own player.
    Aim aim{std::nullopt, static_cast<LocalPlayer&>(player).getPickRange()};
    auto const& hit = player.getLevel().getHitResult();
    if (hit.mType != HitResultType::Tile || hit.mIndirectHit || hit.mFacing > 5) return aim;
    double const dx = hit.mPos.x - hit.mStartPos.x, dy = hit.mPos.y - hit.mStartPos.y, dz = hit.mPos.z - hit.mStartPos.z;
    double const distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(distance) || distance > aim.limit) return aim;
    aim.limit = distance;
    BlockPos const block = hit.mBlock;
    if (!player.isSneaking() && source.getBlock(block).getBlockType().isInteractiveBlock()) return aim;
    overlay::Cell const neighbor{block.x, block.y, block.z};
    auto const& o = faceOffsets[hit.mFacing];
    overlay::Cell const cell = builtOver(source, block) ? neighbor : overlay::Cell{block.x + o[0], block.y + o[1], block.z + o[2]};
    std::array<float,3> const click{hit.mPos.x - static_cast<float>(block.x), hit.mPos.y - static_cast<float>(block.y),
                                    hit.mPos.z - static_cast<float>(block.z)};
    aim.target = PlacementTarget{cell, neighbor, static_cast<unsigned char>(hit.mFacing), click};
    return aim;
}
#ifdef LAMIUM_PLACEMENT_TRACE
// L-15: what each held call was aimed at and why, once per change or placement.
std::string traceAim, traceLast;
std::string traceTarget(PlacementTarget const& t) {
    return std::format("cell {},{},{} by {},{},{} face {} click {:.3f},{:.3f},{:.3f}", t.cell.x, t.cell.y, t.cell.z, t.neighbor.x,
                       t.neighbor.y, t.neighbor.z, t.face, t.click[0], t.click[1], t.click[2]);
}
std::string traceCell(std::optional<overlay::Cell> const& c) { return c ? std::format("{},{},{}", c->x, c->y, c->z) : "none"; }
#endif
std::optional<PlacementTarget> targetIn(Player& player, RestrictionRegion const& region) {
    auto& source = player.getDimensionBlockSource();
    Vec3 const eyePos = playerEye(player);
    std::array<double,3> const eye{eyePos.x, eyePos.y, eyePos.z};
    auto const rotation = player.getRotation();
    auto at = [](overlay::Cell c) { return BlockPos{c.x, c.y, c.z}; };
    // Where the held block may land for a click on `face` of `clicked`
    // (landing): a click counts only when every cell it may go into is in the
    // region and not the player's own, so nothing outside the region changes
    // (L-437; maintainer 2026-12-21: slabs and eggs merged outside).
    Block const* held = player.getSelectedItem().mBlock;
    auto free = [&](overlay::Cell c) { return builtOver(source, at(c)) && !inPlayer(player, c); };
    auto allowed = [&](overlay::Cell c) { return region.contains(c) && !inPlayer(player, c); };
    // A held slab never merges: the crosshair rests on the one just placed, and
    // a floor of slabs would double (maintainer 2026-12-21). A press still does.
    bool const merges = !held || !held->getBlockType().isSlabBlock();
    // Only faces that give the first block's half are clicked (maintainer
    // 2026-12-21: top and bottom faces put slabs in the other half).
    bool const halves = hasHalves(held);
    auto landsIn = [&](overlay::Cell clicked, unsigned char face) {
        if (halves && !givesHalf(face, region.upper)) return Landing{};
        auto const& o = faceOffsets[face];
        overlay::Cell const onFace{clicked.x + o[0], clicked.y + o[1], clicked.z + o[2]};
        return landing(clicked, onFace, builtOver(source, at(clicked)), takesHeld(source, at(clicked), held, face),
                       takesHeld(source, at(onFace), held), free(onFace), merges);
    };
    auto aim = aimOf(player, source);
#ifdef LAMIUM_PLACEMENT_TRACE
    traceAim = "own none";
#endif
    if (aim.target) {
        auto const lands = landsIn(aim.target->neighbor, aim.target->face);
#ifdef LAMIUM_PLACEMENT_TRACE
        auto const& n = aim.target->neighbor;
        auto const& c = aim.target->cell;
        traceAim = std::format("own {} takes {}/{} lands {} or {} allowed {} faceKept {} clicked {} heldBlock {}", traceTarget(*aim.target),
            static_cast<int>(takesHeld(source, at(n), held, aim.target->face)), static_cast<int>(takesHeld(source, at(c), held)),
            traceCell(lands.into), traceCell(lands.orInto), lands.allows(allowed), !region.face || aim.target->face == *region.face,
            placementTrace::blockText(source.getBlock(at(n))), held ? placementTrace::blockText(*held) : "none");
#endif
        if ((!region.face || aim.target->face == *region.face) && lands.allows(allowed)) {
            aim.target->cell = *lands.into;
            return atHalf(*aim.target, region.upper);
        }
    }
    auto target = placementTarget(region, eye, lookDirection(rotation.x, rotation.z), aim.limit, free,
        [&](overlay::Cell c) {
            auto const pos = at(c);
            auto const& block = source.getBlock(pos);
            return !block.getBlockType().canBeBuiltOver(block, source, pos) && !block.getBlockType().isInteractiveBlock();
        },
        std::nullopt,
        // The fallback fills the cell it chose: a click that may merge instead
        // (a slab's open top below a gap) leaves the gap empty.
        [&](overlay::Cell cell, overlay::Cell neighbor, unsigned char face) {
            auto const lands = landsIn(neighbor, face);
            return lands.into == cell && !lands.orInto && lands.allows(allowed);
        });
    if (target) target = atHalf(*target, region.upper);
    return target;
}
// The region a held press without one takes from where it aims now: it began in
// the air or on an interactive block, or the shape or height changed while it
// was held. Empty with no target of the game's own.
std::optional<RestrictionRegion> regionAtAim(Player& player) {
    auto& source = player.getDimensionBlockSource();
    auto const aim = aimOf(player, source);
    if (!aim.target) return std::nullopt;
    auto const& at = *aim.target;
    Block const* held = player.getSelectedItem().mBlock;
    bool const adds = held && !held->getBlockType().isSlabBlock()
        && takesHeld(source, BlockPos{at.neighbor.x, at.neighbor.y, at.neighbor.z}, held, at.face) == Takes::Yes;
    return regionAt(player, adds ? at.neighbor : at.cell, at.face, upperHalf(at.face, at.click[1]));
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
    bool upper = false; \
    try { \
        if (restricted(mPlayer, hand)) cell = firstCell(mPlayer, pos, face); \
        if (cell) clicked = &mPlayer.getDimensionBlockSource().getBlock(pos); \
        auto const& hit = mPlayer.getLevel().getHitResult(); \
        upper = upperHalf(face, hit.mType == HitResultType::Tile && hit.mBlock == pos ? hit.mPos.y - static_cast<float>(pos.y) : .5f); \
    } catch (...) { traceLog(caughtBudget, 20, "Placement restriction start threw"); cell.reset(); } \
    origin(pos, face, hand); \
    if (!cell) return; \
    try { \
        auto& source = mPlayer.getDimensionBlockSource(); \
        BlockPos const there{cell->x, cell->y, cell->z}; \
        if (there != pos && &source.getBlock(pos) != clicked && builtOver(source, there)) cell = overlay::Cell{pos.x, pos.y, pos.z}; \
        anchorPress(mPlayer, *cell, face, upper); \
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
    // Without a region yet, the cell whose change anchors the press: the block
    // the call placed, so a call Placement assist took or the pace held back
    // anchors nothing.
    std::optional<overlay::Cell> anchoring;
    Block const* before = nullptr;
    auto blockAt = [&](overlay::Cell c) { return &mPlayer.getDimensionBlockSource().getBlock(BlockPos{c.x, c.y, c.z}); };
    try {
        if (restricted(mPlayer, hand)) {
            region = current();
            if (!region && periodic::useButton().held) {
                region = regionAtAim(mPlayer);
                anchoring = region ? std::optional(region->anchor) : firstCell(mPlayer, pos, face);
                if (anchoring) before = blockAt(*anchoring);
            }
        }
        if (region) {
            auto const tick = tickOf(mPlayer);
            if (tick == spentTick && countsPieces(mPlayer.getSelectedItem().mBlock)) return;
            target = targetIn(mPlayer, *region);
            if (anchoring && target && target->cell != *anchoring) target.reset();
            if (target) spentTick = tick;
        }
    } catch (...) {
        traceLog(caughtBudget, 20, "Placement restriction target threw");
        region.reset();
        anchoring.reset();
    }
    if (!region) {
        // No target of the game's own (bridging into the air): vanilla places.
        origin(pos, face, hand, delayScale);
        if (!anchoring) return;
        try {
            if (blockAt(*anchoring) != before) anchorPress(mPlayer, *anchoring, face, upperHalf(face, .5f));
        } catch (...) { traceLog(caughtBudget, 20, "Placement restriction anchor threw"); }
        return;
    }
#ifdef LAMIUM_PLACEMENT_TRACE
    auto const traced = [&](bool placed) {
        try {
            auto const& a = region->anchor;
            auto text = std::format("L-15 mode {} anchor {},{},{} height {} upper {}; {}; chosen {}", static_cast<int>(region->mode), a.x, a.y,
                                    a.z, region->height, region->upper, traceAim, target ? traceTarget(*target) : "none");
            if (!placed && text == traceLast) return;
            placementTrace::note(text + (placed ? " -> placed" : " -> not placed"));
            traceLast = std::move(text);
        } catch (...) {} // Diagnostics must not replace the vanilla result.
    };
    if (!target) traced(false);
#endif
    if (!target) return; // nothing to place inside the region along the view
    bool called = false;
    try {
        auto const builtBefore = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        {
            AsTarget const aimed(mPlayer, *this, *target);
            called = true;
            origin(BlockPos{target->neighbor.x, target->neighbor.y, target->neighbor.z}, target->face, hand, delayScale);
        }
        if (anchoring && blockAt(*anchoring) != before) anchorPress(mPlayer, *anchoring, target->face, region->upper);
#ifdef LAMIUM_PLACEMENT_TRACE
        traced(static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime) != builtBefore);
#endif
        // For the in-game check: whether the redirected call places, and a
        // hold that stays without a placement for a second.
        auto const now = std::chrono::steady_clock::now();
        auto const after = static_cast<std::chrono::steady_clock::time_point const&>(mLastBuildTime);
        if (after != builtBefore) {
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
void reset() {
    std::lock_guard lock(mutex);
    anchor.reset();
    facesTimer.reset();
}
std::optional<RestrictionRegion> region() { return current(); }
std::optional<overlay::Cell> next(Player& player) {
    try {
        if (!restricted(player, HandSlot::Mainhand)) return std::nullopt;
        auto const region = current();
        auto const target = region ? targetIn(player, *region) : std::nullopt;
        return target ? std::optional(target->cell) : std::nullopt;
    } catch (...) {
        traceLog(caughtBudget, 20, "Placement restriction next cell threw");
        return std::nullopt;
    }
}
std::optional<std::pair<RestrictionRegion, float>> faces() {
    auto button = periodic::useButton();
    std::lock_guard lock(mutex);
    anchor.follow(button.held, button.press);
    double const now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    return facesTimer.at(anchor.region(), anchor.anchors(), now);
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
