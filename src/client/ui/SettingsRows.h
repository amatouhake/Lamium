#pragma once
#include "common/Messages.h"
#include "input/FixedPresses.h"
#include "settings/Options.h"
#include "ui/SearchQuery.h"
#include "ui/HudElement.h"
#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace lamium::ui {
struct FeatureInfo {
    std::string_view id, name, description, toggle;
    bool experimental = false;
    std::optional<input::Action> primary = std::nullopt;
    // What it needs of Lamium where the world runs (common::...Feature), or 0; marked in every place (docs/SERVER.md)
    std::uint32_t serverSide = 0;
};
// The same for one row of a feature that works without it.
inline constexpr std::uint32_t optionServerSide(std::string_view option) {
    if (option == "map.waypointsShared" || option == "map.waypointsMine") return common::sharedWaypointsFeature;
    if (option == "map.sharedMap") return common::sharedMapFeature;
    if (option == "overlays.shapesShared" || option == "overlays.shapesMine") return common::sharedShapesFeature;
    if (option == "schematic.shared" || option == "schematic.mine") return common::sharedSchematicsFeature;
    if (option == "information.playerListPing") return common::playerPingsFeature;
    return option == "information.tps" || option == "information.mspt" ? common::serverPerformanceFeature : 0;
}
// Two levels (L-340): the sidebar's categories, seeing first, then doing,
// then General (L-83); inside each, groups headed in green in every view. A
// category of one group names that group with its own key.
inline constexpr auto sections = std::to_array<std::string_view>({
    "section.view", "section.hud", "section.world", "section.schematic", "section.items", "section.interaction", "section.interface"});
