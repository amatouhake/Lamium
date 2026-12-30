#include "features/map/Minimap.h"
#include "app/PlayerEye.h"
#include "features/map/MinimapLayout.h"
#include "features/map/MapBlocks.h"
#include "features/map/MapCave.h"
#include "features/map/MapColors.h"
#include "features/map/MapImage.h"
#include "features/map/MapRadar.h"
#include "features/map/MapRegion.h"
#include "features/map/MapStore.h"
#include "features/map/SharedMapSession.h"
#include "features/map/MapImageExport.h"
#include "features/map/RadarFaces.h"
#include "features/map/MapLayers.h"
#include "features/map/WaypointSession.h"
#include "features/map/Waypoints.h"
#include "features/map/MapTiles.h"
#include "features/map/MapView.h"
#include "features/map/MapSlime.h"
#include "features/map/PlayerPositions.h"
#include "overlay/SimulatedChunks.h"
#include "features/information/InfoLines.h"
#include "features/inspection/render/ItemIcon.h"
#include "mc/world/item/ItemStack.h"
#include "ui/Localization.h"
#include "features/information/SlimeChunk.h"
#include "features/information/InfoHud.h"
#include "features/camera/CameraSessions.h"
#include "features/camera/ViewFeet.h"
#include "features/visuals/PackImage.h"
#include "app/FrameStages.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "ui/Widgets.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/memory/Symbol.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/client/ClientJoinLevelEvent.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/client/renderer/TextureGroup.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/network/ClientNetworkHandler.h"
#include "mc/network/packet/AvailableCommandsPacket.h"
#include "mc/network/packet/AvailableCommandsPacketPayload.h"
#include "mc/legacy/ActorUniqueID.h"
#include "mc/world/actor/player/PlayerListEntry.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/PlayerLocationReceiver.h"
#include "mc/deps/core/container/Blob.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/image/Image.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core_graphics/ImageBuffer.h"
#include "mc/client/renderer/block/BlockGraphics.h"
#include "mc/client/renderer/texture/TextureUVCoordinateSet.h"
#include "mc/common/FacingID.h"
#include "mc/deps/core_graphics/ImageDescription.h"
#include "mc/deps/core_graphics/enums/TextureFormat.h"
#include "mc/world/level/biome/biome_color_sampling/BiomeColorSampling.h"
#include "mc/client/world/level/biome/biome_color_sampling/TessellationPolicy.h"
#include "mc/deps/core/math/Color.h"
#include "mc/world/level/block/TintMethod.h"
#include "mc/world/level/block/components/BlockMaterialInstance.h"
#include "mc/world/level/block/components/BlockMaterialInstancesComponent.h"
#include "mc/world/level/material/Material.h"
#include "mc/world/phys/AABB.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/BrightnessPair.h"
#include "mc/world/level/biome/Biome.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/level/Level.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorType.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <format>
#include <string>
#include <unordered_map>

