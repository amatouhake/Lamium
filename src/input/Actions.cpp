#include "input/Actions.h"
#include "app/Versions.h"
#include "features/interaction/PermanentSneak.h"
#include "features/interaction/PeriodicInput.h"
#include "features/inventory/FakeOffhand.h"
#include "features/inventory/OffhandSwap.h"
#include "input/ToggleAction.h"
#include "settings/Options.h"
#include "features/interaction/BreakingRestriction.h"
#include "features/interaction/ElytraSwap.h"
#include "app/Runtime.h"
#include "ll/api/service/TargetedBedrock.h"
#include "features/camera/CameraSessions.h"
#include "features/information/InfoHud.h"
#include "features/information/TargetCard.h"
#include "features/information/TargetInfo.h"
#include "features/schematic/RayCells.h"
#include "mc/world/level/dimension/Dimension.h"
#include "features/information/PlayerList.h"
#include "features/inventory/Inventory.h"
#include "features/recipes/ItemList.h"
#include "features/recipes/RecipePlace.h"
#include "features/inventory/game/ScreenTracker.h"
#include "features/map/MapView.h"
#include "features/map/Minimap.h"
#include "features/map/WaypointSession.h"
#include "features/map/WaypointMarkers.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/HitResult.h"
#include "ui/SettingsScreen.h"
#include "ui/SettingsRows.h"
#include "ui/Toast.h"
#include "features/schematic/SchematicActions.h"
#include "features/schematic/Selection.h"
#include "ui/Localization.h"
#include "mc/locale/I18n.h"
#include "mc/locale/Localization.h"
#include "ui/KeyLabel.h"
#include "app/Desktop.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/input/KeyboardRemappingLayout.h"
#include "mc/client/options/IOptionRegistry.h"

