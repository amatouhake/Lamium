#include "overlay/WorldOverlay.h"
#include "overlay/FaceMaterial.h"
#include "overlay/CellMesh.h"
#include "overlay/ChunkBorders.h"
#include "overlay/Hitboxes.h"
#include "overlay/Depth.h"
#include "overlay/LineColor.h"
#include "ui/Widgets.h"
#include "features/camera/CameraSessions.h"
#include "overlay/LightOverlay.h"
#include "overlay/RedstoneOverlay.h"
#include "overlay/SimulatedChunks.h"
#include "overlay/ShapeSession.h"
#include "overlay/ShapeWorkspace.h"
#include "features/map/WaypointSession.h"
#include "features/map/WaypointMarkers.h"
#include "overlay/LightBeam.h"
#include "features/recipes/RecipeState.h"
#include "features/interaction/BreakingRestriction.h"
#include "features/visuals/BlockHighlightHooks.h"
#include "app/Capabilities.h"
#include "app/Versions.h"
#include "mc/world/phys/HitResult.h"
#include "mc/world/actor/monster/EnderDragon.h"
#include "app/FrameStages.h"
#include "app/Runtime.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/RenderMaterialGroup.h"
#include "mc/client/renderer/SupplementaryFieldAutoGenerationMode.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BrightnessPair.h"
#include "mc/world/level/block/VanillaStates.h"
#include "mc/world/level/Tick.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/deps/core_graphics/enums/PrimitiveMode.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/minecraft_renderer/resources/ClientTexture.h"
#include "mc/deps/minecraft_renderer/resources/ServerTexture.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/common/client/renderer/helpers/MeshHelpers.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/deps/renderer/MatrixStack.h"
#include <glm/gtc/matrix_transform.hpp>
#include <array>
#include <optional>
#include <chrono>
#include <map>
#include <unordered_map>
#include <span>
#include <mutex>
#include <atomic>
#include "ll/api/event/client/ClientStartJoinLevelEvent.h"
#include "ll/api/event/client/ClientJoinLevelEvent.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/deps/core/utility/FilePathManager.h"
#ifdef LAMIUM_SHAPE_TRACE
#include "mc/network/GameConnectionInfo.h"
#include <atomic>
#endif