namespace lamium::map {
namespace {
// Texture side: enough for the usual size, finer while enlarged.
constexpr int normalPixels = 256, enlargedPixels = 512;
std::atomic<bool> enlargeHeld{false};
std::atomic<bool> facesHeld{false}; // The radar's hold key flips faces and dots.
// Per-frame scan budget; one chunk is the smallest step, so a frame may run
// over by one chunk's scan.
constexpr double scanBudgetSeconds = .0015, recordBudgetSeconds = .001;
// Kept around the player beyond the widest view (enlarged, turning) so
// zooming back is instant and an enlarged map does not evict what it shows.
// A display bound only: the recording walk carries its progress out to the
// view distance itself (L-206 review), so this can stay small.
int const keepChunks = chunkRadius(zoomSteps.back() * 2, true) + 4;
// How far the recording rescans complete chunks for changes; farther ones
// are taken once per visit, so a wide range does not keep the budget busy.
int const recordStaleRadius = 16;

std::atomic<unsigned> worldGeneration{0};
// How far the frame is between two ticks, as the world was drawn. The map
// center and the radar dots both use positions interpolated by it; mixing
// ticked mob positions with a smoothly moving center made dots wobble.
std::atomic<float> frameAlpha{1.f};
LL_TYPE_INSTANCE_HOOK(FrameAlphaHook, ll::memory::HookPriority::Normal, LevelRendererPlayer,
    &LevelRendererPlayer::$renderEntityEffects, void, BaseActorRenderContext& context) {
    origin(context);
    try {
        if (auto* player = context.mClientInstance.getLocalPlayer()) {
            float alpha = context.mFrameAlpha;
            if (std::isfinite(alpha)) frameAlpha = std::clamp(alpha, 0.f, 1.f);
            // The death screen hides the HUD, so the death is noticed here.
            waypoints::watchDeath(context.mClientInstance);
        }
    } catch (...) {}
}
bool hooked = false;
// The commands the server lets this player run arrive in one list; /tp in it
// means teleport really works, also when LeviLamina forces commands on in a
// world without cheats. -1 unknown, reset per world.
std::atomic_int tpListed{-1};
LL_TYPE_INSTANCE_HOOK(CommandListHook, ll::memory::HookPriority::Normal, ClientNetworkHandler,
    &ClientNetworkHandler::$handle, void, NetworkIdentifier const& source, AvailableCommandsPacket const& packet) {
    try {
        bool listed = false;
        for (auto const& command : packet.mCommands.get())
            if (command.name.get() == "tp" || command.name.get() == "teleport") listed = true;
        tpListed = listed;
    } catch (...) {}
    origin(source, packet);
}
bool commandsHooked = false;
// An actor's feet, interpolated for this frame.
Vec3 drawnFeet(Actor const& actor) {
    auto feet = actor.getFeetPos(), position = actor.getPosition();
    auto drawn = actor.getInterpolatedPosition(frameAlpha.load());
    return {drawn.x, drawn.y - (position.y - feet.y), drawn.z};
}
ll::event::ListenerPtr exitListener, joinListener;

ResourceLocation const& textureLocation() {
    // Never destroyed: its destructor is game code, which must not run while
    // the process tears down after the game.
    static auto const* location = new ResourceLocation(Core::PathView("lamium/minimap"), ResourceFileSystem::Raw);
    return *location;
}
double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

struct Diagnostics {
    int lines = 0;
    double windowStart = 0;
    int composes = 0, uploads = 0, chunks = 0;
    double composeSeconds = 0, uploadSeconds = 0, scanSeconds = 0;
    void log(std::string const& text) {
        // Bounded: the log is for the first runs of the map.
        if (lines >= 120) return;
        ++lines;
        try { Runtime::instance().self().getLogger().info("Minimap: {}", text); } catch (...) {}
    }
    // `recorded`: the recording range by what was seen (never, missing,
    // partial, complete) and how far the client had chunks, to tell
    // unvisited chunks from what the client never sent.
    void report(double time, size_t tiles, ScanGrid::Counts recorded) {
        if (windowStart == 0) { windowStart = time; return; }
        if (time - windowStart < 30) return;
        log(std::format("{} composes avg {:.2f} ms, {} uploads avg {:.2f} ms, {} chunks scanned avg {:.3f} ms, {} tiles kept, "
                        "recording range {} unseen / {} missing / {} partial / {} complete, reach {} chunks",
            composes, composes ? composeSeconds * 1000 / composes : 0., uploads, uploads ? uploadSeconds * 1000 / uploads : 0.,
            chunks, chunks ? scanSeconds * 1000 / chunks : 0., tiles, recorded.seen[0], recorded.seen[1], recorded.seen[2],
            recorded.seen[3], recorded.reach));
        *this = Diagnostics{lines, time};
    }
};

struct State {
    TileCache surface, cave; // Each view keeps its own data, so switching is instant.
    // What each scan path has seen around the player, apart from the display
    // cache and its eviction (L-206 review, L-210).
    ScanGrid surfaceGrid, caveGrid; // The minimap's display scans.
    ScanGrid recordGrid;            // The surface recording scan.
    ScanGrid recordCaveGrid;        // The cave recording scan (L-228).
    ViewSwitch recordView;          // The recording view, independent of the HUD.
    bool recordCaveTurn = false;    // Surface and cave take turns on the budget.
    double recordBlocks = 0;        // Logged when it changes.
    unsigned generation = ~0u, storeEpoch = ~0u;
    int dimension = -1;
    unsigned revision = 0;
    ViewSwitch automatic;
    std::optional<int> layer; // Cave view height; see stableLayer.
    std::vector<std::uint32_t> terrain, image;
    // Slime chunks over the terrain (L-295), built with it.
    std::vector<std::uint8_t> slime;
    unsigned slimeComposes = ~0u;
    information::SlimeChunkCache slimeCache;
    struct Key {
        double x = NAN, z = NAN, yaw = NAN;
        int zoom = -1, pixels = 0;
        bool round = false, rotate = false, cave = false;
        unsigned revision = ~0u;
        bool operator==(Key const&) const = default;
    } composed;
    // What the uploaded image shows on top of the terrain.
    struct Overlay {
        unsigned composes = ~0u;
        double angle = NAN, x = NAN, y = NAN;
        bool visible = false;
        // The FreeCamera arrow at the map center: the map follows the camera,
        // so its heading needs a marker of its own (L-286).
        bool camera = false;
        double cameraAngle = 0;
        bool slime = false;
        std::vector<PlacedDot> dots;
        struct Mark {
            double x, y;
            int color;
            bool temporary = false;
            bool cross = false; // A death's waypoint (L-328).
            bool shared = false;
            bool operator==(Mark const&) const = default;
        };
        std::vector<Mark> marks;
        struct Outline {
            std::array<Point, 4> corners;
            std::uint32_t color;
            // L-296: placements filled with corner marks; shapes a plain
            // line, round ones along `ring` instead of the corners.
            bool placement = false;
            bool shared = false; // Glows, as a shared waypoint does (L-507)
            std::vector<Point> ring;
            bool operator==(Outline const&) const = default;
        };
        std::vector<Outline> outlines;
        std::vector<SimulatedSegment> simSegments;
        bool operator==(Overlay const&) const = default;
    } shown;
    // Simulation distance edges in chunk coordinates (L-490), rebuilt only when
    // the players' chunks or the range change; projection stays per frame.
    struct SimCache {
        bool built = false;
        int dimension = 0, range = 0;
        std::vector<overlay::simulated::Chunk> exact, locator;
        std::vector<overlay::simulated::MapEdge> edges;
    } simCache;
    unsigned composes = 0;
    double evictedAt = 0;
    bool uploaded = false, failed = false, everUploaded = false;
    int textureSize = 0;
    int texturesLogged = 0, tintsLogged = 0, fallbacksLogged = 0, addOnsLogged = 0;
    Diagnostics diagnostics;
};
State state;
// The automatic view at the player's place, for the world map's initial
// cave/surface choice (L-228). A forced HUD view does not change it.
std::atomic<ViewMode> playerView{ViewMode::Surface};
std::atomic<bool> playerViewAtCamera{false};
// Fill for ground not loaded yet: the card color, half transparent.
constexpr std::uint32_t unknownFill = ui::packed(ui::palette::panel, 150 / 255.f);

void releaseTexture(IClientInstance& client) {
    if (!state.uploaded) return;
    state.uploaded = false;
    try {
        if (auto group = client.getTextureGroup()) group->unloadTexture(textureLocation(), false);
    } catch (...) {}
}
void forget() {
    state.surface.clear();
    state.cave.clear();
    // Every chunk is scanned (and recorded) again in a new world, dimension
    // or after the saved map changed.
    state.surfaceGrid.clear();
    state.caveGrid.clear();
    state.recordGrid.clear();
    state.recordCaveGrid.clear();
    state.recordView = {};
    state.recordCaveTurn = false;
    state.automatic = {};
    playerView = ViewMode::Surface;
    state.layer.reset();
    state.terrain.clear();
    state.image.clear();
    state.composed = {};
    state.shown = {};
    state.simCache = {};
    ++state.revision;
}
// How a block shows on the map, by block state. Texture averages are cached
// by path, since many states share a texture.
struct BlockLook {
    std::uint32_t color = 0; // Untinted top texture average; 0: use the map color.
    std::uint16_t block = 0; // Its number (MapBlocks.h) when `color` is its look; the map keeps it (L-509).
    TintMethod tint = TintMethod::None;
    bool skip = false;    // Not drawn; the map looks through it.
    bool pending = false; // The client's stand-in for blocks not received yet.
    bool cover = false; // Thin but covers its column (snow layers, carpets).
};
std::unordered_map<std::uint64_t, BlockLook> blockLooks;
std::unordered_map<std::uint16_t, std::uint32_t> savedLooks; // Looks of saved blocks, by number.
std::unordered_map<std::string, std::uint32_t> textureColors;
// Starts over in another world or dimension, and after the saved map was
// attached or cleared, so every chunk is scanned (and recorded) again.
void follow(int dimension) {
    unsigned generation = worldGeneration.load(), epoch = store::epoch();
    if (generation == state.generation && dimension == state.dimension && epoch == state.storeEpoch) return;
    forget();
    // A new world may bring other resource packs.
    if (generation != state.generation) {
        blockLooks.clear();
        savedLooks.clear();
        textureColors.clear();
        faces::forget(nullptr);
    }
    state.generation = generation;
    state.dimension = dimension;
    state.storeEpoch = epoch;
}

// Texture images loaded per frame; the first view of a new area loads many.
constexpr int textureLoadsPerFrame = 6;
constexpr size_t looksPerFrame = 32;
int textureLoadsLeft = 0;

std::uint32_t textureAverage(IClientInstance& client, ResourceLocation const& location) {
    auto image = visuals::readPackImage(client.getResourcePackManager(), location.mPath->value);
    if (!image) return 0;
    size_t count = size_t(image->width) * image->height;
    auto color = count ? averageColor(image->rgba.data(), count).value_or(0) : 0;
    // The first loads show whether texture images arrive as expected.
    if (++state.texturesLogged <= 8)
        state.diagnostics.log(std::format("texture {} {}x{} -> {:08x}", location.mPath->value, image->width, image->height, color));
    return color;
}
// A texture's color, cached by path; 0 for the missing texture or an image
// that cannot be read. Empty while the frame's texture loads are used up.
std::optional<std::uint32_t> textureColor(IClientInstance& client, ResourceLocation const& location) {
    auto const& path = location.mPath->value;
    if (!knownTexture(path)) return 0u;
    if (auto cached = textureColors.find(path); cached != textureColors.end()) return cached->second;
    if (textureLoadsLeft <= 0) return std::nullopt;
    --textureLoadsLeft;
    return textureColors[path] = textureAverage(client, location);
}
// The game's component id of block material instances (L-324), zero until
// the game assigned it or when the symbol is not found.
// `Block::tryGetComponent<BlockMaterialInstancesComponent>` is not in the
// symbol data; the id behind it is. Resolved at run time, never imported:
// game imports are delay-loaded, so an imported variable reads a stub.
unsigned short materialInstancesId() {
    static_assert(sizeof(Bedrock::typeid_t<void>) == sizeof(unsigned short));
    static auto const* id = static_cast<unsigned short const*>(
        ll::memory::SymbolView("?id@?1???$type_id@XUBlockMaterialInstancesComponent@@@Bedrock@@YA?AV?$typeid_t@X@1@XZ@4V21@A")
            .resolve(true));
    return id ? *id : 0;
}
// What tryGetComponent does: the block state's storage, then its type's;
// the payload follows the stored base.
BlockMaterialInstancesComponent const* materialInstances(Block const& block, unsigned short id) {
    Bedrock::typeid_t<void> const typeId(id);
    auto* base = block.mComponents->_findComponentBase(typeId);
    if (!base) base = block.getBlockType().mComponents->_findComponentBase(typeId);
    return base ? reinterpret_cast<BlockMaterialInstancesComponent const*>(&base[1]) : nullptr;
}
struct TopMaterial {
    BlockMaterialInstance const* instance = nullptr;
    std::string why; // For the log: id, component, faces seen.
};
// The material instance an add-on block shows on top ("up", else "*").
TopMaterial topMaterial(Block const& block) {
    TopMaterial top;
    auto id = materialInstancesId();
    auto const* component = id ? materialInstances(block, id) : nullptr;
    top.why = std::format("id {} component {}", id, component ? "yes" : "no");
    if (!component) return top;
    int best = 0;
    top.why += " faces";
    for (auto const& [face, instance] : *component->mMaterials) {
        top.why += std::format(" '{}'", face.getString());
        int rank = topFaceRank(face.getString());
        if (rank < 0 || instance.mTextureName->mValue.empty() || (top.instance && rank >= best)) continue;
        top.instance = &instance;
        best = rank;
    }
    return top;
}
// Null while the frame's texture loads are used up; the chunk waits.
BlockLook const* blockLook(IClientInstance& client, Block const& block) {
    std::uint64_t key = block.mSerializationIdHash;
    if (auto found = blockLooks.find(key); found != blockLooks.end()) return &found->second;
    BlockLook look;
    auto const& type = block.getBlockType();
    auto material = type.mMaterial->mType;
    using Material = SharedTypes::v1_26_20::MaterialType;
    look.tint = type.mTintMethod;
    if (material == Material::Air || material == Material::Glass || material == Material::StructureVoid
        || material == Material::Barrier || material == Material::Portal) look.skip = true;
    else if (material == Material::ClientRequestPlaceholder) look.pending = true;
    bool const drawn = !look.skip && !look.pending;
    std::string graphicsPath;
    std::uint32_t graphicsColor = 0;
    if (!drawn) {}
    else if (auto const* graphics = BlockGraphics::getForBlock(block)) {
        auto const& shape = *graphics->mVisualShape;
        AABB buffer{};
        auto const& visual = type.getVisualShape(block, buffer);
        // Either shape may span the column: a carpet's graphics shape reads
        // as its center only ((0.4,0.4)-(0.6,0.6)) while the block type's
        // own shape is the full footprint (found in game, 2026-10-18).
        bool const plant = material == Material::Plant;
        auto covers = [&](float x0, float x1, float z0, float z1) { return coversColumn(plant, x1 - x0, z1 - z0); };
        look.cover = covers(shape.min.x, shape.max.x, shape.min.z, shape.max.z)
                     || covers(visual.min.x, visual.max.x, visual.min.z, visual.max.z);
        auto const& uv = graphics->getTexture(static_cast<std::uint64_t>(FacingID::Up), type.getVariant(block));
        graphicsPath = uv.sourceFileLocation->mPath->value;
        auto color = textureColor(client, *uv.sourceFileLocation);
        if (!color) return nullptr;
        graphicsColor = *color;
    }
    // No look from BlockGraphics (none, the missing texture, or unreadable):
    // an add-on block's own texture from its material instances (L-324).
    bool const addOn = drawn && addOnBlock(block.getTypeName());
    std::string materialName, materialPath, materialWhy = "not read";
    std::uint32_t materialColor = 0;
    TintMethod materialTint = TintMethod::None;
    if (addOn && !graphicsColor && versionSensitiveAllowed(capabilities::Id::MapMaterialInstances)) {
        auto found = topMaterial(block);
        materialWhy = std::move(found.why);
        if (auto const* top = found.instance) {
            materialName = top->mTextureName->mValue;
            materialTint = top->mTintMethod;
            auto uv = BlockGraphics::getTextureUVCoordinateSet(materialName, 0, 0);
            materialPath = uv.sourceFileLocation->mPath->value;
            auto color = textureColor(client, *uv.sourceFileLocation);
            if (!color) return nullptr;
            materialColor = *color;
        }
    }
    auto const source = lookSource(graphicsColor, materialColor);
    if (source == LookSource::Graphics) look.color = graphicsColor;
    else if (source == LookSource::MaterialInstance) {
        look.color = materialColor;
        if (materialTint != TintMethod::None) look.tint = materialTint;
    }
    if (look.color) look.block = blockStates().intern(block.mSerializationId->toBinaryNbt());
    // Where the first add-on blocks' colors come from.
    if (addOn && ++state.addOnsLogged <= 8)
        state.diagnostics.log(std::format("add-on block {} texture '{}' material instance '{}' -> '{}' ({}) image {} "
                                          "color {:08x} from {}",
                                          block.getTypeName(), graphicsPath, materialName, materialPath, materialWhy,
                                          source == LookSource::MapColor ? "no" : "yes", look.color, lookSourceName(source)));
    // Which blocks fall back or stand in, for the first runs of the feature.
    if ((look.pending || (!look.skip && !look.color)) && ++state.fallbacksLogged <= 8)
        state.diagnostics.log(std::format("{} {}", look.pending ? "stand-in block" : "no texture color for",
                                          block.getTypeName()));
    return &blockLooks.emplace(key, look).first->second;
}
// The tint the world's block renderer applies, so biome-specific foliage
// (swamps) matches the world. The getMap* samplers are the cartography map's
// colors and missed it (2026-10-07).
// Set when the renderer's tint was not ready; the chunk is scanned again soon.
bool tintNotReady = false;
// The current column used the stand-in map tint.
bool columnProvisional = false;
Tint biomeTint(TintMethod tint, BlockSource& region, BlockPos const& pos, Block const& block) {
    if (tint == TintMethod::None || tint == TintMethod::RedStoneWire || tint >= TintMethod::Size) return {};
    auto value = BiomeColorSampling::getTessellationPolicy(tint).get(block, region, pos, nullptr);
    if (usableTint(value.r, value.g, value.b)) return tintOf(value.r, value.g, value.b);
    // Not ready yet: the cartography map's tint for now (it misses swamp
    // foliage but is never black), and the chunk is scanned again.
    tintNotReady = true;
    auto const& biome = region.getBiome(pos);
    int sample;
    switch (tint) {
    case TintMethod::Grass: sample = BiomeColorSampling::getMapGrassColor(biome, pos); break;
    case TintMethod::DefaultFoliage: sample = BiomeColorSampling::getMapDefaultFoliageColor(biome, pos); break;
    case TintMethod::BirchFoliage: sample = BiomeColorSampling::getMapBirchFoliageColor(biome, pos); break;
    case TintMethod::EvergreenFoliage: sample = BiomeColorSampling::getMapEvergreenFoliageColor(biome, pos); break;
    case TintMethod::DryFoliage: sample = BiomeColorSampling::getMapDryFoliageColor(biome, pos); break;
    case TintMethod::Water: sample = BiomeColorSampling::getWaterColor(biome, pos); break;
    default: return {};
    }
    if (++state.tintsLogged <= 4)
        state.diagnostics.log(std::format("renderer tint {} not ready at {} {} {}; map tint used", static_cast<int>(tint),
                                          pos.x, pos.y, pos.z));
    auto part = [&](int shift) { return static_cast<std::uint8_t>((sample >> shift) & 0xFF); };
    return {part(16), part(8), part(0)};
}
std::uint32_t mapColor(BlockSource& region, BlockPos const& pos, Block const& block) {
    auto color = block.getBlockType().getMapColor(region, pos, block);
    if (!(color.a > 0)) return 0;
    auto byte = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
    return packColor(byte(color.r), byte(color.g), byte(color.b));
}
#ifdef LAMIUM_FRAME_PROFILE
bool recordingScan = false; // L-429: the tallies are the recording scan's only.
#define RECORD_TALLY(name) do { if (recordingScan) LAMIUM_STAGE_TALLY(name, 1); } while (false)
#else
#define RECORD_TALLY(name) do {} while (false)
#endif
enum class Scan { Done, Waiting };
// Set by the column scans when a block had not arrived; the column stays unknown.
bool sawPending = false;
// A cave column used a client stand-in as its floor or wall. It is recorded
// with a stand-in color, but does not make the chunk retry forever (L-228).
bool sawStandIn = false;
SeenBlock blockColor(BlockLook const& look, BlockSource& region, BlockPos const& pos, Block const& block) {
    if (!look.color) return {mapColor(region, pos, block)};
    tintNotReady = false;
    auto tint = biomeTint(look.tint, region, pos, block);
    if (tintNotReady) sawPending = columnProvisional = true;
    // No number left for the block: its color alone.
    if (!look.block) return {lookColor(look.color, tint)};
    return {look.color, look.block, tint};
}
// The look of a block the saved map names, in the packs in use. Empty while
// the frame's texture loads are used up.
std::optional<std::uint32_t> savedLook(IClientInstance& client, std::uint16_t number) {
    if (auto found = savedLooks.find(number); found != savedLooks.end()) return found->second;
    std::uint32_t value = lookNone;
    if (auto tag = CompoundTag::fromBinaryNbt(blockStates().state(number)))
        if (auto block = Block::tryGetFromRegistry(*tag)) {
            auto const* look = blockLook(client, *block);
            if (!look) return std::nullopt;
            if (look->color) value = look->color;
        }
    return savedLooks[number] = value;
}
// The looks the world map's images wait for, a few each frame.
void readLooks(IClientInstance& client) {
    auto blocks = store::unreadBlocks(looksPerFrame);
    if (blocks.empty()) return;
    textureLoadsLeft = textureLoadsPerFrame;
    for (auto block : blocks) {
        auto look = savedLook(client, block);
        if (!look) return;
        store::setLook(block, *look);
    }
}
// One surface column, from one above the heightmap position down (see
// columnBlockWins): a covering block (snow layer, carpet) wins, blocks that
// are not drawn (glass) are looked through. Colors are what the world shows:
// the top texture's average times the biome tint.
std::optional<Column> surfaceColumn(IClientInstance& client, BlockSource& region, int x, int z, short minY,
                                    short maxY, bool voidFloor) {
    auto top = region.getHeightmapPos(BlockPos{x, 0, z});
    // A column at the build limit starts at maxY - 1, never above the world.
    int y = std::min<int>(top.y + 1, maxY - 1);
    for (int steps = 0; y >= minY && steps < 16; --y, ++steps) {
        BlockPos pos{x, y, z};
        auto const& block = region.getBlock(pos);
        auto const* look = blockLook(client, block);
        if (!look) return std::nullopt;
        if (look->pending) { sawPending = true; return Column{}; }
        if (!columnBlockWins(look->skip, look->cover, y, top.y)) continue;
        auto seen = blockColor(*look, region, pos, block);
        if (auto color = seen.color()) return Column{color, static_cast<std::int16_t>(y), seen.block, seen.tint};
    }
    // Nothing to stand on: the End's void is known and as dark as a drop.
    // Elsewhere a section not received yet reads as air, not as a stand-in;
    // recording it as known saved black over explored land (2026-10-07).
    if (voidFloor) return Column{caveDeep, minY};
    sawPending = true;
    return Column{};
}
// One cave column around the player's height `layer`. The read stops at the
// first floor above the deep window's bottom; a tile that still needs block
// data returns null so the scan waits.
std::optional<Column> caveColumnAt(IClientInstance& client, BlockSource& region, int x, int z, int layer, short minY,
                                   short maxY) {
    int top = std::min<int>(maxY - 1, layer + caveAbove), bottom = std::max<int>(minY, layer - caveBelow);
    bool failed = false;
    auto solidAt = [&](int y) {
        if (failed || y < minY || y >= maxY) return false;
        auto const* look = blockLook(client, region.getBlock(BlockPos{x, y, z}));
        if (!look) { failed = true; return false; }
        // Stand-ins the client never asked for are mostly hidden rock: draw
        // them as rock without a color rather than leaving holes.
        return look->pending || (!look->skip && look->cover);
    };
    auto hit = caveFloorFrom(solidAt, top, layer, bottom);
    if (failed) return std::nullopt;
    SeenBlock floor;
    bool standIn = false;
    if (hit.kind == CaveHit::Kind::Floor) {
        BlockPos pos{x, hit.y, z};
        auto const& block = region.getBlock(pos);
        if (auto const* look = blockLook(client, block); look) {
            if (look->pending) standIn = true;
            else floor = blockColor(*look, region, pos, block);
        }
    } else if (hit.kind == CaveHit::Kind::Wall) {
        auto pendingAt = [&](int y) {
            if (y < minY || y >= maxY) return false;
            auto const* look = blockLook(client, region.getBlock(BlockPos{x, y, z}));
            return look && look->pending;
        };
        standIn = pendingAt(layer) || pendingAt(layer + 1);
    }
    if (standIn) {
        // Let saved colors stand in for this column; if there are none, the
        // wall/floor color is kept without marking the whole chunk partial.
        columnProvisional = true;
        sawStandIn = true;
    }
    return caveColumn(hit, layer, floor);
}
// Where a scanned cache meets the saved world map: chunks it scans are
// recorded there, and chunks the client has not loaded are filled from it.
struct Saved {
    bool on = false;
    MapLayer layer;
};
Scan scanChunk(IClientInstance& client, BlockSource& region, TileCache& cache, ChunkKey key, bool cave, int layer,
               double time, Saved saved) {
    std::array<Column, 256> columns{};
    bool loaded = false, stored = false, fromSaved = false;
    sawPending = false;
    sawStandIn = false;
    short minY = region.getMinHeight(), maxY = region.getMaxHeight();
    BlockPos origin{key.x * 16, std::max<int>(minY, std::min<int>(layer, maxY - 1)), key.z * 16};
    std::array<bool, 256> provisional{};
    ColumnMask produced{}, scanned{};
    if (region.getChunkAt(origin)) {
        for (int dz = 0; dz < 16; ++dz)
            for (int dx = 0; dx < 16; ++dx) {
                int x = origin.x + dx, z = origin.z + dz;
                columnProvisional = false;
                auto column = cave ? caveColumnAt(client, region, x, z, layer, minY, maxY)
                                   : surfaceColumn(client, region, x, z, minY, maxY, state.dimension == 2);
                if (!column) return Scan::Waiting;
                columns[static_cast<size_t>(columnIndex(x, z))] = *column;
                provisional[static_cast<size_t>(columnIndex(x, z))] = columnProvisional;
                // Blocks not received yet are the client's stand-ins, so
                // every other column is known, empty or not.
                loaded = loaded || column->color;
            }
        for (size_t i = 0; i < columns.size(); ++i) {
            scanned[i] = columns[i].color != 0;
            produced[i] = scanned[i] && !provisional[i];
        }
        // Saved colors stand in for blocks not received yet and for the
        // stand-in tint, like outside the render distance (maintainer,
        // 2026-10-07); the stand-in tint shows only where nothing is saved.
        std::array<Column, 256> known{};
        if ((sawPending || sawStandIn) && saved.on && store::cached(saved.layer, key, known)) {
            fillFromSaved(columns, provisional, known);
            fromSaved = true;
            for (size_t i = 0; i < columns.size(); ++i)
                if (provisional[i] && savedUsable(known[i])) scanned[i] = false;
            loaded = true;
        }
        // Do not record stand-in colors over a saved region that has not
        // merged yet: that masked cave terrain until the next rescan (L-228
        // rejoin feedback). The chunk is retried after the load.
        if ((sawPending || sawStandIn) && saved.on && !store::ensureReady(saved.layer, key)) return Scan::Waiting;
    } else if (saved.on) {
        store::cached(saved.layer, key, columns);
        // Others' land where one's own has none; `stored` keeps it from being recorded.
        if (std::array<Column, 256> shared{}; sharedMap::chunk(saved.layer, key, shared))
            for (size_t i = 0; i < columns.size(); ++i)
                if (!(columns[i].color >> 24)) columns[i] = shared[i];
        stored = loaded = fromSaved = std::ranges::any_of(columns, [](Column const& c) { return c.color >> 24 != 0; });
    }
    // Saved columns show in today's looks (L-509); what is recorded stays as it was saved.
    auto drawn = columns;
    if (fromSaved)
        for (auto& column : drawn) {
            if (!column.block) continue;
            auto look = savedLook(client, column.block);
            if (!look) return Scan::Waiting;
            column.color = colorNow(column, *look);
        }
    auto* existing = cache.find(key);
    bool same = existing && existing->loaded == loaded && existing->layer == layer && existing->partial == sawPending
        && existing->stored == stored && drawn == existing->columns;
    auto& tile = cache.put(key);
    tile.scannedAt = time;
    if (saved.on && loaded && !stored && (!same || store::needsRevision(saved.layer, key)
                                        || !std::all_of(produced.begin(), produced.end(), [](bool value) { return value; })))
        store::record(saved.layer, key, columns, produced, scanned);
    if (same) {
        RECORD_TALLY(Unchanged);
        return Scan::Done;
    }
    tile.columns = drawn;
    tile.loaded = loaded;
    tile.layer = layer;
    tile.partial = sawPending;
    tile.stored = stored;
    cache.changed(key);
    ++state.revision;
    return Scan::Done;
}
// The due chunks nearest first, until the time budget runs out. A scan
// waiting for texture resources is tried first on the path's next call.
// `round`: the range is the disc the client loads (recording), not the
// square a view shows; `staleRadius`: how far complete chunks are rescanned
// for changes - the recording takes a far chunk once per visit.
// Whether a loaded chunk that was incomplete still waits for its blocks: the
// surface of a few columns still reads as the client's stand-in. Cheap next to
// a whole scan (L-210); anything else (no chunk, a texture not loaded yet, a
// real block) says look properly.
bool stillWaiting(IClientInstance& client, BlockSource& region, ChunkKey key) {
    short minY = region.getMinHeight(), maxY = region.getMaxHeight();
    BlockPos origin{key.x * 16, std::max<int>(minY, std::min<int>(0, maxY - 1)), key.z * 16};
    if (!region.getChunkAt(origin)) return false;
    for (auto [dx, dz] : std::array<std::pair<int, int>, 5>{{{8, 8}, {3, 3}, {12, 3}, {3, 12}, {12, 12}}}) {
        auto top = region.getHeightmapPos(BlockPos{origin.x + dx, 0, origin.z + dz});
        for (int y : {top.y, top.y + 1}) {
            if (y < minY || y >= maxY) continue;
            auto const* look = blockLook(client, region.getBlock(BlockPos{origin.x + dx, y, origin.z + dz}));
            if (!look || !look->pending) return false;
        }
    }
    return true;
}
void scan(IClientInstance& client, LocalPlayer& player, TileCache& cache, ScanGrid& grid, double centerX, double centerZ,
          bool cave, int layer, double blocks, bool rotate, double time, Saved saved, double budget = scanBudgetSeconds,
          bool round = false, int staleRadius = 1 << 20) {
    auto& region = player.getDimensionBlockSource();
    auto center = chunkOf(blockFloor(centerX), blockFloor(centerZ));
    auto start = now();
    textureLoadsLeft = textureLoadsPerFrame;
    if (!cave) layer = 0;
    int const radius = chunkRadius(static_cast<int>(blocks), rotate), tolerance = cave ? 0 : 1 << 20;
    state.diagnostics.chunks += scanBatch(grid, center, radius, round, time, layer, tolerance, staleRadius,
        [&](ChunkKey key) -> std::optional<Seen> {
            // The surface view probes incomplete chunks before scanning them.
            if (auto const* cell = grid.find(key); !cave && cell && probeFirst(*cell) && stillWaiting(client, region, key)) {
                RECORD_TALLY(Probed);
                return cell->seen;
            }
            if (scanChunk(client, region, cache, key, cave, layer, time, saved) == Scan::Waiting) {
                RECORD_TALLY(Waiting);
                return std::nullopt;
            }
            RECORD_TALLY(Scanned);
            auto const* tile = cache.find(key);
            return tile ? seenOf(*tile) : Seen::Missing;
        },
        [&] { return now() - start >= budget; });
    state.diagnostics.scanSeconds += now() - start;
    RECORD_TALLY(Batches);
    if (now() - start >= budget) RECORD_TALLY(BudgetStops);
    if (time - state.evictedAt > 1) {
        // Around every path's center, not only this one's: the recording
        // follows the player while the display may follow a far camera.
        std::vector<ChunkKey> centers;
        for (auto const* path : {&state.surfaceGrid, &state.caveGrid, &state.recordGrid, &state.recordCaveGrid})
            if (path->following()) centers.push_back(path->center());
        state.surface.evict(centers, keepChunks);
        state.cave.evict(centers, keepChunks);
        state.evictedAt = time;
    }
}

bool upload(IClientInstance& client, int pixels) {
    // A new size needs a new texture.
    if (state.uploaded && state.textureSize != pixels) releaseTexture(client);
    auto group = client.getTextureGroup();
    if (!group) return false;
    auto start = now();
    state.textureSize = pixels;
    mce::Image image(pixels, pixels, mce::ImageFormat::RGBA8Unorm, mce::ImageUsage::SRGB);
    image.mAlphaUsage = mce::AlphaUsage::Transparent;
    image.setRawImage(mce::Blob(reinterpret_cast<std::uint8_t const*>(state.image.data()),
                                state.image.size() * sizeof(std::uint32_t)));
    cg::ImageBuffer buffer(std::move(image));
    if (state.uploaded) {
        if (!group->updateTextureInPlace(textureLocation(), std::move(buffer))) {
            state.uploaded = false;
            state.diagnostics.log("in-place update refused; uploading again");
            return false;
        }
    } else {
        group->uploadTexture(textureLocation(), std::move(buffer));
        state.uploaded = true;
        if (!state.everUploaded) state.diagnostics.log(std::format("texture uploaded in {:.2f} ms", (now() - start) * 1000));
        state.everUploaded = true;
    }
    state.diagnostics.uploadSeconds += now() - start;
    ++state.diagnostics.uploads;
    return true;
}

// Owned per-frame values; nothing from the game outlives the call. The map
// follows the FreeCamera camera while it flies, otherwise the player.
struct Snapshot {
    double x, y, z; // Followed point, at foot height.
    float yaw;
    double playerX, playerY, playerZ;
    float playerYaw;
    int dimension;
    bool camera = false; // The followed point is FreeCamera's camera, not the body.
    bool covered = false;
    int skyLight = 15;
    std::string biome;
};
std::optional<Snapshot> snapshot(IClientInstance& client, bool biome) {
    auto* player = client.getLocalPlayer();
    if (!player) return std::nullopt;
    auto p = drawnFeet(*player);
    auto rotation = player->getRotation();
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return std::nullopt;
    float yaw = std::isfinite(rotation.z) ? rotation.z : 0.f;
    Snapshot value{p.x, p.y, p.z, yaw, p.x, p.y, p.z, yaw, static_cast<int>(player->getDimensionId())};
    auto& sessions = CameraSessions::instance();
    if (sessions.blocksPerspective())
        if (auto ray = sessions.detachedViewRay(client)) {
            auto eye = playerEye(*player);
            double feet = player->getFeetPos().y - eye.y; // The camera's eye stands where a player's would.
            if (std::isfinite(ray->x) && std::isfinite(ray->y) && std::isfinite(ray->z)) {
                value.x = ray->x;
                value.y = ray->y + feet;
                value.z = ray->z;
                value.camera = true;
                value.yaw = camera::viewYaw(ray->dx, ray->dy, ray->dz, ray->yaw);
            }
        }
    auto& region = player->getDimensionBlockSource();
    BlockPos feetPos{blockFloor(value.x), blockFloor(value.y), blockFloor(value.z)};
    if (region.getChunkAt(feetPos)) {
        BlockPos head{feetPos.x, feetPos.y + 1, feetPos.z};
        int roofs = 0;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                if (region.getHeightmapPos(BlockPos{feetPos.x + dx, 0, feetPos.z + dz}).y > head.y + 1) ++roofs;
        value.covered = coveredByMost(roofs);
        if (head.y >= region.getMinHeight() && head.y < region.getMaxHeight())
            value.skyLight = region.getBrightnessPair(head).sky->mValue;
        if (biome) value.biome = information::biomeName(region.getBiome(feetPos).mHash->getString());
    }
    return value;
}
}

// L-89: players without a loaded Actor, at the last position vanilla's
// Locator Bar state received (sent while they move; a HIDE, sneaking or
// another dimension, empties it). A loaded player always comes from its
// Actor above (the same actor list, so the two never overlap or leave a
// gap); an id no longer in the player list is gone.
void distantPlayers(LocalPlayer& self, std::vector<ActorUniqueID> const& loaded, std::vector<Dot>& dots, double centerX,
                    double centerZ, double reach, double playerY, bool withFaces) {
    auto& level = self.getLevel();
    auto receiver = level.getPlayerLocationReceiver();
    if (!receiver) return;
    auto const selfId = self.getOrCreateUniqueID();
    auto const& list = level.getPlayerList();
    for (auto const& entry : *receiver->mCurrentPlayerLocationData) {
        ActorUniqueID const& id = entry.first;
        std::optional<Vec3> const& at = entry.second;
        if (!at || id == selfId || std::find(loaded.begin(), loaded.end(), id) != loaded.end()) continue;
        if (!std::isfinite(at->x) || std::abs(at->x - centerX) > reach || std::abs(at->z - centerZ) > reach) continue;
        auto listed = std::find_if(list.begin(), list.end(), [&](auto const& player) { return *player.second.mId == id; });
        if (listed == list.end()) continue;
        int face = withFaces ? faces::headOf(*listed->second.mSkin) : -1;
        // The position is the eye, as Actor::getPosition gives it.
        double feet = at->y - 1.62;
        dots.push_back({DotKind::Player, at->x, at->z, feet - playerY, *listed->second.mName, face, true});
    }
}
void setEnlarged(bool held) { enlargeHeld = held; }
void setFacesHeld(bool held) { facesHeld = held; }
// Owned dots for this frame from the client's actors near the map center;
// players within `playerReach`, which the minimap widens for its edge (L-453).
std::vector<Dot> collectDots(IClientInstance& client, double centerX, double centerZ, double reach, double playerReach,
                             double playerY, bool invisible, bool withFaces) {
    std::vector<Dot> dots;
    auto* player = client.getLocalPlayer();
    if (!player) return dots;
    auto const* dimension = &player->getDimension();
    std::vector<ActorUniqueID> loadedPlayers;
    for (auto* actor : player->getLevel().getRuntimeActorList()) {
        if (actor && actor != player && actor->hasType(ActorType::Player)) loadedPlayers.push_back(actor->getOrCreateUniqueID());
        if (!actor || actor == player || &actor->getDimension() != dimension) continue;
        if (!actor->isAlive() || (!invisible && actor->isInvisible())) continue;
        auto kind = classify(actor->hasType(ActorType::Player), actor->hasType(ActorType::ItemEntity),
                             actor->hasType(ActorType::Monster), actor->hasType(ActorType::Mob));
        if (!kind) continue;
        auto p = drawnFeet(*actor);
        double within = *kind == DotKind::Player ? playerReach : reach;
        if (!std::isfinite(p.x) || std::abs(p.x - centerX) > within || std::abs(p.z - centerZ) > within) continue;
        int face = -1;
        if (withFaces && *kind == DotKind::Player) {
            face = faces::headOf(*actor);
            // A player just loaded may not have its skin yet: the player
            // list's, as a distant player uses, instead of a dot (L-453).
            if (face < 0) {
                auto const id = actor->getOrCreateUniqueID();
                auto const& list = player->getLevel().getPlayerList();
                auto listed = std::find_if(list.begin(), list.end(), [&](auto const& entry) { return *entry.second.mId == id; });
                if (listed != list.end()) face = faces::headOf(*listed->second.mSkin);
            }
        }
        else if (withFaces && *kind != DotKind::Item) face = faces::faceOf(client, *actor);
        dots.push_back({*kind, p.x, p.z, p.y - playerY, *kind == DotKind::Player ? plainName(actor->getNameTag()) : std::string{}, face, false,
                        actor->getVehicle() != nullptr});
    }
    distantPlayers(*player, loadedPlayers, dots, centerX, centerZ, playerReach, playerY, withFaces);
    return dots;
}
ViewMode automaticView() { return playerView.load(); }
bool automaticViewAtCamera() { return playerViewAtCamera.load(); }
std::optional<int> caveLayerY() { return state.layer; }
bool bodyCave(IClientInstance& client) {
    auto* player = client.getLocalPlayer();
    if (!player) return false;
    int dimension = static_cast<int>(player->getDimensionId());
    if (dimension == 2) return false; // A custom dimension is read as the Overworld is (L-445).
    auto feet = player->getFeetPos();
    if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z)) return false;
    if (dimension == 1) return netherViewAt(blockFloor(feet.y)) == ViewMode::Cave;
    auto& region = player->getDimensionBlockSource();
    BlockPos feetPos{blockFloor(feet.x), blockFloor(feet.y), blockFloor(feet.z)};
    if (!region.getChunkAt(feetPos)) return false;
    BlockPos head{feetPos.x, feetPos.y + 1, feetPos.z};
    int roofs = 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            if (region.getHeightmapPos(BlockPos{feetPos.x + dx, 0, feetPos.z + dz}).y > head.y + 1) ++roofs;
    int sky = 15;
    if (head.y >= region.getMinHeight() && head.y < region.getMaxHeight()) sky = region.getBrightnessPair(head).sky->mValue;
    return chooseView(ViewMode::Surface, false, feetPos.y, coveredByMost(roofs), sky) == ViewMode::Cave;
}

