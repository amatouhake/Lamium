#include "features/schematic/PlacementAssist.h"
#include "app/PlayerEye.h"
#include "features/schematic/AssistPlan.h"
#include "features/schematic/GhostCommon.h"
#include "features/schematic/GhostPick.h"
#include "features/schematic/PlacementAssistTrace.h"
#include "features/inventory/BringToHand.h"
#include "features/interaction/SneakInput.h"
#include "features/interaction/SneakPlacement.h"
#include "features/interaction/SwiftPlacement.h"
#include "features/interaction/SwiftPlacementHooks.h"
#include "app/Capabilities.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "ui/Toast.h"
#include "ui/Localization.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "ll/api/thread/ClientThreadExecutor.h"
#include "app/ClientThread.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/entity/components/ActorHeadRotationComponent.h"
#include "mc/deps/vanilla_components/ActorDataFlagComponent.h"
#include "mc/world/actor/ActorFlags.h"
#include "mc/network/LoopbackPacketSender.h"
#include "mc/network/MinecraftPacketIds.h"
#include "mc/network/packet/InventoryTransactionPacket.h"
#include "mc/network/packet/PlayerAuthInputPacket.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/SurvivalMode.h"
#include "mc/world/inventory/transaction/ItemUseInventoryTransaction.h"
#include "mc/world/item/HandSlot.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/phys/HitResult.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <tuple>
#include <utility>
#include <cmath>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace lamium::schematic::assist {
void placeNow();
void repeatPress();
void bringNow();
void finishStep();
namespace {
// Client thread only: the build calls, the use call, the auth input send and
// the queued placement all run there.
struct Pending {
    BlockPos cell, from;    // the cell placed into, and the neighbor clicked
    unsigned char face = 1; // the neighbor's face clicked
    Vec3 click;             // relative to the neighbor
    Look look;
    std::string item;
    short aux = 0;
    short matchAux = 0; // aux a carried stack is matched by (L-496)
    int dimension = 0;
    std::string wantName; // the ghost's block, read back later
    States wantStates;
    int authsFaked = 0;
    bool queued = false;
    // Auth inputs to let pass first: the block came into the hand by an
    // inventory transaction, and a placement sent at once was refused and
    // the slot put back (2026-11-28 run, to confirm by its log).
    int waitAuths = 0;
    bool swapped = false;
    // Still to come into the hand (bringNow); the item and its name for that.
    bool bring = false;
    ItemStack stack;
    std::string name;
    bool finish = false; // uses or more items follow the placement (L-437)
    // Sent sneaking: Sneak placement is on and the clicked neighbor opens
    // when used (maintainer 2026-11-30).
    bool sneak = false;
    bool faked() const { return look.faked || sneak; }
};
std::optional<Pending> pending;
// An auth input went out sneaking for a placement: the next one without it
// says the sneak ended, as a released key would.
bool sneakSent = false;
// An auth input went out standing for a use while the player sneaks: the
// next ordinary one says the sneak began again.
bool standSent = false;
// L-437: after the placement, the same press uses the block or places more
// into its cell until it is the ghost's. Each step waits until the block is
// seen to change; a block already there is never adjusted.
struct Finishing {
    BlockPos cell;
    int dimension = 0;
    std::string wantName, item, name;
    States wantStates;
    short aux = 0;
    short matchAux = 0;
    int waitAuths = 2, steps = 0, patience = 0, brings = 0;
    bool awaiting = false;
    // A use while the player sneaks (L-503): the next auth input says standing,
    // the use follows it, and the sneak goes on in the one after.
    bool stand = false, stood = false;
    bool addsOnly = false; // a block already there: more items, never a use
    std::string before; // the block as it was when the last step went out
};
std::optional<Finishing> finishing;
inline constexpr int finishSteps = 10, finishPatience = 8;
// Auth inputs after a swap or give. One was taken every time (L-440,
// 2026-12-01); the 4 before came from a swap made inside the game's item use,
// which sent no transaction (bringNow has fixed that).
inline constexpr int swapWait = 1;
// A bring while finishing a state (the held stack ran out) keeps the old
// wait: that path was not measured with the shorter one.
inline constexpr int finishBringWait = 4;
// After a press the assist took through `useItem`, the game still sends an
// item use in the air; the server answered it by resending the inventory,
// which undid a swap made a moment before (2026-11-28 trace). It is not sent.
bool dropAirUse = false;
// Normal inventory transactions sent: a swap that sent none was only on the
// client, and the server put the old item back (2026-11-28 trace).
int transactionsSent = 0;
// Placements read back a few auth inputs later (a held run makes several).
struct Sent {
    BlockPos cell;
    std::string wantName;
    States wantStates;
    int dimension = 0, wait = 0;
    BlockPos from;
    double reachToFrom = 0; // eye to the clicked neighbor's centre
    double reachToClick = 0, reachToCell = 0, pickRange = 0; // eye to the click point and the cell's centre; the game's reach
    bool swapped = false;
};
std::vector<Sent> sent;
#ifdef LAMIUM_ASSIST_TIMING
// L-440: where the time goes from a press to the block in the world.
namespace timing {
using Clock = std::chrono::steady_clock;
struct Run {
    Clock::time_point press{}, hand{}, sent{};
    int auths = 0, authsToSent = 0, authsAfterSent = 0, wait = -1;
    bool brought = false, swapped = false, faked = false;
    BlockPos cell;
    std::string want;
    States states;
    int dimension = 0;
};
std::optional<Run> run;   // a press until its placement leaves
std::vector<Run> waiting; // placements sent, until their block is seen
Clock::time_point lastSent{};
std::optional<Clock::time_point> finishStart;
double ms(Clock::time_point from, Clock::time_point to) { return std::chrono::duration<double, std::milli>(to - from).count(); }
void line(std::string const& text) { Runtime::instance().self().getLogger().info("Assist timing: {}", text); }
}
int swapWaitFor() {
    if (timing::run) timing::run->wait = swapWait;
    return swapWait;
}
#else
int swapWaitFor() { return swapWait; }
#endif
// Two seconds: an inventory-only block was seen reverted after the half
// second this used to wait, with no line logged (2026-11-28).
inline constexpr int readBackAfter = 40;
// The ghost and item the assist last could not place: a held button asks
// again every tick, and the answer stays the same until one changes.
struct Refused {
    BlockPos cell;
    std::string item;
    std::chrono::steady_clock::time_point at;
};
std::optional<Refused> refused;
// Asked again after this long: a block placed beside the ghost meanwhile may
// give it a face to be clicked from.
inline constexpr auto refusalKept = std::chrono::seconds(1);
// The look the server last got: it places with the auth input sent before the
// placement, not the client's newer rotation (L-265 first trace).
std::optional<Vec2> lastSentLook;
// A press the assist took: while the button stays held, vanilla's repeated
// build calls place nothing of their own (a held run put blocks the
// schematic does not have where no ghost was aimed). Ends with the press, or
// when no build call came for a moment (a press in the air ends unseen).
std::optional<std::chrono::steady_clock::time_point> pressTaken;
inline constexpr auto pressGap = std::chrono::milliseconds(400);
// A press the assist took and the button still held (ended by
// stopBuildBlock): the game repeats its build call only while its hit is in
// reach, so the assist repeats by itself (2026-11-28 trace).
bool holding = false;
// Auth inputs since the last try. Two ticks: 250 ms felt slow next to
// vanilla's held placement (2026-11-28). Counted, not timed: 100 ms checked
// once an auth input came out at 150-200 ms between placements (L-440).
int authsSinceTry = 0;
inline constexpr int repeatAuths = 2;
bool placing = false, installed = false;
ll::event::ListenerPtr exitListener;
// In a local world the integrated server calls the same game mode and packet
// functions on its own thread for its copy of the player. The hooks act on
// the client thread only: the client and the state above are never touched
// from there (as Edge Guard, L-406).

void log(std::string const& text) {
    static int lines = 0;
    if (++lines > 200) return;
    try { Runtime::instance().self().getLogger().info("Placement assist: {}", text); } catch (...) {}
}
bool on() {
    auto& runtime = Runtime::instance();
    auto const& s = runtime.snapshot()->schematic;
    return runtime.enabled() && s.enabled && s.placementAssist && versionSensitiveAllowed(capabilities::Id::PlacementAssist);
}
LocalPlayer* localPlayer();
// Why the last press was left to vanilla, for the trace.
char const* declined = "";
bool decline(char const* why) { declined = why; return false; }
// Whether the game's hit is no block the player can use: nothing, or a block
// or entity beyond the pick range (L-265: the press then reaches only the
// item use; traces 2026-11-28 saw blocks 30-68 and entities 21-25 away).
bool meetsNoBlock(HitResult const& hit, Player& actor) {
    auto* player = localPlayer();
    if (!player || static_cast<Player*>(player) != &actor) return false;
    if (hit.mType == HitResultType::NoHit || hit.mType == HitResultType::EntityOutOfRange) return true;
    if (hit.mIndirectHit) return false;
    double const ex = hit.mPos.x - hit.mStartPos.x, ey = hit.mPos.y - hit.mStartPos.y, ez = hit.mPos.z - hit.mStartPos.z;
    return std::sqrt(ex * ex + ey * ey + ez * ez) > player->getPickRange() + 1e-3;
}
#ifdef LAMIUM_ASSIST_TRACE
// L-265 research: a press that placed nothing and said nothing at some
// angles. Which call it reached, what the game hit and the ghost aimed at.
// The game calls stopBuildBlock every tick: a release is logged only after
// a logged press.
void tracePress(char const* call, bool taken) noexcept {
    static int lines = 0;
    static bool pressed = false; // a release is logged only after a logged press
    bool const release = std::string_view{call}.starts_with("stopBuildBlock");
    if (release && !pressed) return;
    pressed = !release;
    if (++lines > 3000) return;
    try {
        auto client = ll::service::getClientInstance();
        auto* player = client ? client->getLocalPlayer() : nullptr;
        if (!player) return;
        HitResult const& hit = client->getLatestHitResult();
        double const ex = hit.mPos.x - hit.mStartPos.x, ey = hit.mPos.y - hit.mStartPos.y, ez = hit.mPos.z - hit.mStartPos.z;
        auto ghost = ghosts::aimedGhost(*player, hit);
        Vec2 const rot = player->getRotation();
        Runtime::instance().self().getLogger().info(
            "Assist trace: {} taken={} why={} on={} hit={} indirect={} block={},{},{} face={} dist={:.2f} liquid={} pitch={:.1f} reach={:.1f} eye={:.2f},{:.2f},{:.2f} ghost={}",
            call, taken, taken ? "" : declined, on(), static_cast<int>(hit.mType), hit.mIndirectHit, hit.mBlock.x, hit.mBlock.y, hit.mBlock.z,
            static_cast<int>(hit.mFacing), std::sqrt(ex * ex + ey * ey + ez * ez), hit.mIsHitLiquid, rot.x, player->getPickRange(),
            playerEye(*player).x, playerEye(*player).y, playerEye(*player).z,
            ghost ? std::format("{},{},{}", ghost->cell.x, ghost->cell.y, ghost->cell.z) : std::string{"none"});
    } catch (...) {}
}
#define ASSIST_TRACE(call, taken) tracePress(call, taken)
#else
#define ASSIST_TRACE(call, taken) ((void)0)
#endif
LocalPlayer* localPlayer() {
    auto client = ll::service::getClientInstance();
    return client ? client->getLocalPlayer() : nullptr;
}
std::string nameOf(Block const& block) { return block.getBlockType().mNameInfo->mFullName->getString(); }
BlockPos step(BlockPos pos, unsigned char dir) {
    auto const& o = offsets[dir];
    return {pos.x + o[0], pos.y + o[1], pos.z + o[2]};
}
bool buildable(BlockSource& region, BlockPos const& pos) {
    Block const& block = region.getBlock(pos);
    return block.getBlockType().canBeBuiltOver(block, region, pos);
}
bool holds(Player& player, std::string const& item, short aux) {
    auto const& held = player.getSelectedItem();
    return !held.isNull() && held.getTypeName() == item && (aux < 0 || held.getAuxValue() == aux);
}
// The local player's rotation set to a look for one call (the block's own
// rule and the client's own placement read it), and put back after.
// The head turns with it: a trapdoor's facing followed neither the faked
// rotation nor the press (2026-11-30 run), so its rule reads another one.
class AsLook {
    Vec2 *rot = nullptr, *prev = nullptr;
    Vec2 was, prevWas;
    float* head = nullptr;
    float headWas = 0;

public:
    AsLook(Player& player, Look const& look) {
        auto& rotation = *player.mBuiltInComponents->mActorRotationComponent;
        rot = &*rotation.mRot;
        prev = &*rotation.mRotPrev;
        was = *rot;
        prevWas = *prev;
        *rot = *prev = Vec2{look.pitch, look.yaw};
        if (auto turned = player.getEntityContext().tryGetComponent<ActorHeadRotationComponent>()) {
            head = &turned->mYHeadRot;
            headWas = *head;
            *head = look.yaw;
        }
    }
    ~AsLook() {
        if (rot) *rot = was;
        if (prev) *prev = prevWas;
        if (head) *head = headWas;
    }
    AsLook(AsLook const&) = delete;
    AsLook& operator=(AsLook const&) = delete;
};
// The level's hit result and the game mode's build context as a fresh press
// on the chosen face and click, for the one buildBlock call (L-265 traces: a
// fresh press takes the click from the hit result; a held one did not).
class AsClicked {
    HitResult& hit;
    HitResult hitWas;
    GameMode& mode;
    GameMode::BuildContext contextWas;

public:
    AsClicked(Player& player, GameMode& m, Pending const& at)
        : hit(player.getLevel().getHitResult()), hitWas(hit), mode(m), contextWas(*m.mBuildContext) {
        hit.mType = HitResultType::Tile;
        hit.mBlock = at.from;
        hit.mFacing = at.face;
        hit.mPos = Vec3{static_cast<float>(at.from.x) + at.click.x, static_cast<float>(at.from.y) + at.click.y,
                        static_cast<float>(at.from.z) + at.click.z};
        hit.mIndirectHit = false;
        hit.mIsHitLiquid = false;
        mode.mBuildContext->mHasBuildDirection = false;
        mode.mBuildContext->mHasLastBuiltPosition = false;
        mode.mBuildContext->mInitialClickPos = hit.mPos;
    }
    ~AsClicked() {
        hit = hitWas;
        *mode.mBuildContext = contextWas;
    }
    AsClicked(AsClicked const&) = delete;
    AsClicked& operator=(AsClicked const&) = delete;
};
// The local player sneaks (or stands) for one call, by the actor flag and the move input
// (the client's own use follows the latter: without it a repeater clicked to
// place against was used here, L-503), and Sneak placement is bypassed; all
// put back after, whatever happens in between.
class AsSneak {
    ActorDataFlagComponent* flags = nullptr;
    bool was = false;
    interaction::SneakInput const input;
    static constexpr size_t bit = static_cast<size_t>(ActorFlags::Sneaking);

public:
    AsSneak(Player& player, bool sneak) : input(true, sneak) {
        interaction::sneakPlacement::bypass(true);
        if (auto found = player.getEntityContext().tryGetComponent<ActorDataFlagComponent>()) {
            flags = &*found;
            was = flags->mValue.test(bit);
            flags->mValue.set(bit, sneak);
        }
    }
    ~AsSneak() {
        if (flags) flags->mValue.set(bit, was);
        interaction::sneakPlacement::bypass(false);
    }
    AsSneak(AsSneak const&) = delete;
    AsSneak& operator=(AsSneak const&) = delete;
};

void toast(char const* key, std::string const& block) {
    try { ui::showMessageToast(ui::translated(key, block), 2.0); } catch (...) {}
}
// What was counted goes to the log: a candle placed, broken and placed
// again said "not enough" with enough carried (2026-11-30 run).
void notEnough(LocalPlayer& player, std::string const& name, std::string const& item, short aux, int inCell, int wanted) {
    log(std::format("not enough {} (aux {}): {} carried with that data value, {} with any; {} of {} in the cell", item, aux,
                    inventory::carriedCount(player, item, aux), inventory::carriedCount(player, item, -1), inCell, wanted));
    try { ui::showMessageToast(ui::translated("schematic.assist.notEnough", name, inCell, wanted), 2.0); } catch (...) {}
}
std::string stateText(std::string const& name, States const& states) {
    std::string out = name;
    for (auto const& [k, v] : states) out += ";" + k + "=" + v;
    return out;
}

// What a press now would do: the ghost it aims at and whether and how that
// ghost can be placed. No side effects, so the aim shown before a press
// (L-265) and the press itself decide alike.
struct Plan {
    enum Verdict { NoGhost, RealBlock, NoItem, SecondHalf, InTheWay, NoWay, AddMore, Placeable } verdict = NoGhost;
    // Why NoWay, for its toast: nothing to click, out of reach, no support
    // where the state would match, or no click gives the state.
    enum Why { State, NoNeighbor, TooFar, NoSupport } why = State;
    std::optional<ghosts::GhostAt> ghost;
    BlockPos cell;
    Block const* want = nullptr;
    ItemStack stack;
    std::string item, name, wantName, difference;
    short aux = 0;
    short matchAux = 0; // aux a carried stack is matched by (L-496)
    States wantStates;
    std::optional<Candidate> chosen;
    int carried = 0, inCell = 0, wanted = 1; // AddMore: carried, and items in the cell against the ghost's
    bool sneak = false; // the chosen neighbor opens when used: sent sneaking (Sneak placement)
    bool finish = false;
};
// The aim shown each auth input remembers a ghost no candidate placed for a
// moment instead of asking every candidate again each tick (rule 9). A
// press always asks.
struct NoWayMemo {
    int dimension = 0;
    BlockPos cell;
    std::string item;
    short aux = 0;
    short matchAux = 0;
    bool sneaking = false;
    std::chrono::steady_clock::time_point at;
};
std::optional<NoWayMemo> noWayMemo;
inline constexpr auto noWayKept = std::chrono::milliseconds(250);
// `explain`: the NoWay reason for the log (a press); the aim shown each
// auth input leaves it out and may use the memo.
Plan planFor(LocalPlayer& player, HitResult const& hit, bool explain) {
    Plan plan;
    auto& region = player.getDimensionBlockSource();
    // A neighbor that opens or toggles when used is clicked only while
    // sneaking, or with Sneak placement on, sent sneaking for that placement.
    // Held in flight, the key counts too, but Sneak placement still sends it.
    bool const flagged = player.isSneaking();
    bool const sneaking = flagged || interaction::sneakHeld();
    bool const sneakPlace = !flagged && interaction::sneakPlacement::sneakForUse(false).value_or(false);
    auto clickableAround = [&](BlockPos const& cell) {
        std::array<bool, 6> out{};
        for (unsigned char dir = 0; dir < 6; ++dir) {
            BlockPos const at = step(cell, dir);
            out[dir] = !buildable(region, at) && (sneaking || sneakPlace || !region.getBlock(at).getBlockType().isInteractiveBlock());
        }
        return out;
    };
    // The ghost under the crosshair, the first on the ray, never one behind
    // it (maintainer 2026-11-28); with shrunk ghosts the ray reaches an inner
    // one between them. An unplaceable one is shown red, not walked past.
    plan.ghost = ghosts::aimedGhost(player, hit);
    if (!plan.ghost || !plan.ghost->block) return plan;
    Block const& want = *plan.ghost->block;
    plan.want = &want;
    plan.cell = BlockPos{plan.ghost->cell.x, plan.ghost->cell.y, plan.ghost->cell.z};
    plan.verdict = Plan::RealBlock;
    if (!buildable(region, plan.cell)) {
        // A block already there is never used, but one that lacks items (a
        // candle short, one slab) takes more (maintainer 2026-11-30).
        Block const& there = region.getBlock(plan.cell);
        std::string const thereName = nameOf(there);
        States const thereStates = ghosts::blockStates(there);
        plan.wantName = nameOf(want);
        plan.wantStates = ghosts::blockStates(want);
        if (nextFinish(thereName, thereStates, plan.wantName, plan.wantStates).kind != FinishStep::Add) return plan;
        plan.stack = ghosts::ghostItem(want);
        if (plan.stack.isNull()) return plan;
        plan.item = plan.stack.getTypeName();
        plan.aux = plan.stack.getAuxValue();
        plan.matchAux = inventory::matchAux(player, plan.item, plan.aux);
        plan.name = ghosts::describe(want, plan.item).name;
        std::tie(plan.inCell, plan.wanted) = itemsInCell(thereName, thereStates, plan.wantName, plan.wantStates);
        plan.carried = player.isCreative() ? plan.wanted : inventory::carriedCount(player, plan.item, plan.matchAux);
        plan.verdict = Plan::AddMore;
        return plan;
    }
    plan.verdict = Plan::NoItem;
    plan.stack = ghosts::ghostItem(want);
    if (plan.stack.isNull()) return plan; // fire, water: nothing to place by hand
    plan.item = plan.stack.getTypeName();
    plan.aux = plan.stack.getAuxValue();
    plan.matchAux = inventory::matchAux(player, plan.item, plan.aux);
    plan.name = ghosts::describe(want, plan.item).name;
    // A second half (a door's top, a bed's head) comes with its first.
    plan.verdict = Plan::SecondHalf;
    if (ghosts::describe(want, plan.item).perBlock == 0) return plan;
    // The player's own body in the cell: the game would not place there.
    plan.verdict = Plan::InTheWay;
    // One without collision (redstone dust, a torch) goes where one stands.
    AABB const shape = want.getBlockType().getCollisionShape(want, region, plan.cell, {});
    if (auto const& body = player.getAABB();
        collides({shape.min.x, shape.min.y, shape.min.z}, {shape.max.x, shape.max.y, shape.max.z})
        && reachesInto({body.min.x, body.min.y, body.min.z}, {body.max.x, body.max.y, body.max.z}, {plan.cell.x, plan.cell.y, plan.cell.z}))
        return plan;
    // Asked of the ghost's own item before the hand changes: nothing
    // switches where nothing places. An item that is no block (a door, a
    // sign) asks the ghost's own block type.
    int const dimension = static_cast<int>(player.getDimensionId());
    auto const now = std::chrono::steady_clock::now();
    if (!explain && noWayMemo && noWayMemo->dimension == dimension && noWayMemo->cell == plan.cell && noWayMemo->item == plan.item
        && noWayMemo->aux == plan.aux && noWayMemo->sneaking == sneaking && now - noWayMemo->at < noWayKept) {
        plan.verdict = Plan::NoWay;
        return plan;
    }
    Block const* placed = plan.stack.mBlock ? plan.stack.mBlock : &want;
    std::array<bool, 6> const clickable = clickableAround(plan.cell);
    Vec2 const rot = lastSentLook.value_or(player.getRotation());
    plan.wantName = nameOf(want);
    plan.wantStates = ghosts::blockStates(want);
    Vec3 const eyePos = playerEye(player);
    std::array<double, 3> const eye{eyePos.x, eyePos.y, eyePos.z};
    double const reach = player.getPickRange();
    bool outOfReach = false, inReach = false, noSupport = false;
    for (Candidate const& c : candidates(clickable, rot.x, rot.y)) {
        BlockPos const neighbor = step(plan.cell, c.dir);
        if (!clickInReach(eye, {neighbor.x, neighbor.y, neighbor.z}, c.click, reach)) {
            outOfReach = true;
            continue;
        }
        inReach = true;
        Vec3 const click{c.click[0], c.click[1], c.click[2]};
        Block const* predicted = nullptr;
        {
            AsLook const look(player, c.look);
            predicted = &placed->getBlockType().getPlacementBlock(player, plan.cell, c.face, click, plan.aux);
        }
        std::string const predictedName = nameOf(*predicted);
        States const predictedStates = ghosts::blockStates(*predicted);
        if (placesFirst(predictedName, predictedStates, plan.wantName, plan.wantStates)) {
            // A door or a torch needs its support: the state can match while
            // the game would not place it here at all (L-438).
            if (!predicted->getBlockType().mayPlace(region, plan.cell, c.face)) {
                noSupport = true;
                if (explain && plan.difference.empty()) plan.difference = predictedName + " may not stand here";
                continue;
            }
            bool const uses = usesAfter(predictedName, predictedStates, plan.wantName, plan.wantStates);
            plan.chosen = c;
            plan.sneak = sneakPlace && region.getBlock(neighbor).getBlockType().isInteractiveBlock();
            plan.finish = uses || moreItems(predictedName, predictedStates, plan.wantName, plan.wantStates) > 0;
            plan.verdict = Plan::Placeable;
            return plan;
        }
        if (explain && plan.difference.empty())
            plan.difference = !sameBlockKind(predictedName, plan.wantName) ? predictedName : firstDifference(predictedStates, plan.wantStates);
    }
    plan.verdict = Plan::NoWay;
    plan.why = !inReach ? (outOfReach ? Plan::TooFar : Plan::NoNeighbor) : noSupport ? Plan::NoSupport : Plan::State;
    noWayMemo = NoWayMemo{dimension, plan.cell, plan.item, plan.aux, plan.matchAux, sneaking, now};
    if (!explain) return plan;
    std::string around;
    for (unsigned char dir = 0; dir < 6; ++dir)
        around += std::format("{}{}{}", dir ? ", " : "", nameOf(region.getBlock(step(plan.cell, dir))), clickable[dir] ? "" : " (no)");
    if (plan.difference.empty())
        plan.difference = (outOfReach ? std::format("no click within reach {:.2f} among ", reach) : std::string{"no neighbor to click among "})
            + around;
    else plan.difference += "; neighbors " + around;
    return plan;
}

// Whether the assist takes this press. Called from vanilla's build and use
// calls; the placement itself is queued. Whatever the hand holds: a tool or
// food is used by looking off the ghost (maintainer 2026-11-28, once ghosts
// could be shrunk; switching back after breaking a wrong block was a chore).
bool takePress(Player& actor) noexcept {
    declined = "";
    // The count restarts with a try that does something. The game's own
    // repeated build call while held mostly finds the block just placed:
    // restarting there put 200 ms between placements (L-440, 2026-12-01).
    int const counted = std::exchange(authsSinceTry, 0);
    auto idle = [&] { authsSinceTry = counted; return true; };
    try {
        auto client = ll::service::getClientInstance();
        auto* player = client ? client->getLocalPlayer() : nullptr;
        if (placing || !player || static_cast<Player*>(player) != &actor || !on()) return decline(placing ? "placing" : "off");
        auto const now = std::chrono::steady_clock::now();
        bool const held = pressTaken && now - *pressTaken < pressGap;
        if (pending || finishing) {
            pressTaken = now;
            return idle(); // one placement at a time; a held button tries again
        }
        Plan const plan = planFor(*player, client->getLatestHitResult(), true);
        if (plan.verdict == Plan::AddMore) {
            pressTaken = now;
            if (held && refused && refused->cell == plan.cell && now - refused->at < refusalKept) return true;
            if (plan.carried <= 0) {
                notEnough(*player, plan.name, plan.item, plan.aux, plan.inCell, plan.wanted);
                refused = Refused{plan.cell, plan.item, now};
                return true;
            }
            refused.reset();
            finishing = Finishing{plan.cell, static_cast<int>(player->getDimensionId()), plan.wantName, plan.item, plan.name,
                                  plan.wantStates, plan.aux, plan.matchAux};
            finishing->addsOnly = true;
            finishing->waitAuths = 0;
            return true;
        }
        // A ghost with nothing to place by hand (water, fire) counts as no
        // ghost (maintainer 2026-11-29), and a real block in the ghost's cell
        // stays the player's: a press handed to vanilla leaves the hold
        // vanilla's; within a hold the assist took, nothing vanilla places.
        if (plan.verdict == Plan::NoGhost || plan.verdict == Plan::NoItem || plan.verdict == Plan::RealBlock) {
            if (!held)
                return decline(plan.verdict == Plan::NoGhost ? "no ghost aimed"
                               : plan.verdict == Plan::NoItem ? "no item" : "real block in the ghost's cell");
            pressTaken = now;
            return idle();
        }
        pressTaken = now;
        BlockPos const cell = plan.cell;
        // Held, a refusal is said once a second; a fresh press says it again
        // (a quick second press said nothing, 2026-11-30 run).
        if (held && refused && refused->cell == cell && (refused->item == plan.item || refused->item.empty()) && now - refused->at < refusalKept)
            return true;
        auto refuse = [&](char const* key) {
            toast(key, plan.name);
            refused = Refused{cell, plan.item, now};
            return true;
        };
        if (plan.verdict == Plan::SecondHalf) return refuse("schematic.assist.secondHalf");
        if (plan.verdict == Plan::InTheWay) return refuse("schematic.assist.inTheWay");
        if (plan.verdict == Plan::NoWay) {
            log(std::format("cannot place {} at {},{},{}: {}", plan.wantName, cell.x, cell.y, cell.z, plan.difference));
            return refuse(plan.why == Plan::NoNeighbor ? "schematic.assist.noNeighbor"
                          : plan.why == Plan::TooFar   ? "schematic.assist.tooFar"
                          : plan.why == Plan::NoSupport ? "schematic.assist.noSupport"
                                                        : "schematic.assist.noWay");
        }
        std::string const& item = plan.item;
        short const aux = plan.aux;
        short const match = plan.matchAux;
        Candidate const& c = *plan.chosen;
        Vec3 const click{c.click[0], c.click[1], c.click[2]};
        refused.reset();
        pending = Pending{cell, step(cell, c.dir), c.face, click, c.look, item, aux, match, static_cast<int>(player->getDimensionId()),
                          plan.wantName, plan.wantStates};
        pending->finish = plan.finish;
        pending->name = plan.name;
        pending->sneak = plan.sneak;
#ifdef LAMIUM_ASSIST_TIMING
        timing::run = timing::Run{now, {}, {}, 0, 0, 0, -1, !holds(*player, item, match), false, pending->faked(), cell, plan.wantName,
                                  plan.wantStates, static_cast<int>(player->getDimensionId())};
#endif
        // The block comes into the hand on the next tick, not inside the
        // game's input call: a swap made there sent no transaction, every
        // time in the 2026-11-28 trace, and lived only on the client.
        if (!holds(*player, item, match)) {
            pending->bring = true;
            pending->stack = plan.stack;
            pending->name = plan.name;
            ll::thread::ClientThreadExecutor::getDefault().execute([] { bringNow(); });
            return true;
        }
        if (!pending->faked()) {
            pending->queued = true;
            ll::thread::ClientThreadExecutor::getDefault().execute([] { placeNow(); });
        }
        return true;
    } catch (...) { return decline("exception"); }
}
// The aim shown before a press, from the client thread each auth input and
// read by the ghost pass (any thread).
std::mutex aimLock;
std::optional<Aim> aimNow;
void updateAim() noexcept {
    std::optional<Aim> next;
    try {
        auto client = ll::service::getClientInstance();
        auto* player = client ? client->getLocalPlayer() : nullptr;
        if (player && on() && !placing) {
            Plan const plan = planFor(*player, client->getLatestHitResult(), false);
            if (plan.ghost && plan.want && plan.verdict != Plan::RealBlock) {
                // AddMore: white while one more is carried.
                Aim aim;
                aim.dimension = static_cast<int>(player->getDimensionId());
                for (int k = 0; k < 3; ++k) { aim.low[k] = plan.ghost->low[k]; aim.high[k] = plan.ghost->high[k]; }
                aim.cell[0] = plan.ghost->cell.x, aim.cell[1] = plan.ghost->cell.y, aim.cell[2] = plan.ghost->cell.z;
                aim.block = plan.ghost->block;
                bool const inHand = plan.verdict == Plan::Placeable
                    && (holds(*player, plan.item, plan.matchAux) || inventory::carried(*player, plan.item, plan.matchAux)
                        || (player->isCreative() && versionSensitiveAllowed(capabilities::Id::SchematicCreativePick)));
                aim.placeable = inHand || (plan.verdict == Plan::AddMore && plan.carried > 0);
                next = aim;
            }
        }
    } catch (...) { next.reset(); }
    std::lock_guard lock(aimLock);
    aimNow = next;
}
}
// Sends the pending placement. Queued to the client thread after the auth
// input that carried its look (or at once when nothing is faked).
void placeNow() {
    try {
        if (!pending) return;
        Pending const at = *pending;
        auto* player = localPlayer();
        GameMode* mode = player ? player->mGameMode.get() : nullptr;
        if (!player || !mode || static_cast<int>(player->getDimensionId()) != at.dimension || !on() || !holds(*player, at.item, at.matchAux)) {
            pending.reset();
            return;
        }
        if (!at.sneak && !player->isSneaking() && interaction::sneakHeld())
            log(std::format("placing at {},{},{} with the sneak key held, the player's flag off", at.cell.x, at.cell.y, at.cell.z));
        bool built = false;
        placing = true;
        try {
            // Sent sneaking: the client's own use runs sneaking too, so the
            // neighbor is not opened here, and Sneak placement leaves it alone.
            std::optional<AsSneak> const sneaking = at.sneak ? std::optional<AsSneak>(std::in_place, *player, true) : std::nullopt;
            AsLook const look(*player, at.look);
            AsClicked const clicked(*player, *mode, at);
            built = mode->buildBlock(at.from, at.face, HandSlot::Mainhand, false);
        } catch (...) {}
        placing = false;
        bool const left = !pending; // the Place transaction went out
        if (pending) log(std::format("no placement left for {},{},{} (buildBlock {})", at.cell.x, at.cell.y, at.cell.z, built));
        pending.reset();
        if (left && at.finish) {
            finishing = Finishing{at.cell, at.dimension, at.wantName, at.item, at.name, at.wantStates, at.aux, at.matchAux};
#ifdef LAMIUM_ASSIST_TIMING
            timing::finishStart = timing::Clock::now();
#endif
        }
        Vec3 const eye = playerEye(*player);
        auto distance = [&](double x, double y, double z) {
            return std::sqrt((x - eye.x) * (x - eye.x) + (y - eye.y) * (y - eye.y) + (z - eye.z) * (z - eye.z));
        };
        if (sent.size() < 16)
            sent.push_back({at.cell, at.wantName, at.wantStates, at.dimension, readBackAfter, at.from,
                            distance(at.from.x + .5, at.from.y + .5, at.from.z + .5),
                            distance(at.from.x + at.click.x, at.from.y + at.click.y, at.from.z + at.click.z),
                            distance(at.cell.x + .5, at.cell.y + .5, at.cell.z + .5), player->getPickRange(), at.swapped});
    } catch (...) {
        interaction::sneakPlacement::bypass(false);
        placing = false;
        pending.reset();
    }
}
// Brings the pending placement's block into the hand, a tick after the
// press. A swap or give is placed a few auth inputs later; one that sent no
// transaction is undone by the move and refused with a toast.
void bringNow() {
    try {
        if (!pending || !pending->bring) return;
        auto* player = localPlayer();
        if (!player || static_cast<int>(player->getDimensionId()) != pending->dimension || !on()) {
            pending.reset();
            return;
        }
        auto refuse = [&](char const* key) {
            toast(key, pending->name);
            refused = Refused{pending->cell, pending->item, std::chrono::steady_clock::now()};
            pending.reset();
        };
        int const selectedWas = player->mInventory->mSelected, sentBefore = transactionsSent;
        bool given = false;
        int slot = inventory::bringToHand(*player, pending->item, pending->matchAux);
        if (slot < 0 && player->isCreative() && versionSensitiveAllowed(capabilities::Id::SchematicCreativePick)) {
            slot = inventory::giveToHand(*player, pending->stack);
            given = slot >= 0;
        }
        if (slot < 0 || !holds(*player, pending->item, pending->matchAux)) {
            bool const carried = inventory::carried(*player, pending->item, pending->matchAux);
            log(std::format("{} (aux {}, match {}) not brought into the hand (slot {}, {})", pending->item, pending->aux,
                            pending->matchAux, slot, carried ? "carried" : "not carried"));
            return refuse(carried ? "schematic.assist.notBrought" : "schematic.assist.notCarried");
        }
        // A swap into the selected slot or a creative give goes as a transaction.
        bool const swapped = given || slot == selectedWas;
#ifdef LAMIUM_ASSIST_TRACE
        trace::line(std::format("brought {} into slot {} ({})", pending->item, slot, given ? "give" : swapped ? "swap" : "select").c_str());
#endif
        if (swapped && transactionsSent == sentBefore) {
            log(std::format("{} came into slot {} without a transaction sent; not placed", pending->item, slot));
            return refuse("schematic.assist.notBrought");
        }
        pending->bring = false;
        pending->swapped = swapped;
        pending->authsFaked = 0;
#ifdef LAMIUM_ASSIST_TIMING
        if (timing::run) { timing::run->hand = timing::Clock::now(); timing::run->swapped = swapped; }
#endif
        if (swapped) pending->waitAuths = swapWaitFor();
        else if (!pending->faked()) {
            pending->queued = true;
            placeNow();
        }
    } catch (...) { pending.reset(); }
}
// One step of finishing the placed block (L-437), queued from the auth
// input: reads the cell, waits while the last step is not seen, then uses
// the block or places one more into it with the held item.
void finishStep() {
    try {
        if (!finishing || pending || placing) return;
        Finishing& f = *finishing;
        auto* player = localPlayer();
        GameMode* mode = player ? player->mGameMode.get() : nullptr;
        if (!player || !mode || static_cast<int>(player->getDimensionId()) != f.dimension || !on()) {
            finishing.reset();
            return;
        }
        auto stuck = [&](std::string const& why) {
            log(std::format("could not finish {} at {},{},{}: {}", f.wantName, f.cell.x, f.cell.y, f.cell.z, why));
            toast("schematic.assist.notFinished", f.name);
            refused = Refused{f.cell, "", std::chrono::steady_clock::now()};
            finishing.reset();
        };
        Block const& block = player->getDimensionBlockSource().getBlock(f.cell);
        std::string const name = nameOf(block);
        States const states = ghosts::blockStates(block);
        std::string const now = stateText(name, states);
        if (f.awaiting) {
            if (now == f.before) {
                if (--f.patience > 0) return;
                return stuck("the last step was not taken");
            }
            f.awaiting = false;
        }
        FinishStep const next = nextFinish(name, states, f.wantName, f.wantStates);
        if (next.kind == FinishStep::Done || (f.addsOnly && next.kind == FinishStep::Use)) {
#ifdef LAMIUM_ASSIST_TIMING
            if (timing::finishStart)
                timing::line(std::format("finished {} at {},{},{} in {:.0f} ms after its placement left, {} steps", f.wantName, f.cell.x, f.cell.y,
                                         f.cell.z, timing::ms(*timing::finishStart, timing::Clock::now()), f.steps));
            timing::finishStart.reset();
#endif
            finishing.reset();
            return;
        }
        if (next.kind == FinishStep::Stuck) return stuck(std::format("holds {}", now));
        if (++f.steps > finishSteps) return stuck("too many steps");
        if (next.kind == FinishStep::Add && !holds(*player, f.item, f.matchAux)) {
            // The held stack ran out: the rest comes from the inventory, and
            // what is not carried is left for a later press (L-437).
            if (!inventory::carried(*player, f.item, f.matchAux)) {
                auto const [inCell, wanted] = itemsInCell(name, states, f.wantName, f.wantStates);
                notEnough(*player, f.name, f.item, f.aux, inCell, wanted);
                finishing.reset();
                return;
            }
            if (++f.brings > 3 || inventory::bringToHand(*player, f.item, f.matchAux) < 0 || !holds(*player, f.item, f.matchAux))
                return stuck("the item could not be brought into the hand");
            f.waitAuths = finishBringWait;
            --f.steps;
            return;
        }
        // A sneaking use would place on the block instead: the server first
        // gets one auth input that says standing (maintainer 2026-12-28).
        bool const standing = next.kind == FinishStep::Use && (player->isSneaking() || interaction::sneakHeld());
        if (standing && !f.stood) {
            f.stand = true;
            --f.steps;
            return;
        }
        f.stand = f.stood = false;
        // A use clicks the face toward the eye; one more goes on the face the
        // plan names, at the cell's middle height.
        unsigned char face = next.face;
        if (next.kind == FinishStep::Use) {
            Vec3 const eye = playerEye(*player);
            double const d[3] = {eye.x - (f.cell.x + .5), eye.y - (f.cell.y + .5), eye.z - (f.cell.z + .5)};
            int axis = std::abs(d[0]) >= std::abs(d[1]) ? (std::abs(d[0]) >= std::abs(d[2]) ? 0 : 2) : (std::abs(d[1]) >= std::abs(d[2]) ? 1 : 2);
            face = static_cast<unsigned char>(axis == 1 ? (d[1] < 0 ? 0 : 1) : axis == 2 ? (d[2] < 0 ? 2 : 3) : (d[0] < 0 ? 4 : 5));
        }
        auto const at = face <= 1 ? std::array<float, 3>{0.5f, 0.5f, 0.5f} : clickOn(face, 0.5f);
        Pending click;
        click.from = f.cell;
        click.face = face;
        click.click = Vec3{at[0], at[1], at[2]};
        f.awaiting = true;
        f.before = now;
        f.patience = finishPatience;
        placing = true;
        // Each step reaches the block as the player's own click: Sneak
        // placement held a use and sent it sneaking (placing on the block),
        // and held a candle added onto a candle, which it counts as opening.
        interaction::sneakPlacement::bypass(true);
        try {
            std::optional<AsSneak> const stand = standing ? std::optional<AsSneak>(std::in_place, *player, false) : std::nullopt;
            AsClicked const clicked(*player, *mode, click);
            mode->buildBlock(f.cell, face, HandSlot::Mainhand, false);
        } catch (...) {}
        interaction::sneakPlacement::bypass(false);
        placing = false;
    } catch (...) {
        interaction::sneakPlacement::bypass(false);
        placing = false;
        finishing.reset();
    }
}
// The button still held after a press the assist took: aims again from the
// crosshair now and places as a new press would (queued from the auth input).
void repeatPress() {
    try {
        auto* player = localPlayer();
        if (!holding || pending || finishing || placing || !player) return;
        [[maybe_unused]] bool const taken = takePress(*player);
        ASSIST_TRACE("repeat (held)", taken);
    } catch (...) {}
}
namespace {
using AuthInput = PlayerAuthInputPacketPayload::InputData;
void setFlag(PlayerAuthInputPacket& auth, AuthInput flag, bool value) { auth.mInputData->mContainer.set(static_cast<size_t>(flag), value); }
bool hasFlag(PlayerAuthInputPacket& auth, AuthInput flag) { return auth.mInputData->mContainer.test(static_cast<size_t>(flag)); }
// The auth input says the pending look; the move input is turned with it so
// the movement stays the same (L-265 fifth trace).
void fakeLook(PlayerAuthInputPacket& auth, Look const& look) {
    float const realYaw = auth.mRot->y;
    auto turn = [&](Vec2& v) {
        Move const m = turnedMove({v.x, v.z}, realYaw, look.yaw);
        v = Vec2{m.strafe, m.forward};
    };
    turn(*auth.mMove);
    turn(*auth.mRawMoveVector);
    turn(*auth.mAnalogMoveVector);
    bool const keyed = hasFlag(auth, AuthInput::Up) || hasFlag(auth, AuthInput::Down) || hasFlag(auth, AuthInput::Left)
                    || hasFlag(auth, AuthInput::Right);
    bool const diagonals = hasFlag(auth, AuthInput::UpLeft) || hasFlag(auth, AuthInput::UpRight)
                        || hasFlag(auth, AuthInput::DownLeft) || hasFlag(auth, AuthInput::DownRight);
    if (keyed || diagonals) {
        Keys const k = keysOf({auth.mMove->x, auth.mMove->z});
        setFlag(auth, AuthInput::Up, k.up);
        setFlag(auth, AuthInput::Down, k.down);
        setFlag(auth, AuthInput::Left, k.left);
        setFlag(auth, AuthInput::Right, k.right);
        setFlag(auth, AuthInput::UpLeft, diagonals && k.up && k.left);
        setFlag(auth, AuthInput::UpRight, diagonals && k.up && k.right);
        setFlag(auth, AuthInput::DownLeft, diagonals && k.down && k.left);
        setFlag(auth, AuthInput::DownRight, diagonals && k.down && k.right);
    }
    *auth.mRot = Vec2{look.pitch, look.yaw};
    auth.mYHeadRot = look.yaw;
    *auth.mInteractRotation = Vec2{look.pitch, look.yaw};
    auto const view = viewOf(look.pitch, look.yaw);
    *auth.mCameraOrientation = Vec3{view[0], view[1], view[2]};
}
// The auth input says the player sneaks, starting it if the last did not.
void sneakIn(PlayerAuthInputPacket& auth) {
    if (hasFlag(auth, AuthInput::Sneaking)) return;
    setFlag(auth, AuthInput::Sneaking, true);
    setFlag(auth, AuthInput::SneakDown, true);
    if (!sneakSent) setFlag(auth, AuthInput::StartSneaking, true);
    sneakSent = true;
}
// The auth input says the player stands, ending the sneak if the last did not.
void standIn(PlayerAuthInputPacket& auth) {
    bool const sneaking = hasFlag(auth, AuthInput::Sneaking);
    setFlag(auth, AuthInput::SneakDown, false); // held in flight without Sneaking
    if (!sneaking) return;
    setFlag(auth, AuthInput::Sneaking, false);
    setFlag(auth, AuthInput::StartSneaking, false);
    if (!standSent) setFlag(auth, AuthInput::StopSneaking, true);
    standSent = true;
}
#ifdef LAMIUM_ASSIST_TIMING
// Each auth input: a sent placement whose block now stands is logged with
// its times; one not seen in 40 auth inputs is logged as such.
void timingCheck() {
    if (timing::run) ++timing::run->auths;
    if (timing::waiting.empty()) return;
    auto* player = localPlayer();
    auto const now = timing::Clock::now();
    for (auto it = timing::waiting.begin(); it != timing::waiting.end();) {
        ++it->authsAfterSent;
        bool seen = false;
        if (player && static_cast<int>(player->getDimensionId()) == it->dimension) {
            Block const& block = player->getDimensionBlockSource().getBlock(it->cell);
            seen = placesAs(nameOf(block), ghosts::blockStates(block), it->want, it->states);
        }
        if (!seen && it->authsAfterSent < 40) { ++it; continue; }
        std::string const hand = !it->brought ? std::string{"in hand"}
            : std::format("{:.0f} ms, {}{}", timing::ms(it->press, it->hand), it->swapped ? "swap" : "select",
                          it->swapped ? std::format(", wait {}", it->wait) : std::string{});
        timing::line(std::format("{} at {},{},{}: hand {}; sent {:.0f} ms ({} auths{}); {}", it->want, it->cell.x, it->cell.y, it->cell.z, hand,
                                 timing::ms(it->press, it->sent), it->authsToSent, it->faked ? ", faked look" : "",
                                 seen ? std::format("seen {:.0f} ms ({} auths after sending)", timing::ms(it->press, now), it->authsAfterSent)
                                      : std::string{"not seen after 40 auths"}));
        it = timing::waiting.erase(it);
    }
}
#endif
void readBack() {
    if (sent.empty()) return;
    try {
        auto* player = localPlayer();
        for (auto it = sent.begin(); it != sent.end();) {
            if (--it->wait > 0) { ++it; continue; }
            if (player && static_cast<int>(player->getDimensionId()) == it->dimension) {
                Block const& now = player->getDimensionBlockSource().getBlock(it->cell);
                std::string const name = nameOf(now);
                States const states = ghosts::blockStates(now);
                bool const placed = placesAs(name, states, it->wantName, it->wantStates);
                // Eye to the clicked neighbor's centre, the click point and
                // the cell's centre, against the game's reach: where the
                // server's limit lies (L-265).
                auto const distances = std::format("from the eye: neighbor {:.2f}, click {:.2f}, cell {:.2f}; reach {:.2f}", it->reachToFrom,
                                                   it->reachToClick, it->reachToCell, it->pickRange);
                if (!placed) {
                    // Not asked again while the button stays held.
                    refused = Refused{it->cell, "", std::chrono::steady_clock::now()};
                    log(std::format("{},{},{} holds {} after the placement, not the ghost's {} ({}; clicked {},{},{}; {}{})",
                                    it->cell.x, it->cell.y, it->cell.z, name, it->wantName,
                                    sameBlockKind(name, it->wantName) ? firstDifference(states, it->wantStates) : "other block", it->from.x,
                                    it->from.y, it->from.z, distances, it->swapped ? "; after a swap" : ""));
                }
#ifdef LAMIUM_ASSIST_TRACE
                else
                    trace::line(std::format("placed {} at {},{},{} ({}{})", it->wantName, it->cell.x, it->cell.y, it->cell.z, distances,
                                            it->swapped ? "; after a swap" : "").c_str());
#endif
            }
            it = sent.erase(it);
        }
    } catch (...) { sent.clear(); }
}
LL_TYPE_INSTANCE_HOOK(PlacementAssistSend, ll::memory::HookPriority::Normal, LoopbackPacketSender,
    &LoopbackPacketSender::$send, void, Packet& packet) {
    bool queue = false, useNext = false;
    try {
        auto client = ll::service::getClientInstance();
        if (client && onClientThread() && packet.mSenderSubId == client->getClientSubId()) {
#ifdef LAMIUM_ASSIST_TRACE
            trace::sent(packet);
#endif
            if (packet.getId() == MinecraftPacketIds::InventoryTransaction) {
                auto* complex = static_cast<InventoryTransactionPacket&>(packet).mTransaction.get();
                if (complex && complex->mType == ComplexInventoryTransaction::Type::NormalTransaction) ++transactionsSent;
                if (complex && dropAirUse && complex->mType == ComplexInventoryTransaction::Type::ItemUseTransaction
                    && static_cast<ItemUseInventoryTransaction&>(*complex).mActionType == ItemUseInventoryTransaction::ActionType::Use) {
                    dropAirUse = false;
#ifdef LAMIUM_ASSIST_TRACE
                    trace::line("item use in the air not sent");
#endif
                    return;
                }
            }
            if (packet.getId() == MinecraftPacketIds::PlayerAuthInputPacket) {
                dropAirUse = false;
                readBack();
#ifdef LAMIUM_ASSIST_TIMING
                timingCheck();
#endif
                Vec2 const realLook = *static_cast<PlayerAuthInputPacket&>(packet).mRot;
                ll::thread::ClientThreadExecutor::getDefault().execute([] { updateAim(); });
                if (finishing && !pending) {
                    if (finishing->waitAuths > 0) --finishing->waitAuths;
                    else if (finishing->stand) {
                        standIn(static_cast<PlayerAuthInputPacket&>(packet));
                        useNext = finishing->stood = true;
                    }
                    else ll::thread::ClientThreadExecutor::getDefault().execute([] { finishStep(); });
                }
                ++authsSinceTry;
                if (holding && !pending && !finishing
                    && authsSinceTry >= interaction::heldRepeatAuths(repeatAuths, interaction::swiftPlacement::wanted()))
                    ll::thread::ClientThreadExecutor::getDefault().execute([] { repeatPress(); });
                // Every auth input until the placement leaves carries its look:
                // the queued placement may run after the next one.
                if (pending && pending->bring) {
                    if (++pending->authsFaked > 10) pending.reset(); // the bring never ran
                } else if (pending && pending->waitAuths > 0) {
                    if (--pending->waitAuths == 0 && !pending->faked()) queue = pending->queued = true;
                } else if (pending && pending->faked()) {
                    if (!on() || pending->authsFaked >= 3) pending.reset();
                    else {
                        auto& auth = static_cast<PlayerAuthInputPacket&>(packet);
                        if (pending->look.faked) fakeLook(auth, pending->look);
                        if (pending->sneak) sneakIn(auth);
                        ++pending->authsFaked;
                        if (!pending->queued) queue = pending->queued = true;
                    }
                } else if (pending && ++pending->authsFaked > 3) pending.reset();
                auto& auth = static_cast<PlayerAuthInputPacket&>(packet);
                if (sneakSent && !(pending && pending->sneak && pending->authsFaked > 0) && !hasFlag(auth, AuthInput::Sneaking)) {
                    setFlag(auth, AuthInput::StopSneaking, true);
                    sneakSent = false;
                }
                if (standSent && !useNext) {
                    if (hasFlag(auth, AuthInput::Sneaking)) setFlag(auth, AuthInput::StartSneaking, true);
                    standSent = false;
                }
                lastSentLook = realLook;
            } else if (packet.getId() == MinecraftPacketIds::InventoryTransaction && pending && placing) {
                auto& transaction = static_cast<InventoryTransactionPacket&>(packet);
                auto* complex = transaction.mTransaction.get();
                if (complex && complex->mType == ComplexInventoryTransaction::Type::ItemUseTransaction) {
                    auto& use = static_cast<ItemUseInventoryTransaction&>(*complex);
                    if (use.mActionType == ItemUseInventoryTransaction::ActionType::Place) {
                        Vec3 const click = *use.mClickPos;
                        if (std::abs(click.x - pending->click.x) > 0.01f || std::abs(click.y - pending->click.y) > 0.01f
                            || std::abs(click.z - pending->click.z) > 0.01f) {
                            log(std::format("sent click {:.2f},{:.2f},{:.2f} set to {:.2f},{:.2f},{:.2f}", click.x, click.y, click.z,
                                            pending->click.x, pending->click.y, pending->click.z));
                            *use.mClickPos = pending->click;
                        }
#ifdef LAMIUM_ASSIST_TIMING
                        if (timing::run && timing::waiting.size() < 16) {
                            auto const now = timing::Clock::now();
                            timing::run->sent = now;
                            timing::run->authsToSent = timing::run->auths;
                            if (timing::lastSent != timing::Clock::time_point{} && timing::ms(timing::lastSent, now) < 2000)
                                timing::line(std::format("{:.0f} ms since the last placement left", timing::ms(timing::lastSent, now)));
                            timing::lastSent = now;
                            timing::waiting.push_back(*timing::run);
                        }
                        timing::run.reset();
#endif
                        pending.reset();
                    }
                }
            }
        }
    } catch (...) {}
    origin(packet);
    if (queue) ll::thread::ClientThreadExecutor::getDefault().execute([] { placeNow(); });
    if (useNext) ll::thread::ClientThreadExecutor::getDefault().execute([] { finishStep(); });
}
#define BUILD_HOOKS(Mode) \
LL_TYPE_INSTANCE_HOOK(PlacementAssist##Mode##Build, ll::memory::HookPriority::Highest, Mode, \
    &Mode::$buildBlock, bool, BlockPos const& pos, uchar face, HandSlot hand, bool simTick) { \
    if (!onClientThread()) return origin(pos, face, hand, simTick); \
    bool const taken = hand == HandSlot::Mainhand && takePress(mPlayer); \
    ASSIST_TRACE(#Mode " buildBlock", taken); \
    if (taken) { holding = true; return false; } \
    return origin(pos, face, hand, simTick); \
} \
LL_TYPE_INSTANCE_HOOK(PlacementAssist##Mode##StartBuild, ll::memory::HookPriority::Highest, Mode, \
    &Mode::$startBuildBlock, void, BlockPos const& pos, uchar face, HandSlot hand) { \
    if (!onClientThread()) return origin(pos, face, hand); \
    bool const taken = hand == HandSlot::Mainhand && takePress(mPlayer); \
    ASSIST_TRACE(#Mode " startBuildBlock", taken); \
    if (taken) { holding = true; return; } \
    origin(pos, face, hand); \
}
BUILD_HOOKS(GameMode)
BUILD_HOOKS(SurvivalMode)
#undef BUILD_HOOKS
// A press that meets no block (a ghost with air behind) reaches only the
// item use (L-265 fifth trace). The game's hit may still be a block far
// past reach, with no outline (trace 2026-11-28): that is no block either.
LL_TYPE_INSTANCE_HOOK(PlacementAssistUseItem, ll::memory::HookPriority::Highest, GameMode, &GameMode::$useItem, bool,
                      ItemStack& item, HandSlot hand) {
    if (!onClientThread()) return origin(item, hand);
    try {
        auto client = ll::service::getClientInstance();
        bool const noBlock = client && hand == HandSlot::Mainhand && meetsNoBlock(client->getLatestHitResult(), mPlayer);
        if (!noBlock) declined = "hit within reach";
        bool const taken = noBlock && takePress(mPlayer);
        ASSIST_TRACE(hand == HandSlot::Mainhand ? "useItem" : "useItem offhand", taken);
        if (taken) {
            holding = true;
            dropAirUse = true;
            return false;
        }
    } catch (...) {}
    return origin(item, hand);
}
// The button let go: the press and what it refused end with it.
LL_TYPE_INSTANCE_HOOK(PlacementAssistStopBuild, ll::memory::HookPriority::Highest, GameMode, &GameMode::$stopBuildBlock, void) {
    if (!onClientThread()) return origin();
    try {
        auto* player = localPlayer();
        if (player && static_cast<Player*>(player) == &mPlayer) {
            ASSIST_TRACE("stopBuildBlock (released)", false);
            holding = false;
            pressTaken.reset();
            // The refusal stays for refusalKept: the game calls this every
            // tick while nothing is built, so clearing it here toasted and
            // logged a refusal every 0.2 s while held (2026-11-28 log).
        }
    } catch (...) {}
    origin();
}
struct Hook { int (*install)(bool); bool (*remove)(bool); bool installed = false; };
Hook hooks[] = {
    {PlacementAssistSend::hook, PlacementAssistSend::unhook},
    {PlacementAssistGameModeBuild::hook, PlacementAssistGameModeBuild::unhook},
    {PlacementAssistGameModeStartBuild::hook, PlacementAssistGameModeStartBuild::unhook},
    {PlacementAssistSurvivalModeBuild::hook, PlacementAssistSurvivalModeBuild::unhook},
    {PlacementAssistSurvivalModeStartBuild::hook, PlacementAssistSurvivalModeStartBuild::unhook},
    {PlacementAssistUseItem::hook, PlacementAssistUseItem::unhook},
    {PlacementAssistStopBuild::hook, PlacementAssistStopBuild::unhook},
};
void reset() {
    dropAirUse = false;
    {
        std::lock_guard lock(aimLock);
        aimNow.reset();
    }
    holding = false;
    pressTaken.reset();
    pending.reset();
    finishing.reset();
    sent.clear();
    refused.reset();
    noWayMemo.reset();
    lastSentLook.reset();
    standSent = false;
    sneakSent = false; // no StopSneaking goes out in a later world for a sneak sent in this one
    placing = false;
}
}
bool aimed(Aim& out) {
    std::lock_guard lock(aimLock);
    if (!aimNow) return false;
    out = *aimNow;
    return true;
}
void focusLost() {
    pending.reset();
    finishing.reset();
    holding = false;
}
void start() {
    if (installed) return;
    capabilities::begin(capabilities::Id::PlacementAssist);
    try {
        for (auto& hook : hooks)
            if (!hook.installed) {
                if (hook.install(true) != 0) throw std::runtime_error("Could not install placement assist hooks");
                hook.installed = true;
            }
        installed = true;
#ifdef LAMIUM_ASSIST_TRACE
        trace::start();
#endif
        exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { reset(); });
        capabilities::ready(capabilities::Id::PlacementAssist);
    } catch (...) {
        capabilities::hooks(capabilities::Id::PlacementAssist, false);
        stop();
        throw;
    }
}
void stop() {
    capabilities::stop(capabilities::Id::PlacementAssist);
    if (exitListener) ll::event::EventBus::getInstance().removeListener(exitListener);
    exitListener.reset();
    reset();
#ifdef LAMIUM_ASSIST_TRACE
    trace::stop();
#endif
    for (auto it = std::rbegin(hooks); it != std::rend(hooks); ++it)
        if (it->installed && it->remove(true)) it->installed = false;
    installed = false;
}
}
