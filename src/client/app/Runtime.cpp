#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/information/ChatPosition.h"
#include "features/information/ScoreboardPosition.h"
#include "features/information/BossBarPosition.h"
#include "app/ClientTasks.h"
#include "app/ClientThread.h"
#include "app/FrameStages.h"
#include "app/StopEach.h"
#ifdef LAMIUM_FEATURE_SKIP
#include <filesystem>
#include <fstream>
#include <set>
#endif
#include "features/interaction/PermanentSneak.h"
#include "features/research/ResearchTrace.h"
#include "features/research/WorldProbe.h"
#include "features/research/RecipeTrace.h"
#include "features/research/CraftTrace.h"
#include "features/research/ItemScreenProbe.h"
#include "features/recipes/RecipeService.h"
#include "features/schematic/PlanHandOver.h"
#include "features/recipes/ItemList.h"
#include "features/recipes/RecipePlace.h"
#include "features/recipes/RecipePlaces.h"
#include "features/recipes/RecipeState.h"
#include "features/schematic/BlendQueueProbe.h"
#include "features/schematic/GhostProbe.h"
#include "features/schematic/GhostRenderer.h"
#include "features/schematic/GhostPick.h"
#include "features/schematic/SchematicActions.h"
#include "features/map/PlayerLocationTrace.h"
#include "features/information/SpawnAreaTrace.h"
#include "features/inspection/render/IconTrace.h"
#include "features/research/RepeatTradeTrace.h"
#include "features/research/LanguageTrace.h"
#include "features/interaction/InventoryMoveTrace.h"
#include "features/visuals/ConnectedTexturesHooks.h"
#include "features/visuals/BlockHighlightHooks.h"
#include "features/inventory/EnchantOrderGame.h"
#include "features/visuals/ServerPacks.h"
#include "features/inspection/LockedTrades.h"
#include "features/inspection/EnglishSearch.h"
#include "features/interaction/EdgeGuard.h"
#include "features/interaction/SneakPlacement.h"
#include "features/schematic/PlacementAssist.h"
#include "features/interaction/ToolGuard.h"
#include "features/interaction/MiningSessionHooks.h"
#include "features/interaction/SwiftPlacementHooks.h"
#include "features/inventory/DeathRestore.h"
#include "features/interaction/ElytraSwap.h"
#include "features/camera/FreeCameraHide.h"
#include "features/interaction/PeriodicInput.h"
#include "features/interaction/AutomationTrace.h"
#include "features/camera/CameraSessions.h"
#include "features/camera/CameraTrace.h"
#include "features/lighting/NightVision.h"
#include "features/inspection/Inspection.h"
#include "features/inventory/Inventory.h"
#include "features/inventory/RepeatTrades.h"
#include "features/inventory/game/DesyncProbe.h"
#include "features/inventory/game/LegacyFlowTrace.h"
#include "features/inventory/ToolSwitch.h"
#include "features/inventory/WeaponSwitch.h"
#include "features/inventory/BookPaste.h"
#include "features/inventory/FakeOffhand.h"
#include "features/inventory/FakeOffhandTrace.h"
#include "features/information/FrameTiming.h"
#include "features/information/ContainerLook.h"
#include "features/information/ServerContents.h"
#include "features/information/ServerLink.h"
#include "features/information/ServerPerformance.h"
#include "features/information/TargetInfo.h"
#include "features/map/Minimap.h"
#include "features/sharing/SharedLink.h"
#include "features/map/WaypointSession.h"
#include "features/map/MapStore.h"
#include "features/map/SharedMapSession.h"
#include "features/map/WaypointMarkers.h"
#include "features/interaction/BreakingRestriction.h"
#include "features/interaction/PlacementRestriction.h"
#include "features/interaction/PlacementTrace.h"
#include "features/visuals/HideOffhand.h"
#include "features/visuals/HideEffects.h"
#include "features/information/DebugVanillaHud.h"
#include "features/information/StatusEffectsVanilla.h"
#include "input/CustomInput.h"
#include "overlay/WorldOverlay.h"
#include "ui/SettingsScreen.h"
#include "settings/SettingsStore.h"
#include "server/Management.h"
#include "server/ServerSide.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/io/FileSink.h"
#include "ll/api/io/PatternFormatter.h"
#include "ll/api/io/RotatePolicy.h"

