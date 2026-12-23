#pragma once
#include <algorithm>
#include <array>
#include <compare>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace lamium::input {
enum class Device { Key, Mouse, Wheel };
struct Token {
    Device device;
    int code;
    auto operator<=>(Token const&) const = default;
};
enum class Action { Settings, Zoom, NightVision, Sort, ChunkBorders, HideOffhand, Hitboxes, ToolSwitch, InfoHud, TargetInfo, DebugView, BreakingRestriction, CaptureBreaking, ResetBreaking, CycleBreakingMode, Freelook, LightOverlay, HandRestock, PermanentSneak, PeriodicAttack, PeriodicUse, ToggleShapes, OpenShapes, FreeCamera, OpenHotkeys, OpenHudLayout, CycleAttackMode, CycleUseMode, AttackHeldOnly, UseHeldOnly, PermanentSprint, EdgeGuard, FakeOffhand, FakeOffhandUse, Transfer, ToolGuard, ElytraSwap, ElytraSwapKey, FreeCameraSpeedUp, FreeCameraSpeedDown, HideWeather, HideParticles, HideBossBars, HideNausea, HideWater, HideLava, HidePowderSnow, Minimap, MinimapZoomIn, MinimapZoomOut, MinimapView, MinimapEnlarge, AddWaypoint, HideWaypoints, OpenWaypoints, OpenWorldMap, TogglePreviews, ToggleDurability, ToggleSorting, ToggleHideEffects, ToggleDurabilityHud, ToggleAutomationStatus, ToggleRadar, ToggleWaypoints, ToggleWorldMap, RadarFaces, ToggleOffhandSlot, ToggleSaturation, ToggleFoodValues, WeaponSwitch, ToggleSchematic, OpenSchematics, ToggleSchematicHud, NearestMistake, SelectLookedPlacement, NextPlacement, MovePlacementForward, MovePlacementBack, MovePlacementHere, RotatePlacement, MirrorPlacement, LayerUp, LayerDown, MovePlacementLeft, MovePlacementRight, MovePlacementUp, MovePlacementDown, LayerHere, OpenSchematicFiles, OpenSchematicCheck, OpenSchematicMaterials, OpenSchematicPlaced, SwapOffhand, ToggleOffhandSwap, SchematicCorner1, SchematicCorner2, SaveSchematicArea, SchematicMenu, AdjustSchematic, ToggleDeathRestore, HideDistanceFog, ToggleLockedTrades, ToggleEnglishSearch, PlayerList, ToggleInventoryHud, ToggleUsedSlots, ToggleConnectedTextures, HidePortal, ToggleStatusEffects, OpenCalculator, ToggleRepeatTrades, ToggleSkipServerPacks, ToggleChatPosition, CycleMoveTarget, CycleLayerAxis, CycleLayerMode, ToggleLayerKeep, ResetPlacementTurn, RotatePlacementBack, PreviousPlacement, TogglePlacementShown, TogglePlacementExtras, TogglePlacementEntities, ClearSchematicArea, OpenSchematicKeys, ToggleMistakeMarks, ToggleIgnoreSignal, ToggleLitAsState, ToggleIgnoreGrowth, ToggleBookPaste, SneakPlacement, ToggleMapMarks, ToggleSlimeChunks, ToggleIgnoreSignText, ToggleIgnoreBlockEntities, TargetMeasure, TargetDetails, TargetPosition, CycleToolDrop, ToggleBlockHighlight, HighlightAimedBlock, OpenBlockHighlight, TogglePaperDollPosition, ToggleScoreboardPosition, ToggleGameHud, OpenEnchantOrder, ToggleWorkPenalty, ToggleItemDetails, ToggleItemTooltip, ToggleItemStew, ToggleItemId, ToggleItemTags, ToggleItemNbt, ToggleBossBarPosition, OpenSavedData, OpenGameLanguage, MinimapNetherView, IgnoreLookedBlock, ToggleRecipes, ShowRecipes, ShowUses, RecipeBack, RecipeFavorite, RecipeWanted, MassCraft, ToggleMassCraft, TogglePlan, ToggleStores, FocusSearch, TargetBlockData, TakeOne, TakeStack, TogglePlacementAssist, ToggleSmoothCamera, TogglePaperDollAlways, ToggleEntityHighlight, HighlightAimedEntity, OpenEntityHighlight, RedstoneOverlay, BeaconRange, SimulatedChunks, ToggleMapSimulated, SwiftMining, SwiftPlacement, PlacementRestriction, RestrictionFaces, PlacementFace, LookInside, Count };
enum class Behavior { Press, Hold, Toggle };
// Ordinary chords are order-sensitive and yield to a more specific chord
// completed by the same press. Modifier-like chords (held camera keys) match
// in any order and stay active when a longer chord starts on top of them.
enum class Matching { Ordinary, Modifier };
struct ActionInfo { std::string_view id, feature; Behavior behavior; int defaultKey = 0; Matching matching = Matching::Ordinary; };
inline constexpr auto actions = std::to_array<ActionInfo>({
    {"settings", "settings", Behavior::Press, 0x4C},
    {"zoom", "zoom", Behavior::Hold, 0x43, Matching::Modifier},
    {"nightvision", "nightVision", Behavior::Toggle},
    {"sort", "sorting", Behavior::Press}, // no key since L-359: R is the recipe key on an item screen
    {"chunkborders", "chunkBorders", Behavior::Toggle},
    {"hideoffhand", "hideOffhand", Behavior::Toggle},
    {"hitboxes", "hitboxes", Behavior::Toggle},
    {"toolswitch", "toolSwitch", Behavior::Toggle},
    {"infohud", "infoHud", Behavior::Toggle},
    {"targetinfo", "targetInfo", Behavior::Toggle},
    {"debugview", "debugView", Behavior::Toggle, 0x72},
    {"breakingrestriction", "restrictions", Behavior::Toggle},
    // Retired by L-15 (the press anchors); kept because ids are saved.
    {"capturebreaking", "", Behavior::Press},
    {"resetbreaking", "", Behavior::Press},
    {"cyclebreakingmode", "restrictions", Behavior::Press},
    {"freelook", "freelook", Behavior::Hold, 0, Matching::Modifier},
    {"lightoverlay", "lightOverlay", Behavior::Toggle},
    {"handrestock", "handRestock", Behavior::Toggle},
    {"permanentsneak", "permanentSneak", Behavior::Toggle},
    {"periodicattack", "periodicAttack", Behavior::Toggle},
    {"periodicuse", "periodicUse", Behavior::Toggle},
    {"toggleshapes", "shapes", Behavior::Toggle},
    {"openshapes", "shapes", Behavior::Press},
    {"freecamera", "freecamera", Behavior::Toggle},
    {"openhotkeys", "settings", Behavior::Press},
    {"openhudlayout", "settings", Behavior::Press},
    // Auto Attack / Auto Use: the periodic* ids above are their on/off switch.
    {"cycleattackmode", "periodicAttack", Behavior::Press},
    {"cycleusemode", "periodicUse", Behavior::Press},
    // Fast click only while held; the ids predate it becoming a switch.
    {"cycleattacktrigger", "periodicAttack", Behavior::Toggle},
    {"cycleusetrigger", "periodicUse", Behavior::Toggle},
    {"permanentsprint", "permanentSprint", Behavior::Toggle},
    {"edgeguard", "edgeGuard", Behavior::Toggle},
    {"fakeoffhand", "fakeOffhand", Behavior::Toggle},
    {"fakeoffhanduse", "fakeOffhand", Behavior::Hold},
    {"transfer", "transfer", Behavior::Toggle},
    {"toolguard", "toolGuard", Behavior::Toggle},
    {"elytraswap", "elytraSwap", Behavior::Toggle},
    {"elytraswapkey", "elytraSwap", Behavior::Press},
    {"freecameraspeedup", "freecamera", Behavior::Press},
    {"freecameraspeeddown", "freecamera", Behavior::Press},
    {"hideweather", "hideEffects", Behavior::Toggle},
    {"hideparticles", "hideEffects", Behavior::Toggle},
    {"hidebossbars", "gameHud", Behavior::Press},
    {"hidenausea", "hideEffects", Behavior::Toggle},
    {"hidewater", "hideEffects", Behavior::Toggle},
    {"hidelava", "hideEffects", Behavior::Toggle},
    {"hidepowdersnow", "hideEffects", Behavior::Toggle},
    {"minimap", "minimap", Behavior::Toggle},
    {"minimapzoomin", "minimap", Behavior::Press},
    {"minimapzoomout", "minimap", Behavior::Press},
    {"minimapview", "minimap", Behavior::Press},
    {"minimapenlarge", "minimap", Behavior::Hold},
    {"addwaypoint", "waypoints", Behavior::Press},
    {"hidewaypoints", "waypoints", Behavior::Hold},
    {"openwaypoints", "waypoints", Behavior::Press},
    {"openworldmap", "worldMap", Behavior::Press, 0x4D},
    // Every saved feature switch can be bound (SETTINGS-KEYMAP rule 1).
    {"previews", "previews", Behavior::Toggle},
    {"durability", "itemDetails", Behavior::Toggle},
    {"sorting", "sorting", Behavior::Toggle},
    {"hideeffects", "hideEffects", Behavior::Toggle},
    {"durabilityhud", "durabilityHud", Behavior::Toggle},
    {"automationstatus", "automationStatus", Behavior::Toggle},
    {"radar", "radar", Behavior::Toggle},
    {"waypoints", "waypoints", Behavior::Toggle},
    {"worldmap", "worldMap", Behavior::Toggle},
    {"radarfaces", "radar", Behavior::Hold},
    {"offhandslot", "offhandSlot", Behavior::Toggle},
    {"saturation", "saturation", Behavior::Toggle},
    {"foodvalues", "itemDetails", Behavior::Toggle},
    {"weaponswitch", "weaponSwitch", Behavior::Toggle},
    {"schematic", "schematic", Behavior::Toggle},
    {"openschematics", "schematic", Behavior::Press},
    {"schematichud", "schematicHud", Behavior::Toggle},
    {"nearestmistake", "schematicShow", Behavior::Press},
    {"selectlookedplacement", "schematicMove", Behavior::Press},
    {"nextplacement", "schematicPlacement", Behavior::Press},
    {"moveplacementforward", "schematicMove", Behavior::Press},
    {"moveplacementback", "schematicMove", Behavior::Press},
    {"moveplacementhere", "schematicMove", Behavior::Press},
    {"rotateplacement", "schematicPlacement", Behavior::Press},
    {"mirrorplacement", "schematicPlacement", Behavior::Press},
    {"layerup", "schematicLayers", Behavior::Press},
    {"layerdown", "schematicLayers", Behavior::Press},
    {"moveplacementleft", "schematicMove", Behavior::Press},
    {"moveplacementright", "schematicMove", Behavior::Press},
    {"moveplacementup", "schematicMove", Behavior::Press},
    {"moveplacementdown", "schematicMove", Behavior::Press},
    {"layerhere", "schematicLayers", Behavior::Press},
    {"openschematicfiles", "schematicScreen", Behavior::Press},
    {"openschematiccheck", "schematicScreen", Behavior::Press},
    {"openschematicmaterials", "schematicScreen", Behavior::Press},
    {"openschematicplaced", "schematicScreen", Behavior::Press},
    // F as in Java: Bedrock has no swap key of its own (L-94, maintainer 2026-10-06).
    {"swapoffhand", "offhandSwap", Behavior::Press, 0x46},
    {"offhandswap", "offhandSwap", Behavior::Toggle},
    {"schematiccorner1", "schematicSave", Behavior::Press},
    {"schematiccorner2", "schematicSave", Behavior::Press},
    {"saveschematicarea", "schematicSave", Behavior::Press},
    {"schematicmenu", "schematicMenu", Behavior::Press},
    {"adjustschematic", "schematicRepeat", Behavior::Hold},
    {"deathrestore", "deathRestore", Behavior::Toggle},
    {"hidedistancefog", "hideEffects", Behavior::Toggle},
    {"lockedtrades", "lockedTrades", Behavior::Toggle},
    {"englishsearch", "englishSearch", Behavior::Toggle},
    {"playerlist", "playerList", Behavior::Hold, 0x09}, // Tab
    {"inventoryhud", "inventoryHud", Behavior::Toggle},
    {"usedslots", "usedSlots", Behavior::Toggle},
    {"connectedtextures", "connectedTextures", Behavior::Toggle},
    {"hideportal", "hideEffects", Behavior::Toggle},
    {"statuseffects", "statusEffects", Behavior::Toggle},
    {"opencalculator", "calculator", Behavior::Press},
    {"repeattrades", "repeatTrades", Behavior::Toggle},
    {"skipserverpacks", "skipServerPacks", Behavior::Toggle},
    {"chatposition", "gameHud", Behavior::Press},
    {"cyclemovetarget", "schematicMove", Behavior::Press},
    {"cyclelayeraxis", "schematicLayers", Behavior::Press},
    {"cyclelayermode", "schematicLayers", Behavior::Press},
    {"togglelayerkeep", "schematicLayers", Behavior::Press},
    {"resetplacementturn", "schematicPlacement", Behavior::Press},
    {"rotateplacementback", "schematicPlacement", Behavior::Press},
    {"previousplacement", "schematicPlacement", Behavior::Press},
    {"toggleplacementshown", "schematicPlacement", Behavior::Press}, // in Placement since L-183
    {"toggleplacementextras", "schematicShow", Behavior::Press},
    {"toggleplacemententities", "schematicShow", Behavior::Press},
    {"clearschematicarea", "schematicSave", Behavior::Press},
    {"openschematickeys", "schematicScreen", Behavior::Press},
    // The Check switches (L-266), unbound by default.
    {"togglemistakemarks", "schematicCheck", Behavior::Toggle},
    {"toggleignoresignal", "schematicCheck", Behavior::Toggle},
    {"togglelitasstate", "schematicCheck", Behavior::Toggle},
    {"toggleignoregrowth", "schematicCheck", Behavior::Toggle},
    {"bookpaste", "bookPaste", Behavior::Toggle},
    {"sneakplacement", "sneakPlacement", Behavior::Toggle},
    {"mapmarks", "mapMarks", Behavior::Toggle},
    {"slimechunks", "slimeChunks", Behavior::Toggle},
    {"toggleignoresigntext", "schematicCheck", Behavior::Toggle},
    {"toggleignoreblockentities", "schematicCheck", Behavior::Toggle},
    {"targetmeasure", "targetInfo", Behavior::Toggle},
    {"targetdetails", "targetInfo", Behavior::Toggle},
    {"targetposition", "targetInfo", Behavior::Toggle},
    {"cycletooldrop", "toolSwitch", Behavior::Press},
    {"blockhighlight", "blockHighlight", Behavior::Toggle},
    {"highlightaimedblock", "blockHighlight", Behavior::Press},
    {"openblockhighlight", "blockHighlight", Behavior::Press},
    {"paperdollposition", "gameHud", Behavior::Press},
    {"scoreboardposition", "gameHud", Behavior::Press},
    {"gamehud", "gameHud", Behavior::Toggle},
    {"openenchantorder", "enchantOrder", Behavior::Press},
    {"workpenalty", "itemDetails", Behavior::Toggle},
    {"itemdetails", "itemDetails", Behavior::Toggle},
    {"itemtooltip", "itemDetails", Behavior::Toggle},
    {"itemstew", "itemDetails", Behavior::Toggle},
    {"itemid", "itemDetails", Behavior::Toggle},
    {"itemtags", "itemDetails", Behavior::Toggle},
    {"itemnbt", "itemDetails", Behavior::Toggle},
    // Merged into hidebossbars, which cycles the boss bars (L-334).
    {"bossbarposition", "", Behavior::Press},
    {"opensaveddata", "savedData", Behavior::Press},
    {"opengamelanguage", "gameLanguage", Behavior::Press},
    {"minimapnetherview", "minimap", Behavior::Press}, // The Nether view row's own key (L-317)
    {"ignorelookedblock", "schematicShow", Behavior::Press}, // L-183, unbound by default
    {"recipes", "recipes", Behavior::Toggle},
    {"showrecipes", "recipes", Behavior::Press, 0x52}, // R and U over an item on an item screen (L-359)
    {"showuses", "recipes", Behavior::Press, 0x55},
    {"recipeback", "recipes", Behavior::Press, 0x08}, // Backspace, while the recipe view is open
    {"recipefavorite", "recipes", Behavior::Press, 0x41}, // A and W over an item: into the favorites or the wanted items, or out
    {"recipewanted", "plan", Behavior::Press, 0x57},
    // Over an item on a crafting screen (L-165). Its keys match in any order: pressed in another order, a
    // chord that ends in a click left the click to the game, which crafted a stack onto the pointer.
    {"masscrafthold", "massCraft", Behavior::Hold, 0, Matching::Modifier},
    {"masscraft", "massCraft", Behavior::Toggle},
    {"plan", "plan", Behavior::Toggle},
    {"stores", "stores", Behavior::Toggle},
    {"focussearch", "recipes", Behavior::Press}, // Ctrl+F on item screens: the cursor in the search field (L-377)
    {"targetblockdata", "targetInfo", Behavior::Toggle}, // The card's block entity rows (L-395)
    // In creative over an item on an item screen (L-360): one, or a stack, onto the pointer.
    {"takeone", "recipes", Behavior::Press},
    {"takestack", "recipes", Behavior::Press},
    {"placementassist", "schematicAssist", Behavior::Toggle},
    {"smoothcamera", "smoothCamera", Behavior::Toggle},
    {"paperdollalways", "paperDoll", Behavior::Toggle},
    {"entityhighlight", "entityHighlight", Behavior::Toggle},
    {"highlightaimedentity", "entityHighlight", Behavior::Press},
    {"openentityhighlight", "entityHighlight", Behavior::Press},
    {"redstoneoverlay", "redstoneOverlay", Behavior::Toggle},
    {"beaconrange", "shapes", Behavior::Press}, // L-173, unbound by default
    {"simulatedchunks", "simulatedChunks", Behavior::Toggle}, // L-249, unbound by default
    {"mapsimulated", "mapSimulated", Behavior::Toggle}, // L-490, unbound by default
    {"swiftmining", "swiftMining", Behavior::Toggle}, // L-493, unbound by default
    {"swiftplacement", "swiftPlacement", Behavior::Toggle}, // L-59, unbound by default
    {"placementrestriction", "restrictions", Behavior::Toggle}, // L-15, unbound by default
    {"restrictionfaces", "restrictions", Behavior::Toggle}, // L-15, unbound by default
    {"placementface", "restrictions", Behavior::Toggle}, // L-15, unbound by default
    {"lookinside", "lookInside", Behavior::Hold}, // L-501, unbound by default
});
static_assert(actions.size() == static_cast<size_t>(Action::Count));
// Kept for its saved id but no longer shown or dispatched.
constexpr bool retired(Action action) { return actions[static_cast<size_t>(action)].feature.empty(); }
using Chord = std::vector<Token>;
// A settings row's own key (L-472): bound to the row's option and kept by the option's id as
// settings::options spells it (static storage, so the views outlive any copy of the bindings). Only
// bound rows are kept: a row key has no default.
using RowKeys = std::map<std::string_view, Chord>;
// Absent means Lamium's default; an empty chord explicitly unbinds the
// action. Reset removes the override, restoring the default.
struct Bindings : std::array<std::optional<Chord>, static_cast<size_t>(Action::Count)> {
    RowKeys rows;
    bool operator==(Bindings const&) const = default;
};
// What a binding acts on: an action, or a settings row by its option's id.
struct Target {
    Action action = Action::Count;
    std::string_view row;
    constexpr Target(Action action) : action(action) {}
    constexpr explicit Target(std::string_view row) : row(row) {}
    constexpr bool isRow() const { return action == Action::Count; }
    constexpr bool operator==(Target const&) const = default;
};