struct GroupInfo {
    std::string_view key, section;
    std::span<std::string_view const> features; // in display order
};
namespace group_members {
inline constexpr std::string_view camera[] = {"zoom", "freelook", "freecamera", "smoothCamera"};
inline constexpr std::string_view look[] = {"nightVision", "hideOffhand", "hideEffects", "connectedTextures"};
inline constexpr std::string_view wholeHud[] = {"hudText", "toasts", "gameHud", "paperDoll", "automationStatus"};
inline constexpr std::string_view information[] = {"infoHud", "targetInfo", "lookInside", "playerList", "debugView"};
inline constexpr std::string_view handStatus[] = {"durabilityHud", "inventoryHud", "usedSlots", "offhandSlot", "saturation", "statusEffects"};
inline constexpr std::string_view inWorld[] = {"chunkBorders", "simulatedChunks", "hitboxes", "lightOverlay", "redstoneOverlay", "shapes", "blockHighlight", "entityHighlight"};
inline constexpr std::string_view map[] = {"minimap", "mapMarks", "radar", "slimeChunks", "mapSimulated", "waypoints", "worldMap"};
inline constexpr std::string_view schematics[] = {"schematic", "schematicMenu", "schematicRepeat", "schematicLook", "schematicCheck", "schematicAssist", "schematicHud",
    "schematicMove", "schematicPlacement", "schematicLayers", "schematicShow", "schematicSave", "schematicScreen"};
inline constexpr std::string_view itemScreens[] = {"previews", "itemDetails", "englishSearch", "sorting", "transfer", "lockedTrades",
    "repeatTrades", "enchantOrder", "bookPaste"};
inline constexpr std::string_view recipesPlan[] = {"recipes", "plan", "stores", "massCraft"};
inline constexpr std::string_view handsEquipment[] = {"toolSwitch", "weaponSwitch", "handRestock", "fakeOffhand", "offhandSwap",
    "deathRestore", "toolGuard", "elytraSwap"};
inline constexpr std::string_view actions[] = {"permanentSneak", "permanentSprint", "edgeGuard", "periodicAttack", "periodicUse",
    "swiftMining", "swiftPlacement", "sneakPlacement", "restrictions"};
inline constexpr std::string_view general[] = {"settings", "gameLanguage", "savedData", "skipServerPacks", "calculator"};
}
inline constexpr auto groups = std::to_array<GroupInfo>({
    {"group.camera", "section.view", group_members::camera},
    {"group.look", "section.view", group_members::look},
    {"group.wholeHud", "section.hud", group_members::wholeHud},
    {"group.information", "section.hud", group_members::information},
    {"group.handStatus", "section.hud", group_members::handStatus},
    {"group.inWorld", "section.world", group_members::inWorld},
    {"group.map", "section.world", group_members::map},
    {"section.schematic", "section.schematic", group_members::schematics},
    {"group.itemScreens", "section.items", group_members::itemScreens},
    {"group.recipesPlan", "section.items", group_members::recipesPlan},
    {"group.actionHelpers", "section.interaction", group_members::actions},
    {"group.handsEquipment", "section.interaction", group_members::handsEquipment},
    {"section.interface", "section.interface", group_members::general},
});
// The group a feature is listed in; null for an id no group lists (a test keeps that from happening).
inline constexpr GroupInfo const* featureGroup(std::string_view id) {
    for (auto const& group : groups)
        for (auto member : group.features)
            if (member == id) return &group;
    return nullptr;
}
inline constexpr std::string_view featureSection(std::string_view id) {
    auto group = featureGroup(id);
    return group ? group->section : std::string_view{};
}
inline constexpr int groupCount(std::string_view section) {
    int count = 0;
    for (auto const& group : groups) count += group.section == section;
    return count;
}
inline constexpr auto features = std::to_array<FeatureInfo>({
    // Session features: no saved switch; the state column shows and flips
    // whether they are wanted (input::sessionState, BACKLOG L-47).
    {"zoom", "feature.zoom", "help.zoom", "", false, input::Action::Zoom},
    {"freelook", "feature.freelook", "help.freelook", "", false, input::Action::Freelook},
    {"freecamera", "feature.freecamera", "help.freecamera", "", false, input::Action::FreeCamera},
    {"smoothCamera", "feature.smoothCamera", "help.smoothCamera", "camera.smoothCamera", false, input::Action::ToggleSmoothCamera},
    {"nightVision", "feature.nightVision", "help.nightVision", "lighting.nightVision", false, input::Action::NightVision},
    {"hideOffhand", "feature.hideOffhand", "help.hideOffhand", "visuals.hideOffhand", false, input::Action::HideOffhand},
    {"hideEffects", "feature.hideEffects", "help.hideEffects", "visuals.hideEffects", false, input::Action::ToggleHideEffects},
    {"connectedTextures", "feature.connectedTextures", "help.connectedTextures", "visuals.connectedTextures", false, input::Action::ToggleConnectedTextures},
    {"blockHighlight", "feature.blockHighlight", "help.blockHighlight", "visuals.blockHighlight", false, input::Action::ToggleBlockHighlight},
    {"entityHighlight", "feature.entityHighlight", "help.entityHighlight", "visuals.entityHighlight", true, input::Action::ToggleEntityHighlight},
    {"previews", "feature.previews", "help.previews", "inspection.containerPreviews", false, input::Action::TogglePreviews},
    // The lines Lamium adds to an item's tooltip: each kind of line a switch of its own, kept while the main
    // switch is off (L-319).
    {"itemDetails", "feature.itemDetails", "help.itemDetails", "inspection.itemTooltip", false, input::Action::ToggleItemTooltip},
    {"lockedTrades", "feature.lockedTrades", "help.lockedTrades", "inspection.lockedTrades", false, input::Action::ToggleLockedTrades},
    {"repeatTrades", "feature.repeatTrades", "help.repeatTrades", "inventory.repeatTrades", false, input::Action::ToggleRepeatTrades},
    {"englishSearch", "feature.englishSearch", "help.englishSearch", "inspection.englishSearch", false, input::Action::ToggleEnglishSearch},
    {"sorting", "feature.sorting", "help.sorting", "inventory.sorting", false, input::Action::ToggleSorting},
    {"transfer", "feature.transfer", "help.transfer", "inventory.transfer", false, input::Action::Transfer},
    {"toolSwitch", "feature.toolSwitch", "help.toolSwitch", "inventory.toolSwitch", false, input::Action::ToolSwitch},
    {"weaponSwitch", "feature.weaponSwitch", "help.weaponSwitch", "inventory.weaponSwitch", false, input::Action::WeaponSwitch},
    {"handRestock", "feature.handRestock", "help.handRestock", "inventory.handRestock", false, input::Action::HandRestock},
    {"fakeOffhand", "feature.fakeOffhand", "help.fakeOffhand", "inventory.fakeOffhand", false, input::Action::FakeOffhand},
    {"offhandSwap", "feature.offhandSwap", "help.offhandSwap", "inventory.offhandSwap", false, input::Action::ToggleOffhandSwap},
    {"deathRestore", "feature.deathRestore", "help.deathRestore", "inventory.deathRestore", true, input::Action::ToggleDeathRestore},
    {"enchantOrder", "feature.enchantOrder", "help.enchantOrder", "", false, input::Action::OpenEnchantOrder},
    {"recipes", "feature.recipes", "help.recipes", "inventory.recipes", true, input::Action::ToggleRecipes},
    {"plan", "feature.plan", "help.plan", "inventory.plan", true, input::Action::TogglePlan},
    {"stores", "feature.stores", "help.stores", "inventory.stores", true, input::Action::ToggleStores},
    {"massCraft", "feature.massCraft", "help.massCraft", "inventory.massCraft", true, input::Action::ToggleMassCraft},
    {"restrictions", "feature.restrictions", "help.restrictions", ""},
    {"permanentSneak", "feature.permanentSneak", "help.permanentSneak", "", false, input::Action::PermanentSneak},
    {"permanentSprint", "feature.permanentSprint", "help.permanentSprint", "interaction.permanentSprint", false, input::Action::PermanentSprint},
    {"edgeGuard", "feature.edgeGuard", "help.edgeGuard", "interaction.edgeGuard", false, input::Action::EdgeGuard},
    {"sneakPlacement", "feature.sneakPlacement", "help.sneakPlacement", "interaction.sneakPlacement", false, input::Action::SneakPlacement},
    {"toolGuard", "feature.toolGuard", "help.toolGuard", "interaction.toolGuard", false, input::Action::ToolGuard},
    {"elytraSwap", "feature.elytraSwap", "help.elytraSwap", "interaction.elytraSwap", false, input::Action::ElytraSwap},
    {"periodicAttack", "feature.periodicAttack", "help.periodicInput", "interaction.autoAttack", false, input::Action::PeriodicAttack},
    {"periodicUse", "feature.periodicUse", "help.periodicInput", "interaction.autoUse", false, input::Action::PeriodicUse},
    {"swiftMining", "feature.swiftMining", "help.swiftMining", "interaction.swiftMining", false, input::Action::SwiftMining},
    {"swiftPlacement", "feature.swiftPlacement", "help.swiftPlacement", "interaction.swiftPlacement", false, input::Action::SwiftPlacement},
    {"infoHud", "feature.infoHud", "help.infoHud", "information.hud", false, input::Action::InfoHud},
    {"targetInfo", "feature.targetInfo", "help.targetInfo", "information.target", false, input::Action::TargetInfo},
    {"lookInside", "feature.lookInside", "help.lookInside", "", false, input::Action::LookInside, common::containerContentsFeature},
    {"playerList", "feature.playerList", "help.playerList", "", false, input::Action::PlayerList},
    {"durabilityHud", "feature.durabilityHud", "help.durabilityHud", "information.durabilityHud", false, input::Action::ToggleDurabilityHud},
    {"inventoryHud", "feature.inventoryHud", "help.inventoryHud", "information.inventoryHud", false, input::Action::ToggleInventoryHud},
    {"usedSlots", "feature.usedSlots", "help.usedSlots", "information.usedSlots", false, input::Action::ToggleUsedSlots},
    {"gameHud", "feature.gameHud", "help.gameHud", "information.gameHud", false, input::Action::ToggleGameHud},
    {"paperDoll", "feature.paperDoll", "help.paperDoll", "information.paperDollAlways", false, input::Action::TogglePaperDollAlways},
    {"statusEffects", "feature.statusEffects", "help.statusEffects", "information.effectsHud", false, input::Action::ToggleStatusEffects},
    {"offhandSlot", "feature.offhandSlot", "help.offhandSlot", "information.offhandSlot", false, input::Action::ToggleOffhandSlot},
    {"saturation", "feature.saturation", "help.saturation", "information.saturation", false, input::Action::ToggleSaturation},
    {"debugView", "feature.debugView", "help.debugView", "information.debug", false, input::Action::DebugView},
    {"chunkBorders", "feature.chunkBorders", "help.chunkBorders", "overlays.chunkBorders", false, input::Action::ChunkBorders},
    {"simulatedChunks", "feature.simulatedChunks", "help.simulatedChunks", "overlays.simulated", false, input::Action::SimulatedChunks},
    {"hitboxes", "feature.hitboxes", "help.hitboxes", "overlays.hitboxes", false, input::Action::Hitboxes},
    {"lightOverlay", "feature.lightOverlay", "help.lightOverlay", "overlays.light", false, input::Action::LightOverlay},
    {"redstoneOverlay", "feature.redstoneOverlay", "help.redstoneOverlay", "overlays.redstone", false, input::Action::RedstoneOverlay},
    {"shapes", "feature.shapes", "help.shapes", "overlays.shapes", false, input::Action::ToggleShapes},
    {"minimap", "feature.minimap", "help.minimap", "map.minimap", false, input::Action::Minimap},
    {"mapMarks", "feature.mapMarks", "help.mapMarks", "map.mapMarks", false, input::Action::ToggleMapMarks},
    {"radar", "feature.radar", "help.radar", "map.radar", false, input::Action::ToggleRadar},
    {"slimeChunks", "feature.slimeChunks", "help.slimeChunks", "map.worldMapSlime", false, input::Action::ToggleSlimeChunks},
    {"mapSimulated", "feature.simulatedChunks", "help.mapSimulated", "map.mapSimulated", false, input::Action::ToggleMapSimulated},
    {"waypoints", "feature.waypoints", "help.waypoints", "map.waypoints", false, input::Action::ToggleWaypoints},
    {"worldMap", "feature.worldMap", "help.worldMap", "", false, input::Action::OpenWorldMap},
    {"schematic", "feature.schematic", "help.schematic", "schematic.enabled", true, input::Action::ToggleSchematic},
    // The menu and the adjust key first: where to start (L-93, 2026-10-07).
    {"schematicMenu", "feature.schematicMenu", "help.schematicMenu", "", false, input::Action::SchematicMenu},
    {"schematicRepeat", "key.Lamium.adjustschematic", "help.key.adjustschematic", "", false, input::Action::AdjustSchematic},
    // How one ghost is drawn (L-424), then what counts as a mistake and how
    // it shows (L-266), neither with a switch of its own.
    {"schematicLook", "feature.schematicLook", "help.schematicLook", ""},
    {"schematicCheck", "feature.schematicCheck", "help.schematicCheck", ""},
    {"schematicAssist", "feature.schematicAssist", "help.schematicAssist", "schematic.placementAssist", true, input::Action::TogglePlacementAssist},
    {"schematicHud", "feature.schematicHud", "help.schematicHud", "schematic.hud", true, input::Action::ToggleSchematicHud},
    // Key groups without a switch of their own (DESIGN: a keyless group
    // heading), named and ordered like the menu's categories (L-238).
    {"schematicMove", "schematic.menu.cat.move", "help.schematicMove", ""},
    {"schematicPlacement", "schematic.menu.cat.placement", "help.schematicPlacement", ""},
    {"schematicLayers", "schematic.menu.cat.layers", "help.schematicLayers", ""},
    {"schematicShow", "schematic.menu.cat.show", "help.schematicShow", ""},
    {"schematicSave", "schematic.menu.cat.area", "help.schematicSave", ""},
    {"schematicScreen", "schematic.menu.cat.screen", "help.schematicScreen", ""},
    {"automationStatus", "feature.automationStatus", "help.automationStatus", "interface.automationStatus", false, input::Action::ToggleAutomationStatus},
    {"settings", "feature.settings", "help.settings", "", false, input::Action::Settings},
    {"gameLanguage", "feature.gameLanguage", "help.gameLanguage", "", false, input::Action::OpenGameLanguage},
    {"savedData", "feature.savedData", "help.savedData", "", false, input::Action::OpenSavedData},
    {"skipServerPacks", "feature.skipServerPacks", "help.skipServerPacks", "visuals.skipServerPacks", false, input::Action::ToggleSkipServerPacks},
    {"calculator", "feature.calculator", "help.calculator", "", false, input::Action::OpenCalculator},
    {"bookPaste", "feature.bookPaste", "help.bookPaste", "interface.bookPaste", false, input::Action::ToggleBookPaste},
    // Headings without a switch: their first row is the switch (no key of its own).
    {"toasts", "feature.toasts", "help.toasts", ""},
    // Text of the line elements (Info HUD, Status, Debug View) and HUD backgrounds.
    {"hudText", "feature.hudText", "help.hudText", ""},
});
// Display order of action rows where catalog order (fixed: ids are saved)
// would scatter related keys; others keep catalog order after these.
inline int actionRank(input::Action action) {
    using A = input::Action;
    // Schematic keys follow their menu items (L-238).
    static constexpr A order[] = {A::SchematicMenu, A::AdjustSchematic, A::OpenSchematics,
        A::MovePlacementForward, A::MovePlacementBack, A::MovePlacementLeft, A::MovePlacementRight, A::MovePlacementUp,
        A::MovePlacementDown, A::MovePlacementHere, A::CycleMoveTarget, A::SelectLookedPlacement,
        A::NextPlacement, A::PreviousPlacement, A::TogglePlacementShown, A::RotatePlacement, A::RotatePlacementBack, A::MirrorPlacement,
        A::ResetPlacementTurn, A::CycleLayerAxis, A::LayerUp, A::LayerDown, A::CycleLayerMode, A::ToggleLayerKeep, A::LayerHere,
        A::IgnoreLookedBlock, A::TogglePlacementEntities, A::TogglePlacementExtras, A::NearestMistake,
        A::SchematicCorner1, A::SchematicCorner2, A::SaveSchematicArea, A::ClearSchematicArea,
        A::OpenSchematicFiles, A::OpenSchematicPlaced, A::OpenSchematicCheck, A::OpenSchematicMaterials, A::OpenSchematicKeys};
    for (size_t i = 0; i < std::size(order); ++i) if (order[i] == action) return static_cast<int>(i);
    // A key that flips a row's display only while held closes its feature (L-471).
    int const held = action == A::HideWaypoints || action == A::RadarFaces ? static_cast<int>(input::actions.size()) : 0;
    return static_cast<int>(std::size(order)) + held + static_cast<int>(action);
}
// A feature row only carries the binding named by that row. Other actions
// remain under the feature, even if they were registered first.
inline std::optional<input::Action> primaryAction(FeatureInfo const& feature) {
    return feature.primary;
}