std::optional<ui::hud_editor::Box> drawMinimap(MinecraftUIRenderContext& context, float width, float height,
                                               ui::HudElement const& element, Settings::Map const& settings,
                                               bool preview, float cardOpacity) {
    auto& client = context.mClient;
    if (!preview && !settings.minimap) {
        releaseTexture(client);
        // The world map's recording keeps using the scanned chunks.
        if (!settings.worldMap && (state.surface.size() || state.cave.size())) forget();
        return std::nullopt;
    }
    if (state.failed) return std::nullopt;
    auto view = snapshot(client, settings.biome);
    if (!view) return std::nullopt;
    try {
        auto time = now();
        follow(view->dimension);
        int zoom = clampZoomIndex(settings.zoom);
        auto wanted = chooseView(state.automatic.mode, view->dimension == 1, blockFloor(view->y), view->covered, view->skyLight);
        auto mode = applyForce(resolveForce(settings.caveView, settings.netherView, view->dimension == 1),
                               state.automatic.update(wanted, time));
        playerView = state.automatic.mode;
        playerViewAtCamera = view->camera;
        bool cave = mode == ViewMode::Cave;
        auto& cache = cave ? state.cave : state.surface;
        state.layer = stableLayer(state.layer.value_or(0), blockFloor(view->y), !state.layer);
        int layer = *state.layer;
        // Held enlarge: twice the side and twice the blocks, the same scale.
        bool enlarged = enlargeHeld.load() && !preview;
        int pixels = enlarged ? enlargedPixels : normalPixels;
        double blocks = blocksAcross(zoom) * (enlarged ? 2 : 1), perPixel = blocks / pixels;
        float zoomScale = ui::clampHudScale(element.scale) / 100;
        float size = std::round(height * Settings::Map::sideAtFullScale * zoomScale);
        // Markers keep their on-screen size when the map is enlarged.
        float baseSize = size;
        // Never smaller than the map it enlarges (a large map at a large scale).
        if (enlarged) size = std::max(size, std::min(size * 2, std::round(height * .85f)));
        double marker = pixels / 216.0 * baseSize / size; // A mockup pixel, in texture pixels.
        // Radar marks: screen pixels a side (L-458).
        double const guiPixels = faces::screenPixelsPerGui(client);
        int const markPx = markPixels(height * guiPixels, settings.radarMarkSize);
        bool underground = view->dimension == 1 || state.automatic.mode == ViewMode::Cave;
        bool saveable = !cave || caveHeightAllowed(view->dimension, layer);
        Saved saved{settings.worldMap && saveable && (cave ? underground : true),
                    mapLayer(view->dimension, layer, cave)};
        if (saved.on) {
            int const x = blockFloor(view->x), z = blockFloor(view->z), reach = (chunkRadius(static_cast<int>(blocks), settings.rotate) + 1) * 16;
            sharedMap::show(sharedMap::Viewer::Minimap, saved.layer, {x - reach, z - reach, x + reach, z + reach});
        }
        if (auto* player = client.getLocalPlayer())
            scan(client, *player, cache, cave ? state.caveGrid : state.surfaceGrid, view->x, view->z, cave, layer, blocks,
                 settings.rotate, time, saved);

        auto transform = settings.rotate ? ViewTransform::headingUp(view->yaw) : ViewTransform::northUp();
        auto snapped = snapCenter(transform, view->x, view->z, perPixel);
        double centerX = snapped.x, centerZ = snapped.z;
        State::Key key{centerX, centerZ, settings.rotate ? view->yaw : 0.f, zoom * 2 + enlarged, pixels, settings.round,
                       settings.rotate, cave, state.revision};
        auto const& last = state.composed;
        bool moved = !(std::abs(key.x - last.x) < perPixel / 4 && std::abs(key.z - last.z) < perPixel / 4)
            || (key.rotate && !(std::abs(key.yaw - last.yaw) < .25));
        bool changed = key.zoom != last.zoom || key.pixels != last.pixels || key.round != last.round
            || key.rotate != last.rotate || key.cave != last.cave || key.revision != last.revision;
        // Composing reads shaded colors only, so it can follow every frame.
        if (changed || moved) {
            auto start = now();
            Frame frame{pixels, centerX, centerZ, blocks, transform, settings.round, unknownFill};
            composeTerrain(cache, frame, state.terrain);
            state.diagnostics.composeSeconds += now() - start;
            ++state.diagnostics.composes;
            ++state.composes;
            state.composed = key;
        }
        // The player's arrow: at the center, or where the player is while the
        // map follows a flying camera.
        // Relative to the unsnapped center: the arrow stays in the middle
        // instead of creeping across a pixel and jumping back.
        auto at = worldToPixel(transform, view->x, view->z, view->playerX, view->playerZ, blocks, pixels, 4);
        auto facing = heading(view->playerYaw);
        auto onMap = transform.toMap(facing.x, facing.z);
        State::Overlay overlay{state.composes, std::atan2(onMap.x, -onMap.z), at.x, at.y, at.inside};
        overlay.camera = view->camera;
        if (overlay.camera) {
            auto cameraFacing = heading(view->yaw);
            auto cameraOnMap = transform.toMap(cameraFacing.x, cameraFacing.z);
            overlay.cameraAngle = std::atan2(cameraOnMap.x, -cameraOnMap.z);
        }
        faces::sweep(client);
        if (settings.radar && onMinimap(settings.radarShownOn)) {
            LAMIUM_STAGE(Radar);
            RadarSwitches switches{settings.radarPlayers, settings.radarHostile, settings.radarPassive, settings.radarItems};
            faces::frame();
            bool withFaces = settings.radarFaces != facesHeld.load();
            bool edge = settings.radarEdge && settings.radarPlayers;
            // Players at any distance for the edge, as the world map has them.
            auto dots = collectDots(client, centerX, centerZ, blocks * .75, edge ? 3.0e7 : blocks * .75, view->playerY,
                                    settings.radarInvisible, withFaces);
            // A mark's half side and ring, in texture pixels: keep it off the frame.
            double dotMargin = (markWidest(markPx) / 2.0 + 1) / guiPixels * pixels / size;
            double playerMargin = (markPx / 2.0 + 1) / guiPixels * pixels / size; // A head is eight texels.
            // Players beyond the map on its edge (L-453), under the ones in range.
            if (edge)
                overlay.dots = edgePlayers(dots, transform, centerX, centerZ, blocks, pixels, settings.round, playerMargin);
            auto inRange = placeDots(std::move(dots), switches, transform, centerX, centerZ, blocks, pixels, settings.round, dotMargin,
                                     256, playerMargin);
            overlay.dots.insert(overlay.dots.end(), std::make_move_iterator(inRange.begin()), std::make_move_iterator(inRange.end()));
        }
        // Map marks, radar and slime chunks each choose their maps (L-297).
        auto marks = shownMarks({settings.worldMapWaypoints, settings.worldMapSchematics, settings.worldMapShapes},
                                settings.mapMarks, settings.marksShownOn, true);
        overlay.slime = settings.worldMapSlime && onMinimap(settings.slimeShownOn) && information::slimeChunksIn(view->dimension);
        if (overlay.slime && state.slimeComposes != state.composes) {
            state.slime = slimeMask(transform, centerX, centerZ, blocks, pixels, state.slimeCache);
            state.slimeComposes = state.composes;
        }
        // Simulation distance outer edge (L-490), including unrecorded areas.
        if (settings.mapSimulated && onMinimap(settings.simulatedShownOn)) {
            namespace sim = overlay::simulated;
            if (auto* player = client.getLocalPlayer()) {
                if (auto const range = sim::knownRange(static_cast<long long>(player->getLevel().getChunkTickRange()))) {
                    std::vector<sim::Chunk> exact{sim::chunkAt(view->playerX, view->playerZ)};
                    std::vector<sim::Chunk> locator;
                    if (Runtime::instance().snapshot()->overlays.simulatedOthers) {
                        auto others = otherPlayerChunks(*player);
                        std::sort(others.begin(), others.end(), [](auto const& a, auto const& b) { return a.distance2 < b.distance2; });
                        if (others.size() > sim::maxPlayers) others.resize(sim::maxPlayers);
                        for (auto const& other : others) (other.locator ? locator : exact).push_back(other.chunk);
                    }
                    std::sort(exact.begin(), exact.end());
                    exact.erase(std::unique(exact.begin(), exact.end()), exact.end());
                    std::sort(locator.begin(), locator.end());
                    locator.erase(std::unique(locator.begin(), locator.end()), locator.end());
                    auto& cache = state.simCache;
                    if (!cache.built || cache.dimension != view->dimension || cache.range != *range
                        || cache.exact != exact || cache.locator != locator) {
                        cache.edges = sim::mapOuterEdges(exact, locator, *range);
                        cache.dimension = view->dimension;
                        cache.range = *range;
                        cache.exact = std::move(exact);
                        cache.locator = std::move(locator);
                        cache.built = true;
                    }
                    auto onMap = [&](double x, double z) {
                        auto p = worldToPixel(transform, centerX, centerZ, x, z, blocks, pixels);
                        return Point{std::round(p.x * 4) / 4, std::round(p.y * 4) / 4};
                    };
                    for (auto const& e : cache.edges)
                        overlay.simSegments.push_back({onMap(e.x0 * 16.0, e.z0 * 16.0), onMap(e.x1 * 16.0, e.z1 * 16.0), e.locator});
                }
            }
        }
        // Waypoint names while enlarged (L-453), kept out of the overlay: the
        // distance changes as the player walks and must not redraw the map.
        struct WaypointLabel { double px, py; std::string name; int meters; };
        std::vector<WaypointLabel> waypointLabels;
        if (settings.waypoints && marks.waypoints) {
            auto set = waypoints::current();
            double margin = 6 * marker;
            for (auto const& w : set.waypoints) {
                if (!w.visible || !sideShown(set, w)) continue;
                auto at = shownPosition(w.x, w.y, w.z, w.dimension, view->dimension, settings.waypointsCrossScale);
                if (!at) continue;
                auto m = mapMarker(transform, centerX, centerZ, at->x, at->z, blocks, pixels, settings.round, margin);
                overlay.marks.push_back({std::round(m.x), std::round(m.y), w.color, w.temporary, w.death, isShared(w)});
                if (enlarged)
                    waypointLabels.push_back({std::round(m.x), std::round(m.y), w.name,
                                              static_cast<int>(std::lround(std::hypot(at->x - centerX, at->z - centerZ)))});
            }
        }
        // Footprints (L-139): shapes under placements, each as its world map
        // switch says; hidden ones are left out.
        auto areas = marks.shapes ? shapeMarks(view->dimension) : std::vector<AreaMark>{};
        auto placements = marks.schematics ? placementMarks(view->dimension) : std::vector<AreaMark>{};
        areas.insert(areas.end(), placements.begin(), placements.end());
        for (auto const& mark : areas) {
            if (!mark.visible || !mark.sideShown) continue;
            auto const& a = mark.area;
            State::Overlay::Outline outline{{}, mark.selected ? packColor(255, 255, 255) : mark.color};
            outline.placement = mark.key.layer == MarkLayer::Placement;
            outline.shared = mark.shared();
            // Quarter pixels: a still map is not redrawn for rounding noise.
            auto onMap = [&](double x, double z) {
                auto p = worldToPixel(transform, centerX, centerZ, x, z, blocks, pixels);
                return Point{std::round(p.x * 4) / 4, std::round(p.y * 4) / 4};
            };
            std::array<std::array<int, 2>, 4> world{{{a.x0, a.z0}, {a.x1, a.z0}, {a.x1, a.z1}, {a.x0, a.z1}}};
            for (size_t i = 0; i < 4; ++i) outline.corners[i] = onMap(world[i][0], world[i][1]);
            if (mark.round)
                for (auto p : ellipseRing(a.x0, a.z0, a.x1, a.z1)) outline.ring.push_back(onMap(p.x, p.y));
            overlay.outlines.push_back(outline);
        }
        auto const& shown = state.shown;
        bool redraw = !state.uploaded || overlay.composes != shown.composes || overlay.visible != shown.visible
            || !(std::abs(overlay.angle - shown.angle) < .004) || !(std::abs(overlay.x - shown.x) < .25)
            || !(std::abs(overlay.y - shown.y) < .25) || overlay.camera != shown.camera
            || !(std::abs(overlay.cameraAngle - shown.cameraAngle) < .004) || overlay.slime != shown.slime
            || overlay.marks != shown.marks
            || overlay.outlines != shown.outlines
            || overlay.simSegments != shown.simSegments;
        if (redraw && !state.terrain.empty()) {
            state.image = state.terrain;
            // The world map's wash and outline (WorldMap.cpp's slime layer).
            if (overlay.slime && state.slime.size() == state.image.size())
                for (size_t i = 0; i < state.image.size(); ++i)
                    if (state.slime[i]) state.image[i] = washPixel(state.image[i], waypointColors[3], state.slime[i] == slimeBorder ? .55f : .3f);
            if (!overlay.simSegments.empty())
                drawSimulatedEdges(state.image, pixels, overlay.simSegments, ui::packed(ui::palette::info),
                                   std::max(1.0, 1.5 * marker), settings.round, 5.0 * marker, 3.0 * marker,
                                   (pixels * 16.0 / blocks) >= 12.0);
            for (auto const& outline : overlay.outlines) {
                double width = std::max(1.0, 1.5 * marker);
                double const glow = outline.shared ? std::max(1.0, 1.5 * marker) : 0;
                if (!outline.ring.empty()) drawPolygonOutline(state.image, pixels, outline.ring, outline.color, width, settings.round, 0, 0, glow);
                else drawOutline(state.image, pixels, outline.corners, outline.color, width, settings.round,
                                 outline.placement ? .18f : 0, outline.placement ? 4 * marker : 0, glow);
            }
            // Faces and dots are drawn over the map on screen pixels, below (L-458).
            for (auto const& mark : overlay.marks) {
                if (mark.shared) drawSharedHalo(state.image, pixels, mark.x + .5, mark.y + .5, (mark.cross ? 11 : 12) * marker,
                                                waypointColors[static_cast<size_t>(clampColor(mark.color))], mark.cross);
                if (mark.cross) drawCross(state.image, pixels, mark.x + .5, mark.y + .5, 11 * marker,
                                          waypointColors[static_cast<size_t>(clampColor(mark.color))]);
                else drawDiamond(state.image, pixels, mark.x + .5, mark.y + .5, 12 * marker,
                                 waypointColors[static_cast<size_t>(clampColor(mark.color))], mark.temporary);
            }
            if (overlay.visible) drawArrow(state.image, pixels, overlay.x, overlay.y, overlay.angle, 16 * marker);
            // The camera is the followed point, so it sits at the center; the
            // same green marker the world map uses (L-286).
            if (overlay.camera)
                drawArrow(state.image, pixels, pixels / 2.0, pixels / 2.0, overlay.cameraAngle, 16 * marker,
                          cameraArrowColor);
            drawFrame(state.image, pixels, settings.round, pixels / std::max(16.f, size));
            if (upload(client, pixels)) state.shown = overlay;
        }
        state.diagnostics.report(time, state.surface.size() + state.cave.size(), state.recordGrid.counts());

        // Layout: the map, compass letters straddling its frame, then the
        // optional lines centered under it.
        // In the Info HUD's order (coordinates, scaled, chunk, then biome), short forms (GitHub #80): the scaled
        // coordinates behind the destination dimension's block, as the player list marks dimensions.
        struct Line { std::string text; ItemStack const* icon = nullptr; };
        // Built anew in each world: a stack keeps the block it was built with, which the next world's registry replaces.
        static ItemStack overworldIcon, netherIcon;
        static unsigned iconsWorld = ~0u;
        bool const newWorld = iconsWorld != worldGeneration.load();
        iconsWorld = worldGeneration.load();
        for (auto [stack, name] : {std::pair{&overworldIcon, "minecraft:grass_block"}, std::pair{&netherIcon, "minecraft:netherrack"}})
            if (newWorld || stack->isNull()) {
                if (newWorld) *stack = ItemStack(); // not reinit over the last world's block
                try { stack->reinit(name, 1, 0); } catch (...) { *stack = ItemStack(); }
                stack->mShowPickUp = false; // A new stack would play the pickup pop.
                stack->mWasPickedUp = false;
            }
        std::vector<Line> lines;
        if (settings.coordinates)
            lines.push_back({std::format("{}, {}, {}", blockFloor(view->x), blockFloor(view->y), blockFloor(view->z))});
        if (settings.scaledCoordinates)
            if (auto scaled = information::scaledPosition(view->x, view->y, view->z, view->dimension)) {
                auto const& icon = scaled->destination == information::ScaledDimension::Nether ? netherIcon : overworldIcon;
                lines.push_back({std::format("{}, {}, {}", blockFloor(scaled->x), blockFloor(scaled->y), blockFloor(scaled->z)),
                                 icon.isNull() ? nullptr : &icon});
            }
        if (settings.chunk)
            lines.push_back({ui::translated("mapChunkLine", information::formatChunk(information::chunkPosition(view->x, view->z)))});
        if (settings.biome && !view->biome.empty()) lines.push_back({view->biome});
        float textScale = ui::hudTextZoom(ui::HudElementId::Minimap, element);
        float const lineIcon = 8 * textScale, iconGap = 2 * textScale;
        std::vector<float> lineWidths;
        float linesWidth = 0;
        for (auto const& line : lines) {
            lineWidths.push_back(ui::textWidthScaled(context, line.text, textScale) + (line.icon ? lineIcon + iconGap : 0));
            linesWidth = std::max(linesWidth, lineWidths.back());
        }
        auto layout = minimapLayout(size, textScale, settings.compass, lines.size(), linesWidth);
        float margin = layout.margin, lineHeight = layout.lineHeight;
        bool card = element.background == ui::ElementBackground::Card;
        float pad = card ? 3 : 0;
        float contentW = layout.contentW, contentH = layout.contentH;
        float boxW = contentW + 2 * pad, boxH = contentH + 2 * pad;
        auto placement = ui::placeElement(width, height, boxW, boxH, element);
        if (card) ui::card(context, placement.x, placement.y, boxW, boxH, cardOpacity);
        float mapX = placement.x + pad + (contentW - size) / 2, mapY = placement.y + pad + margin;
        if (state.uploaded && !ui::runtimeImage(context, textureLocation(), {mapX, mapY, size, size})) {
            // Resource reloads drop runtime textures; upload again next frame.
            state.uploaded = false;
            state.diagnostics.log("texture missing at draw; uploading again");
        }
        if (settings.compass) {
            auto points = compassPoints(transform, pixels, 0, settings.round);
            constexpr std::array<std::string_view, 4> letters{"N", "E", "S", "W"};
            for (size_t i = 0; i < 4; ++i) {
                float cx = mapX + static_cast<float>(points[i].x) * size / pixels;
                float cy = mapY + static_cast<float>(points[i].y) * size / pixels;
                ui::labelScaled(context, cx - layout.compassWidth / 2, cy - 4.5f * textScale, layout.compassWidth,
                                std::string(letters[i]), textScale,
                                ui::palette::text, ui::Align::Center, true);
            }
        }
        // The radar's marks (L-458): faces, heads and dots baked at screen pixels, every one the same size,
        // which follows the screen's height and the Mark size setting, not the minimap. One draw for the
        // marks of a frame (L-427). A face that cannot be drawn this frame is skipped.
        // Read from this frame's overlay, not the uploaded one: marks are not in the image, and a dot that
        // moves or a distance that changes must not compose the map again.
        auto const& radarDots = state.uploaded ? overlay.dots : state.shown.dots;
        std::vector<faces::Mark> shownMarks;
        for (auto const& dot : radarDots) {
            float fx = mapX + static_cast<float>(dot.px + .5) * size / pixels, fy = mapY + static_cast<float>(dot.py + .5) * size / pixels;
            shownMarks.push_back({dot.face, dotColor(dot.kind), fx, fy, dot.alpha,
                                  settings.radarKindOutline && dot.face >= 0 ? dotColor(dot.kind) : faceOutline});
        }
        faces::drawMarks(context, shownMarks, markPx);
        // Names under their marks (L-453): players when the names switch is on;
        // while enlarged, name and distance for every player and waypoint.
        // Players nearest first, then waypoints; an overlapping one is left out.
        {
            float scale = layout.nameScale, lineH = 10 * scale;
            // On a dark plate (L-457), which is the box that must fit the map and stay clear of the others.
            struct Label { float x, y, gap; std::vector<std::string> lines; bool distant; int meters; };
            std::vector<Label> players, labels;
            for (auto const& dot : radarDots) {
                if (dot.name.empty() || (!enlarged && (dot.edge || !settings.radarNames))) continue;
                Label label{mapX + static_cast<float>(dot.px + .5) * size / pixels, mapY + static_cast<float>(dot.py + .5) * size / pixels,
                            static_cast<float>((markPx / 2.0 + 1) / guiPixels + 2 * baseSize / 216), {dot.name}, dot.distant, dot.meters};
                if (enlarged) label.lines.push_back(ui::translated("waypoint.meters", dot.meters));
                players.push_back(std::move(label));
            }
            std::stable_sort(players.begin(), players.end(), [](Label const& a, Label const& b) { return a.meters < b.meters; });
            labels = std::move(players);
            std::stable_sort(waypointLabels.begin(), waypointLabels.end(),
                             [](WaypointLabel const& a, WaypointLabel const& b) { return a.meters < b.meters; });
            for (auto const& w : waypointLabels)
                if (!w.name.empty())
                    labels.push_back({mapX + static_cast<float>(w.px + .5) * size / pixels, mapY + static_cast<float>(w.py + .5) * size / pixels,
                                      static_cast<float>(8 * marker * size / pixels), {w.name, ui::translated("waypoint.meters", w.meters)},
                                      false, w.meters});
            std::vector<LabelAsk> asks;
            std::vector<std::vector<ui::PlateLine>> texts;
            for (auto const& label : labels) {
                auto& lines = texts.emplace_back();
                for (size_t j = 0; j < label.lines.size(); ++j)
                    lines.push_back({label.lines[j], j == 0 && !label.distant ? ui::palette::text : ui::palette::dim});
                asks.push_back({label.x, label.y, label.gap - ui::plateEdge, ui::plateLabelWidth(context, lines, scale) + 2 * ui::plateSide,
                                label.lines.size() * lineH + 2 * ui::plateEdge});
            }
            auto boxes = placeLabels(asks, mapX, mapY, size);
            // On whole screen pixels, as the marks are, so a plate and its text move together.
            auto snap = [&](float v) { return static_cast<float>(std::round(v * guiPixels) / guiPixels); };
            for (size_t i = 0; i < labels.size(); ++i)
                if (boxes[i])
                    ui::plateLabel(context, snap(boxes[i]->x + ui::plateSide), snap(boxes[i]->y + ui::plateEdge),
                                   boxes[i]->width - 2 * ui::plateSide, texts[i], scale);
        }
        float center = mapX + size / 2;
        std::vector<inspection::render::IconAt> icons;
        for (size_t i = 0; i < lines.size(); ++i) {
            float x = center - lineWidths[i] / 2, y = mapY + size + margin + 2 + i * lineHeight;
            if (lines[i].icon) {
                // Centered on the 10-unit text line, as the durability HUD centers its icons on their text.
                icons.push_back({lines[i].icon, std::round(x), std::round(y + (10 * textScale - lineIcon) / 2), lineIcon / 16});
                x += lineIcon + iconGap;
            }
            ui::labelScaled(context, x, y, lineWidths[i] + 2, lines[i].text, textScale, ui::palette::text, ui::Align::Left,
                            element.shadow);
        }
        context.flushText(0, std::nullopt);
        if (!icons.empty()) inspection::render::drawItemIcons(context, icons, 17);
        return ui::hud_editor::Box{placement.x, placement.y, boxW, boxH};
    } catch (std::exception const& error) {
        // Fail open: no minimap for the rest of the session, the game unaffected.
        state.failed = true;
        state.diagnostics.log(std::format("disabled after an error: {}", error.what()));
    } catch (...) {
        state.failed = true;
        state.diagnostics.log("disabled after an unknown error");
    }
    return std::nullopt;
}