inline Chord defaultChord(Action action) {
    if (action == Action::MovePlacementForward) return Chord{{Device::Key, 0x12}, {Device::Wheel, 1}};
    if (action == Action::MovePlacementBack) return Chord{{Device::Key, 0x12}, {Device::Wheel, -1}};
    if (action == Action::FakeOffhandUse) return Chord{Token{Device::Mouse, 2}};
    if (action == Action::ChunkBorders) return Chord{{Device::Key, 0x72}, {Device::Key, 0x47}};
    if (action == Action::Hitboxes) return Chord{{Device::Key, 0x72}, {Device::Key, 0x42}};
    if (action == Action::FocusSearch) return Chord{{Device::Key, 0x11}, {Device::Key, 0x46}};
    if (action == Action::TakeOne) return Chord{Token{Device::Mouse, 3}};
    if (action == Action::TakeStack) return Chord{{Device::Key, 0x10}, {Device::Mouse, 3}};
    int key = actions[static_cast<size_t>(action)].defaultKey;
    if (!key) return {};
    return Chord{Token{Device::Key, key}};
}
inline Chord effectiveChord(Bindings const& bindings, Action action) {
    auto const& override = bindings[static_cast<size_t>(action)];
    if (override) return *override;
    return defaultChord(action);
}
inline Chord effectiveChord(Bindings const& bindings, Target target) {
    if (!target.isRow()) return effectiveChord(bindings, target.action);
    auto const found = bindings.rows.find(target.row);
    return found == bindings.rows.end() ? Chord{} : found->second;
}
// Stores an edited binding: an action's override (absent restores its default), or a row's chord (absent or
// empty unbinds it).
inline void setBinding(Bindings& bindings, Target target, std::optional<Chord> chord) {
    if (!target.isRow()) { bindings[static_cast<size_t>(target.action)] = std::move(chord); return; }
    if (chord && !chord->empty()) bindings.rows[target.row] = std::move(*chord);
    else bindings.rows.erase(target.row);
}
// Find by key: a binding uses every pressed input, in any order (Z finds Z
// and Ctrl+Z; Ctrl+Z finds only bindings with both).
inline bool chordUses(Chord const& binding, Chord const& pressed) {
    if (pressed.empty()) return false;
    for (auto token : pressed)
        if (std::find(binding.begin(), binding.end(), token) == binding.end()) return false;
    return true;
}
// Clearing the settings binding would lock the screen shut, so only Reset is
// offered for it. Loading also ignores a stored empty settings binding.
inline constexpr bool canClear(Action action) { return action != Action::Settings; }
// The Settings key also closes the settings screen (L-188), unless it is a
// single key the screen itself uses for editing or moving around.
inline bool closesSettings(Chord const& chord, int key) {
    if (chord.size() != 1 || chord[0].device != Device::Key || chord[0].code != key) return false;
    for (int used : {0x08, 0x09, 0x0d, 0x1b, 0x20, 0x25, 0x26, 0x27, 0x28})
        if (key == used) return false;
    return true;
}
// UI openers close on the same completing press, including mouse chords.
// The caller excludes editing and repeated presses before asking. A lone
// left, right or middle button is the menu's own click, never a close.
inline bool completesMenuBinding(Chord const& chord, Chord const& held, Token press) {
    if (chord.empty() || chord.back() != press) return false;
    if (chord.size() == 1 && press.device == Device::Mouse && press.code <= 3) return false;
    std::ptrdiff_t last = -1;
    for (auto token : chord) {
        if (token.device == Device::Wheel) continue;
        auto at = std::find(held.begin(), held.end(), token);
        if (at == held.end() || at - held.begin() <= last) return false;
        last = at - held.begin();
    }
    return true;
}

