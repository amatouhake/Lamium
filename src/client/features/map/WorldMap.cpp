#include "features/map/WorldMap.h"
#include "features/map/MapImage.h"
#include "features/map/MapRadar.h"
#include "features/map/MapStore.h"
#include "features/map/SharedMapSession.h"
#include "features/map/SharedView.h"
#include "features/map/RadarFaces.h"
#include "features/map/Minimap.h"
#include "features/map/MinimapLayout.h"
#include "features/map/SavedData.h"
#include "features/map/WaypointSession.h"
#include "features/map/WaypointDiamondDraw.h"
#include "features/map/DimensionSession.h"
#include "app/SessionIds.h"
#include "features/map/MapLayers.h"
#include "overlay/ShapeSession.h"
#include "features/schematic/SchematicSession.h"
#include "features/map/PlayerPositions.h"
#include "overlay/SimulatedChunks.h"
#include "features/map/WorldMapView.h"
#include "features/map/SeedLink.h"
#include "features/map/WorldMapMenu.h"
#include "features/map/WorldMapLayout.h"
#include "features/map/MapAreaImage.h"
#include "features/map/MapImageExport.h"
#include "features/map/Teleport.h"
#include "features/camera/CameraSessions.h"
#include "app/Desktop.h"
#include "ll/api/Versions.h"
#include "mc/world/level/LevelSeed64.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/storage/LevelData.h"
#include "features/information/InfoHud.h"
#include "features/information/SlimeChunk.h"
#include <tuple>
#include "app/Runtime.h"
#include "ui/ScrollDrag.h"
#include "ui/DataNotice.h"
#include "ui/Toast.h"
#include "ui/Localization.h"
#include "ui/NumberInput.h"
#include "ui/SearchQuery.h"
#include "ui/ListViewWidgets.h"
#include "ui/RowSelection.h"
#include "ui/ScreenParts.h"
#include "ui/Widgets.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/TextureGroup.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/core/container/Blob.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/image/Image.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core_graphics/ImageBuffer.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/biome/Biome.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <map>
#include <limits>

