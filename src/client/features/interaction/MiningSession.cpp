#include "features/interaction/MiningSessionHooks.h"
#include "features/interaction/BreakingRestriction.h"
#include "features/interaction/MiningTiming.h"
#include "features/interaction/PeriodicInput.h"
#include "features/interaction/SwiftMining.h"
#include "features/interaction/ToolGuard.h"
#include "features/inventory/ToolSwitch.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "app/Versions.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/ecs/gamerefs_entity/EntityContext.h"
#include "mc/entity/components/MobEffectsComponent.h"
#include "mc/world/effect/MobEffectInstance.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/enchanting/EnchantmentInstance.h"
#include "mc/world/item/enchanting/ItemEnchants.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include <chrono>
#include <format>
#include <stdexcept>
#include <string>

namespace lamium::interaction::mining {
namespace {
// Touched only for the client's own player, on the client thread.
Session session;
bool restarting = false, pausing = false;
// In a local world the integrated server's player runs the same GameMode
// calls, possibly on another thread; it is left to vanilla.
bool clientPlayer(Player const& player) {
    auto client = ll::service::getClientInstance();
    return client && client->getLocalPlayer() == &player;
}
// L-493 research: one log line per block tried, with how long it took and how
// it was clicked. Compiled into every build so CI checks it; only the
// mining_timing_trace build calls it.
#ifdef LAMIUM_MINING_TIMING
constexpr bool miningTiming = true;
#else
constexpr bool miningTiming = false;
#endif
MiningTiming timing;
TraceBudget timingBudget;
// Read before vanilla's call that begins an attempt: at the break, even an
// instant one, the block is already gone.
std::string timingBlock, timingSetup, preparedBlock, preparedSetup;
std::optional<BlockPos> timingLastBroken;
// The block source the samples belong to, an identity only (never
// dereferenced): a world or dimension change ends them.
BlockSource const* timingRegion = nullptr;
long long timingNow() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
BlockKey timingKey(BlockPos const& pos) { return {pos.x, pos.y, pos.z}; }
std::string timingTool(Player& player) {
    auto const& stack = player.getSelectedItem();
    if (stack.isNull() || !stack.mItem) return "hand";
    std::string text = stack.getTypeName();
    // Enchantment ids as the game numbers them; Efficiency is 15.
    if (stack.isEnchanted())
        for (auto const& e : stack.constructItemEnchantsFromUserData().getAllEnchants())
            text += std::format(" e{}:{}", static_cast<int>(static_cast<::Enchant::Type>(e.mEnchantType)), static_cast<int>(e.mLevel));
    return text;
}
std::string timingEffects(Player& player) {
    // Effect ids as the game numbers them; Haste is 3, Mining Fatigue 4.
    std::string text;
    if (auto component = player.getEntityContext().tryGetComponent<MobEffectsComponent>())
        for (auto const& effect : *component->mMobEffects)
            text += std::format("{}{}:{}", text.empty() ? "" : " ", static_cast<unsigned>(effect.mId), static_cast<int>(effect.mAmplifier));
    return text.empty() ? "none" : text;
}
std::string timingAutoAttack() {
    auto settings = Runtime::instance().snapshot();
    auto const& in = settings->interaction;
    if (!in.autoAttack) return "off";
    switch (in.attackMode) {
    case AutoMode::Periodic: return std::format("periodic every {} ticks", static_cast<int>(in.attackTicks));
    case AutoMode::Hold: return "hold";
    case AutoMode::Fast: return std::format("fast {} per tick{}", static_cast<int>(in.attackClicks), in.attackHeldOnly ? " while held" : "");
    }
    return "?";
}
void timingPrepare(Player& player, BlockPos const& pos) {
    auto& region = player.getDimensionBlockSource();
    preparedBlock = region.getBlock(pos).getTypeName();
    // On a server a refused break shows as the block coming back.
    std::string previous = timingLastBroken ? region.getBlock(*timingLastBroken).getTypeName() : "-";
    preparedSetup = std::format("tool {}; effects {}; auto attack {}; previous broken block now {}",
        timingTool(player), timingEffects(player), timingAutoAttack(), previous);
}
void timingReport(std::optional<Attempt> const& attempt) {
    if (!attempt) return;
    if (attempt->broken) timingLastBroken = BlockPos{attempt->pos.x, attempt->pos.y, attempt->pos.z};
    auto outcome = attempt->broken ? std::string("broke") : std::format("gave up at {:.0f}% on", attempt->progress * 100.f);
    auto gap = attempt->gapMs ? std::format("{} ms", *attempt->gapMs) : std::string("-");
    traceLog(timingBudget, 3000,
        "L-493 {} {} at {},{},{} in {} ms ({} continues); starts {}, stops {} (progress kept {}, lost {}), presses {}; since last break {}; {}",
        outcome, timingBlock, attempt->pos.x, attempt->pos.y, attempt->pos.z, attempt->elapsedMs, attempt->continues,
        attempt->starts, attempt->stops, attempt->kept, attempt->reset, attempt->presses, gap, timingSetup);
}
void timingEnd() {
    timingReport(timing.end());
    timing.clear();
    timingLastBroken.reset();
    timingRegion = nullptr;
}
// Whether the break just made sets the game's post-break cooldown
// (`mNoDestroyUntil`). Progress-based breaks do; instant breaks in survival
// do not, so re-pressing after them would only add a wait (L-493, measured
// 2026-12-19). Creative instant breaks do, and benefit.
bool destroyCooldownImposed(GameMode& mode) {
    if (!versionSensitiveAllowed(capabilities::Id::SwiftMining)) return false;
    auto const& until = static_cast<std::chrono::steady_clock::time_point const&>(mode.mNoDestroyUntil);
    return until > std::chrono::steady_clock::now();
}
ReleaseGate<BlockKey> releaseGate;
BlockSource const* releaseRegion = nullptr; // an identity: another world or dimension learns anew
TraceBudget releaseBudget, releaseCaught;
// Before the game's destroy call: the block it is about, for swiftBroke.
void const* swiftBefore(GameMode& mode, Player& player, BlockPos const& pos) noexcept {
    try {
        auto& region = player.getDimensionBlockSource();
        if (&region != releaseRegion) {
            releaseGate.reset();
            releaseRegion = &region;
        }
        void const* block = &region.getBlock(pos);
        if (releaseGate.mining(timingKey(pos), block, static_cast<float const&>(mode.mDestroyProgress), timingNow()))
            traceLog(releaseBudget, 20, "Swift mining: a block came back after the release; breaks of {} ms or more keep holding",
                     releaseGate.slowMs());
        return block;
    } catch (...) { traceLog(releaseCaught, 5, "Swift mining: reading the block threw"); }
    return nullptr;
}
void swiftBroke(GameMode& mode, BlockPos const& pos, void const* block) noexcept {
    try {
        // Only a break the release follows can teach the gate.
        if (Runtime::instance().snapshot()->interaction.swiftMining && destroyCooldownImposed(mode)
            && releaseGate.broke(timingKey(pos), block, timingNow()))
            periodic::swiftMined();
    } catch (...) { traceLog(releaseCaught, 5, "Swift mining: a break threw"); }
}
// L-493 cooldown research: the game's own rate limit. `mNoDestroyUntil` is
// the earliest time a destroy may start; negative means elapsed. A `L-493c`
// line per vanilla call shows it before and after, with the progress.
TraceBudget cooldownBudget;
long long timingCooldown(GameMode& mode) {
    using namespace std::chrono;
    auto const& until = static_cast<steady_clock::time_point const&>(mode.mNoDestroyUntil);
    return duration_cast<milliseconds>(until - steady_clock::now()).count();
}
void cooldownLine(char const* call, BlockPos const& pos, long long cdBefore, long long cdAfter, float before, float after,
                  bool destroyed) noexcept {
    try {
        traceLog(cooldownBudget, 4000, "L-493c {} at {},{},{} cd {:+}ms -> {:+}ms, progress {:.2f} -> {:.2f}, destroyed {}", call,
            pos.x, pos.y, pos.z, cdBefore, cdAfter, before, after, destroyed);
    } catch (...) {}
}
void timingDelays(GameMode& mode) noexcept {
    try {
        auto ms = [](auto const& v) { return static_cast<std::chrono::milliseconds const&>(v).count(); };
        traceLog(cooldownBudget, 4000, "L-493 delays: creative destruction {} ms, building {} ms, destroy sound {} ms",
            ms(mode.creativeDestructionTickDelay), ms(mode.buildingTickDelay), ms(mode.destroySoundDelay));
    } catch (...) {}
}
// Before vanilla's start or continue call.
void timingBefore(GameMode& mode, Player& player, BlockPos const& pos) noexcept {
    try {
        auto const* region = &player.getDimensionBlockSource();
        if (region != timingRegion) {
            timingEnd();
            timingRegion = region;
            timingDelays(mode);
        }
        if (timing.begins(timingKey(pos), timingNow())) timingPrepare(player, pos);
    } catch (...) {} // Diagnostics must not replace the vanilla result.
}
void timingEvent(TimingEvent const& event) noexcept {
    try {
        timingReport(event.left);
        if (event.began) {
            timingBlock = preparedBlock;
            timingSetup = preparedSetup;
        }
        timingReport(event.broke);
    } catch (...) {} // Diagnostics must not replace the vanilla result.
}
void timingStarted(BlockPos const& pos, float before, float after, bool destroyed) noexcept {
    timingEvent(timing.start(timingKey(pos), timingNow(), periodic::attackButton().press, before, after, destroyed));
}
void timingContinued(BlockPos const& pos, float progress, bool destroyed) noexcept {
    timingEvent(timing.next(timingKey(pos), timingNow(), periodic::attackButton().press, progress, destroyed));
}
void timingStopped(float progress) noexcept { timing.stop(timingNow(), progress); }
void timingEnded() noexcept {
    try { timingEnd(); } catch (...) {}
}
LL_TYPE_INSTANCE_HOOK(SessionStart, ll::memory::HookPriority::Highest, GameMode,
    &GameMode::$startDestroyBlock, bool, BlockPos const& pos, uchar face, bool& destroyed) {
    if (!clientPlayer(mPlayer)) return origin(pos, face, destroyed);
    auto gate = breaking::startGate(mPlayer, pos, face);
    if (gate == Gate::Proceed) gate = toolGuard::startGate(mPlayer, !restarting);
    if (gate == Gate::Proceed) gate = inventory::tools::startGate(mPlayer, pos);
    if (gate == Gate::End) { destroyed = false; return false; }
    // A false start makes vanilla stop and never retry for the held button
    // (creative breaks every block through a start, L-15 check 2026-12-20):
    // report the start as taken, without vanilla's start or a server action.
    if (gate == Gate::Pause) { destroyed = false; session.startPaused(); return true; }
    session.started();
    [[maybe_unused]] float before = static_cast<float const&>(mDestroyProgress);
    [[maybe_unused]] long long cdBefore = 0;
    if constexpr (miningTiming) {
        timingBefore(*this, mPlayer, pos);
        cdBefore = timingCooldown(*this);
    }
    BlockPos const at = pos;
    void const* const block = swiftBefore(*this, mPlayer, at);
    bool result = origin(pos, face, destroyed);
    if constexpr (miningTiming) {
        timingStarted(pos, before, static_cast<float const&>(mDestroyProgress), destroyed);
        cooldownLine("start", pos, cdBefore, timingCooldown(*this), before, static_cast<float const&>(mDestroyProgress), destroyed);
    }
    inventory::tools::mined(destroyed);
    if (destroyed) swiftBroke(*this, at, block);
    return result;
}
LL_TYPE_INSTANCE_HOOK(SessionContinue, ll::memory::HookPriority::Highest, GameMode,
    &GameMode::$continueDestroyBlock, bool, BlockPos const& pos, uchar face, Vec3 const& playerPos, bool& destroyed) {
    if (!clientPlayer(mPlayer)) return origin(pos, face, playerPos, destroyed);
    auto gate = breaking::continueGate(mPlayer, pos, face);
    if (gate == Gate::Proceed) gate = toolGuard::continueGate(mPlayer);
    if (gate == Gate::Proceed) gate = inventory::tools::continueGate(mPlayer, pos);
    switch (session.next(gate, static_cast<float const&>(mDestroyProgress) > 0.f)) {
    case Step::Vanilla: {
        [[maybe_unused]] long long cdBefore = 0;
        [[maybe_unused]] float progressBefore = 0.f;
        if constexpr (miningTiming) {
            timingBefore(*this, mPlayer, pos);
            cdBefore = timingCooldown(*this);
            progressBefore = static_cast<float const&>(mDestroyProgress);
        }
        BlockPos const at = pos;
        void const* const block = swiftBefore(*this, mPlayer, at);
        bool result = origin(pos, face, playerPos, destroyed);
        if constexpr (miningTiming) {
            timingContinued(pos, static_cast<float const&>(mDestroyProgress), destroyed);
            cooldownLine("continue", pos, cdBefore, timingCooldown(*this), progressBefore,
                static_cast<float const&>(mDestroyProgress), destroyed);
        }
        inventory::tools::mined(destroyed);
        if (destroyed) swiftBroke(*this, at, block);
        return result;
    }
    case Step::Keep: destroyed = false; return true;
    case Step::StopAndKeep:
        destroyed = false;
        pausing = true;
        stopDestroyBlock(static_cast<BlockPos const&>(mDestroyBlockPos));
        pausing = false;
        return true;
    case Step::End: destroyed = false; return false;
    case Step::Start: {
        restarting = true;
        bool result = startDestroyBlock(pos, face, destroyed);
        restarting = false;
        return result;
    }
    }
    return origin(pos, face, playerPos, destroyed);
}
// A pause stops through vanilla too; only other stops end the session.
LL_TYPE_INSTANCE_HOOK(SessionStop, ll::memory::HookPriority::Highest, GameMode,
    &GameMode::$stopDestroyBlock, void, BlockPos const& pos) {
    if (!pausing && clientPlayer(mPlayer)) {
        session.reset();
        inventory::tools::stopped();
        if constexpr (miningTiming) timingStopped(static_cast<float const&>(mDestroyProgress));
    }
    [[maybe_unused]] long long cdBefore = 0;
    [[maybe_unused]] float progressBefore = 0.f;
    if constexpr (miningTiming) {
        if (clientPlayer(mPlayer)) {
            cdBefore = timingCooldown(*this);
            progressBefore = static_cast<float const&>(mDestroyProgress);
        }
    }
    origin(pos);
    if constexpr (miningTiming) {
        if (clientPlayer(mPlayer))
            cooldownLine("stop", pos, cdBefore, timingCooldown(*this), progressBefore,
                static_cast<float const&>(mDestroyProgress), false);
    }
}
struct Hook { int (*install)(bool); bool (*remove)(bool); bool installed = false; };
Hook hooks[] = {{SessionStart::hook, SessionStart::unhook}, {SessionContinue::hook, SessionContinue::unhook},
    {SessionStop::hook, SessionStop::unhook}};
}
void start() {
    for (auto& hook : hooks) if (!hook.installed) {
        if (hook.install(true) != 0) { stop(); throw std::runtime_error("Could not install mining session hook"); }
        hook.installed = true;
    }
}
void stop() {
    for (auto it = std::rbegin(hooks); it != std::rend(hooks); ++it)
        if (it->installed && it->remove(true)) it->installed = false;
    session.reset();
    releaseGate.reset();
    releaseRegion = nullptr;
    restarting = pausing = false;
    if constexpr (miningTiming) timingEnded();
}
}