// Order is the press order and is significant: the last input completes the
// chord. A wheel impulse is always last.
inline Chord canonicalChord(Chord chord, Behavior behavior) {
    if (chord.size() > 8) throw std::invalid_argument("A binding accepts at most eight inputs");
    int wheels = 0;
    for (auto const token : chord) {
        switch (token.device) {
        case Device::Key:
            if (token.code < 1 || token.code > 255) throw std::invalid_argument("Invalid keyboard code");
            break;
        case Device::Mouse:
            if (token.code < 1 || token.code > 5) throw std::invalid_argument("Invalid mouse button");
            break;
        case Device::Wheel:
            if (token.code != -1 && token.code != 1) throw std::invalid_argument("Invalid wheel direction");
            ++wheels;
            break;
        default: throw std::invalid_argument("Invalid input device");
        }
    }
    if (wheels > 1 || (wheels && behavior == Behavior::Hold))
        throw std::invalid_argument("Wheel impulses cannot be combined or held");
    Chord result;
    for (auto token : chord)
        if (std::find(result.begin(), result.end(), token) == result.end()) result.push_back(token);
    std::stable_partition(result.begin(), result.end(), [](Token t) { return t.device != Device::Wheel; });
    return result;
}
// Settings saved before chords kept their order were sorted by code. Restore
// the usual press order: modifiers, function keys, other keys, mouse, wheel.
inline Chord legacyChordOrder(Chord chord) {
    auto rank = [](Token t) {
        if (t.device == Device::Wheel) return 4;
        if (t.device == Device::Mouse) return 3;
        int c = t.code;
        if ((c >= 0x10 && c <= 0x12) || (c >= 0xA0 && c <= 0xA5) || c == 0x5B || c == 0x5C) return 0;
        if (c >= 0x70 && c <= 0x87) return 1;
        return 2;
    };
    std::stable_sort(chord.begin(), chord.end(), [&](Token a, Token b) { return rank(a) < rank(b); });
    return chord;
}
inline bool contains(Chord const& chord, Token token) { return std::find(chord.begin(), chord.end(), token) != chord.end(); }
inline bool coversAll(Chord const& outer, Chord const& inner) {
    return std::all_of(inner.begin(), inner.end(), [&](Token t) { return contains(outer, t); });
}
// Strictly more inputs, including every input of the shorter chord.
inline bool moreSpecific(Chord const& longer, Chord const& shorter) {
    return longer.size() > shorter.size() && coversAll(longer, shorter);
}