namespace lamium::map {
std::vector<Dot> collectDots(IClientInstance& client, double centerX, double centerZ, double reach, double playerReach,
                             double playerY, bool invisible, bool withFaces);
}
namespace lamium::map::world {
namespace {
using ui::Rgb;
constexpr float rowHeight = 15, bottomHeight = 13, buttonHeight = 11;
constexpr Rgb ground = ui::palette::mapGround;

double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
void log(std::string const& text) {
    static int lines = 0;
    if (++lines > 20) return;
    try { Runtime::instance().self().getLogger().info("World map screen: {}", text); } catch (...) {}
}

// Runtime textures: a fixed pool of locations, never destroyed (their
// destructor is game code, which must not run while the process tears down).
constexpr int slotCount = 96;
// Uploads per frame; the first frames after opening may upload more.
constexpr int uploadsPerFrame = 6, uploadsWhileOpening = 16;
// Slime chunk images (L-232) after the tiles and the two arrows.
constexpr int slimeSlotCount = 48, slimeSlotBase = slotCount + 2;
ResourceLocation const& slotLocation(int index) {
    static std::array<ResourceLocation*, slimeSlotBase + slimeSlotCount> all{};
    auto& location = all[static_cast<size_t>(index)];
    if (!location) {
        auto name = index == slotCount ? std::string("lamium/worldmap/arrow")
            : index == slotCount + 1 ? std::string("lamium/worldmap/camera_arrow")
            : index >= slimeSlotBase ? std::format("lamium/worldmap/slime/{}", index - slimeSlotBase)
                                     : std::format("lamium/worldmap/{}", index);
        location = new ResourceLocation(Core::PathView(name), ResourceFileSystem::Raw);
    }
    return *location;
}
struct Slot {
    std::optional<std::pair<MapLayer, TileKey>> tile;
    int focus = std::numeric_limits<int>::min(); // Cave layer image variant.
    unsigned version = 0;
    bool uploaded = false;
    double used = 0;
    // A slot given another tile still shows the old tile's image for a few
    // frames (the in-place update lands later): drawn from this frame on.
    unsigned readyAt = 0;
};
unsigned tileFrame = 0;
std::array<Slot, slotCount> slots;
bool upload(IClientInstance& client, ResourceLocation const& location, std::vector<std::uint32_t> const& pixels, int side,
            bool replace) {
    auto group = client.getTextureGroup();
    if (!group) return false;
    mce::Image image(side, side, mce::ImageFormat::RGBA8Unorm, mce::ImageUsage::SRGB);
    image.mAlphaUsage = mce::AlphaUsage::Transparent;
    image.setRawImage(mce::Blob(reinterpret_cast<std::uint8_t const*>(pixels.data()), pixels.size() * sizeof(std::uint32_t)));
    cg::ImageBuffer buffer(std::move(image));
    if (replace) return group->updateTextureInPlace(location, std::move(buffer));
    group->uploadTexture(location, std::move(buffer));
    return true;
}
void unload(IClientInstance& client, ResourceLocation const& location) {
    try {
        if (auto group = client.getTextureGroup()) group->unloadTexture(location, false);
    } catch (...) {}
}

using world_layout::Hit;
using world_layout::Rect;
using world_layout::Target;
enum class MenuKind { Ground, Waypoint, Placement, Shape };
struct Menu {
    MenuKind kind;
    float x, y;    // Screen, where it was opened.
    MarkKey mark{}; // Any but Ground: the mark it was opened on.
    int worldX = 0, worldY = 0, worldZ = 0;
    bool known = false; // Ground: the height came from the saved map.
    bool armed = false; // Delete pressed once.
};
MenuKind menuKind(MarkKey mark) {
    switch (mark.layer) {
    case MarkLayer::Placement: return MenuKind::Placement;
    case MarkLayer::Shape: return MenuKind::Shape;
    default: return MenuKind::Waypoint;
    }
}
// The waypoint a key names, or null when it is gone (or not a waypoint).
Waypoint const* waypointOf(WaypointSet const& set, MarkKey mark) {
    if (mark.layer != MarkLayer::Waypoint) return nullptr;
    int index = indexOfId(set.waypoints, mark.id);
    return index < 0 ? nullptr : &set.waypoints[static_cast<size_t>(index)];
}
// The footprint a key names in this dimension, or null when it is gone.
AreaMark const* areaOf(MarkKey mark);
struct State {
    bool open = false;
    IClientInstance* client = nullptr;
    WorldView view;
    int dimension = 0;
    // The cave/surface state button and its panel (L-228).
    bool cave = false, broad = false, following = true, cavePanel = false;
    bool cameraReference = false; // FreeCamera is the height/center source.
    int height = 64;
    bool editingHeight = false;
    ui::NumberInput heightInput;
    Rect caveButton;
    // The Information button, its panel and the panel's rows (L-297).
    bool infoPanel = false;
    Rect infoButton;
    // The custom dimensions' "+N" button, its panel and the panel's rows (L-445).
    bool otherPanel = false;
    Rect otherButton;
    std::vector<int> otherTabs;
    std::vector<std::pair<Rect, int>> otherRows;
    std::vector<std::pair<Rect, Target>> infoRows;
    // What the Share switch asks (L-508).
    enum class Ask { None, Start, Stop } ask = Ask::None;
    bool shareBefore = true; // Its switch: what was recorded before too
    // The region under the pointer and since when: one's own is loaded only once it rests there.
    std::optional<std::pair<MapLayer, RegionKey>> overRegion;
    double overSince = 0;
    struct SimCache {
        bool built = false;
        int dimension = 0, range = 0;
        std::vector<overlay::simulated::Chunk> exact, locator;
        std::vector<overlay::simulated::MapEdge> edges;
    } simCache;
    struct Drag {
        float x, y;
        double centerX, centerZ;
        bool moved = false;
        std::optional<MarkKey> marker; // Pressed on a mark: a click selects it.
        bool ctrl = false;             // ... or, with Ctrl, adds it to the side panel's rows or drops it (L-190).
    };
    std::optional<Drag> drag;
    // The area chosen by Shift + left drag (L-462), in world blocks: anchored
    // where the drag began, so the wheel may zoom while it is drawn.
    struct AreaChoice {
        double ax, az, bx, bz;
        float pressX, pressY; // Screen, where the drag began.
        bool dragging = true;
        area_image::Area blocks() const { return area_image::fromDrag(ax, az, bx, bz); }
    };
    std::optional<AreaChoice> area;
    std::optional<Menu> menu;
    std::vector<Hit> hits;
    std::vector<ScreenMark> markers; // every mark as last drawn, for the cursor
    std::vector<AreaMark> areas;     // placements and shapes drawn in this dimension (L-139)
    std::vector<AreaMark> allAreas;  // the same before the layer switches, for the side panel (L-204)
    bool kindMenu = false;           // The side panel's layer menu is open.
    float kindX = 0, kindY = 0, kindW = 0;
    std::array<int, world_layout::listGroups> kindCounts{}; // as listLines counts them
    glm::vec2 pointer{};
    std::string notice;
    bool noticeWarns = false, noticeFolder = false; // A failure; a saved image with Open folder.
    double noticeAt = 0, openedAt = 0;
    float top = rowHeight; // The top bar, one or two rows.
    double pixelsPerUnit = 1; // Screen pixels per GUI unit, as last drawn.
    float panelWidth = 0;  // The side panel as last drawn; 0 when closed.
    std::optional<MarkKey> selected; // Side panel: a waypoint, a placement or a shape; rows' row while it is alone.
    // What the side list has selected (L-190), in its drawn order; several
    // rows are always of the listed kinds and dimension.
    ui::RowSelection<MarkKey> rows;
    std::vector<MarkKey> listOrder;
    std::vector<MarkKey> allOrder; // every row of the listed kinds, folded ones too (L-489)
    std::array<bool, world_layout::listGroups> folded{}; // groups folded under their headings, kept while the game runs (L-489)
    ui::BulkArm bulk;
    int listFirst = 0;
    bool listToSelection = false; // the next drawn list scrolls its first selected row into view (L-491)
    int listStep = 3; // lines a wheel notch scrolls: three, or the rows drawn under a pinned heading (L-489)
    bool deleteArmed = false;
    bool moveArmed = false;
    bool editingName = false;
    ui::SearchQuery name;
    std::string nameOrigin; // the name when editing began, for Esc (L-418)
    // A coordinate typed into its field (0-2 for X, Y, Z; -1 when none).
    int editingAxis = -1;
    ui::NumberInput coordinate;
    glm::vec2 namePosition{};
    float listTop = 0, listBottom = 0;
    // The side list's scroll bar (L-347): rows and visible rows as last drawn, its column, held.
    int listRows = 0, listVisible = 0;
    float listBarX = 0;
    float arrowAngle = NAN;
    bool arrowUploaded = false;
    float cameraArrowAngle = NAN;
    bool cameraArrowUploaded = false;
} state;

struct PlayerSpot {
    double x, y, z;
    float yaw;
    int dimension;
};
std::optional<PlayerSpot> playerSpot() {
    auto* player = state.client ? state.client->getLocalPlayer() : nullptr;
    if (!player) return std::nullopt;
    auto feet = player->getFeetPos();
    if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z)) return std::nullopt;
    auto rotation = player->getRotation();
    return PlayerSpot{feet.x, feet.y, feet.z, std::isfinite(rotation.z) ? rotation.z : 0.f,
                      static_cast<int>(player->getDimensionId())};
}
// FreeCamera's eye while it owns the view; the cave map should open and
// match at what the camera sees, not at the body left behind (L-228).
std::optional<PlayerSpot> freeCameraSpot() {
    auto body = playerSpot();
    if (!state.client) return std::nullopt;
    auto pose = CameraSessions::instance().freeCameraPose(*state.client);
    if (!pose) return std::nullopt;
    return PlayerSpot{pose->x, pose->y, pose->z, pose->yaw, body ? body->dimension : 0};
}
std::optional<PlayerSpot> sourceSpot() {
    if (state.cameraReference)
        if (auto camera = freeCameraSpot()) return camera;
    return playerSpot();
}
bool cameraAvailable() { return freeCameraSpot().has_value(); }
bool finiteSpot(std::optional<PlayerSpot> const& spot) {
    return spot && std::isfinite(spot->x) && std::isfinite(spot->y) && std::isfinite(spot->z);
}
// The player's place seen from another dimension: the Nether is 1/8 scale.
std::optional<std::pair<double, double>> playerOn(int dimension) {
    auto spot = playerSpot();
    if (!spot) return std::nullopt;
    double k = spot->dimension == dimension ? 1 : spot->dimension == 0 && dimension == 1 ? 1 / 8. :
        spot->dimension == 1 && dimension == 0 ? 8. : 1;
    return std::pair{spot->x * k, spot->z * k};
}
void center() {
    if (auto spot = sourceSpot(); spot && spot->dimension == state.dimension) {
        state.view.centerX = spot->x;
        state.view.centerZ = spot->z;
        return;
    }
    if (auto at = playerOn(state.dimension)) {
        state.view.centerX = at->first;
        state.view.centerZ = at->second;
    }
}
// A custom dimension's range is the one remembered when the player was there (L-445).
int heightMin(int dimension) { return dimensions::custom(dimension) ? dimensions::info(dimension).minY : dimensions::heightMin(dimension); }
int heightMax(int dimension) { return dimensions::custom(dimension) ? dimensions::info(dimension).maxY : dimensions::heightMax(dimension); }
int clampHeight(int dimension, int y) { return std::clamp(y, heightMin(dimension), heightMax(dimension)); }
bool playerCave(PlayerSpot const& spot) {
    if (spot.dimension == 1) return true;
    if (spot.dimension == 2) return false; // A custom dimension is read as the Overworld is (L-445).
    // The minimap's decision when it is about this reference (L-434).
    if (state.cameraReference || !map::automaticViewAtCamera()) return map::automaticView() == ViewMode::Cave;
    return state.client && map::bodyCave(*state.client);
}
// How the map opens on the player: the Nether has only cave bands, the
// Overworld follows the Cave view row (L-434).
bool opensCave(PlayerSpot const& spot) {
    if (spot.dimension == 1 || spot.dimension == 2) return playerCave(spot);
    // Read now, not kept from the last render: the map opens before its first
    // draw, so a kept value lagged one opening behind a changed row.
    auto settings = Runtime::instance().snapshot();
    return map::opensInCave(settings ? settings->map.caveView : 0, playerCave(spot));
}
bool canMatchHeight() {
    auto spot = sourceSpot();
    return spot && state.cave && spot->dimension == state.dimension && playerCave(*spot);
}
int recordedCaveHeight(PlayerSpot const& spot, int dimension) {
    auto layer = map::caveLayerY();
    return clampHeight(dimension, map::caveReferenceHeight(layer.value_or(0), blockFloor(spot.y), layer.has_value()));
}
std::optional<int> referenceHeight() {
    auto spot = sourceSpot();
    if (!state.cave || !spot || spot->dimension != state.dimension) return std::nullopt;
    return recordedCaveHeight(*spot, state.dimension);
}
// A manual edit that lands exactly on the reference height is a return to the
// player/camera, not a fixed height that still offers a match action.
void syncFollowing() {
    auto reference = referenceHeight();
    state.following = reference && *reference == state.height && canMatchHeight();
}
MapLayer shownLayer() {
    if (state.dimension == 1) return caveLayer(1, state.height);
    if ((state.dimension == 0 || dimensions::custom(state.dimension)) && state.cave) return caveLayer(state.dimension, state.height);
    return surfaceLayer(state.dimension);
}
std::optional<int> focusHeight() {
    return state.cave && !state.broad ? std::optional<int>(state.height) : std::nullopt;
}
// Whether Lamium's server side shares the map here (L-508): where it does not, nothing of it is drawn.
bool mapShared(sharedMap::Status const& status) { return status.seeing == information::Support::Works; }
// The land shown at a place: one's own, or what someone shared where one has none.
std::optional<Column> landAt(MapLayer layer, int x, int z) {
    if (auto own = store::column(layer, x, z)) return own;
    if (auto shared = sharedMap::land(layer, x, z); shared && store::own(layer, x, z, false) == store::Own::No) return shared->column;
    return std::nullopt;
}
std::string stateText() {
    if (!state.cave) return ui::translated("worldMap.surface");
    auto detail = ui::translated(state.broad ? "worldMap.broadShort" : "worldMap.layerShort");
    return ui::translated("worldMap.caveState", ui::translated("worldMap.cave"), detail, state.height);
}
void toggleCave() {
    if (state.dimension == 2) return;
    state.cave = !state.cave;
    state.cavePanel = true;
    if (!state.cave) {
        state.broad = false;
        state.following = false;
        return;
    }
    auto spot = sourceSpot();
    if (spot && spot->dimension == state.dimension) state.height = recordedCaveHeight(*spot, state.dimension);
    state.broad = state.dimension == 1;
    syncFollowing();
}
// Shift + a stepper's end steps ten (DESIGN "Controls").
int stepSize() { return ui::screen::heldShift() ? 10 : 1; }
void adjustHeight(int delta) {
    if (!state.cave) return;
    state.height = clampHeight(state.dimension, state.height + delta);
    syncFollowing();
}
void matchHeight() {
    if (!canMatchHeight()) return;
    auto spot = sourceSpot();
    if (!spot) return;
    state.height = recordedCaveHeight(*spot, state.dimension);
    state.following = true;
}
void returnToPlayer() {
    auto spot = playerSpot();
    if (!spot) return;
    state.cameraReference = false;
    state.dimension = spot->dimension;
    state.cave = opensCave(*spot);
    state.broad = state.dimension == 1;
    state.height = state.cave ? recordedCaveHeight(*spot, state.dimension)
                              : clampHeight(state.dimension, blockFloor(spot->y));
    state.following = true;
    state.cavePanel = false;
    center();
}
void showDimension(int dimension) {
    if (state.dimension == dimension) return;
    state.dimension = dimension;
    state.menu.reset();
    state.area.reset();
    state.cavePanel = false;
    auto body = playerSpot();
    if (!body || body->dimension != dimension) state.cameraReference = false;
    auto spot = sourceSpot();
    if (spot && spot->dimension == dimension) {
        state.cave = opensCave(*spot);
        state.height = state.cave ? recordedCaveHeight(*spot, dimension)
                                  : clampHeight(dimension, blockFloor(spot->y));
        state.following = state.cave;
    } else {
        state.cave = dimension == 1;
        state.height = clampHeight(dimension, state.height);
        state.following = false;
    }
    state.broad = dimension == 1;
    center();
}
// The terrain and info panels open where the notice of fuller data lies, and cover it.
bool noticeShown() { return !state.cavePanel && !state.infoPanel && !state.otherPanel; }
// The side list is not drawn: its bar takes no press and a drag of it ends.
void dropList() {
    state.listRows = state.listVisible = 0;
    if (ui::scroll_drag::holding(&state.listFirst)) ui::scroll_drag::release();
}
bool onListBar(float x, float y) {
    return state.listRows > state.listVisible && x >= state.listBarX - ui::barReach && x < state.listBarX + 3
        && y >= state.listTop && y < state.listBottom;
}
// The side list's bar, the shared one (ScrollBar.h, dragged through ScrollDrag.h).
ui::ScrollBar listBar() {
    return ui::rowScrollBar(state.listBarX, state.listTop, state.listBottom - state.listTop, state.listRows, state.listVisible, state.listFirst);
}
void say(std::string text, bool warns = false, bool folder = false) {
    state.notice = std::move(text);
    state.noticeAt = now();
    state.noticeWarns = warns;
    state.noticeFolder = folder;
}
}
void notice(std::string text) { say(std::move(text)); }
namespace {

void toggleInfo(Target target);
void toggleRecording();
void pressShare();
void endName();
void act(Target target) {
    switch (target) {
    case Target::Overworld: showDimension(0); break;
    case Target::Nether: showDimension(1); break;
    case Target::End: showDimension(2); break;
    case Target::OtherDimensions:
        state.otherPanel = !state.otherPanel;
        state.cavePanel = state.infoPanel = false;
        state.kindMenu = false;
        break;
    case Target::CaveButton:
        state.cavePanel = !state.cavePanel;
        state.infoPanel = state.otherPanel = false;
        state.kindMenu = false;
        break;
    case Target::InfoButton:
        state.infoPanel = !state.infoPanel;
        state.cavePanel = state.otherPanel = false;
        state.kindMenu = false;
        break;
    case Target::InfoSlime:
    case Target::InfoRadar:
    case Target::InfoShared:
    case Target::InfoSimulated: toggleInfo(target); break;
    case Target::CaveToggle: toggleCave(); break;
    case Target::BroadToggle:
        if (state.cave) state.broad = !state.broad;
        break;
    case Target::HeightDown: adjustHeight(-stepSize()); break;
    case Target::HeightUp: adjustHeight(stepSize()); break;
    case Target::HeightField:
        state.editingHeight = true;
        endName();
        state.editingAxis = -1;
        state.heightInput.begin(static_cast<float>(state.height));
        break;
    case Target::MatchHeight: matchHeight(); break;
    case Target::Center: returnToPlayer(); break;
    case Target::Recording: toggleRecording(); break;
    case Target::ShareMap: pressShare(); break;
    case Target::AskBefore: state.shareBefore = !state.shareBefore; break;
    default: break;
    }
}
// The mark switches as set (the top bar shows them), and the marks the world
// map draws after the Map marks heading and its map choice (L-297).
LayerSwitches markSwitches() {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    return {map.worldMapWaypoints, map.worldMapSchematics, map.worldMapShapes};
}
LayerSwitches layers() {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    return shownMarks(markSwitches(), map.mapMarks, map.marksShownOn, false);
}
Blocked marksBlocked() {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    return worldMapBlocked(map.mapMarks, map.marksShownOn);
}
void toggleLayer(Target target) {
    if (marksBlocked() != Blocked::No) return;
    auto value = Runtime::instance().preferences();
    bool& on = target == Target::LayerWaypoints ? value.map.worldMapWaypoints
        : target == Target::LayerSchematics ? value.map.worldMapSchematics : value.map.worldMapShapes;
    on = !on;
    if (!Runtime::instance().save(value)) log("could not save the layer switches");
}
// Information (L-297, L-490): why the panel cannot switch a row on this map.
std::optional<int> simulatedRange() {
    auto* player = state.client ? state.client->getLocalPlayer() : nullptr;
    if (!player) return std::nullopt;
    return overlay::simulated::knownRange(static_cast<long long>(player->getLevel().getChunkTickRange()));
}
std::optional<std::string_view> infoBlocked(Target target) {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    if (target == Target::InfoShared) return std::nullopt;
    if (target == Target::InfoSimulated) {
        if (!onWorldMap(map.simulatedShownOn)) return "worldMap.blockedMinimap";
        if (!simulatedRange()) return "worldMap.blockedRangeUnknown";
        return std::nullopt;
    }
    bool slime = target == Target::InfoSlime;
    if (slime && state.dimension != 0) return "worldMap.blockedOverworld";
    if (!onWorldMap(slime ? map.slimeShownOn : map.radarShownOn)) return "worldMap.blockedMinimap";
    return std::nullopt;
}
void toggleInfo(Target target) {
    if (infoBlocked(target)) return;
    auto value = Runtime::instance().preferences();
    bool& on = target == Target::InfoShared ? value.map.sharedMap : target == Target::InfoSlime ? value.map.worldMapSlime
        : target == Target::InfoSimulated ? value.map.mapSimulated : value.map.radar;
    on = !on;
    if (!Runtime::instance().save(value)) log("could not save the information switches");
}
// The feature's own switch (L-313): with it off the screen still shows what
// was recorded, so turning it on or off belongs here too.
void toggleRecording() {
    auto value = Runtime::instance().preferences();
    value.map.worldMap = !value.map.worldMap;
    if (!Runtime::instance().save(value)) log("could not save the recording switch");
}
// ---- Sharing one's own record (L-508) ----
void pressShare() {
    auto const status = sharedMap::status();
    bool const asking = state.ask != State::Ask::None;
    state.cavePanel = state.infoPanel = state.otherPanel = state.kindMenu = false;
    state.ask = State::Ask::None;
    if (asking || !mapShared(status)) return;
    if (auto const reason = information::unusableReason(status.changing); !status.sharing && !reason.empty()) {
        say(ui::translated(reason));
        return;
    }
    state.ask = status.sharing ? State::Ask::Stop : State::Ask::Start;
    state.shareBefore = true;
}
// The box's buttons, from the left.
void answerAsk(int button) {
    auto const asked = std::exchange(state.ask, State::Ask::None);
    if (asked == State::Ask::Start && button == 0) sharedMap::share(state.shareBefore);
    if (asked == State::Ask::Stop && button < 2) sharedMap::stopSharing(button == 1);
}
// Shows or hides one side of a kind; like the heading, it is there only where the kind is shared.
void toggleSide(int kind, bool shared) {
    auto value = Runtime::instance().preferences();
    bool& on = kind == 1 ? (shared ? value.schematic.shared : value.schematic.mine)
        : kind == 2 ? (shared ? value.overlays.shapesShared : value.overlays.shapesMine)
                         : (shared ? value.map.waypointsShared : value.map.waypointsMine);
    on = !on;
    if (!Runtime::instance().save(value)) log("could not save the shown sides");
}
// Unfolds the headings a mark is listed under.
void unfold(MarkKey mark) {
    int const kind = listKind(mark.layer);
    state.folded[static_cast<size_t>(kind)] = false;
    state.folded[static_cast<size_t>(world_layout::sideGroup(kind, isShared(mark)))] = false;
}
bool panelOpen() { return Runtime::instance().snapshot()->map.worldMapPanel; }
int shownList() { return clampShownList(Runtime::instance().snapshot()->map.worldMapList); }
void setShownList(int kind) {
    auto value = Runtime::instance().preferences();
    if (value.map.worldMapList == kind) return;
    value.map.worldMapList = kind;
    state.listFirst = 0;
    if (!Runtime::instance().save(value)) log("could not save the side panel list");
}
void setPanelOpen(bool open) {
    auto value = Runtime::instance().preferences();
    if (value.map.worldMapPanel == open) return;
    value.map.worldMapPanel = open;
    if (!Runtime::instance().save(value)) log("could not save the side panel state");
}
bool changeSelected(std::function<void(Waypoint&)> const& apply);
void commitHeight() {
    if (!std::exchange(state.editingHeight, false)) return;
    auto value = state.heightInput.committedPrecise(static_cast<float>(heightMin(state.dimension)),
                                                    static_cast<float>(heightMax(state.dimension)), true);
    if (!value) return; // Incomplete: the height stays (out of range becomes the nearest end).
    state.height = static_cast<int>(*value);
    syncFollowing();
}
void commitCoordinate() {
    int axis = std::exchange(state.editingAxis, -1);
    if (axis < 0) return;
    auto value = state.coordinate.committedPrecise(-coordinateLimit, coordinateLimit, true);
    if (!value) return; // Incomplete: the waypoint keeps its place (out of range becomes the nearest end).
    changeSelected([&](Waypoint& w) { (axis == 0 ? w.x : axis == 1 ? w.y : w.z) = static_cast<int>(*value); });
}
// Ends whatever is being typed in the side panel, keeping it.
// The typed name goes to the selected mark as it is typed (L-418; placements
// and shapes too, L-489); an empty name keeps the old one.
void saveName() {
    auto text = state.name.value();
    auto mark = state.selected;
    if (text.find_first_not_of(' ') == std::string::npos || !mark) return;
    if (!pointLayer(mark->layer)) {
        if (auto const* area = areaOf(*mark); area && area->name != text && !map::rename(*mark, text))
            say(ui::translated("waypoint.saveError"));
        return;
    }
    if (mark->layer != MarkLayer::Waypoint) return;
    auto const now = waypoints::current();
    if (auto const* w = waypointOf(now, *mark); !w || w->name == text) return;
    if (!waypoints::change([&](WaypointSet& set) {
            int index = indexOfId(set.waypoints, mark->id);
            if (index < 0) return false;
            set.waypoints[static_cast<size_t>(index)].name = text;
            return true;
        })) say(ui::translated("waypoint.saveError"));
}
// Ends naming, keeping the name; left empty, the starting name comes back: the fragments typed on the way were saved.
void endName() {
    if (!std::exchange(state.editingName, false)) return;
    if (state.name.value().find_first_not_of(' ') == std::string::npos) {
        state.name.clear();
        state.name.append(state.nameOrigin);
    }
    saveName();
}
void commitName() {
    commitHeight();
    commitCoordinate();
    endName();
}
// Esc while naming: the starting name comes back.
void revertName() {
    if (!std::exchange(state.editingName, false)) return;
    state.name.clear();
    state.name.append(state.nameOrigin);
    saveName();
}
// Brings a place to the middle of the map left of the side panel.
void focus(double x, double z) {
    state.view.centerX = x + state.panelWidth / 2 / state.view.scale();
    state.view.centerZ = z;
}
// Shows a mark's row: its kind's list, or in "All" its kind unfolded (L-489).
void reveal(MarkKey mark) {
    unfold(mark);
    if (shownList() != allKinds) setShownList(listKind(mark.layer));
}
void select(std::optional<MarkKey> mark, bool move) {
    commitName();
    state.selected = mark;
    if (mark) state.rows.only(*mark);
    else state.rows.clear();
    state.bulk.disarm();
    state.deleteArmed = false;
    state.moveArmed = false;
    if (mark) {
        reveal(*mark);
        state.listToSelection = true;
    }
    if (!move || !mark) return;
    auto set = waypoints::current();
    if (auto const* w = waypointOf(set, *mark)) {
        if (auto at = shownPosition(w->x, w->y, w->z, w->dimension, state.dimension, true)) focus(at->x, at->z);
    } else if (auto const* area = areaOf(*mark))
        focus((area->area.x0 + area->area.x1) / 2.0, (area->area.z0 + area->area.z1) / 2.0);
}
AreaMark const* areaOf(MarkKey mark) {
    for (auto const& area : state.allAreas) if (area.key == mark) return &area;
    return nullptr;
}
// A change to one waypoint, found by its id when the change runs: an
// entry added or removed meanwhile cannot redirect it.
bool changeWaypoint(MarkKey mark, std::function<void(Waypoint&)> const& apply) {
    bool saved = waypoints::change([&](WaypointSet& set) {
        int index = mark.layer == MarkLayer::Waypoint ? indexOfId(set.waypoints, mark.id) : -1;
        if (index < 0) return false;
        apply(set.waypoints[static_cast<size_t>(index)]);
        return true;
    });
    if (!saved) say(ui::translated("waypoint.saveError"));
    return saved;
}
bool changeSelected(std::function<void(Waypoint&)> const& apply) {
    return state.selected && changeWaypoint(*state.selected, apply);
}
// Deletes a waypoint, a placement or a shape by its key.
bool deleteMark(MarkKey mark) { return map::remove({mark}); }
// The mark's own screen, named where it is opened (L-486).
std::string_view openScreenKey(MarkLayer layer) {
    return layer == MarkLayer::Placement ? "worldMap.openPlaced" : layer == MarkLayer::Shape ? "worldMap.openShapes" : "worldMap.openWaypoints";
}
Request openScreenRequest(std::optional<MarkKey> mark) {
    Request request;
    request.kind = !mark || pointLayer(mark->layer) ? Request::Kind::OpenWaypoints
        : mark->layer == MarkLayer::Placement ? Request::Kind::OpenSchematic : Request::Kind::OpenShape;
    request.mark = mark;
    return request;
}
// Types in the selected mark's name field, the whole name selected.
void beginName() {
    if (!state.selected || state.editingName) return;
    auto set = waypoints::current();
    std::string current;
    if (auto const* w = waypointOf(set, *state.selected)) current = w->name;
    else if (auto const* area = areaOf(*state.selected)) current = area->name;
    else return;
    state.editingName = true;
    state.nameOrigin = current;
    state.name.clear();
    state.name.append(current);
    state.name.selectAll();
}
void shareShape(overlay::ShapeId id) {
    namespace shapes = overlay::shapes;
    auto const definition = shapes::find(id);
    if (!definition) return;
    if (overlay::isShared(id)) {
        try { select(shapeKey(shapes::copyToMine(id)), false); }
        catch (overlay::ShapeSaveError const&) { say(ui::translated("shape.saveError")); }
        catch (std::exception const&) { say(ui::translated("shape.editError")); }
    } else if (auto const reason = shapes::cannotShare(); !reason.empty()) say(ui::translated(reason));
    else if (definition->follow) say(ui::translated("waypoint.share") + ": " + ui::translated("shape.shareFollows"));
    else if (!shapes::share(id)) say(ui::translated("shape.editError"));
}
void sharePlacement(std::uint64_t id) {
    namespace placements = schematic::session;
    if (common::isSharedId(id)) placements::copyToMine(id); // Selected once its file is written (takeCopied)
    else if (auto const reason = placements::cannotShare(); !reason.empty()) say(ui::translated(reason));
    else placements::share(id);
}
bool canSharePlacement(std::uint64_t id) {
    namespace placements = schematic::session;
    if (!common::isSharedId(id)) return placements::canShare() && !placements::sharing(id);
    auto const set = placements::current();
    int const index = indexOfId(set.placements, id);
    return index >= 0 && placements::loaded(set.placements[static_cast<size_t>(index)].file);
}
Request panelAction(Hit const& hit) {
    Request request;
    // A click on the field being typed in keeps typing (L-172 moves the caret).
    bool sameField = (hit.target == Target::Name && state.editingName) || (hit.target == Target::Coordinate && hit.item == state.editingAxis);
    if (!sameField) commitName();
    if (hit.target != Target::Delete) state.deleteArmed = false;
    if (hit.target != Target::MoveHere) state.moveArmed = false;
    if (hit.target != Target::Bulk) state.bulk.disarm();
    auto set = waypoints::current();
    switch (hit.target) {
    case Target::PanelClose: setPanelOpen(false); break;
    case Target::PanelAdd: {
        auto spot = playerSpot();
        if (!spot) break;
        Waypoint w;
        w.x = blockFloor(spot->x); w.y = blockFloor(spot->y); w.z = blockFloor(spot->z);
        w.dimension = spot->dimension;
        w.color = nextColor(set.lastColor);
        w.name = defaultWaypointName(set.waypoints, [](int n) { return ui::translated("waypoint.defaultName", n); });
        if (auto id = waypoints::add(w)) {
            showDimension(w.dimension);
            select(waypointKey(id), false);
        } else say(ui::translated("waypoint.saveError"));
        break;
    }
    case Target::Row:
        // Ctrl + click toggles a row, Shift + click takes a range; the map
        // stays where it is and the panel shows the one row or how many.
        if (ui::screen::heldCtrl() || ui::screen::heldShift()) {
            state.rows.click(hit.mark, ui::screen::heldCtrl(), ui::screen::heldShift(), state.listOrder);
            state.selected = state.rows.single();
            break;
        }
        if (hit.mark.layer == MarkLayer::Placement) selectPlacement(hit.mark);
        select(hit.mark, true);
        break;
    case Target::RowVisible:
        if (pointLayer(hit.mark.layer)) changeWaypoint(hit.mark, [](Waypoint& w) { w.visible = !w.visible; });
        else toggleVisible(hit.mark);
        break;
    case Target::Name: beginName(); break;
    case Target::Heading:
        if (hit.item >= 0 && hit.item < world_layout::listGroups) state.folded[static_cast<size_t>(hit.item)] = !state.folded[static_cast<size_t>(hit.item)];
        break;
    case Target::HeadingSwitch: toggleSide(world_layout::groupKind(hit.item), world_layout::sharedSide(hit.item)); break;
    case Target::Share: {
        // One's own moves to the server; a shared one is copied (L-502, L-506, L-507).
        if (state.selected && state.selected->layer == MarkLayer::Placement) { sharePlacement(state.selected->id); break; }
        if (state.selected && state.selected->layer == MarkLayer::Shape) { shareShape(state.selected->id); break; }
        auto const* w = state.selected ? waypointOf(set, *state.selected) : nullptr;
        if (!w) break;
        if (isShared(*w)) {
            if (auto const id = waypoints::copyToMine(w->id)) select(waypointKey(id), false);
            else say(ui::translated("waypoint.saveError"));
        } else if (auto const reason = waypoints::cannotShare(); !reason.empty()) say(ui::translated(reason));
        else waypoints::share(w->id);
        break;
    }
    case Target::Coordinate:
        if (auto const* w = state.selected ? waypointOf(set, *state.selected) : nullptr; w && state.editingAxis != hit.item) {
            state.editingAxis = hit.item;
            state.coordinate.begin(static_cast<float>(hit.item == 0 ? w->x : hit.item == 1 ? w->y : w->z));
        }
        break;
    case Target::Step: {
        int axis = hit.item / 2, step = (hit.item % 2 ? 1 : -1) * stepSize();
        changeSelected([&](Waypoint& w) {
            int& value = axis == 0 ? w.x : axis == 1 ? w.y : w.z;
            value = std::clamp(value + step, -coordinateLimit, coordinateLimit);
        });
        break;
    }
    case Target::MoveHere: {
        if (!state.moveArmed) { state.moveArmed = true; break; }
        state.moveArmed = false;
        // FreeCamera's virtual feet while it owns the view, like the Waypoints
        // screen's Move to feet; the body's feet otherwise (L-485).
        auto spot = freeCameraSpot();
        if (!finiteSpot(spot)) spot = playerSpot();
        if (spot)
            changeSelected([&](Waypoint& w) {
                w.x = blockFloor(spot->x); w.y = blockFloor(spot->y); w.z = blockFloor(spot->z);
                w.dimension = spot->dimension;
            });
        break;
    }
    case Target::Teleport:
        // The map stays open and the arrow moves (L-484).
        if (auto const* w = state.selected ? waypointOf(set, *state.selected) : nullptr; w && state.client)
            if (auto target = teleportTarget(*state.client, w->x, w->y, w->z, w->dimension);
                target && sendTeleport(*state.client, *target))
                say(ui::translated("worldMap.teleported", target->x, target->y, target->z));
        break;
    case Target::Temporary: changeSelected([](Waypoint& w) { w.temporary = !w.temporary; }); break;
    case Target::Swatch: changeSelected([&](Waypoint& w) { w.color = clampColor(hit.item); }); break;
    case Target::Delete: {
        auto const* chosen = state.selected ? waypointOf(set, *state.selected) : nullptr;
        if (!state.deleteArmed && !(chosen && chosen->temporary && !isShared(*chosen))) { state.deleteArmed = true; break; }
        state.deleteArmed = false;
        if (!state.selected) break;
        if (!deleteMark(*state.selected)) say(ui::translated("waypoint.saveError"));
        else select(std::nullopt, false);
        break;
    }
    case Target::Bulk: {
        auto const actions = ui::bulkActions(ui::SelectionList::MapPanel);
        if (!state.rows.several() || hit.item < 0 || hit.item >= static_cast<int>(actions.size())) break;
        auto action = actions[static_cast<size_t>(hit.item)];
        if (!state.bulk.press(action)) break;
        bool saved = action == ui::BulkAction::Delete ? map::remove(state.rows.keys) : setVisible(state.rows.keys, action == ui::BulkAction::Show);
        if (!saved) say(ui::translated("waypoint.saveError"));
        if (action == ui::BulkAction::Delete) select(std::nullopt, false);
        break;
    }
    case Target::OpenScreen:
        return openScreenRequest(state.selected);
    default: break;
    }
    return request;
}
// This world's seed as the client received it; none when it is zero, which
// servers that hide the seed send.
std::optional<std::uint64_t> worldSeed() {
    auto* player = state.client ? state.client->getLocalPlayer() : nullptr;
    if (!player) return std::nullopt;
    auto seed = static_cast<std::uint64_t>(player->getLevel().getLevelSeed64().mValue);
    if (!seed) return std::nullopt;
    return seed;
}
// The seed map knows the three vanilla dimensions only.
bool seedLinks() { return Runtime::instance().snapshot()->map.seedLink && !dimensions::custom(state.dimension); }
bool wkdChosen() { return Runtime::instance().snapshot()->map.seedSite == 1; }
void openSeedMap(int x, int z) {
    auto seed = worldSeed();
    if (!seed) { say(ui::translated("worldMap.noSeed")); return; }
    auto version = ll::getGameVersion();
    // The same scale as the map: screen pixels per block.
    double pixelsPerBlock = state.view.scale() * state.pixelsPerUnit;
    auto url = wkdChosen()
        ? wkdUrl(*seed, wkdVersion(version.major, version.minor, version.patch), state.dimension, x, z, wkdZoom(pixelsPerBlock))
        : seedMapUrl(*seed, seedMapPlatform(version.major, version.minor, version.patch), state.dimension, x, z,
                     seedMapZoom(pixelsPerBlock));
    if (!openUrl(url)) say(ui::translated("worldMap.linkFailed"));
}
void copyCoordinates(int x, int y, int z, bool heightKnown) {
    auto text = coordinatesText(x, y, z, heightKnown);
    say(ui::translated(copyText(text) ? "worldMap.coordinatesCopied" : "worldMap.coordinatesCopyFailed", text));
}
void copySeed() {
    auto seed = worldSeed();
    if (!seed) { say(ui::translated("worldMap.noSeed")); return; }
    say(ui::translated(copyText(seedText(*seed)) ? "worldMap.seedCopied" : "worldMap.copyFailed", seedText(*seed)));
}
struct MenuCoordinates {
    int x, y, z;
    bool heightKnown;
};
// The place a menu's Teleport and Copy coordinates mean. A footprint has no
// saved point of its own: its middle X/Z, at the recorded surface outside
// the Nether (whose map is its cave bands). With no recorded floor (unknown,
// a wall or a drop) the fallback is the player's height.
std::optional<MenuCoordinates> menuCoordinates(Menu const& menu, WaypointSet const& set) {
    if (menu.kind == MenuKind::Ground) return {{menu.worldX, menu.worldY, menu.worldZ, menu.known}};
    if (menu.kind == MenuKind::Waypoint) {
        auto const* w = waypointOf(set, menu.mark);
        if (!w) return std::nullopt;
        return {{w->x, w->y, w->z, true}};
    }
    auto const* area = areaOf(menu.mark);
    if (!area) return std::nullopt;
    int const x = areaCenter(area->area.x0, area->area.x1), z = areaCenter(area->area.z0, area->area.z1);
    auto const layer = state.dimension == 1 ? shownLayer() : surfaceLayer(state.dimension);
    if (auto column = landAt(layer, x, z); column && columnHasFloor(*column)) return {{x, column->height + 1, z, true}};
    if (auto spot = playerSpot()) return {{x, blockFloor(spot->y), z, false}};
    return std::nullopt;
}
// Where the menu's teleport goes, when the world lets this player use /tp.
std::optional<TeleportTarget> menuTeleportTarget(Menu const& menu, WaypointSet const& set) {
    if (!state.client) return std::nullopt;
    auto place = menuCoordinates(menu, set);
    if (!place) return std::nullopt;
    int dimension = state.dimension;
    if (menu.kind == MenuKind::Waypoint) {
        auto const* w = waypointOf(set, menu.mark);
        if (!w) return std::nullopt;
        dimension = w->dimension;
    }
    return teleportTarget(*state.client, place->x, place->y, place->z, dimension);
}
// A row of the open menu, by what it is (WorldMapMenu.h).
struct MenuRow {
    std::string text;
    MenuItem item;
    bool lineBefore = false;
};
// ---- The chosen area (L-462) ----
bool insideArea(float x, float y) {
    return state.area && !state.area->dragging && state.area->blocks().contains(state.view.worldX(x), state.view.worldZ(y));
}
// Why the chosen area cannot be saved now, if it cannot.
std::optional<std::string> areaRefusal() {
    if (!state.area) return std::string();
    if (!area_image::fits(state.area->blocks()))
        return ui::translated("worldMap.areaTooLarge", area_image::limitSide, area_image::limitSide);
    if (image_export::busy()) return ui::translated("worldMap.imageBusy");
    return std::nullopt;
}
void saveArea() {
    if (!state.area || areaRefusal()) return;
    if (!image_export::begin(shownLayer(), focusHeight(), state.area->blocks(), state.dimension, waypoints::imageWorldName()))
        say(ui::translated("worldMap.imageFailed"), true);
    else state.notice.clear(); // The last saved notice would hide the progress.
}
void shareChosenArea() {
    if (!state.area || !area_image::fits(state.area->blocks())) return;
    if (auto const reason = information::unusableReason(sharedMap::status().changing); !reason.empty()) {
        say(ui::translated(reason));
        return;
    }
    sharedMap::shareArea(shownLayer(), state.area->blocks());
    say(ui::translated("worldMap.areaShared"));
}
// The marks drawn inside the area join the side list's selection (L-190).
void takeAreaMarks() {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    std::vector<area_image::WorldMark> marks;
    for (auto const& mark : state.areas)
        marks.push_back({mark.key, double(mark.area.x0), double(mark.area.z0), double(mark.area.x1), double(mark.area.z1)});
    if (map.waypoints && layers().waypoints) {
        auto set = waypoints::current();
        for (auto const& w : set.waypoints)
            if (auto at = !sideShown(set, w) ? std::nullopt : shownPosition(w.x, w.y, w.z, w.dimension, state.dimension, map.waypointsCrossScale))
                marks.push_back({waypointKey(w.id), double(at->x), double(at->z), double(at->x), double(at->z)});
    }
    auto taken = area_image::marksInside(marks, state.area->blocks(), shownList());
    if (taken.keys.empty()) return;
    commitName();
    setPanelOpen(true);
    setShownList(taken.listKind);
    for (auto key : taken.keys) unfold(key);
    state.rows.selectAll(taken.keys);
    state.selected = state.rows.single();
    state.listToSelection = true;
    state.bulk.disarm();
    state.deleteArmed = false;
    state.moveArmed = false;
}
std::string imageResultText(image_export::Result const& result) {
    switch (result.kind) {
    case image_export::Result::Kind::Saved: return ui::translated("worldMap.imageSaved", result.fileName);
    case image_export::Result::Kind::Empty: return ui::translated("worldMap.imageEmpty");
    case image_export::Result::Kind::NoMemory: return ui::translated("worldMap.imageNoMemory");
    default: return ui::translated("worldMap.imageFailed");
    }
}
std::vector<MenuRow> menuRows(Menu const& menu, WaypointSet const& set) {
    std::vector<MenuRow> rows;
    bool ground = menu.kind == MenuKind::Ground, teleport = menuTeleportTarget(menu, set).has_value();
    auto const* w = ground ? nullptr : waypointOf(set, menu.mark);
    auto const* area = ground ? nullptr : areaOf(menu.mark);
    bool const visible = (w && w->visible) || (area && area->visible);
    for (auto const& entry : ground ? groundMenu(teleport, seedLinks()) : menu.kind == MenuKind::Waypoint ? waypointMenu(teleport)
                                                                                                          : areaMenu(teleport, menu.kind == MenuKind::Placement)) {
        std::string text;
        switch (entry.item) {
        case MenuItem::AddWaypoint: text = ui::translated("worldMap.addHere"); break;
        case MenuItem::Teleport: text = ui::translated(ground ? "worldMap.teleportHere" : "worldMap.teleport"); break;
        case MenuItem::CopyCoordinates: text = ui::translated("worldMap.copyCoordinates"); break;
        case MenuItem::CopySeed: text = ui::translated("worldMap.copySeed"); break;
        case MenuItem::OpenSeedMap: text = ui::translated(wkdChosen() ? "worldMap.openWkd" : "worldMap.openSeedMap"); break;
        case MenuItem::Rename: text = ui::translated("worldMap.rename"); break;
        case MenuItem::UseMoveTarget: text = ui::translated("worldMap.useMoveTarget"); break;
        case MenuItem::ToggleVisible: text = ui::translated(visible ? "worldMap.hide" : "worldMap.show"); break;
        case MenuItem::OpenScreen: text = ui::translated(openScreenKey(menu.mark.layer)); break;
        case MenuItem::Delete: text = ui::armedLabel(ui::translated("worldMap.delete"), isShared(menu.mark) ? ui::translated("waypoint.confirmForAll") : ui::confirmDelete(), menu.armed); break;
        }
        rows.push_back({std::move(text), entry.item, entry.lineBefore});
    }
    return rows;
}
Request chooseMenu(int index) {
    auto menu = *state.menu;
    auto set = waypoints::current();
    Request request;
    auto rows = menuRows(menu, set);
    if (index < 0 || index >= static_cast<int>(rows.size())) return request;
    auto item = rows[static_cast<size_t>(index)].item;
    bool const ground = menu.kind == MenuKind::Ground;
    auto const* w = ground ? nullptr : waypointOf(set, menu.mark);
    auto const* area = ground ? nullptr : areaOf(menu.mark);
    if (!ground && !w && !area) { state.menu.reset(); return request; } // Gone meanwhile: nothing to act on.
    if (item == MenuItem::Delete) {
        if (!menu.armed && !(w && w->temporary && !isShared(*w))) { state.menu->armed = true; return request; }
        state.menu.reset();
        auto name = w ? w->name : area->name;
        bool saved = deleteMark(menu.mark);
        say(ui::translated(saved ? "worldMap.deleted" : "waypoint.saveError", name));
        return request;
    }
    state.menu.reset();
    switch (item) {
    case MenuItem::AddWaypoint: {
        request.kind = Request::Kind::AddWaypoint;
        auto& d = request.draft;
        d.x = menu.worldX; d.y = menu.worldY; d.z = menu.worldZ;
        d.dimension = state.dimension;
        d.color = nextColor(set.lastColor);
        d.name = defaultWaypointName(set.waypoints, [](int n) { return ui::translated("waypoint.defaultName", n); });
        break;
    }
    case MenuItem::Teleport:
        if (auto target = menuTeleportTarget(menu, set); target && sendTeleport(*state.client, *target))
            say(ui::translated("worldMap.teleported", target->x, target->y, target->z));
        break;
    case MenuItem::CopyCoordinates:
        if (auto place = menuCoordinates(menu, set)) copyCoordinates(place->x, place->y, place->z, place->heightKnown);
        break;
    case MenuItem::CopySeed: copySeed(); break;
    case MenuItem::OpenSeedMap: openSeedMap(menu.worldX, menu.worldZ); break;
    case MenuItem::UseMoveTarget:
        if (selectPlacement(menu.mark)) {
            setPanelOpen(true);
            select(menu.mark, false);
            if (area) say(ui::translated("schematic.menu.moveTarget") + ": " + area->name);
        }
        break;
    case MenuItem::Rename:
        selectPlacement(menu.mark); // The schematic's chosen one too; other marks are left alone.
        setPanelOpen(true);
        select(menu.mark, false);
        beginName(); // the name field, the whole name selected (L-489)
        break;
    case MenuItem::ToggleVisible:
        if (w) changeWaypoint(menu.mark, [](Waypoint& v) { v.visible = !v.visible; });
        else toggleVisible(menu.mark);
        break;
    case MenuItem::OpenScreen: return openScreenRequest(menu.mark);
    case MenuItem::Delete: break;
    }
    return request;
}
Hit const* hitAt(float x, float y) { return world_layout::hitAt(state.hits, x, y); }
std::optional<MarkKey> markerAt(float x, float y) { return markAt(state.markers, x, y); }
void openMenu(float x, float y) {
    if (auto mark = markerAt(x, y)) {
        state.menu = Menu{menuKind(*mark), x, y, *mark};
        return;
    }
    int wx = blockFloor(state.view.worldX(x)), wz = blockFloor(state.view.worldZ(y));
    Menu menu{MenuKind::Ground, x, y};
    menu.worldX = wx;
    menu.worldZ = wz;
    if (auto column = landAt(shownLayer(), wx, wz); column && columnHasFloor(*column)) {
        menu.worldY = column->height + 1;
        menu.known = true;
    } else if (auto spot = playerSpot()) menu.worldY = blockFloor(spot->y);
    state.menu = menu;
}

// ---- Drawing ----
Rgb rgb(std::uint32_t color) { return {channel(color, 0) / 255.f, channel(color, 1) / 255.f, channel(color, 2) / 255.f}; }
void cross(MinecraftUIRenderContext& context, float cx, float cy, Rgb color, float opacity = 1) {
    for (int pass = 0; pass < 2; ++pass)
        for (int i = -2; i <= 2; ++i)
            for (int sign : {1, -1}) {
                float x = cx + i - .5f, y = cy + sign * i - .5f;
                if (pass == 0) ui::fill(context, x - 1, y - 1, 3, 3, ui::palette::shade, .85f * opacity);
                else ui::fill(context, x, y, 1, 1, color, opacity);
            }
}
// A waypoint's mark in the side panel.
void waypointGlyph(MinecraftUIRenderContext& context, float cx, float cy, Waypoint const& w, float opacity) {
    Rgb const color = rgb(waypointColors[static_cast<size_t>(clampColor(w.color))]);
    if (isShared(w)) drawSharedHalo(context, cx, cy, w.death ? smallCross : HaloShape::diamond(7), color, opacity);
    if (w.death) cross(context, cx, cy, color, opacity);
    else drawWaypointDiamond(context, cx, cy, 7, color, {opacity, w.temporary});
}
constexpr float nameScale = .75f;
// A dark plate keeps small names readable on bright terrain (sand, snow).
void nameLabel(MinecraftUIRenderContext& context, float cx, float y, std::vector<ui::PlateLine> const& lines, float width) {
#ifdef LAMIUM_LABEL_TRACE
    // The names' widths and run marks too (a plate wider than its name, 2026-12-07).
    bool const marks = ui::labelTraceMarks;
    ui::labelTraceMarks = true;
#endif
    ui::plateLabel(context, std::round(cx - width / 2), std::round(y), width, lines, nameScale);
#ifdef LAMIUM_LABEL_TRACE
    ui::labelTraceMarks = marks;
#endif
}
float button(MinecraftUIRenderContext& context, float x, float y, std::string const& text, Target target, bool on,
             bool hover, int item = -1) {
    float w = ui::textWidth(context, text) + 8;
    ui::drawButton(context, x, y, w, buttonHeight, text, hover, on ? ui::ButtonKind::Primary : ui::ButtonKind::Plain);
    state.hits.push_back(world_layout::hit({x, y, w, buttonHeight}, target, item));
    return w;
}
bool hovering(float x, float y, float w, float h) {
    return state.pointer.x >= x && state.pointer.y >= y && state.pointer.x < x + w && state.pointer.y < y + h;
}

void drawTiles(MinecraftUIRenderContext& context, glm::vec2 size, double pixelsPerUnit, MapLayer layer, int& empty,
               int& shown) {
    auto& client = context.mClient;
    auto& view = state.view;
    int lod = lodFor(view.scale(), pixelsPerUnit);
    auto tiles = visibleTiles(view, lod);
    auto focus = focusHeight();
    int const focusKey = focus ? caveFocusKey(*focus) : std::numeric_limits<int>::min();
    store::want(layer, tiles, focus);
    double time = now();
    int budget = time - state.openedAt < 1 ? uploadsWhileOpening : uploadsPerFrame;
    ++tileFrame;
    auto ready = [&](int index) {
        auto const& slot = slots[static_cast<size_t>(index)];
        return slot.uploaded && tileFrame >= slot.readyAt;
    };
    std::vector<bool> usedNow(slotCount, false);
    auto findSlot = [&](TileKey tile) -> int {
        for (int i = 0; i < slotCount; ++i)
            if (slots[static_cast<size_t>(i)].tile && slots[static_cast<size_t>(i)].tile->first == layer
                && slots[static_cast<size_t>(i)].tile->second == tile
                && slots[static_cast<size_t>(i)].focus == focusKey) return i;
        return -1;
    };
    auto rectOf = [&](TileKey tile) {
        double blocks = tileBlocks(tile.lod);
        float x0 = static_cast<float>(snapToPixel(view.screenX(tile.x * blocks), pixelsPerUnit));
        float x1 = static_cast<float>(snapToPixel(view.screenX((tile.x + 1) * blocks), pixelsPerUnit));
        float y0 = static_cast<float>(snapToPixel(view.screenY(tile.z * blocks), pixelsPerUnit));
        float y1 = static_cast<float>(snapToPixel(view.screenY((tile.z + 1) * blocks), pixelsPerUnit));
        return ui::ImageRect{x0, y0, x1 - x0, y1 - y0};
    };
    auto drawSlot = [&](int index, ui::ImageRect rect, float u, float v, float span) {
        auto& slot = slots[static_cast<size_t>(index)];
        slot.used = time;
        usedNow[static_cast<size_t>(index)] = true;
        if (!ui::runtimeImage(context, slotLocation(index), rect, u, v, span, span)) slot.uploaded = false;
    };
    // Ready slots of this layer, and the tiles in view without their own.
    auto onGpu = [&](std::vector<int>& at) {
        std::vector<TileKey> keys;
        at.clear();
        for (int i = 0; i < slotCount; ++i)
            if (auto const& slot = slots[static_cast<size_t>(i)]; ready(i) && slot.tile && slot.tile->first == layer
                && slot.focus == focusKey) {
                keys.push_back(slot.tile->second);
                at.push_back(i);
            }
        return keys;
    };
    std::vector<TileKey> missing;
    for (auto tile : tiles)
        if (int index = findSlot(tile); index < 0 || !ready(index)) missing.push_back(tile);
    // Finer images standing in after zooming out are taken for new tiles last.
    std::vector<bool> standing(slotCount, false);
    std::vector<int> gpuSlots;
    auto gpuTiles = onGpu(gpuSlots);
    for (auto i : finerStandIns(lod, missing, gpuTiles)) standing[static_cast<size_t>(gpuSlots[i])] = true;
    missing.clear();
    for (auto tile : tiles) {
        auto image = store::image(layer, tile, focus);
        // An image with nothing in it is not uploaded, but a coarser image
        // may still stand in for it (L-215).
        bool hollow = image && !image->pixels;
        if (hollow) ++empty;
        int index = findSlot(tile);
        if ((!image || hollow) && index >= 0) {
            slots[static_cast<size_t>(index)] = Slot{};
            index = -1;
        }
        bool current = image && index >= 0 && slots[static_cast<size_t>(index)].uploaded
            && slots[static_cast<size_t>(index)].version == image->version;
        if (image && !hollow && !current && budget > 0) {
            if (index < 0) {
                std::pair<bool, double> oldest{true, INFINITY};
                for (int i = 0; i < slotCount; ++i) {
                    auto const& s = slots[static_cast<size_t>(i)];
                    // Shown this frame, or still waiting for its image to land.
                    if (usedNow[static_cast<size_t>(i)] || (s.uploaded && tileFrame < s.readyAt)) continue;
                    std::pair<bool, double> age{standing[static_cast<size_t>(i)], s.tile ? s.used : -INFINITY};
                    if (index < 0 || age < oldest) { oldest = age; index = i; }
                }
            }
            if (index >= 0) {
                auto& slot = slots[static_cast<size_t>(index)];
                --budget;
                try {
                    bool moved = !slot.tile || slot.tile->first != layer || slot.tile->second != tile
                        || slot.focus != focusKey;
                    if (upload(client, slotLocation(index), *image->pixels, regionBlocks, slot.uploaded)) {
                        if (moved) slot.readyAt = tileFrame + 3;
                        // Newest now, so it is not taken again before it shows.
                        slot.used = time;
                        usedNow[static_cast<size_t>(index)] = true;
                        slot.uploaded = true;
                        slot.tile = std::pair{layer, tile};
                        slot.focus = focusKey;
                        slot.version = image->version;
                    } else slot = Slot{};
                } catch (...) { slot = Slot{}; }
            }
        }
        if (index >= 0 && ready(index) && slots[static_cast<size_t>(index)].tile
            && slots[static_cast<size_t>(index)].tile->second == tile) {
            drawSlot(index, rectOf(tile), 0, 0, 1);
            ++shown;
            continue;
        }
        // Not ready: a coarser image already on the GPU stands in.
        for (int up = 1; tile.lod + up <= maxLod; ++up) {
            TileKey parent{tile.lod + up, tile.x >> up, tile.z >> up};
            int at = findSlot(parent);
            if (at < 0 || !ready(at)) continue;
            float span = 1.f / static_cast<float>(1 << up);
            drawSlot(at, rectOf(tile), (tile.x - (parent.x << up)) * span, (tile.z - (parent.z << up)) * span, span);
            break;
        }
        missing.push_back(tile);
    }
    // Zooming out: finer images on the GPU draw over the coarser stand-in.
    gpuTiles = onGpu(gpuSlots);
    for (auto i : finerStandIns(lod, missing, gpuTiles)) drawSlot(gpuSlots[i], rectOf(gpuTiles[i]), 0, 0, 1);
    (void)size;
}

// A mark's name, drawn after every mark when it is wanted (drawNames).
struct MarkName {
    MarkKey key;
    float cx, y;
    std::string text;
    Rgb color;
    std::optional<int> meters = {}; // From the player, when in this dimension.
    bool player = false, pointed = false; // A radar player's name, and whether the pointer is on its mark.
};
// Slime chunks (L-232): a green wash over the Overworld terrain, under every
// mark. Near, a rectangle per row run and the areas' outline; farther out,
// prepared images of whole squares of chunks (SlimeImageLevel). Too far to
// tell chunks apart it is not drawn; the place under the pointer names a
// slime chunk at any zoom.
constexpr std::uint32_t slimeColor = waypointColors[3];
information::SlimeChunkCache slimeCache;
struct SlimeSlot {
    std::optional<std::tuple<int, int, int>> key; // chunks per side, image x, image z
    bool uploaded = false;
    double used = 0;
    unsigned readyAt = 0; // as Slot: a reused slot shows its old image a few frames
};
std::array<SlimeSlot, slimeSlotCount> slimeSlots;
bool slimeShown() {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    return state.dimension == 0 && map.worldMapSlime && onWorldMap(map.slimeShownOn);
}
double slimeUnitsPerChunk() { return state.view.scale() * 16; }
// The chunks on screen, under the top bar too: it draws over them, and its
// height is only known after the slime layer (drawBars).
struct SlimeArea { int x0, x1, z0, z1; };
SlimeArea slimeArea() {
    auto const& view = state.view;
    auto chunk = [](double block) { return static_cast<int>(std::floor(block / 16)); };
    return {chunk(view.worldX(0)), chunk(view.worldX(view.width)), chunk(view.worldZ(0)), chunk(view.worldZ(view.height))};
}
// The images covering an area, in image units.
SlimeArea slimeImageGrid(information::SlimeImageLevel level, SlimeArea a) {
    auto floorDiv = [](int v, int b) { return v >= 0 ? v / b : -((-v + b - 1) / b); };
    return {floorDiv(a.x0, level.chunks), floorDiv(a.x1, level.chunks), floorDiv(a.z0, level.chunks), floorDiv(a.z1, level.chunks)};
}
bool slimeDrawable() {
    if (slimeUnitsPerChunk() >= information::slimeRectMinUnits) return true;
    auto level = information::slimeImageLevel(slimeUnitsPerChunk());
    if (!level) return false;
    // A large screen at a small GUI scale needs more images than there are
    // slots; the panel then asks to zoom in rather than show nothing.
    auto g = slimeImageGrid(*level, slimeArea());
    return (g.x1 - g.x0 + 1) * (g.z1 - g.z0 + 1) <= slimeSlotCount;
}
void drawSlimeImages(MinecraftUIRenderContext& context, information::SlimeImageLevel level, SlimeArea area) {
    auto const& view = state.view;
    auto [bx0, bx1, bz0, bz1] = slimeImageGrid(level, area);
    if ((bx1 - bx0 + 1) * (bz1 - bz0 + 1) > slimeSlotCount) return; // slimeDrawable said no
    double time = now();
    // The farthest image is 65536 chunks, tens of milliseconds to work out
    // at once: the rule is filled in a few cache blocks a frame, and an
    // image is built once all of its chunks and their neighbors are in.
    int budget = 4, rules = 8;
    std::array<bool, slimeSlotCount> usedNow{};
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            std::tuple key{level.chunks, bx, bz};
            int index = -1;
            for (int i = 0; i < slimeSlotCount; ++i)
                if (slimeSlots[static_cast<size_t>(i)].key == key) { index = i; break; }
            if (index < 0) {
                if (budget <= 0) continue;
                int cx = bx * level.chunks, cz = bz * level.chunks;
                if (!slimeCache.warm(cx - 1, cx + level.chunks, cz - 1, cz + level.chunks, rules)) continue;
                // An empty slot first, then the one shown longest ago.
                auto age = [](SlimeSlot const& s) { return std::pair{s.key.has_value(), s.used}; };
                for (int i = 0; i < slimeSlotCount; ++i)
                    if (!usedNow[static_cast<size_t>(i)]
                        && (index < 0 || age(slimeSlots[static_cast<size_t>(i)]) < age(slimeSlots[static_cast<size_t>(index)])))
                        index = i;
                if (index < 0) continue;
                --budget;
                auto& slot = slimeSlots[static_cast<size_t>(index)];
                auto alpha = [](int a) { return (slimeColor & 0xFFFFFFu) | static_cast<std::uint32_t>(a) << 24; };
                auto pixels = information::slimeImage(cx, cz, level, alpha(77), alpha(140), slimeCache);
                try {
                    if (upload(context.mClient, slotLocation(slimeSlotBase + index), pixels, level.chunks * level.perChunk, slot.uploaded)) {
                        slot.readyAt = tileFrame + 3;
                        slot.uploaded = true;
                        slot.key = key;
                    } else slot = SlimeSlot{};
                } catch (...) { slot = SlimeSlot{}; }
                if (!slot.key) continue;
            }
            auto& slot = slimeSlots[static_cast<size_t>(index)];
            slot.used = time;
            usedNow[static_cast<size_t>(index)] = true;
            if (tileFrame < slot.readyAt) continue;
            double blocks = level.chunks * 16.0;
            float sx0 = static_cast<float>(snapToPixel(view.screenX(bx * blocks), state.pixelsPerUnit));
            float sx1 = static_cast<float>(snapToPixel(view.screenX((bx + 1) * blocks), state.pixelsPerUnit));
            float sy0 = static_cast<float>(snapToPixel(view.screenY(bz * blocks), state.pixelsPerUnit));
            float sy1 = static_cast<float>(snapToPixel(view.screenY((bz + 1) * blocks), state.pixelsPerUnit));
            if (!ui::runtimeImage(context, slotLocation(slimeSlotBase + index), {sx0, sy0, sx1 - sx0, sy1 - sy0}))
                slot = SlimeSlot{};
        }
}
void drawSlimeChunks(MinecraftUIRenderContext& context) {
    if (!slimeShown() || !slimeDrawable()) return;
    auto const& view = state.view;
    auto area = slimeArea();
    if (auto level = information::slimeImageLevel(slimeUnitsPerChunk())) {
        drawSlimeImages(context, *level, area);
        return;
    }
    auto [x0, x1, z0, z1] = area;
    auto color = rgb(slimeColor);
    auto sx = [&](int edge) { return std::round(static_cast<float>(view.screenX(edge * 16.0))); };
    auto sy = [&](int edge) { return std::round(static_cast<float>(view.screenY(edge * 16.0))); };
    for (auto const& run : information::slimeRuns(x0, x1, z0, z1, slimeCache))
        ui::fill(context, sx(run.x0), sy(run.z), sx(run.x1 + 1) - sx(run.x0), sy(run.z + 1) - sy(run.z), color, .3f);
    // The outline of each area, not of each run, so chunks touching up or
    // down read as one area like those side by side.
    for (auto const& edge : information::slimeEdges(x0, x1, z0, z1, slimeCache)) {
        float inside = edge.before ? -1.f : 0.f;
        if (edge.horizontal) ui::fill(context, sx(edge.from), sy(edge.line) + inside, sx(edge.to) - sx(edge.from), 1, color, .55f);
        else ui::fill(context, sx(edge.line) + inside, sy(edge.from), 1, sy(edge.to) - sy(edge.from), color, .55f);
    }
}
// Simulation distance outer edge (L-490): extends over unrecorded areas too;
// locator-only outer edges are dashed and fainter.
void drawSimulatedChunks(MinecraftUIRenderContext& context, Settings::Map const& settings) {
    namespace sim = overlay::simulated;
    if (!settings.mapSimulated || !onWorldMap(settings.simulatedShownOn)) return;
    auto const range = simulatedRange();
    if (!range) { state.simCache = {}; return; }
    auto spot = playerSpot();
    auto* player = state.client ? state.client->getLocalPlayer() : nullptr;
    if (!spot || !player || spot->dimension != state.dimension) return;
    std::vector<sim::Chunk> exact{sim::chunkAt(spot->x, spot->z)};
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
    if (!cache.built || cache.dimension != state.dimension || cache.range != *range
        || cache.exact != exact || cache.locator != locator) {
        cache.edges = sim::mapOuterEdges(exact, locator, *range);
        cache.dimension = state.dimension;
        cache.range = *range;
        cache.exact = std::move(exact);
        cache.locator = std::move(locator);
        cache.built = true;
    }
    if (cache.edges.empty()) return;
    auto const& view = state.view;
    auto const infoColor = ui::palette::info;
    auto const black = ui::palette::shade;
    // Dash locator-only edges only when a chunk is wide enough for uniform
    // dashes on staircase corners; zoomed out, draw them dimmer and continuous.
    float const chunkUnits = static_cast<float>(std::abs(view.screenX(16.0) - view.screenX(0.0)));
    bool const allowDash = chunkUnits >= 12.f;
    auto paint = [&](bool halo) {
        float const thick = halo ? 3.f : 1.f;
        float const offset = halo ? -1.f : 0.f;
        for (auto const& e : cache.edges) {
            bool const horizontal = e.z0 == e.z1;
            float const x0 = std::round(static_cast<float>(view.screenX(e.x0 * 16.0)));
            float const y0 = std::round(static_cast<float>(view.screenY(e.z0 * 16.0)));
            float const x1 = std::round(static_cast<float>(view.screenX(e.x1 * 16.0)));
            float const y1 = std::round(static_cast<float>(view.screenY(e.z1 * 16.0)));
            float const minX = std::min(x0, x1), maxX = std::max(x0, x1);
            float const minY = std::min(y0, y1), maxY = std::max(y0, y1);
            if (maxX < -4 || maxY < -4 || minX > view.width + 4 || minY > view.height + 4) continue;
            float const start = horizontal ? std::max(minX, -4.f) : std::max(minY, -4.f);
            float const end = horizontal ? std::min(maxX, static_cast<float>(view.width) + 4.f)
                                         : std::min(maxY, static_cast<float>(view.height) + 4.f);
            if (end <= start) continue;
            float const fixed = horizontal ? y0 : x0;
            bool const dashed = e.locator && allowDash;
            float const alphaScale = !e.locator ? 1.f : dashed ? .78f : .55f;
            float const alpha = (halo ? .38f : .95f) * alphaScale;
            auto const color = halo ? black : infoColor;
            auto span = [&](float a, float b, float spanAlpha) {
                if (b <= a) return;
                if (horizontal) ui::fill(context, a, fixed + offset, b - a, thick, color, spanAlpha);
                else ui::fill(context, fixed + offset, a, thick, b - a, color, spanAlpha);
            };
            constexpr float dashOn = 4.f, dashOff = 3.f, period = dashOn + dashOff;
            if (!dashed) {
                // Close the far corner pixel where horizontal and vertical edges meet.
                span(start, end + 1.f, alpha);
            } else if ((end - start) / period > 128.f) {
                span(start, end + 1.f, alpha * .7f);
            } else {
                float const origin = horizontal ? minX : minY;
                float const phase = std::fmod(start - origin, period);
                float pos = start - phase;
                while (pos < end) {
                    span(std::max(start, pos), std::min(end, pos + dashOn), alpha);
                    pos += period;
                }
            }
        }
    };
    paint(true);
    paint(false);
}
// A shared placement's or shape's glow (L-506, L-507): its color in rings outside the black edge, growing fainter.
template <size_t N>
void boxGlow(MinecraftUIRenderContext& context, float x, float y, float w, float h, Rgb color, std::array<float, N> const& fade, float opacity) {
    for (size_t i = 0; i < N; ++i) {
        float const out = static_cast<float>(i) + 2;
        ui::frame(context, x - out, y - out, w + 2 * out, h + 2 * out, color, fade[i] * opacity);
    }
}
void band(MinecraftUIRenderContext& context, int x0, int y0, int x1, int y1, int ring, Rgb color, float opacity) {
    for (auto const& r : ellipseBand(x0, y0, x1, y1, ring))
        ui::fill(context, static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h), color, opacity);
}
template <size_t N>
void roundGlow(MinecraftUIRenderContext& context, int x0, int y0, int x1, int y1, Rgb color, std::array<float, N> const& fade, float opacity) {
    for (size_t i = 0; i < N; ++i) band(context, x0, y0, x1, y1, static_cast<int>(i) + 2, color, fade[i] * opacity);
}
// A placement's corner marks (L-296): an L two units thick at each corner,
// reaching one unit out of the frame.
void footprintCorners(MinecraftUIRenderContext& context, float x, float y, float w, float h, Rgb color, float opacity) {
    float l = std::min({5.f, w / 2 + 1, h / 2 + 1});
    for (float cx : {x - 1, x + w - 1})
        for (float cy : {y - 1, y + h - 1}) {
            float hx = cx == x - 1 ? cx : cx - l + 2, vy = cy == y - 1 ? cy : cy - l + 2;
            ui::fill(context, hx, cy, l, 2, color, opacity);
            ui::fill(context, cx, vy, 2, l, color, opacity);
        }
}
// Footprints (L-139): shapes, then schematic placements over them, each a
// faint fill, a frame and its name, under the other markers. Hidden ones
// stay faint, like hidden waypoints; every selected one is framed white.
void drawAreas(MinecraftUIRenderContext& context, std::vector<MarkName>& names) {
    auto& view = state.view;
    auto on = layers();
    state.allAreas = shapeMarks(state.dimension);
    auto placements = placementMarks(state.dimension);
    state.allAreas.insert(state.allAreas.end(), placements.begin(), placements.end());
    state.areas.clear();
    for (auto const& mark : state.allAreas)
        if (mark.sideShown && layerShown(on, mark.key.layer)) state.areas.push_back(mark);
    auto spot = playerSpot();
    for (auto const& mark : state.areas) {
        auto const& a = mark.area;
        float x0 = std::round(static_cast<float>(view.screenX(a.x0))), y0 = std::round(static_cast<float>(view.screenY(a.z0)));
        float x1 = std::round(static_cast<float>(view.screenX(a.x1))), y1 = std::round(static_cast<float>(view.screenY(a.z1)));
        // Never smaller than a few units, so a far-out view still shows it.
        float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        float w = std::max(x1 - x0, 4.f), h = std::max(y1 - y0, 4.f);
        x0 = cx - w / 2; y0 = cy - h / 2;
        if (x0 + w < -20 || y0 + h < -20 || x0 > view.width + 20 || y0 > view.height + 20) continue;
        auto color = rgb(mark.color);
        bool chosen = mark.selected || (state.panelWidth > 0 && state.rows.contains(mark.key));
        float opacity = mark.visible ? 1.f : .35f;
        auto line = chosen ? ui::palette::white : color;
        if (mark.key.layer == MarkLayer::Placement) {
            // Placements keep the fill and gain corner marks; shapes are a
            // plain line in their own shape from above (L-296).
            if (mark.shared()) boxGlow(context, x0, y0, w, h, color, sharedFade, opacity);
            ui::fill(context, x0, y0, w, h, color, .16f * opacity);
            ui::frame(context, x0 - 1, y0 - 1, w + 2, h + 2, ui::palette::shade, .6f * opacity);
            ui::frame(context, x0, y0, w, h, line, opacity);
            footprintCorners(context, x0, y0, w, h, line, opacity);
        } else if (mark.round) {
            int ix0 = static_cast<int>(x0), iy0 = static_cast<int>(y0), ix1 = static_cast<int>(x0 + w), iy1 = static_cast<int>(y0 + h);
            if (mark.shared()) roundGlow(context, ix0, iy0, ix1, iy1, color, sharedFade, opacity);
            for (auto const& r : ellipseOutline(ix0 - 1, iy0 - 1, ix1 + 1, iy1 + 1))
                ui::fill(context, static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h),
                         ui::palette::shade, .5f * opacity);
            for (auto const& r : ellipseOutline(ix0, iy0, ix1, iy1))
                ui::fill(context, static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h),
                         line, opacity);
        } else {
            if (mark.shared()) boxGlow(context, x0, y0, w, h, color, sharedFade, opacity);
            ui::frame(context, x0 - 1, y0 - 1, w + 2, h + 2, ui::palette::shade, .5f * opacity);
            ui::frame(context, x0, y0, w, h, line, opacity);
        }
        auto name = mark.visible ? mark.name : mark.name + " " + ui::translated("worldMap.hidden");
        std::optional<int> meters;
        if (spot && spot->dimension == state.dimension)
            meters = static_cast<int>(std::lround(std::hypot((mark.area.x0 + mark.area.x1) / 2.0 - spot->x, (mark.area.z0 + mark.area.z1) / 2.0 - spot->z)));
        names.push_back({mark.key, cx, y0 + h + 2, std::move(name), mark.visible ? ui::palette::text : ui::palette::faint, meters});
        state.markers.push_back({mark.key, x0, y0, x0 + w, y0 + h});
    }
}
// Many names overlap where marks crowd, so by default a name shows only for
// the mark under the pointer, the selected one and the one with a menu open.
// The pointer over the map area, not dragging it.
bool pointerOnMap() {
    auto p = state.pointer;
    return p.y > state.top && p.y < state.view.height - bottomHeight && p.x < state.view.width - state.panelWidth
        && !(state.drag && state.drag->moved);
}
// One that would overlap a name before it is left out (L-457): those that must
// show first, then players nearest first, then the rest. A name that must show
// carries its distance from the player.
void drawNames(MinecraftUIRenderContext& context, std::vector<MarkName> const& names, bool always) {
    auto p = state.pointer;
    auto hovered = pointerOnMap() ? markerAt(p.x, p.y) : std::nullopt;
    struct Shown { std::vector<ui::PlateLine> lines; float cx, y, width; int rank, meters; };
    std::vector<Shown> shown;
    for (auto const& name : names) {
        if (name.text.empty()) continue;
        bool must = name.player ? name.pointed
            : name.key == hovered || (state.panelWidth > 0 && state.selected == name.key)
                || (state.menu && state.menu->kind != MenuKind::Ground && state.menu->mark == name.key);
        if (!must && !name.player && !always) continue;
        Shown s{{{name.text, name.color}}, name.cx, name.y, 0, must ? 0 : name.player ? 1 : 2, name.player ? name.meters.value_or(0) : 0};
        if (must && name.meters) s.lines.push_back({ui::translated("waypoint.meters", *name.meters), ui::palette::dim});
        s.width = std::ceil(ui::plateLabelWidth(context, s.lines, nameScale)); // Whole units: the plate's sides stay sharp.
        shown.push_back(std::move(s));
    }
    std::stable_sort(shown.begin(), shown.end(), [](Shown const& a, Shown const& b) { return std::pair(a.rank, a.meters) < std::pair(b.rank, b.meters); });
    std::vector<NameAsk> asks;
    for (auto const& s : shown)
        asks.push_back({std::round(s.cx - s.width / 2) - ui::plateSide, std::round(s.y) - ui::plateEdge, s.width + 2 * ui::plateSide,
                        s.lines.size() * 10 * nameScale + 2 * ui::plateEdge, s.rank == 0});
    auto kept = keepApart(asks);
    // Those that must show last, over the others.
    for (size_t i = shown.size(); i-- > 0;)
        if (kept[i]) nameLabel(context, shown[i].cx, shown[i].y, shown[i].lines, shown[i].width);
}
void drawMarkers(MinecraftUIRenderContext& context, Settings::Map const& settings) {
    auto& view = state.view;
    state.markers.clear();
    std::vector<MarkName> names;
    drawSlimeChunks(context);
    drawSimulatedChunks(context, settings);
    drawAreas(context, names);
    // A footprint whose provider turned off, or whose entry is gone, takes
    // its selection and menu with it; one only switched off on the map stays
    // selectable from the side panel (L-204).
    state.rows.retain([](MarkKey mark) { return pointLayer(mark.layer) || areaOf(mark); });
    state.selected = state.rows.single();
    if (state.menu && (state.menu->kind == MenuKind::Placement || state.menu->kind == MenuKind::Shape) && !areaOf(state.menu->mark))
        state.menu.reset();
    auto spot = playerSpot();
    // The radar's kinds as on the minimap (L-297); mobs and items only from
    // radarMobsMinScale in, players at any zoom.
    if (settings.radar && onWorldMap(settings.radarShownOn) && spot && spot->dimension == state.dimension) {
        faces::frame();
        RadarSwitches kinds{settings.radarPlayers, settings.radarHostile, settings.radarPassive, settings.radarItems};
        auto dots = collectDots(context.mClient, spot->x, spot->z, 3.0e7, 3.0e7, spot->y, settings.radarInvisible, settings.radarFaces);
        // Riders over their mounts, as on the minimap (placeDots).
        std::stable_sort(dots.begin(), dots.end(), [](Dot const& a, Dot const& b) { return std::pair(a.kind, a.riding) < std::pair(b.kind, b.riding); });
        // The minimap's marks, at the same size (L-458): faces and dots baked at screen pixels.
        double const guiPixels = faces::screenPixelsPerGui(context.mClient);
        int const markPx = markPixels(view.height * guiPixels, settings.radarMarkSize);
        float const faceReach = static_cast<float>((markPx / 2.0 + 1) / guiPixels), dotReach = faceReach * .75f;
        std::vector<faces::Mark> marks;
        for (auto const& dot : dots) {
            bool player = dot.kind == DotKind::Player;
            if (!shown(dot.kind, kinds) || !radarDotShown(player, view.scale())) continue;
            float x = static_cast<float>(view.screenX(dot.x)), y = static_cast<float>(view.screenY(dot.z));
            // Mobs far above or below are fainter, as on the minimap.
            float alpha = dot.distant ? distantAlpha : !player && std::abs(dot.dy) >= 8 ? .5f : 1.f;
            marks.push_back({dot.face, dotColor(dot.kind), x, y, alpha,
                             settings.radarKindOutline && dot.face >= 0 ? dotColor(dot.kind) : faceOutline});
            // Names when the switch is on, else under the pointer as marks' are (L-453).
            float reach = dot.face >= 0 ? faceReach : dotReach;
            bool hovered = pointerOnMap() && std::abs(state.pointer.x - x) <= reach && std::abs(state.pointer.y - y) <= reach;
            if (!dot.name.empty() && (settings.radarNames || hovered))
                names.push_back({{}, x, y + reach + 1, dot.name, dot.distant ? ui::palette::dim : ui::palette::text,
                                 static_cast<int>(std::lround(std::hypot(dot.x - spot->x, dot.z - spot->z))), true, hovered});
        }
        faces::drawMarks(context, marks, markPx);
    }
    if (settings.waypoints && layers().waypoints) {
        auto set = waypoints::current();
        for (size_t i = 0; i < set.waypoints.size(); ++i) {
            auto const& w = set.waypoints[i];
            if (!sideShown(set, w)) continue; // Its list's heading brings the side back.
            auto at = shownPosition(w.x, w.y, w.z, w.dimension, state.dimension, settings.waypointsCrossScale);
            if (!at) continue;
            float x = std::round(static_cast<float>(view.screenX(at->x))), y = std::round(static_cast<float>(view.screenY(at->z)));
            if (x < -20 || y < -20 || x > view.width + 20 || y > view.height + 20) continue;
            // Hidden ones stay faint here so they can be shown again.
            float opacity = w.visible ? 1.f : .35f;
            Rgb const color = rgb(waypointColors[static_cast<size_t>(clampColor(w.color))]);
            bool const chosen = state.panelWidth > 0 && state.rows.contains(waypointKey(w.id));
            if (isShared(w)) drawSharedHalo(context, x, y, w.death ? smallCross : HaloShape::diamond(9), color, opacity);
            if (w.death) {
                // A death's waypoint keeps the cross for its mark (L-328).
                if (chosen) ui::frame(context, x - 5, y - 5, 10, 10, ui::palette::white);
                cross(context, x, y, color, opacity);
            } else {
                if (chosen) drawWaypointDiamond(context, x, y, 13, ui::palette::white);
                drawWaypointDiamond(context, x, y, 9, color, {opacity, w.temporary});
            }
            auto name = w.visible ? w.name : w.name + " " + ui::translated("worldMap.hidden");
            std::optional<int> meters;
            if (spot && spot->dimension == state.dimension)
                meters = static_cast<int>(std::lround(waypointDistance(w, spot->x, spot->y, spot->z, settings.waypointMeasure == 1)));
            names.push_back({waypointKey(w.id), x, y + (isShared(w) ? 8 : 6), std::move(name), w.visible ? ui::palette::text : ui::palette::faint, meters});
            state.markers.push_back({waypointKey(w.id), x, y, x, y});
        }
    }
    drawNames(context, names, settings.worldMapNames);
    if (spot && spot->dimension == state.dimension) {
        // The arrow is drawn into a small texture, uploaded again when it turns.
        constexpr int side = 32;
        float angle = static_cast<float>(northUpArrowAngle(spot->yaw));
        auto& client = context.mClient;
        if (!state.arrowUploaded || !(std::abs(angle - state.arrowAngle) < .01f)) {
            std::vector<std::uint32_t> pixels(side * side, 0);
            drawArrow(pixels, side, side / 2.0, side / 2.0, angle, 22);
            try {
                if (upload(client, slotLocation(slotCount), pixels, side, state.arrowUploaded)) {
                    state.arrowUploaded = true;
                    state.arrowAngle = angle;
                } else state.arrowUploaded = false;
            } catch (...) { state.arrowUploaded = false; }
        }
        float x = static_cast<float>(view.screenX(spot->x)), y = static_cast<float>(view.screenY(spot->z));
        if (state.arrowUploaded && !ui::runtimeImage(context, slotLocation(slotCount), {x - 8, y - 8, 16, 16}))
            state.arrowUploaded = false;
    }
    // FreeCamera: the same arrow shape in green, so its heading stays easy to
    // read without inventing a second marker vocabulary (L-228).
    if (auto camera = freeCameraSpot(); camera && camera->dimension == state.dimension) {
        constexpr int side = 32;
        float x = static_cast<float>(view.screenX(camera->x)), y = static_cast<float>(view.screenY(camera->z));
        if (x >= 0 && x <= view.width - state.panelWidth && y > state.top && y < view.height - bottomHeight) {
            float angle = static_cast<float>(northUpArrowAngle(camera->yaw));
            if (!state.cameraArrowUploaded || !(std::abs(angle - state.cameraArrowAngle) < .01f)) {
                std::vector<std::uint32_t> pixels(side * side, 0);
                drawArrow(pixels, side, side / 2.0, side / 2.0, angle, 22, cameraArrowColor);
                try {
                    if (upload(context.mClient, slotLocation(slotCount + 1), pixels, side, state.cameraArrowUploaded)) {
                        state.cameraArrowUploaded = true;
                        state.cameraArrowAngle = angle;
                    } else state.cameraArrowUploaded = false;
                } catch (...) { state.cameraArrowUploaded = false; }
            }
            if (state.cameraArrowUploaded
                && !ui::runtimeImage(context, slotLocation(slotCount + 1), {x - 8, y - 8, 16, 16}))
                state.cameraArrowUploaded = false;
        }
    }
}

