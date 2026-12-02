#include "features/schematic/BlendQueueProbe.h"
#ifdef LAMIUM_BLEND_QUEUE_PROBE
#include "app/Runtime.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/game/LevelRendererCamera.h"
#include "mc/client/renderer/game/LevelRendererCameraType.h"
#include "mc/deps/minecraft_renderer/game/TerrainLayer.h"
#include "mc/deps/minecraft_renderer/game/TerrainLayers.h"
#include "mc/deps/minecraft_renderer/objects/ChunkLayerRenderObject.h"
#include "mc/deps/minecraft_renderer/objects/ChunkRenderData.h"
#include "mc/deps/minecraft_renderer/objects/ChunkRenderObjectCollection.h"
#include "mc/deps/minecraft_renderer/objects/ViewRenderObject.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <stdexcept>
#include <utility>
#include <cmath>
#include <format>
#include <map>
#include <set>
#include <string>

// What L-442 option 3 needs to know before any trial: whether the Blend layer's queue is ordered far to
// near by sub-chunk, what a chunk position is in (blocks or sub-chunks), which mesh kind the chunks use
// (a plain mce::Mesh among them would let a ghost section join), the materials, and whether the block
// entities' alpha pass (where blended ghosts draw) runs inside the camera's render call.
namespace lamium::schematic::blendQueueProbe {
namespace {
using Clock = std::chrono::steady_clock;
Clock::time_point lastLog{};
// TypedStorage wraps class types; plain ones come as they are.
template <class T>
decltype(auto) raw(T const& value) {
    if constexpr (requires { value.get(); }) return (value.get());
    else return (value);
}
thread_local int renderDepth = 0;
int alphaInside = 0, alphaOutside = 0, renderCalls = 0;
std::set<void const*> cameras;
bool dumpAfterPre = false;
Vec3 lastEye{};

void log(std::string const& text) { Runtime::instance().self().getLogger().info("Blend queue probe: {}", text); }

std::string layerNames() {
    std::string out;
    auto add = [&](TerrainLayer const& layer) {
        out += std::format("{}{}={}{}", out.empty() ? "" : ", ", std::string(raw(layer.name)), raw(layer.id),
                           raw(layer.transparency) == TerrainLayer::Transparency::Sorted ? " sorted" : "");
    };
    add(TerrainLayers::Opaque());
    add(TerrainLayers::OpaqueSeasons());
    add(TerrainLayers::DoubleSide());
    add(TerrainLayers::Alpha());
    add(TerrainLayers::AlphaSeasons());
    add(TerrainLayers::AlphaSingleSide());
    add(TerrainLayers::Blend());
    add(TerrainLayers::Barrier());
    add(TerrainLayers::EndPortal());
    add(TerrainLayers::StructureVoid());
    return out;
}

// The camera's own sizes of its last queues, to tell an empty collection from one not filled yet.
std::string lastSizes(LevelRendererCamera const& camera) {
    std::string out;
    auto const& sizes = camera.mTerrainChunkQueueSize;
    for (size_t g = 0; g < 3; ++g)
        for (size_t l = 0; l < 17; ++l)
            if (sizes[g][l]) out += std::format(" [{}][{}]={}", g, l, sizes[g][l]);
    return out.empty() ? " none" : out;
}

void dump(char const* where, LevelRendererCamera const& camera, ChunkRenderObjectCollection const& chunks, Vec3 const& eye) {
    auto const& queue = raw(chunks.mChunkQueue);
    auto const& layers = chunks.mTerrainLayerChunkQueue;
    std::map<size_t, int> meshKinds;
    for (auto const& chunk : queue) ++meshKinds[raw(chunk.mChunkMesh).index()];
    std::string kinds;
    for (auto const& [kind, count] : meshKinds) kinds += std::format(" {}:{}", kind, count);
    std::string sizes;
    for (size_t g = 0; g < 3; ++g)
        for (size_t l = 0; l < 17; ++l)
            if (!raw(layers[g][l]).empty()) sizes += std::format(" [{}][{}]={}", g, l, raw(layers[g][l]).size());
    log(std::format("{}: camera {} type {} eye {:.1f} {:.1f} {:.1f}; chunk queue {} (mesh kinds 0 none 1 Mesh 2 direct 3 group:{}); "
                    "layer queues:{}; max chunk vertices {}; camera's last queue sizes:{}",
                    where, static_cast<void const*>(&camera), static_cast<int>(camera.getCameraType()), eye.x, eye.y, eye.z, queue.size(),
                    kinds, sizes, raw(chunks.mMaximumChunkVertexCount), lastSizes(camera)));
    size_t const blend = raw(TerrainLayers::Blend().id);
    if (blend >= 17) { log(std::format("Blend id {} is past the 17 layer queues", blend)); return; }
    for (size_t g = 0; g < 3; ++g) {
        auto const& entries = raw(layers[g][blend]);
        if (entries.empty()) continue;
        // The distance of a chunk, taking its position as block coordinates of a 16-block sub-chunk's corner.
        auto distance = [&](ChunkLayerRenderObject const& entry) {
            size_t const idx = raw(entry.mChunkIdx);
            if (idx >= queue.size()) return -1.;
            auto const& p = raw(queue[idx].mPosition);
            double dx = p.x + 8. - eye.x, dy = p.y + 8. - eye.y, dz = p.z + 8. - eye.z;
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        };
        int nearer = 0, farther = 0, outside = 0;
        std::set<void const*> materials;
        for (size_t i = 0; i < entries.size(); ++i) {
            materials.insert(raw(entries[i].mMaterial));
            if (raw(entries[i].mChunkIdx) >= queue.size()) ++outside;
            if (i == 0) continue;
            double a = distance(entries[i - 1]), b = distance(entries[i]);
            if (b < a) ++nearer;
            else if (b > a) ++farther;
        }
        std::string mats;
        for (void const* m : materials) {
            auto const* material = static_cast<mce::MaterialPtr const*>(m);
            mats += std::format(" {}->{}", m, material ? static_cast<void const*>(material->mRenderMaterialInfoPtr.get()) : nullptr);
        }
        log(std::format("{} Blend [{}]: {} entries, steps to a nearer chunk {} / farther {}, chunk index past the queue {}, materials{}", where, g,
                        entries.size(), nearer, farther, outside, mats));
        auto line = [&](size_t i) {
            auto const& e = entries[i];
            size_t const idx = raw(e.mChunkIdx);
            std::string pos = "?";
            if (idx < queue.size()) {
                auto const& p = raw(queue[idx].mPosition);
                pos = std::format("{} {} {} kind {}", p.x, p.y, p.z, raw(queue[idx].mChunkMesh).index());
            }
            log(std::format("  [{}][{}] chunk {} at {} dist {:.1f} indices {}+{} unsorted {}+{} fallback {} lod {} stream {} mask {:x}", g, i, idx,
                            pos, distance(e), raw(e.mIndicesStart), raw(e.mIndicesCount), raw(e.mUnsortedIndicesStart),
                            raw(e.mUnsortedIndicesCount), raw(e.mShouldFallBackToUnsorted), static_cast<int>(raw(e.mTerrainLayerLOD)),
                            static_cast<int>(raw(e.mStreamGroupIdx)), raw(e.mVisibleCameraMask)));
        };
        for (size_t i = 0; i < entries.size() && i < 6; ++i) line(i);
        for (size_t i = entries.size() > 12 ? entries.size() - 6 : 6; i < entries.size(); ++i) line(i);
    }
}

LL_TYPE_INSTANCE_HOOK(ProbeRender, ll::memory::HookPriority::Low, LevelRendererCamera, &LevelRendererCamera::$render, void,
    BaseActorRenderContext& context, ViewRenderObject const& view, IClientInstance& client) {
    ++renderCalls;
    try {
        if (cameras.insert(this).second) log(std::format("new camera {} type {}", static_cast<void const*>(this), static_cast<int>(getCameraType())));
        auto const now = Clock::now();
        if (context.mImpl && now - lastLog > std::chrono::seconds(10)) {
            lastLog = now;
            Vec3 const eye = context.mImpl->mCameraPosition;
            lastEye = eye;
            log(std::format("render calls {} since last, alpha pass inside render {} outside {}", renderCalls, alphaInside, alphaOutside));
            renderCalls = alphaInside = alphaOutside = 0;
            dump("view at render", *this, raw(view.mChunksState), eye);
            if (auto const& own = raw(mChunkRenderObjects)) dump("camera's at render", *this, *own, eye);
            else log("camera's collection at render: none");
            dumpAfterPre = true;
        }
    } catch (...) { log("dump threw"); }
    ++renderDepth;
    origin(context, view, client);
    --renderDepth;
}

// Round 2: the view's collection was empty at render on every call (2026-12-02), so the camera's own
// collection is read too, at render and right after the update that fills it.
LL_TYPE_INSTANCE_HOOK(ProbePre, ll::memory::HookPriority::Low, LevelRendererCamera, &LevelRendererCamera::$preRenderUpdate, void,
    ScreenContext& screen, LevelRenderPreRenderUpdateParameters& parameters) {
    origin(screen, parameters);
    if (!std::exchange(dumpAfterPre, false)) return;
    try {
        if (auto const& own = raw(mChunkRenderObjects)) dump("camera's after preRenderUpdate", *this, *own, lastEye);
        else log("camera's collection after preRenderUpdate: none");
    } catch (...) { log("pre dump threw"); }
}

LL_TYPE_INSTANCE_HOOK(ProbeAlpha, ll::memory::HookPriority::Low, LevelRendererCamera, &LevelRendererCamera::$renderBlockEntities, void,
    BaseActorRenderContext& context, bool renderAlphaLayer) {
    if (renderAlphaLayer) ++(renderDepth > 0 ? alphaInside : alphaOutside);
    origin(context, renderAlphaLayer);
}
// Each hook on its own, so a failed start takes back the ones that went in.
std::array<bool, 3> hooked{};
}
void stop();
void start() {
    hooked = {ProbeRender::hook(true) == 0, ProbeAlpha::hook(true) == 0, ProbePre::hook(true) == 0};
    if (std::find(hooked.begin(), hooked.end(), false) != hooked.end()) {
        stop();
        throw std::runtime_error("Could not install the blend queue probe");
    }
    log("enabled; terrain layers: " + layerNames());
}
void stop() {
    if (hooked[0]) ProbeRender::unhook(true);
    if (hooked[1]) ProbeAlpha::unhook(true);
    if (hooked[2]) ProbePre::unhook(true);
    hooked = {};
    cameras.clear();
}
}
#else
namespace lamium::schematic::blendQueueProbe { void start() {} void stop() {} }
#endif