enum class Relation { None, Overlap, Shared };
// Shared: the same chord, so both actions fire together. Overlap: one chord's
// inputs include the other's (or the same inputs in another order).
inline Relation bindingRelation(Chord const& a, Chord const& b) {
    if (a.empty() || b.empty()) return Relation::None;
    if (a == b) return Relation::Shared;
    return coversAll(a, b) || coversAll(b, a) ? Relation::Overlap : Relation::None;
}
// Where each action works (L-372): a small fixed set of layers. Typing and
// Lamium's own screens are no layer: no binding acts there (CustomInput.cpp).
// A Lamium window over an item screen (the recipe view, the plan window, the
// bands' editor) takes the item screen's place and lets through only the
// actions declared for it.
namespace layer {
inline constexpr unsigned gameplay = 1, itemScreen = 2, window = 4, outsideWorld = 8;
}
// What must also hold. It never keeps two bindings apart: the conditions can
// all hold at once, so conflicts go by layers alone.
enum class Condition { None, FreeCamera, Recipes, Plan };
struct Where { unsigned layers; Condition condition = Condition::None; };
constexpr Where whereActs(Action action) {
    switch (action) {
    case Action::Settings: return {layer::gameplay | layer::outsideWorld};
    case Action::FreeCameraSpeedUp: case Action::FreeCameraSpeedDown: return {layer::gameplay, Condition::FreeCamera};
    case Action::Transfer: return {layer::gameplay | layer::itemScreen};
    case Action::Sort: case Action::MassCraft: return {layer::itemScreen};
    // The recipe keys are plain letters (R, U, A, W): with their feature off they stay the game's.
    case Action::ShowRecipes: case Action::ShowUses: case Action::RecipeFavorite: case Action::FocusSearch:
    case Action::TakeOne: case Action::TakeStack:
        return {layer::itemScreen | layer::window, Condition::Recipes};
    case Action::RecipeWanted: return {layer::itemScreen | layer::window, Condition::Plan};
    case Action::RecipeBack: return {layer::window, Condition::Recipes};
    default: return {layer::gameplay};
    }
}
// A row's key acts where the toggle keys act: in play.
constexpr Where whereActs(Target target) { return target.isRow() ? Where{layer::gameplay} : whereActs(target.action); }
// The layers in force. An open window hides the item screen under it.
constexpr unsigned currentLayers(bool gameplay, bool itemScreen, bool windowOpen, bool outsideWorld) {
    if (windowOpen) return itemScreen ? layer::window : 0;
    return (gameplay ? layer::gameplay : 0) | (itemScreen ? layer::itemScreen : 0) | (outsideWorld ? layer::outsideWorld : 0);
}
struct InputState {
    unsigned layers = 0;
    bool freeCamera = false, recipes = true, plan = true;
};
constexpr bool actionAllowed(Action action, InputState const& state) {
    if (retired(action)) return false; // A key saved for it before must not be matched and swallowed.
    auto const where = whereActs(action);
    if (!(where.layers & state.layers)) return false;
    switch (where.condition) {
    case Condition::FreeCamera: return state.freeCamera;
    case Condition::Recipes: return state.recipes;
    case Condition::Plan: return state.plan;
    default: return true;
    }
}
constexpr bool actionAllowed(Action action, bool gameplay, bool itemScreen, bool freeCamera = false, bool outsideWorld = false) {
    return actionAllowed(action, InputState{currentLayers(gameplay, itemScreen, false, outsideWorld), freeCamera});
}
// The layers where both actions can fire; none means their bindings never meet.
constexpr unsigned sharedLayers(Action a, Action b) { return whereActs(a).layers & whereActs(b).layers; }
// Held actions that only show something: a key still down when the last screen closes shows it at once,
// where the others wait for a new press (SETTINGS-KEYMAP.md "Chord matching").
constexpr bool resumesAfterScreen(Action action) {
    switch (action) {
    case Action::LookInside: case Action::PlayerList: case Action::MinimapEnlarge: case Action::HideWaypoints:
    case Action::RadarFaces: return true;
    default: return false;
    }
}
// Actions that open a Lamium screen or prompt: the screen takes the input,
// so nothing else held may follow (CustomInput.cpp).
inline bool opensMenu(Action action) {
    switch (action) {
    case Action::Settings: case Action::OpenShapes: case Action::OpenHotkeys: case Action::OpenHudLayout:
    case Action::OpenSchematics: case Action::OpenSchematicFiles: case Action::OpenSchematicCheck:
    case Action::OpenSchematicMaterials: case Action::OpenSchematicPlaced: case Action::OpenSchematicKeys:
    case Action::SaveSchematicArea: case Action::SchematicMenu: case Action::OpenSavedData: case Action::OpenGameLanguage:
    case Action::OpenWaypoints: case Action::OpenWorldMap: case Action::AddWaypoint: case Action::OpenCalculator:
    case Action::OpenBlockHighlight: case Action::OpenEntityHighlight: case Action::OpenEnchantOrder: return true;
    default: return false;
    }
}
// How another binding relates to this one; the Hotkeys tooltip groups by it.
enum class Link { Same, StartsWithThis, ContainsThis, InsideThis, Reordered };
struct Conflict { Action action; Relation relation; Link link; unsigned where = 0; }; // where: the layers both work in
inline bool startsWith(Chord const& longer, Chord const& prefix) {
    return longer.size() > prefix.size() && std::equal(prefix.begin(), prefix.end(), longer.begin());
}
// How `other` relates to `chord`, given their relation (not None).
inline Link linkOf(Chord const& chord, Chord const& other, Relation relation) {
    return relation == Relation::Shared ? Link::Same
        : startsWith(other, chord) ? Link::StartsWithThis
        : other.size() > chord.size() ? Link::ContainsThis
        : chord.size() > other.size() ? Link::InsideThis : Link::Reordered;
}
// Ordered by link, then by action.
inline std::vector<Conflict> bindingConflicts(Bindings const& bindings, Action action) {
    std::vector<Conflict> result;
    auto chord = effectiveChord(bindings, action);
    for (size_t i = 0; i < actions.size(); ++i) {
        auto other = static_cast<Action>(i);
        auto const where = sharedLayers(action, other);
        if (other == action || retired(other) || !where) continue;
        auto otherChord = effectiveChord(bindings, other);
        auto relation = bindingRelation(chord, otherChord);
        if (relation == Relation::None) continue;
        result.push_back({other, relation, linkOf(chord, otherChord, relation), where});
    }
    std::stable_sort(result.begin(), result.end(), [](Conflict a, Conflict b) { return a.link < b.link; });
    return result;
}