// Footprints as the map draws them, small (L-296): a placement's fill and
// frame with corner dots, a shape's ring.
void footprintIcon(MinecraftUIRenderContext& context, float x, float cy, Rgb color, float alpha, bool shared = false) {
    ui::drawFootprintGlyph(context, x, cy, color, alpha, shared);
}
void shapeIcon(MinecraftUIRenderContext& context, float x, float cy, Rgb color, float alpha) {
    int ix = static_cast<int>(x), iy = static_cast<int>(cy) - 3;
    for (auto const& r : ellipseOutline(ix, iy, ix + 7, iy + 7))
        ui::fill(context, static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h), color, alpha);
}
// A listed placement or shape; a shared one has the black edge and a shorter glow than on the map.
void areaIcon(MinecraftUIRenderContext& context, float x, float cy, AreaMark const& area, float alpha) {
    constexpr std::array<float, 2> fade{.6f, .25f};
    Rgb const color = rgb(area.color);
    if (area.key.layer == MarkLayer::Placement) return footprintIcon(context, x, cy, color, alpha, area.shared());
    if (area.round) {
        int const ix = static_cast<int>(x), iy = static_cast<int>(cy) - 3;
        if (area.shared()) {
            roundGlow(context, ix, iy, ix + 7, iy + 7, color, fade, alpha);
            band(context, ix, iy, ix + 7, iy + 7, 1, ui::palette::shade, ui::opacity::edge * alpha);
        }
        return shapeIcon(context, x, cy, color, alpha);
    }
    if (area.shared()) {
        boxGlow(context, x, cy - 3, 7, 6, color, fade, alpha);
        ui::frame(context, x - 1, cy - 4, 9, 8, ui::palette::shade, ui::opacity::edge * alpha);
    }
    ui::frame(context, x, cy - 3, 7, 6, color, alpha);
}
constexpr std::uint32_t shapeSymbolColor = ui::packed(ui::palette::shapeYellow);
// A layer's symbol in the top bar and the list menu.
// The radar, small: a player's dot and a hostile mob's.
void radarSymbol(MinecraftUIRenderContext& context, float x, float cy, float alpha) {
    ui::fill(context, x, cy - 3, 3, 3, rgb(dotColor(DotKind::Player)), alpha);
    ui::fill(context, x + 4, cy, 3, 3, rgb(dotColor(DotKind::Hostile)), alpha);
}
void simulatedSymbol(MinecraftUIRenderContext& context, float x, float cy, float alpha) {
    ui::fill(context, x, cy - 3, 7, 1, ui::palette::info, alpha);
    ui::fill(context, x, cy + 3, 7, 1, ui::palette::info, alpha);
    ui::fill(context, x, cy - 3, 1, 7, ui::palette::info, alpha);
    ui::fill(context, x + 6, cy - 3, 1, 7, ui::palette::info, alpha);
}
void layerSymbol(MinecraftUIRenderContext& context, int kind, float x, float cy, float alpha) {
    if (kind == 0) drawWaypointDiamond(context, x + 4, cy, 7, rgb(waypointColors[0]), {alpha});
    else if (kind == 3) {
        // Slime chunks: two filled cells on a diagonal, like the map's.
        ui::fill(context, x, cy - 3, 3, 3, rgb(slimeColor), alpha);
        ui::fill(context, x + 4, cy, 3, 3, rgb(slimeColor), alpha);
    } else if (kind == 1) footprintIcon(context, x, cy, rgb(placementColor), alpha);
    else shapeIcon(context, x, cy, rgb(shapeSymbolColor), alpha);
}
// The All list's symbol in the layer menu: three small list rows.
void allLayersSymbol(MinecraftUIRenderContext& context, float x, float cy, float alpha) {
    for (float dy : {-3.f, 0.f, 3.f}) {
        ui::fill(context, x, cy + dy, 1, 1, ui::palette::text, alpha);
        ui::fill(context, x + 2, cy + dy, 5, 1, ui::palette::text, alpha);
    }
}
std::optional<Target> infoRowAt(float x, float y) {
    if (!state.infoPanel) return std::nullopt;
    for (auto const& [r, target] : state.infoRows)
        if (world_layout::contains(r, x, y)) return target;
    return std::nullopt;
}
std::string_view infoName(Target target) {
    switch (target) {
    case Target::InfoShared: return "worldMap.sharedMap";
    case Target::InfoSlime: return "feature.slimeChunks";
    case Target::InfoSimulated: return "feature.simulatedChunks";
    default: return "feature.radar";
    }
}
bool infoOn(Settings::Map const& map, Target target) {
    switch (target) {
    case Target::InfoShared: return map.sharedMap;
    case Target::InfoSlime: return map.worldMapSlime;
    case Target::InfoSimulated: return map.mapSimulated;
    default: return map.radar;
    }
}
// A map with another behind it.
void sharedMapSymbol(MinecraftUIRenderContext& context, float x, float cy, float alpha) {
    ui::fill(context, x + 2, cy - 3, 5, 1, ui::palette::text, alpha);
    ui::fill(context, x + 6, cy - 2, 1, 4, ui::palette::text, alpha);
    ui::fill(context, x, cy - 1, 5, 4, ui::palette::text, alpha);
}
// What sharing does now, for the pointer over its switch.
std::string shareText(sharedMap::Status const& status) {
    if (status.takingBack) return ui::translated("worldMap.shareRemoving");
    if (!status.sharing) {
        auto const reason = information::unusableReason(status.changing);
        return ui::translated(reason.empty() ? "worldMap.shareAskOn" : reason);
    }
    if (status.full) return ui::translated("worldMap.shareFull");
    if (status.regionsLeft) return ui::translated("worldMap.shareSending", status.regionsLeft);
    return ui::translated("worldMap.sharing");
}
std::string infoRowText(Target target) {
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    bool slime = target == Target::InfoSlime;
    auto name = ui::translated(infoName(target));
    if (auto why = infoBlocked(target)) return ui::translated(*why, name);
    bool on = infoOn(map, target);
    auto text = ui::translated("worldMap.layerShown", name, ui::translated(on ? "on" : "off"));
    if (slime && on && !slimeDrawable()) text += "  " + ui::translated("worldMap.slimeZoomIn");
    return text;
}
std::vector<int> otherDimensions();
// The custom dimension last shown in each world's map, kept until the game
// closes (L-445): it keeps its tab when not all of them fit.
int lastCustom() {
    static std::map<std::filesystem::path, int> last;
    auto folder = waypoints::place().mapFolder;
    if (!folder) return -1;
    if (dimensions::custom(state.dimension)) last[*folder] = state.dimension;
    auto found = last.find(*folder);
    return found == last.end() ? -1 : found->second;
}
std::optional<int> otherRowAt(float x, float y) {
    if (!state.otherPanel) return std::nullopt;
    for (auto const& [r, id] : state.otherRows)
        if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h) return id;
    return std::nullopt;
}
void drawBars(MinecraftUIRenderContext& context, glm::vec2 size, size_t pending, bool recording) {
    auto spot = playerSpot();
    float inset = ui::boxTextInset();
    auto widthOf = [&](std::string const& text) { return ui::textWidth(context, text) + 8; };
    // Top bar (docs/demos/worldmap-review.html, B): one row; the Nether layer
    // moves to a second row only on a screen too narrow for it.
    // Custom dimensions follow as tabs while the bar keeps the shape it has
    // without them; the rest go under "+N" (L-445, custom-dimensions-2.html 4).
    constexpr std::array<Target, 3> dims{Target::Overworld, Target::Nether, Target::End};
    std::array<std::string, 3> dimTexts;
    float dimsW = 8;
    for (size_t d = 0; d < 3; ++d) {
        bool here = spot && spot->dimension == static_cast<int>(d);
        dimTexts[d] = (here ? "* " : "") + dimensions::label(static_cast<int>(d), true);
        dimsW += widthOf(dimTexts[d]);
    }
    auto const others = otherDimensions();
    auto customText = [&](int id) { return (spot && spot->dimension == id ? "* " : "") + dimensions::label(id, true); };
    auto moreText = [](size_t more) { return std::format("+{}", more); };
    constexpr float chevronW = 9, moreGap = 2;
    auto centerText = ui::translated("worldMap.center"), waypointsText = ui::translated("worldMap.list");
    float closeW = 13, rightW = widthOf(centerText) + 3 + widthOf(waypointsText) + 3 + closeW + 3;
    auto terrainText = stateText();
    float terrainW = state.dimension == 2 ? 0 : widthOf(terrainText);
    // Layer switches (L-146): the marks' own symbols and names, then the
    // Information button for slime chunks and the radar (L-297).
    constexpr std::array<std::pair<Target, std::string_view>, 3> switches{{
        {Target::LayerWaypoints, "nav.waypoints"}, {Target::LayerSchematics, "nav.schematics"}, {Target::LayerShapes, "nav.shapes"}}};
    auto const markOn = markSwitches();
    std::array<bool, 3> switchOn{markOn.waypoints, markOn.schematics, markOn.shapes};
    auto const blocked = marksBlocked();
    std::array<std::string, 3> switchTexts;
    float namedW = 1;
    for (size_t i = 0; i < 3; ++i) {
        switchTexts[i] = ui::translated(switches[i].second);
        namedW += 12 + widthOf(switchTexts[i]) - 1;
    }
    auto const infoText = ui::translated("worldMap.info");
    float const infoNamedW = 12 + widthOf(infoText) + 7;
    float brandW = ui::textWidth(context, "Lamium") + 6;
    constexpr float iconW = 15, infoIconW = iconW + 7;
    namedW += 3 + infoNamedW;
    float const iconsW = 1 + 3 * (iconW - 1) + 3 + infoIconW;
    // Custom dimension tabs are measured against the widest terrain button any shown
    // dimension can have, so switching dimensions never changes how many fit
    // (custom-dimensions-3.html A).
    int lowest = -64;
    for (int id : others) lowest = std::min(lowest, dimensions::info(id).minY);
    float reserveW = std::max({widthOf(ui::translated("worldMap.surface")),
        widthOf(ui::translated("worldMap.caveState", ui::translated("worldMap.cave"), ui::translated("worldMap.broadShort"), lowest)),
        widthOf(ui::translated("worldMap.caveState", ui::translated("worldMap.cave"), ui::translated("worldMap.layerShort"), lowest))});
    // 2: one row with named switches, 1: one row of symbols, 0: switches on a second row.
    auto shape = [&](float extra) { return world_layout::topBarShape(size.x, brandW, dimsW, extra, reserveW, rightW, namedW, iconsW); };
    auto customW = [&](std::vector<int> const& tabs, size_t more) {
        float w = 0;
        for (int id : tabs) w += widthOf(customText(id));
        return more ? w + moreGap + widthOf(moreText(more)) + chevronW : w;
    };
    int const bare = std::max(0, shape(0));
    auto const last = lastCustom();
    state.otherTabs = dimensions::tabsThatFit(others, {state.dimension, spot ? spot->dimension : -1, last},
        [&](std::vector<int> const& tabs, size_t more) { return shape(customW(tabs, more)) >= bare; });
    size_t const more = others.size() - state.otherTabs.size();
    dimsW += customW(state.otherTabs, more);
    // With custom dimensions offered, the switches' form is measured the same
    // way, so it too stays put across dimensions.
    float const shapeTerrainW = others.empty() ? terrainW : reserveW;
    auto const form = world_layout::topBarForm(size.x, brandW, dimsW, shapeTerrainW, rightW, namedW, iconsW);
    bool const compact = form.compact, oneRow = form.oneRow;
    float const switchesW = form.switchesW;
    world_layout::TopBarInput barInput;
    barInput.screenW = size.x;
    barInput.brandW = brandW;
    for (auto const& text : dimTexts) barInput.tabWidths.push_back(widthOf(text));
    for (int id : state.otherTabs) barInput.tabWidths.push_back(widthOf(customText(id)));
    barInput.more = more != 0;
    barInput.moreWidth = more ? widthOf(moreText(more)) + chevronW : 0;
    barInput.moreGap = moreGap;
    barInput.terrain = state.dimension != 2;
    barInput.terrainWidth = terrainW;
    barInput.closeW = closeW;
    barInput.centerW = widthOf(centerText);
    barInput.waypointsW = widthOf(waypointsText);
    for (size_t i = 0; i < 3; ++i) barInput.switchWidths[i] = compact ? iconW : 12 + widthOf(switchTexts[i]);
    barInput.infoW = compact ? infoIconW : infoNamedW;
    barInput.switchesW = switchesW;
    barInput.compact = compact;
    barInput.oneRow = oneRow;
    barInput.buttonH = buttonHeight;
    barInput.rowH = rowHeight;
    auto const bar = world_layout::topBar(barInput);
    state.top = bar.top;
    ui::fill(context, 0, 0, size.x, state.top, ui::palette::panel, ui::opacity::floating);
    ui::fill(context, 0, state.top - 1, size.x, 1, ui::palette::white, .14f);
    ui::label(context, bar.brandX, bar.brandY + inset, brandW, "Lamium");
    // One of several: tabs, as DESIGN "Controls" has them on a dark panel.
    std::optional<int> overTab;
    for (size_t d = 0; d < 3; ++d) {
        auto const& tab = bar.tabs[d];
        bool over = hovering(tab.x, tab.y, tab.w, tab.h);
        if (over) overTab = static_cast<int>(d);
        ui::drawTab(context, tab.x, tab.y, tab.w, dimTexts[d], state.dimension == static_cast<int>(d), over, d == 0);
        state.hits.push_back(world_layout::hit(tab, dims[d]));
    }
    for (size_t i = 0; i < state.otherTabs.size(); ++i) {
        int id = state.otherTabs[i];
        auto text = customText(id);
        auto const& tab = bar.tabs[3 + i];
        bool over = hovering(tab.x, tab.y, tab.w, tab.h);
        if (over) overTab = id;
        ui::drawTab(context, tab.x, tab.y, tab.w, text, state.dimension == id, over, false);
        state.hits.push_back(world_layout::hit(tab, Target::OtherDimension, id));
    }
    state.otherButton = {};
    if (bar.more) {
        auto const& box = *bar.more;
        auto text = moreText(more);
        bool over = hovering(box.x, box.y, box.w, box.h);
        Rgb color = ui::drawButtonBox(context, box.x, box.y, box.w, box.h, over, state.otherPanel ? ui::ButtonKind::Primary : ui::ButtonKind::Plain);
        ui::label(context, box.x, box.y + inset, box.w - chevronW, text, color, ui::Align::Center);
        ui::chevron(context, box.x + box.w - 9, box.y + 3, true, color);
        state.otherButton = box;
        state.hits.push_back(world_layout::hit(box, Target::OtherDimensions));
    }
    if (bar.terrain) {
        // The one terrain control: its panel opens directly under it.
        auto const& box = *bar.terrain;
        bool over = hovering(box.x, box.y, box.w, box.h);
        ui::drawButton(context, box.x, box.y, box.w, box.h, terrainText, over, state.cavePanel ? ui::ButtonKind::Primary : ui::ButtonKind::Plain);
        state.hits.push_back(world_layout::hit(box, Target::CaveButton));
        state.caveButton = box;
    } else {
        state.caveButton = {};
    }
    {
        auto const& box = bar.close;
        bool over = hovering(box.x, box.y, box.w, box.h);
        Rgb cross = ui::drawButtonBox(context, box.x, box.y, box.w, box.h, over);
        for (int i = 0; i < 5; ++i) {
            ui::fill(context, box.x + 4 + i, 5 + i, 1, 1, cross);
            ui::fill(context, box.x + 8 - i, 5 + i, 1, 1, cross);
        }
        state.hits.push_back(world_layout::hit(box, Target::Close));
    }
    button(context, bar.waypoints.x, bar.waypoints.y, waypointsText, Target::Waypoints, panelOpen(),
           hovering(bar.waypoints.x, bar.waypoints.y, bar.waypoints.w, bar.waypoints.h));
    button(context, bar.center.x, bar.center.y, centerText, Target::Center, false,
           hovering(bar.center.x, bar.center.y, bar.center.w, bar.center.h));
    std::optional<size_t> overSwitch;
    // Neighbours share a border column: switches that are on are drawn last,
    // keeping their accent frames whole. With Map marks off or on the minimap
    // only, they are drawn off and say why when hovered.
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < 3; ++i) {
            bool on = switchOn[i] && blocked == Blocked::No;
            if (on != (pass == 1)) continue;
            auto const& box = bar.switches[i];
            bool over = hovering(box.x, box.y, box.w, box.h);
            if (over) overSwitch = i;
            bool live = blocked == Blocked::No;
            Rgb textColor = ui::drawButtonBox(context, box.x, box.y, box.w, box.h, over, on ? ui::ButtonKind::Primary : ui::ButtonKind::Plain, live);
            float alpha = on ? 1.f : live ? .4f : .2f, iy = box.y + box.h / 2;
            layerSymbol(context, static_cast<int>(i), box.x + 4, iy, alpha);
            if (!compact) ui::label(context, box.x + 12, box.y + inset, box.w - 12, switchTexts[i], textColor, ui::Align::Center);
            state.hits.push_back(world_layout::hit(box, switches[i].first));
        }
    {
        auto const& box = bar.info;
        bool over = hovering(box.x, box.y, box.w, box.h);
        Rgb textColor = ui::drawButtonBox(context, box.x, box.y, box.w, box.h, over,
            state.infoPanel ? ui::ButtonKind::Primary : ui::ButtonKind::Plain);
        layerSymbol(context, 3, box.x + 4, box.y + box.h / 2, 1.f);
        if (!compact) ui::label(context, box.x + 12, box.y + inset, box.w - 19, infoText, textColor, ui::Align::Center);
        ui::chevron(context, box.x + box.w - 8, box.y + 3, true, textColor);
        state.hits.push_back(world_layout::hit(box, Target::InfoButton));
        state.infoButton = box;
    }

    // Bottom bar: the place under the cursor on the left; the scale bar on
    // the right with the hints before it, dropped when they would meet.
    float top = size.y - bottomHeight;
    ui::fill(context, 0, top, size.x, bottomHeight, ui::palette::panel, ui::opacity::floating);
    ui::fill(context, 0, top, size.x, 1, ui::palette::white, .14f);
    float textY = top + 1 + inset;
    auto const sharing = sharedMap::status();
    std::string where;
    if (auto row = infoRowAt(state.pointer.x, state.pointer.y)) {
        where = infoRowText(*row);
    } else if (auto id = overTab ? overTab : otherRowAt(state.pointer.x, state.pointer.y)) {
        // Identifiers only here, where the pointer asks for them.
        auto identifier = dimensions::custom(*id) ? dimensions::info(*id).identifier : std::string(dimensions::vanillaIdentifier(*id));
        where = identifier.empty() ? dimensions::label(*id, true) : dimensions::label(*id, true) + "  " + identifier;
    } else if (state.pointer.y > state.top && state.pointer.y < top) {
        int wx = blockFloor(state.view.worldX(state.pointer.x)), wz = blockFloor(state.view.worldZ(state.pointer.y));
        auto const layer = shownLayer();
        auto column = store::column(layer, wx, wz);
        // Whose it is where one's own record has nothing (L-508).
        std::string whose;
        if (auto const land = column ? std::nullopt : sharedMap::land(layer, wx, wz)) {
            std::pair const region{layer, regionOfBlock(wx, wz)};
            if (state.overRegion != region) {
                state.overRegion = region;
                state.overSince = now();
            }
            auto const own = store::own(layer, wx, wz, now() - state.overSince > .2);
            if (own == store::Own::No) {
                column = land->column;
                whose = land->daysAgo ? ui::translated("worldMap.sharedBy", land->by, ui::daysAgoText(*land->daysAgo)) : land->by;
            }
        }
        where = column ? std::format("X {}  Y {}  Z {}", wx, column->height, wz) : std::format("X {}  Z {}", wx, wz);
        std::string biome;
        if (spot && spot->dimension == state.dimension)
            if (auto* player = state.client ? state.client->getLocalPlayer() : nullptr) {
                auto& region = player->getDimensionBlockSource();
                BlockPos pos{wx, column ? column->height : blockFloor(spot->y), wz};
                if (region.getChunkAt(pos)) biome = information::biomeName(region.getBiome(pos).mHash->getString());
            }
        if (!biome.empty()) where += "  " + biome;
        else if (!column) where += "  " + ui::translated("worldMap.unrecorded");
        if (slimeShown() && slimeCache(blockFloor(wx / 16.0), blockFloor(wz / 16.0))) where += "  " + ui::translated("debugSlimeChunk");
        if (!whose.empty()) where += "  " + whose;
    } else if (overSwitch) {
        auto const& name = switchTexts[*overSwitch];
        where = blocked == Blocked::HeadingOff ? ui::translated("worldMap.blockedHeading", name)
            : blocked == Blocked::MinimapOnly ? ui::translated("worldMap.blockedMinimap", name)
                                              : ui::translated("worldMap.layerShown", name, ui::translated(switchOn[*overSwitch] ? "on" : "off"));
    }
    int blocks = scaleBarBlocks(state.view.scale(), 30);
    auto scaleText = ui::translated("worldMap.blocks", blocks);
    float barW = static_cast<float>(blocks * state.view.scale());
    float textW = ui::textWidth(context, scaleText);
    float barX = size.x - 4 - textW - 4 - barW;
    ui::fill(context, barX, top + 8, barW, 1, ui::palette::white);
    ui::fill(context, barX, top + 5, 1, 4, ui::palette::white);
    ui::fill(context, barX + barW - 1, top + 5, 1, 4, ui::palette::white);
    ui::label(context, size.x - 4 - textW, textY, textW + 2, scaleText, ui::palette::dim);
    // To the map's own settings (L-487).
    auto linkText = ui::translated("band.offSettings");
    auto const link = world_layout::settingsLink(barX - 10, top, ui::textWidth(context, linkText), bottomHeight);
    bool const overLink = hovering(link.hit.x, link.hit.y, link.hit.w, link.hit.h);
    ui::fill(context, link.ruleX, top + 4, 1, bottomHeight - 7, ui::palette::keyEdge);
    ui::label(context, link.textX, textY, link.width, linkText, overLink ? ui::palette::text : ui::palette::accent);
    state.hits.push_back(world_layout::hit(link.hit, Target::Settings));
    // The feature's switch (L-313) is state, not a command, so it sits here
    // and keeps its place: the other texts give way, the place text is cut.
    auto recordText = ui::translated("worldMap.recording");
    float recordTextW = ui::textWidth(context, recordText);
    float recordW = recordTextW + 4 + ui::switchWidth, recordX = link.ruleX - 5 - recordW;
    ui::label(context, recordX, textY, recordTextW + 2, recordText, recording ? ui::palette::dim : ui::palette::warning);
    ui::toggleSwitch(context, recordX + recordTextW + 4, top + 1 + (bottomHeight - 1 - ui::switchHeight) / 2, recording);
    state.hits.push_back(world_layout::hit(world_layout::recordingHit(recordX, top, recordW, bottomHeight), Target::Recording));
    // Sharing it stands beside it, only where the server side takes it (L-508).
    float leftX = recordX;
    if (mapShared(sharing)) {
        auto const text = ui::translated("worldMap.share");
        float const textW = ui::textWidth(context, text), width = textW + 4 + ui::switchWidth;
        leftX = recordX - 10 - width;
        bool const live = sharing.sharing || sharing.changing == information::Support::Works;
        ui::label(context, leftX, textY, textW + 2, text, live ? ui::palette::dim : ui::palette::faint);
        ui::toggleSwitch(context, leftX + textW + 4, top + 1 + (bottomHeight - 1 - ui::switchHeight) / 2, sharing.sharing, 1, live);
        auto const hit = world_layout::recordingHit(leftX, top, width, bottomHeight);
        state.hits.push_back(world_layout::hit(hit, Target::ShareMap));
        if (hovering(hit.x, hit.y, hit.w, hit.h)) where = shareText(sharing);
    }
    float whereW = where.empty() ? 0 : ui::textWidth(context, where);
    ui::label(context, 4, textY, std::clamp(whereW + 2, 1.f, std::max(1.f, leftX - 12)), where, ui::palette::dim);
    float end = leftX - 10, start = 4 + whereW + 10;
    auto hint = ui::translated(state.area ? "worldMap.areaHint" : "worldMap.hint");
    float hintW = ui::textWidthScaled(context, hint, .75f);
    if (end - hintW >= start) {
        ui::labelScaled(context, end - hintW, top + 3, hintW + 2, hint, .75f, ui::palette::faint, ui::Align::Left, false);
        end -= hintW + 10;
    }
    if (pending) {
        auto loading = ui::translated("worldMap.loading", pending);
        float w = ui::textWidth(context, loading);
        if (end - w >= start) ui::label(context, end - w, textY, w + 2, loading, ui::palette::dim);
    }
}

