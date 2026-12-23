#include "app/FrameStages.h"
#ifdef LAMIUM_FRAME_PROFILE
#include "app/Runtime.h"
#include "features/research/FrameProfile.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/MinecraftGame.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/renderer/chunks/RenderChunkCoordinator.h"
#include "mc/client/renderer/game/GameRenderer.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/client/renderer/game/LevelRendererCamera.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/world/Minecraft.h"
#include "mc/world/level/Level.h"
#include <array>
#include <atomic>
#include <cmath>
#include <format>
#include <string>
#include <thread>

namespace lamium::stages {
namespace {
using Clock = std::chrono::steady_clock;
constexpr std::size_t stageCount = static_cast<std::size_t>(Stage::Count);
constexpr std::size_t noteCount = static_cast<std::size_t>(Note::Count);
// Stages run on the client thread; atomics only so a stray caller cannot tear a sum.
std::array<std::atomic<std::uint64_t>, stageCount> spent{}, runs{};
std::array<std::atomic<std::uint64_t>, noteCount> notes{};
constexpr std::size_t tallyCount = static_cast<std::size_t>(Tally::Count);
std::array<std::atomic<std::uint64_t>, tallyCount> tallies{};
research::FrameProfile<stageCount> profile;
Clock::time_point lastFrame{}, windowStart{};
// The thread that ends frames, for the stages a local world's server thread also runs.
std::atomic<std::thread::id> clientThread{};
bool onClientThread() { return std::this_thread::get_id() == clientThread.load(std::memory_order_relaxed); }

// Timing only: each calls the original unchanged. Highest, so the other hooks
// on the same function (Lamium's included) are inside the measured time.
LL_TYPE_INSTANCE_HOOK(ProfileGameUpdate, ll::memory::HookPriority::Highest, MinecraftGame, &MinecraftGame::$update, void) {
    LAMIUM_STAGE(GameUpdate);
    origin();
}
LL_TYPE_INSTANCE_HOOK(ProfileRenderFrame, ll::memory::HookPriority::Highest, GameRenderer,
    &GameRenderer::renderCurrentFrame, void, float a) {
    LAMIUM_STAGE(RenderFrame);
    origin(a);
}
LL_TYPE_INSTANCE_HOOK(ProfilePreRender, ll::memory::HookPriority::Highest, LevelRenderer, &LevelRenderer::preRenderUpdate,
    void, ScreenContext& context, LevelRenderPreRenderUpdateParameters& parameters) {
    LAMIUM_STAGE(PreRender);
    origin(context, parameters);
}
LL_TYPE_INSTANCE_HOOK(ProfileRenderLevel, ll::memory::HookPriority::Highest, LevelRenderer, &LevelRenderer::renderLevel,
    void, ScreenContext& context, FrameRenderObject const& frame) {
    LAMIUM_STAGE(RenderLevel);
    origin(context, frame);
}
LL_TYPE_INSTANCE_HOOK(ProfileQueueEntities, ll::memory::HookPriority::Highest, LevelRendererPlayer,
    &LevelRendererPlayer::$queueRenderEntities, void, LevelRenderPreRenderUpdateParameters const& parameters) {
    LAMIUM_STAGE(QueueEntities);
    origin(parameters);
}
LL_TYPE_INSTANCE_HOOK(ProfileBlockEntities, ll::memory::HookPriority::Highest, LevelRendererCamera,
    &LevelRendererCamera::$renderBlockEntities, void, BaseActorRenderContext& context, bool renderAlphaLayer) {
    LAMIUM_STAGE(BlockEntities);
    origin(context, renderAlphaLayer);
}
LL_TYPE_INSTANCE_HOOK(ProfileEntityEffects, ll::memory::HookPriority::Highest, LevelRendererPlayer,
    &LevelRendererPlayer::$renderEntityEffects, void, BaseActorRenderContext& context) {
    LAMIUM_STAGE(EntityEffects);
    origin(context);
}
LL_TYPE_INSTANCE_HOOK(ProfileTick, ll::memory::HookPriority::Highest, Minecraft, &Minecraft::update, bool) {
    if (!onClientThread()) return origin();
    LAMIUM_STAGE(Tick);
    return origin();
}
LL_TYPE_INSTANCE_HOOK(ProfileLevelTick, ll::memory::HookPriority::Highest, Level, &Level::$tick, void) {
    if (!onClientThread()) return origin();
    LAMIUM_STAGE(LevelTick);
    origin();
}
LL_TYPE_INSTANCE_HOOK(ProfileChunkTick, ll::memory::HookPriority::Highest, RenderChunkCoordinator,
    &RenderChunkCoordinator::tick, void) {
    LAMIUM_STAGE(ChunkTick);
    origin();
}
LL_TYPE_INSTANCE_HOOK(ProfileUi, ll::memory::HookPriority::Highest, ScreenView, &ScreenView::render, void,
    UIRenderContext& context) {
    LAMIUM_STAGE(Ui);
    origin(context);
}

struct Installed {
    char const* name;
    int (*hook)();
    bool (*unhook)();
    bool on = false;
};
template <class Hook>
Installed entry(char const* name) { return {name, [] { return Hook::hook(true); }, [] { return Hook::unhook(true); }}; }
Installed hooks[] = {
    entry<ProfileGameUpdate>("MinecraftGame::update"),
    entry<ProfileTick>("Minecraft::update"),
    entry<ProfileLevelTick>("Level::tick"),
    entry<ProfileRenderFrame>("GameRenderer::renderCurrentFrame"),
    entry<ProfilePreRender>("LevelRenderer::preRenderUpdate"),
    entry<ProfileRenderLevel>("LevelRenderer::renderLevel"),
    entry<ProfileQueueEntities>("LevelRendererPlayer::queueRenderEntities"),
    entry<ProfileBlockEntities>("LevelRendererCamera::renderBlockEntities"),
    entry<ProfileEntityEffects>("LevelRendererPlayer::renderEntityEffects"),
    entry<ProfileChunkTick>("RenderChunkCoordinator::tick"),
    entry<ProfileUi>("ScreenView::render"),
};

void drain() {
    for (auto& value : spent) value.store(0, std::memory_order_relaxed);
    for (auto& value : runs) value.store(0, std::memory_order_relaxed);
}
void report(double seconds) {
    auto const summary = profile.summary();
    if (!summary) return;
    auto ms = [&](Stage stage) { return summary->stages[static_cast<std::size_t>(stage)].milliseconds; };
    auto per = [&](Stage stage) { return summary->stages[static_cast<std::size_t>(stage)].calls; };
    // A window outside a world says nothing here. Not the HUD stage: with
    // the settings screen skipped (feature_skip) it never runs.
    if (per(Stage::RenderLevel) <= 0) return;
    auto noted = [](Note note) { return notes[static_cast<std::size_t>(note)].load(std::memory_order_relaxed); };
    auto place = [&](Note note) { return static_cast<std::int64_t>(noted(note)); };
    auto const settings = Runtime::instance().snapshot();
    std::string on;
    auto flag = [&](bool value, char const* name) { if (value) { on += ' '; on += name; } };
    flag(settings->information.debug, "debug");
    flag(settings->map.minimap, "minimap");
    flag(settings->map.radar, "radar");
    flag(settings->map.radarFaces, "faces");
    flag(settings->map.worldMap, "worldmap");
    flag(settings->schematic.enabled, "schematic");
    flag(settings->visuals.blockHighlight, "highlight");
    flag(settings->visuals.connectedTextures, "connected");
    flag(settings->overlays.shapes, "shapes");
    flag(settings->overlays.light, "light");
    flag(settings->overlays.redstone, "redstone");
    flag(settings->map.waypoints && settings->map.waypointBeam, "beams");
    flag(settings->overlays.hitboxes, "hitboxes");
    flag(settings->overlays.chunkBorders, "borders");
    flag(settings->overlays.simulated, "simulated");
    std::string hud;
    char const* const parts[] = {"game", "map", "status", "target", "durability", "inventory", "schematic", "toast", "info"};
    for (int i = 0; i < 9; ++i) hud += std::format("{}{} {:.2f}", i ? ", " : "", parts[i], ms(hudPart(i)));
    double const lamium = ms(Stage::PlayFrame) + ms(Stage::Hud) + ms(Stage::GhostPass) + ms(Stage::GhostBlend) + ms(Stage::Overlay);
    Runtime::instance().self().getLogger().info(
        "Frame profile: {} frames in {:.1f} s ({:.0f} % in play), {:.2f} ms ({:.0f} fps), 1 % low {:.1f} ms ({:.0f} fps), "
        "worst {:.1f} ms | game ms: update {:.2f}, tick {:.2f} x{:.2f}, level tick {:.2f}, render {:.2f}, pre {:.2f}, "
        "level {:.2f}, queue {:.2f}, block entities {:.2f}, effects {:.2f}, chunk tick {:.2f}, UI {:.2f}, end frame {:.2f} | "
        "Lamium ms: {:.2f} = play {:.2f}, HUD {:.2f}, ghosts {:.2f}, blend {:.2f}, overlay {:.2f}; radar {:.2f}; "
        "HUD parts: {} | actors {}, view {} chunks, placements {}, ghost sections {}, features skipped {}, "
        "at {} {} {} pitch {} yaw {} | on:{}",
        summary->frames, seconds, per(Stage::Hud) * 100, summary->average, summary->averageFps(), summary->low,
        summary->lowFps(), summary->worst, ms(Stage::GameUpdate), ms(Stage::Tick), per(Stage::Tick), ms(Stage::LevelTick),
        ms(Stage::RenderFrame), ms(Stage::PreRender), ms(Stage::RenderLevel), ms(Stage::QueueEntities),
        ms(Stage::BlockEntities), ms(Stage::EntityEffects), ms(Stage::ChunkTick), ms(Stage::Ui), ms(Stage::EndFrame), lamium,
        ms(Stage::PlayFrame),
        ms(Stage::Hud), ms(Stage::GhostPass), ms(Stage::GhostBlend), ms(Stage::Overlay), ms(Stage::Radar), hud,
        noted(Note::Actors), noted(Note::ViewChunks), noted(Note::Placements), noted(Note::GhostSections),
        noted(Note::Skipped), place(Note::X), place(Note::Y), place(Note::Z), place(Note::Pitch), place(Note::Yaw), on);
    // L-428, L-433, L-429: ms per frame inside the parts above; calls per frame where it matters.
    std::string text;
    for (int i = 0; i < 9; ++i) {
        auto piece = [&](Text kind) {
            return ms(static_cast<Stage>(static_cast<std::size_t>(Stage::TextFirst) + static_cast<std::size_t>(i) * 3
                                         + static_cast<std::size_t>(kind)));
        };
        text += std::format("{}{} {:.2f}/{:.2f}/{:.2f}", i ? ", " : "", parts[i], piece(Text::Measure), piece(Text::Draw),
                            piece(Text::Fill));
    }
    auto took = [](Tally tally) { return tallies[static_cast<std::size_t>(tally)].exchange(0, std::memory_order_relaxed); };
    auto const batches = took(Tally::Batches), stops = took(Tally::BudgetStops), scanned = took(Tally::Scanned),
               unchanged = took(Tally::Unchanged), probed = took(Tally::Probed), waiting = took(Tally::Waiting);
    Runtime::instance().self().getLogger().info(
        "Frame profile split: debug read {:.2f}, counters again {:.2f}, build {:.2f}, draw {:.2f}; counters {:.2f} x{:.2f}; "
        "target read {:.2f}; info read {:.2f} | text measure/draw/fill by HUD part: {} | recording: store {:.2f}, scan {:.2f}; "
        "in {:.1f} s {} batches, {} at budget, {} chunks scanned ({} unchanged), {} probes still waiting, {} waits for resources",
        ms(Stage::DebugRead), ms(Stage::DebugCounters), ms(Stage::DebugBuild), ms(Stage::DebugDraw), ms(Stage::Counters),
        per(Stage::Counters), ms(Stage::TargetRead), ms(Stage::InfoRead), text, ms(Stage::RecordStore), ms(Stage::RecordScan),
        seconds, batches, stops, scanned, unchanged, probed, waiting);
}
}

void add(Stage stage, std::uint64_t nanoseconds) noexcept {
    auto const index = static_cast<std::size_t>(stage);
    if (index >= stageCount) return;
    spent[index].fetch_add(nanoseconds, std::memory_order_relaxed);
    runs[index].fetch_add(1, std::memory_order_relaxed);
}
void note(Note note, std::uint64_t value) noexcept {
    if (auto const index = static_cast<std::size_t>(note); index < noteCount) notes[index].store(value, std::memory_order_relaxed);
}
void tally(Tally tally, std::uint64_t count) noexcept {
    if (auto const index = static_cast<std::size_t>(tally); index < tallyCount)
        tallies[index].fetch_add(count, std::memory_order_relaxed);
}
void frameEnd() noexcept {
    // The line's context, read at the end of a frame on the client thread.
    // The actor list is copied to be counted: not every frame.
    static unsigned sampled = 0;
    if (sampled++ % 32 == 0) try {
        if (auto client = ll::service::getClientInstance()) {
            if (auto* player = client->getLocalPlayer()) {
                note(Note::Actors, player->getLevel().getRuntimeActorList().size());
                // Where and which way, so two runs can be told to be the same view.
                auto whole = [](float value) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::isfinite(value) ? value : 0)); };
                auto const feet = player->getFeetPos();
                auto const rotation = player->getRotation();
                note(Note::X, whole(feet.x));
                note(Note::Y, whole(feet.y));
                note(Note::Z, whole(feet.z));
                note(Note::Pitch, whole(rotation.x));
                note(Note::Yaw, whole(rotation.z));
            }
            note(Note::ViewChunks, static_cast<std::uint64_t>(client->getOptions().getViewDistanceChunks()));
        }
    } catch (...) {}
    try {
        auto const now = Clock::now();
        clientThread.store(std::this_thread::get_id(), std::memory_order_relaxed);
        if (lastFrame == Clock::time_point{}) {
            drain();
            windowStart = now;
        } else {
            for (std::size_t i = 0; i < stageCount; ++i)
                if (auto const count = runs[i].exchange(0, std::memory_order_relaxed))
                    profile.stage(i, static_cast<double>(spent[i].exchange(0, std::memory_order_relaxed)) / 1e6,
                                  static_cast<double>(count));
            profile.frame(std::chrono::duration<double, std::milli>(now - lastFrame).count());
        }
        lastFrame = now;
        if (double const seconds = std::chrono::duration<double>(now - windowStart).count(); seconds >= 5 || profile.full()) {
            report(seconds);
            profile.reset();
            windowStart = now;
        }
    } catch (...) {}
}
void start() {
    drain();
    profile.reset();
    lastFrame = {};
    std::string missing;
    for (auto& hook : hooks) {
        hook.on = hook.hook() == 0;
        if (!hook.on) missing += std::string(" ") + hook.name;
    }
    Runtime::instance().self().getLogger().warn("Frame profile build: a line every 5 s of play{}{}",
        missing.empty() ? "" : "; not hooked:", missing);
}
void stop() {
    for (auto& hook : hooks)
        if (hook.on && hook.unhook()) hook.on = false;
}
}
#endif