// A chord that is one mouse button alone is the game's own click: attack and
// destroy (left), use and place (right), pick block (middle). Such a binding is
// marked in Hotkeys, and the click still reaches the game (DESIGN "Controls").
enum class GameClick { None, Attack, Use, Pick };
inline GameClick gameClick(Chord const& chord) {
    if (chord.size() != 1 || chord[0].device != Device::Mouse) return GameClick::None;
    switch (chord[0].code) {
    case 1: return GameClick::Attack;
    case 2: return GameClick::Use;
    case 3: return GameClick::Pick;
    default: return GameClick::None;
    }
}
// The game's click matters only for an action that works in play: on an item
// screen the same button is a slot's, not attack, use or pick block (L-372).
inline GameClick gameClick(Action action, Chord const& chord) {
    return whereActs(action).layers & layer::gameplay ? gameClick(chord) : GameClick::None;
}
// The game's own keys (L-372), by its keymap names, and where the game uses
// each: the inventory, drop and hotbar keys in play and on item screens, the
// rest in play. A Lamium window over an item screen takes every key (L-412). A binding where the game uses one
// is marked in Hotkeys; Lamium takes the key first. `modifiers`: what the game
// holds with the key (its controls screen: the coordinate copies with
// Ctrl + Alt, the command macros with Alt), as generic key codes.
struct GameKey { std::string_view name; unsigned layers; int modifiers[2] = {}; };
inline constexpr int ctrlKey = 0x11, altKey = 0x12;
inline constexpr unsigned gameScreenLayers = layer::gameplay | layer::itemScreen;
inline constexpr auto gameKeys = std::to_array<GameKey>({
    {"key.inventory", gameScreenLayers}, {"key.drop", gameScreenLayers},
    {"key.hotbar.1", gameScreenLayers}, {"key.hotbar.2", gameScreenLayers}, {"key.hotbar.3", gameScreenLayers},
    {"key.hotbar.4", gameScreenLayers}, {"key.hotbar.5", gameScreenLayers}, {"key.hotbar.6", gameScreenLayers},
    {"key.hotbar.7", gameScreenLayers}, {"key.hotbar.8", gameScreenLayers}, {"key.hotbar.9", gameScreenLayers},
    {"key.forward", layer::gameplay}, {"key.back", layer::gameplay}, {"key.left", layer::gameplay},
    {"key.right", layer::gameplay}, {"key.jump", layer::gameplay}, {"key.sneak", layer::gameplay},
    {"key.sprint", layer::gameplay}, {"key.togglePerspective", layer::gameplay}, {"key.mobEffects", layer::gameplay},
    {"key.chat", layer::gameplay}, {"key.command", layer::gameplay}, {"key.copyCoordinates", layer::gameplay, {ctrlKey, altKey}},
    {"key.copyFacingCoordinates", layer::gameplay, {ctrlKey, altKey}}, {"key.emote", layer::gameplay}, {"key.describeBlock", layer::gameplay},
    {"key.screenshot", layer::gameplay}, {"key.socialDrawer", layer::gameplay}, {"key.interactwithtoast", layer::gameplay},
    {"key.commandmacro.0", layer::gameplay, {altKey}}, {"key.commandmacro.1", layer::gameplay, {altKey}}, {"key.commandmacro.2", layer::gameplay, {altKey}},
    {"key.commandmacro.3", layer::gameplay, {altKey}}, {"key.commandmacro.4", layer::gameplay, {altKey}}, {"key.commandmacro.5", layer::gameplay, {altKey}},
    {"key.commandmacro.6", layer::gameplay, {altKey}}, {"key.commandmacro.7", layer::gameplay, {altKey}}, {"key.commandmacro.8", layer::gameplay, {altKey}},
    {"key.commandmacro.9", layer::gameplay, {altKey}},
});
// The keys the game has for each entry of gameKeys, as its keymap reads; empty when unread.
using GameKeyCodes = std::array<std::vector<int>, gameKeys.size()>;
// Shift, Ctrl and Alt, either side: the game names the generic key.
constexpr int genericModifier(int code) {
    if (code == 0xA0 || code == 0xA1) return 0x10;
    if (code == 0xA2 || code == 0xA3) return 0x11;
    if (code == 0xA4 || code == 0xA5) return 0x12;
    return code;
}
constexpr bool modifierKey(int code) { return genericModifier(code) >= 0x10 && genericModifier(code) <= 0x12; }
// Whether the chord takes game key `i`: it holds the modifiers the game holds
// for it and presses one of its keys. A modifier in a longer chord (Ctrl + F)
// is not taken: only the game's sprint or sneak bound alone would be.
inline bool takesGameKey(Chord const& chord, size_t i, GameKeyCodes const& codes) {
    bool const held = std::all_of(std::begin(gameKeys[i].modifiers), std::end(gameKeys[i].modifiers), [&](int needed) {
        return !needed || std::any_of(chord.begin(), chord.end(), [&](Token t) {
            return t.device == Device::Key && genericModifier(t.code) == needed;
        });
    });
    if (!held) return false;
    return std::any_of(chord.begin(), chord.end(), [&](Token t) {
        return t.device == Device::Key && !(modifierKey(t.code) && chord.size() > 1)
            && std::find(codes[i].begin(), codes[i].end(), genericModifier(t.code)) != codes[i].end();
    });
}
struct GameKeyUse { size_t key; unsigned where; }; // where: the layers both use it in
// The first game key the binding takes where the action works.
inline std::optional<GameKeyUse> gameKeyUse(Action action, Chord const& chord, GameKeyCodes const& codes) {
    auto const layers = whereActs(action).layers;
    for (size_t i = 0; i < gameKeys.size(); ++i)
        if (auto const where = layers & gameKeys[i].layers; where && takesGameKey(chord, i, codes)) return GameKeyUse{i, where};
    return std::nullopt;
}
inline std::optional<size_t> gameKeyIndex(std::string_view name) {
    for (size_t i = 0; i < gameKeys.size(); ++i) if (gameKeys[i].name == name) return i;
    return std::nullopt;
}