// The Information panel (L-297), opened under its button like the terrain
// panel: slime chunks and the radar, each with its switch, or the reason the
// world map cannot change it here.
// The custom dimensions to offer: those with saved map data and the one the
// player is in, never an empty map (L-445).
std::vector<int> otherDimensions() {
    std::vector<int> ids = store::customDimensions();
    for (int id : sharedMap::customDimensions()) ids.push_back(id);
    if (auto spot = playerSpot(); spot && dimensions::custom(spot->dimension)) ids.push_back(spot->dimension);
    if (dimensions::custom(state.dimension)) ids.push_back(state.dimension);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}
void drawOtherPanel(MinecraftUIRenderContext& context, glm::vec2 size) {
    state.otherRows.clear();
    if (!state.otherPanel || state.otherButton.w <= 0) return;
    std::vector<int> ids;
    for (int id : otherDimensions())
        if (std::find(state.otherTabs.begin(), state.otherTabs.end(), id) == state.otherTabs.end()) ids.push_back(id);
    if (ids.empty()) { state.otherPanel = false; return; }
    constexpr float rowH = 14;
    auto spot = playerSpot();
    std::vector<std::string> names;
    float nameW = 0;
    for (int id : ids) {
        names.push_back((spot && spot->dimension == id ? "* " : "") + dimensions::label(id, true));
        nameW = std::max(nameW, ui::textWidth(context, names.back()));
    }
    auto heading = ui::translated("worldMap.customDimensions");
    float w = std::min(std::max({110.f, ui::textWidth(context, heading) + 10, nameW + 14}), size.x - 6);
    float h = 14 + rowH * static_cast<float>(ids.size()) + 1; // rows meet the frame, as in the menus
    Rect const panel = world_layout::popupPanel(state.otherButton, size.x, size.y, state.panelWidth, state.top, bottomHeight, w, h, false);
    float left = panel.x, top = panel.y;
    ui::fill(context, left, top, w, h, ui::palette::panel, ui::opacity::floating);
    ui::frame(context, left, top, w, h, ui::palette::keyEdge);
    state.hits.push_back(world_layout::hit(panel, Target::OtherPanel));
    float inset = ui::boxTextInset();
    ui::label(context, left + 5, top + 4, w - 10, heading, ui::palette::faint);
    for (size_t i = 0; i < ids.size(); ++i) {
        Rect const row = world_layout::panelRow(panel, 14, rowH, i, 1);
        bool chosen = ids[i] == state.dimension, over = hovering(row.x, row.y, row.w, row.h);
        ui::rowBackground(context, row.x, row.y, row.w, row.h, chosen, over);
        ui::label(context, row.x + 5, row.y + 2 + inset, row.w - 10, names[i], chosen ? ui::palette::text : ui::palette::dim);
        state.hits.push_back(world_layout::hit(row, Target::OtherDimension, ids[i]));
        state.otherRows.push_back({row, ids[i]});
    }
}
void drawInfoPanel(MinecraftUIRenderContext& context, glm::vec2 size) {
    state.infoRows.clear();
    if (!state.infoPanel) return;
    constexpr float rowH = 16;
    std::vector<Target> rows{Target::InfoSlime, Target::InfoRadar, Target::InfoSimulated};
    if (mapShared(sharedMap::status())) rows.insert(rows.begin(), Target::InfoShared);
    auto const published = Runtime::instance().snapshot();
    auto const& map = published->map;
    struct RowInfo {
        Target target;
        std::string label;
        std::optional<std::string_view> why;
        std::string hint;
        float rightW = 0;
    };
    std::vector<RowInfo> items(rows.size());
    float w = 160.f;
    for (size_t i = 0; i < rows.size(); ++i) {
        auto target = rows[i];
        bool slime = target == Target::InfoSlime;
        bool sim = target == Target::InfoSimulated;
        auto& item = items[i];
        item.target = target;
        item.label = ui::translated(infoName(target));
        item.why = infoBlocked(target);
        if (item.why) {
            auto hintKey = !onWorldMap(slime ? map.slimeShownOn : sim ? map.simulatedShownOn : map.radarShownOn)
                ? "worldMap.minimapOnly"
                : sim ? "worldMap.rangeUnknown" : "worldMap.overworldOnly";
            item.hint = ui::translated(hintKey);
            item.rightW = ui::textWidth(context, item.hint);
        } else {
            item.rightW = ui::switchWidth;
        }
        // Left pad (5) + icon and gap (12) + label + gap (10) + right control/hint + right pad (5).
        w = std::max(w, 5.f + 12.f + ui::textWidth(context, item.label) + 10.f + item.rightW + 5.f);
    }
    w = std::min(w, std::max(120.f, size.x - 6.f));
    float h = rows.size() * rowH + 2; // rows meet the frame, as in the menus
    Rect const panel = world_layout::popupPanel(state.infoButton, size.x, size.y, state.panelWidth, state.top, bottomHeight, w, h, false);
    float left = panel.x, top = panel.y;
    ui::fill(context, left, top, w, h, ui::palette::panel, ui::opacity::floating);
    ui::frame(context, left, top, w, h, ui::palette::keyEdge);
    state.hits.push_back(world_layout::hit(panel, Target::InfoPanel));
    float inset = ui::boxTextInset();
    for (size_t i = 0; i < items.size(); ++i) {
        auto const& item = items[i];
        bool slime = item.target == Target::InfoSlime;
        bool sim = item.target == Target::InfoSimulated;
        Rect const rowRect = world_layout::panelRow(panel, 1, rowH, i);
        float y = rowRect.y, x = left + 5, cy = y + rowH / 2;
        if (!item.why && hovering(left + 1, y, w - 2, rowH)) ui::fill(context, left + 1, y, w - 2, rowH, ui::palette::white, .07f);
        float alpha = item.why ? .35f : 1.f;
        if (item.target == Target::InfoShared) sharedMapSymbol(context, x, cy, alpha);
        else if (slime) layerSymbol(context, 3, x, cy, alpha);
        else if (sim) simulatedSymbol(context, x, cy, alpha);
        else radarSymbol(context, x, cy, alpha);
        float const labelW = std::max(0.f, w - 5.f - 12.f - 8.f - item.rightW - 5.f);
        ui::label(context, x + 12, y + 3 + inset, labelW, item.label, item.why ? ui::palette::faint : ui::palette::text);
        if (item.why) {
            ui::label(context, left + w - 5 - item.rightW, y + 3 + inset, item.rightW + 2, item.hint, ui::palette::faint);
        } else {
            ui::toggleSwitch(context, left + w - 5 - ui::switchWidth, cy - ui::switchHeight / 2, infoOn(map, item.target));
        }
        state.hits.push_back(world_layout::hit(rowRect, item.target));
        state.infoRows.push_back({rowRect, item.target});
    }
}
// What turning Share on or off asks (docs/demos/map-sharing.html).
void drawAsk(MinecraftUIRenderContext& context, glm::vec2 size) {
    if (state.ask == State::Ask::None) return;
    if (!mapShared(sharedMap::status())) { state.ask = State::Ask::None; return; }
    bool const start = state.ask == State::Ask::Start;
    std::array const lines{ui::translated(start ? "worldMap.shareAskOn" : "worldMap.shareAskOff"),
                           ui::translated(start ? "worldMap.shareAskOnNote" : "worldMap.shareAskOffNote")};
    std::vector<std::string> buttons;
    if (start) buttons = {ui::translated("worldMap.shareStart"), ui::translated("worldMap.shareCancel")};
    else buttons = {ui::translated("worldMap.shareKeep"), ui::translated("worldMap.shareRemove"), ui::translated("worldMap.shareGoOn")};
    auto const before = ui::translated("worldMap.shareBefore");
    // The measured width falls short of the drawn text (seen 2026-12-09).
    std::vector<float> lineW, buttonW;
    for (auto const& line : lines) lineW.push_back(ui::textWidth(context, line) + 3);
    for (auto const& text : buttons) buttonW.push_back(ui::textWidth(context, text) + 10);
    auto const l = world_layout::askBox(3, size.x - state.panelWidth - 4, size.y - bottomHeight - 3, lineW,
        start ? std::optional(ui::textWidth(context, before) + 3 + 8 + ui::switchWidth) : std::nullopt, buttonW);
    float const inset = ui::boxTextInset();
    ui::fill(context, l.box.x, l.box.y, l.box.w, l.box.h, ui::palette::panel, ui::opacity::floating);
    ui::frame(context, l.box.x, l.box.y, l.box.w, l.box.h, ui::palette::keyEdge);
    state.hits.push_back(world_layout::hit(l.box, Target::AskBox));
    for (size_t i = 0; i < lines.size(); ++i)
        ui::label(context, l.textX, l.textY + static_cast<float>(i) * world_layout::askLine + inset, lineW[i], lines[i], i ? ui::palette::dim : ui::palette::text);
    if (l.check) {
        auto const& row = *l.check;
        ui::label(context, row.x, row.y + 2 + inset, row.w - ui::switchWidth - 4, before);
        ui::toggleSwitch(context, row.x + row.w - ui::switchWidth, row.y + (row.h - ui::switchHeight) / 2, state.shareBefore);
        state.hits.push_back(world_layout::hit(row, Target::AskBefore));
    }
    for (size_t i = 0; i < l.buttons.size(); ++i) {
        auto const& b = l.buttons[i];
        bool const over = hovering(b.x, b.y, b.w, b.h);
        // The box is the question already: no second press.
        if (!start && i == 1) ui::drawDangerButton(context, b.x, b.y, b.w, b.h, buttons[i], over, true);
        else ui::drawButton(context, b.x, b.y, b.w, b.h, buttons[i], over, start && i == 0 ? ui::ButtonKind::Primary : ui::ButtonKind::Plain);
        state.hits.push_back(world_layout::hit(b, Target::AskButton, static_cast<int>(i)));
    }
}
void drawCavePanel(MinecraftUIRenderContext& context, glm::vec2 size) {
    if (!state.cavePanel || state.dimension == 2) return;
    constexpr float w = 212;
    bool const camera = cameraAvailable();
    float h = state.cave ? 96 : 52;
    Rect const panel = world_layout::popupPanel(state.caveButton, size.x, size.y, state.panelWidth, state.top, bottomHeight, w, h, true);
    bool const matchEnabled = state.cave && canMatchHeight() && !state.following;
    auto const layout = world_layout::cavePanel(panel, state.cave, state.dimension == 1, state.editingHeight, matchEnabled,
        ui::switchWidth, ui::switchHeight, 14, 76, 13);
    float left = panel.x, top = panel.y;
    ui::fill(context, left, top, w, h, ui::palette::panel, ui::opacity::floating);
    ui::frame(context, left, top, w, h, ui::palette::keyEdge);
    // The panel background swallows clicks between its rows.
    state.hits.push_back(world_layout::hit(panel, Target::CavePanel));
    float x = layout.x, y = layout.titleY;
    ui::label(context, x, y, w - 10, ui::translated("worldMap.cavePanel"), ui::palette::faint);
    if (state.cave) {
        auto reference = ui::translated("worldMap.reference",
            ui::translated(camera && state.cameraReference ? "worldMap.referenceCamera" : "worldMap.referenceBody"));
        ui::label(context, x, y, w - 10, reference, ui::palette::faint, ui::Align::Right);
    }
    y = layout.caveRowY;
    auto labelAt = [&](float rowY, std::string const& text) {
        ui::label(context, x, rowY + 2, 52, text, ui::palette::dim);
    };
    labelAt(y, ui::translated("worldMap.cave"));
    if (state.dimension == 1) {
        ui::label(context, x + 54, y + 2, w - 64, ui::translated("worldMap.alwaysCave"), ui::palette::faint);
    } else if (layout.caveToggle) {
        auto const& box = *layout.caveToggle;
        ui::toggleSwitch(context, box.x, box.y, state.cave);
        state.hits.push_back(world_layout::hit(box, Target::CaveToggle));
        ui::label(context, x + 76, y + 2, w - 86,
                  ui::translated(state.cave ? "worldMap.caveOn" : "worldMap.surfaceOn"), ui::palette::faint);
    }
    if (state.cave) {
        y = layout.broadRowY;
        labelAt(y, ui::translated("worldMap.broadToggle"));
        if (layout.broadToggle) {
            auto const& box = *layout.broadToggle;
            ui::toggleSwitch(context, box.x, box.y, state.broad);
            state.hits.push_back(world_layout::hit(box, Target::BroadToggle));
        }
        ui::label(context, x + 76, y + 2, w - 86,
                  ui::translated(state.broad ? "worldMap.broadOn" : "worldMap.layerOn"), ui::palette::faint);
        ui::fill(context, x, layout.dividerY, w - 10, 1, ui::palette::white, .14f);
        y = layout.heightRowY;
        labelAt(y, ui::translated("worldMap.height"));
        // One stepper: the ends step, a click on the value types it.
        constexpr float cell = 14, sw = 76, sh = 13;
        float bx = layout.heightX, fy = layout.heightY;
        int hot = hovering(layout.height.down.x, layout.height.down.y, layout.height.down.w, layout.height.down.h) ? -1
            : hovering(layout.height.up.x, layout.height.up.y, layout.height.up.w, layout.height.up.h) ? 1 : 0;
        ui::drawStepper(context, bx, fy, sw, sh, true, std::to_string(state.height),
            {.editing = state.editingHeight ? &state.heightInput : nullptr, .hot = hot, .cell = cell});
        state.hits.push_back(world_layout::hit(layout.height.down, Target::HeightDown));
        state.hits.push_back(world_layout::hit(layout.height.up, Target::HeightUp));
        if (state.editingHeight) state.namePosition = {bx + cell + 3, fy + 2};
        else state.hits.push_back(world_layout::hit(layout.height.field, Target::HeightField));
        auto tracking = ui::translated(state.following
                ? (state.cameraReference && camera ? "worldMap.cameraY" : "worldMap.followingY")
                : "worldMap.fixedY", state.height);
        ui::label(context, x + 132, y + 2, w - 142, tracking, ui::palette::faint, ui::Align::Right);
        y = layout.matchY;
        bool over = matchEnabled && layout.matchHeight && hovering(layout.matchHeight->x, layout.matchHeight->y, layout.matchHeight->w, layout.matchHeight->h);
        bool const cameraMatch = state.cameraReference && camera;
        auto text = !canMatchHeight() ? ui::translated("worldMap.matchUnavailable")
            : state.following ? (cameraMatch ? ui::translated("worldMap.matchingCameraHeight", state.height)
                                             : ui::translated("worldMap.matchingHeight", state.height))
                              : (cameraMatch ? ui::translated("worldMap.matchCameraHeight")
                                             : ui::translated("worldMap.matchHeight"));
        ui::drawButton(context, x, y, w - 10, 15, text, over, ui::ButtonKind::Primary, matchEnabled);
        if (layout.matchHeight) state.hits.push_back(world_layout::hit(*layout.matchHeight, Target::MatchHeight));
    } else {
        ui::label(context, x, layout.broadRowY + 2, w - 10, ui::translated("worldMap.caveOffHint"), ui::palette::faint);
    }
}

