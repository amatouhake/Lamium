#include "settings/SettingsStore.h"
#include "features/information/InventoryHud.h"
#include "features/map/MinimapLayout.h"
#include "features/map/Waypoints.h"
#include "settings/SettingsValue.h"
#include "ui/SettingsRows.h"
#include "nlohmann/json.hpp"
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace lamium {
namespace {
using Json = nlohmann::ordered_json;
Json parse(std::string_view text) {
    auto data = Json::parse(text, nullptr, true, true);
    if (!data.is_object()) throw std::runtime_error("Settings must be a JSON object");
    if (data.contains("version") && !data.at("version").is_number_integer())
        throw std::runtime_error("Settings version must be an integer");
    // Compare the JSON integer before conversion: narrowing a future version
    // to int could wrap back to 1 and allow an incompatible file to be rewritten.
    if (data.contains("version") && data.at("version") != Json(1))
        throw std::runtime_error("Unsupported settings version; original file preserved");
    return data;
}
std::string read(std::filesystem::path const& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Could not open settings file");
    std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    if (stream.bad()) throw std::runtime_error("Could not read settings file");
    return text;
}
void preserveBroken(std::filesystem::path const& path) {
    auto broken = path;
    broken += ".broken";
#ifdef _WIN32
    if (!MoveFileExW(path.c_str(), broken.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Preserving broken settings");
#else
    std::filesystem::rename(path, broken);
#endif
}
// The bands as regions of panels (L-374): {"left": [{"page": "favorites", "share": 50}, ...], ...}.
Json bandsJson(recipes::band::Layout const& layout) {
    Json out = Json::object();
    for (int r = 0; r < recipes::band::regionCount; ++r) {
        Json list = Json::array();
        for (auto const& panel : layout.regions[static_cast<size_t>(r)])
            list.push_back({{"page", recipes::band::pageNames[static_cast<size_t>(panel.page)]}, {"share", panel.share}});
        out[std::string(recipes::band::regionNames[static_cast<size_t>(r)])] = std::move(list);
    }
    return out;
}
// Unknown pages and malformed entries are left out; a region missing is empty; nothing usable is the default.
recipes::band::Layout bandsFrom(Json const& data, recipes::band::Layout const& fallback) {
    if (!data.is_object()) return fallback;
    recipes::band::Layout out;
    for (int r = 0; r < recipes::band::regionCount; ++r) {
        auto const found = data.find(std::string(recipes::band::regionNames[static_cast<size_t>(r)]));
        if (found == data.end() || !found->is_array()) continue;
        for (auto const& entry : *found) {
            if (!entry.is_object() || !entry.contains("page") || !entry.at("page").is_string()) continue;
            auto const page = recipes::band::pageNamed(entry.at("page").get<std::string>());
            int const share = entry.contains("share") && entry.at("share").is_number_integer() ? entry.at("share").get<int>() : 50;
            if (page) out.regions[static_cast<size_t>(r)].push_back({*page, share});
        }
    }
    return recipes::band::normalized(out);
}
Json highlightJson(std::vector<visuals::highlight::Entry> const& entries) {
    Json out = Json::array();
    for (auto const& e : entries) out.push_back({{"name", e.name}, {"color", e.color}});
    return out;
}
Json encodeHudElement(ui::HudElement const& element) {
    return {{"anchor", static_cast<int>(element.anchor)}, {"dx", element.dx},
            {"dy", element.dy}, {"scale", element.scale},
            {"background", static_cast<int>(element.background)}, {"shadow", element.shadow},
            {"standardText", element.standardText}};
}
// The inventory grid's slot became the hotbar's 20 units (L-357); "cell" marks a scale set against that.
Json inventoryElementJson(ui::HudElement const& element) {
    auto json = encodeHudElement(element);
    json["cell"] = information::inventoryHud::slotSize;
    return json;
}
void decodeHudElement(Json const& data, ui::HudElement& element, ui::HudElement defaultValue) {
    element.anchor = static_cast<ui::Anchor>(settingsValue(data, "anchor", static_cast<int>(defaultValue.anchor)));
    element.dx = settingsValue(data, "dx", defaultValue.dx);
    element.dy = settingsValue(data, "dy", defaultValue.dy);
    element.scale = settingsValue(data, "scale", defaultValue.scale);
    element.background = static_cast<ui::ElementBackground>(settingsValue(data, "background", static_cast<int>(defaultValue.background)));
    element.shadow = settingsValue(data, "shadow", defaultValue.shadow);
    // A layout saved before L-357 keeps its text following the scale.
    element.standardText = settingsValue(data, "standardText", false);
}
Json encode(Settings const& settings) {
    Json bindings = Json::object();
    auto const chordJson = [](input::Chord const& chord, input::Behavior behavior) {
        Json result = Json::array();
        for (auto token : input::canonicalChord(chord, behavior)) {
            auto device = token.device == input::Device::Key ? "key" : token.device == input::Device::Mouse ? "mouse" : "wheel";
            result.push_back({{"device", device}, {"code", token.code}});
        }
        return result;
    };
    for (size_t i = 0; i < input::actions.size(); ++i) {
        auto const& binding = settings.bindings[i];
        auto const id = std::string(input::actions[i].id);
        if (!binding) { bindings[id] = nullptr; continue; }
        bindings[id] = chordJson(*binding, input::actions[i].behavior);
    }
    // A row's own key (L-472), under its option's id beside the actions' (an option's id has a dot, an
    // action's none). A row has no default: null takes an unbound one out of the file.
    for (auto const& option : settings::options) {
        if (!ui::takesRowKey(option)) continue;
        auto const found = settings.bindings.rows.find(option.id);
        if (found == settings.bindings.rows.end() || found->second.empty()) bindings[std::string(option.id)] = nullptr;
        else bindings[std::string(option.id)] = chordJson(found->second, input::Behavior::Press);
    }
    return Json{
        {"version", settings.version},
        {"orderedBindings", true},
        {"interaction", {{"attackTicks", settings.interaction.attackTicks}, {"useTicks", settings.interaction.useTicks},
                         {"attackClicks", settings.interaction.attackClicks}, {"useClicks", settings.interaction.useClicks},
                         {"attackMode", interaction::autoModeNames[static_cast<size_t>(settings.interaction.attackMode)]},
                         {"useMode", interaction::autoModeNames[static_cast<size_t>(settings.interaction.useMode)]},
                         {"attackHeldOnly", settings.interaction.attackHeldOnly}, {"useHeldOnly", settings.interaction.useHeldOnly},
                         {"swiftMining", settings.interaction.swiftMining},
                         {"swiftPlacement", settings.interaction.swiftPlacement},
                         {"breaking", settings.interaction.breaking},
                         {"placement", settings.interaction.placement},
                         {"placementFace", settings.interaction.placementFace},
                         {"permanentSprint", settings.interaction.permanentSprint},
                         {"edgeGuard", settings.interaction.edgeGuard},
                         {"edgeMargin", settings.interaction.edgeMargin},
                         {"sneakPlacement", settings.interaction.sneakPlacement},
                         {"sneakPlacementInvert", settings.interaction.sneakPlacementInvert},
                         {"sneakPlacementPacket", settings.interaction.sneakPlacementPacket},
                         {"toolGuard", settings.interaction.toolGuard}, {"elytraSwap", settings.interaction.elytraSwap},
                         {"toolGuardStrict", settings.interaction.toolGuardStrict},
                         {"elytraReturnSeconds", settings.interaction.elytraReturnSeconds},
                         {"elytraFireworkJump", settings.interaction.elytraFireworkJump},
                         {"elytraRiptide", settings.interaction.elytraRiptide},
                         {"restrictionShape", interaction::restrictionNames[static_cast<size_t>(settings.interaction.restrictionShape)]},
                         {"restrictionHeight", settings.interaction.restrictionHeight},
                         {"restrictionFaces", settings.interaction.restrictionFaces},
                         {"restrictionOpacity", settings.interaction.restrictionFacesOpacity},
                         {"restrictionFacesOpacity", nullptr}, // L-520: read once as restrictionOpacity, removed by the merge
                         {"layerRows", nullptr}, // L-15 test builds: read as the height, removed by the merge
                         // L-15: the shape and rows above replace them; removed by the merge.
                         {"breakingMode", nullptr}, {"breakingBand", nullptr},
                         {"placementMode", nullptr}}}, // L-469: nothing read it; removed by the merge.
        {"information", {{"hud", settings.information.hud}, {"coordinates", settings.information.coordinates},
                         {"scaledCoordinates", settings.information.scaledCoordinates},
                         {"debug", settings.information.debug}, {"debugLabels", settings.information.debugLabels},
                         {"debugHideHud", settings.information.debugHideHud},
                         {"debugHideTarget", settings.information.debugHideTarget},
                         // L-348: always hidden now; removed by the merge.
                         {"debugHideVanilla", nullptr}, {"hudHidePaperDoll", nullptr},
                         {"debugShadow", settings.information.debugShadow},
                         {"debugBackground", settings.information.debugBackground},
                         {"debugEntityKinds", settings.information.debugEntityKinds},
                         {"debugEntityTypes", settings.information.debugEntityTypes},
                         {"target", settings.information.target}, {"targetIdentifier", settings.information.targetIdentifier},
                         {"targetIcon", settings.information.targetIcon},
                         {"targetHealth", settings.information.targetHealth},
                         {"targetArmor", settings.information.targetArmor},
                         {"targetGrowth", settings.information.targetGrowth},
                         {"targetDistance", settings.information.targetDistance},
                         {"targetFullRange", settings.information.targetFullRange},
                         {"targetStates", settings.information.targetStates},
                         {"targetBlockData", settings.information.targetBlockData},
                         {"targetCoordinates", settings.information.targetCoordinates},
                         {"targetMeasure", settings.information.targetMeasure},
                         {"targetSchematic", settings.information.targetSchematic},
                         {"targetLiquids", settings.information.targetLiquids},
                         {"durabilityHud", settings.information.durabilityHud},
                         {"durabilityLook", settings.information.durabilityLook},
                         {"durabilityMainHand", settings.information.durabilityMainHand},
                         {"durabilityOffhand", settings.information.durabilityOffhand},
                         {"durabilityArmor", settings.information.durabilityArmor},
                         {"durabilityAmmo", settings.information.durabilityAmmo},
                         {"durabilityElytra", settings.information.durabilityElytra},
                         {"offhandSlot", settings.information.offhandSlot},
                         {"offhandSlotEmpty", settings.information.offhandSlotEmpty},
                         {"playerListPlatform", settings.information.playerListPlatform},
                         {"playerListDimension", settings.information.playerListDimension},
                         {"playerListDistance", settings.information.playerListDistance},
                         {"playerListMembers", settings.information.playerListMembers},
                         {"playerListPing", settings.information.playerListPing},
                         {"playerListStatus", settings.information.playerListStatus},
                         {"inventoryHud", settings.information.inventoryHud},
                         {"usedSlots", settings.information.usedSlots},
                         {"inventoryHotbar", settings.information.inventoryHotbar},
                         {"usedSlotsHotbar", settings.information.usedSlotsHotbar},
                         {"effectsHud", settings.information.effectsHud},
                         {"gameHud", settings.information.gameHud},
                         {"chatPosition", settings.information.chatPosition},
                         {"paperDollPosition", settings.information.paperDollPosition},
                         {"scoreboardPosition", settings.information.scoreboardPosition},
                         {"bossBarPosition", settings.information.bossBarPosition},
                         {"showChat", settings.information.showChat},
                         {"showPaperDoll", settings.information.showPaperDoll},
                         {"showScoreboard", settings.information.showScoreboard},
                         {"showBossBars", settings.information.showBossBars},
                         {"hideGamePosition", settings.information.hideGamePosition},
                         {"hideGameDays", settings.information.hideGameDays},
                         {"paperDollAlways", settings.information.paperDollAlways},
                         {"effectsNames", settings.information.effectsNames},
                         {"effectsIconsOnly", settings.information.effectsIconsOnly},
                         {"effectsWarning", settings.information.effectsWarning},
                         {"effectsHideVanilla", settings.information.effectsHideVanilla},
                         {"saturation", settings.information.saturation},
                         {"saturationPreview", settings.information.saturationPreview},
                         {"lineOrder", settings.information.lineOrder},
                         {"biome", settings.information.biome}, {"biomeId", settings.information.biomeId},
                         {"biomeIdOnly", settings.information.biomeIdOnly},
                         {"difficulty", settings.information.difficulty}, {"facing", settings.information.facing},
                         {"yaw", settings.information.yaw}, {"pitch", settings.information.pitch},
                         {"sprinting", settings.information.sprinting},
                         {"fps", settings.information.fps}, {"frameTime", settings.information.frameTime},
                         {"tps", settings.information.tps}, {"mspt", settings.information.mspt},
                         {"light", settings.information.light},
                         {"ping", settings.information.ping},
                         {"rotation", settings.information.rotation}, {"block", settings.information.block},
                         {"targetBlock", settings.information.targetBlock},
                         {"chunk", settings.information.chunk}, {"slimeChunk", settings.information.slimeChunk},
                         {"speed", settings.information.speed},
                         {"horizontalSpeed", settings.information.horizontalSpeed},
                         {"verticalSpeed", settings.information.verticalSpeed},
                         {"time", settings.information.time}, {"realTime", settings.information.realTime},
                         {"realTimeDate", settings.information.realTimeDate},
                         {"weather", settings.information.weather},
                         {"moon", settings.information.moon},
                         {"dimension", settings.information.dimension}}},
        {"visuals", {{"hideOffhand", settings.visuals.hideOffhand},
                     {"hideEffects", settings.visuals.hideEffects},
                     {"connectedTextures", settings.visuals.connectedTextures},
                     {"connectedCorners", settings.visuals.connectedCorners},
                     {"connectedPaneCorners", settings.visuals.connectedPaneCorners},
                     {"blockHighlight", settings.visuals.blockHighlight},
                     {"highlightBlocks", highlightJson(settings.visuals.highlightBlocks)},
                     {"highlightThroughWalls", settings.visuals.highlightThroughWalls},
                     {"highlightColor", visuals::highlight::lookNames[static_cast<size_t>(settings.visuals.highlightColor)]},
                     {"highlightStrength", settings.visuals.highlightStrength},
                     {"entityHighlight", settings.visuals.entityHighlight},
                     {"highlightEntities", settings.visuals.highlightEntities},
                     {"entityThroughWalls", settings.visuals.entityThroughWalls},
                     {"entityHighlightColor", visuals::highlight::lookNames[static_cast<size_t>(settings.visuals.entityHighlightColor)]},
                     {"hideWeather", settings.visuals.hideWeather}, {"hideParticles", settings.visuals.hideParticles},
                     {"hideNausea", settings.visuals.hideNausea},
                     {"hideWater", settings.visuals.hideWater}, {"hideLava", settings.visuals.hideLava},
                     {"hidePowderSnow", settings.visuals.hidePowderSnow},
                     {"hideDistanceFog", settings.visuals.hideDistanceFog},
                     {"hidePortal", settings.visuals.hidePortal},
                     {"skipServerPacks", settings.visuals.skipServerPacks}}},
        {"overlays", {{"chunkBorders", settings.overlays.chunkBorders}, {"simulated", settings.overlays.simulated},
                      {"simulatedOthers", settings.overlays.simulatedOthers}, {"hitboxes", settings.overlays.hitboxes}, {"shapes", settings.overlays.shapes},
                      {"shapesShared", settings.overlays.shapesShared}, {"shapesMine", settings.overlays.shapesMine},
                      {"light", settings.overlays.light},
                      {"lightValue", overlay::lightValueNames[static_cast<size_t>(settings.overlays.lightValue)]},
                      {"lightRange", settings.overlays.lightRange},
                      {"lightFacing", overlay::lightFacingNames[static_cast<size_t>(settings.overlays.lightFacing)]},
                      {"redstone", settings.overlays.redstone}, {"redstoneRange", settings.overlays.redstoneRange},
                      {"hitboxDistance", settings.overlays.hitboxDistance}}},
        {"bindings", std::move(bindings)},
        {"camera", {{"zoomToggle", settings.camera.zoomToggle}, {"freelookToggle", settings.camera.freelookToggle},
                    {"freelookStartPerspective", settings.camera.freelookStartPerspective}, {"freeCameraToggle", settings.camera.freeCameraToggle},
                    {"freeCameraSpeed", settings.camera.freeCameraSpeed},
                    {"freeCameraWorldFixed", settings.camera.freeCameraWorldFixed},
                    {"freeCameraLeaveOnHit", settings.camera.freeCameraLeaveOnHit},
                    {"freeCameraHide", settings.camera.freeCameraHide},
                    {"freeCameraUndergroundHold", settings.camera.freeCameraUndergroundHold},
                    {"magnification", settings.camera.magnification},
                    {"zoomWideAngle", settings.camera.zoomWideAngle},
                    {"zoomResetOnRelease", settings.camera.zoomResetOnRelease},
                    {"showMagnification", settings.camera.showMagnification},
                    {"smoothCamera", settings.camera.smoothCamera},
                    {"smoothness", settings.camera.smoothness},
                    {"flightSmoothness", settings.camera.flightSmoothness},
                    {"smoothCameraZoom", settings.camera.smoothCameraZoom},
                    {"zoomSmoothness", settings.camera.zoomSmoothness},
                    // Removed by the merge: night/L-435's switches (an old off smoothZoom would zero the slider on
                    // every load) and Max turn speed, removed 2026-12-08.
                    {"smoothZoom", nullptr}, {"zoomSmooth", nullptr}, {"smoothMaxSpeed", nullptr}}},
        {"lighting", {{"nightVision", settings.lighting.nightVision}, {"nightVisionEven", settings.lighting.nightVisionEven}}},
        {"inspection", {{"containerPreviews", settings.inspection.containerPreviews},
                        {"shulkerPreviews", settings.inspection.shulkerPreviews},
                        {"bundlePreviews", settings.inspection.bundlePreviews},
                        {"emptyPreviews", settings.inspection.emptyPreviews},
                        {"shulkerSlotItem", settings.inspection.shulkerSlotItem},
                        {"shulkerFullness", settings.inspection.shulkerFullness},
                        // Merged into emptyPreviews, and the contents text is always replaced (L-448, L-463).
                        {"emptyShulkerPreviews", nullptr}, {"emptyBundlePreviews", nullptr}, {"hideShulkerContents", nullptr},
                        {"itemTooltip", settings.inspection.itemTooltip},
                        {"durability", settings.inspection.durability},
                        {"foodValues", settings.inspection.foodValues},
                        {"workPenalty", settings.inspection.workPenalty},
                        {"itemDetails", settings.inspection.itemDetails},
                        {"itemDetailsStew", settings.inspection.itemDetailsStew},
                        {"itemDetailsId", settings.inspection.itemDetailsId},
                        {"itemDetailsTags", settings.inspection.itemDetailsTags},
                        {"itemDetailsNbt", settings.inspection.itemDetailsNbt},
                        {"lockedTrades", settings.inspection.lockedTrades},
                        {"englishSearch", settings.inspection.englishSearch}}},
        {"inventory", {{"sorting", settings.inventory.sorting}, {"sortContainers", settings.inventory.sortContainers},
                       {"repeatTrades", settings.inventory.repeatTrades},
                       {"offhandSwap", settings.inventory.offhandSwap},
                       {"deathRestore", settings.inventory.deathRestore},
                       {"recipes", settings.inventory.recipes},
                       {"recipesFavorites", settings.inventory.recipesFavorites}, {"plan", settings.inventory.plan},
                       {"stores", settings.inventory.stores}, {"storeMarks", settings.inventory.storeMarks},
                       {"bands", bandsJson(settings.inventory.bands)}, {"searchHighlight", settings.inventory.searchHighlight},
                       {"recipesBackdrop", settings.inventory.recipesBackdrop},
                       {"massCraft", settings.inventory.massCraft},
                       {"massCraftDelay", settings.inventory.massCraftDelay},
                       {"deathRestoreAll", settings.inventory.deathRestoreAll},
                       {"enchantOrderAnvil", settings.inventory.enchantOrderAnvil},
                       {"enchantOrderAnvilChoose", settings.inventory.enchantOrderAnvilChoose},
                       {"enchantOrderAnvilMarks", settings.inventory.enchantOrderAnvilMarks},
                       {"offhandSwapFireworks", settings.inventory.offhandSwapFireworks},
                       {"transfer", settings.inventory.transfer},
                       {"transferWheelOne", settings.inventory.transferWheelOne},
                       {"transferWheelStack", settings.inventory.transferWheelStack},
                       {"transferDragStack", settings.inventory.transferDragStack},
                       {"transferDragOne", settings.inventory.transferDragOne},
                       {"transferWheelMatching", settings.inventory.transferWheelMatching},
                       {"transferWheelAll", settings.inventory.transferWheelAll},
                       {"transferClickMatching", settings.inventory.transferClickMatching},
                       {"transferClickAll", settings.inventory.transferClickAll},
                       {"transferDragKeepOne", settings.inventory.transferDragKeepOne},
                       {"transferCursorMatching", settings.inventory.transferCursorMatching},
                       {"transferDropOne", settings.inventory.transferDropOne},
                       {"transferDropKeepOne", settings.inventory.transferDropKeepOne},
                       {"transferDropAll", settings.inventory.transferDropAll},
                       {"transferDropMatching", settings.inventory.transferDropMatching},
                       {"transferDropHovered", settings.inventory.transferDropHovered},
                       {"toolSwitch", settings.inventory.toolSwitch}, {"handRestock", settings.inventory.handRestock},
                       {"restockFromHotbar", settings.inventory.restockFromHotbar},
                       {"restockOffhand", settings.inventory.restockOffhand},
                       {"restockShulkerBoxes", settings.inventory.restockShulkerBoxes},
                       {"restockBuckets", settings.inventory.restockBuckets},
                       {"restockThreshold", settings.inventory.restockThreshold},
                       {"restockOrder", settings.inventory.restockOrder},
                       {"toolSwitchInventory", settings.inventory.toolSwitchInventory},
                       {"toolSwitchDrop", settings.inventory.toolSwitchDrop},
                       {"weaponSwitch", settings.inventory.weaponSwitch},
                       {"weaponSwitchInventory", settings.inventory.weaponSwitchInventory},
                       {"toolSwitchSlot", settings.inventory.toolSwitchSlot},
                       {"weaponSwitchSlot", settings.inventory.weaponSwitchSlot},
                       {"fakeOffhand", settings.inventory.fakeOffhand}, {"fakeOffhandSlot", settings.inventory.fakeOffhandSlot}}},
        {"interface", {{"toggleToasts", settings.ui.toggleToasts}, {"automationStatus", settings.ui.automationStatus},
                       {"bookPaste", settings.ui.bookPaste},
                       {"animations", settings.ui.animations}, {"hudRowHeight", settings.ui.hudRowHeight},
                       {"hudBackgroundOpacity", settings.ui.hudBackgroundOpacity}}},
        {"hud", {{"info", encodeHudElement(settings.hud.info)}, {"target", encodeHudElement(settings.hud.target)},
                   {"status", encodeHudElement(settings.hud.status)}, {"toast", encodeHudElement(settings.hud.toast)},
                   {"magnification", encodeHudElement(settings.hud.magnification)},
                   {"durability", encodeHudElement(settings.hud.durability)},
                   {"minimap", encodeHudElement(settings.hud.minimap)},
                   {"schematic", encodeHudElement(settings.hud.schematic)},
                   {"playerList", encodeHudElement(settings.hud.playerList)},
                   {"container", encodeHudElement(settings.hud.container)},
                   {"inventory", inventoryElementJson(settings.hud.inventory)},
                   {"usedSlots", encodeHudElement(settings.hud.usedSlots)},
                   {"offhandSlot", encodeHudElement(settings.hud.offhandSlot)},
                   {"statusEffects", encodeHudElement(settings.hud.statusEffects)},
                   {"chat", encodeHudElement(settings.hud.chat)},
                   {"paperDoll", encodeHudElement(settings.hud.paperDoll)},
                   {"scoreboard", encodeHudElement(settings.hud.scoreboard)},
                   {"bossBars", encodeHudElement(settings.hud.bossBars)}}},
        {"map", {{"minimap", settings.map.minimap}, {"range", map::blocksAcross(settings.map.zoom)},
                 {"size", nullptr}, // L-337: removed by the merge, see scaleFromLegacySize.
                 {"side", Settings::Map::sideMark}, // L-457: see Settings::Map::fromSmallerSide.
                 {"textSize", nullptr}, // L-357: removed by the merge once converted to standardText.
                 {"rotate", settings.map.rotate},
                 {"round", settings.map.round}, {"caveView", settings.map.caveView},
                 {"netherView", settings.map.netherView},
                 {"coordinates", settings.map.coordinates},
                 {"biome", settings.map.biome}, {"compass", settings.map.compass},
                 {"chunk", settings.map.chunk}, {"scaledCoordinates", settings.map.scaledCoordinates},
                 {"debugHide", settings.map.debugHide}, {"radar", settings.map.radar},
                 {"radarPlayers", settings.map.radarPlayers}, {"radarHostile", settings.map.radarHostile},
                 {"radarPassive", settings.map.radarPassive}, {"radarItems", settings.map.radarItems},
                 {"radarInvisible", settings.map.radarInvisible}, {"radarNames", settings.map.radarNames},
                 {"radarEdge", settings.map.radarEdge}, {"waypoints", settings.map.waypoints},
                 {"radarMarkSizePercent", settings.map.radarMarkSize}, {"radarKindOutline", settings.map.radarKindOutline},
                 {"waypointsWorld", settings.map.waypointsWorld}, {"waypointsShared", settings.map.waypointsShared},
                 {"waypointsMine", settings.map.waypointsMine}, {"waypointBeam", settings.map.waypointBeam},
                 {"waypointMeasure", settings.map.waypointMeasure},
                 {"waypointDistance", settings.map.waypointDistance},
                 {"waypointsDeath", settings.map.waypointsDeath},
                 {"waypointsDeathTemporary", settings.map.waypointsDeathTemporary},
                 {"waypointsCrossScale", settings.map.waypointsCrossScale}, {"waypointArrival", settings.map.waypointArrival},
                 {"worldMap", settings.map.worldMap},
                 {"worldMapNetherAuto", settings.map.worldMapNetherAuto}, {"worldMapPanel", settings.map.worldMapPanel},
                 {"seedLink", settings.map.seedLink}, {"seedSite", settings.map.seedSite}, {"worldMapNames", settings.map.worldMapNames}, {"sharedMap", settings.map.sharedMap},
                 {"radarFaces", settings.map.radarFaces}, {"worldMapWaypoints", settings.map.worldMapWaypoints},
                 {"worldMapSchematics", settings.map.worldMapSchematics}, {"worldMapShapes", settings.map.worldMapShapes},
                 {"worldMapSlime", settings.map.worldMapSlime}, {"worldMapList", settings.map.worldMapList},
                 {"mapMarks", settings.map.mapMarks}, {"marksShownOn", settings.map.marksShownOn},
                 {"radarShownOn", settings.map.radarShownOn}, {"slimeShownOn", settings.map.slimeShownOn},
                 {"mapSimulated", settings.map.mapSimulated}, {"simulatedShownOn", settings.map.simulatedShownOn}}},
        {"schematic", {{"enabled", settings.schematic.enabled}, {"hud", settings.schematic.hud},
                       {"shared", settings.schematic.shared}, {"mine", settings.schematic.mine},
                       {"planMaterials", settings.schematic.planMaterials},
                       {"hudVerify", settings.schematic.hudVerify}, {"hudMaterials", settings.schematic.hudMaterials},
                       {"menuBackground", settings.schematic.menuBackground}, {"menuSmall", settings.schematic.menuSmall},
                       {"repeatAllSteps", settings.schematic.repeatAllSteps},
                       {"ghostTintPercent", settings.schematic.ghostTint}, {"ghostLineWidth", settings.schematic.ghostLineWidth},
                       {"ghostSizePercent", settings.schematic.ghostSize},
                       {"ghostOpacityPercent", settings.schematic.ghostOpacity},
                       {"menuReopen", settings.schematic.menuReopen}, {"outlineDistance", settings.schematic.outlineDistance},
                       {"mistakeMarks", settings.schematic.mistakeMarks}, {"ignoreSignal", settings.schematic.ignoreSignal},
                       {"litAsState", settings.schematic.litAsState}, {"ignoreGrowth", settings.schematic.ignoreGrowth},
                       {"ignoreBlockEntities", settings.schematic.ignoreBlockEntities},
                       {"ignoreSignText", settings.schematic.ignoreSignText},
                       {"placementAssist", settings.schematic.placementAssist}}}
    };
}
}
Settings decodeSettings(std::string_view text) {
    auto data = parse(text);
    Settings value;
    if (data.contains("interaction") && data.at("interaction").is_object()) {
        auto const& options = data.at("interaction");
        // Older files stored the periodic interval in seconds.
        auto ticks = [&](char const* key, char const* seconds) {
            if (options.contains(key)) return settingsValue(options, key, 10.f);
            return settingsValue(options, seconds, .5f) * 20;
        };
        value.interaction.attackTicks = ticks("attackTicks", "attackInterval");
        value.interaction.useTicks = ticks("useTicks", "useInterval");
        value.interaction.attackClicks = settingsValue(options, "attackClicks", value.interaction.attackClicks);
        value.interaction.useClicks = settingsValue(options, "useClicks", value.interaction.useClicks);
        // An unknown mode name falls back to Periodic rather than failing the load.
        auto autoMode = [&](char const* key) {
            auto name = settingsValue(options, key, std::string("periodic"));
            for (size_t i = 0; i < interaction::autoModeNames.size(); ++i)
                if (interaction::autoModeNames[i] == name) return static_cast<interaction::AutoMode>(i);
            return interaction::AutoMode::Periodic;
        };
        value.interaction.attackMode = autoMode("attackMode");
        value.interaction.useMode = autoMode("useMode");
        // A short-lived build saved this as "attackTrigger": "held".
        auto heldOnly = [&](char const* key, char const* trigger) {
            if (options.contains(key)) return settingsValue(options, key, false);
            return settingsValue(options, trigger, std::string("always")) == "held";
        };
        value.interaction.attackHeldOnly = heldOnly("attackHeldOnly", "attackTrigger");
        value.interaction.useHeldOnly = heldOnly("useHeldOnly", "useTrigger");
        value.interaction.swiftMining = settingsValue(options, "swiftMining", value.interaction.swiftMining);
        value.interaction.swiftPlacement = settingsValue(options, "swiftPlacement", value.interaction.swiftPlacement);
        value.interaction.placement = settingsValue(options, "placement", value.interaction.placement);
        value.interaction.placementFace = settingsValue(options, "placementFace", value.interaction.placementFace);
        value.interaction.breaking = settingsValue(options, "breaking", value.interaction.breaking);
        value.interaction.permanentSprint = settingsValue(options, "permanentSprint", value.interaction.permanentSprint);
        value.interaction.edgeGuard = settingsValue(options, "edgeGuard", value.interaction.edgeGuard);
        value.interaction.edgeMargin = settingsValue(options, "edgeMargin", value.interaction.edgeMargin);
        value.interaction.sneakPlacement = settingsValue(options, "sneakPlacement", value.interaction.sneakPlacement);
        value.interaction.sneakPlacementInvert = settingsValue(options, "sneakPlacementInvert", value.interaction.sneakPlacementInvert);
        value.interaction.sneakPlacementPacket = settingsValue(options, "sneakPlacementPacket", value.interaction.sneakPlacementPacket);
        value.interaction.toolGuard = settingsValue(options, "toolGuard", value.interaction.toolGuard);
        value.interaction.toolGuardStrict = settingsValue(options, "toolGuardStrict", value.interaction.toolGuardStrict);
        value.interaction.elytraSwap = settingsValue(options, "elytraSwap", value.interaction.elytraSwap);
        value.interaction.elytraReturnSeconds = settingsValue(options, "elytraReturnSeconds", value.interaction.elytraReturnSeconds);
        value.interaction.elytraFireworkJump = settingsValue(options, "elytraFireworkJump", value.interaction.elytraFireworkJump);
        value.interaction.elytraRiptide = settingsValue(options, "elytraRiptide", value.interaction.elytraRiptide);
        // L-15: one shape for breaking and placement. A file from before has the
        // breaking mode instead; Height band becomes Layer with its rows. A name
        // from a test build before the view-based shapes (plane) reads as the old
        // mode did; an unknown one falls back to Layer, keeping the rest.
        bool heightBand = false;
        auto const shapeFrom = [&](std::string const& name, bool legacyRows) {
            for (size_t i=0;i<interaction::restrictionNames.size();++i)
                if (name == interaction::restrictionNames[i]) return static_cast<interaction::RestrictionMode>(i);
            auto legacy = interaction::legacyRestrictionMode(name);
            heightBand = legacyRows && legacy && legacy->heightBand;
            return legacy ? legacy->shape : interaction::RestrictionMode::Layer;
        };
        if (options.contains("restrictionShape"))
            value.interaction.restrictionShape = shapeFrom(settingsValue(options, "restrictionShape", std::string("layer")), false);
        else if (options.contains("breakingMode"))
            value.interaction.restrictionShape = shapeFrom(settingsValue(options, "breakingMode", std::string("layer")), true);
        if (options.contains("restrictionHeight"))
            value.interaction.restrictionHeight = settingsValue(options, "restrictionHeight", value.interaction.restrictionHeight);
        else if (options.contains("layerRows")) {
            // Test builds of PR #125 saved the rows counted from one; a Wall had one row.
            if (value.interaction.restrictionShape != interaction::RestrictionMode::Wall)
                value.interaction.restrictionHeight = settingsValue(options, "layerRows", 1.f) - 1;
        } else if (heightBand)
            value.interaction.restrictionHeight = settingsValue(options, "breakingBand", 2.f) - 1;
        value.interaction.restrictionFaces = settingsValue(options, "restrictionFaces", value.interaction.restrictionFaces);
        // Until 0.12.0 the faces were stronger and 100, their default, was always saved: it is the default of
        // now, 50. Any other value was chosen and keeps its number (maintainer 2026-12-31).
        if (options.contains("restrictionOpacity"))
            value.interaction.restrictionFacesOpacity =
                settingsValue(options, "restrictionOpacity", value.interaction.restrictionFacesOpacity);
        else if (auto const old = settingsValue(options, "restrictionFacesOpacity", 100.f); old < 100)
            value.interaction.restrictionFacesOpacity = old;
    }
    if (data.contains("information") && data.at("information").is_object()) {
        auto const& info = data.at("information");
        value.information.debug = settingsValue(info, "debug", value.information.debug);
        value.information.debugLabels = settingsValue(info, "debugLabels", value.information.debugLabels);
        value.information.debugHideHud = settingsValue(info, "debugHideHud", value.information.debugHideHud);
        value.information.debugHideTarget = settingsValue(info, "debugHideTarget", value.information.debugHideTarget);
        value.information.debugShadow = settingsValue(info, "debugShadow", value.information.debugShadow);
        value.information.debugBackground = settingsValue(info, "debugBackground", value.information.debugBackground);
        value.information.debugEntityKinds = settingsValue(info, "debugEntityKinds", value.information.debugEntityKinds);
        value.information.debugEntityTypes = settingsValue(info, "debugEntityTypes", value.information.debugEntityTypes);
        value.information.target = settingsValue(info, "target", value.information.target);
        value.information.targetIdentifier = settingsValue(info, "targetIdentifier", value.information.targetIdentifier);
        value.information.targetStates = settingsValue(info, "targetStates", value.information.targetStates);
        // L-395: block entity rows were part of Other details; a file from before keeps showing them as it did.
        value.information.targetBlockData = settingsValue(info, "targetBlockData",
            info.contains("targetStates") ? value.information.targetStates : value.information.targetBlockData);
        value.information.targetIcon = settingsValue(info, "targetIcon", value.information.targetIcon);
        value.information.targetHealth = settingsValue(info, "targetHealth", value.information.targetHealth);
        value.information.targetArmor = settingsValue(info, "targetArmor", value.information.targetArmor);
        value.information.targetGrowth = settingsValue(info, "targetGrowth", value.information.targetGrowth);
        value.information.targetDistance = settingsValue(info, "targetDistance", value.information.targetDistance);
        value.information.targetFullRange = settingsValue(info, "targetFullRange", value.information.targetFullRange);
        value.information.targetCoordinates = settingsValue(info, "targetCoordinates", value.information.targetCoordinates);
        value.information.targetMeasure = settingsValue(info, "targetMeasure", value.information.targetMeasure);
        // Test builds of 2026-10-15 saved a number here (0 meant hidden).
        if (auto found = info.find("targetSchematic"); found != info.end())
            value.information.targetSchematic = found->is_number() ? found->get<double>() != 0
                : found->is_boolean() ? found->get<bool>() : value.information.targetSchematic;
        value.information.targetLiquids = settingsValue(info, "targetLiquids", value.information.targetLiquids);
        value.information.durabilityHud = settingsValue(info, "durabilityHud", value.information.durabilityHud);
        value.information.durabilityLook = settingsValue(info, "durabilityLook", value.information.durabilityLook);
        value.information.durabilityMainHand = settingsValue(info, "durabilityMainHand", value.information.durabilityMainHand);
        value.information.durabilityOffhand = settingsValue(info, "durabilityOffhand", value.information.durabilityOffhand);
        value.information.durabilityArmor = settingsValue(info, "durabilityArmor", value.information.durabilityArmor);
        value.information.durabilityAmmo = settingsValue(info, "durabilityAmmo", value.information.durabilityAmmo);
        value.information.durabilityElytra = settingsValue(info, "durabilityElytra", value.information.durabilityElytra);
        value.information.offhandSlot = settingsValue(info, "offhandSlot", value.information.offhandSlot);
        value.information.offhandSlotEmpty = settingsValue(info, "offhandSlotEmpty", value.information.offhandSlotEmpty);
        value.information.playerListPlatform = settingsValue(info, "playerListPlatform", value.information.playerListPlatform);
        value.information.playerListDimension = settingsValue(info, "playerListDimension", value.information.playerListDimension);
        value.information.playerListDistance = settingsValue(info, "playerListDistance", value.information.playerListDistance);
        value.information.playerListMembers = settingsValue(info, "playerListMembers", value.information.playerListMembers);
        value.information.playerListPing = settingsValue(info, "playerListPing", value.information.playerListPing);
        value.information.playerListStatus = settingsValue(info, "playerListStatus", value.information.playerListStatus);
        value.information.inventoryHud = settingsValue(info, "inventoryHud", value.information.inventoryHud);
        value.information.usedSlots = settingsValue(info, "usedSlots", value.information.usedSlots);
        value.information.inventoryHotbar = settingsValue(info, "inventoryHotbar", value.information.inventoryHotbar);
        value.information.usedSlotsHotbar = settingsValue(info, "usedSlotsHotbar", value.information.usedSlotsHotbar);
        // Game HUD placement (L-321) put one switch over what were separate
        // ones. A file from before has no "gameHud": any of them on turns the
        // group on and keeps each choice; none on leaves the group off with
        // the new defaults (the chat Standard, the other parts selected).
        if (info.contains("gameHud")) {
            value.information.gameHud = settingsValue(info, "gameHud", value.information.gameHud);
            value.information.chatPosition = settingsValue(info, "chatPosition", value.information.chatPosition);
            value.information.paperDollPosition = settingsValue(info, "paperDollPosition", value.information.paperDollPosition);
            value.information.scoreboardPosition = settingsValue(info, "scoreboardPosition", value.information.scoreboardPosition);
            value.information.bossBarPosition = settingsValue(info, "bossBarPosition", value.information.bossBarPosition);
        } else {
            bool chat = settingsValue(info, "chatPosition", false), doll = settingsValue(info, "paperDollPosition", false),
                 board = settingsValue(info, "scoreboardPosition", false);
            value.information.gameHud = chat || doll || board;
            if (value.information.gameHud) {
                value.information.chatPosition = chat;
                value.information.paperDollPosition = doll;
                value.information.scoreboardPosition = board;
            }
        }
        value.information.showChat = settingsValue(info, "showChat", value.information.showChat);
        value.information.showPaperDoll = settingsValue(info, "showPaperDoll", value.information.showPaperDoll);
        value.information.showScoreboard = settingsValue(info, "showScoreboard", value.information.showScoreboard);
        value.information.showBossBars = settingsValue(info, "showBossBars", value.information.showBossBars);
        value.information.hideGamePosition = settingsValue(info, "hideGamePosition", value.information.hideGamePosition);
        value.information.hideGameDays = settingsValue(info, "hideGameDays", value.information.hideGameDays);
        value.information.paperDollAlways = settingsValue(info, "paperDollAlways", value.information.paperDollAlways);
        value.information.effectsHud = settingsValue(info, "effectsHud", value.information.effectsHud);
        value.information.effectsNames = settingsValue(info, "effectsNames", value.information.effectsNames);
        value.information.effectsIconsOnly = settingsValue(info, "effectsIconsOnly", value.information.effectsIconsOnly);
        value.information.effectsWarning = settingsValue(info, "effectsWarning", value.information.effectsWarning);
        value.information.effectsHideVanilla = settingsValue(info, "effectsHideVanilla", value.information.effectsHideVanilla);
        value.information.saturation = settingsValue(info, "saturation", value.information.saturation);
        value.information.saturationPreview = settingsValue(info, "saturationPreview", value.information.saturationPreview);
        value.information.hud = settingsValue(info, "hud", value.information.hud);
        value.information.coordinates = settingsValue(info, "coordinates", value.information.coordinates);
        value.information.scaledCoordinates = settingsValue(info, "scaledCoordinates", value.information.scaledCoordinates);
        value.information.dimension = settingsValue(info, "dimension", value.information.dimension);
        value.information.biome = settingsValue(info, "biome", value.information.biome);
        value.information.biomeId = settingsValue(info, "biomeId", value.information.biomeId);
        value.information.biomeIdOnly = settingsValue(info, "biomeIdOnly", value.information.biomeIdOnly);
        value.information.difficulty = settingsValue(info, "difficulty", value.information.difficulty);
        value.information.facing = settingsValue(info, "facing", value.information.facing);
        value.information.yaw = settingsValue(info, "yaw", value.information.yaw);
        value.information.pitch = settingsValue(info, "pitch", value.information.pitch);
        value.information.sprinting = settingsValue(info, "sprinting", value.information.sprinting);
        value.information.fps = settingsValue(info, "fps", value.information.fps);
        value.information.frameTime = settingsValue(info, "frameTime", value.information.frameTime);
        value.information.tps = settingsValue(info, "tps", value.information.tps);
        value.information.mspt = settingsValue(info, "mspt", value.information.mspt);
        value.information.light = settingsValue(info, "light", value.information.light);
        value.information.ping = settingsValue(info, "ping", value.information.ping);
        value.information.rotation = settingsValue(info, "rotation", value.information.rotation);
        value.information.block = settingsValue(info, "block", value.information.block);
        value.information.targetBlock = settingsValue(info, "targetBlock", value.information.targetBlock);
        value.information.chunk = settingsValue(info, "chunk", value.information.chunk);
        value.information.slimeChunk = settingsValue(info, "slimeChunk", value.information.slimeChunk);
        value.information.speed = settingsValue(info, "speed", value.information.speed);
        value.information.horizontalSpeed = settingsValue(info, "horizontalSpeed", value.information.horizontalSpeed);
        value.information.verticalSpeed = settingsValue(info, "verticalSpeed", value.information.verticalSpeed);
        value.information.time = settingsValue(info, "time", value.information.time);
        value.information.realTime = settingsValue(info, "realTime", value.information.realTime);
        value.information.realTimeDate = settingsValue(info, "realTimeDate", value.information.realTimeDate);
        value.information.weather = settingsValue(info, "weather", value.information.weather);
        value.information.moon = settingsValue(info, "moon", value.information.moon);
        if (info.contains("lineOrder") && info.at("lineOrder").is_array()) {
            value.information.lineOrder.clear();
            for (auto const& item : info.at("lineOrder"))
                if (item.is_string()) value.information.lineOrder.push_back(item.get<std::string>());
        }
    }
    if (data.contains("visuals") && data.at("visuals").is_object()) {
        auto const& visuals = data.at("visuals");
        value.visuals.hideOffhand = settingsValue(visuals, "hideOffhand", value.visuals.hideOffhand);
        value.visuals.hideEffects = settingsValue(visuals, "hideEffects", value.visuals.hideEffects);
        value.visuals.connectedTextures = settingsValue(visuals, "connectedTextures", value.visuals.connectedTextures);
        value.visuals.connectedCorners = settingsValue(visuals, "connectedCorners", value.visuals.connectedCorners);
        value.visuals.connectedPaneCorners = settingsValue(visuals, "connectedPaneCorners", value.visuals.connectedPaneCorners);
        value.visuals.blockHighlight = settingsValue(visuals, "blockHighlight", value.visuals.blockHighlight);
        value.visuals.highlightThroughWalls = settingsValue(visuals, "highlightThroughWalls", value.visuals.highlightThroughWalls);
        auto highlightColor = settingsValue(visuals, "highlightColor", std::string("rainbow"));
        for (size_t i = 0; i < visuals::highlight::lookNames.size(); ++i)
            if (visuals::highlight::lookNames[i] == highlightColor) value.visuals.highlightColor = static_cast<visuals::highlight::Look>(i);
        value.visuals.highlightStrength = settingsValue(visuals, "highlightStrength", value.visuals.highlightStrength);
        if (visuals.contains("highlightBlocks") && visuals.at("highlightBlocks").is_array()) {
            value.visuals.highlightBlocks.clear();
            for (auto const& item : visuals.at("highlightBlocks"))
                if (item.is_object() && item.contains("name") && item.at("name").is_string())
                    value.visuals.highlightBlocks.push_back({item.at("name").get<std::string>(), settingsValue(item, "color", 0)});
            visuals::highlight::normalize(value.visuals.highlightBlocks);
        }
        value.visuals.entityHighlight = settingsValue(visuals, "entityHighlight", value.visuals.entityHighlight);
        value.visuals.entityThroughWalls = settingsValue(visuals, "entityThroughWalls", value.visuals.entityThroughWalls);
        auto entityColor = settingsValue(visuals, "entityHighlightColor", std::string("rainbow"));
        for (size_t i = 0; i < visuals::highlight::lookNames.size(); ++i)
            if (visuals::highlight::lookNames[i] == entityColor) value.visuals.entityHighlightColor = static_cast<visuals::highlight::Look>(i);
        if (visuals.contains("highlightEntities") && visuals.at("highlightEntities").is_array()) {
            value.visuals.highlightEntities.clear();
            for (auto const& item : visuals.at("highlightEntities"))
                if (item.is_string()) value.visuals.highlightEntities.push_back(item.get<std::string>());
            visuals::entity_highlight::normalize(value.visuals.highlightEntities);
        }
        value.visuals.skipServerPacks = settingsValue(visuals, "skipServerPacks", value.visuals.skipServerPacks);
        value.visuals.hideWeather = settingsValue(visuals, "hideWeather", value.visuals.hideWeather);
        value.visuals.hideParticles = settingsValue(visuals, "hideParticles", value.visuals.hideParticles);
        value.visuals.hideNausea = settingsValue(visuals, "hideNausea", value.visuals.hideNausea);
        value.visuals.hideWater = settingsValue(visuals, "hideWater", value.visuals.hideWater);
        value.visuals.hideLava = settingsValue(visuals, "hideLava", value.visuals.hideLava);
        value.visuals.hidePowderSnow = settingsValue(visuals, "hidePowderSnow", value.visuals.hidePowderSnow);
        value.visuals.hideDistanceFog = settingsValue(visuals, "hideDistanceFog", value.visuals.hideDistanceFog);
        value.visuals.hidePortal = settingsValue(visuals, "hidePortal", value.visuals.hidePortal);
    }
    if (data.contains("overlays") && data.at("overlays").is_object()) {
        auto const& overlays = data.at("overlays");
        value.overlays.chunkBorders = settingsValue(overlays, "chunkBorders", value.overlays.chunkBorders);
        value.overlays.simulated = settingsValue(overlays, "simulated", value.overlays.simulated);
        value.overlays.simulatedOthers = settingsValue(overlays, "simulatedOthers", value.overlays.simulatedOthers);
        value.overlays.hitboxes = settingsValue(overlays, "hitboxes", value.overlays.hitboxes);
        value.overlays.shapes = settingsValue(overlays, "shapes", value.overlays.shapes);
        value.overlays.shapesShared = settingsValue(overlays, "shapesShared", value.overlays.shapesShared);
        value.overlays.shapesMine = settingsValue(overlays, "shapesMine", value.overlays.shapesMine);
        value.overlays.light = settingsValue(overlays, "light", value.overlays.light);
        // Older files had a sky-light switch instead of the value choice.
        auto lightValue = settingsValue(overlays, "lightValue", std::string(settingsValue(overlays, "skyLight", false) ? "sky" : "block"));
        for (size_t i = 0; i < overlay::lightValueNames.size(); ++i)
            if (overlay::lightValueNames[i] == lightValue) value.overlays.lightValue = static_cast<overlay::LightValue>(i);
        value.overlays.lightRange = settingsValue(overlays, "lightRange", value.overlays.lightRange);
        value.overlays.redstone = settingsValue(overlays, "redstone", value.overlays.redstone);
        value.overlays.redstoneRange = settingsValue(overlays, "redstoneRange", value.overlays.redstoneRange);
        auto lightFacing = settingsValue(overlays, "lightFacing", std::string("view"));
        for (size_t i = 0; i < overlay::lightFacingNames.size(); ++i)
            if (overlay::lightFacingNames[i] == lightFacing) value.overlays.lightFacing = static_cast<overlay::LightFacing>(i);
        value.overlays.hitboxDistance = settingsValue(overlays, "hitboxDistance", value.overlays.hitboxDistance);
    }
    if (data.contains("bindings") && data.at("bindings").is_object()) {
        auto const& bindings = data.at("bindings");
        // Older files stored chords sorted by code; press order was lost.
        bool const ordered = settingsValue(data, "orderedBindings", false);
        // A stored chord, or nothing for an absent, null or invalid entry.
        auto const storedChord = [&](std::string_view id, input::Behavior behavior) -> std::optional<input::Chord> {
            auto found = bindings.find(std::string(id));
            if (found == bindings.end() || found->is_null()) return std::nullopt;
            if (!found->is_array() || found->size() > 8) return std::nullopt;
            input::Chord chord;
            int wheels = 0;
            for (auto const& item : *found) {
                if (!item.is_object()) return std::nullopt;
                auto device = settingsValue(item, "device", std::string{});
                int code = settingsValue(item, "code", 0);
                input::Device kind;
                if (device == "key" && code >= 1 && code <= 255) kind = input::Device::Key;
                else if (device == "mouse" && code >= 1 && code <= 5) kind = input::Device::Mouse;
                else if (device == "wheel" && (code == -1 || code == 1)) { kind = input::Device::Wheel; ++wheels; }
                else return std::nullopt;
                chord.push_back({kind, code});
            }
            if (wheels > 1 || (wheels && behavior == input::Behavior::Hold)) return std::nullopt;
            if (!ordered) chord = input::legacyChordOrder(std::move(chord));
            return input::canonicalChord(std::move(chord), behavior);
        };
        // A row's own key (L-472): only a row that takes one keeps it, and only a bound one is kept.
        for (auto const& option : settings::options)
            if (ui::takesRowKey(option))
                if (auto stored = storedChord(option.id, input::Behavior::Press); stored && !stored->empty())
                    value.bindings.rows[option.id] = std::move(*stored);
        for (size_t i = 0; i < input::actions.size(); ++i) {
            auto found = storedChord(input::actions[i].id, input::actions[i].behavior);
            if (!found) continue;
            auto stored = std::move(*found);
            // An empty settings binding would lock the screen shut; treat it
            // as absent so the default key applies.
            if (stored.empty() && i == static_cast<size_t>(input::Action::Settings)) continue;
            value.bindings[i] = std::move(stored);
        }
    }
    if (data.contains("camera") && data.at("camera").is_object()) {
        auto const& camera = data.at("camera");
        value.camera.freelookToggle = settingsValue(camera, "freelookToggle", value.camera.freelookToggle);
        value.camera.freelookStartPerspective = settingsValue(camera, "freelookStartPerspective", value.camera.freelookStartPerspective);
        value.camera.freeCameraToggle = settingsValue(camera, "freeCameraToggle", value.camera.freeCameraToggle);
        value.camera.freeCameraWorldFixed = settingsValue(camera, "freeCameraWorldFixed", value.camera.freeCameraWorldFixed);
        value.camera.freeCameraLeaveOnHit = settingsValue(camera, "freeCameraLeaveOnHit", value.camera.freeCameraLeaveOnHit);
        value.camera.freeCameraHide = settingsValue(camera, "freeCameraHide", value.camera.freeCameraHide);
        value.camera.freeCameraUndergroundHold = settingsValue(camera, "freeCameraUndergroundHold", value.camera.freeCameraUndergroundHold);
        value.camera.freeCameraSpeed = settingsValue(camera, "freeCameraSpeed", value.camera.freeCameraSpeed);
        value.camera.zoomToggle = settingsValue(camera, "zoomToggle", value.camera.zoomToggle);
        value.camera.magnification = settingsValue(camera, "magnification", value.camera.magnification);
        value.camera.zoomWideAngle = settingsValue(camera, "zoomWideAngle", value.camera.zoomWideAngle);
        value.camera.zoomResetOnRelease = settingsValue(camera, "zoomResetOnRelease", value.camera.zoomResetOnRelease);
        value.camera.showMagnification = settingsValue(camera, "showMagnification", value.camera.showMagnification);
        value.camera.smoothCamera = settingsValue(camera, "smoothCamera", value.camera.smoothCamera);
        value.camera.smoothness = settingsValue(camera, "smoothness", value.camera.smoothness);
        value.camera.flightSmoothness = settingsValue(camera, "flightSmoothness", value.camera.flightSmoothness);
        value.camera.smoothCameraZoom = settingsValue(camera, "smoothCameraZoom", value.camera.smoothCameraZoom);
        value.camera.zoomSmoothness = settingsValue(camera, "zoomSmoothness", value.camera.zoomSmoothness);
        // Before the switch became 0 % (night/L-435 only), an off switch kept a strength.
        if (!settingsValue(camera, "smoothZoom", true)) value.camera.zoomSmoothness = 0;
    }
    if (data.contains("map") && data.at("map").is_object()) {
        auto const& map = data.at("map");
        value.map.minimap = settingsValue(map, "minimap", value.map.minimap);
        // "zoom" was an index into 32/64/128/256/512 before the finer steps.
        if (map.contains("range")) value.map.zoom = map::zoomIndexFor(settingsValue(map, "range", 128));
        else if (map.contains("zoom"))
            value.map.zoom = map::zoomIndexFor(32 << std::clamp(settingsValue(map, "zoom", 2), 0, 4));
        value.map.rotate = settingsValue(map, "rotate", value.map.rotate);
        value.map.round = settingsValue(map, "round", value.map.round);
        value.map.caveView = std::clamp(settingsValue(map, "caveView", value.map.caveView), 0, 2);
        value.map.netherView = std::clamp(settingsValue(map, "netherView", value.map.netherView), 0, 3);
        value.map.coordinates = settingsValue(map, "coordinates", value.map.coordinates);
        value.map.biome = settingsValue(map, "biome", value.map.biome);
        value.map.chunk = settingsValue(map, "chunk", value.map.chunk);
        value.map.scaledCoordinates = settingsValue(map, "scaledCoordinates", value.map.scaledCoordinates);
        value.map.compass = settingsValue(map, "compass", value.map.compass);
        value.map.debugHide = settingsValue(map, "debugHide", value.map.debugHide);
        // Before L-297 one switch hid the marks on the minimap ("minimapLayers",
        // before L-295 the waypoints' "waypointsMinimap"); off means the world
        // map only.
        bool marksOnMinimap = settingsValue(map, "minimapLayers", settingsValue(map, "waypointsMinimap", true));
        value.map.marksShownOn = settingsValue(map, "marksShownOn", marksOnMinimap ? value.map.marksShownOn : 1);
        value.map.mapMarks = settingsValue(map, "mapMarks", value.map.mapMarks);
        value.map.radarShownOn = settingsValue(map, "radarShownOn", value.map.radarShownOn);
        value.map.slimeShownOn = settingsValue(map, "slimeShownOn", value.map.slimeShownOn);
        value.map.mapSimulated = settingsValue(map, "mapSimulated", value.map.mapSimulated);
        value.map.simulatedShownOn = settingsValue(map, "simulatedShownOn", value.map.simulatedShownOn);
        value.map.radar = settingsValue(map, "radar", value.map.radar);
        value.map.radarPlayers = settingsValue(map, "radarPlayers", value.map.radarPlayers);
        value.map.radarHostile = settingsValue(map, "radarHostile", value.map.radarHostile);
        value.map.radarPassive = settingsValue(map, "radarPassive", value.map.radarPassive);
        value.map.radarItems = settingsValue(map, "radarItems", value.map.radarItems);
        value.map.radarInvisible = settingsValue(map, "radarInvisible", value.map.radarInvisible);
        value.map.radarNames = settingsValue(map, "radarNames", value.map.radarNames);
        value.map.radarEdge = settingsValue(map, "radarEdge", value.map.radarEdge);
        value.map.radarMarkSize = settingsValue(map, "radarMarkSizePercent", value.map.radarMarkSize);
        value.map.radarKindOutline = settingsValue(map, "radarKindOutline", value.map.radarKindOutline);
        value.map.waypoints = settingsValue(map, "waypoints", value.map.waypoints);
        // A switch (L-471). Between two builds it held three values, read as on or off.
        if (auto world = map.find("waypointsWorld"); world != map.end()) {
            if (world->is_boolean()) value.map.waypointsWorld = world->get<bool>();
            else if (int saved = settingsValue(map, "waypointsWorld", -1); saved >= 0)
                value.map.waypointsWorld = map::worldMarkersOn(saved);
        }
        value.map.waypointsShared = settingsValue(map, "waypointsShared", value.map.waypointsShared);
        value.map.waypointsMine = settingsValue(map, "waypointsMine", value.map.waypointsMine);
        value.map.waypointBeam = settingsValue(map, "waypointBeam", value.map.waypointBeam);
        value.map.waypointMeasure = settingsValue(map, "waypointMeasure", value.map.waypointMeasure);
        value.map.waypointDistance = settingsValue(map, "waypointDistance", value.map.waypointDistance);
        value.map.waypointsDeath = settingsValue(map, "waypointsDeath", value.map.waypointsDeath);
        value.map.waypointsDeathTemporary = settingsValue(map, "waypointsDeathTemporary", value.map.waypointsDeathTemporary);
        value.map.waypointsCrossScale = settingsValue(map, "waypointsCrossScale", value.map.waypointsCrossScale);
        value.map.waypointArrival = settingsValue(map, "waypointArrival", value.map.waypointArrival);
        value.map.worldMap = settingsValue(map, "worldMap", value.map.worldMap);
        value.map.worldMapNetherAuto = settingsValue(map, "worldMapNetherAuto", value.map.worldMapNetherAuto);
        value.map.worldMapPanel = settingsValue(map, "worldMapPanel", value.map.worldMapPanel);
        value.map.seedLink = settingsValue(map, "seedLink", value.map.seedLink);
        value.map.seedSite = settingsValue(map, "seedSite", value.map.seedSite);
        value.map.worldMapNames = settingsValue(map, "worldMapNames", value.map.worldMapNames);
        value.map.sharedMap = settingsValue(map, "sharedMap", value.map.sharedMap);
        value.map.radarFaces = settingsValue(map, "radarFaces", value.map.radarFaces);
        value.map.worldMapWaypoints = settingsValue(map, "worldMapWaypoints", value.map.worldMapWaypoints);
        value.map.worldMapSchematics = settingsValue(map, "worldMapSchematics", value.map.worldMapSchematics);
        value.map.worldMapShapes = settingsValue(map, "worldMapShapes", value.map.worldMapShapes);
        value.map.worldMapSlime = settingsValue(map, "worldMapSlime", value.map.worldMapSlime);
        value.map.worldMapList = std::clamp(settingsValue(map, "worldMapList", value.map.worldMapList), 0, 3);
    }
    if (data.contains("schematic") && data.at("schematic").is_object()) {
        auto const& schematic = data.at("schematic");
        value.schematic.enabled = settingsValue(schematic, "enabled", value.schematic.enabled);
        value.schematic.hud = settingsValue(schematic, "hud", value.schematic.hud);
        value.schematic.shared = settingsValue(schematic, "shared", value.schematic.shared);
        value.schematic.mine = settingsValue(schematic, "mine", value.schematic.mine);
        value.schematic.planMaterials = settingsValue(schematic, "planMaterials", value.schematic.planMaterials);
        value.schematic.hudVerify = settingsValue(schematic, "hudVerify", value.schematic.hudVerify);
        value.schematic.hudMaterials = settingsValue(schematic, "hudMaterials", value.schematic.hudMaterials);
        value.schematic.menuBackground = settingsValue(schematic, "menuBackground", value.schematic.menuBackground);
        // Builds of 2026-10-15 saved a choice: 0 strong, 1 weak, 2 none.
        if (int choice = settingsValue(schematic, "ghostTint", -1); choice >= 0 && choice <= 2)
            value.schematic.ghostTint = std::array{100, 40, 0}[static_cast<size_t>(choice)];
        value.schematic.ghostTint = settingsValue(schematic, "ghostTintPercent", value.schematic.ghostTint);
        // Before L-424 the width was a choice: 0 thin, 1 normal, 2 thick, 3 none.
        if (schematic.contains("ghostLines"))
            value.schematic.ghostLineWidth = std::array{1, 2, 3, 0}[static_cast<size_t>(std::clamp(settingsValue(schematic, "ghostLines", 1), 0, 3))];
        value.schematic.ghostLineWidth = settingsValue(schematic, "ghostLineWidth", value.schematic.ghostLineWidth);
        value.schematic.ghostSize = settingsValue(schematic, "ghostSizePercent", value.schematic.ghostSize);
        value.schematic.ghostOpacity = settingsValue(schematic, "ghostOpacityPercent", value.schematic.ghostOpacity);
        value.schematic.menuSmall = settingsValue(schematic, "menuSmall", value.schematic.menuSmall);
        value.schematic.repeatAllSteps = settingsValue(schematic, "repeatAllSteps", value.schematic.repeatAllSteps);
        value.schematic.menuReopen = settingsValue(schematic, "menuReopen", value.schematic.menuReopen);
        value.schematic.outlineDistance = settingsValue(schematic, "outlineDistance", value.schematic.outlineDistance);
        value.schematic.mistakeMarks = settingsValue(schematic, "mistakeMarks", value.schematic.mistakeMarks);
        value.schematic.ignoreSignal = settingsValue(schematic, "ignoreSignal", value.schematic.ignoreSignal);
        value.schematic.litAsState = settingsValue(schematic, "litAsState", value.schematic.litAsState);
        value.schematic.ignoreGrowth = settingsValue(schematic, "ignoreGrowth", value.schematic.ignoreGrowth);
        value.schematic.ignoreBlockEntities = settingsValue(schematic, "ignoreBlockEntities", value.schematic.ignoreBlockEntities);
        value.schematic.placementAssist = settingsValue(schematic, "placementAssist", value.schematic.placementAssist);
        value.schematic.ignoreSignText = settingsValue(schematic, "ignoreSignText", value.schematic.ignoreSignText);
    }
    if (data.contains("lighting") && data.at("lighting").is_object()) {
        value.lighting.nightVision = settingsValue(data.at("lighting"), "nightVision", value.lighting.nightVision);
        value.lighting.nightVisionEven = settingsValue(data.at("lighting"), "nightVisionEven", value.lighting.nightVisionEven);
    }
    if (data.contains("inspection") && data.at("inspection").is_object()) {
        value.inspection.containerPreviews = settingsValue(data.at("inspection"), "containerPreviews", value.inspection.containerPreviews);
        value.inspection.itemTooltip = settingsValue(data.at("inspection"), "itemTooltip", value.inspection.itemTooltip);
        value.inspection.durability = settingsValue(data.at("inspection"), "durability", value.inspection.durability);
        value.inspection.foodValues = settingsValue(data.at("inspection"), "foodValues", value.inspection.foodValues);
        value.inspection.workPenalty = settingsValue(data.at("inspection"), "workPenalty", value.inspection.workPenalty);
        value.inspection.itemDetails = settingsValue(data.at("inspection"), "itemDetails", value.inspection.itemDetails);
        // Both were part of Item details until the split (L-319): a file from before it keeps what it showed.
        value.inspection.itemDetailsStew = settingsValue(data.at("inspection"), "itemDetailsStew", value.inspection.itemDetails);
        value.inspection.itemDetailsId = settingsValue(data.at("inspection"), "itemDetailsId", value.inspection.itemDetails);
        value.inspection.itemDetailsTags = settingsValue(data.at("inspection"), "itemDetailsTags", value.inspection.itemDetailsTags);
        value.inspection.itemDetailsNbt = settingsValue(data.at("inspection"), "itemDetailsNbt", value.inspection.itemDetailsNbt);
        value.inspection.lockedTrades = settingsValue(data.at("inspection"), "lockedTrades", value.inspection.lockedTrades);
        value.inspection.englishSearch = settingsValue(data.at("inspection"), "englishSearch", value.inspection.englishSearch);
        value.inspection.shulkerPreviews = settingsValue(data.at("inspection"), "shulkerPreviews", value.inspection.shulkerPreviews);
        value.inspection.bundlePreviews = settingsValue(data.at("inspection"), "bundlePreviews", value.inspection.bundlePreviews);
        value.inspection.shulkerSlotItem = settingsValue(data.at("inspection"), "shulkerSlotItem", value.inspection.shulkerSlotItem);
        value.inspection.shulkerFullness = settingsValue(data.at("inspection"), "shulkerFullness", value.inspection.shulkerFullness);
        // An older file's two "Show empty" switches: empty ones stay hidden if either kind hid them.
        bool const emptyShulker = settingsValue(data.at("inspection"), "emptyShulkerPreviews", value.inspection.emptyPreviews);
        bool const emptyBundle = settingsValue(data.at("inspection"), "emptyBundlePreviews", value.inspection.emptyPreviews);
        value.inspection.emptyPreviews = settingsValue(data.at("inspection"), "emptyPreviews", emptyShulker && emptyBundle);
    }
    if (data.contains("inventory") && data.at("inventory").is_object()) {
        value.inventory.sorting = settingsValue(data.at("inventory"), "sorting", value.inventory.sorting);
        value.inventory.repeatTrades = settingsValue(data.at("inventory"), "repeatTrades", value.inventory.repeatTrades);
        value.inventory.offhandSwap = settingsValue(data.at("inventory"), "offhandSwap", value.inventory.offhandSwap);
        value.inventory.deathRestore = settingsValue(data.at("inventory"), "deathRestore", value.inventory.deathRestore);
        value.inventory.recipes = settingsValue(data.at("inventory"), "recipes", value.inventory.recipes);
        value.inventory.recipesFavorites = settingsValue(data.at("inventory"), "recipesFavorites", value.inventory.recipesFavorites);
        value.inventory.plan = settingsValue(data.at("inventory"), "plan", value.inventory.plan);
        value.inventory.stores = settingsValue(data.at("inventory"), "stores", value.inventory.stores);
        value.inventory.storeMarks = settingsValue(data.at("inventory"), "storeMarks", value.inventory.storeMarks);
        value.inventory.searchHighlight = settingsValue(data.at("inventory"), "searchHighlight", value.inventory.searchHighlight);
        value.inventory.recipesBackdrop = settingsValue(data.at("inventory"), "recipesBackdrop", value.inventory.recipesBackdrop);
        if (data.at("inventory").contains("bands")) value.inventory.bands = bandsFrom(data.at("inventory").at("bands"), value.inventory.bands);
        value.inventory.massCraft = settingsValue(data.at("inventory"), "massCraft", value.inventory.massCraft);
        value.inventory.massCraftDelay = settingsValue(data.at("inventory"), "massCraftDelay", value.inventory.massCraftDelay);
        value.inventory.deathRestoreAll = settingsValue(data.at("inventory"), "deathRestoreAll", value.inventory.deathRestoreAll);
        value.inventory.enchantOrderAnvil = settingsValue(data.at("inventory"), "enchantOrderAnvil", value.inventory.enchantOrderAnvil);
        value.inventory.enchantOrderAnvilChoose =
            settingsValue(data.at("inventory"), "enchantOrderAnvilChoose", value.inventory.enchantOrderAnvilChoose);
        value.inventory.enchantOrderAnvilMarks =
            settingsValue(data.at("inventory"), "enchantOrderAnvilMarks", value.inventory.enchantOrderAnvilMarks);
        value.inventory.offhandSwapFireworks = settingsValue(data.at("inventory"), "offhandSwapFireworks", value.inventory.offhandSwapFireworks);
        value.inventory.sortContainers = settingsValue(data.at("inventory"), "sortContainers", value.inventory.sortContainers);
        value.inventory.transfer = settingsValue(data.at("inventory"), "transfer", value.inventory.transfer);
        value.inventory.transferWheelOne = settingsValue(data.at("inventory"), "transferWheelOne", value.inventory.transferWheelOne);
        value.inventory.transferWheelStack = settingsValue(data.at("inventory"), "transferWheelStack", value.inventory.transferWheelStack);
        value.inventory.transferDragStack = settingsValue(data.at("inventory"), "transferDragStack", value.inventory.transferDragStack);
        value.inventory.transferDragOne = settingsValue(data.at("inventory"), "transferDragOne", value.inventory.transferDragOne);
        value.inventory.transferWheelMatching = settingsValue(data.at("inventory"), "transferWheelMatching", value.inventory.transferWheelMatching);
        value.inventory.transferWheelAll = settingsValue(data.at("inventory"), "transferWheelAll", value.inventory.transferWheelAll);
        value.inventory.transferClickMatching = settingsValue(data.at("inventory"), "transferClickMatching", value.inventory.transferClickMatching);
        value.inventory.transferClickAll = settingsValue(data.at("inventory"), "transferClickAll", value.inventory.transferClickAll);
        value.inventory.transferDragKeepOne = settingsValue(data.at("inventory"), "transferDragKeepOne", value.inventory.transferDragKeepOne);
        value.inventory.transferCursorMatching = settingsValue(data.at("inventory"), "transferCursorMatching", value.inventory.transferCursorMatching);
        value.inventory.transferDropOne = settingsValue(data.at("inventory"), "transferDropOne", value.inventory.transferDropOne);
        value.inventory.transferDropKeepOne = settingsValue(data.at("inventory"), "transferDropKeepOne", value.inventory.transferDropKeepOne);
        value.inventory.transferDropAll = settingsValue(data.at("inventory"), "transferDropAll", value.inventory.transferDropAll);
        value.inventory.transferDropMatching = settingsValue(data.at("inventory"), "transferDropMatching", value.inventory.transferDropMatching);
        value.inventory.transferDropHovered = settingsValue(data.at("inventory"), "transferDropHovered", value.inventory.transferDropHovered);
        value.inventory.toolSwitch = settingsValue(data.at("inventory"), "toolSwitch", value.inventory.toolSwitch);
        value.inventory.handRestock = settingsValue(data.at("inventory"), "handRestock", value.inventory.handRestock);
        value.inventory.restockFromHotbar = settingsValue(data.at("inventory"), "restockFromHotbar", value.inventory.restockFromHotbar);
        value.inventory.restockOffhand = settingsValue(data.at("inventory"), "restockOffhand", value.inventory.restockOffhand);
        value.inventory.restockShulkerBoxes = settingsValue(data.at("inventory"), "restockShulkerBoxes", value.inventory.restockShulkerBoxes);
        value.inventory.restockBuckets = settingsValue(data.at("inventory"), "restockBuckets", value.inventory.restockBuckets);
        value.inventory.restockThreshold = settingsValue(data.at("inventory"), "restockThreshold", value.inventory.restockThreshold);
        value.inventory.restockOrder = settingsValue(data.at("inventory"), "restockOrder", value.inventory.restockOrder);
        value.inventory.toolSwitchInventory = settingsValue(data.at("inventory"), "toolSwitchInventory", value.inventory.toolSwitchInventory);
        // The on/off option before the drop priority (L-318, never released) meant Silk Touch.
        if (settingsValue(data.at("inventory"), "toolSwitchSilkDrop", false)) value.inventory.toolSwitchDrop = 2;
        value.inventory.toolSwitchDrop = settingsValue(data.at("inventory"), "toolSwitchDrop", value.inventory.toolSwitchDrop);
        value.inventory.weaponSwitch = settingsValue(data.at("inventory"), "weaponSwitch", value.inventory.weaponSwitch);
        value.inventory.weaponSwitchInventory = settingsValue(data.at("inventory"), "weaponSwitchInventory", value.inventory.weaponSwitchInventory);
        value.inventory.toolSwitchSlot = settingsValue(data.at("inventory"), "toolSwitchSlot", value.inventory.toolSwitchSlot);
        value.inventory.weaponSwitchSlot = settingsValue(data.at("inventory"), "weaponSwitchSlot", value.inventory.weaponSwitchSlot);
        value.inventory.fakeOffhand = settingsValue(data.at("inventory"), "fakeOffhand", value.inventory.fakeOffhand);
        value.inventory.fakeOffhandSlot = settingsValue(data.at("inventory"), "fakeOffhandSlot", value.inventory.fakeOffhandSlot);
    }
    if (data.contains("interface") && data.at("interface").is_object()) {
        value.ui.toggleToasts = settingsValue(data.at("interface"), "toggleToasts", value.ui.toggleToasts);
        value.ui.animations = settingsValue(data.at("interface"), "animations", value.ui.animations);
        value.ui.automationStatus = settingsValue(data.at("interface"), "automationStatus", value.ui.automationStatus);
        value.ui.bookPaste = settingsValue(data.at("interface"), "bookPaste", value.ui.bookPaste);
        value.ui.hudRowHeight = settingsValue(data.at("interface"), "hudRowHeight", value.ui.hudRowHeight);
        value.ui.hudBackgroundOpacity = settingsValue(data.at("interface"), "hudBackgroundOpacity", value.ui.hudBackgroundOpacity);
    }
    if (data.contains("hud") && data.at("hud").is_object()) {
        auto const& hud = data.at("hud");
        auto element = [&](char const* key, ui::HudElement& target, ui::HudElementId id) {
            auto found = hud.find(key);
            if (found != hud.end() && found->is_object())
                decodeHudElement(*found, target, ui::defaultHudElement(id));
        };
        element("info", value.hud.info, ui::HudElementId::Info);
        element("target", value.hud.target, ui::HudElementId::Target);
        element("status", value.hud.status, ui::HudElementId::Status);
        element("toast", value.hud.toast, ui::HudElementId::Toast);
        element("magnification", value.hud.magnification, ui::HudElementId::Magnification);
        element("durability", value.hud.durability, ui::HudElementId::Durability);
        element("minimap", value.hud.minimap, ui::HudElementId::Minimap);
        element("schematic", value.hud.schematic, ui::HudElementId::Schematic);
        element("playerList", value.hud.playerList, ui::HudElementId::PlayerList);
        element("container", value.hud.container, ui::HudElementId::Container);
        element("inventory", value.hud.inventory, ui::HudElementId::Inventory);
        // A scale saved for the 18-unit slot keeps the grid's size on screen, to the nearest 5 % step as the
        // editor's buttons give (as the minimap's size conversion does).
        if (auto found = hud.find("inventory"); found != hud.end() && found->is_object() && !found->contains("cell")) {
            float const kept = ui::clampHudScale(value.hud.inventory.scale) * information::inventoryHud::slotSizeBefore
                / information::inventoryHud::slotSize;
            value.hud.inventory.scale = ui::clampHudScale(std::round(kept / ui::hudScaleStep) * ui::hudScaleStep);
        }
        element("usedSlots", value.hud.usedSlots, ui::HudElementId::UsedSlots);
        element("offhandSlot", value.hud.offhandSlot, ui::HudElementId::OffhandSlot);
        element("chat", value.hud.chat, ui::HudElementId::Chat);
        element("paperDoll", value.hud.paperDoll, ui::HudElementId::PaperDoll);
        element("scoreboard", value.hud.scoreboard, ui::HudElementId::Scoreboard);
        element("bossBars", value.hud.bossBars, ui::HudElementId::BossBars);
        element("statusEffects", value.hud.statusEffects, ui::HudElementId::StatusEffects);
    }
    // Hide boss bars was a Hide effects choice (on by default inside it)
    // until L-334 made it the boss bars' show value under Game HUD placement.
    // A file from before keeps what it showed: bars hidden only where both
    // were on, with the group on for the boss bars alone if it was off.
    bool noShow = !(data.contains("information") && data.at("information").is_object()
                    && data.at("information").contains("showBossBars"));
    if (noShow && data.contains("visuals") && data.at("visuals").is_object()) {
        auto const& visuals = data.at("visuals");
        if (settingsValue(visuals, "hideEffects", false) && settingsValue(visuals, "hideBossBars", true))
            value.information.hideBossBarsAlone();
    }
    if (data.contains("map") && data.at("map").is_object() && data.at("map").contains("size"))
        value.hud.minimap.scale = Settings::Map::scaleFromLegacySize(value.hud.minimap.scale,
                                                                      settingsValue(data.at("map"), "size", 20.f));
    // L-357: a minimap saved with "Text size" and without the text choice keeps its text about as large.
    if (data.contains("map") && data.at("map").is_object() && data.at("map").contains("textSize")) {
        Json const* minimap = nullptr;
        if (data.contains("hud") && data.at("hud").is_object())
            if (auto found = data.at("hud").find("minimap"); found != data.at("hud").end() && found->is_object()) minimap = &*found;
        if (!minimap || !minimap->contains("standardText"))
            value.hud.minimap.standardText = map::standardTextNearer(value.hud.minimap.scale,
                                                                     settingsValue(data.at("map"), "textSize", 100.f));
    }
    // L-457: a minimap saved when its side at 100 % was a fifth of the screen's height.
    {
        Json const* map = data.contains("map") && data.at("map").is_object() ? &data.at("map") : nullptr;
        bool const sized = data.contains("hud") && data.at("hud").is_object() && data.at("hud").contains("minimap");
        if ((map || sized) && !(map && map->contains("side"))) {
            bool const ranged = map && (map->contains("range") || map->contains("zoom"));
            float const before = ui::clampHudScale(value.hud.minimap.scale);
            auto const resized = Settings::Map::fromSmallerSide(
                value.hud.minimap.scale, ranged ? map::blocksAcross(value.map.zoom) : Settings::Map::blocksBefore);
            // Text that followed the old scale keeps about its size: the nearer of the two choices, as L-357's.
            if (!value.hud.minimap.standardText && resized.scale != before)
                value.hud.minimap.standardText = std::abs(100 - before) < std::abs(resized.scale - before);
            value.hud.minimap.scale = resized.scale, value.map.zoom = resized.zoom;
        }
    }
    value.normalize();
    return value;
}
Settings readSettings(std::filesystem::path const& path, bool* recovered) {
    if (recovered) *recovered = false;
    auto text = read(path);
    // Anything decodeSettings rejects (bad JSON, a future version, an unknown
    // stored name) is kept aside: saving defaults over it would lose it.
    try { return decodeSettings(text); }
    catch (std::exception const&) {
        preserveBroken(path);
        if (recovered) *recovered = true;
        writeSettings(path, Settings{});
        return {};
    }
}
void writeSettings(std::filesystem::path const& path, Settings const& settings) {
    auto normalized = settings;
    normalized.normalize();
    auto data = std::filesystem::exists(path) ? parse(read(path)) : Json::object();
    // Retain unknown keys when adding settings in a later development build.
    data.merge_patch(encode(normalized));
    auto temporary = path;
    temporary += ".tmp";
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    try {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.exceptions(std::ios::badbit | std::ios::failbit);
        stream << data.dump(4) << '\n';
        stream.flush();
        stream.close();
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Replacing settings");
#else
        std::filesystem::rename(temporary, path);
#endif
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}
}