// The chords to match, a slot each: every action by its index, then the bound row keys (L-472). Never
// fewer slots than actions, so an index below actions.size() is always an action's.
struct ChordSet : std::vector<Chord> {
    ChordSet() : std::vector<Chord>(actions.size()) {}
    bool operator==(ChordSet const&) const = default;
};
// A row key is an ordinary press in play: the row decides whether it toggles or steps.
constexpr Matching slotMatching(size_t slot) { return slot < actions.size() ? actions[slot].matching : Matching::Ordinary; }
constexpr Behavior slotBehavior(size_t slot) { return slot < actions.size() ? actions[slot].behavior : Behavior::Press; }
constexpr unsigned slotLayers(size_t slot) {
    return slot < actions.size() ? whereActs(static_cast<Action>(slot)).layers : layer::gameplay;
}
// The slots with what each acts on. Only bound rows have a slot, so matching one input costs the actions
// and the row keys the player made, not every row.
struct Slots {
    ChordSet chords;
    std::vector<std::string_view> rows;
    Target target(size_t slot) const {
        return slot < actions.size() ? Target(static_cast<Action>(slot)) : Target(rows[slot - actions.size()]);
    }
    std::optional<size_t> slot(Target target) const {
        if (!target.isRow()) return static_cast<size_t>(target.action);
        auto const found = std::find(rows.begin(), rows.end(), target.row);
        if (found == rows.end()) return std::nullopt;
        return actions.size() + static_cast<size_t>(found - rows.begin());
    }
    bool operator==(Slots const&) const = default;
};
inline Slots slotsOf(Bindings const& bindings) {
    Slots result;
    for (size_t i = 0; i < actions.size(); ++i) result.chords[i] = effectiveChord(bindings, static_cast<Action>(i));
    for (auto const& [row, chord] : bindings.rows) {
        if (chord.empty()) continue;
        result.rows.push_back(row);
        result.chords.push_back(chord);
    }
    return result;
}
// Like Java's F3: a Press/Toggle action whose chord begins a longer bound
// chord waits for its release and fires then, unless the longer chord was used
// meanwhile. Hold actions cannot wait; they act while held.
inline std::optional<size_t> releaseLeader(ChordSet const& chords, size_t index) {
    auto const& chord = chords[index];
    if (chord.empty() || chord.back().device == Device::Wheel || slotMatching(index) != Matching::Ordinary
        || slotBehavior(index) == Behavior::Hold) return {};
    for (size_t j = 0; j < chords.size(); ++j) {
        bool extends = slotMatching(j) == Matching::Modifier ? moreSpecific(chords[j], chord) : startsWith(chords[j], chord);
        if (j != index && extends) return j;
    }
    return {};
}
// The binding whose longer chord makes this one fire on release, for the
// Hotkeys description.
inline std::optional<Target> firesOnRelease(Bindings const& bindings, Target target) {
    auto slots = slotsOf(bindings);
    auto const self = slots.slot(target);
    if (!self) return {};
    auto const layers = whereActs(target).layers;
    for (size_t i = 0; i < slots.chords.size(); ++i)
        if (!(slotLayers(i) & layers)) slots.chords[i].clear();
    auto leader = releaseLeader(slots.chords, *self);
    if (!leader) return {};
    return slots.target(*leader);
}