namespace lamium {
namespace {
// Auto Attack / Auto Use toasts and status name the mode: "Hold", or
// "Fast click (while held)".
std::optional<std::string> autoModeText(Settings const& value, input::Action action) {
    auto attack = input::actions[static_cast<size_t>(action)].feature == "periodicAttack";
    if (!attack && input::actions[static_cast<size_t>(action)].feature != "periodicUse") return std::nullopt;
    return interaction::autoModeText(attack ? value.interaction.attackMode : value.interaction.useMode,
        attack ? value.interaction.attackHeldOnly : value.interaction.useHeldOnly);
}
std::optional<std::string_view> gameHudPartOption(input::Action action) {
    switch (action) {
    case input::Action::ToggleChatPosition: return "information.chatPosition";
    case input::Action::TogglePaperDollPosition: return "information.paperDollPosition";
    case input::Action::ToggleScoreboardPosition: return "information.scoreboardPosition";
    case input::Action::HideBossBars: return "information.bossBarPosition";
    default: return std::nullopt;
    }
}
std::string toggleFeatureName(input::Action action) {
    auto key = ui::toggleToastKey(action);
    auto name = key.empty() ? std::string(input::actions[static_cast<size_t>(action)].feature) : ui::translated(key);
    // A child switch is named under its feature, with the label the settings screen gives it. ASCII between them:
    // another sign changes the font in English and sits low in Japanese.
    // The mode keys are named like the feature's own: "Auto Attack: Hold", not "Auto Attack > Mode: Hold".
    if (action == input::Action::CycleAttackMode || action == input::Action::CycleUseMode) return name;
    for (auto const& option : settings::options)
        if (ui::optionAction(option.id) == action) return name + " > " + ui::splitLabel(ui::translated(option.label)).name;
    return name;
}
bool toggleState(IClientInstance& client, Settings const& value, input::Action action) {
    (void)client;
    if (action == input::Action::BreakingRestriction) return value.interaction.breaking;
    if (action == input::Action::HideWeather) return value.visuals.hideWeather;
    if (action == input::Action::HideParticles) return value.visuals.hideParticles;
    if (action == input::Action::HideNausea) return value.visuals.hideNausea;
    if (action == input::Action::HideWater) return value.visuals.hideWater;
    if (action == input::Action::HideLava) return value.visuals.hideLava;
    if (action == input::Action::HidePowderSnow) return value.visuals.hidePowderSnow;
    if (action == input::Action::HideDistanceFog) return value.visuals.hideDistanceFog;
    if (action == input::Action::HidePortal) return value.visuals.hidePortal;
    if (action == input::Action::ToggleMistakeMarks) return value.schematic.mistakeMarks;
    if (action == input::Action::ToggleIgnoreSignal) return value.schematic.ignoreSignal;
    if (action == input::Action::ToggleLitAsState) return value.schematic.litAsState;
    if (action == input::Action::ToggleIgnoreGrowth) return value.schematic.ignoreGrowth;
    if (action == input::Action::ToggleIgnoreSignText) return value.schematic.ignoreSignText;
    if (action == input::Action::ToggleIgnoreBlockEntities) return value.schematic.ignoreBlockEntities;
    if (action == input::Action::PermanentSneak) return interaction::sneak::armed();
    if (action == input::Action::PermanentSprint) return value.interaction.permanentSprint;
    if (action == input::Action::Zoom) return CameraSessions::instance().wanted(CameraSessions::Session::Zoom);
    if (action == input::Action::Freelook) return CameraSessions::instance().wanted(CameraSessions::Session::Freelook);
    if (action == input::Action::FreeCamera) return CameraSessions::instance().wanted(CameraSessions::Session::FreeCamera);
    // A key on a child switch's row speaks for that switch, not for its feature's.
    for (auto const& option : settings::options)
        if (ui::optionAction(option.id) == action) {
            auto current = option.read(value);
            if (auto state = std::get_if<bool>(&current)) return *state;
        }
    auto id = input::actions[static_cast<size_t>(action)].feature;
    for (auto const& feature : ui::features) {
        if (feature.id != id || feature.toggle.empty()) continue;
        if (auto option = settings::find(feature.toggle)) {
            auto current = option->read(value);
            if (auto state = std::get_if<bool>(&current)) return *state;
        }
    }
    return false;
}
void emitToggleToast(IClientInstance& client, input::Action action, Settings const& value) {
    auto name = toggleFeatureName(action);
    if (auto mode = autoModeText(value, action)) name += ": " + *mode;
    // Only a child's key: the feature's own key is the main switch.
    for (auto const& option : settings::options) {
        if (ui::optionAction(option.id) != action) continue;
        auto pause = ui::rowPause(option.feature,option.id,value);
        if (pause == ui::RowPause::MainSwitch) name += " (" + ui::translated("effectsPaused") + ")";
        // A row that needs another says which one is off (L-468).
        if (pause == ui::RowPause::NeededRow)
            name += " (" + ui::rowNeedNote(*ui::rowNeed(option.id),false,[](std::string_view key) { return ui::translated(key); }) + ")";
    }
    bool on = toggleState(client, value, action);
    auto level = pausedLevel(input::actions[static_cast<size_t>(action)].feature);
    // Each effect has its own paths: a failure in fog must not label particles
    // as stopped, nor a particle failure the fog toggle. The master switch
    // speaks for the effects selected under it.
    if (input::actions[static_cast<size_t>(action)].feature == "hideEffects") {
        using capabilities::Id;
        auto stopped = [](Id id) { return capabilities::registry().status(id).paused(); };
        bool any = false;
        switch (action) {
        case input::Action::HideWeather: any = stopped(Id::HideWeather); break;
        case input::Action::HideParticles: any = stopped(Id::HideParticles); break;
        case input::Action::HideNausea: any = stopped(Id::HideNausea); break;
        case input::Action::HidePortal: any = stopped(Id::HidePortal); break;
        case input::Action::HideWater: case input::Action::HideLava: case input::Action::HideDistanceFog:
            any = stopped(Id::HideFog); break;
        case input::Action::HidePowderSnow: any = stopped(Id::HideFog) || stopped(Id::HideNausea); break;
        default:
            for (auto const& d : capabilities::definitions)
                if (d.feature == "hideEffects" && paused::requested(d.id, value) && stopped(d.id)) any = true;
        }
        level = any ? paused::Level::Partly : paused::Level::No;
    }
    // The same for the game HUD's parts: the chat's toggle speaks for the chat.
    if (input::actions[static_cast<size_t>(action)].feature == "gameHud") {
        using capabilities::Id;
        auto stopped = [](Id id) { return capabilities::registry().status(id).paused(); };
        bool any = false;
        switch (action) {
        default:
            for (auto const& d : capabilities::definitions)
                if (d.feature == "gameHud" && paused::requested(d.id, value) && stopped(d.id)) any = true;
        }
        level = any ? paused::Level::Partly : paused::Level::No;
    }
    if (on && level != paused::Level::No)
        name += " (" + ui::translated(level == paused::Level::Fully ? "paused.full" : "paused.partly") + ")";
    ui::showToggleToast(name, on);
}
}
bool sessionState(std::string_view feature) {
    if (feature == "zoom") return CameraSessions::instance().wanted(CameraSessions::Session::Zoom);
    if (feature == "freelook") return CameraSessions::instance().wanted(CameraSessions::Session::Freelook);
    if (feature == "freecamera") return CameraSessions::instance().wanted(CameraSessions::Session::FreeCamera);
    if (feature == "permanentSneak") return interaction::sneak::armed();
    return false;
}
void toggleSession(IClientInstance& client, std::string_view feature) {
    if (feature == "zoom") CameraSessions::instance().toggleWanted(CameraSessions::Session::Zoom);
    else if (feature == "freelook") CameraSessions::instance().toggleWanted(CameraSessions::Session::Freelook);
    else if (feature == "freecamera") CameraSessions::instance().toggleWanted(CameraSessions::Session::FreeCamera);
    else if (feature == "permanentSneak") interaction::sneak::toggle(client);
}
std::string keyName(IClientInstance& client, int code) {
    auto layout = client.getOptions().getCurrentKeyboardRemapping();
    std::string mapped = layout ? layout->getMappedKeyName(code) : std::to_string(code);
    if (ui::unnamedByGame(mapped))
        if (auto windows = lamium::keyName(code); !windows.empty()) mapped = std::move(windows);
    return ui::keyLabel(code, mapped);
}
std::string bindingChordName(IClientInstance& client, input::Chord const& chord) {
    if (chord.empty()) return ui::translated("unbound");
    std::string result;
    for (auto token : chord) {
        if (!result.empty()) result += " + ";
        if (token.device == input::Device::Wheel) result += ui::translated(token.code > 0 ? "wheelUp" : "wheelDown");
        else if (token.device == input::Device::Mouse) {
            auto name = ui::mouseNameKey(token.code);
            result += name.empty() ? ui::translated("mouseButton", token.code) : ui::translated(name);
        }
        else result += keyName(client, token.code);
    }
    return result;
}
std::string actionBindingName(IClientInstance& client, input::Action action) {
    return bindingChordName(client, input::effectiveChord(Runtime::instance().preferences().bindings, action));
}
void executeAction(IClientInstance& client, input::Action action) {
    auto& runtime = Runtime::instance();
    if (!runtime.enabled() || ui::ownsInput()) return;
    // Sorting validates its container/text-input context in requestSort.
    if (action == input::Action::Sort) { inventory::requestSort(client); return; }
    if (action == input::Action::RecipeBack) { recipes::itemList::back(); return; }
    if (action == input::Action::RecipeFavorite) { recipes::itemList::favorite(); return; }
    if (action == input::Action::RecipeWanted) { recipes::itemList::want(); return; }
    if (action == input::Action::FocusSearch) { recipes::itemList::focusSearch(); return; }
    if (action == input::Action::TakeOne || action == input::Action::TakeStack) {
        recipes::itemList::take(action == input::Action::TakeStack);
        return;
    }
    if (action == input::Action::MassCraft) { recipes::massCraft::setHeld(true); return; }
    if (action == input::Action::ShowRecipes || action == input::Action::ShowUses) {
        recipes::itemList::show(action == input::Action::ShowUses);
        return;
    }
    if (action == input::Action::Settings && outsideWorldMenu(client.getScreenName(), client.getLocalPlayer() != nullptr)) {
        ui::open(client);
        return;
    }
    if (!gameplayScreen(client.getScreenName())
        && !(action == input::Action::Transfer && inventory::game::ScreenTracker::getInstance().current())) return;
    if (action == input::Action::PermanentSneak) {
        interaction::sneak::toggle(client);
        emitToggleToast(client, action, runtime.preferences());
        return;
    }
    if (action == input::Action::Settings) { ui::open(client); return; }
    if (action == input::Action::OpenShapes) { ui::openShapes(client); return; }
    if (action == input::Action::OpenHotkeys) { ui::openHotkeys(client); return; }
    if (action == input::Action::OpenHudLayout) { ui::openHudLayout(client); return; }
    if (action == input::Action::OpenWaypoints) { ui::openWaypoints(client); return; }
    if (action == input::Action::OpenSchematics) { ui::openSchematics(client, -1); return; }
    if (action == input::Action::OpenSchematicFiles) { ui::openSchematics(client, 0); return; }
    if (action == input::Action::OpenSchematicPlaced) { ui::openSchematics(client, 1); return; }
    if (action == input::Action::OpenSchematicCheck) { ui::openSchematics(client, 2); return; }
    if (action == input::Action::OpenSchematicMaterials) { ui::openSchematics(client, 3); return; }
    if (action == input::Action::OpenSchematicKeys) { ui::openSchematicKeys(client); return; }
    bool const schematicKey = schematic::actions::handles(action) || action == input::Action::AdjustSchematic
        || action == input::Action::SaveSchematicArea;
    if (schematicKey && !runtime.preferences().schematic.enabled) {
        ui::showMessageToast(ui::translated("schematic.off"));
        return;
    }
    if (schematic::actions::handles(action)) {
        schematic::actions::press(client, action);
        return;
    }
    if (action == input::Action::SchematicMenu) { ui::openSchematicMenu(client); return; }
    if (action == input::Action::AdjustSchematic) { schematic::actions::setAdjustHeld(true); return; }
    if (action == input::Action::SaveSchematicArea) {
        if (schematic::selection::current().area()) ui::openSchematicSave(client);
        else ui::showMessageToast(ui::translated("schematic.toast.noArea"));
        return;
    }
    if (action == input::Action::OpenCalculator) { ui::openCalculator(client); return; }
    if (action == input::Action::OpenBlockHighlight) { ui::openBlockHighlight(client); return; }
    if (action == input::Action::OpenEntityHighlight) { ui::openEntityHighlight(client); return; }
    if (action == input::Action::OpenEnchantOrder) { ui::openEnchantOrder(client); return; }
    if (action == input::Action::OpenSavedData) { ui::openSavedData(client); return; }
    if (action == input::Action::OpenGameLanguage) { ui::openGameLanguage(client); return; }
    if (action == input::Action::OpenWorldMap) { ui::openWorldMap(client); return; }
    if (action == input::Action::FakeOffhandUse) { inventory::fakeOffhand::press(client); return; }
    if (action == input::Action::ElytraSwapKey) { interaction::elytraSwap::press(); return; }
    if (action == input::Action::SwapOffhand) { inventory::offhandSwap::press(); return; }
    // Toggle-style presses report the new state; held Zoom/Freelook do not.
    if (action == input::Action::Zoom) {
        // Toggle mode switches off on the release (the held key also adjusts the wheel level).
        if (CameraSessions::instance().press(client) && runtime.preferences().camera.zoomToggle)
            emitToggleToast(client, action, runtime.preferences());
        return;
    }
    if (action == input::Action::Freelook) {
        CameraSessions::instance().pressLook(client);
        if (runtime.preferences().camera.freelookToggle) emitToggleToast(client, action, runtime.preferences());
        return;
    }
    if (action == input::Action::FreeCamera) {
        auto const& settings = runtime.preferences();
        auto chord = input::effectiveChord(settings.bindings, action);
        bool wheel = !chord.empty() && chord.back().device == input::Device::Wheel;
        if (wheel && !settings.camera.freeCameraToggle)
            CameraSessions::instance().toggleWanted(CameraSessions::Session::FreeCamera);
        else
            CameraSessions::instance().pressFreeCamera(client);
        if (settings.camera.freeCameraToggle || wheel) emitToggleToast(client, action, settings);
        return;
    }
    auto value = runtime.preferences();
    if (action == input::Action::FreeCameraSpeedUp || action == input::Action::FreeCameraSpeedDown) {
        if (!CameraSessions::instance().blocksPerspective()) return;
        auto speed = camera::adjustFlightSpeed(value.camera.freeCameraSpeed,
            action == input::Action::FreeCameraSpeedDown ? -1 : 1);
        if (speed == value.camera.freeCameraSpeed) return;
        value.camera.freeCameraSpeed = speed;
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save FreeCamera speed"); return; }
        ui::showMessageToast(ui::translated("freeCameraSpeed", speed));
        return;
    }
    if (action == input::Action::CycleAttackMode || action == input::Action::CycleUseMode) {
        settings::find(action == input::Action::CycleAttackMode ? "interaction.attackMode" : "interaction.useMode")->adjust(value,1);
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save auto mode"); return; }
        emitToggleToast(client, action, value);
        return;
    }
    if (action == input::Action::MinimapZoomIn || action == input::Action::MinimapZoomOut) {
        if (!value.map.minimap) return;
        int next = map::stepZoom(value.map.zoom, action == input::Action::MinimapZoomIn ? 1 : -1);
        if (next == value.map.zoom) return;
        value.map.zoom = next;
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save minimap zoom"); return; }
        ui::showMessageToast(ui::translated("mapZoomToast", map::blocksAcross(next)));
        return;
    }
    if (action == input::Action::MinimapEnlarge) { map::setEnlarged(true); return; }
    if (action == input::Action::PlayerList) { information::playerList::setHeld(true); return; }
    if (action == input::Action::RadarFaces) { map::setFacesHeld(true); return; }
    if (action == input::Action::HideWaypoints) { map::markers::setHidden(true); return; }
    if (action == input::Action::AddWaypoint) {
        if (!value.map.waypoints) return;
        auto* player = client.getLocalPlayer();
        if (!player) return;
        auto body = player->getFeetPos();
        // During FreeCamera "here" is where the camera went to look.
        auto feet = CameraSessions::instance().freeCameraPose(client).value_or(CameraSessions::Pose{body.x, body.y, body.z, 0, 0});
        if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z)) return;
        // The place is fixed when the key is pressed, before any typing.
        map::Waypoint draft;
        draft.x = static_cast<int>(std::floor(feet.x));
        draft.y = static_cast<int>(std::floor(feet.y));
        draft.z = static_cast<int>(std::floor(feet.z));
        draft.dimension = static_cast<int>(player->getDimensionId());
        auto set = map::waypoints::current();
        draft.color = map::nextColor(set.lastColor);
        draft.name = map::defaultWaypointName(set.waypoints, [](int n) { return ui::translated("waypoint.defaultName", n); });
        ui::openWaypointPrompt(client, std::move(draft));
        return;
    }
    if (action == input::Action::MinimapView) {
        if (!value.map.minimap) return;
        value.map.caveView = map::nextCaveView(value.map.caveView);
        auto next = map::viewForceOf(value.map.caveView);
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save minimap view"); return; }
        ui::showMessageToast(ui::translated(next == map::ViewForce::Cave ? "mapView.cave"
            : next == map::ViewForce::Surface ? "mapView.surface" : "mapView.auto"));
        return;
    }
    if (action == input::Action::MinimapNetherView) {
        if (!value.map.minimap) return;
        value.map.netherView = map::nextNetherView(value.map.netherView);
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save minimap Nether view"); return; }
        static constexpr char const* toasts[] = {"mapNetherView.same", "mapNetherView.auto", "mapNetherView.surface", "mapNetherView.cave"};
        ui::showMessageToast(ui::translated(toasts[value.map.netherView]));
        return;
    }
    if (action == input::Action::HighlightAimedBlock) {
        auto* player = client.getLocalPlayer();
        std::optional<BlockPos> aimed;
        if (auto view = player ? CameraSessions::instance().detachedViewRay(client) : std::nullopt) {
            // A detached Freelook or FreeCamera view owns the crosshair (L-230):
            // take the block it looks at, as far as the target card reaches.
            auto const& info = value.information;
            auto const& height = player->getDimension().mHeightRange;
            double reach = schematic::reachInHeight(view->y, view->dy,
                information::targetReach(info.targetDistance, info.targetFullRange, client.getOptions().getViewDistanceChunks()),
                height->mMin, height->mMax);
            auto target = information::collectTargetInfo(client, false,
                information::ViewRay{view->x, view->y, view->z, view->dx, view->dy, view->dz, reach, true}, false);
            if (target && target->blockPosition) aimed = BlockPos{target->blockPosition->x, target->blockPosition->y, target->blockPosition->z};
        } else if (player) {
            auto const& hit = client.getLatestHitResult();
            if (hit.mType == HitResultType::Tile && !hit.mIndirectHit) aimed = hit.mBlock;
        }
        if (!aimed) {
            ui::showMessageToast(ui::translated("highlight.noBlock"));
            return;
        }
        auto const& block = player->getDimensionBlockSource().getBlock(*aimed);
        auto change = visuals::highlight::toggle(value.visuals.highlightBlocks, block.getTypeName());
        if (change == visuals::highlight::Change::Invalid) return;
        if (change == visuals::highlight::Change::Full) { ui::showMessageToast(ui::translated("highlight.full")); return; }
        // Adding a type means wanting to see it.
        if (change == visuals::highlight::Change::Added) value.visuals.blockHighlight = true;
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save block highlight list"); return; }
        ui::showMessageToast(ui::translated(change == visuals::highlight::Change::Added ? "highlight.added" : "highlight.removed",
                                            block.buildDescriptionName()));
        return;
    }
    if (action == input::Action::HighlightAimedEntity) {
        auto* player = client.getLocalPlayer();
        if (!player) return;
        std::optional<information::ViewRay> ray;
        if (auto view = CameraSessions::instance().detachedViewRay(client)) {
            // A detached view owns the crosshair (L-230), as for Block highlight.
            auto const& info = value.information;
            auto const& height = player->getDimension().mHeightRange;
            double reach = schematic::reachInHeight(view->y, view->dy,
                information::targetReach(info.targetDistance, info.targetFullRange, client.getOptions().getViewDistanceChunks()),
                height->mMin, height->mMax);
            ray = information::ViewRay{view->x, view->y, view->z, view->dx, view->dy, view->dz, reach, true};
        }
        auto target = information::collectTargetInfo(client, false, ray, false);
        // An entity is the target when it has a type and no block position.
        if (!target || target->blockPosition || target->ghost || target->identifier.empty()) {
            ui::showMessageToast(ui::translated("entityHighlight.noEntity"));
            return;
        }
        auto change = visuals::entity_highlight::toggle(value.visuals.highlightEntities, target->identifier);
        if (change == visuals::entity_highlight::Change::Invalid) return;
        if (change == visuals::entity_highlight::Change::Full) { ui::showMessageToast(ui::translated("highlight.full")); return; }
        if (change == visuals::entity_highlight::Change::Added) value.visuals.entityHighlight = true;
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save entity highlight list"); return; }
        // The whole type changed, so name the type, not this entity's name tag.
        auto key = visuals::entity_highlight::nameKey(target->identifier);
        std::string typeName;
        try { typeName = getI18n().get(key, getI18n().getCurrentLanguage()); } catch (...) {}
        if (typeName.empty() || typeName == key) typeName = target->identifier;
        ui::showMessageToast(ui::translated(change == visuals::entity_highlight::Change::Added ? "highlight.added" : "highlight.removed",
                                            typeName));
        return;
    }
    // A game HUD part's key steps it through Standard, Placed and Hidden (L-334).
    if (auto part = gameHudPartOption(action)) {
        auto const* option = settings::find(*part);
        option->adjust(value, 1);
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save the game HUD part"); return; }
        auto choice = std::get<settings::ChoiceValue>(option->read(value)).label;
        auto text = ui::translated("feature.gameHud") + " > "
            + ui::translated(std::string(option->label), ui::translated(std::string(choice)));
        if (!value.information.gameHud) text += " (" + ui::translated("effectsPaused") + ")";
        ui::showMessageToast(text);
        return;
    }
    if (action == input::Action::CycleToolDrop) {
        settings::find("inventory.toolSwitchDrop")->adjust(value,1);
        if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save drop priority"); return; }
        auto label = settings::toolDropLabels[static_cast<size_t>(value.inventory.toolSwitchDrop) % settings::toolDropLabels.size()];
        ui::showMessageToast(ui::translated("toolDrop.toast", ui::translated(std::string(label))));
        return;
    }
    if (action == input::Action::CycleBreakingMode) {
        settings::find("interaction.breakingMode")->adjust(value,1);
        if (!runtime.save(value)) runtime.self().getLogger().error("Could not save breaking mode");
        return;
    }
    if (input::toggleAction(value, action)) {
        if (!runtime.save(value)) {
            runtime.self().getLogger().error("Could not save action setting: {}", input::actions[static_cast<size_t>(action)].id);
            return;
        }
        // Emit only once the new state is persisted; a failed save keeps the
        // old settings, so a toast would report a change that never happened.
        emitToggleToast(client, action, value);
        // Turning the schematic feature off (or on) starts from a clean view state.
        if (action == input::Action::ToggleSchematic) schematic::actions::resetState();
        if (action == input::Action::FakeOffhand && !value.inventory.fakeOffhand)
            inventory::fakeOffhand::release();
    }
}
// A row's own key (L-472) does what a press on the row's control does: one step, saved, then the toast, named
// as a child key's is. A dimmed row still changes and its toast says why nothing shows yet.
void pressRowKey(IClientInstance& client, std::string_view id) {
    auto& runtime = Runtime::instance();
    if (!runtime.enabled() || ui::ownsInput() || !gameplayScreen(client.getScreenName())) return;
    auto const* option = settings::find(id);
    if (!option || !ui::takesRowKey(*option)) return;
    auto value = runtime.preferences();
    option->adjust(value, 1);
    if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save row setting: {}", id); return; }
    auto const translate = [](std::string_view key) { return ui::translated(key); };
    auto const current = option->read(value);
    auto const state = std::get_if<bool>(&current);
    std::string name = ui::translated(ui::featureNameKey(option->feature)) + " > "
        + (state ? ui::splitLabel(ui::translated(option->label)).name
                 : ui::translated(std::string(option->label), ui::optionValueText(*option, current, translate)));
    auto const pause = ui::rowPause(option->feature, option->id, value);
    if (pause == ui::RowPause::MainSwitch) name += " (" + ui::translated("effectsPaused") + ")";
    if (pause == ui::RowPause::NeededRow) name += " (" + ui::rowNeedNote(*ui::rowNeed(option->id), false, translate) + ")";
    if (state) ui::showToggleToast(name, *state);
    else ui::showMessageToast(name);
}
void releaseAction(input::Action action) {
    if (action == input::Action::Zoom && CameraSessions::instance().release())
        if (auto client = ll::service::getClientInstance()) emitToggleToast(*client, action, Runtime::instance().preferences());
    if (action == input::Action::Freelook) CameraSessions::instance().releaseLookKey();
    if (action == input::Action::FreeCamera) CameraSessions::instance().releaseFreeCameraKey();
    if (action == input::Action::FakeOffhandUse) inventory::fakeOffhand::release();
    if (action == input::Action::MinimapEnlarge) map::setEnlarged(false);
    if (action == input::Action::PlayerList) information::playerList::setHeld(false);
    if (action == input::Action::RadarFaces) map::setFacesHeld(false);
    if (action == input::Action::HideWaypoints) map::markers::setHidden(false);
    if (action == input::Action::AdjustSchematic) schematic::actions::setAdjustHeld(false);
    if (action == input::Action::MassCraft) recipes::massCraft::setHeld(false);
}
}