void record(IClientInstance& client, Settings::Map const& settings, bool scanning) {
    try {
        // The world map's image save goes on without the minimap (failed, or no place yet).
        if (auto* player = client.getLocalPlayer()) image_export::frame(static_cast<int>(player->getDimensionId()));
        if (state.failed) return;
        auto place = waypoints::place();
        auto* player = client.getLocalPlayer();
        if (!place.active || !player) return;
        auto view = snapshot(client, false);
        if (!view) return;
        auto time = now();
        follow(view->dimension);
        // The Overworld records the surface and, while the player is under a
        // roof, the cave layer too (L-228); a forced HUD view does not decide
        // it. The Nether records its caves, its surface by recordsSurface. The view is
        // kept with Record off too: the world map opens by it (L-434).
        bool const nether = view->dimension == 1;
        bool const end = view->dimension == 2;
        auto wanted = chooseView(state.recordView.mode, nether, blockFloor(view->y), view->covered, view->skyLight);
        bool const caveView = !end && state.recordView.update(wanted, time) == ViewMode::Cave;
        playerView = caveView ? ViewMode::Cave : ViewMode::Surface;
        playerViewAtCamera = view->camera;
        if (scanning && !settings.worldMap) return;
        bool const surfaceWanted =
            recordsSurface(nether, resolveForce(settings.caveView, settings.netherView, nether), state.recordView.mode);
        state.layer = stableLayer(state.layer.value_or(0), blockFloor(view->y), !state.layer);
        int layer = *state.layer;
        bool const caveWanted = caveView && caveHeightAllowed(view->dimension, blockFloor(view->y))
            && caveHeightAllowed(view->dimension, layer);
        MapLayer surface = surfaceLayer(view->dimension);
        MapLayer cave = mapLayer(view->dimension, layer, true);
        {
            LAMIUM_STAGE(RecordStore);
            if (surfaceWanted) store::frame(place.world, place.mapFolder, surface, view->x, view->z, time);
            if (caveWanted) store::frame(place.world, place.mapFolder, cave, view->x, view->z, time);
            if (surfaceWanted)
                for (auto key : store::takeRevisionReports(surface)) {
                    state.recordGrid.outdated(key);
                    state.surfaceGrid.outdated(key);
                }
            if (caveWanted)
                for (auto key : store::takeRevisionReports(cave)) {
                    state.recordCaveGrid.outdated(key);
                    state.caveGrid.outdated(key);
                }
        }
        readLooks(client);
        if (!scanning || !settings.worldMap || (!surfaceWanted && !caveWanted)) return;
        // Recording follows the view distance (L-206): what the client keeps
        // loaded around the followed point, from the old fixed range up to the game's
        // own view-distance maximum. Its grid keeps what it saw while the
        // display cache evicts far tiles (keepChunks); complete chunks
        // beyond the display's reach are recorded once per visit.
        auto const& options = client.getOptions();
        double blocks = recordingBlocks(options.getViewDistanceChunks(), options.getMaxViewDistanceChunksRaw());
        if (blocks != state.recordBlocks) {
            state.recordBlocks = blocks;
            state.diagnostics.log(std::format("recording {} blocks across (view distance {} chunks, maximum {})", blocks,
                                              options.getViewDistanceChunks(), options.getMaxViewDistanceChunksRaw()));
        }
        // Surface and cave share the budget by taking turns.
        bool const scanCave = caveWanted && (!surfaceWanted || (state.recordCaveTurn = !state.recordCaveTurn));
        auto& cache = scanCave ? state.cave : state.surface;
        auto& grid = scanCave ? state.recordCaveGrid : state.recordGrid;
        Saved saved{true, scanCave ? cave : surface};
        LAMIUM_STAGE(RecordScan);
#ifdef LAMIUM_FRAME_PROFILE
        recordingScan = true;
        struct Off { ~Off() { recordingScan = false; } } off;
#endif
        scan(client, *player, cache, grid, view->x, view->z, scanCave, layer, blocks, false, time, saved,
             recordBudgetSeconds, true, recordStaleRadius);
    } catch (std::exception const& error) {
        state.failed = true;
        state.diagnostics.log(std::format("recording stopped after an error: {}", error.what()));
    } catch (...) {
        state.failed = true;
        state.diagnostics.log("recording stopped after an unknown error");
    }
}