class HeldInputs {
    // `pressed`: every input down whose release will be seen, blocked ones too.
    Chord held, blocked, pressed;
public:
    // Press order is kept: ordinary chords compare against it.
    Chord const& value() const { return held; }
    Chord const& down() const { return pressed; }
    // True for a fresh press that may complete a chord (every accepted wheel
    // impulse is one); key repeats and blocked inputs are not.
    bool observe(Token token, bool down, bool accepted) {
        if (token.device == Device::Wheel) return down && accepted;
        if (!down) { std::erase(held, token); std::erase(blocked, token); std::erase(pressed, token); return false; }
        if (!contains(held, token) && !contains(blocked, token) && !contains(pressed, token)) pressed.push_back(token);
        if (!accepted) {
            if (!contains(held, token) && !contains(blocked, token)) blocked.push_back(token);
            return false;
        }
        if (contains(blocked, token) || contains(held, token)) return false;
        held.push_back(token);
        return true;
    }
    void invalidate() {
        for (auto token : held)
            if (!contains(blocked, token)) blocked.push_back(token);
        held.clear();
    }
    // A key let go in another window sends no release here: nothing down now counts until pressed anew.
    void focusLost() { invalidate(); pressed.clear(); }
    // Blocked inputs of a chord that acts without a new press (ChordDispatch::resume) are held again.
    void take(Chord const& chord) {
        Chord next;
        for (auto token : pressed)
            if (contains(held, token) || contains(chord, token)) next.push_back(token);
        held = std::move(next);
        std::erase_if(blocked, [&](Token token) { return contains(chord, token); });
    }
    void clear() { held.clear(); blocked.clear(); pressed.clear(); }
};