// Actions that open one of Lamium's tools from the settings table get an
// Open button on their own row (L-231). Only the main opener per tool; the
// Schematics tab variants keep their keys alone.
inline bool opensTool(input::Action action) {
    switch (action) {
    case input::Action::OpenShapes:
    case input::Action::OpenWaypoints:
    case input::Action::OpenSchematics:
    case input::Action::OpenHotkeys:
    case input::Action::OpenHudLayout:
    case input::Action::OpenWorldMap:
    case input::Action::OpenCalculator:
    case input::Action::SchematicMenu:
    case input::Action::OpenBlockHighlight:
    case input::Action::OpenEntityHighlight:
    case input::Action::OpenEnchantOrder:
    case input::Action::OpenSavedData:
    case input::Action::OpenGameLanguage:
        return true;
    default:
        return false;
    }
}

// Option rows that carry a hotkey in their own key cell, so a setting and
// the key that changes it read as one item. Such an action gets no row of its
// own under the feature; Hotkeys still lists it.
inline std::optional<input::Action> optionAction(std::string_view option) {
    if (option == "visuals.hideWeather") return input::Action::HideWeather;
    if (option == "visuals.hideParticles") return input::Action::HideParticles;
    if (option == "visuals.hideNausea") return input::Action::HideNausea;
    if (option == "information.chatPosition") return input::Action::ToggleChatPosition;
    if (option == "information.paperDollPosition") return input::Action::TogglePaperDollPosition;
    if (option == "information.scoreboardPosition") return input::Action::ToggleScoreboardPosition;
    if (option == "information.bossBarPosition") return input::Action::HideBossBars;
    if (option == "inspection.durability") return input::Action::ToggleDurability;
    if (option == "inspection.foodValues") return input::Action::ToggleFoodValues;
    if (option == "inspection.workPenalty") return input::Action::ToggleWorkPenalty;
    if (option == "inspection.itemDetails") return input::Action::ToggleItemDetails;
    if (option == "inspection.itemDetailsStew") return input::Action::ToggleItemStew;
    if (option == "inspection.itemDetailsId") return input::Action::ToggleItemId;
    if (option == "inspection.itemDetailsTags") return input::Action::ToggleItemTags;
    if (option == "inspection.itemDetailsNbt") return input::Action::ToggleItemNbt;
    if (option == "visuals.hideWater") return input::Action::HideWater;
    if (option == "visuals.hideLava") return input::Action::HideLava;
    if (option == "visuals.hidePowderSnow") return input::Action::HidePowderSnow;
    if (option == "visuals.hideDistanceFog") return input::Action::HideDistanceFog;
    if (option == "visuals.hidePortal") return input::Action::HidePortal;
    if (option == "interaction.breaking") return input::Action::BreakingRestriction;
    if (option == "interaction.placement") return input::Action::PlacementRestriction;
    if (option == "interaction.restrictionFaces") return input::Action::RestrictionFaces;
    if (option == "interaction.placementFace") return input::Action::PlacementFace;
    if (option == "interaction.attackMode") return input::Action::CycleAttackMode;
    if (option == "interaction.useMode") return input::Action::CycleUseMode;
    if (option == "interaction.attackHeldOnly") return input::Action::AttackHeldOnly;
    if (option == "interaction.useHeldOnly") return input::Action::UseHeldOnly;
    if (option == "interaction.restrictionShape") return input::Action::CycleBreakingMode;
    if (option == "map.worldMap") return input::Action::ToggleWorldMap;
    if (option == "information.targetMeasure") return input::Action::TargetMeasure;
    if (option == "information.targetStates") return input::Action::TargetDetails;
    if (option == "information.targetBlockData") return input::Action::TargetBlockData;
    if (option == "information.targetCoordinates") return input::Action::TargetPosition;
    if (option == "map.caveView") return input::Action::MinimapView;
    if (option == "map.netherView") return input::Action::MinimapNetherView;
    if (option == "inventory.toolSwitchDrop") return input::Action::CycleToolDrop;
    if (option == "schematic.mistakeMarks") return input::Action::ToggleMistakeMarks;
    if (option == "schematic.ignoreSignal") return input::Action::ToggleIgnoreSignal;
    if (option == "schematic.litAsState") return input::Action::ToggleLitAsState;
    if (option == "schematic.ignoreGrowth") return input::Action::ToggleIgnoreGrowth;
    if (option == "schematic.ignoreBlockEntities") return input::Action::ToggleIgnoreBlockEntities;
    if (option == "schematic.ignoreSignText") return input::Action::ToggleIgnoreSignText;
    return {};
}
using input::fixedPressOf;
// A row with a key of its own (L-472): every switch and choice row whose key column is free. A feature's
// main switch has the feature's toggle key, a keyed option its action's key, and a gesture's switch shows
// its fixed press; a number row takes none, and the layout editor's options are not rows.
// A number row whose value is typed: one whose positions are amounts. A slider of words (the underground
// hold, the ghost's line width) has positions, not amounts, so nothing is typed and no range is shown (L-473).
// Options edited in an editor and reached through its link, not rows of the list: a HUD element's look
// (the HUD layout editor) and the panels' background opacity (the Panel layout editor, L-470).
inline bool editorOnly(settings::Option const& option) {
    return option.id.starts_with("hud.") || option.id == "inventory.recipesBackdrop";
}
inline bool typesNumber(settings::Option const& option) { return option.numeric && !option.numeric->names; }
inline bool takesRowKey(settings::Option const& option) {
    if (option.numeric || editorOnly(option) || optionAction(option.id) || fixedPressOf(option.id)) return false;
    return std::any_of(features.begin(), features.end(), [&](FeatureInfo const& feature) {
        return feature.id == option.feature && feature.toggle != option.id;
    });
}
// What a row's own key does: a switch toggles, a choice steps to its next value.
inline input::Behavior rowKeyBehavior(settings::Option const& option) {
    return std::holds_alternative<bool>(option.read(Settings{})) ? input::Behavior::Toggle : input::Behavior::Press;
}
inline bool shownOnOption(input::Action action) {
    return std::any_of(settings::options.begin(), settings::options.end(),
        [&](settings::Option const& option) { return optionAction(option.id) == action; });
}
// An option whose value collides with another setting (L-97): its stepper is
// drawn in the warning color and its description explains, like a hotkey
// conflict. A fetch slot equal to Fake Offhand's target slot is not used.
inline std::optional<std::string_view> optionWarning(std::string_view option, Settings const& value) {
    auto const& inv = value.inventory;
    if (!inv.fakeOffhand) return {};
    bool tool = inv.toolSwitch && inv.toolSwitchInventory && inv.toolSwitchSlot == inv.fakeOffhandSlot;
    bool weapon = inv.weaponSwitch && inv.weaponSwitchInventory && inv.weaponSwitchSlot == inv.fakeOffhandSlot;
    if ((option == "inventory.toolSwitchSlot" && tool) || (option == "inventory.weaponSwitchSlot" && weapon))
        return "warning.fetchSlotFakeOffhand";
    if (option == "inventory.fakeOffhandSlot" && (tool || weapon)) return "warning.fakeOffhandSlotFetch";
    return {};
}
// A feature's switch is off: its child settings are kept but do nothing (drawn dimmed, L-319).
inline bool effectsPaused(std::string_view id, Settings const& value) {
    for (auto const& feature : features) {
        if (feature.id != id || feature.toggle.empty()) continue;
        if (auto option = settings::find(feature.toggle)) {
            auto current = option->read(value);
            if (auto state = std::get_if<bool>(&current)) return !*state;
        }
    }
    return false;
}
// A key that only acts while its feature's main switch is on says so when the switch is off, rather than doing
// nothing (L-418, maintainer 2026-12-15): the toast names the feature. Not the switch's own key, nor a key that
// flips a switch, opens a screen (the screen shows the switch), steps a saved setting and says so itself, or
// switches its feature on as it acts (the aimed highlight keys, the beacon range key).
inline bool actsWhileOff(input::Action action) {
    switch (action) {
    case input::Action::HighlightAimedBlock: case input::Action::HighlightAimedEntity: case input::Action::BeaconRange:
    case input::Action::CycleAttackMode: case input::Action::CycleUseMode: case input::Action::CycleToolDrop:
    case input::Action::CycleBreakingMode: case input::Action::HideBossBars: case input::Action::ToggleChatPosition:
    case input::Action::ToggleScoreboardPosition: case input::Action::TogglePaperDollPosition: return true;
    default: return false;
    }
}
inline std::string_view offFeatureOfKey(input::Action action, Settings const& value) {
    auto const& info = input::actions[static_cast<size_t>(action)];
    if (info.behavior == input::Behavior::Toggle || actsWhileOff(action)
        || (input::opensMenu(action) && action != input::Action::AddWaypoint)) return {};
    // A left, right or middle button bound alone stays the game's click too (CustomInput.cpp), as Fake
    // offhand's right click does by default: every click would say it. A side button is only Lamium's.
    if (input::gameClick(input::effectiveChord(value.bindings, action)) != input::GameClick::None) return {};
    for (auto const& feature : features) {
        if (feature.id != info.feature) continue;
        if (feature.primary == action || !effectsPaused(feature.id, value)) return {};
        return feature.name;
    }
    return {};
}
// A row that belongs to another row of its feature, written once (L-468, L-474, L-476): it is listed
// right under that row and drawn one step in. A setting works only while that row, or `also`, is on,
// and is dimmed otherwise as under a main switch (still editable); a key acts on that row. The list,
// the footer, a keyed row's toast and the tests read this table. Rows under one row keep its order.
struct RowUnder {
    std::string_view row;   // an option's id, or the id of an action or the name of a fixed press whose key acts on the row
    std::string_view under; // the option it is listed under
    std::string_view also;  // a second row that makes a setting work: one of the two is enough
};
inline constexpr auto rowsUnder = std::to_array<RowUnder>({
    {"inventory.toolSwitchSlot", "inventory.toolSwitchInventory"},
    {"inventory.weaponSwitchSlot", "inventory.weaponSwitchInventory"},
    {"information.biomeDisplay", "information.biome", "information.dimension"},
    {"information.realTimeDisplay", "information.realTime"},
    {"hidewaypoints", "map.waypointsWorld"},
    {"map.waypointBeam", "map.waypointsWorld"},
    {"map.waypointsDeathTemporary", "map.waypointsDeath"},
    {"inventory.enchantOrderAnvilChoose", "inventory.enchantOrderAnvil"},
    {"inventory.enchantOrderAnvilMarks", "inventory.enchantOrderAnvil"},
    {"radarfaces", "map.radarFaces"},
    {"map.radarNames", "map.radarPlayers"}, {"map.radarEdge", "map.radarPlayers"},
    {"map.seedSite", "map.seedLink"},
    {"inspection.emptyPreviews", "inspection.bundlePreviews", "inspection.shulkerPreviews"},
    {"interaction.placementFace", "interaction.placement"}, // before the rows that lean on both switches
    {"interaction.restrictionShape", "interaction.placement", "interaction.breaking"},
    {"interaction.restrictionHeight", "interaction.placement", "interaction.breaking"},
    {"fixed.restrictionHeight", "interaction.restrictionHeight"},
    {"interaction.restrictionFacesOpacity", "interaction.restrictionFaces"},
    {"minimapzoomin", "map.zoom"}, {"minimapzoomout", "map.zoom"},
    {"freecameraspeedup", "camera.freeCameraSpeed"}, {"freecameraspeeddown", "camera.freeCameraSpeed"},
});
inline constexpr RowUnder const* rowUnder(std::string_view row) {
    if (row.empty()) return nullptr;
    for (auto const& entry : rowsUnder)
        if (entry.row == row) return &entry;
    return nullptr;
}
// An option's id has its group before a dot; an action's id has none, a fixed press's name starts with
// "fixed." (the tests hold all three).
inline constexpr bool declaresKey(RowUnder const& entry) {
    return entry.row.find('.') == std::string_view::npos || entry.row.starts_with("fixed.");
}
// The rows a setting needs: it works while one of them is on; the second may be empty.
struct RowNeed {
    std::string_view row;
    std::array<std::string_view, 2> needs;
};
inline constexpr std::optional<RowNeed> rowNeed(std::string_view option) {
    auto const* entry = rowUnder(option);
    if (!entry || declaresKey(*entry)) return std::nullopt;
    if (entry->also.empty()) return RowNeed{entry->row, {entry->under, {}}};
    return RowNeed{entry->row, {entry->also, entry->under}};
}
// Why a setting row does nothing now. The main switch speaks first: while it is off, turning
// the needed row on would not make the row work.
enum class RowPause { None, MainSwitch, NeededRow };
inline RowPause rowPause(std::string_view feature, std::string_view option, Settings const& value) {
    if (effectsPaused(feature, value)) return RowPause::MainSwitch;
    auto need = rowNeed(option);
    if (!need) return RowPause::None;
    for (auto id : need->needs) {
        auto needed = id.empty() ? nullptr : settings::find(id);
        if (!needed) continue;
        auto current = needed->read(value);
        if (auto state = std::get_if<bool>(&current); state && *state) return RowPause::None;
    }
    return RowPause::NeededRow;
}
// Dimming says "the row above is off": the main switch, or the one row this row is under. A row that
// leans on more than one row is a child of none and stays lit; the footer and the toast still say why (L-476).
inline bool rowDims(std::string_view feature, std::string_view option, Settings const& value) {
    auto const pause = rowPause(feature, option, value);
    return pause == RowPause::MainSwitch || (pause == RowPause::NeededRow && rowUnder(option)->also.empty());
}