void drawPanel(MinecraftUIRenderContext& context, glm::vec2 size) {
    if (!panelOpen()) { state.panelWidth = 0; dropList(); return; }
    auto set = waypoints::current();
    auto spot = playerSpot();
    bool const horizontal = Runtime::instance().snapshot()->map.waypointMeasure == 1; // L-350
    Rect const panel = world_layout::sidePanel(size.x, state.top, size.y - bottomHeight);
    float w = panel.w, x0 = panel.x, top = panel.y, bottom = size.y - bottomHeight;
    state.panelWidth = w;
    ui::fill(context, x0, top, w, bottom - top, ui::palette::panel, ui::opacity::floating);
    ui::fill(context, x0, top, 1, bottom - top, ui::palette::white, .14f);
    state.hits.push_back(world_layout::hit(panel, Target::Panel));
    constexpr float pad = 4, rowH = 11;
    float inset = ui::boxTextInset(), inner = w - 2 * pad, x = x0 + pad, y = top + 2;

    // Rows: this dimension's waypoints, nearest first.
    std::vector<int> entries; // into the set
    for (size_t i = 0; i < set.waypoints.size(); ++i)
        if (set.waypoints[i].dimension == state.dimension) entries.push_back(static_cast<int>(i));
    auto distance = [&](int i) {
        auto const& p = set.waypoints[static_cast<size_t>(i)];
        return spot && spot->dimension == state.dimension ? waypointDistance(p, spot->x, spot->y, spot->z, horizontal) : 0.0;
    };
    std::stable_sort(entries.begin(), entries.end(), [&](int a, int b) { return distance(a) < distance(b); });
    if (auto const copied = schematic::session::takeCopied(); copied && areaOf(placementKey(*copied))) {
        selectPlacement(placementKey(*copied));
        select(placementKey(*copied), false);
    }
    // One that moved to the server stays selected there.
    if (auto const alone = state.rows.single()) {
        std::optional<MarkKey> moved;
        if (alone->layer == MarkLayer::Waypoint && !waypointOf(set, *alone)) {
            if (auto const id = waypoints::movedTo(alone->id); id && waypointOf(set, waypointKey(*id))) moved = waypointKey(*id);
        } else if (alone->layer == MarkLayer::Shape && !areaOf(*alone)) {
            if (auto const id = overlay::shapes::movedTo(alone->id); id && areaOf(shapeKey(*id))) moved = shapeKey(*id);
        } else if (alone->layer == MarkLayer::Placement && !areaOf(*alone)) {
            if (auto const id = schematic::session::movedTo(alone->id); id && areaOf(placementKey(*id))) moved = placementKey(*id);
        }
        if (moved) {
            state.rows.only(*moved);
            unfold(*moved);
            state.listToSelection = true;
        }
    }
    state.rows.retain([&](MarkKey mark) { return !pointLayer(mark.layer) || waypointOf(set, mark); });
    state.selected = state.rows.single();
    // This dimension's placements and shapes (L-204), nearest first.
    int const kind = shownList();
    bool const all = kind == allKinds;
    auto areaDistance = [&](AreaMark const& area) {
        return spot && spot->dimension == state.dimension
            ? std::hypot((area.area.x0 + area.area.x1) / 2.0 - spot->x, (area.area.z0 + area.area.z1) / 2.0 - spot->z) : 0.0;
    };
    // Each group's rows, nearest first: a kind's, then its two sides' in the same order.
    struct Listed { MarkKey key; int waypoint = -1; AreaMark const* area = nullptr; };
    std::array<std::vector<Listed>, world_layout::listGroups> groupRows;
    for (int i : entries) groupRows[0].push_back({waypointKey(set.waypoints[static_cast<size_t>(i)].id), i});
    for (auto const& area : state.allAreas) groupRows[static_cast<size_t>(listKind(area.key.layer))].push_back({area.key, -1, &area});
    for (size_t k : {size_t{1}, size_t{2}})
        std::stable_sort(groupRows[k].begin(), groupRows[k].end(),
                         [&](Listed const& a, Listed const& b) { return areaDistance(*a.area) < areaDistance(*b.area); });
    for (int k = 0; k < 3; ++k)
        for (auto const& row : groupRows[static_cast<size_t>(k)])
            groupRows[static_cast<size_t>(world_layout::sideGroup(k, isShared(row.key)))].push_back(row);
    for (size_t g = 0; g < groupRows.size(); ++g) state.kindCounts[g] = static_cast<int>(groupRows[g].size());
    // The lines: one kind's rows, under the headings of its two sides where it
    // is shared, or with "All" the three kinds under theirs (L-489, L-507).
    auto const shapeSides = overlay::shapes::sides();
    auto const placementSides = schematic::session::sides();
    bool const split = kind == 0 ? set.split : kind == 1 ? placementSides.split : kind == 2 && shapeSides.split;
    auto const lines = world_layout::listLines(state.kindCounts, kind, state.folded, split);
    bool const headed = all || split;
    auto rowOf = [&](int group, int row) -> Listed const& { return groupRows[static_cast<size_t>(group)][static_cast<size_t>(row)]; };
    state.listOrder.clear();
    state.allOrder.clear();
    for (auto const& line : lines) if (!line.heading) state.listOrder.push_back(rowOf(line.kind, line.row).key);
    for (int group : world_layout::shownGroups(kind, split))
        for (auto const& row : groupRows[static_cast<size_t>(group)]) state.allOrder.push_back(row.key);
    // Several rows stay those of the listed kinds (another layer or dimension drops them; a fold keeps them).
    // A Delete armed for the rows dropped this way is disarmed.
    if (state.rows.several()) {
        auto const before = state.rows.keys.size();
        state.rows.retain([](MarkKey mark) { return std::ranges::find(state.allOrder, mark) != state.allOrder.end(); });
        state.selected = state.rows.single();
        if (state.rows.keys.size() != before) {
            state.bulk.disarm();
            state.deleteArmed = false;
        }
    }

    // The header names the listed layer, or All, and opens the menu of layers.
    constexpr std::array<std::string_view, 3> kindNames{"nav.waypoints", "nav.schematics", "nav.shapes"};
    auto title = ui::translated(all ? std::string_view{"nav.all"} : kindNames[static_cast<size_t>(kind)]);
    auto count = std::to_string(all ? state.kindCounts[0] + state.kindCounts[1] + state.kindCounts[2]
                                    : state.kindCounts[static_cast<size_t>(kind)]);
    float headW = std::min(ui::textWidth(context, title) + 4 + ui::textWidth(context, count) + 14, inner - 30);
    bool headOver = hovering(x - 2, y, headW, buttonHeight);
    Rgb headColor = ui::drawButtonBox(context, x - 2, y, headW, buttonHeight, headOver,
        state.kindMenu ? ui::ButtonKind::Primary : ui::ButtonKind::Plain);
    ui::label(context, x, y + inset, headW - 12, title, headColor);
    float countX = x + ui::textWidth(context, title) + 4;
    if (countX < x - 2 + headW - 12) ui::label(context, countX, y + inset, x - 2 + headW - 12 - countX, count, ui::palette::faint);
    for (int i = 0; i < 3; ++i) // A small triangle pointing down.
        ui::fill(context, x - 2 + headW - 9 + i, y + 4 + i, 5 - 2 * i, 1, headColor);
    state.hits.push_back(world_layout::hit({x - 2, y, headW, buttonHeight}, Target::PanelKind));
    state.kindX = x - 2; state.kindY = y + buttonHeight; state.kindW = inner + 4;
    float bx = x0 + w - pad - 11;
    button(context, bx, y, ">", Target::PanelClose, false, hovering(bx, y, 11, buttonHeight));
    bx -= 3 + ui::textWidth(context, "+") + 8;
    if (kind == 0 || all) button(context, bx, y, "+", Target::PanelAdd, true, false); // adds a waypoint, in All too (L-489)
    y += buttonHeight + 3;
    ui::fill(context, x0 + 1, y, w - 1, 1, ui::palette::white, .14f);
    y += 1;
    constexpr std::array<MarkLayer, 3> kindLayers{MarkLayer::Waypoint, MarkLayer::Placement, MarkLayer::Shape};
    auto kindHidden = [&](int k) { return !layerShown(layers(), kindLayers[static_cast<size_t>(world_layout::groupKind(k))]); };
    // A layer switched off on the map keeps its list, where it is found; in
    // All, when a kind with rows is off (its heading is faint).
    bool hiddenLine = all ? std::ranges::any_of(std::array{0, 1, 2}, [&](int k) { return state.kindCounts[static_cast<size_t>(k)] > 0 && kindHidden(k); })
                          : kindHidden(kind);
    if (hiddenLine) {
        // Its own line, clear of the first row's highlight.
        ui::labelScaled(context, x, y + 3, inner, ui::translated("worldMap.hiddenOnMap"), .75f, ui::palette::faint);
        y += 13;
    }

    // The list's height is fixed: the panel minus the tallest details, a
    // waypoint's, so no row moves when the selection changes (L-489).
    constexpr float headingGap = 3;
    float const room = world_layout::listRoom(y, bottom, world_layout::waypointDetailsHeight, rowH);
    int const lineCount = static_cast<int>(lines.size());
    // After a selection on the map, its first row in list order comes into view (L-491).
    if (std::exchange(state.listToSelection, false)) {
        int at = 0;
        for (auto const& line : lines) {
            if (!line.heading && state.rows.contains(rowOf(line.kind, line.row).key)) {
                state.listFirst = world_layout::revealLine(lines, at, state.listFirst, room, rowH, headingGap);
                break;
            }
            ++at;
        }
    }
    auto window = world_layout::listWindow(lines, state.listFirst, room, rowH, headingGap);
    state.listFirst = window.first;
    state.listTop = y;
    state.listBottom = y + room;
    state.listRows = lineCount;
    state.listVisible = lineCount - window.lastFirst;
    state.listBarX = x0 + w - 3;
    ui::scroll_drag::follow(static_cast<float>(state.pointer.y));
    window = world_layout::listWindow(lines, state.listFirst, room, rowH, headingGap);
    state.listFirst = window.first;
    state.listStep = world_layout::wheelStep(window);
    bool const scrolls = window.lastFirst > 0;
    if (scrolls) {
        auto bar = listBar();
        ui::drawScrollbar(context, bar.x, bar.top, bar.track, bar.thumbTop(), bar.thumb,
            ui::scroll_drag::holding(&state.listFirst) || onListBar(static_cast<float>(state.pointer.x), static_cast<float>(state.pointer.y)));
    }
    // Rows and their switches end short of the bar while it shows.
    float const gutter = scrolls ? ui::rowBarGutter : 0, rowW = w - gutter;
    auto overRow = [&](float ry) {
        return hovering(x0, ry, rowW, rowH) && !onListBar(static_cast<float>(state.pointer.x), static_cast<float>(state.pointer.y));
    };
    if (lines.empty()) {
        constexpr std::array<std::string_view, 3> emptyTexts{"worldMap.noWaypoints", "worldMap.noPlacements", "worldMap.noShapes"};
        ui::label(context, x, y + 2, inner, ui::translated(all ? emptyTexts[0] : emptyTexts[static_cast<size_t>(kind)]), ui::palette::faint);
    }
    // A heading (L-489): the fold chevron and the kind's name and count, as
    // the settings screen's opening rows. A kind hidden on the map is faint.
    auto drawHeading = [&](int k, float ry) {
        bool const side = world_layout::isSide(k), shared = world_layout::sharedSide(k);
        auto name = ui::translated(!side ? kindNames[static_cast<size_t>(k)] : shared ? "waypoint.sideShared" : "waypoint.sideMine");
        auto number = std::to_string(state.kindCounts[static_cast<size_t>(k)]);
        float const numberW = ui::textWidth(context, number);
        auto const parts = world_layout::heading(x, rowW - 2 * pad - (side ? ui::switchWidth + 4 : 0), ui::textWidth(context, name), numberW);
        int const of = world_layout::groupKind(k);
        bool const sideOn = !side || (of == 1 ? (shared ? placementSides.sharedShown : placementSides.mineShown)
            : of == 2 ? (shared ? shapeSides.sharedShown : shapeSides.mineShown) : (shared ? set.sharedShown : set.mineShown));
        bool const hidden = kindHidden(k) || !sideOn;
        if (overRow(ry)) ui::fill(context, x0 + 1, ry, rowW - 1, rowH, ui::palette::white, .05f);
        ui::chevron(context, parts.chevronX, ry + 3, !state.folded[static_cast<size_t>(k)], hidden ? ui::palette::faint : ui::palette::dim);
        ui::label(context, parts.titleX, ry + inset, parts.titleW, name, hidden ? ui::palette::faint : ui::palette::text);
        ui::label(context, parts.countX, ry + inset, numberW + 2, number, ui::palette::faint);
        state.hits.push_back(world_layout::hit({x0, ry, rowW, rowH}, Target::Heading, k));
        if (!side) return;
        float const switchX = x0 + rowW - pad - ui::switchWidth;
        ui::toggleSwitch(context, switchX, ry + 1, sideOn);
        state.hits.push_back(world_layout::hit(world_layout::switchHit(switchX, ry, rowH, ui::switchWidth), Target::HeadingSwitch, k));
    };
    float const rowIndent = headed ? world_layout::allRowIndent : 0.f;
    float const nameStep = std::ranges::any_of(state.listOrder, [](MarkKey mark) { return isShared(mark); }) ? 13.f : 11.f; // A shared mark is wider.
    auto drawAreaRow = [&](AreaMark const& area, float ry) {
        bool selected = state.rows.contains(area.key), over = overRow(ry);
        ui::rowBackground(context, x0 + 1, ry, rowW - 1, rowH, selected, over); // the shared list row (maintainer 2026-11-26)
        state.hits.push_back(world_layout::hit({x0, ry, rowW, rowH}, Target::Row, -2, area.key));
        float const rowX = x + rowIndent;
        bool const bright = area.visible && area.sideShown;
        areaIcon(context, rowX + 1, ry + rowH / 2, area, bright ? 1.f : .4f);
        float switchX = x0 + rowW - pad - ui::switchWidth;
        std::string far;
        if (spot && spot->dimension == state.dimension)
            far = ui::translated("waypoint.meters", static_cast<int>(std::lround(areaDistance(area))));
        float farW = far.empty() ? 0 : ui::textWidthScaled(context, far, .75f);
        ui::label(context, rowX + nameStep, ry + inset, switchX - farW - 4 - rowX - nameStep, area.name, bright ? ui::palette::text : ui::palette::faint);
        if (!far.empty()) ui::labelScaled(context, switchX - 3 - farW, ry + 3, farW + 2, far, .75f, ui::palette::dim);
        ui::toggleSwitch(context, switchX, ry + 1, area.visible);
        state.hits.push_back(world_layout::hit(world_layout::switchHit(switchX, ry, rowH, ui::switchWidth), Target::RowVisible, -2, area.key));
    };
    auto drawWaypointRow = [&](int index, float ry) {
        auto mark = waypointKey(set.waypoints[static_cast<size_t>(index)].id);
        bool selected = state.rows.contains(mark), over = overRow(ry);
        ui::rowBackground(context, x0 + 1, ry, rowW - 1, rowH, selected, over); // the shared list row (maintainer 2026-11-26)
        state.hits.push_back(world_layout::hit({x0, ry, rowW, rowH}, Target::Row, index, mark));
        float const rowX = x + rowIndent;
        auto const& p = set.waypoints[static_cast<size_t>(index)];
        bool const bright = p.visible && sideShown(set, p);
        waypointGlyph(context, rowX + 4, ry + rowH / 2, p, bright ? 1.f : .4f);
        float switchX = x0 + rowW - pad - ui::switchWidth;
        std::string far;
        if (spot && spot->dimension == state.dimension) far = ui::translated("waypoint.meters", static_cast<int>(std::lround(distance(index))));
        float farW = far.empty() ? 0 : ui::textWidthScaled(context, far, .75f);
        ui::label(context, rowX + nameStep, ry + inset, switchX - farW - 4 - rowX - nameStep, p.name, bright ? ui::palette::text : ui::palette::faint);
        if (!far.empty()) ui::labelScaled(context, switchX - 3 - farW, ry + 3, farW + 2, far, .75f, ui::palette::dim);
        ui::toggleSwitch(context, switchX, ry + 1, p.visible);
        state.hits.push_back(world_layout::hit(world_layout::switchHit(switchX, ry, rowH, ui::switchWidth), Target::RowVisible, index, mark));
    };
    if (window.pinned >= 0) drawHeading(window.pinned, y); // the kind at the top keeps its heading while scrolled
    for (size_t i = 0; i < window.lines.size(); ++i) {
        auto const& line = lines[static_cast<size_t>(window.lines[i])];
        float const ry = y + window.tops[i];
        if (line.heading) drawHeading(line.kind, ry);
        else if (auto const& row = rowOf(line.kind, line.row); row.area) drawAreaRow(*row.area, ry);
        else drawWaypointRow(row.waypoint, ry);
    }
    y = state.listBottom + 2;
    ui::fill(context, x0 + 1, y, w - 1, 1, ui::palette::white, .14f);
    y += 4;
    if (state.rows.several()) {
        // Where one row's details go: how many, how many shown, the names as
        // space allows, then Show, Hide and Delete on the panel's last row.
        auto const actions = ui::bulkActions(ui::SelectionList::MapPanel);
        auto const count = state.rows.keys.size();
        float plainW = std::max(ui::textWidth(context, ui::translated("list.showSelected")),
                                ui::textWidth(context, ui::translated("list.hideSelected"))) + 8;
        bool const shared = state.rows.any([](MarkKey mark) { return isShared(mark); });
        float deleteW = ui::armedWidth(context, ui::bulkDeleteLabel(count, false, shared), ui::bulkDeleteLabel(count, true, shared), 8);
        auto const pane = ui::compactSelectionPane(x, inner, y + inset - 3, bottom, buttonHeight, static_cast<int>(count), actions,
                                                   plainW, deleteW);
        std::vector<ui::SelectedName> names;
        std::vector<MarkKey> marks;
        size_t shown = 0;
        for (auto const& mark : state.rows.inOrder(state.allOrder)) {
            bool visible = false;
            std::string name, far;
            if (auto const* p = waypointOf(set, mark)) {
                visible = p->visible;
                name = p->name;
                if (int index = indexOfId(set.waypoints, mark.id); index >= 0 && spot && spot->dimension == state.dimension)
                    far = ui::translated("waypoint.meters", static_cast<int>(std::lround(distance(index))));
            } else if (auto const* area = areaOf(mark)) {
                visible = area->visible;
                name = area->name;
                if (spot && spot->dimension == state.dimension)
                    far = ui::translated("waypoint.meters", static_cast<int>(std::lround(areaDistance(*area))));
            } else continue;
            if (visible) ++shown;
            if (names.size() >= static_cast<size_t>(pane.fit.names)) continue;
            names.push_back({name, !visible, far});
            marks.push_back(mark);
        }
        ui::drawSelectionPane(context, pane, count, names, [&](size_t i, float gx, float gy) {
            auto mark = marks[i];
            if (auto const* p = waypointOf(set, mark)) {
                waypointGlyph(context, gx, gy, *p, p->visible ? 1.f : .4f);
            } else if (auto const* area = areaOf(mark)) {
                areaIcon(context, gx - 3, gy, *area, area->visible ? 1.f : .4f);
            }
        }, actions, state.bulk, static_cast<float>(state.pointer.x), static_cast<float>(state.pointer.y), shown, 0, {}, shared);
        if (!pane.buttonX.empty()) ui::fill(context, x0 + 1, pane.buttonsY - 3, w - 1, 1, ui::palette::white, .14f);
        for (size_t i = 0; i < pane.buttonX.size(); ++i)
            state.hits.push_back(world_layout::hit({pane.buttonX[i], pane.buttonsY, pane.buttonW[i], buttonHeight}, Target::Bulk, static_cast<int>(i)));
        return;
    }

    auto const* chosenWaypoint = state.selected ? waypointOf(set, *state.selected) : nullptr;
    bool const chosenShared = state.selected && isShared(*state.selected);
    auto const confirmText = chosenShared ? ui::translated("waypoint.confirmForAll") : ui::confirmDelete();
    auto small = [&](float sx, float sy, float width, std::string text, Target target, int item, bool danger = false) {
        bool over = hovering(sx, sy, width, buttonHeight);
        if (danger)
            ui::drawDangerButton(context, sx, sy, width, buttonHeight, ui::armedLabel(context, text, confirmText, state.deleteArmed, width),
                over, state.deleteArmed);
        else ui::drawButton(context, sx, sy, width, buttonHeight, std::move(text), over);
        state.hits.push_back(world_layout::hit({sx, sy, width, buttonHeight}, target, item));
    };
    // The mark's own screen, then Delete, a full-width row each for every kind of mark (maintainer 2026-12-29).
    // Only a panel too short for two rows has them side by side, the first label cut, never Delete (L-486).
    auto openAndDelete = [&](float sx, float sy, MarkLayer layer) {
        auto open = ui::translated(openScreenKey(layer)), remove = ui::translated("worldMap.delete");
        float const removeW = std::min(inner, ui::armedWidth(context, remove, confirmText, 8)), beside = inner - removeW - 3; // Holds both its labels, so arming moves nothing
        if (sy + 25 < bottom) {
            small(sx, sy, inner, std::move(open), Target::OpenScreen, 0);
            small(sx, sy + 13, inner, std::move(remove), Target::Delete, 0, true);
            return;
        }
        small(sx, sy, beside, std::move(open), Target::OpenScreen, 0);
        small(sx + beside + 3, sy, removeW, std::move(remove), Target::Delete, 0, true);
    };
    // Move to feet and Teleport: one row each, the panel's full width (L-484).
    // Move to feet arms in place; the width holds both its labels (L-485).
    auto wide = [&](float sx, float sy, float width, std::string text, Target target, std::string confirm = {}, bool enabled = true) {
        bool over = hovering(sx, sy, width, buttonHeight);
        if (!confirm.empty()) text = ui::armedLabel(context, text, confirm, state.moveArmed, width);
        ui::drawButton(context, sx, sy, width, buttonHeight, std::move(text), over && enabled, ui::ButtonKind::Plain, enabled);
        state.hits.push_back(world_layout::hit({sx, sy, width, buttonHeight}, target, 0));
    };
    if (auto const* area = state.selected ? areaOf(*state.selected) : nullptr) {
        // A placement or a shape: its name to type (L-489), what it covers,
        // shown or not, its own screen and Delete.
        ui::drawTextField(context, x, y, inner, 12, state.editingName, &state.name, area->name);
        state.hits.push_back(world_layout::hit({x, y, inner, 12}, Target::Name));
        state.namePosition = {x + 4, y};
        y += 14;
        auto const& a = area->area;
        ui::labelScaled(context, x, y, inner, std::format("X {}..{}  Z {}..{}", a.x0, a.x1 - 1, a.z0, a.z1 - 1), .75f, ui::palette::dim);
        y += 9;
        ui::labelScaled(context, x, y, inner, ui::translated("worldMap.areaSize", a.x1 - a.x0, a.z1 - a.z0), .75f, ui::palette::dim);
        y += 11;
        if (chosenShared) {
            ui::labelScaled(context, x, y - 2, inner, ui::translated("waypoint.changedBy", area->by), .75f, ui::palette::dim);
            y += 9;
        }
        if (area->key.layer == MarkLayer::Shape && y + 12 < bottom) {
            // Dim where it cannot be shared; pressing it says why.
            auto const definition = chosenShared ? std::nullopt : overlay::shapes::find(area->key.id);
            wide(x, y, inner, ui::translated(chosenShared ? "waypoint.copyToMine" : "waypoint.share"), Target::Share, {},
                 chosenShared || (overlay::shapes::canShare() && definition && !definition->follow));
            y += 13;
        }
        if (area->key.layer == MarkLayer::Placement && y + 12 < bottom) {
            wide(x, y, inner, ui::translated(chosenShared ? "waypoint.copyToMine" : "waypoint.share"), Target::Share, {}, canSharePlacement(area->key.id));
            y += 13;
        }
        if (y + 12 < bottom) {
            ui::label(context, x, y + inset, inner - 24, ui::translated("waypoint.shown"), ui::palette::dim);
            float sx = x0 + w - pad - ui::switchWidth;
            ui::toggleSwitch(context, sx, y + 1, area->visible);
            state.hits.push_back(world_layout::hit(world_layout::switchHit(sx, y, rowH, ui::switchWidth), Target::RowVisible, 0, area->key));
            y += 14;
        }
        if (y + 12 < bottom) openAndDelete(x, y, area->key.layer);
        return;
    }
    if (!chosenWaypoint) {
        ui::labelScaled(context, x, y, inner, ui::translated("worldMap.selectHint"), .75f, ui::palette::faint);
        return;
    }
    auto const& p = *chosenWaypoint;
    // Name: click to type; Enter or a click elsewhere keeps it, Esc drops it.
    ui::drawTextField(context, x, y, inner, 12, state.editingName, &state.name, p.name);
    state.hits.push_back(world_layout::hit({x, y, inner, 12}, Target::Name));
    state.namePosition = {x + 4, y};
    y += 14;
    std::string info = std::format("{}, {}, {}", p.x, p.y, p.z);
    if (p.dimension != state.dimension) info += "  " + dimensions::label(p.dimension, true);
    if (chosenShared) info += "  " + ui::translated("waypoint.changedBy", p.by);
    ui::labelScaled(context, x, y, inner, info, .75f, ui::palette::dim);
    y += 9;
    constexpr std::array<std::string_view, 3> axes{"X", "Y", "Z"};
    for (int axis = 0; axis < 3 && y + 12 < bottom; ++axis) {
        int value = axis == 0 ? p.x : axis == 1 ? p.y : p.z;
        ui::label(context, x, y + inset, 12, std::string(axes[static_cast<size_t>(axis)]), ui::palette::dim);
        // One stepper per axis; a click on the value types it (L-172 follow-up, 2026-10-13).
        constexpr float cell = 10, sw = 70;
        float sx = x0 + w - pad - sw;
        int hot = hovering(sx, y, cell, buttonHeight) ? -1 : hovering(sx + sw - cell, y, cell, buttonHeight) ? 1 : 0;
        ui::drawStepper(context, sx, y, sw, buttonHeight, true, std::to_string(value),
            {.editing = state.editingAxis == axis ? &state.coordinate : nullptr, .hot = hot, .cell = cell});
        auto const boxes = world_layout::stepperHits(sx, y, sw, cell, buttonHeight);
        state.hits.push_back(world_layout::hit(boxes.down, Target::Step, axis * 2));
        state.hits.push_back(world_layout::hit(boxes.up, Target::Step, axis * 2 + 1));
        state.hits.push_back(world_layout::hit(boxes.field, Target::Coordinate, axis));
        y += 12;
    }
    if (y + 12 < bottom) {
        wide(x, y, inner, ui::translated("waypoint.moveHere"), Target::MoveHere, ui::translated("confirm.moveToFeet"));
        y += 13;
    }
    if (y + 12 < bottom) {
        // Dim where it cannot be shared; pressing it says why.
        wide(x, y, inner, ui::translated(chosenShared ? "waypoint.copyToMine" : "waypoint.share"), Target::Share, {},
             chosenShared || waypoints::canShare());
        y += 13;
    }
    if (state.client && canTeleportTo(*state.client, p.dimension) && y + 12 < bottom) {
        wide(x, y, inner, ui::translated("worldMap.teleport"), Target::Teleport);
        y += 13;
    }
    if (y + 12 < bottom) {
        ui::label(context, x, y + inset, inner - 24, ui::translated("waypoint.shown"), ui::palette::dim);
        float sx = x0 + w - pad - ui::switchWidth;
        ui::toggleSwitch(context, sx, y + 1, p.visible);
        state.hits.push_back(world_layout::hit(world_layout::switchHit(sx, y, rowH, ui::switchWidth), Target::RowVisible, 0, *state.selected));
        y += 12;
    }
    if (y + 12 < bottom) {
        ui::label(context, x, y + inset, inner - 24, ui::translated("waypoint.temporary"), ui::palette::dim);
        float sx = x0 + w - pad - ui::switchWidth;
        ui::toggleSwitch(context, sx, y + 1, p.temporary);
        state.hits.push_back(world_layout::hit(world_layout::switchHit(sx, y, rowH, ui::switchWidth), Target::Temporary, 0));
        y += 12;
    }
    if (y + 10 < bottom) {
        constexpr float swatch = 7, gap = 2;
        for (int i = 0; i < static_cast<int>(waypointColors.size()); ++i) {
            float sx = x + i * (swatch + gap);
            if (sx + swatch > x0 + w - pad) break;
            if (i == clampColor(p.color)) ui::frame(context, sx - 1, y - 1, swatch + 2, swatch + 2, ui::palette::white);
            ui::fill(context, sx, y, swatch, swatch, rgb(waypointColors[static_cast<size_t>(i)]));
            state.hits.push_back(world_layout::hit(world_layout::inflated({sx, y, swatch, swatch}, 1), Target::Swatch, i));
        }
        y += swatch + 5;
    }
    if (y + 12 < bottom) openAndDelete(x, y, MarkLayer::Waypoint);
}
// The side panel's menu of layers, under its header, with each one's count.
// The chosen area (L-462): an accent box on whole blocks and a plate with its
// size below it (above, or inside its corner, where there is no room); over
// the limit the plate warns.
void drawArea(MinecraftUIRenderContext& context, glm::vec2 size) {
    if (!state.area) return;
    auto const a = state.area->blocks();
    auto const& view = state.view;
    auto clampX = [&](double v) { return std::clamp(static_cast<float>(std::round(v)), -2.f, size.x + 2); };
    auto clampY = [&](double v) { return std::clamp(static_cast<float>(std::round(v)), -2.f, size.y + 2); };
    float x0 = clampX(view.screenX(a.x0)), y0 = clampY(view.screenY(a.z0));
    float w = std::max(clampX(view.screenX(a.x1)) - x0, 1.f), h = std::max(clampY(view.screenY(a.z1)) - y0, 1.f);
    bool const fits = area_image::fits(a), dragging = state.area->dragging;
    ui::fill(context, x0, y0, w, h, ui::palette::accent, .12f);
    ui::frame(context, x0, y0, w, h, fits ? ui::palette::accent : ui::palette::warning);
    // The plate: the size, the Save as image button (greyed while dragging, so
    // nothing moves on release) and under them why it cannot be saved now
    // (L-462). On the names' translucent plate, at the area's lower left.
    auto const sizeText = ui::translated("worldMap.areaPixels", a.width(), a.height(), a.width(), a.height());
    auto const saveText = ui::translated("worldMap.saveImage");
    auto const refusal = areaRefusal();
    constexpr float pad = ui::tipPad, rowHeight = 15, lineHeight = 10, buttonHeight = 11;
    // The measured width falls short of the drawn text (seen 2026-12-09).
    float const textW = ui::textWidth(context, sizeText) + 3;
    auto const sharing = sharedMap::status();
    auto const shareText = ui::translated("worldMap.shareArea");
    std::vector<float> buttonW{ui::textWidth(context, saveText) + 8};
    if (mapShared(sharing)) buttonW.push_back(ui::textWidth(context, shareText) + 8);
    auto const row = world_layout::areaRow(textW, buttonW, size.x - state.panelWidth - 4, pad, rowHeight, buttonHeight);
    float pw = row.width;
    if (refusal) pw = std::max(pw, ui::textWidth(context, *refusal) + 3 + 2 * pad);
    float const ph = refusal ? row.height - 1 + lineHeight + pad : row.height;
    Rect const plate = world_layout::areaPlate(x0, y0, h, pw, ph, size.x, size.y, state.panelWidth, state.top, bottomHeight);
    float const px = plate.x, py = plate.y;
    ui::plateBox(context, px, py, pw, ph);
    if (!fits) ui::frame(context, px, py, pw, ph, ui::palette::warning);
    state.hits.push_back(world_layout::hit(plate, Target::AreaPlate));
    ui::label(context, px + pad, py + 2 + ui::boxTextInset(), textW, sizeText, ui::palette::text);
    auto button = [&](size_t i, std::string const& text, bool enabled, bool pressed, Target target) {
        auto b = row.buttons[i];
        b.x += px;
        b.y += py;
        ui::drawButton(context, b.x, b.y, b.w, b.h, text, enabled && hovering(b.x, b.y, b.w, b.h), ui::ButtonKind::Plain, enabled);
        if (pressed) state.hits.push_back(world_layout::hit(b, target));
    };
    button(0, saveText, !dragging && !refusal, !dragging && !refusal, Target::AreaSave);
    // Dim where this player may not share; a press then says why.
    if (row.buttons.size() > 1)
        button(1, shareText, !dragging && fits && sharing.changing == information::Support::Works, !dragging && fits, Target::AreaShare);
    if (refusal)
        ui::label(context, px + pad, py + row.height - 1 + ui::boxTextInset(), pw - 2 * pad, *refusal,
                  fits ? ui::palette::faint : ui::palette::warning);
}
void drawKindMenu(MinecraftUIRenderContext& context) {
    if (!state.kindMenu || state.panelWidth <= 0) return;
    constexpr float rowH = 12;
    constexpr std::array<std::string_view, 3> names{"nav.waypoints", "nav.schematics", "nav.shapes"};
    float x = state.kindX, y = state.kindY + 1, w = state.kindW;
    Rect const frame{x, y, w, world_layout::kindMenuHeight(rowH)};
    ui::fill(context, x, y, w, frame.h, ui::palette::panel, ui::opacity::floating);
    ui::frame(context, x, y, w, frame.h, ui::palette::keyEdge);
    // "All" is a fourth list mode with its own list symbol (L-489).
    for (size_t r = 0; r < world_layout::kindMenuOrder.size(); ++r) {
        int const i = world_layout::kindMenuOrder[r];
        Rect const row = world_layout::kindMenuRow(frame, rowH, r);
        float ry = row.y;
        bool current = i == shownList(), over = hovering(row.x, row.y, row.w, row.h);
        if (current) ui::fill(context, x + 1, ry, w - 2, rowH, ui::palette::accent, .16f);
        else if (over) ui::fill(context, x + 1, ry, w - 2, rowH, ui::palette::white, .07f);
        bool const all = i == allKinds;
        if (all) allLayersSymbol(context, x + 3, ry + rowH / 2, 1.f);
        else layerSymbol(context, i, x + 3, ry + rowH / 2, 1.f);
        auto count = std::to_string(all ? state.kindCounts[0] + state.kindCounts[1] + state.kindCounts[2]
                                        : state.kindCounts[static_cast<size_t>(i)]);
        float countW = ui::textWidth(context, count);
        ui::label(context, x + 14, ry + 1 + ui::boxTextInset(), w - 20 - countW,
                  ui::translated(all ? std::string_view{"nav.all"} : names[static_cast<size_t>(i)]),
                  current || over ? ui::palette::text : ui::palette::dim);
        ui::label(context, x + w - 4 - countW, ry + 1 + ui::boxTextInset(), countW + 2, count, ui::palette::faint);
        state.hits.push_back(world_layout::hit(row, Target::PanelKindItem, i));
    }
}
void drawMenu(MinecraftUIRenderContext& context, glm::vec2 size) {
    if (!state.menu) return;
    auto set = waypoints::current();
    auto rows = menuRows(*state.menu, set);
    std::string head;
    auto const& m = *state.menu;
    if (m.kind == MenuKind::Ground)
        head = m.known ? std::format("{}, {}, {}", m.worldX, m.worldY, m.worldZ)
                       : std::format("{}, ?, {}  {}", m.worldX, m.worldZ, ui::translated("worldMap.unrecorded"));
    else if (m.kind == MenuKind::Placement || m.kind == MenuKind::Shape) {
        auto const* area = areaOf(m.mark);
        if (!area) { state.menu.reset(); return; }
        head = area->name + "  " + ui::translated("worldMap.areaSize", area->area.x1 - area->area.x0, area->area.z1 - area->area.z0);
    } else {
        auto const* w = waypointOf(set, m.mark);
        if (!w) { state.menu.reset(); return; }
        head = w->name + std::format("  {}, {}, {}", w->x, w->y, w->z);
    }
    // L-460: a line (the one under the head) before the outside site and Delete. Rows meet the lines
    // and the frame, so no thin band of background reads as a gap.
    constexpr float itemHeight = 11, pad = 4, lineHeight = 1;
    float width = ui::textWidthScaled(context, head, .75f) + 2 * pad, rowsHeight = 0;
    for (auto const& row : rows) {
        width = std::max(width, ui::textWidth(context, row.text) + 2 * pad);
        rowsHeight += itemHeight + (row.lineBefore ? lineHeight : 0);
    }
    float height = 10 + rowsHeight + 1;
    std::vector<bool> lines;
    for (auto const& row : rows) lines.push_back(row.lineBefore);
    auto const placed = world_layout::contextMenu(m.x, m.y, width, height, size.x, size.y, bottomHeight, state.pixelsPerUnit, lines);
    Rect const frame = placed.frame;
    float x = frame.x, y = frame.y;
    width = frame.w;
    height = frame.h;
    ui::fill(context, x, y, width, height, ui::palette::panel, ui::opacity::floating);
    ui::frame(context, x, y, width, height, ui::palette::keyEdge);
    ui::labelScaled(context, x + pad, y + 2, width - 2 * pad, head, .75f, ui::palette::faint);
    ui::fill(context, x + 1, y + 9, width - 2, 1, ui::palette::white, .14f);
    // The menu swallows clicks on its head, lines and padding too; its rows lie over this.
    state.hits.push_back(world_layout::hit(frame, Target::None));
    for (size_t i = 0; i < rows.size(); ++i) {
        Rect const rowRect = placed.rows[i];
        float iy = rowRect.y;
        if (rows[i].lineBefore) ui::fill(context, x + 1, iy - lineHeight, width - 2, 1, ui::palette::white, .14f);
        bool danger = rows[i].item == MenuItem::Delete;
        bool over = hovering(rowRect.x, rowRect.y, rowRect.w, rowRect.h);
        if (danger && m.armed) ui::fill(context, x + 1, iy, width - 2, itemHeight, ui::palette::danger);
        else if (over) ui::fill(context, x + 1, iy, width - 2, itemHeight, ui::palette::white, .07f);
        ui::label(context, x + pad, iy + 1, width - 2 * pad, rows[i].text,
                  danger && over && !m.armed ? ui::palette::dangerText : ui::palette::text);
        state.hits.push_back(world_layout::hit(rowRect, Target::Menu, static_cast<int>(i)));
    }
}
}