namespace lamium::overlay {
namespace {
bool installed = false;
std::mutex shapeMutex;
ShapeWorkspace shapeWorkspace;
auto const& shapeCollection = shapeWorkspace.collection();
ll::event::ListenerPtr exitListener;
ll::event::ListenerPtr startJoinListener, joinListener;
std::atomic<bool> joiningLocal{false};
// The joined world the shapes were loaded for (map::waypoints::place().world, L-356): a local world's
// Lamium folder or a server's file in the config folder, as the waypoints and placements.
unsigned shapeWorld = 0;
// World exit (or a reload of the shapes) asks the next frame to release the uploaded meshes.
std::atomic<bool> releaseMeshes{false};
// The latest feet block per dimension, under shapeMutex (L-311): a following
// shape stays where the player left its dimension.
std::map<int, Cell> followFeet;
#ifdef LAMIUM_SHAPE_TRACE
std::atomic<unsigned> identitySamples{0};
void traceIdentity(ll::event::ClientJoinLevelEvent& event) noexcept {
    try {
        if (event.self().getLocalPlayer() != &event.player() || identitySamples.fetch_add(1) >= 32) return;
        auto id = event.player().getLevel().getLevelId();
        // Hex avoids log control characters; cap data even in a diagnostic build.
        std::string encoded;
        constexpr char digits[] = "0123456789abcdef";
        for (unsigned char byte : id.substr(0,128)) {
            encoded += digits[byte >> 4]; encoded += digits[byte & 15];
        }
        auto connection = event.self().getGameConnectionInfo();
        Runtime::instance().self().getLogger().info(
            "Shape identity trace: local={} connection={} levelIdBytes={} levelIdHex={}",
            joiningLocal.load(), connection ? static_cast<int>(connection->mType) : -1, id.size(), encoded);
    } catch (...) {} // Diagnostics never change joining behavior.
}
#endif
void joinWorld(ll::event::ClientJoinLevelEvent& event) noexcept {
#ifdef LAMIUM_SHAPE_TRACE
    traceIdentity(event);
#endif
    (void)event;
}
// Loads the shapes of the joined world when it changed (a join, other server data chosen, a merge). The
// caller holds shapeMutex. Without a file the shapes are kept for the session only.
void followWorld() {
    auto place = map::waypoints::place();
    if (place.world == shapeWorld) return;
    shapeWorld = place.world;
    shapeWorkspace.leave();
    releaseMeshes = true; // Reloaded shapes get new ids; the old ids' meshes go.
    if (!place.active || !place.shapeFile) return;
    try { shapeWorkspace.enter(*place.shapeFile); }
    catch (std::exception const& error) {
        try { Runtime::instance().self().getLogger().error("Shape workspace load failed: {}", error.what()); } catch (...) {}
    } catch (...) {}
}
// A shape being created is previewed as lines and never persisted.
ShapeCollection draftCollection(1);
constexpr ShapeId draftKey = ~ShapeId{0};
bool hasShapes() {
    std::lock_guard lock(shapeMutex);
    followWorld();
    return !shapeCollection.entries().empty() || !draftCollection.entries().empty();
}

} // namespace
FaceMaterial faceMaterial(IClientInstance& client) {
    auto mode = client.getOptions().getGraphicsMode();
    static std::atomic<int> reported{-1};
    if (reported.exchange(static_cast<int>(mode)) != static_cast<int>(mode)) {
        try {
            Runtime::instance().self().getLogger().info("Shape faces use the {} material (graphics mode {})",
                mode == GraphicsMode::Fancy ? "hologram pointer" : "lightning", static_cast<int>(mode));
        } catch (...) {}
    }
    if (mode == GraphicsMode::Fancy) {
        mce::MaterialPtr hologram(mce::RenderMaterialGroup::switchable(), HashedString{"holo_hand_pointer"});
        if (hologram.mRenderMaterialInfoPtr) return {std::move(hologram), 0, true, .28f, false};
    }
    mce::MaterialPtr lightning(mce::RenderMaterialGroup::common(), HashedString{"lightning"});
    if (mode == GraphicsMode::Simple) return {std::move(lightning), 1, false, .13f, false};
    return {std::move(lightning), 2, false, .13f, true};
}
namespace {
// Uploaded shape meshes (CellMesh), owned by the render thread: only a
// revision change rebuilds one. World exit asks the next frame to release them.
std::map<ShapeId, CellMesh> shapeMeshes;
// The breaking region of the press in progress (L-15): white faces with a
// faint grid, like a face-style shape.
CellMesh restrictionMesh;
CellMesh storeMesh; // the stores of Recipes' plan, outlined (L-369)
struct EyeTrack { OffsetInterpolator offset; uint64_t seenFrame = 0; };
struct PartTrack { std::array<PartInterpolator, 8> parts; uint64_t seenFrame = 0; };
thread_local std::unordered_map<ActorRuntimeID, EyeTrack> eyeTracks;
thread_local std::unordered_map<ActorRuntimeID, PartTrack> partTracks; // Ender Dragons
thread_local uint64_t eyeFrame = 0;
thread_local int eyeDimension = 0;
void clearHitboxTracks() { eyeTracks.clear(); partTracks.clear(); }
std::array<float,3> shapeColor(ShapeColor color, bool draft) {
    auto rgb = [](ui::Rgb c) { return std::array{c.r, c.g, c.b}; };
    if (draft) return rgb(ui::palette::info); // as the Shapes list
    switch (color) {
    case ShapeColor::Yellow: return rgb(ui::palette::shapeYellow);
    case ShapeColor::Pink: return rgb(ui::palette::shapePink);
    case ShapeColor::White: return rgb(ui::palette::shapeWhite);
    default: return rgb(ui::palette::shapeCyan);
    }
}
// Draws a mesh built relative to `origin`, scaled toward the eye. The
// projection is unchanged, but depth moves slightly nearer in proportion to
// distance, so faces that run along or through existing blocks stay in front
// of those blocks' own faces instead of flickering against them.
template <class Draw>
void withTowardEye(BaseActorRenderContext& context, Cell origin, Draw&& draw, float towardEye = depth::facePull) {
    Vec3 const camera = context.mImpl->mCameraPosition;
    glm::vec3 offset{static_cast<float>(origin.x - camera.x), static_cast<float>(origin.y - camera.y),
        static_cast<float>(origin.z - camera.z)};
    drawPulled(context.mScreenContext, offset, towardEye, draw);
}
// A shape (or a draft, or the breaking region) as a cell overlay: faces in
// its color with a faint outline, or lines alone.
void drawShape(BaseActorRenderContext& context, FaceMaterial const& faceMaterial, ShapeId id,
               ManagedShape const& shape, bool draft, std::optional<Cell> feet = std::nullopt) {
    if (!context.mImpl) return;
    auto [r, g, b] = shapeColor(shape.definition.color, draft);
    CellStyle style{r, g, b, !draft && shape.definition.style == ShapeStyle::Face};
    auto& mesh = shapeMeshes[id];
    if (mesh.stale(shape.revision, style, faceMaterial))
        buildCellMesh(context.mScreenContext, mesh, shape.faces, shape.lines, style, faceMaterial, shape.revision);
    Vec3 camera = context.mImpl->mCameraPosition;
    if (feet && shape.definition.follow) {
        auto const shift = followShift(shape.definition, *feet);
        camera.x -= static_cast<float>(shift.x);
        camera.y -= static_cast<float>(shift.y);
        camera.z -= static_cast<float>(shift.z);
    }
    drawCellMesh(context.mScreenContext, camera, mesh, faceMaterial);
}
// Per-batch colors so one frame can carry Java-style color coding.
struct LineBatch { std::span<Line const> lines; float r, g, b, a = 1; };
// One submission per nonempty batch: the selection-outline material takes
// its color from the shader color, which keeps the colors under Vibrant
// Visuals (L-176); one multicolor debug mesh drew them black there.
void drawLines(BaseActorRenderContext& context, std::span<LineBatch const> batches) {
    if (batches.empty() || !context.mImpl) return;
    ScreenContext& screen = context.mScreenContext;
    Tessellator& shared = screen.tessellator;
    mce::MaterialPtr material = lines::material();
    if (!material.mRenderMaterialInfoPtr) return;
    Vec3 const camera = context.mImpl->mCameraPosition;
    // Pulled toward the eye (Depth.h rule 2): chunk walls lie on block faces,
    // and unpulled lines there broke up into dashes against the terrain (L-157);
    // the pull also keeps them over the vanilla selection outline.
    constexpr float pull = depth::worldLinePull;
    for (auto const& group : batches) {
        if (group.lines.empty()) continue;
        auto const count = group.lines.size();
        // Own the temporary tessellation state. Never reset or reuse a partially
        // assembled vanilla batch. Mesh lifetime follows the engine submission API.
        Tessellator batch(shared.mBufferResourceService);
        batch.begin({}, mce::PrimitiveMode::LineList, static_cast<int>(count * 2), false);
        // Vertex colors too, for the debug material fallback.
        batch.color(group.r, group.g, group.b, group.a);
        for (auto const& line : group.lines) for (auto p : {line.from, line.to})
            batch.vertex(static_cast<float>(p.x - camera.x) * pull, static_cast<float>(p.y - camera.y) * pull,
                static_cast<float>(p.z - camera.z) * pull);
        auto mesh = batch.end(Tessellator::UploadMode::Buffered, "Lamium world lines", SupplementaryFieldAutoGenerationMode{});
        lines::colored(screen, group.r, group.g, group.b, [&] {
            mesh.renderMesh(screen, material, gsl::span<mce::ClientTexture const*>{}, 0,
                static_cast<uint>(count * 2), OffscreenCaptureDescription{}, nullptr);
        });
    }
}
// L-30: the Ender Dragon's eight damage boxes in world space, head first.
// Empty for any other actor, when a part is missing, or when the class layout
// is not checked for this game (DragonParts); the dragon keeps its whole box then.
std::optional<std::array<AABB const*, 8>> dragonParts(Actor& actor) {
    if (actor.getTypeName() != "minecraft:ender_dragon") return std::nullopt;
    if (!versionSensitiveAllowed(capabilities::Id::DragonParts)) return std::nullopt;
    auto& dragon = static_cast<EnderDragon&>(actor);
    AABB* const head = dragon.mHead;
    AABB* const neck = dragon.mNeck;
    AABB* const body = dragon.mBody;
    AABB* const tail1 = dragon.mTail1;
    AABB* const tail2 = dragon.mTail2;
    AABB* const tail3 = dragon.mTail3;
    AABB* const wing1 = dragon.mWing1;
    AABB* const wing2 = dragon.mWing2;
    std::array<AABB const*, 8> parts{head, neck, body, tail1, tail2, tail3, wing1, wing2};
    for (auto const* part : parts)
        if (!part) return std::nullopt;
    return parts;
}
void drawLines(BaseActorRenderContext& context, std::span<Line const> lines, bool hitboxes = false) {
    LineBatch single{lines, 1, 1, 1};
    if (!hitboxes) { single.r = .2f; single.g = .85f; single.b = 1.f; }
    drawLines(context, std::span<LineBatch const>{&single, 1});
}
// Whether the box limit was last told (render thread only).
visuals::entity_highlight::CapNotice entityCaps; // render thread only
// Entity highlight (BACKLOG L-449): a box around each client entity of a
// listed type, up to the render distance, the nearest maxBoxes. Through walls
// moves every corner along its ray to just in front of the eye
// (BlockHighlight.h throughWall), so no terrain hides it; the rainbow's hue
// is quantized so a frame needs at most rainbowSteps line draws.
void drawEntityHighlight(BaseActorRenderContext& context, IClientInstance& client, LocalPlayer& player,
                         Settings::Visuals const& visuals) {
    namespace eh = visuals::entity_highlight;
    if (!context.mImpl) return;
    Vec3 const camera = context.mImpl->mCameraPosition;
    Point const eye{camera.x, camera.y, camera.z};
    double const range = std::max(1, client.getOptions().getViewDistanceChunks()) * 16.0;
    auto const& dimension = player.getDimension();
    float const alpha = context.mFrameAlpha;
    std::vector<eh::Seen> seen;
    for (auto* actor : player.getLevel().getRuntimeActorList()) {
        if (!actor || actor == &player || &actor->getDimension() != &dimension) continue;
        if (!eh::listed(visuals.highlightEntities, actor->getTypeName())) continue;
        auto const& bounds = actor->getAABB();
        Vec3 const simulated = actor->getPosition();
        Vec3 const rendered = actor->getInterpolatedPosition(alpha);
        Point const offset = hitboxRenderOffset({simulated.x, simulated.y, simulated.z}, {rendered.x, rendered.y, rendered.z});
        Point min = moveHitboxPoint({bounds.min.x, bounds.min.y, bounds.min.z}, offset);
        Point max = moveHitboxPoint({bounds.max.x, bounds.max.y, bounds.max.z}, offset);
        if (!hitboxInRange(min, max, eye, range)) continue;
        double dx = (min.x + max.x) * .5 - eye.x, dy = (min.y + max.y) * .5 - eye.y, dz = (min.z + max.z) * .5 - eye.z;
        seen.push_back({min, max, dx * dx + dy * dy + dz * dz});
    }
    if (entityCaps.update(seen.size(), eh::maxBoxes)) eh::reportCapped(eh::maxBoxes);
    if (seen.empty()) return;
    eh::keepNearest(seen, eh::maxBoxes);
    constexpr size_t hues = eh::rainbowSteps;
    std::array<std::vector<Line>, hues> byHue;
    bool const animated = visuals::highlight::animated(visuals.entityHighlightColor);
    double const seconds = std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 3600.0);
    for (auto const& box : seen) {
        size_t slot = 0;
        if (animated) {
            Cell const cell{static_cast<int>(std::floor(box.min.x)), static_cast<int>(std::floor(box.min.y)), static_cast<int>(std::floor(box.min.z))};
            slot = static_cast<size_t>(visuals::highlight::rainbowHue(seconds, cell) * hues) % hues;
        }
        for (auto line : wireBox(box.min, box.max)) {
            if (visuals.entityThroughWalls)
                for (auto* p : {&line.from, &line.to}) {
                    auto q = visuals::highlight::throughWall({p->x - eye.x, p->y - eye.y, p->z - eye.z});
                    *p = {eye.x + q.x, eye.y + q.y, eye.z + q.z};
                }
            byHue[slot].push_back(line);
        }
    }
    std::vector<LineBatch> batches;
    for (size_t i = 0; i < hues; ++i) {
        if (byHue[i].empty()) continue;
        auto [r, g, b] = animated ? visuals::highlight::hueColor((static_cast<float>(i) + .5f) / hues)
                                  : visuals::highlight::lookColor(visuals.entityHighlightColor);
        batches.push_back({byHue[i], r, g, b});
    }
    drawLines(context, batches);
}
// Light overlay (BACKLOG L-16). Per chunk column: the markers read last and a
// mesh of spawn tints and filled numbers, rebuilt only when the markers, the
// viewing quarter, the number mode or the face material change. Owned by the
// render thread; world exit and switching the overlay off release it.
struct LightChunk {
    std::vector<LightMarker> markers;
    uint64_t revision = 1;
    // Tints and digits are separate meshes so digits can be drawn nudged
    // further toward the eye: a fixed lift alone runs out of depth precision
    // tens of blocks away and the layers fought there.
    std::optional<mce::Mesh> tints, digits, lines;
    uint32_t tintVertices = 0, digitVertices = 0, lineVertices = 0;
    struct Built {
        uint64_t revision; Facing facing; LightValue value; int variant;
        bool operator==(Built const&) const = default;
    };
    std::optional<Built> built;
};
struct LightView { int dimension; int radius; bool operator==(LightView const&) const = default; };
std::map<ChunkColumn, LightChunk> lightChunks;
LightSchedule lightSchedule;
std::optional<LightView> lightView;
void releaseLight() { lightChunks.clear(); lightSchedule.clear(); lightView.reset(); }
void buildLightMesh(ScreenContext& screen, LightChunk& chunk, Cell origin, LightChunk::Built key, FaceMaterial const& material) {
    chunk.tints.reset(); chunk.digits.reset(); chunk.lines.reset();
    chunk.tintVertices = chunk.digitVertices = chunk.lineVertices = 0;
    chunk.built = key;
    std::vector<Quad> always, night, numbers, sky;
    std::vector<Line> lines;
    bool both = key.value == LightValue::Both;
    for (auto const& marker : chunk.markers) {
        auto risk = spawnRisk(marker.light);
        if (risk == SpawnRisk::Always) always.push_back(lightTintQuad(marker.air));
        else if (risk == SpawnRisk::Night) night.push_back(lightTintQuad(marker.air));
        unsigned value = key.value == LightValue::Sky ? marker.light.sky : marker.light.block;
        appendLightNumberQuads(numbers, marker.air, value, key.facing, both ? -1 : 0);
        if (both) appendLightNumberQuads(sky, marker.air, marker.light.sky, key.facing, 1);
        // Vibrant Visuals may not show the faces; keep the digits readable as lines.
        if (material.strongLines) {
            appendLightNumberLines(lines, marker.air, value, key.facing, both ? -1 : 0);
            if (both) appendLightNumberLines(lines, marker.air, marker.light.sky, key.facing, 1);
        }
    }
    auto relative = [&](Tessellator& batch, Point p) {
        batch.vertex(static_cast<float>(p.x - origin.x), static_cast<float>(p.y - origin.y), static_cast<float>(p.z - origin.z));
    };
    // Blended (Fancy) faces take shape-like alpha; additive ones add up
    // quickly on bright ground, so they stay as faint as shape faces.
    bool blended = material.variant == 0;
    float tint = material.alpha, ink = blended ? .85f : .3f;
    // Like shape faces, add the reverse winding only for the culling (Fancy)
    // material. The others are already two-sided, and a second copy at the
    // same depth flickers against the first.
    size_t sides = material.twoSided ? 2 : 1;
    using Group = std::tuple<std::vector<Quad> const*, float, float, float, float>;
    auto build = [&](std::initializer_list<Group> groups, std::optional<mce::Mesh>& mesh, uint32_t& vertices, char const* name) {
        size_t quads = 0;
        for (auto const& group : groups) quads += std::get<0>(group)->size();
        if (!quads) return;
        Tessellator batch(screen.tessellator.mBufferResourceService);
        batch.begin({}, mce::PrimitiveMode::QuadList, static_cast<int>(quads * 4 * sides), false);
        for (auto const& [group, r, g, b, a] : groups) {
            batch.color(r, g, b, a);
            for (auto const& quad : *group) {
                for (auto p : quad.corners) relative(batch, p);
                if (sides == 2) for (auto it = quad.corners.rbegin(); it != quad.corners.rend(); ++it) relative(batch, *it);
            }
        }
        mesh.emplace(batch.end(Tessellator::UploadMode::Buffered, name, SupplementaryFieldAutoGenerationMode{}));
        vertices = static_cast<uint32_t>(quads * 4 * sides);
    };
    build({Group{&always, .88f, .31f, .22f, tint}, Group{&night, 1.f, .76f, .29f, tint}},
        chunk.tints, chunk.tintVertices, "Lamium light tints");
    build({Group{&numbers, 1.f, 1.f, 1.f, ink}, Group{&sky, .62f, .82f, 1.f, ink}},
        chunk.digits, chunk.digitVertices, "Lamium light digits");
    if (!lines.empty()) {
        Tessellator batch(screen.tessellator.mBufferResourceService);
        batch.begin({}, mce::PrimitiveMode::LineList, static_cast<int>(lines.size() * 2), false);
        batch.color(1.f, 1.f, 1.f, 1.f);
        for (auto const& line : lines) { relative(batch, line.from); relative(batch, line.to); }
        chunk.lines.emplace(batch.end(Tessellator::UploadMode::Buffered, "Lamium light lines", SupplementaryFieldAutoGenerationMode{}));
        chunk.lineVertices = static_cast<uint32_t>(lines.size() * 2);
    }
}
// Block highlight glow (BACKLOG L-320): the exposed faces of designated
// blocks, recorded while their chunk sections were built, drawn unlit in a
// rainbow that flows across the world and pulses, so they stand out in the
// dark and under Night Vision. A still color keeps its meshes until
// something they show changes; the rainbow refreshes a few batches a frame
// (rainbowRefreshHz). Through-walls faces depend on the eye and follow the
// camera.
struct GlowMesh {
    std::optional<mce::Mesh> mesh;
    uint32_t vertices = 0;
};
struct GlowParts {
    std::vector<GlowMesh> faces, edges;
    struct Key {
        std::uint64_t faces; visuals::highlight::Look look; int strength; int variant;
        bool operator==(Key const&) const = default;
    };
    std::optional<Key> key;
    size_t batchFaces = visuals::highlight::glowBatchFaces;
    size_t cursor = 0;  // the rainbow's next batch to refresh
    double owed = 0;    // the rainbow's fraction of a batch carried to the next frame
    double builtAt = 0; // when the rainbow last refreshed
    Cell origin{};      // the glow meshes' vertices are relative to this cell
    Vec3 camera{};      // the through-walls meshes were moved for this eye
    void clear() { faces.clear(); edges.clear(); key.reset(); cursor = 0; owed = 0; }
    bool valid() const {
        auto ok = [](GlowMesh const& m) { return !m.mesh || m.mesh->isValid(); };
        return std::all_of(faces.begin(), faces.end(), ok) && std::all_of(edges.begin(), edges.end(), ok);
    }
};
struct GlowState {
    std::uint64_t revision = 0;
    std::vector<visuals::highlight::Mark> marks;
    std::vector<CellFace> faces;
    std::uint64_t facesRevision = 0; // bumped whenever `faces` is rechosen
    int dimension = 0;
    double prunedAt = 0;
    std::optional<Cell> chosenAt; // the eye the nearest faces were chosen for, when capped
    bool capped = false;          // the limit left marks out last time (says so once per new excess)
    GlowParts still, through;
};
GlowState glow;
void releaseGlow() {
    glow.marks.clear();
    glow.faces.clear();
    glow.revision = 0;
    glow.chosenAt.reset();
    glow.capped = false;
    glow.still.clear();
    glow.through.clear();
}
void drawHighlightGlow(BaseActorRenderContext& context, IClientInstance& client, LocalPlayer& player,
                       Settings::Visuals const& visuals) {
    if (!context.mImpl) return;
    int dimension = static_cast<int>(player.getDimensionId());
    if (dimension != glow.dimension) { visuals::highlight::clearMarks(); releaseGlow(); glow.dimension = dimension; }
    double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    // Sections whose chunk left, or whose block is no longer designated
    // (another dimension's leftovers, a list change in flight), go.
    if (now - glow.prunedAt > .5 || now < glow.prunedAt) {
        glow.prunedAt = now;
        auto& region = player.getDimensionBlockSource();
        visuals::highlight::pruneMarks(dimension, [&](visuals::highlight::Mark const& mark) {
            BlockPos at{mark.cell.x, mark.cell.y, mark.cell.z};
            if (!region.getChunkAt(at)) return false;
            auto const& name = region.getBlock(at).getTypeName();
            return std::any_of(visuals.highlightBlocks.begin(), visuals.highlightBlocks.end(),
                               [&](auto const& e) { return e.name == name; });
        });
    }
    Vec3 const eyePos = context.mImpl->mCameraPosition;
    Cell const eye{static_cast<int>(std::floor(eyePos.x)), static_cast<int>(std::floor(eyePos.y)),
                   static_cast<int>(std::floor(eyePos.z))};
    bool changed = visuals::highlight::marks(dimension, glow.revision, glow.marks);
    // A capped choice follows the eye: re-chosen after moving 8 blocks.
    bool moved = glow.chosenAt && std::max({std::abs(eye.x - glow.chosenAt->x), std::abs(eye.y - glow.chosenAt->y),
                                            std::abs(eye.z - glow.chosenAt->z)}) >= 8;
    if (changed || moved) {
        auto chosen = visuals::highlight::chooseNearest(glow.marks, eye, visuals::highlight::maxGlowFaces);
        glow.faces.clear();
        ++glow.facesRevision;
        for (size_t i = 0; i < chosen.count; ++i) visuals::highlight::appendFaces(glow.faces, glow.marks[i]);
        if (chosen.capped) glow.chosenAt = eye;
        else glow.chosenAt.reset();
        if (chosen.capped && !glow.capped) {
            visuals::highlight::reportCapped(glow.faces.size());
            try { Runtime::instance().self().getLogger().debug("Block highlight: {} marks, nearest {} faces shown", glow.marks.size(), glow.faces.size()); } catch (...) {}
        }
        glow.capped = chosen.capped;
    }
    if (glow.faces.empty()) return;
    auto const material = faceMaterial(client);
    if (!material.material.mRenderMaterialInfoPtr) return;
    ScreenContext& screen = context.mScreenContext;
    Vec3 const camera = context.mImpl->mCameraPosition;
    double seconds = std::fmod(now, 3600.0);
    auto const look = visuals.highlightColor;
    bool const animated = visuals::highlight::animated(look);
    auto const stillColor = visuals::highlight::lookColor(look);
    size_t const perFace = material.twoSided ? 8 : 4;
    GlowParts::Key const key{glow.facesRevision, look, visuals.highlightStrength, material.variant};
    // Rebuilds batch `index` of `parts` with the colors and pulse of `at`;
    // `share` scales the faces' alpha, `place` turns a world point into the
    // vertex written. Faces are skipped at zero alpha.
    auto buildPart = [&](GlowParts& parts, size_t index, double at, float share, bool withEdges, auto&& place) {
        size_t first = index * parts.batchFaces;
        std::span<CellFace const> part(glow.faces.data() + first, std::min(parts.batchFaces, glow.faces.size() - first));
        float const faceAlpha = share * visuals::highlight::glowAlpha(material.alpha, visuals.highlightStrength, look,
                                                                      visuals::highlight::pulse(at));
        bool const withFaces = faceAlpha > 0;
        auto& faces = parts.faces[index];
        auto& lines = parts.edges[index];
        faces.mesh.reset(); faces.vertices = 0;
        lines.mesh.reset(); lines.vertices = 0;
        Tessellator batch(screen.tessellator.mBufferResourceService);
        if (withFaces) batch.begin({}, mce::PrimitiveMode::QuadList, static_cast<int>(part.size() * perFace), false);
        Tessellator edges(screen.tessellator.mBufferResourceService);
        if (withEdges) edges.begin({}, mce::PrimitiveMode::LineList, static_cast<int>(part.size() * 8), false);
        for (auto const& face : part) {
            auto [r, g, b] = animated ? visuals::highlight::hueColor(visuals::highlight::rainbowHue(at, face.cell)) : stillColor;
            auto corners = faceVertices(face);
            if (withFaces) {
                batch.color(r, g, b, faceAlpha);
                for (auto p : corners) place(batch, p);
                if (material.twoSided) for (auto it = corners.rbegin(); it != corners.rend(); ++it) place(batch, *it);
            }
            if (withEdges) {
                edges.color(r, g, b, 1.f);
                for (size_t k = 0; k < 4; ++k) { place(edges, corners[k]); place(edges, corners[(k + 1) % 4]); }
            }
        }
        if (withFaces) {
            faces.mesh.emplace(batch.end(Tessellator::UploadMode::Buffered, "Lamium highlight glow", SupplementaryFieldAutoGenerationMode{}));
            faces.vertices = static_cast<uint32_t>(part.size() * perFace);
        }
        if (withEdges) {
            lines.mesh.emplace(edges.end(Tessellator::UploadMode::Buffered, "Lamium highlight edges", SupplementaryFieldAutoGenerationMode{}));
            lines.vertices = static_cast<uint32_t>(part.size() * 8);
        }
    };
    auto build = [&](GlowParts& parts, size_t batchFaces, float share, bool withEdges, auto&& place) {
        parts.clear();
        parts.key = key;
        parts.batchFaces = batchFaces;
        parts.builtAt = now;
        size_t batches = (glow.faces.size() + batchFaces - 1) / batchFaces;
        parts.faces.resize(batches);
        parts.edges.resize(batches);
        for (size_t i = 0; i < batches; ++i) buildPart(parts, i, seconds, share, withEdges, place);
    };
    // Through walls (option): the same faces again, faint and without edges,
    // moved along their rays in front of the terrain; drawn first, so where a
    // face is in sight the normal glow lies over it at full strength. The
    // move depends on the eye, so these follow the camera.
    if (visuals.highlightThroughWalls) {
        auto& through = glow.through;
        bool sameEye = through.camera.x == camera.x && through.camera.y == camera.y && through.camera.z == camera.z;
        if (animated || through.key != key || !sameEye || !through.valid()) {
            through.camera = camera;
            build(through, visuals::highlight::glowBatchFaces, visuals::highlight::throughShare, false, [&](Tessellator& batch, Point p) {
                auto q = visuals::highlight::throughWall({p.x - camera.x, p.y - camera.y, p.z - camera.z});
                batch.vertex(static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z));
            });
        }
        drawPulled(screen, glm::vec3{0.f}, 1.f, [&] {
            for (auto const& part : through.faces)
                if (part.mesh) part.mesh->renderMesh(screen, material.material, gsl::span<mce::ClientTexture const*>{}, 0,
                                                     part.vertices, OffscreenCaptureDescription{}, nullptr);
        });
    } else if (glow.through.key) {
        glow.through.clear();
    }
    // The glow itself, relative to the cell the eye was in at the last full
    // build. A still color draws the same meshes until the faces, look,
    // strength or material change; the rainbow also refreshes its batches in
    // turn, about rainbowRefreshHz times a second each.
    auto& glowParts = glow.still;
    auto placeGlow = [&](Tessellator& batch, Point p) {
        batch.vertex(static_cast<float>(p.x - glowParts.origin.x), static_cast<float>(p.y - glowParts.origin.y),
                     static_cast<float>(p.z - glowParts.origin.z));
    };
    if (glowParts.key != key || !glowParts.valid()) {
        glowParts.origin = eye;
        build(glowParts, animated ? visuals::highlight::rainbowBatchFaces : visuals::highlight::glowBatchFaces, 1.f, true, placeGlow);
    } else if (animated && !glowParts.faces.empty()) {
        size_t batches = glowParts.faces.size();
        size_t count = visuals::highlight::refreshCount(glowParts.owed, batches, now - glowParts.builtAt);
        glowParts.builtAt = now;
        for (size_t i = 0; i < count; ++i) {
            glowParts.cursor %= batches;
            buildPart(glowParts, glowParts.cursor++, seconds, 1.f, true, placeGlow);
        }
    }
    // Edges with vertex colors on the debug material: one draw for every hue.
    mce::MaterialPtr lineMaterial(mce::RenderMaterialGroup::common(), HashedString{"debug"});
    withTowardEye(context, glowParts.origin, [&] {
        for (auto const& part : glowParts.faces)
            if (part.mesh) part.mesh->renderMesh(screen, material.material, gsl::span<mce::ClientTexture const*>{}, 0,
                                                 part.vertices, OffscreenCaptureDescription{}, nullptr);
        if (!lineMaterial.mRenderMaterialInfoPtr) return;
        for (auto const& part : glowParts.edges)
            if (part.mesh) part.mesh->renderMesh(screen, lineMaterial, gsl::span<mce::ClientTexture const*>{}, 0,
                                                 part.vertices, OffscreenCaptureDescription{}, nullptr);
    });
}
void drawLightOverlay(BaseActorRenderContext& context, IClientInstance& client, LocalPlayer& player,
                      Settings::Overlays const& preferences) {
    if (!context.mImpl) return;
    // Like Chunk Borders, follow the rendered view while the camera is detached.
    Vec3 position = player.getFeetPos();
    if (CameraSessions::instance().detachedCameraActive()) position = context.mImpl->mCameraPosition;
    Cell center{checkedCoordinate(std::floor(position.x)), checkedCoordinate(std::floor(position.y)),
                checkedCoordinate(std::floor(position.z))};
    int radius = static_cast<int>(preferences.lightRange);
    LightView view{static_cast<int>(player.getDimensionId()), radius};
    if (lightView != view) { releaseLight(); lightView = view; }
    auto wanted = chunksInRange(center, radius);
    std::erase_if(lightChunks, [&](auto const& entry) {
        return std::find(wanted.begin(), wanted.end(), entry.first) == wanted.end();
    });
    lightSchedule.keepOnly(wanted);

    // Read a bounded number of cells per frame: the viewer's band spans the
    // same distance up and down as sideways, within the dimension.
    auto& dimension = player.getDimension();
    auto const& height = dimension.mHeightRange;
    int low = std::max(center.y - radius, static_cast<int>(height->mMin) + 1);
    int high = std::min(center.y + radius, static_cast<int>(height->mMax) - 1);
    if (low <= high) {
        constexpr size_t cellBudget = 32768;
        size_t perColumn = 256 * static_cast<size_t>(high - low + 1);
        double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto& region = player.getDimensionBlockSource();
        for (auto column : lightSchedule.pick(wanted, chunkOf(center), now, std::max<size_t>(1, cellBudget / perColumn))) {
            Cell first{column.x * 16, low, column.z * 16};
            if (!region.getChunkAt(BlockPos{first.x, first.y, first.z})) continue;
            auto markers = sampleLightBox(first, {first.x + 15, high, first.z + 15}, [&](Cell cell) -> std::optional<LightSurface> {
                BlockPos air{cell.x,cell.y,cell.z}, floor{cell.x,cell.y-1,cell.z};
                if (!region.getBlock(air).isAir() || !region.getBlock(floor)._isSolid()) return {};
                auto light = region.getBrightnessPair(air);
                return LightSurface{light.block->mValue,light.sky->mValue};
            });
            auto& chunk = lightChunks[column];
            if (chunk.markers != markers) { chunk.markers = std::move(markers); ++chunk.revision; }
        }
    }

    // Follow the rendered view: the detached camera's direction during
    // Freelook/FreeCamera, else the player's.
    Facing facing = Facing::North;
    switch (preferences.lightFacing) {
    case LightFacing::North: facing = Facing::North; break;
    case LightFacing::East: facing = Facing::East; break;
    case LightFacing::South: facing = Facing::South; break;
    case LightFacing::West: facing = Facing::West; break;
    case LightFacing::View:
        if (auto ray = CameraSessions::instance().detachedViewRay(client)) facing = facingFromDirection(ray->dx, ray->dz);
        else facing = facingFromYaw(player.getRotation().z);
        break;
    }
    auto material = faceMaterial(client);
    mce::MaterialPtr lineMaterial(mce::RenderMaterialGroup::common(), HashedString{"debug"});
    ScreenContext& screen = context.mScreenContext;
    // Rebuild nearest first within a per-frame budget, so turning around at a
    // large range spreads the work; a chunk not rebuilt yet keeps its old mesh.
    constexpr size_t markerBudget = 4096;
    size_t rebuilt = 0;
    for (auto column : wanted) {
        auto found = lightChunks.find(column);
        if (found == lightChunks.end() || found->second.markers.empty()) continue;
        auto& chunk = found->second;
        Cell origin{column.x * 16, 0, column.z * 16};
        LightChunk::Built key{chunk.revision, facing, preferences.lightValue, material.variant};
        bool invalid = (chunk.tints && !chunk.tints->isValid()) || (chunk.digits && !chunk.digits->isValid())
            || (chunk.lines && !chunk.lines->isValid());
        if ((chunk.built != key || invalid) && (rebuilt == 0 || rebuilt + chunk.markers.size() <= markerBudget || invalid)) {
            buildLightMesh(screen, chunk, origin, key, material);
            rebuilt += chunk.markers.size();
        }
        if (!chunk.built) continue;
        // Each layer sits nearer the eye in proportion to distance (screen
        // positions do not change), so tint, digits and lines stay apart in
        // depth at any range.
        auto faces = [&](std::optional<mce::Mesh>& mesh, uint32_t vertices, float towardEye) {
            if (!mesh || !material.material.mRenderMaterialInfoPtr) return;
            withTowardEye(context, origin, [&] {
                mesh->renderMesh(screen, material.material, gsl::span<mce::ClientTexture const*>{}, 0,
                    vertices, OffscreenCaptureDescription{}, nullptr);
            }, towardEye);
        };
        faces(chunk.tints, chunk.tintVertices, depth::facePull);
        faces(chunk.digits, chunk.digitVertices, depth::digitPull);
        if (chunk.lines && lineMaterial.mRenderMaterialInfoPtr)
            withTowardEye(context, origin, [&] {
                chunk.lines->renderMesh(screen, lineMaterial, gsl::span<mce::ClientTexture const*>{}, 0,
                    chunk.lineVertices, OffscreenCaptureDescription{}, nullptr);
            }, depth::linePull);
    }
}
// Redstone power overlay (BACKLOG L-414): the light overlay's per-column
// scheme for dust. Each column keeps the dust read last and a mesh of its
// digits, rebuilt only when the dust, the viewing quarter or the material
// change. Render thread only; world exit and switching it off release it.
struct RedstoneChunk {
    std::vector<RedstoneMarker> markers;
    uint64_t revision = 1;
    std::optional<mce::Mesh> digits, lines;
    uint32_t digitVertices = 0, lineVertices = 0;
    struct Built {
        uint64_t revision; Facing facing; int variant;
        bool operator==(Built const&) const = default;
    };
    std::optional<Built> built;
};
std::map<ChunkColumn, RedstoneChunk> redstoneChunks;
LightSchedule redstoneSchedule;
std::optional<LightView> redstoneView;
void releaseRedstone() { redstoneChunks.clear(); redstoneSchedule.clear(); redstoneView.reset(); }
void buildRedstoneMesh(ScreenContext& screen, RedstoneChunk& chunk, Cell origin, RedstoneChunk::Built key, FaceMaterial const& material) {
    chunk.digits.reset(); chunk.lines.reset();
    chunk.digitVertices = chunk.lineVertices = 0;
    chunk.built = key;
    std::vector<Quad> powered, unpowered;
    std::vector<Line> poweredLines, unpoweredLines;
    for (auto const& marker : chunk.markers) {
        appendRedstoneQuads(marker.power ? powered : unpowered, marker, key.facing);
        if (material.strongLines) appendRedstoneLines(marker.power ? poweredLines : unpoweredLines, marker, key.facing);
    }
    auto relative = [&](Tessellator& batch, Point p) {
        batch.vertex(static_cast<float>(p.x - origin.x), static_cast<float>(p.y - origin.y), static_cast<float>(p.z - origin.z));
    };
    // The light overlay's ink: shape-like alpha when blended, faint when additive.
    float const ink = material.variant == 0 ? .85f : .3f;
    size_t const sides = material.twoSided ? 2 : 1;
    size_t const quads = powered.size() + unpowered.size();
    if (quads) {
        Tessellator batch(screen.tessellator.mBufferResourceService);
        batch.begin({}, mce::PrimitiveMode::QuadList, static_cast<int>(quads * 4 * sides), false);
        for (auto const* group : {&powered, &unpowered}) {
            auto const tint = redstoneTint(group == &powered ? 1 : 0, ink);
            batch.color(tint.r, tint.g, tint.b, tint.a);
            for (auto const& quad : *group) {
                for (auto p : quad.corners) relative(batch, p);
                if (sides == 2) for (auto it = quad.corners.rbegin(); it != quad.corners.rend(); ++it) relative(batch, *it);
            }
        }
        chunk.digits.emplace(batch.end(Tessellator::UploadMode::Buffered, "Lamium redstone digits", SupplementaryFieldAutoGenerationMode{}));
        chunk.digitVertices = static_cast<uint32_t>(quads * 4 * sides);
    }
    if (size_t const count = poweredLines.size() + unpoweredLines.size()) {
        Tessellator batch(screen.tessellator.mBufferResourceService);
        batch.begin({}, mce::PrimitiveMode::LineList, static_cast<int>(count * 2), false);
        for (auto const* group : {&poweredLines, &unpoweredLines}) {
            auto const tint = redstoneTint(group == &poweredLines ? 1 : 0, 1.f);
            batch.color(tint.r, tint.g, tint.b, tint.a);
            for (auto const& line : *group) { relative(batch, line.from); relative(batch, line.to); }
        }
        chunk.lines.emplace(batch.end(Tessellator::UploadMode::Buffered, "Lamium redstone lines", SupplementaryFieldAutoGenerationMode{}));
        chunk.lineVertices = static_cast<uint32_t>(count * 2);
    }
}
void drawRedstoneOverlay(BaseActorRenderContext& context, IClientInstance& client, LocalPlayer& player,
                         Settings::Overlays const& preferences) {
    if (!context.mImpl) return;
    Vec3 position = player.getFeetPos();
    if (CameraSessions::instance().detachedCameraActive()) position = context.mImpl->mCameraPosition;
    Cell center{checkedCoordinate(std::floor(position.x)), checkedCoordinate(std::floor(position.y)),
                checkedCoordinate(std::floor(position.z))};
    int radius = static_cast<int>(preferences.redstoneRange);
    LightView view{static_cast<int>(player.getDimensionId()), radius};
    if (redstoneView != view) { releaseRedstone(); redstoneView = view; }
    auto wanted = chunksInRange(center, radius);
    std::erase_if(redstoneChunks, [&](auto const& entry) {
        return std::find(wanted.begin(), wanted.end(), entry.first) == wanted.end();
    });
    redstoneSchedule.keepOnly(wanted);
    auto const& height = player.getDimension().mHeightRange;
    int low = std::max(center.y - radius, static_cast<int>(height->mMin));
    int high = std::min(center.y + radius, static_cast<int>(height->mMax) - 1);
    if (low <= high) {
        constexpr size_t cellBudget = 32768;
        size_t perColumn = 256 * static_cast<size_t>(high - low + 1);
        double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto& region = player.getDimensionBlockSource();
        for (auto column : redstoneSchedule.pick(wanted, chunkOf(center), now, std::max<size_t>(1, cellBudget / perColumn))) {
            Cell first{column.x * 16, low, column.z * 16};
            if (!region.getChunkAt(BlockPos{first.x, first.y, first.z})) continue;
            // Only the wire's own state: it follows the server (L-414 Known).
            auto markers = sampleRedstoneBox(first, {first.x + 15, high, first.z + 15}, [&](Cell cell) -> std::optional<int> {
                Block const& block = region.getBlock(BlockPos{cell.x, cell.y, cell.z});
                if (block.isAir() || block.getTypeName() != "minecraft:redstone_wire") return {};
                return block.getState<int>(VanillaStates::RedstoneSignal());
            });
            auto& chunk = redstoneChunks[column];
            if (chunk.markers != markers) { chunk.markers = std::move(markers); ++chunk.revision; }
        }
    }
    Facing facing = facingFromYaw(player.getRotation().z);
    if (auto ray = CameraSessions::instance().detachedViewRay(client)) facing = facingFromDirection(ray->dx, ray->dz);
    auto material = faceMaterial(client);
    mce::MaterialPtr lineMaterial(mce::RenderMaterialGroup::common(), HashedString{"debug"});
    ScreenContext& screen = context.mScreenContext;
    constexpr size_t markerBudget = 4096;
    size_t rebuilt = 0;
    for (auto column : wanted) {
        auto found = redstoneChunks.find(column);
        if (found == redstoneChunks.end() || found->second.markers.empty()) continue;
        auto& chunk = found->second;
        Cell origin{column.x * 16, 0, column.z * 16};
        RedstoneChunk::Built key{chunk.revision, facing, material.variant};
        bool invalid = (chunk.digits && !chunk.digits->isValid()) || (chunk.lines && !chunk.lines->isValid());
        if ((chunk.built != key || invalid) && (rebuilt == 0 || rebuilt + chunk.markers.size() <= markerBudget || invalid)) {
            buildRedstoneMesh(screen, chunk, origin, key, material);
            rebuilt += chunk.markers.size();
        }
        if (!chunk.built) continue;
        if (chunk.digits && material.material.mRenderMaterialInfoPtr)
            withTowardEye(context, origin, [&] {
                chunk.digits->renderMesh(screen, material.material, gsl::span<mce::ClientTexture const*>{}, 0,
                    chunk.digitVertices, OffscreenCaptureDescription{}, nullptr);
            }, depth::digitPull);
        if (chunk.lines && lineMaterial.mRenderMaterialInfoPtr)
            withTowardEye(context, origin, [&] {
                chunk.lines->renderMesh(screen, lineMaterial, gsl::span<mce::ClientTexture const*>{}, 0,
                    chunk.lineVertices, OffscreenCaptureDescription{}, nullptr);
            }, depth::linePull);
    }
}
// Waypoint light beams (BACKLOG L-483): a column at each waypoint whose
// diamond shows, by the diamonds' own rules. Turned toward the eye, so rebuilt
// every frame; the nearest maxBeams only. A faint copy moved in front of the
// terrain along its rays is drawn first (as Block highlight's through walls),
// then the column depth-tested at full strength over it.
void drawWaypointBeams(BaseActorRenderContext& context, IClientInstance& client, LocalPlayer& player, Settings::Map const& waypointSettings) {
    if (!context.mImpl) return;
    auto marks = map::markers::shown(client, waypointSettings);
    if (marks.empty()) return;
    auto const material = faceMaterial(client);
    if (!material.material.mRenderMaterialInfoPtr) return;
    Vec3 const camera = context.mImpl->mCameraPosition;
    Point const eye{camera.x, camera.y, camera.z};
    double const top = static_cast<double>(player.getDimension().mHeightRange->mMax);
    std::vector<beam::Column> columns;
    columns.reserve(marks.size());
    for (auto const& mark : marks) {
        if (!(mark.y < top)) continue;
        auto const color = map::waypointColors[static_cast<size_t>(map::clampColor(mark.color))];
        columns.push_back({mark.x, mark.z, mark.y, map::channel(color, 0) / 255.f, map::channel(color, 1) / 255.f,
                           map::channel(color, 2) / 255.f, mark.cross || mark.temporary ? beam::quietShare : 1.f,
                           std::hypot(mark.x - eye.x, mark.z - eye.z)});
    }
    if (columns.empty()) return;
    beam::keepNearest(columns);
    // Fancy blends (alpha as given); the additive fallbacks add up, so they get the shape faces' share.
    float const scale = material.variant == 0 ? 1.f : material.alpha / .28f;
    double const pixel = map::markers::pixelAtUnitDistance();
    std::vector<std::pair<beam::Quad, std::array<float, 3>>> quads;
    for (auto const& column : columns)
        for (auto const& quad : beam::columnQuads(column, top, eye, beam::widthAt(column.distance, pixel)))
            quads.push_back({quad, {column.r, column.g, column.b}});
    if (quads.empty()) return;
    ScreenContext& screen = context.mScreenContext;
    size_t const sides = material.twoSided ? 2 : 1;
    auto pass = [&](float share, auto&& place, char const* name) {
        Tessellator batch(screen.tessellator.mBufferResourceService);
        batch.begin({}, mce::PrimitiveMode::QuadList, static_cast<int>(quads.size() * 4 * sides), false);
        for (auto const& [quad, rgb] : quads) {
            auto corner = [&](size_t i) {
                batch.color(rgb[0], rgb[1], rgb[2], quad.alpha[i] * share * scale);
                place(batch, quad.corners[i]);
            };
            for (size_t i = 0; i < 4; ++i) corner(i);
            if (sides == 2) for (size_t i = 4; i-- > 0;) corner(i);
        }
        auto mesh = batch.end(Tessellator::UploadMode::Buffered, name, SupplementaryFieldAutoGenerationMode{});
        mesh.renderMesh(screen, material.material, gsl::span<mce::ClientTexture const*>{}, 0,
                        static_cast<uint>(quads.size() * 4 * sides), OffscreenCaptureDescription{}, nullptr);
    };
    drawPulled(screen, glm::vec3{0.f}, 1.f, [&] {
        pass(beam::throughShare, [&](Tessellator& batch, Point p) {
            auto q = visuals::highlight::throughWall({p.x - eye.x, p.y - eye.y, p.z - eye.z});
            batch.vertex(static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z));
        }, "Lamium waypoint beams through");
    });
    drawPulled(screen, glm::vec3{0.f}, depth::facePull, [&] {
        pass(1.f, [&](Tessellator& batch, Point p) {
            batch.vertex(static_cast<float>(p.x - eye.x), static_cast<float>(p.y - eye.y), static_cast<float>(p.z - eye.z));
        }, "Lamium waypoint beams");
    });
}
// Simulated chunks (BACKLOG L-249): the curtain along the outer edge of the
// chunks the game ticks around the player (and, with the child switch, the
// other players the client knows, merged into one area). The geometry is
// rebuilt when the area changes, and every two seconds for the terrain under
// it; the faces are submitted each frame: a faint copy moved in front of the
// terrain first (as Block highlight's through walls), then the curtain
// depth-tested over it, and its foot line.
struct SimulatedView {
    int dimension = 0, range = 0;
    std::vector<simulated::Chunk> players;
    std::chrono::steady_clock::time_point builtAt{};
    simulated::Curtain curtain;
    bool built = false;
};
SimulatedView simulatedView;
void releaseSimulated() { simulatedView = {}; }
void drawSimulatedChunks(BaseActorRenderContext& context, IClientInstance& client, LocalPlayer& player, Settings::Overlays const& preferences) {
    if (!context.mImpl) return;
    // The client level follows the game's simulation distance (L-249 "Known"); none, nothing drawn.
    auto const range = simulated::knownRange(static_cast<long long>(player.getLevel().getChunkTickRange()));
    if (!range) { if (simulatedView.built) releaseSimulated(); return; }
    auto const& dimension = player.getDimension();
    Vec3 const body = player.getPosition();
    if (!std::isfinite(body.x) || !std::isfinite(body.z)) return;
    std::vector<simulated::Chunk> players{simulated::chunkAt(body.x, body.z)};
    if (preferences.simulatedOthers) {
        // Only players whose positions the client gets; the nearest maxPlayers of them.
        std::vector<std::pair<double, simulated::Chunk>> others;
        for (auto* actor : player.getLevel().getRuntimeActorList()) {
            if (!actor || actor == &player || !actor->hasType(ActorType::Player) || &actor->getDimension() != &dimension) continue;
            Vec3 const at = actor->getPosition();
            if (!std::isfinite(at.x) || !std::isfinite(at.z)) continue;
            double const dx = at.x - body.x, dz = at.z - body.z;
            others.push_back({dx * dx + dz * dz, simulated::chunkAt(at.x, at.z)});
        }
        std::sort(others.begin(), others.end(), [](auto const& a, auto const& b) { return a.first < b.first; });
        if (others.size() > simulated::maxPlayers) others.resize(simulated::maxPlayers);
        for (auto const& other : others) players.push_back(other.second);
    }
    std::sort(players.begin(), players.end());
    players.erase(std::unique(players.begin(), players.end()), players.end());
    int const dimensionId = static_cast<int>(player.getDimensionId());
    auto const now = std::chrono::steady_clock::now();
    if (!simulatedView.built || simulatedView.dimension != dimensionId || simulatedView.range != *range
        || simulatedView.players != players || now - simulatedView.builtAt > std::chrono::seconds(2)) {
        auto& region = player.getDimensionBlockSource();
        int const minY = region.getMinHeight(), maxY = region.getMaxHeight();
        // Under the Nether's roof the heightmap is the roof: there the first floor below the player's level.
        bool const roofed = dimensionId == 1;
        int const level = static_cast<int>(std::floor(body.y));
        auto ground = [&](int x, int z) -> std::optional<int> {
            if (!region.getChunkAt(BlockPos{x, std::clamp(0, minY, maxY - 1), z})) return std::nullopt;
            if (!roofed) {
                // An empty column (the End's void) has no surface: no curtain there.
                int const top = region.getHeightmapPos(BlockPos{x, 0, z}).y;
                if (top <= minY || top > maxY || region.getBlock(BlockPos{x, top - 1, z}).isAir()) return std::nullopt;
                return top;
            }
            int const top = std::min(level + 8, maxY - 1);
            for (int y = top; y > std::max(minY, top - 32); --y)
                if (region.getBlock(BlockPos{x, y, z}).isAir() && !region.getBlock(BlockPos{x, y - 1, z}).isAir()) return y;
            return std::nullopt;
        };
        auto const edges = simulated::outerEdges(simulated::area(players, *range));
        simulatedView.curtain = simulated::curtain(edges, ground);
        simulatedView.dimension = dimensionId;
        simulatedView.range = *range;
        simulatedView.players = std::move(players);
        simulatedView.builtAt = now;
        simulatedView.built = true;
    }
    auto const& curtain = simulatedView.curtain;
    if (curtain.faces.empty() && curtain.foot.empty()) return;
    auto const color = ui::palette::info;
    auto const material = faceMaterial(client);
    Vec3 const camera = context.mImpl->mCameraPosition;
    Point const eye{camera.x, camera.y, camera.z};
    if (material.material.mRenderMaterialInfoPtr && !curtain.faces.empty()) {
        // Fancy blends (alpha as given); the additive fallbacks add up, so they get the shape faces' share.
        float const scale = material.variant == 0 ? 1.f : material.alpha / .28f;
        ScreenContext& screen = context.mScreenContext;
        size_t const sides = material.twoSided ? 2 : 1;
        auto const vertices = static_cast<int>(curtain.faces.size() * 4 * sides);
        auto pass = [&](float share, auto&& place, char const* name) {
            Tessellator batch(screen.tessellator.mBufferResourceService);
            batch.begin({}, mce::PrimitiveMode::QuadList, vertices, false);
            for (auto const& face : curtain.faces) {
                auto corner = [&](size_t i) {
                    batch.color(color.r, color.g, color.b, face.alpha[i] * share * scale);
                    place(batch, face.corners[i]);
                };
                for (size_t i = 0; i < 4; ++i) corner(i);
                if (sides == 2) for (size_t i = 4; i-- > 0;) corner(i);
            }
            auto mesh = batch.end(Tessellator::UploadMode::Buffered, name, SupplementaryFieldAutoGenerationMode{});
            mesh.renderMesh(screen, material.material, gsl::span<mce::ClientTexture const*>{}, 0, static_cast<uint>(vertices),
                            OffscreenCaptureDescription{}, nullptr);
        };
        drawPulled(screen, glm::vec3{0.f}, 1.f, [&] {
            pass(simulated::throughShare, [&](Tessellator& batch, Point p) {
                auto q = visuals::highlight::throughWall({p.x - eye.x, p.y - eye.y, p.z - eye.z});
                batch.vertex(static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z));
            }, "Lamium simulated chunks through");
        });
        drawPulled(screen, glm::vec3{0.f}, depth::facePull, [&] {
            pass(1.f, [&](Tessellator& batch, Point p) {
                batch.vertex(static_cast<float>(p.x - eye.x), static_cast<float>(p.y - eye.y), static_cast<float>(p.z - eye.z));
            }, "Lamium simulated chunks");
        });
    }
    std::array<LineBatch, 1> foot{{{curtain.foot, color.r, color.g, color.b, simulated::footAlpha}}};
    drawLines(context, foot);
}
LL_TYPE_INSTANCE_HOOK(WorldLines, ll::memory::HookPriority::Normal, LevelRendererPlayer,
    &LevelRendererPlayer::$renderEntityEffects, void, BaseActorRenderContext& context) {
    origin(context);
    LAMIUM_STAGE(Overlay);
    auto& runtime = Runtime::instance();
    if (!runtime.enabled()) return;
    auto const settings = runtime.snapshot();
    auto const& preferences = settings->overlays;
    bool breaking = settings->interaction.breaking;
    if (releaseMeshes.exchange(false)) { shapeMeshes.clear(); restrictionMesh.release(); storeMesh.release(); releaseLight(); releaseRedstone(); releaseGlow(); releaseSimulated(); clearHitboxTracks(); }
    if (!preferences.hitboxes) clearHitboxTracks();
    if (!preferences.light && !lightChunks.empty()) releaseLight();
    if (!preferences.redstone && !redstoneChunks.empty()) releaseRedstone();
    if (!preferences.simulated && simulatedView.built) releaseSimulated();
    bool shapesShown = preferences.shapes && hasShapes();
    auto const& visuals = settings->visuals;
    bool glowShown = visuals.blockHighlight && !visuals.highlightBlocks.empty()
        && capabilities::registry().status(capabilities::Id::BlockHighlight).available();
    if (!glowShown && glow.revision) releaseGlow();
    // The containers made stores for the plan of Recipes are outlined, so they can be told from the others.
    auto const stores = settings->inventory.stores && settings->inventory.storeMarks
        ? recipes::state::storeMarks() : nullptr;
    bool const storesShown = stores && !stores->empty();
    bool const entitiesShown = visuals.entityHighlight && !visuals.highlightEntities.empty();
    if (!entitiesShown) entityCaps = {};
    bool const beamsShown = settings->map.waypointBeam && settings->map.waypoints;
    if (!preferences.chunkBorders && !preferences.hitboxes && !preferences.light && !preferences.redstone && !breaking && !shapesShown && !glowShown && !storesShown
        && !entitiesShown && !beamsShown && !preferences.simulated) return;
    IClientInstance& client = context.mClientInstance;
    auto* player = client.getLocalPlayer();
    if (!player) return;
    try {
        if (shapesShown) {
            std::lock_guard lock(shapeMutex);
            auto const faces = faceMaterial(client);
            int dimensionId = static_cast<int>(player->getDimensionId());
            // The body, not a detached camera: FreeCamera looks at the shape around it.
            Vec3 const body = player->getFeetPos();
            Cell const feet{static_cast<int>(std::floor(body.x)), static_cast<int>(std::floor(body.y)),
                            static_cast<int>(std::floor(body.z))};
            followFeet[dimensionId] = feet;
            shapeCollection.forVisible(dimensionId,
                [&](ShapeId id, ManagedShape const& shape) { drawShape(context, faces, id, shape, false, feet); });
            draftCollection.forVisible(dimensionId,
                [&](ShapeId, ManagedShape const& shape) { drawShape(context, faces, draftKey, shape, true); });
            // Release meshes of removed shapes.
            if (shapeMeshes.size() > shapeCollection.entries().size() + draftCollection.entries().size())
                std::erase_if(shapeMeshes, [&](auto const& entry) {
                    return entry.first == draftKey ? draftCollection.entries().empty() : !shapeCollection.find(entry.first);
                });
        }
        if (breaking) {
            // Faint faces around the allowed cells near the anchor while the
            // button is held; the targeted block is left out so the vanilla
            // outline stays visible.
            auto region = interaction::breaking::region();
            if (region) {
                std::optional<Cell> target;
                auto const& hit = client.getLatestHitResult();
                if (hit.mType == HitResultType::Tile) target = Cell{hit.mBlock.x, hit.mBlock.y, hit.mBlock.z};
                thread_local std::optional<interaction::RestrictionRegion> cachedRegion;
                thread_local std::optional<Cell> cachedTarget;
                thread_local CellSurface restriction;
                thread_local uint64_t restrictionRevision = 0;
                if (cachedRegion != region || cachedTarget != target || !restrictionRevision) {
                    auto cells = region->preview(4);
                    if (target) cells.erase(*target);
                    restriction = cellSurface(cells);
                    ++restrictionRevision;
                    cachedRegion = region;
                    cachedTarget = target;
                }
                auto const material = faceMaterial(client);
                auto [r, g, b] = shapeColor(ShapeColor::White, false);
                CellStyle style{r, g, b, true};
                if (restrictionMesh.stale(restrictionRevision, style, material))
                    buildCellMesh(context.mScreenContext, restrictionMesh, restriction.faces, restriction.lines, style, material,
                                  restrictionRevision);
                if (context.mImpl) drawCellMesh(context.mScreenContext, context.mImpl->mCameraPosition, restrictionMesh, material);
            }
        }
        if (storesShown && context.mImpl) {
            // As faint faces in the accent with their outline, the way a shape is drawn (L-369): a thin line alone
            // was lost against wood and other chests. Rebuilt only when the stores in reach change.
            constexpr double reach = 48;
            Vec3 const eye = player->getPosition();
            int const dimensionId = static_cast<int>(player->getDimensionId());
            std::set<Cell> cells;
            int boxes = 0;
            for (auto const& box : *stores) {
                if (box.dimension != dimensionId || boxes >= 64) continue;
                double const dx = (box.lowX + box.highX + 1) * .5 - eye.x, dy = (box.lowY + box.highY + 1) * .5 - eye.y,
                             dz = (box.lowZ + box.highZ + 1) * .5 - eye.z;
                if (dx * dx + dy * dy + dz * dz > reach * reach) continue;
                ++boxes;
                for (int x = box.lowX; x <= box.highX; ++x)
                    for (int y = box.lowY; y <= box.highY; ++y)
                        for (int z = box.lowZ; z <= box.highZ; ++z) cells.insert({x, y, z});
            }
            thread_local std::set<Cell> storeCells;
            thread_local CellSurface storeSurface;
            thread_local std::uint64_t storeRevision = 0;
            if (cells != storeCells || !storeRevision) storeCells = std::move(cells), storeSurface = cellSurface(storeCells), ++storeRevision;
            if (!storeCells.empty()) {
                auto const material = faceMaterial(client);
                CellStyle const style{ui::palette::accent.r, ui::palette::accent.g, ui::palette::accent.b, true};
                if (storeMesh.stale(storeRevision, style, material))
                    buildCellMesh(context.mScreenContext, storeMesh, storeSurface.faces, storeSurface.lines, style, material, storeRevision);
                drawCellMesh(context.mScreenContext, context.mImpl->mCameraPosition, storeMesh, material);
            }
        }
        auto& dimension = player->getDimension();
        if (preferences.light) drawLightOverlay(context, client, *player, preferences);
        if (preferences.redstone) drawRedstoneOverlay(context, client, *player, preferences);
        if (glowShown) drawHighlightGlow(context, client, *player, visuals);
        if (entitiesShown) drawEntityHighlight(context, client, *player, visuals);
        if (beamsShown) drawWaypointBeams(context, client, *player, settings->map);
        if (preferences.simulated) drawSimulatedChunks(context, client, *player, preferences);
        if (preferences.chunkBorders) {
            auto const& range = dimension.mHeightRange;
            Vec3 const position = player->getPosition();
            Point center{position.x, position.y, position.z};
            // A detached camera looks from away from the body; center the
            // borders on the rendered view instead of the player chunk.
            if (context.mImpl && CameraSessions::instance().detachedCameraActive()) {
                Vec3 const camera = context.mImpl->mCameraPosition;
                center = {camera.x, camera.y, camera.z};
            }
            thread_local ChunkBorderCache borders;
            auto const& groups = borders.get(center, range->mMin, range->mMax);
            std::array<LineBatch, 5> colored{{{groups.yellow, chunkYellow[0], chunkYellow[1], chunkYellow[2]},
                                               {groups.blue, chunkBlue[0], chunkBlue[1], chunkBlue[2]},
                                               {groups.red, chunkRed[0], chunkRed[1], chunkRed[2]},
                                               {groups.purple, chunkPurple[0], chunkPurple[1], chunkPurple[2]},
                                               {groups.teal, chunkTeal[0], chunkTeal[1], chunkTeal[2]}}};
            drawLines(context, colored);
        }
        if (preferences.hitboxes && context.mImpl) {
            Vec3 const camera = context.mImpl->mCameraPosition;
            int const dimensionId = static_cast<int>(player->getDimensionId());
            if (eyeDimension != dimensionId) { clearHitboxTracks(); eyeDimension = dimensionId; }
            uint64_t const tick = player->getLevel().getCurrentTick().tickID;
            ++eyeFrame;
            std::vector<Line> white, red, blue;
            // Only borrow client actors during this pass. No entity pointers or
            // bounds survive world exit or a subsequent frame.
            for (auto* actor : player->getLevel().getRuntimeActorList()) {
                if (!actor || actor == player || &actor->getDimension() != &dimension) continue;
                auto const& bounds = actor->getAABB();
                float const alpha = context.mFrameAlpha;
                Vec3 const simulated = actor->getPosition();
                Vec3 const rendered = actor->getInterpolatedPosition(alpha);
                Point const offset = hitboxRenderOffset({simulated.x,simulated.y,simulated.z},
                                                        {rendered.x,rendered.y,rendered.z});
                Point min = moveHitboxPoint({bounds.min.x,bounds.min.y,bounds.min.z}, offset);
                Point max = moveHitboxPoint({bounds.max.x,bounds.max.y,bounds.max.z}, offset);
                // The dragon's parts take the place of its coarse box, eye and
                // look line: white like other bounds, the head in the eye's red.
                // Each part is held to the display distance on its own, as some
                // reach past the coarse box, and moves between ticks on its own.
                if (auto parts = dragonParts(*actor)) {
                    auto& track = partTracks[actor->getRuntimeID()];
                    track.seenFrame = eyeFrame;
                    for (size_t i = 0; i < parts->size(); ++i) {
                        auto const& part = *(*parts)[i];
                        auto const [lo, hi] = track.parts[i].sample(tick, {part.min.x,part.min.y,part.min.z},
                            {part.max.x,part.max.y,part.max.z}, {simulated.x,simulated.y,simulated.z},
                            {rendered.x,rendered.y,rendered.z}, alpha);
                        if (!hitboxInRange(lo,hi,{camera.x,camera.y,camera.z},preferences.hitboxDistance)) continue;
                        auto box = wireBox(lo,hi);
                        auto& into = i == 0 ? red : white; // The head is first.
                        into.insert(into.end(),box.begin(),box.end());
                    }
                    continue;
                }
                if (!hitboxInRange(min,max,{camera.x,camera.y,camera.z},preferences.hitboxDistance)) continue;
                auto edges = wireBox(min,max);
                white.insert(white.end(),edges.begin(),edges.end());
                // Java shows the eye box and look line for mobs only; items
                // and other eyeless entities keep the white bounds alone.
                if (!actor->hasType(ActorType::Mob)) continue;
                Vec3 const rawEye = actor->getEyePos();
                Point const rawOffset{rawEye.x-simulated.x,rawEye.y-simulated.y,rawEye.z-simulated.z};
                if (!finite(rawOffset)) continue;
                auto& track = eyeTracks[actor->getRuntimeID()];
                track.seenFrame = eyeFrame;
                Point const eye = moveHitboxPoint({rendered.x,rendered.y,rendered.z},
                    track.offset.sample(tick, rawOffset, alpha));
                auto marker = eyeBox(eye);
                red.insert(red.end(),marker.begin(),marker.end());
                Vec3 const view = actor->getViewVector(alpha);
                blue.push_back(lookLine(eye, view.x, view.y, view.z));
            }
            std::erase_if(eyeTracks, [](auto const& entry) { return entry.second.seenFrame != eyeFrame; });
            std::erase_if(partTracks, [](auto const& entry) { return entry.second.seenFrame != eyeFrame; });
            std::array<LineBatch, 3> colored{{{white, 1, 1, 1}, {red, 1, 0, 0}, {blue, 0, 0, 1}}};
            drawLines(context, colored);
        }
    } catch (std::exception const& error) {
        // Rate-limit repeated failures without swallowing the vanilla pass.
        static bool reported = false;
        if (!reported) { runtime.self().getLogger().error("World overlay drawing failed: {}", error.what()); reported = true; }
    }
}
}
namespace shapes {
std::vector<Summary> list() {
    std::lock_guard lock(shapeMutex);
    followWorld();
    std::vector<Summary> result;
    result.reserve(shapeCollection.entries().size());
    for (auto const& [id, shape] : shapeCollection.entries()) result.push_back({id, shape.definition});
    return result;
}
std::optional<ShapeDefinition> find(ShapeId id) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    auto shape = shapeCollection.find(id);
    return shape ? std::optional(shape->definition) : std::nullopt;
}
ShapeId add(ShapeDefinition definition) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    return shapeWorkspace.change([&](auto& values) { return values.add(std::move(definition)); });
}
void edit(ShapeId id, ShapeDefinition definition) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    shapeWorkspace.change([&](auto& values) { values.edit(id, std::move(definition)); });
}
void setVisible(ShapeId id, bool visible) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    shapeWorkspace.change([&](auto& values) { values.setVisible(id, visible); });
}
void rename(ShapeId id, std::string name) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    shapeWorkspace.change([&](auto& values) { values.rename(id,std::move(name)); });
}
bool remove(ShapeId id) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    return shapeWorkspace.change([&](auto& values) { return values.remove(id); });
}
void setVisible(std::vector<ShapeId> const& ids, bool visible) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    shapeWorkspace.change([&](auto& values) {
        for (auto id : ids) if (values.find(id)) values.setVisible(id, visible);
    });
}
void remove(std::vector<ShapeId> const& ids) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    shapeWorkspace.change([&](auto& values) { for (auto id : ids) values.remove(id); });
}
std::optional<Cell> lastFeet(int dimension) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    auto found = followFeet.find(dimension);
    return found == followFeet.end() ? std::nullopt : std::optional(found->second);
}
std::vector<Footprint> footprints(int dimension) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    // Boxes by shape and the revision they were computed for.
    static std::map<ShapeId, std::pair<uint64_t, std::optional<ShapeFootprint>>> cache;
    std::erase_if(cache, [](auto const& entry) { return !shapeCollection.find(entry.first); });
    std::vector<Footprint> result;
    for (auto const& [id, shape] : shapeCollection.entries()) {
        if (shape.definition.dimension != dimension) continue;
        auto& cached = cache[id];
        if (cached.first != shape.revision || !cached.first) cached = {shape.revision, shapeFootprint(shape)};
        if (!cached.second) continue;
        auto area = *cached.second;
        if (auto feet = followFeet.find(dimension); shape.definition.follow && feet != followFeet.end()) {
            auto const shift = followShift(shape.definition, feet->second);
            area = {area.x0 + shift.x, area.z0 + shift.z, area.x1 + shift.x, area.z1 + shift.z};
        }
        result.push_back({id, shape.definition.name, shape.definition.color, shape.definition.visible, area,
                          roundFromAbove(shape.definition)});
    }
    return result;
}
void setDraft(std::optional<ShapeDefinition> definition) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    draftCollection.clear();
    if (definition) draftCollection.add(std::move(*definition));
}
void clear() {
    std::lock_guard lock(shapeMutex);
    draftCollection.clear();
    releaseMeshes = true;
    visuals::highlight::clearMarks();
    followFeet.clear();
    shapeWorkspace.leave();
    joiningLocal = false;
}
Storage storage() {
    std::lock_guard lock(shapeMutex);
    followWorld();
    return shapeWorkspace.failedToLoad() ? Storage::LoadFailed
        : shapeWorkspace.persistent() ? Storage::Saved : Storage::Session;
}
}
void start() {
    if (installed) return;
    try {
        installed = WorldLines::hook(true) == 0;
        if (!installed) throw std::runtime_error("Could not install world overlay render hook");
        exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>(
            [](auto&) { shapes::clear(); });
        if (!exitListener) throw std::runtime_error("Could not subscribe shape world exit");
#ifdef LAMIUM_SHAPE_TRACE
        identitySamples = 0;
#endif
        auto& bus = ll::event::EventBus::getInstance();
        startJoinListener = bus.emplaceListener<ll::event::ClientStartJoinLevelEvent>(
            [](auto& event) { shapes::clear(); std::lock_guard lock(shapeMutex); joiningLocal = event.isJoiningLocalServer(); });
        joinListener = bus.emplaceListener<ll::event::ClientJoinLevelEvent>(joinWorld);
        if (!startJoinListener || !joinListener) throw std::runtime_error("Could not subscribe shape world entry");
    } catch (...) { stop(); throw; }
}
void stop() {
    for (auto* listener : {&startJoinListener,&joinListener}) if (*listener) {
        ll::event::EventBus::getInstance().removeListener(*listener);
        listener->reset();
    }
    if (exitListener) {
        ll::event::EventBus::getInstance().removeListener(exitListener);
        exitListener.reset();
    }
    shapes::clear();
    if (installed && WorldLines::unhook(true)) installed = false;
}
}