// MapCache: the world map's saved data for this world, with a delete button.
// SavedData: which saved data the joined server uses, linking to General > Saved data (L-343).
// Fixed: a press that is not a binding (input::fixedPresses), read-only in Hotkeys (L-372).
enum class RowKind { Section, Feature, Option, Action, Layout, MapCache, SavedData, BandLayout, Fixed };
// While its feature's switch is off, a setting row is drawn dimmed whole;
// command rows (actions, the HUD layout link, the saved data and map data
// rows) stay at full strength (DESIGN "Screens", L-335).
inline constexpr bool dimsWhenPaused(RowKind kind) { return kind == RowKind::Option; }
// How strongly a dimmed row is drawn: its guide, name, control and key alike.
inline constexpr float pausedRowOpacity = .45f;
// The features whose data is kept per world and server.
inline constexpr bool keepsSavedData(std::string_view feature) {
    return feature == "savedData" || feature == "waypoints" || feature == "worldMap" || feature == "schematic";
}
// HUD features link to their element in the layout editor instead of listing
// placement and look rows (docs/HUD.md).
inline std::optional<HudElementId> layoutElement(std::string_view feature) {
    if (feature == "infoHud") return HudElementId::Info;
    if (feature == "targetInfo") return HudElementId::Target;
    if (feature == "automationStatus") return HudElementId::Status;
    if (feature == "toasts") return HudElementId::Toast;
    if (feature == "zoom") return HudElementId::Magnification;
    if (feature == "durabilityHud") return HudElementId::Durability;
    if (feature == "minimap") return HudElementId::Minimap;
    if (feature == "schematicHud") return HudElementId::Schematic;
    if (feature == "playerList") return HudElementId::PlayerList;
    if (feature == "lookInside") return HudElementId::Container;
    if (feature == "inventoryHud") return HudElementId::Inventory;
    if (feature == "usedSlots") return HudElementId::UsedSlots;
    if (feature == "offhandSlot") return HudElementId::OffhandSlot;
    if (feature == "gameHud") return HudElementId::Chat;
    if (feature == "statusEffects") return HudElementId::StatusEffects;
    return std::nullopt;
}
// Features with a page on the item screens' bands link to the bands' editor with that page (L-375).
inline std::optional<recipes::band::Page> bandPageOf(std::string_view feature) {
    if (feature == "recipes") return recipes::band::Page::Items;
    if (feature == "plan") return recipes::band::Page::Plan;
    return std::nullopt;
}
// Every element a feature places: Game HUD has four, its row links to the first.
inline std::vector<HudElementId> placedElements(std::string_view feature) {
    if (feature == "gameHud")
        return {HudElementId::Chat, HudElementId::PaperDoll, HudElementId::Scoreboard, HudElementId::BossBars};
    if (auto element = layoutElement(feature)) return {*element};
    return {};
}
inline constexpr std::string_view layoutLinkLabel(HudElementId id) {
    return id == HudElementId::Toast ? "layoutLinkToast"
        : id == HudElementId::Magnification ? "layoutLinkMagnification" : "layoutLink";
}
// Action labels carry a catalog prefix that the settings UI strips.
inline std::string actionName(std::string label) {
    constexpr std::string_view prefix = "Lamium: ";
    if (label.starts_with(prefix)) label.erase(0, prefix.size());
    return label;
}
// The row a key acts on (L-474): it sits right under that row, not with the commands at the end.
inline constexpr std::string_view rowOfKey(input::Action action) {
    auto const* entry = rowUnder(input::actions[static_cast<size_t>(action)].id);
    return entry ? entry->under : std::string_view{};
}
// Under its row a held key is named short ("Flip while held"); named alone it keeps its whole name.
inline constexpr bool shortUnderRow(input::Action action) {
    return action == input::Action::HideWaypoints || action == input::Action::RadarFaces;
}
inline std::string actionTranslationKey(input::Action action, bool child = false) {
    if (child && action == input::Action::FreeCameraSpeedUp) return "freeCameraSpeedUp";
    if (child && action == input::Action::FreeCameraSpeedDown) return "freeCameraSpeedDown";
    if (child && action == input::Action::HideWaypoints) return "waypointsWorldFlip";
    if (child && action == input::Action::RadarFaces) return "radarFacesSwap";
    return "key.Lamium." + std::string(input::actions[static_cast<size_t>(action)].id);
}
// The catalog's name key for a feature id; empty for an unknown id.
inline constexpr std::string_view featureNameKey(std::string_view id) {
    for (auto const& feature : features)
        if (feature.id == id) return feature.name;
    return {};
}
// What a toggle toast names: the feature; a child switch's label follows it (Actions.cpp).
inline std::string_view toggleToastKey(input::Action action) {
    return featureNameKey(input::actions[static_cast<size_t>(action)].feature);
}
// Hotkeys found by key: only actions whose binding uses these inputs.
struct KeyFilter {
    input::Chord pressed;
    input::Bindings bindings;
    std::vector<int> dropKeys, inventoryKeys; // the game's drop and inventory keys, for the fixed presses that use them
};
struct SettingsRow;
inline void markRowsUnder(std::vector<SettingsRow>& rows);
struct SettingsRow {
    RowKind kind;
    FeatureInfo const* feature = nullptr;
    settings::Option const* option = nullptr;
    std::optional<input::Action> action;
    std::string_view section;
    std::optional<HudElementId> layout; // Layout rows
    std::optional<recipes::band::Page> bandPage; // BandLayout rows: the page the bands' editor opens with
    int children = 0;       // Feature rows: expandable content
    bool expanded = false;  // Feature rows
    bool lastChild = false; // Child rows: end of the tree guide at its level
    bool under = false;     // Child rows: belongs to the row above, drawn one step in (L-475)
    bool guidePasses = false; // Rows under a row: the feature's guide goes on to a later row
    std::string_view group; // Section rows: the group they head
    int press = -1; // Fixed rows: the index in input::fixedPresses
    bool heading() const { return kind == RowKind::Feature; }
    bool selectable() const { return kind != RowKind::Section; }
    bool child() const {
        return kind == RowKind::Option || kind == RowKind::Action || kind == RowKind::Layout || kind == RowKind::MapCache
            || kind == RowKind::SavedData || kind == RowKind::BandLayout || kind == RowKind::Fixed;
    }
    bool operator==(SettingsRow const& other) const {
        return kind == other.kind && feature == other.feature && option == other.option
            && action == other.action && section == other.section && layout == other.layout && bandPage == other.bandPage
            && group == other.group && press == other.press;
    }
};
// The id a child row is declared by in `rowsUnder`: an option's, an action's, or a fixed press's name.
inline std::string_view declaredId(SettingsRow const& row) {
    if (row.kind == RowKind::Option && row.option) return row.option->id;
    if (row.kind == RowKind::Action && row.action) return input::actions[static_cast<size_t>(*row.action)].id;
    if (row.kind == RowKind::Fixed && row.press >= 0) return input::fixedPresses[static_cast<size_t>(row.press)].name;
    return {};
}
// The binding a row carries: its own action, a keyed option's, a feature's toggle key.
inline std::optional<input::Action> rowAction(SettingsRow const& row) {
    if (row.kind == RowKind::Action) return row.action;
    if (row.kind == RowKind::Option && row.option) return optionAction(row.option->id);
    if (row.kind == RowKind::Feature && row.feature) return primaryAction(*row.feature);
    return std::nullopt;
}
// What a row's key cell binds: its action's key, or the row's own (L-472).
inline std::optional<input::Target> rowTarget(SettingsRow const& row) {
    if (auto action = rowAction(row)) return input::Target(*action);
    if (row.kind == RowKind::Option && row.option && takesRowKey(*row.option)) return input::Target(row.option->id);
    return std::nullopt;
}
// The feature whose rows carry an action's key: a keyed option's feature
// when the key sits on that option's row (L-423).
inline std::string_view keyFeature(input::Action action) {
    for (auto const& option : settings::options)
        if (optionAction(option.id) == action) return option.feature;
    return input::actions[static_cast<size_t>(action)].feature;
}
// Category is a section key, or empty for all sections. A query searches every
// section and initially expands features whose settings, but not name, match it.
// Rows are headed by group in every view, a category of one group by its own name (L-340).
// Presentation independent of Minecraft objects, so it is testable without rendering.
template<class Translate>
std::vector<SettingsRow> buildSettingsRows(bool hotkeys, std::string_view category, SearchQuery const& query,
    std::set<std::string_view> const& expanded, Translate translate,
    std::set<std::string_view> const& searchCollapsed = {}, KeyFilter const* keys = nullptr) {
    std::vector<SettingsRow> rows;
    bool const searching = query.value().find_first_not_of(' ') != std::string::npos;
    if (searching) category = {};
    std::string_view lastGroup;
    for (auto const& group : groups) {
        auto const section = group.section;
        if (!category.empty() && category != section) continue;
        auto sectionRow = [&] {
            if (group.key != lastGroup) {
                SettingsRow row{RowKind::Section, nullptr, nullptr, {}, section, std::nullopt, std::nullopt};
                row.group = group.key;
                rows.push_back(row);
            }
            lastGroup = group.key;
        };
        for (auto member : group.features) {
            auto found = std::find_if(features.begin(), features.end(), [&](FeatureInfo const& f) { return f.id == member; });
            if (found == features.end()) continue;
            auto const& feature = *found;
            std::string scope = std::string(feature.id) + " " + translate(feature.name) + " "
                + translate(feature.description) + " " + translate(section) + " " + translate(group.key);
            auto primary = primaryAction(feature);
            std::vector<size_t> actionOrder;
            for (size_t i = 0; i < input::actions.size(); ++i)
                if (input::actions[i].feature == feature.id) actionOrder.push_back(i);
            std::stable_sort(actionOrder.begin(), actionOrder.end(), [](size_t a, size_t b) {
                return actionRank(static_cast<input::Action>(a)) < actionRank(static_cast<input::Action>(b));
            });
            std::vector<SettingsRow> children;
            auto addFixed = [&](size_t i) {
                SettingsRow row{RowKind::Fixed, &feature, nullptr, {}, section, std::nullopt, std::nullopt};
                row.press = static_cast<int>(i);
                children.push_back(row);
            };
            for (auto const& option : settings::options) {
                if (option.feature != feature.id || option.id == feature.toggle) continue;
                if (editorOnly(option)) continue;
                if (rowUnder(option.id)) continue; // Listed under its row, below.
                // Hotkeys lists the options that carry a key; a gesture's switch is its fixed row there.
                // The rows declared under one follow it, also where Hotkeys leaves the row itself out; a row that
                // leans on two rows is a plain one and may have rows under it (the restrictions' height).
                auto list = [&](auto const& self, settings::Option const& listed) -> void {
                    if (!hotkeys || optionAction(listed.id) || takesRowKey(listed))
                        children.push_back({RowKind::Option, &feature, &listed, {}, section});
                    for (auto const& entry : rowsUnder) {
                        if (entry.under != listed.id) continue;
                        if (auto const* dependent = settings::find(entry.row)) { self(self, *dependent); continue; }
                        for (size_t i = 0; i < input::fixedPresses.size(); ++i)
                            if (input::fixedPresses[i].name == entry.row) addFixed(i);
                        for (size_t i : actionOrder)
                            if (auto action = static_cast<input::Action>(i); input::actions[i].id == entry.row && action != primary)
                                children.push_back({RowKind::Action, &feature, nullptr, action, section});
                    }
                };
                list(list, option);
            }
            for (size_t i : actionOrder) {
                auto action = static_cast<input::Action>(i);
                if (input::actions[i].feature == feature.id && action != primary && !shownOnOption(action) && rowOfKey(action).empty())
                    children.push_back({RowKind::Action, &feature, nullptr, action, section});
            }
            // Fixed presses (L-372): read-only rows after the bindings. On the settings screen a gesture with
            // its own switch is that switch's row, which shows the keys. One declared under a row is there already.
            for (size_t i = 0; i < input::fixedPresses.size(); ++i) {
                auto const& press = input::fixedPresses[i];
                if (press.feature != feature.id || (!hotkeys && !press.option.empty()) || rowUnder(press.name)) continue;
                addFixed(i);
            }
            if (!hotkeys) {
                // Info lines keep catalog order (grouped by kind), not the HUD's
                // order: the HUD layout arranges them (L-219).
                if (auto element = layoutElement(feature.id))
                    children.push_back({RowKind::Layout, &feature, nullptr, {}, section, element});
                if (auto page = bandPageOf(feature.id))
                    children.push_back({RowKind::BandLayout, &feature, nullptr, {}, section, std::nullopt, page});
                if (feature.id == "worldMap") children.push_back({RowKind::MapCache, &feature, nullptr, {}, section});
                if (keepsSavedData(feature.id)) children.push_back({RowKind::SavedData, &feature, nullptr, {}, section});
            }
            auto childText = [&](SettingsRow const& row) {
                if (row.kind == RowKind::MapCache) return std::string(translate("mapCache"));
                if (row.kind == RowKind::BandLayout) return std::string(translate("band.layoutLink"));
                if (row.kind == RowKind::SavedData) return std::string(translate("savedData.row")) + " " + translate("feature.savedData");
                if (row.layout) return std::string(translate(layoutLinkLabel(*row.layout))) + " " + translate("nav.hudLayout");
                if (row.kind == RowKind::Fixed) {
                    auto const& press = input::fixedPresses[static_cast<size_t>(row.press)];
                    auto const* option = press.option.empty() ? nullptr : settings::find(press.option);
                    return std::string(translate(option ? option->label : press.name));
                }
                if (row.option) return std::string(row.option->id) + " " + translate(row.option->label);
                // The child label shown here, plus the Hotkeys name as an alias.
                return std::string(input::actions[static_cast<size_t>(*row.action)].id) + " "
                    + translate(actionTranslationKey(*row.action, true)) + " " + translate(actionTranslationKey(*row.action));
            };
            // A hit row that belongs to a row brings that row with it (L-475): without it the row would read
            // as a plain one. Where the view has no such row (Hotkeys lists no slider) it stays alone.
            auto hits = [&](auto&& matches) {
                std::vector<bool> hit(children.size());
                for (size_t i = 0; i < children.size(); ++i) hit[i] = matches(children[i]);
                for (size_t i = 0; i < children.size(); ++i) {
                    if (!hit[i]) continue;
                    auto const* entry = rowUnder(declaredId(children[i]));
                    if (!entry || !entry->also.empty()) continue; // more than one row: a plain row, found alone
                    for (size_t j = 0; j < i; ++j)
                        if (children[j].kind == RowKind::Option && children[j].option->id == entry->under) hit[j] = true;
                }
                std::vector<SettingsRow> matching;
                for (size_t i = 0; i < children.size(); ++i)
                    if (hit[i]) matching.push_back(children[i]);
                return matching;
            };
            if (hotkeys) {
                // Hotkeys (L-372): the same tree, always open, only rows with a key. A hit child shows under its
                // parent without its siblings; a parent hit, or a parent pressed while searching, shows them all.
                bool const hasPrimary = primary && !input::retired(*primary);
                if (!hasPrimary && children.empty()) continue;
                auto uses = [&](SettingsRow const& row) {
                    if (row.kind == RowKind::Fixed) return input::fixedUses(input::fixedPresses[static_cast<size_t>(row.press)], keys->pressed, {keys->dropKeys, keys->inventoryKeys, &keys->bindings});
                    auto const target = rowTarget(row);
                    return target && input::chordUses(input::effectiveChord(keys->bindings, *target), keys->pressed);
                };
                bool const self = keys ? hasPrimary && input::chordUses(input::effectiveChord(keys->bindings, *primary), keys->pressed)
                                       : query.matches(scope);
                auto const matching = hits([&](SettingsRow const& child) { return keys ? uses(child) : query.matches(scope + " " + childText(child)); });
                if (!self && matching.empty()) continue;
                bool const all = (!keys && self) || (!keys && !searching) || expanded.contains(feature.id);
                auto const& shown = all ? children : matching;
                sectionRow();
                SettingsRow heading{RowKind::Feature, &feature, nullptr, {}, section};
                heading.children = static_cast<int>(children.size());
                heading.expanded = all || matching.size() == children.size();
                rows.push_back(heading);
                for (size_t i = 0; i < shown.size(); ++i) {
                    rows.push_back(shown[i]);
                    rows.back().lastChild = i + 1 == shown.size();
                }
                continue;
            }
            bool self = query.matches(scope);
            std::vector<SettingsRow> matching;
            if (!self) {
                matching = hits([&](SettingsRow const& child) { return query.matches(scope + " " + childText(child)); });
                if (matching.empty()) continue;
            }
            bool open = !children.empty() && (expanded.contains(feature.id)
                || (!self && !searchCollapsed.contains(feature.id)));
            auto const& shown = self ? children : matching;
            sectionRow();
            SettingsRow heading{RowKind::Feature, &feature, nullptr, {}, section};
            heading.children = static_cast<int>(children.size());
            heading.expanded = open;
            rows.push_back(heading);
            if (!open) continue;
            for (size_t i = 0; i < shown.size(); ++i) {
                rows.push_back(shown[i]);
                rows.back().lastChild = i + 1 == shown.size();
            }
        }
    }
    markRowsUnder(rows);
    return rows;
}

