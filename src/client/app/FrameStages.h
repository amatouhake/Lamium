#pragma once
// L-105 frame profile (`xmake f --frame_profile=y`): where a frame of play
// goes, one log line every 5 s. Without the option every macro here is empty
// and nothing is hooked.
#ifdef LAMIUM_FRAME_PROFILE
#include <chrono>
#include <cstddef>
#include <cstdint>
namespace lamium::stages {
// A game stage is the whole hooked call, Lamium's work inside it included
// (the ghost passes and the world overlay in the two entity passes, the HUD
// in the UI); Lamium's stages are its own work only. The two ticks count the
// client thread's calls only: a local world's server runs the same functions.
enum class Stage : std::size_t {
    GameUpdate, Tick, LevelTick, RenderFrame, PreRender, RenderLevel, QueueEntities, BlockEntities, EntityEffects, ChunkTick,
    Ui, EndFrame,
    PlayFrame, Hud, Radar, GhostPass, GhostBlend, Overlay,
    HudFirst, // The nine parts of the HUD, in InfoHud.cpp's order.
    // L-428, L-433, L-429: pieces inside the parts above (each also counted in its part).
    DebugRead = HudFirst + 9, DebugCounters, DebugBuild, DebugDraw, Counters, TargetRead, InfoRead, RecordStore, RecordScan,
    TextFirst, // Per HUD part: text measured, text drawn, rectangles filled.
    Count = TextFirst + 27,
};
enum class Note : std::size_t { Actors, ViewChunks, Placements, GhostSections, Skipped, X, Y, Z, Pitch, Yaw, Count };
// Summed over a report window (L-429's recording scan).
enum class Tally : std::size_t { Batches, BudgetStops, Scanned, Unchanged, Probed, Waiting, Count };
enum class Text : int { Measure, Draw, Fill };
void start();
void stop();
void add(Stage stage, std::uint64_t nanoseconds) noexcept;
void note(Note note, std::uint64_t value) noexcept;
void tally(Tally tally, std::uint64_t count = 1) noexcept;
void frameEnd() noexcept;
inline Stage hudPart(int part) { return static_cast<Stage>(static_cast<std::size_t>(Stage::HudFirst) + static_cast<std::size_t>(part)); }
// The HUD part being drawn (client thread), -1 outside drawHud.
inline int hudPartNow = -1;
inline thread_local int textDepth = 0;
// Only the outermost text or fill call counts: a label measures inside itself.
struct TextScope {
    Text kind;
    bool outer = textDepth++ == 0;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~TextScope() {
        --textDepth;
        if (!outer || hudPartNow < 0 || hudPartNow >= 9) return;
        add(static_cast<Stage>(static_cast<std::size_t>(Stage::TextFirst) + static_cast<std::size_t>(hudPartNow) * 3
                + static_cast<std::size_t>(kind)),
            static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()));
    }
};
struct Scope {
    Stage stage;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~Scope() {
        add(stage, static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()));
    }
};
}
#define LAMIUM_STAGE_JOIN2(a, b) a##b
#define LAMIUM_STAGE_JOIN(a, b) LAMIUM_STAGE_JOIN2(a, b)
#define LAMIUM_STAGE(name) ::lamium::stages::Scope LAMIUM_STAGE_JOIN(lamiumStage, __LINE__){::lamium::stages::Stage::name}
#define LAMIUM_STAGE_NOTE(name, value) ::lamium::stages::note(::lamium::stages::Note::name, static_cast<std::uint64_t>(value))
#define LAMIUM_STAGE_FRAME() ::lamium::stages::frameEnd()
#define LAMIUM_STAGE_TALLY(name, count) ::lamium::stages::tally(::lamium::stages::Tally::name, static_cast<std::uint64_t>(count))
#define LAMIUM_TEXT_STAGE(name) ::lamium::stages::TextScope LAMIUM_STAGE_JOIN(lamiumText, __LINE__){::lamium::stages::Text::name}
#else
namespace lamium::stages {
inline void start() {}
inline void stop() {}
}
#define LAMIUM_STAGE(name)
#define LAMIUM_STAGE_NOTE(name, value)
#define LAMIUM_STAGE_FRAME()
#define LAMIUM_STAGE_TALLY(name, count)
#define LAMIUM_TEXT_STAGE(name)
#endif
