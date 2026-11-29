#pragma once
// L-105 frame profile (`xmake f --frame_profile=y`): where a frame of play
// goes, one log line every 5 s. Without the option every macro here is empty
// and nothing is hooked.
#ifdef LAMIUM_FRAME_PROFILE
#include <chrono>
#include <cstddef>
#include <cstdint>
class IClientInstance;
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
    Count = HudFirst + 9,
};
enum class Note : std::size_t { Actors, ViewChunks, Placements, GhostSections, Count };
void start();
void stop();
void add(Stage stage, std::uint64_t nanoseconds) noexcept;
void note(Note note, std::uint64_t value) noexcept;
// Once a frame of play, on the client thread: the context of the log line.
void sample(IClientInstance& client) noexcept;
void frameEnd() noexcept;
inline Stage hudPart(int part) { return static_cast<Stage>(static_cast<std::size_t>(Stage::HudFirst) + static_cast<std::size_t>(part)); }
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
#define LAMIUM_STAGE_SAMPLE(client) ::lamium::stages::sample(client)
#define LAMIUM_STAGE_FRAME() ::lamium::stages::frameEnd()
#else
namespace lamium::stages {
inline void start() {}
inline void stop() {}
}
#define LAMIUM_STAGE(name)
#define LAMIUM_STAGE_NOTE(name, value)
#define LAMIUM_STAGE_SAMPLE(client)
#define LAMIUM_STAGE_FRAME()
#endif