// Option labels are "Name: {value}" patterns. Split them into a column name and
// a value pattern without adding a second catalog of translations. The split
// is the last ": " before the value, so a name with a colon of its own
// ("Wheel: one item: {}") stays whole.
struct LabelParts { std::string name, value; };
inline LabelParts splitLabel(std::string_view pattern) {
    auto split = pattern.rfind(": ", pattern.find('{'));
    if (split == std::string_view::npos) {
        auto brace = pattern.find('{');
        std::string name(pattern.substr(0, brace));
        while (!name.empty() && name.back() == ' ') name.pop_back();
        return {name, "{}"};
    }
    return {std::string(pattern.substr(0, split)), std::string(pattern.substr(split + 2))};
}
// The note of a row whose needed rows are off: the footer's sentence (help) or the short form a toast adds.
template<class Translate>
std::string rowNeedNote(RowNeed const& need, bool help, Translate translate) {
    auto name = [&](std::string_view id) {
        auto option = settings::find(id);
        return option ? splitLabel(translate(option->label)).name : std::string(id);
    };
    auto first = name(need.needs[0]);
    if (need.needs[1].empty())
        return std::vformat(std::string(translate(help ? "help.rowNeedOff" : "rowNeedOff")), std::make_format_args(first));
    auto second = name(need.needs[1]);
    return std::vformat(std::string(translate(help ? "help.rowNeedsOff" : "rowNeedsOff")), std::make_format_args(first, second));
}
// A row declared under another sits right under it: only rows declared under the same row may lie
// between (L-464 check 5, L-474). True for a row that declares nothing.
inline bool underItsRow(std::vector<SettingsRow> const& rows, size_t index) {
    auto const* entry = rowUnder(declaredId(rows[index]));
    if (!entry) return true;
    for (size_t above = index; above-- > 0;) {
        auto const id = declaredId(rows[above]);
        if (id.empty()) return false;
        if (rows[above].kind == RowKind::Option && (id == entry->under || id == entry->also)) return true;
        auto const* other = rowUnder(id);
        if (!other || other->under != entry->under) return false;
    }
    return false;
}
// Command rows come after a feature's setting rows (L-464 check 9; DESIGN "Screens"), but for a key that
// acts on one row only, which sits under that row (L-474).
inline bool settingsBeforeCommands(std::vector<SettingsRow> const& rows) {
    bool command = false;
    for (auto const& row : rows) {
        if (!row.child()) command = false;
        else if ((row.kind == RowKind::Action || row.kind == RowKind::Fixed) && rowUnder(declaredId(row))) continue;
        else if (row.kind != RowKind::Option) command = true;
        else if (command) return false;
    }
    return true;
}
// A row that belongs to the row above it (L-475): drawn one step in with a guide of its own. The list
// stays flat, so a view that has no such row above shows the row as a plain one. A row that leans on
// more than one row is a child of none: it stands after them as a plain row and only dims (L-476).
inline bool belongsToRowAbove(std::vector<SettingsRow> const& rows, size_t index) {
    auto const* entry = rowUnder(declaredId(rows[index]));
    return entry && entry->also.empty() && underItsRow(rows, index);
}
// Marks them, and ends each guide where its level ends: a feature's guide at its last row that is not
// under another, a row's own guide at the last row under it.
inline void markRowsUnder(std::vector<SettingsRow>& rows) {
    for (size_t i = 0; i < rows.size(); ++i) rows[i].under = rows[i].child() && belongsToRowAbove(rows, i);
    bool later = false; // a row of the feature's own level comes after this one
    for (size_t i = rows.size(); i-- > 0;) {
        auto& row = rows[i];
        if (!row.child()) { later = false; continue; }
        if (row.under) {
            row.guidePasses = later;
            row.lastChild = i + 1 == rows.size() || !rows[i + 1].under;
        } else {
            row.lastChild = !later;
            later = true;
        }
    }
}
// The name an action's row shows. A held key is short only while its row is right above: a search or
// Hotkeys' pressed-key filter can list the key without it.
inline std::string actionRowNameKey(std::vector<SettingsRow> const& rows, size_t index) {
    auto const action = *rows[index].action;
    return actionTranslationKey(action, !shortUnderRow(action) || underItsRow(rows, index));
}
// An option's value as its stepper or slider shows it: a choice's name, or a number in its label's pattern.
template<class Translate>
std::string optionValueText(settings::Option const& option, settings::OptionValue const& value, Translate translate) {
    auto pattern = splitLabel(std::string(translate(option.label))).value;
    try {
        if (auto choice = std::get_if<settings::ChoiceValue>(&value)) return std::string(translate(choice->label));
        if (auto number = std::get_if<float>(&value)) {
            // A 0 that is not a quantity says what it does: no limit, or the row does nothing (L-469).
            if (option.numeric && !option.numeric->zero.empty() && *number == 0) return std::string(translate(option.numeric->zero));
            if (option.numeric && !option.numeric->negative.empty() && *number < 0) {
                float const size = -*number;
                return std::vformat(std::string(translate(option.numeric->negative)), std::make_format_args(size));
            }
            if (option.numeric && option.numeric->names)
                return std::string(translate(option.numeric->names[static_cast<size_t>(
                    std::clamp(std::lround(*number - option.numeric->minimum), 0L,
                               std::lround(option.numeric->maximum - option.numeric->minimum)))]));
            float secondary = option.numeric ? *number * option.numeric->secondary : 0;
            return std::vformat(pattern, std::make_format_args(*number, secondary));
        }
    } catch (std::exception const&) {}
    return {};
}
// An action named alone (conflict tip, capture line, Hotkeys' footer) is composed from the tree like a
// toggle toast (L-372): the feature alone for its toggle key, "Feature > option" for a keyed option,
// "Feature > child" for a child action. ASCII " > ": another sign changes the font in English.
inline bool namedByTree(input::Action action) {
    auto const& id = input::actions[static_cast<size_t>(action)].feature;
    for (auto const& feature : features)
        if (feature.id == id && feature.primary == action) return true;
    return shownOnOption(action);
}
template<class Translate>
std::string actionTitle(input::Action action, Translate translate) {
    auto const& id = input::actions[static_cast<size_t>(action)].feature;
    auto const nameKey = featureNameKey(id);
    std::string const feature = nameKey.empty() ? std::string(id) : std::string(translate(nameKey));
    for (auto const& info : features)
        if (info.id == id && info.primary == action) return feature;
    for (auto const& option : settings::options)
        if (optionAction(option.id) == action) return feature + " > " + splitLabel(translate(option.label)).name;
    return feature + " > " + actionName(std::string(translate(actionTranslationKey(action, !shortUnderRow(action)))));
}
// A row's own key is named as a keyed option's: "Feature > option".
template<class Translate>
std::string targetTitle(input::Target target, Translate translate) {
    if (!target.isRow()) return actionTitle(target.action, translate);
    auto const* option = settings::find(target.row);
    if (!option) return std::string(target.row);
    auto const nameKey = featureNameKey(option->feature);
    return (nameKey.empty() ? std::string(option->feature) : std::string(translate(nameKey))) + " > "
        + splitLabel(translate(option->label)).name;
}
// Reset a settings category: every option owned by its features and the HUD
// placement of their elements. Key bindings stay; Hotkeys has its own reset.
inline void resetSection(Settings& value, std::string_view section) {
    Settings const defaults{};
    for (auto const& option : settings::options)
        if (featureSection(option.feature) == section) settings::resetOption(value, option, defaults);
    for (auto const& feature : features)
        if (featureSection(feature.id) == section)
            for (auto element : placedElements(feature.id))
                settings::hudElement(value, element) = settings::hudElement(defaults, element);
}
}