void start() {
    // Without it the map still works, with ticked positions (alpha 1).
    if (!hooked) hooked = FrameAlphaHook::hook(true) == 0;
    if (!hooked) Runtime::instance().self().getLogger().warn("Minimap frame interpolation unavailable");
    auto& bus = ll::event::EventBus::getInstance();
    if (!commandsHooked) commandsHooked = CommandListHook::hook(true) == 0;
    if (!commandsHooked) Runtime::instance().self().getLogger().warn("Map teleport: the command list is unavailable");
    exitListener = bus.emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { ++worldGeneration; tpListed = -1; });
    joinListener = bus.emplaceListener<ll::event::ClientJoinLevelEvent>([](auto&) { ++worldGeneration; });
    if (!exitListener || !joinListener) {
        stop();
        throw std::runtime_error("Could not subscribe minimap world changes");
    }
}
void stop() {
    for (auto* listener : {&exitListener, &joinListener})
        if (*listener) {
            ll::event::EventBus::getInstance().removeListener(*listener);
            listener->reset();
        }
    if (hooked && FrameAlphaHook::unhook(true)) hooked = false;
    if (commandsHooked && CommandListHook::unhook(true)) commandsHooked = false;
}
std::optional<bool> teleportListed() {
    int value = tpListed.load();
    if (value < 0) return std::nullopt;
    return value == 1;
}
}