void open(IClientInstance& client, bool resume) {
    state.client = &client;
    state.open = true;
    state.drag.reset();
    state.menu.reset();
    state.hits.clear();
    state.markers.clear();
    state.notice.clear();
    state.editingName = false;
    state.editingAxis = -1;
    state.editingHeight = false;
    state.cavePanel = false;
    state.infoPanel = false;
    state.otherPanel = false;
    state.ask = State::Ask::None;
    state.openedAt = now();
    dropList(); // Until the panel is drawn again.
    ui::data_notice::hide();
    if (state.area && state.area->dragging) state.area.reset(); // Closed mid-drag: no release came.
    if (resume) return;
    state.area.reset();
    state.selected.reset();
    state.rows.clear();
    state.bulk.disarm();
    state.deleteArmed = false;
    state.moveArmed = false;
    state.cameraReference = cameraAvailable();
    if (auto spot = sourceSpot()) {
        state.dimension = spot->dimension;
        state.cave = opensCave(*spot);
        state.broad = state.dimension == 1;
        state.height = state.cave ? recordedCaveHeight(*spot, state.dimension)
                                  : clampHeight(state.dimension, blockFloor(spot->y));
        state.following = true;
    } else {
        state.dimension = 0;
        state.cave = false;
        state.broad = false;
        state.height = 64;
        state.following = true;
    }
    center();
}
void close() {
    store::cancelWanted();
    if (state.client) {
        for (int i = 0; i < slotCount; ++i)
            if (slots[static_cast<size_t>(i)].uploaded) unload(*state.client, slotLocation(i));
        if (state.arrowUploaded) unload(*state.client, slotLocation(slotCount));
        if (state.cameraArrowUploaded) unload(*state.client, slotLocation(slotCount + 1));
        for (int i = 0; i < slimeSlotCount; ++i)
            if (slimeSlots[static_cast<size_t>(i)].uploaded) unload(*state.client, slotLocation(slimeSlotBase + i));
    }
    slots = {};
    slimeSlots = {};
    state.simCache = {};
    state.arrowUploaded = false;
    state.cameraArrowUploaded = false;
    state.open = false;
    state.client = nullptr;
    state.drag.reset();
    state.menu.reset();
    dropList();
    ui::data_notice::hide();
    commitName();
}
bool infoPanelTarget(Target target) {
    return target == Target::InfoButton || target == Target::InfoPanel || target == Target::InfoSlime
        || target == Target::InfoRadar || target == Target::InfoSimulated || target == Target::InfoShared;
}
bool cavePanelTarget(Target target) {
    switch (target) {
    case Target::CavePanel:
    case Target::CaveToggle:
    case Target::BroadToggle:
    case Target::HeightDown:
    case Target::HeightUp:
    case Target::HeightField:
    case Target::MatchHeight: return true;
    default: return false;
    }
}
Request press(float x, float y, bool right) {
    Request request;
    auto const* hit = hitAt(x, y);
    if (!right && (!hit || hit->target != Target::MoveHere)) state.moveArmed = false;
    // The notice of fuller saved data lies over the map's corner and takes its presses (L-343).
    if (auto pressed = right || !noticeShown() ? ui::data_notice::Pressed::Outside : ui::data_notice::press(x, y);
        pressed != ui::data_notice::Pressed::Outside) {
        if (pressed == ui::data_notice::Pressed::Open) request.kind = Request::Kind::OpenSavedData;
        if (auto done = ui::data_notice::takeResult()) say(done->text);
        return request;
    }
    if (!right && onListBar(x, y)) {
        ui::scroll_drag::hold(listBar(), y, ui::scroll_drag::firstRow(state.listFirst), &state.listFirst);
        return request;
    }
    // Leaving a field for the cave panel or another control keeps its value;
    // only a press on the field being edited keeps it in edit mode.
    bool const heightField = hit && hit->target == Target::HeightField;
    bool const sameSideField = hit && ((hit->target == Target::Name && state.editingName)
        || (hit->target == Target::Coordinate && hit->item == state.editingAxis));
    if ((state.editingHeight || state.editingName || state.editingAxis >= 0) && !heightField && !sameSideField) commitName();
    // The question of the Share switch and the switch itself; a press elsewhere is no answer and closes it.
    if (hit && (hit->target == Target::ShareMap || hit->target == Target::AskBox || hit->target == Target::AskBefore || hit->target == Target::AskButton)) {
        if (right) return request;
        if (hit->target == Target::AskButton) answerAsk(hit->item);
        else act(hit->target);
        return request;
    }
    if (std::exchange(state.ask, State::Ask::None) != State::Ask::None && (!hit || hit->target == Target::None)) return request;
    // A custom dimension's tab or row, and the "+N" button and its panel, consume the press.
    if (hit && (hit->target == Target::OtherDimension)) {
        if (!right) showDimension(hit->item);
        state.otherPanel = false;
        return request;
    }
    if (hit && (hit->target == Target::OtherDimensions || hit->target == Target::OtherPanel)) {
        if (!right && hit->target == Target::OtherDimensions) act(hit->target);
        return request;
    }
    // The cave panel sits above the map; its controls consume the press.
    if (hit && (hit->target == Target::CaveButton || cavePanelTarget(hit->target) || infoPanelTarget(hit->target))) {
        // A right click steps the height down and presses nothing else.
        if (!right) act(hit->target);
        else if (hit->target == Target::HeightDown || hit->target == Target::HeightUp || hit->target == Target::HeightField)
            act(Target::HeightDown);
        return request;
    }
    if (state.cavePanel || state.infoPanel || state.otherPanel) {
        state.cavePanel = false;
        state.infoPanel = false;
        state.otherPanel = false;
        // A map press only closes the panel; a bar or side-panel press goes on.
        if (!hit || hit->target == Target::None) return request;
    }
    // The side panel's layer menu: any press closes it, the header toggles it.
    bool const kindWasOpen = std::exchange(state.kindMenu, false);
    if (hit && hit->target == Target::PanelKind) {
        if (!right) { commitName(); state.kindMenu = !kindWasOpen; }
        return request;
    }
    if (hit && hit->target == Target::PanelKindItem) {
        if (!right && hit->item != shownList()) {
            // Another list: a Delete armed for the rows of this one is disarmed.
            state.bulk.disarm();
            state.deleteArmed = false;
            setShownList(hit->item);
            if (hit->item != allKinds && state.selected && listKind(state.selected->layer) != hit->item) select(std::nullopt, false);
        }
        return request;
    }
    if (kindWasOpen) return request;
    if (hit && hit->target == Target::Menu && state.menu) {
        if (right) return request;
        return chooseMenu(hit->item);
    }
    bool menuWasOpen = state.menu.has_value();
    if (!(hit && hit->target == Target::None)) state.menu.reset();
    if (hit && hit->target >= Target::Panel) {
        if (right) {
            // On a coordinate stepper a right click steps it down; nothing else is pressed.
            if (hit->target == Target::Step || hit->target == Target::Coordinate) {
                Hit down = *hit;
                down.target = Target::Step;
                down.item = (hit->target == Target::Step ? hit->item / 2 : hit->item) * 2;
                return panelAction(down);
            }
            // On a list row, the same menu as on its mark (L-489).
            if (hit->target == Target::Row || hit->target == Target::RowVisible) state.menu = Menu{menuKind(hit->mark), x, y, hit->mark};
            return request;
        }
        return panelAction(*hit);
    }
    commitName();
    bool onMap = y > state.top && y < state.view.height - bottomHeight && !hit;
    if (right) {
        // The ground or mark menu, inside the chosen area too; outside, the area goes.
        if (onMap) {
            if (!insideArea(x, y)) state.area.reset();
            openMenu(x, y);
        }
        return request;
    }
    if (hit) {
        switch (hit->target) {
        case Target::Close: request.kind = Request::Kind::Close; return request;
        case Target::AreaPlate: return request;
        case Target::AreaSave: saveArea(); return request;
        case Target::AreaShare: shareChosenArea(); return request;
        case Target::NoticeFolder:
            if (!image_export::openFolder()) say(ui::translated("worldMap.openFolderError"), true);
            return request;
        case Target::Settings: request.kind = Request::Kind::OpenSettings; return request;
        case Target::Waypoints: setPanelOpen(!panelOpen()); return request;
        case Target::LayerWaypoints:
        case Target::LayerSchematics:
        case Target::LayerShapes: toggleLayer(hit->target); return request;
        default: act(hit->target); return request;
        }
    }
    // Shift + left drag chooses an area (L-462); a plain drag still pans.
    if (onMap && !menuWasOpen && ui::screen::heldShift()) {
        double wx = state.view.worldX(x), wz = state.view.worldZ(y);
        state.area = State::AreaChoice{wx, wz, wx, wz, x, y};
        return request;
    }
    if (onMap && !menuWasOpen && !insideArea(x, y)) state.area.reset();
    if (onMap && !menuWasOpen) state.drag = State::Drag{x, y, state.view.centerX, state.view.centerZ, false, markerAt(x, y), ui::screen::heldCtrl()};
    return request;
}
void release() {
    ui::scroll_drag::release();
    if (state.area && state.area->dragging) {
        auto& a = *state.area;
        a.dragging = false;
        // A Shift + click that did not move chooses nothing.
        if (std::abs(state.pointer.x - a.pressX) + std::abs(state.pointer.y - a.pressY) <= 2) state.area.reset();
        else takeAreaMarks();
    }
    // A click on a marker (no drag) selects it in the side panel.
    if (state.drag && !state.drag->moved && state.drag->marker) {
        setPanelOpen(true);
        auto mark = *state.drag->marker;
        if (state.drag->ctrl) {
            // No range and no box; the map stays and no placement is picked,
            // as for Ctrl + click in the list.
            commitName();
            // With All, rows under a folded heading stay selected: they are
            // listed, only hidden; the heading opens to show the mark (L-489).
            bool listed = std::ranges::find(state.listOrder, mark) != state.listOrder.end();
            state.rows.toggleListed(mark, state.allOrder);
            if (!listed) reveal(mark);
            state.selected = state.rows.single();
            state.bulk.disarm();
            state.deleteArmed = false;
            state.moveArmed = false;
        } else {
            if (mark.layer == MarkLayer::Placement) selectPlacement(mark);
            select(mark, false);
        }
    }
    state.drag.reset();
}
void calm() { state.moveArmed = false; }
void wheel(int direction) {
    state.menu.reset();
    auto p = state.pointer;
    if (state.panelWidth > 0 && p.x >= state.view.width - state.panelWidth) {
        if (p.y >= state.listTop && p.y < state.listBottom) state.listFirst = std::max(0, state.listFirst - direction * state.listStep);
        return;
    }
    // Wheel events carry no position (it reads as the top-left corner), so
    // zoom about the pointer as last drawn.
    state.view.zoomAt(p.x, p.y, direction);
}
bool editingName() { return state.open && (state.editingName || state.editingAxis >= 0 || state.editingHeight); }
ui::TextEdit* nameField() {
    if (!editingName()) return nullptr;
    if (state.editingHeight) return &state.heightInput;
    return state.editingAxis >= 0 ? static_cast<ui::TextEdit*>(&state.coordinate) : &state.name;
}
void typeText(std::string const& text) { if (auto* field = nameField()) field->type(text); }
void backspace() { if (auto* field = nameField()) field->backspace(); }
void selectAllName() { if (auto* field = nameField()) field->selectAll(); }
glm::vec2 namePosition() { return state.namePosition; }
Request key(int key, bool openKey) {
    Request request;
    if (state.editingHeight) {
        if (key == 0x0d || key == 0x09) commitName();
        else if (key == 0x1b) state.editingHeight = false;
        return request;
    }
    if (state.editingName || state.editingAxis >= 0) {
        if (key == 0x0d || key == 0x09) commitName();
        else if (key == 0x1b) { revertName(); state.editingAxis = -1; }
        return request;
    }
    // Ctrl + A takes the side list's rows; Esc closes panels and menus, then
    // lets several rows go (none selected), then closes the map.
    if (key == 0x41 && ui::screen::heldCtrl()) {
        if (panelOpen() && !state.listOrder.empty()) {
            commitName();
            state.rows.selectAll(state.listOrder);
            state.selected = state.rows.single();
            state.deleteArmed = false;
            state.moveArmed = false;
            state.bulk.disarm();
        }
        return request;
    }
    if (key == 0x1b) {
        if (state.ask != State::Ask::None) state.ask = State::Ask::None;
        else if (state.cavePanel || state.infoPanel || state.otherPanel) state.cavePanel = state.infoPanel = state.otherPanel = false;
        else if (state.menu) state.menu.reset();
        else if (state.area) state.area.reset();
        else if (panelOpen() && state.rows.clearSeveral()) { state.selected.reset(); state.bulk.disarm(); }
        else request.kind = Request::Kind::Close;
    } else if (key == 0x20) {
        returnToPlayer();
    } else if (openKey) {
        request.kind = Request::Kind::Close;
    }
    return request;
}
void render(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer, Settings::Map const& settings) {
    auto& client = context.mClient;
    if (!state.open) open(client);
    state.client = &client;
    // Recording goes on while the map is open: the HUD that drives it is
    // hidden. With the feature off, only the saved map is shown.
    map::record(client, settings, settings.worldMap);
    state.pointer = pointer;
    if (state.editingName) saveName(); // as it is typed (L-418)
    if (state.cameraReference && !cameraAvailable()) state.cameraReference = false;
    // Follow the same stable reference the height controls use. Using the raw
    // eye height here made a + that landed on the stable band snap back.
    if (state.following && state.cave)
        if (auto reference = referenceHeight()) state.height = *reference;
    auto& view = state.view;
    view.width = size.x;
    view.height = size.y;
    auto layer = shownLayer();
    if (auto explored = together(store::exploredBounds(layer), sharedMap::reach(layer)))
        view.farthest = farthestScaleFor(explored->x1 - explored->x0, explored->z1 - explored->z0,
                                         size.x - state.panelWidth, size.y - state.top - bottomHeight);
    else view.farthest = alwaysFarthestScale;
    if (state.drag) {
        double dx = pointer.x - state.drag->x, dy = pointer.y - state.drag->y;
        if (std::abs(dx) + std::abs(dy) > 2) state.drag->moved = true;
        if (state.drag->moved) {
            view.centerX = state.drag->centerX;
            view.centerZ = state.drag->centerZ;
            view.pan(dx, dy);
        }
    }
    if (state.area && state.area->dragging) {
        state.area->bx = view.worldX(pointer.x);
        state.area->bz = view.worldZ(pointer.y);
    }
    double inverse = client.getGuiData()->mInvGuiScale;
    double pixelsPerUnit = std::isfinite(inverse) && inverse > 0 ? 1 / inverse : 1;
    state.pixelsPerUnit = pixelsPerUnit;
    state.hits.clear();
    ui::fill(context, 0, 0, size.x, size.y, ground);
    sharedMap::show(sharedMap::Viewer::WorldMap, layer, {blockFloor(view.worldX(0)), blockFloor(view.worldZ(0)), blockFloor(view.worldX(size.x)) + 1, blockFloor(view.worldZ(size.y)) + 1});
    // An area to be saved as an image may reach past what is in view.
    if (state.area && area_image::fits(state.area->blocks())) sharedMap::show(sharedMap::Viewer::Area, layer, state.area->blocks());
    int empty = 0, shown = 0;
    drawTiles(context, size, pixelsPerUnit, layer, empty, shown);
    size_t pending = store::pending();
    drawMarkers(context, settings);
    // Text is batched: flush each layer so the bars and the menu cover it.
    context.flushText(0, std::nullopt);
    drawArea(context, size);
    context.flushText(0, std::nullopt);
    if (!shown && !pending && empty) {
        auto text = ui::translated("worldMap.empty");
        float w = ui::textWidth(context, text) + 12;
        ui::fill(context, (size.x - w) / 2, size.y / 2 - 7, w, 14, ui::palette::panel, ui::opacity::floating);
        ui::label(context, (size.x - w) / 2, size.y / 2 - 4, w, text, ui::palette::dim, ui::Align::Center);
    }
    drawBars(context, size, pending, settings.worldMap);
    context.flushText(0, std::nullopt);
    drawPanel(context, size);
    context.flushText(0, std::nullopt);
    drawCavePanel(context, size);
    context.flushText(0, std::nullopt);
    drawInfoPanel(context, size);
    drawOtherPanel(context, size);
    drawAsk(context, size);
    context.flushText(0, std::nullopt);
    drawKindMenu(context);
    context.flushText(0, std::nullopt);
    drawMenu(context, size);
    // Under the top bar, at the left: over the map without taking a drag or the wheel from the rest of it.
    if (noticeShown() && ui::data_notice::height(ui::data_notice::Kind::Map) > 0)
        ui::data_notice::draw(context, 6, state.top + 6, std::min(300.0f, size.x - state.panelWidth - 12),
            ui::data_notice::Kind::Map, pointer, true);
    else ui::data_notice::hide();
    if (auto result = image_export::takeResult())
        say(imageResultText(*result), result->kind != image_export::Result::Kind::Saved,
            result->kind == image_export::Result::Kind::Saved);
    // Over the map's terrain, as over the world (DESIGN "Colors"). A fresh notice
    // comes first; an image being saved shows its progress until it is done.
    double const age = now() - state.noticeAt;
    if (!state.notice.empty() && state.noticeFolder && age < ui::noticeButtonSeconds) {
        auto b = ui::drawNotice(context, size.x / 2, size.y - bottomHeight - 18, size.x - 8, state.notice,
                                ui::translated("worldMap.openFolder"), pointer.x, pointer.y, true);
        state.hits.push_back(world_layout::hit({b.x, b.y, b.w, b.h}, Target::NoticeFolder));
        // Pointed at, it stays until the pointer leaves.
        if (hovering(b.x, b.y, b.w, b.h)) state.noticeAt = std::max(state.noticeAt, now() - ui::noticeButtonSeconds + 1);
    } else if (!state.notice.empty() && !state.noticeFolder && age < ui::noticeSeconds)
        ui::drawNotice(context, size.x / 2, size.y - bottomHeight - 16, size.x - 8, state.notice, state.noticeWarns, true);
    else if (auto progress = image_export::progress())
        ui::drawNotice(context, size.x / 2, size.y - bottomHeight - 16, size.x - 8,
                       progress->writing ? ui::translated("worldMap.imageWriting")
                                         : ui::translated("worldMap.imageComposing", progress->done, progress->total),
                       false, true);
    context.flushText(0, std::nullopt);
}
bool isOpen() { return state.open; }
void toastImageResult() {
    if (state.open) return;
    auto result = image_export::takeResult();
    if (!result) return;
    if (result->kind == image_export::Result::Kind::Saved) ui::showMessageToast(imageResultText(*result), 6);
    else ui::showWarningToast(imageResultText(*result));
}
}