struct Transition {
    size_t action; // a slot of the ChordSet: an action's index, or a row key's slot after them
    bool pressed;
    bool operator==(Transition const&) const = default;
};
struct Dispatch {
    std::vector<Transition> transitions;
    // The input event belongs to Lamium and should not reach the game.
    bool consumed = false;
};
// Matches every action's chord against one input event. Actions activate on
// the press that completes their chord, or on its release when they lead a
// longer chord (Pending). A chord that yielded to a more specific one stays
// latched until one of its inputs is released, so it never fires late. Host
// code resets this on focus/world/screen changes, rebinding or input
// ownership changes and delivers the released edges; a pending action then
// never fires. resume() is the one start without a press.
class ChordDispatch {
    enum class Phase { Idle, Active, Pending, Latched };
    std::vector<Phase> phases = std::vector<Phase>(actions.size(), Phase::Idle);
    Phase phase(size_t slot) const { return slot < phases.size() ? phases[slot] : Phase::Idle; }
    static bool pulsed(Chord const& chord) { return !chord.empty() && chord.back().device == Device::Wheel; }
    static bool heldPart(Chord const& chord, Chord const& held) {
        return std::all_of(chord.begin(), chord.end(), [&](Token t) { return t.device == Device::Wheel || contains(held, t); });
    }
    static bool inOrder(Chord const& chord, Chord const& held) {
        std::ptrdiff_t last = -1;
        for (auto token : chord) {
            if (token.device == Device::Wheel) continue;
            auto at = std::find(held.begin(), held.end(), token) - held.begin();
            if (at <= last) return false;
            last = at;
        }
        return true;
    }
    static bool completes(Chord const& chord, Matching matching, Chord const& held, Token press) {
        if (chord.empty() || !heldPart(chord, held)) return false;
        if (press.device == Device::Wheel) return chord.back() == press && (matching == Matching::Modifier || inOrder(chord, held));
        if (pulsed(chord)) return false;
        if (matching == Matching::Modifier) return contains(chord, press);
        return chord.back() == press && inOrder(chord, held);
    }
public:
    bool isActive(Action action) const { return active(static_cast<size_t>(action)); }
    bool active(size_t slot) const { return phase(slot) == Phase::Active; }
    bool idle(size_t index) const { return phase(index) == Phase::Idle; }
    // A chord of several inputs that fired or waits for its release owns each of them; an input bound alone
    // does not (a mouse button alone stays the game's click). Ask before reset().
    bool takes(ChordSet const& chords, Token token) const {
        for (size_t i = 0; i < chords.size(); ++i)
            if ((phase(i) == Phase::Active || phase(i) == Phase::Pending) && chords[i].size() > 1
                && contains(chords[i], token)) return true;
        return false;
    }
    // chords[i] is empty when the action is unbound or not allowed here.
    // down is a key/button press (repeats included) or a wheel impulse; fresh
    // says it newly entered the held set. Pass nothing for a release or for an
    // event another consumer cancelled: only releases are reported then.
    // The slots after the actions are the host's row keys: it resets before they change, so a phase is
    // never read for another row than it was set for.
    Dispatch update(ChordSet const& chords, Chord const& held, std::optional<Token> down = {}, bool fresh = false) {
        Dispatch result;
        phases.resize(chords.size(), Phase::Idle);
        for (size_t i = 0; i < chords.size(); ++i) {
            if (phases[i] == Phase::Idle) continue;
            if (!chords[i].empty() && heldPart(chords[i], held)) continue;
            if (phases[i] == Phase::Active) result.transitions.push_back({i, false});
            if (phases[i] == Phase::Pending && !chords[i].empty()) result.transitions.push_back({i, true});
            phases[i] = Phase::Idle;
        }
        if (!down) return result;
        std::vector<size_t> candidates, firing;
        if (fresh)
            for (size_t i = 0; i < chords.size(); ++i)
                if (phases[i] == Phase::Idle && completes(chords[i], slotMatching(i), held, *down)) candidates.push_back(i);
        for (auto i : candidates) {
            bool yields = std::any_of(candidates.begin(), candidates.end(), [&](size_t j) { return moreSpecific(chords[j], chords[i]); });
            if (!yields) firing.push_back(i);
            else if (!pulsed(chords[i])) phases[i] = Phase::Latched;
        }
        // A longer chord starting on top of an ordinary held or pending action
        // takes over; the shorter one does not resume or fire on release.
        for (size_t i = 0; i < chords.size(); ++i) {
            bool active = phases[i] == Phase::Active && slotMatching(i) == Matching::Ordinary;
            if (!active && phases[i] != Phase::Pending) continue;
            if (std::any_of(firing.begin(), firing.end(), [&](size_t j) { return moreSpecific(chords[j], chords[i]); })) {
                if (active) result.transitions.push_back({i, false});
                phases[i] = Phase::Latched;
            }
        }
        bool acted = false;
        for (auto i : firing) {
            if (releaseLeader(chords, i)) { phases[i] = Phase::Pending; continue; }
            result.transitions.push_back({i, true});
            acted = true;
            if (!pulsed(chords[i])) phases[i] = Phase::Active;
        }
        result.consumed = acted;
        if (down->device != Device::Wheel)
            for (size_t i = 0; i < chords.size(); ++i)
                if (phases[i] != Phase::Idle && contains(chords[i], *down)) result.consumed = true;
        return result;
    }
    // The last screen closed: starts the actions of resumesAfterScreen() whose chord is still down, unless a
    // longer chord that is down too would have taken the press. down: HeldInputs::down().
    std::vector<Transition> resume(ChordSet const& chords, Chord const& down) {
        std::vector<Transition> started;
        phases.resize(chords.size(), Phase::Idle);
        auto whole = [&](size_t i) {
            return !chords[i].empty() && !pulsed(chords[i]) && completes(chords[i], slotMatching(i), down, chords[i].back());
        };
        for (size_t i = 0; i < actions.size(); ++i) {
            if (phases[i] != Phase::Idle || !resumesAfterScreen(static_cast<Action>(i)) || !whole(i)) continue;
            bool yields = false;
            for (size_t j = 0; j < chords.size() && !yields; ++j) yields = whole(j) && moreSpecific(chords[j], chords[i]);
            if (yields) continue;
            phases[i] = Phase::Active;
            started.push_back({i, true});
        }
        return started;
    }
    std::vector<Transition> reset() {
        std::vector<Transition> released;
        for (size_t i = 0; i < phases.size(); ++i) {
            if (phases[i] == Phase::Active) released.push_back({i, false});
            phases[i] = Phase::Idle;
        }
        return released;
    }
};
// The game's direction keys stay the game's where no play action has them. A closed item screen is still
// counted for a moment, and a press taken then (the wanted key on W, the favorite key on A) left the player
// standing until the key was pressed again. So the action runs and the game gets the press too, unless an
// allowed action that works in play uses the key; on an open item screen the game does nothing with it (a
// key held there does not walk after the close, with or without Lamium). Jump, sneak and sprint are not
// passed: a lone Space, Shift or Ctrl may do more on a screen.
inline bool gameKeepsDirection(Token press, ChordSet const& allowed, GameKeyCodes const& codes) {
    if (press.device != Device::Key) return false;
    bool direction = false;
    for (std::string_view name : {"key.forward", "key.back", "key.left", "key.right"})
        if (auto const i = gameKeyIndex(name); i && std::find(codes[*i].begin(), codes[*i].end(), press.code) != codes[*i].end())
            direction = true;
    if (!direction) return false;
    for (size_t i = 0; i < allowed.size(); ++i)
        if (contains(allowed[i], press) && (slotLayers(i) & layer::gameplay)) return false;
    return true;
}
// The game's own modifier chords pass (L-412): on the press of the key of one
// of the game's keys while the modifiers the game holds for it are held (Ctrl
// + Alt + C copies coordinates), a binding without those modifiers does not
// start, so the key reaches the game. One already running keeps going. For
// play, where those keys work.
inline void passGameChords(ChordSet& chords, ChordDispatch const& dispatch, Chord const& held, Token press, GameKeyCodes const& codes) {
    if (press.device != Device::Key || modifierKey(press.code)) return;
    auto holds = [&](Chord const& keys, int modifier) {
        return std::any_of(keys.begin(), keys.end(), [&](Token t) { return t.device == Device::Key && genericModifier(t.code) == modifier; });
    };
    for (size_t i = 0; i < gameKeys.size(); ++i) {
        auto const& key = gameKeys[i];
        if (!key.modifiers[0] || !(key.layers & layer::gameplay)) continue;
        if (std::find(codes[i].begin(), codes[i].end(), press.code) == codes[i].end()) continue;
        if (!std::all_of(std::begin(key.modifiers), std::end(key.modifiers), [&](int m) { return !m || holds(held, m); })) continue;
        for (size_t j = 0; j < chords.size(); ++j)
            if (!chords[j].empty() && dispatch.idle(j)
                && !std::all_of(std::begin(key.modifiers), std::end(key.modifiers), [&](int m) { return !m || holds(chords[j], m); }))
                chords[j].clear();
    }
}
}