namespace lamium {
Runtime& Runtime::instance() { static Runtime value; return value; }
bool Runtime::load() {
    try {
        ll::io::RotatePolicy rotation;
        rotation.maxFileSize = 4 * 1024 * 1024;
        rotation.maxFiles = 7;
        rotation.totalSizeCap = 32 * 1024 * 1024;
        rotation.compress = false;
        auto sink = std::make_shared<ll::io::FileSink>(
            mod.getModDir() / "logs" / "lamium.log",
            ll::makePolymorphic<ll::io::PatternFormatter>("[{3:.3%F %T.} {2}][{1}] {0}", false), rotation);
        sink->setFlushLevel(ll::io::LogLevel::Info);
        mod.getLogger().setSink("lamium_file", std::move(sink));
    } catch (std::exception const& error) {
        mod.getLogger().warn("Could not create Lamium log: {}", error.what());
    }
    auto path = mod.getConfigDir() / "settings.json";
    bool recovered = false;
    try {
        if (std::filesystem::exists(path)) settings = readSettings(path, &recovered);
        else writeSettings(path, settings);
    } catch (std::exception const& error) {
        mod.getLogger().error("Settings load failed: {}; changes stay unsaved this session", error.what());
        settings = {};
        writable = false;
    }
    if (recovered) mod.getLogger().warn("Unreadable settings moved to settings.json.broken; loaded defaults");
    settings.normalize();
    published.store(std::make_shared<Settings const>(settings));
    // These capture the client's button handlers as they are registered, which
    // happens between load and enable; started later they never see them.
    try { interaction::periodic::start(); }
    catch (std::exception const& error) {
        mod.getLogger().warn("Periodic input unavailable: {}", error.what());
    }
    try { interaction::automationTrace::start(); }
    catch (std::exception const& error) {
        mod.getLogger().warn("Automation diagnostics unavailable: {}", error.what());
    }
    CameraSessions::instance().configure(settings);
    NightVision::instance().configure(settings.lighting.nightVision, settings.lighting.nightVisionEven);
    inventory::fakeOffhand::configure(settings);
    visuals::effects::configure(settings);
    return true;
}
namespace {
// Every client feature started by enable(), in start order; they stop in
// reverse. Critical startup failures roll back the foundation; adapters with
// an optional capability can fail independently behind their gate.
struct Feature {
    char const* name;
    bool (*start)();
    void (*stop)();
    capabilities::Id optionalCapability = capabilities::Id::Count;
};
template <auto Start>
bool started() { Start(); return true; }
void stopFailed(Feature const& row, char const* reason) {
    Runtime::instance().self().getLogger().error("{} could not stop: {}", row.name, reason);
}
Feature const features[] = {
    // Lamium's queue to the client thread; the features below post to it.
    {"Client tasks", clientTasks::start, clientTasks::stop},
    // Installed before Camera, in the order the shared hook list used.
    {"Camera diagnostics", started<camera::trace::start>, camera::trace::stop},
    {"Camera", [] { return CameraSessions::instance().start(); }, [] { CameraSessions::instance().stop(); }},
    {"Lighting", [] { return NightVision::instance().start(); }, [] { NightVision::instance().stop(); }, capabilities::Id::NightVision},
    {"Inspection", inspection::start, inspection::stop},
    {"Locked trades", inspection::lockedTrades::start, inspection::lockedTrades::stop},
    {"English search", inspection::englishSearch::start, inspection::englishSearch::stop},
    {"Inventory", inventory::start, inventory::stop},
    {"Repeated trading", inventory::repeatTrades::start, inventory::repeatTrades::stop, capabilities::Id::RepeatedTrades},
    {"Enchantment order", inventory::enchantOrder::game::start, inventory::enchantOrder::game::stop},
    {"Settings screen", started<ui::start>, ui::stop},
    {"Custom input", started<input::startCustomInput>, input::stopCustomInput},
    {"World overlay", started<overlay::start>, overlay::stop},
    {"Offhand visibility", started<visuals::start>, visuals::stop},
    {"FreeCamera hiding", started<camera::freeCameraHide::start>, camera::freeCameraHide::stop},
    {"Connected Textures", visuals::connected::start, visuals::connected::stop, capabilities::Id::ConnectedTextures},
    {"Block highlight", visuals::highlight::start, visuals::highlight::stop, capabilities::Id::BlockHighlight},
    {"Server resource packs", visuals::serverPacks::start, visuals::serverPacks::stop, capabilities::Id::SkipServerPacks},
    {"Tool Switch", started<inventory::tools::start>, inventory::tools::stop},
    {"Weapon Switch", started<inventory::weapons::start>, inventory::weapons::stop},
    {"Death layout", started<inventory::death::start>, inventory::death::stop},
    {"Fake offhand", started<inventory::fakeOffhand::start>, inventory::fakeOffhand::stop},
    {"Fake offhand diagnostics", started<inventory::fakeOffhand::startTrace>, inventory::fakeOffhand::stopTrace},
    {"Frame timing", started<information::startFrameTiming>, information::stopFrameTiming},
    {"Frame profile diagnostics", started<stages::start>, stages::stop},
    {"Target icons", started<information::startTargetIcons>, information::stopTargetIcons},
    {"Server side", [] { server::start(true); server::management::start(); return true; }, [] { server::management::stop(); server::stop(); }},
    {"Server link", started<information::serverLink::start>, information::serverLink::stop},
    {"Server performance", started<information::serverPerformance::start>, information::serverPerformance::stop},
    {"Server contents", started<information::serverContents::start>,
        [] { information::containerLook::setHeld(false); information::serverContents::stop(); }},
    {"Minimap", started<map::start>, map::stop},
    {"Shared waypoints, shapes and schematics", started<sharing::start>, sharing::stop},
    {"Waypoints", started<map::waypoints::start>, map::waypoints::stop},
    {"World map store", started<map::store::start>, map::store::stop},
    {"Shared map", started<map::sharedMap::start>, map::sharedMap::stop},
    {"Waypoint markers", started<map::markers::start>, map::markers::stop},
    {"Schematic ghosts", started<schematic::ghosts::start>, schematic::ghosts::stop},
    {"Schematic pick block", started<schematic::ghosts::startPick>, schematic::ghosts::stopPick},
    {"Placement assist", started<schematic::assist::start>, schematic::assist::stop},
    {"Schematic adjust key", started<schematic::actions::startAdjust>, schematic::actions::stopAdjust},
    {"Schematic plan targets", started<schematic::planHandOver::start>, schematic::planHandOver::stop},
    {"Breaking Restriction", started<interaction::breaking::start>, interaction::breaking::stop},
    {"Edge guard", started<interaction::edgeGuard::start>, interaction::edgeGuard::stop},
    {"Sneak placement", started<interaction::sneakPlacement::start>, interaction::sneakPlacement::stop},
    {"Tool Protection", started<interaction::toolGuard::start>, interaction::toolGuard::stop},
    {"Mining session", started<interaction::mining::start>, interaction::mining::stop},
    {"Swift placement", started<interaction::swiftPlacement::start>, interaction::swiftPlacement::stop},
    {"Placement restriction", started<interaction::placement::start>, interaction::placement::stop},
    {"Auto Elytra", started<interaction::elytraSwap::start>, interaction::elytraSwap::stop},
    {"Placement diagnostics", started<interaction::placementTrace::start>, interaction::placementTrace::stop},
    {"Research diagnostics", started<researchTrace::start>, researchTrace::stop},
    {"World probe", started<researchTrace::worldProbe::start>, researchTrace::worldProbe::stop},
    {"Recipe table", started<recipes::service::start>, recipes::service::stop},
    {"Recipe notes", started<recipes::state::start>, recipes::state::stop},
    {"Item list", started<recipes::itemList::start>, recipes::itemList::stop},
    {"Mass Craft", started<recipes::massCraft::start>, recipes::massCraft::stop},
    {"Carried bundles", started<recipes::placesGame::start>, recipes::placesGame::stop},
    {"Recipe table diagnostics", started<researchTrace::recipeTable::start>, researchTrace::recipeTable::stop},
    {"Item screen probe", started<researchTrace::itemScreen::start>, researchTrace::itemScreen::stop},
    {"Repeat trade diagnostics", started<researchTrace::repeatTrade::start>, researchTrace::repeatTrade::stop},
    {"Craft diagnostics", started<researchTrace::craft::start>, researchTrace::craft::stop},
    {"Ghost probe", started<schematic::ghostProbe::start>, schematic::ghostProbe::stop},
    {"Blend queue probe", started<schematic::blendQueueProbe::start>, schematic::blendQueueProbe::stop},
    {"Desync probe", started<inventory::game::desyncProbe::start>, inventory::game::desyncProbe::stop},
    {"Player location diagnostics", started<map::locationTrace::start>, map::locationTrace::stop},
    {"Spawn area diagnostics", started<information::spawnAreaTrace::start>, information::spawnAreaTrace::stop},
    {"Icon diagnostics", started<inspection::iconTrace::start>, inspection::iconTrace::stop},
    {"Inventory move diagnostics", started<interaction::inventoryMoveTrace::start>, interaction::inventoryMoveTrace::stop},
    {"Legacy flow diagnostics", started<inventory::game::legacyFlowTrace::start>, inventory::game::legacyFlowTrace::stop},
    {"Sneak", started<interaction::sneak::start>, interaction::sneak::stop},
    {"Effect visibility", started<visuals::effects::start>, visuals::effects::stop},
    {"Debug View vanilla HUD", started<information::debugVanilla::start>, information::debugVanilla::stop},
    {"Chat position", started<information::chatPosition::start>, information::chatPosition::stop},
    {"Scoreboard position", started<information::scoreboardPosition::start>, information::scoreboardPosition::stop},
    {"Boss bar position", started<information::bossBarPosition::start>, information::bossBarPosition::stop},
    {"Status effects vanilla icons", started<information::statusEffects::start>, information::statusEffects::stop},
    {"Language diagnostics", started<researchTrace::language::start>, researchTrace::language::stop},
    {"Book paste", inventory::bookPaste::start, inventory::bookPaste::stop},
};
}
#ifdef LAMIUM_FEATURE_SKIP
// Diagnostics (Vibrant Visuals regression, 2026-10-11): features named one per
// line in mods/Lamium/skip-features.txt are not started, to narrow down which
// one changes the game without a rebuild. Never in a normal build.
std::set<std::string> skippedFeatures(std::filesystem::path const& file) {
    std::set<std::string> names;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line.front() != '#') names.insert(line);
    }
    return names;
}
#endif
bool Runtime::enable() {
    if (running) return true;
    capabilities::registry().reset();
    captureClientThread();
    mod.getLogger().info("Compatibility: Minecraft {}, LeviLamina {}; loader policy {}.{}.*, minimum patch {}",
        runningGameVersion(),runningLoaderVersion(),capabilities::loaderMajor,capabilities::loaderMinor,capabilities::minimumLoaderPatch);
#ifdef LAMIUM_FEATURE_SKIP
    auto skipped = skippedFeatures(mod.getModDir() / "skip-features.txt");
    [[maybe_unused]] std::size_t skippedCount = 0;
    std::string all;
    for (auto const& feature : features) all += std::string("\n  ") + feature.name;
    mod.getLogger().warn("Feature skip diagnostics: {} skipped; feature names:{}", skipped.size(), all);
#endif
    for (auto feature = std::begin(features); feature != std::end(features); ++feature) {
        if (feature->optionalCapability != capabilities::Id::Count
            && capabilities::registry().status(feature->optionalCapability).runtime.reason == capabilities::Reason::RemovalFailed)
            continue;
#ifdef LAMIUM_FEATURE_SKIP
        if (skipped.contains(feature->name)) {
            mod.getLogger().warn("Skipped feature: {}", feature->name);
            LAMIUM_STAGE_NOTE(Skipped, ++skippedCount);
            continue;
        }
#endif
        bool ok = false;
        std::string reason = "failed";
        try { ok = feature->start(); }
        catch (std::exception const& error) { reason = error.what(); }
        if (ok) continue;
        // These adapters block every mutation through the shared gate and
        // clean up their own partial start. Keep the settings UI available
        // to explain the failure; critical input/render foundations still
        // abort startup through the rollback below.
        if (feature->optionalCapability != capabilities::Id::Count) {
            mod.getLogger().error("{} could not start: {}", feature->name, reason);
            capabilities::fail(feature->optionalCapability,capabilities::Reason::HookUnavailable,reason.c_str());
            try { feature->stop(); }
            catch (...) { capabilities::fail(feature->optionalCapability,capabilities::Reason::RemovalFailed); }
            continue;
        }
        mod.getLogger().error("{} could not start: {}", feature->name, reason);
        // The failed feature may have installed part of itself; stop it too.
        stopEach(std::begin(features), feature + 1, [](Feature const& row) { row.stop(); }, stopFailed);
        return false;
    }
    running = true;
    mod.getLogger().info("Lamium enabled. Configure features and bindings in Lamium Settings (default: L), using Features or Hotkeys.");
    return true;
}
bool Runtime::disable() {
    running = false;
    stopEach(std::begin(features), std::end(features), [](Feature const& row) { row.stop(); }, stopFailed);
    // Started in load(), stopped last (stopEach goes from the end): Fake
    // offhand above still releases through periodic input.
    Feature const loaded[] = {
        {"Periodic input", nullptr, interaction::periodic::stop},
        {"Automation diagnostics", nullptr, interaction::automationTrace::stop},
    };
    stopEach(std::begin(loaded), std::end(loaded), [](Feature const& row) { row.stop(); }, stopFailed);
    return true;
}
bool Runtime::save(Settings value) {
    std::lock_guard lock(settingsMutex);
    value.normalize();
    try {
        if (writable) writeSettings(mod.getConfigDir() / "settings.json", value);
        bool cameraChanged = !(settings.camera == value.camera);
        if (settings.interaction.breaking != value.interaction.breaking
            || settings.interaction.restrictionShape != value.interaction.restrictionShape
            || settings.interaction.restrictionHeight != value.interaction.restrictionHeight) interaction::breaking::reset();
        if (settings.interaction.placement != value.interaction.placement
            || settings.interaction.placementFace != value.interaction.placementFace
            || settings.interaction.restrictionShape != value.interaction.restrictionShape
            || settings.interaction.restrictionHeight != value.interaction.restrictionHeight) interaction::placement::reset();
        if (settings.inventory.repeatTrades != value.inventory.repeatTrades) inventory::repeatTrades::cancel();
        settings = value;
        published.store(std::make_shared<Settings const>(settings));
        if (cameraChanged) CameraSessions::instance().configure(settings);
        NightVision::instance().configure(settings.lighting.nightVision, settings.lighting.nightVisionEven);
        inventory::fakeOffhand::configure(settings);
        visuals::effects::configure(settings);
        return true;
    } catch (std::exception const& error) {
        mod.getLogger().error("Settings save failed: {}", error.what());
        return false;
    }
}
}
LL_REGISTER_MOD(lamium::Runtime, lamium::Runtime::instance());
