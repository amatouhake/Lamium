#include "features/interaction/BreakingRestriction.h"
#include "features/interaction/PeriodicInput.h"
#include "app/ClientTasks.h"
#include "app/Runtime.h"
#include "ui/Localization.h"
#include "ui/SettingsScreen.h"
#include "ui/Toast.h"
#include "input/Actions.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "mc/deps/input/MouseAction.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/world/gamemode/GameMode.h"
#include <chrono>
#include <exception>
#include <format>
#include <mutex>
#include <string>

namespace lamium::interaction::breaking {
namespace {
std::mutex mutex;
PressAnchor anchor;
FacesTimer facesTimer;
ShapeKey shapeKey;
ll::event::ListenerPtr exitListener, wheelListener;
#ifdef LAMIUM_RESEARCH_TRACE
// L-36: record how vanilla drives a held attack across a rejected block.
// Repeated identical calls are collapsed; the first 400 changes are logged.
std::mutex traceMutex;
std::string lastTrace;
unsigned traceLines = 0, traceRepeats = 0;
void traceBreak(char const* phase, Player& player, BlockPos const& pos, int allowed, int result) noexcept {
    try {
        auto client = ll::service::getClientInstance();
        if (!client || client->getLocalPlayer() != &player) return;
        auto line = std::format("{} pos={},{},{} allowed={} result={}", phase, pos.x, pos.y, pos.z, allowed, result);
        std::lock_guard lock(traceMutex);
        if (line == lastTrace) { ++traceRepeats; return; }
        if (traceLines >= 400) return;
        ++traceLines;
        Runtime::instance().self().getLogger().info("research L-36 {} (previous repeated {}x)", line, traceRepeats);
        lastTrace = std::move(line);
        traceRepeats = 0;
    } catch (...) {} // Diagnostics must not replace the vanilla result.
}
#else
void traceBreak(char const*, Player&, BlockPos const&, int, int) noexcept {}
#endif
// In a local world the integrated server's player runs the same GameMode
// calls; only the client's own player is restricted or anchors.
bool restricted(Player const& player) {
    auto& runtime = Runtime::instance();
    if (!runtime.enabled() || !runtime.snapshot()->interaction.breaking) return false;
    auto client = ll::service::getClientInstance();
    return client && client->getLocalPlayer() == &player;
}
bool gameplayInput() {
    auto client = ll::service::getClientInstance();
    return client && !ui::ownsInput() && gameplayScreen(client->getScreenName());
}
// The shape and height from the settings, the axis and direction from the
// view (L-15): the clicked face no longer turns the shape.
RestrictionRegion regionAt(Player& player, BlockPos const& pos) {
    auto settings = Runtime::instance().snapshot();
    float const yaw = player.getRotation().z;
    return {settings->interaction.restrictionShape, {pos.x, pos.y, pos.z}, viewAxis(yaw),
            static_cast<int>(settings->interaction.restrictionHeight), viewSign(yaw)};
}
// Anchors on the first block of the press in progress.
bool allowsAnchoring(Player& player, BlockPos const& pos) {
    auto button = periodic::attackButton();
    std::lock_guard lock(mutex);
    return anchor.allows({pos.x, pos.y, pos.z}, button.held, button.press, [&] { return regionAt(player, pos); });
}
LL_TYPE_INSTANCE_HOOK(FinishBreak, ll::memory::HookPriority::Highest, GameMode,
    &GameMode::$destroyBlock, bool, BlockPos const& pos, uchar face) {
    if (!allows(mPlayer,pos)) { traceBreak("destroy", mPlayer, pos, 0, 0); return false; }
    bool result = origin(pos,face);
    traceBreak("destroy", mPlayer, pos, 1, result);
    return result;
}
LL_TYPE_INSTANCE_HOOK(StopBreak, ll::memory::HookPriority::Normal, GameMode,
    &GameMode::$stopDestroyBlock, void, BlockPos const& pos) {
    traceBreak("stop", mPlayer, pos, -1, -1);
    origin(pos);
}
LL_TYPE_INSTANCE_HOOK(ChangeDimension, ll::memory::HookPriority::Normal, LevelRendererPlayer,
    &LevelRendererPlayer::$onWillChangeDimension, void, Player& player) {
    reset();
    shapeKey.clear();
    origin(player);
}
struct Hook { int (*install)(bool); bool (*remove)(bool); bool installed = false; };
Hook hooks[]{{FinishBreak::hook,FinishBreak::unhook},{ChangeDimension::hook,ChangeDimension::unhook},
#ifdef LAMIUM_RESEARCH_TRACE
             {StopBreak::hook,StopBreak::unhook},
#endif
};
}
void reset() {
    std::lock_guard lock(mutex);
    anchor.reset();
    facesTimer.reset();
}
std::optional<RestrictionRegion> region() {
    auto button = periodic::attackButton();
    std::lock_guard lock(mutex);
    anchor.follow(button.held, button.press);
    return anchor.region();
}
std::optional<std::pair<RestrictionRegion, float>> faces() {
    auto button = periodic::attackButton();
    std::lock_guard lock(mutex);
    anchor.follow(button.held, button.press);
    double const now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    return facesTimer.at(anchor.region(), anchor.anchors(), now);
}
void cycleShape(int steps) {
    if (!steps) return;
    auto& runtime = Runtime::instance();
    if (!runtime.enabled()) return;
    auto value = runtime.preferences();
    int const count = static_cast<int>(restrictionNames.size());
    auto& shape = value.interaction.restrictionShape;
    shape = static_cast<RestrictionMode>(((static_cast<int>(shape) + steps) % count + count) % count);
    if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save restriction shape"); return; }
    auto label = restrictionLabels[static_cast<size_t>(value.interaction.restrictionShape)];
    ui::showMessageToast(ui::translated("restrictionShape", ui::translated(label)));
}
std::string heightText(RestrictionMode mode, int height) {
    auto const words = heightWords(mode, height);
    float const number = static_cast<float>(words.number);
    try {
        if (words.words == words.label) return ui::translated(words.label, number);
        std::string const pattern = ui::translated(words.label);
        auto const split = pattern.rfind(": ", pattern.find('{'));
        std::string const name = split == std::string::npos ? pattern : pattern.substr(0, split);
        return name + ": " + ui::translated(words.words, number);
    } catch (std::exception const&) {
        return {};
    }
}
void stepHeight(int steps) {
    if (!steps) return;
    auto& runtime = Runtime::instance();
    if (!runtime.enabled()) return;
    auto value = runtime.preferences();
    float const before = value.interaction.restrictionHeight;
    value.interaction.restrictionHeight += static_cast<float>(steps);
    value.normalize();
    if (value.interaction.restrictionHeight == before) return;
    if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save restriction height"); return; }
    // The shape beside it: the key held for the wheel says nothing else (maintainer 2026-12-21).
    auto label = restrictionLabels[static_cast<size_t>(value.interaction.restrictionShape)];
    ui::showMessageToast(ui::translated("restrictionShape", ui::translated(label)) + " | "
                         + heightText(value.interaction.restrictionShape, static_cast<int>(value.interaction.restrictionHeight)));
}
void shapeKeyPressed() { shapeKey.press(); }
void shapeKeyReleased() {
    if (shapeKey.release() && gameplayInput()) cycleShape(1);
}
mining::Gate startGate(Player& player, BlockPos const& pos, unsigned char) {
    if (!restricted(player)) return mining::Gate::Proceed;
    // A refused start pauses instead of ending, so the held button goes on to
    // the next allowed block (creative starts every block). A menu ends it.
    bool gameplay = gameplayInput();
    bool allowed = gameplay && allowsAnchoring(player, pos);
    traceBreak("start", player, pos, allowed, gameplay);
    if (allowed) return mining::Gate::Proceed;
    return gameplay ? mining::Gate::Pause : mining::Gate::End;
}
mining::Gate continueGate(Player& player, BlockPos const& pos, unsigned char) {
    if (!restricted(player)) return mining::Gate::Proceed;
    // Ending here makes vanilla stop the session, and a held button never
    // restarts it (L-36). Skip a block outside the region but keep the
    // session, so an allowed block reached later continues breaking. A menu
    // or settings screen still ends it.
    bool gameplay = gameplayInput();
    bool allowed = gameplay && allowsAnchoring(player, pos);
    traceBreak("continue", player, pos, allowed, gameplay);
    if (allowed) return mining::Gate::Proceed;
    return gameplay ? mining::Gate::Pause : mining::Gate::End;
}
bool allows(Player& player, BlockPos const& pos) {
    if (!restricted(player)) return true;
    if (!gameplayInput()) return false;
    auto current = region();
    return !current || current->contains({pos.x,pos.y,pos.z});
}
void start() {
    try {
        for (auto& hook : hooks) if (!hook.installed) {
            if (hook.install(true) != 0) throw std::runtime_error("Could not install breaking restriction hook");
            hook.installed = true;
        }
        auto& bus = ll::event::EventBus::getInstance();
        if (!exitListener) exitListener = bus.emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { reset(); shapeKey.clear(); });
        // The held shape key changes the height with the wheel (L-15, maintainer
        // 2026-12-21), up for more, and keeps the notch from the hotbar.
        if (!wheelListener) wheelListener = bus.emplaceListener<ll::event::input::MouseInputEvent>([](auto& event) {
            if (event.actionButtonId() != MouseAction::ActionWheel || event.buttonData() == 0) return;
            if (!shapeKey.down.load() || !gameplayInput() || !shapeKey.wheel()) return;
            int step = event.buttonData() > 0 ? 1 : -1;
            clientTasks::post([step] { stepHeight(step); });
            event.cancel();
        });
    } catch (...) { stop(); throw; }
}
void stop() {
    reset();
    shapeKey.clear();
    for (auto* listener : {&exitListener, &wheelListener})
        if (*listener) { ll::event::EventBus::getInstance().removeListener(*listener); listener->reset(); }
    for (auto& hook : hooks) if (hook.installed && hook.remove(true)) hook.installed = false;
}
}
