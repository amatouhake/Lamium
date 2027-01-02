#pragma once
#include "settings/Settings.h"
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

namespace lamium::settings {
struct ChoiceValue { std::string_view label; bool operator==(ChoiceValue const&) const = default; };
using OptionValue = std::variant<bool, float, ChoiceValue>;
// A number row is a slider (L-469). Its positions, left to right, are `stops`, or every `step` from the
// minimum; with `zeroLast` the saved 0 means "no limit" and is the right end, after the maximum, and the
// left end is one step.
struct NumberSteps {
    float minimum, maximum, step;
    std::span<float const> stops{};
    bool zeroLast = false;
};
inline int stepCount(NumberSteps const& s) {
    if (!s.stops.empty()) return static_cast<int>(s.stops.size());
    if (!(s.step > 0) || !(s.maximum > s.minimum)) return 1;
    return static_cast<int>(std::lround((s.maximum - s.minimum) / s.step)) + 1;
}
inline float stepValue(NumberSteps const& s, int index) {
    int const count = stepCount(s);
    index = std::clamp(index, 0, count - 1);
    if (!s.stops.empty()) return s.stops[static_cast<size_t>(index)];
    if (s.zeroLast) return index == count - 1 ? 0 : s.minimum + static_cast<float>(index + 1) * s.step;
    return std::min(s.maximum, s.minimum + static_cast<float>(index) * s.step);
}
// Where a value sits among the positions: a whole number on one, between two for a value that was typed.
inline float stepPosition(NumberSteps const& s, float value) {
    auto const last = static_cast<float>(stepCount(s) - 1);
    if (!std::isfinite(value)) return 0;
    if (!s.stops.empty()) {
        if (value <= s.stops.front()) return 0;
        for (size_t i = 1; i < s.stops.size(); ++i)
            if (value <= s.stops[i]) return static_cast<float>(i - 1) + (value - s.stops[i - 1]) / (s.stops[i] - s.stops[i - 1]);
        return last;
    }
    if (!(s.step > 0)) return 0;
    if (s.zeroLast) return value <= 0 ? last : std::min((value - s.minimum) / s.step - 1, last - 1);
    return std::clamp((value - s.minimum) / s.step, 0.f, last);
}
inline int nearestStep(NumberSteps const& s, float value) {
    return std::clamp(static_cast<int>(std::lround(stepPosition(s, value))), 0, stepCount(s) - 1);
}
// - and +: the next position that way; a value between two goes to the nearer side's, an end stays.
inline float nextStep(NumberSteps const& s, float value, int direction) {
    float const position = stepPosition(s, value), slack = 1e-3f;
    int const index = direction < 0 ? static_cast<int>(std::ceil(position - slack)) - 1
                                    : static_cast<int>(std::floor(position + slack)) + 1;
    return index < 0 || index >= stepCount(s) ? value : stepValue(s, index);
}
// The knob sits on the nearest position; a place on the track gives that position's value.
inline float stepFraction(NumberSteps const& s, float value) {
    int const count = stepCount(s);
    return count > 1 ? static_cast<float>(nearestStep(s, value)) / static_cast<float>(count - 1) : 0;
}
inline float stepAt(NumberSteps const& s, float fraction) {
    return stepValue(s, static_cast<int>(std::lround(std::clamp(fraction, 0.f, 1.f) * static_cast<float>(stepCount(s) - 1))));
}
// The Periodic interval: every tick to 20, every 5 to 100, every 100 to 1200 (L-469; the breaks may move).
inline constexpr auto intervalStops = [] {
    std::array<float, 47> stops{};
    size_t n = 0;
    for (int tick = 1; tick <= 20; ++tick) stops[n++] = static_cast<float>(tick);
    for (int tick = 25; tick <= 100; tick += 5) stops[n++] = static_cast<float>(tick);
    for (int tick = 200; tick <= 1200; tick += 100) stops[n++] = static_cast<float>(tick);
    return stops;
}();
inline constexpr NumberSteps intervalSteps{1, 1200, 1, intervalStops};
inline constexpr NumberSteps waypointDistanceSteps{0, 10000, 100, {}, true}, outlineDistanceSteps{0, 192, 16, {}, true};

struct NumericOption {
    float minimum, maximum;
    void (*write)(Settings&, float);
    float step = 0; // The slider snaps to this; what may be typed is any value in the range.
    float secondary = 0; // > 0: the label also formats value * secondary (ticks -> seconds)
    std::string_view const* names = nullptr; // set: whole values from minimum up shown by these translation keys
    std::span<float const> stops{}; // set: the slider's positions, in place of even steps
    bool zeroLast = false; // 0 means "no limit" and is the right end
    std::string_view zero{}; // set: the word 0 shows, a translation key
    std::string_view negative{}; // set: a value below 0 shows as this key's pattern with the value's size (a direction, not a sign)
    constexpr NumberSteps steps() const { return {minimum, maximum, step, stops, zeroLast}; }
    // The smallest number the row shows: the saved 0 of a "no limit" row is its word, not a number.
    constexpr float smallest() const { return zeroLast ? minimum + step : minimum; }
};
// The values whose texts can be a number row's widest: its value column is as
// wide as these, so the track keeps its length while it is dragged. Names are
// few and of any length: every one. Numbers: the ends, and a 0 with a word of
// its own wherever it stands (a word in the middle, unmeasured, shook the
// dragged slider between two values, 2026-12-21).
inline std::vector<float> widestValues(NumericOption const& option) {
    auto const steps = option.steps();
    int const top = stepCount(steps) - 1;
    std::vector<float> values;
    if (option.names) for (int i = 0; i <= top; ++i) values.push_back(stepValue(steps, i));
    else values = {stepValue(steps, 0), stepValue(steps, top - 1), stepValue(steps, top)};
    if (!option.zero.empty()) values.push_back(0);
    return values;
}
constexpr NumericOption stepped(NumberSteps const& s, void (*write)(Settings&, float), float secondary = 0, std::string_view zero = {}) {
    return {s.minimum, s.maximum, write, s.step, secondary, nullptr, s.stops, s.zeroLast, zero};
}
struct Option {
    std::string_view id;
    std::string_view feature;
    std::string_view label;
    OptionValue (*read)(Settings const&);
    void (*adjust)(Settings&, int);
    std::optional<NumericOption> numeric = std::nullopt;
};

// Stable identifiers and feature ownership are independent of presentation
// order. Editors use the same accessors rather than maintaining row switches.
template<auto Group, auto Member>
constexpr Option toggle(std::string_view id, std::string_view feature, std::string_view label) {
    return {id, feature, label,
        [](Settings const& value) -> OptionValue { return (value.*Group).*Member; },
        [](Settings& value, int) { auto& field = (value.*Group).*Member; field = !field; }};
}
template<auto Group, auto Member, auto const& Labels>
constexpr Option choice(std::string_view id, std::string_view feature, std::string_view label) {
    return {id, feature, label,
        [](Settings const& value) -> OptionValue {
            auto index = static_cast<size_t>((value.*Group).*Member);
            return ChoiceValue{Labels[index < Labels.size() ? index : 0]};
        },
        [](Settings& value, int direction) {
            auto& field = (value.*Group).*Member;
            auto index = static_cast<size_t>(field);
            if (index >= Labels.size()) index = 0;
            index = (index + (direction < 0 ? Labels.size()-1 : 1)) % Labels.size();
            field = static_cast<std::remove_reference_t<decltype(field)>>(index);
        }};
}
inline constexpr std::array<std::string_view,2> activationLabels{"activation.hold","activation.toggle"};
inline constexpr std::array<std::string_view,2> cameraReferenceLabels{"cameraReference.player","cameraReference.world"};
inline constexpr std::array<std::string_view,2> sneakMethodLabels{"sneakMethod.crouch","sneakMethod.packet"};
inline constexpr std::array<std::string_view,3> perspectiveLabels{"perspective.first","perspective.rear","perspective.front"};
inline constexpr std::array<std::string_view,3> healthMeterLabels{"meter.hearts","meter.bar","meter.number"};
inline constexpr std::array<std::string_view,2> growthMeterLabels{"meter.bar","meter.number"};
inline constexpr std::array<std::string_view,3> durabilityLookLabels{"durabilityLook.barAndNumber","durabilityLook.number","durabilityLook.bar"};
inline constexpr std::array<std::string_view,3> armorMeterLabels{"meter.icons","meter.bar","meter.number"};
inline constexpr std::array<std::string_view,2> restockOrderLabels{"restockOrder.largest","restockOrder.smallest"};
inline constexpr std::array<std::string_view,2> debugLabelLabels{"debugLabels.game","debugLabels.java"};
inline constexpr std::array<std::string_view,3> debugEntityTypeLabels{"debugEntityTypes.off","debugEntityTypes.top5","debugEntityTypes.top10"};
inline constexpr std::array<std::string_view,3> animationLabels{"animations.follow","animations.on","animations.off"};
inline constexpr std::array<std::string_view,3> biomeDisplayLabels{
    "biomeDisplay.name", "biomeDisplay.nameAndId", "biomeDisplay.id"};
inline constexpr auto anchorLabels = std::to_array<std::string_view>(
    {"anchor.topLeft", "anchor.topCenter", "anchor.topRight", "anchor.middleLeft", "anchor.center",
     "anchor.middleRight", "anchor.bottomLeft", "anchor.bottomCenter", "anchor.bottomRight", "anchor.besideCrosshair",
     "anchor.besideHotbar"});
// The minimap's width in blocks is an amount: a slider on the zoom steps (L-473).
inline constexpr auto mapWidthStops = [] {
    std::array<float, map::zoomSteps.size()> out{};
    for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<float>(map::zoomSteps[i]);
    return out;
}();
inline constexpr NumberSteps mapWidthSteps{mapWidthStops.front(), mapWidthStops.back(), 1, mapWidthStops};
inline constexpr std::array<std::string_view,2> waypointMeasureLabels{
    "waypointMeasure.3d", "waypointMeasure.horizontal"};
// L-460: Settings::Map::seedSite.
inline constexpr std::array<std::string_view,2> seedSiteLabels{"seedSite.chunkBase", "seedSite.wkd"};
inline constexpr std::array<std::string_view,3> shownOnLabels{
    "shownOn.both", "shownOn.worldMap", "shownOn.minimap"};
// L-253: the minimap's chosen view, in map::ViewForce order.
inline constexpr std::array<std::string_view,3> caveViewLabels{
    "caveView.auto", "caveView.surface", "caveView.cave"};
// L-317: Settings::Map::netherView, "Same as others" then caveViewLabels.
inline constexpr std::array<std::string_view,4> netherViewLabels{
    "netherView.same", "caveView.auto", "caveView.surface", "caveView.cave"};
inline constexpr auto elementBackgroundLabels = std::to_array<std::string_view>(
    {"hudBackgroundNone", "hudBackgroundCard"});
// Info, Status, the player list and Durability also offer a background behind each line (L-98, L-128).
inline constexpr auto lineBackgroundLabels = std::to_array<std::string_view>(
    {"hudBackgroundNone", "hudBackgroundCard", "hudBackgroundLine"});
inline constexpr std::array<std::string_view,3> menuBackgroundLabels{"menuBackground.none", "menuBackground.light", "menuBackground.dark"};
inline constexpr std::array<std::string_view,4> freeCameraHideLabels{"freeCameraHide.nothing", "freeCameraHide.hand", "freeCameraHide.hotbar", "freeCameraHide.hud"};
// From -1 (camera::undergroundHoldOff): the saved 0 stays 0 s (L-473).
inline constexpr std::array<std::string_view,8> undergroundHoldLabels{"undergroundHold.off", "undergroundHold.0", "undergroundHold.1",
    "undergroundHold.3", "undergroundHold.5", "undergroundHold.10", "undergroundHold.30", "undergroundHold.always"};
inline constexpr std::array<std::string_view,6> ghostLineWidthLabels{"ghostLineWidth.none", "ghostLineWidth.pixel", "ghostLineWidth.bar1",
                                                                     "ghostLineWidth.bar2", "ghostLineWidth.bar3", "ghostLineWidth.bar4"};
// L-318: Tool Switch's drop priority, in inventory::DropPriority order.
inline constexpr std::array<std::string_view,3> toolDropLabels{"toolDrop.speed", "toolDrop.fortune", "toolDrop.silk"};
// A game HUD part (L-334): the game's own, placed by the layout, or hidden.
inline constexpr std::array<std::string_view,3> gameHudPartLabels{"gameHudPart.vanilla", "gameHudPart.placed", "gameHudPart.hidden"};
inline constexpr std::array<std::string_view,3> effectsContentLabels{
    "effectsContent.names", "effectsContent.noNames", "effectsContent.icons"};
// L-97: the selected slot, then hotbar slots 1-9.
inline constexpr std::array<std::string_view,10> fetchSlotLabels{"fetchSlot.selected", "hotbarSlot.1", "hotbarSlot.2",
    "hotbarSlot.3", "hotbarSlot.4", "hotbarSlot.5", "hotbarSlot.6", "hotbarSlot.7", "hotbarSlot.8", "hotbarSlot.9"};
inline ui::HudElement const& hudElement(Settings const& value, ui::HudElementId id) {
    switch (id) {
    case ui::HudElementId::Info: return value.hud.info;
    case ui::HudElementId::Target: return value.hud.target;
    case ui::HudElementId::Status: return value.hud.status;
    case ui::HudElementId::Magnification: return value.hud.magnification;
    case ui::HudElementId::Durability: return value.hud.durability;
    case ui::HudElementId::Minimap: return value.hud.minimap;
    case ui::HudElementId::Schematic: return value.hud.schematic;
    case ui::HudElementId::PlayerList: return value.hud.playerList;
    case ui::HudElementId::Container: return value.hud.container;
    case ui::HudElementId::Inventory: return value.hud.inventory;
    case ui::HudElementId::UsedSlots: return value.hud.usedSlots;
    case ui::HudElementId::OffhandSlot: return value.hud.offhandSlot;
    case ui::HudElementId::StatusEffects: return value.hud.statusEffects;
    case ui::HudElementId::Chat: return value.hud.chat;
    case ui::HudElementId::PaperDoll: return value.hud.paperDoll;
    case ui::HudElementId::Scoreboard: return value.hud.scoreboard;
    case ui::HudElementId::BossBars: return value.hud.bossBars;
    default: return value.hud.toast;
    }
}
inline ui::HudElement& hudElement(Settings& value, ui::HudElementId id) {
    switch (id) {
    case ui::HudElementId::Info: return value.hud.info;
    case ui::HudElementId::Target: return value.hud.target;
    case ui::HudElementId::Status: return value.hud.status;
    case ui::HudElementId::Magnification: return value.hud.magnification;
    case ui::HudElementId::Durability: return value.hud.durability;
    case ui::HudElementId::Minimap: return value.hud.minimap;
    case ui::HudElementId::Schematic: return value.hud.schematic;
    case ui::HudElementId::PlayerList: return value.hud.playerList;
    case ui::HudElementId::Container: return value.hud.container;
    case ui::HudElementId::Inventory: return value.hud.inventory;
    case ui::HudElementId::UsedSlots: return value.hud.usedSlots;
    case ui::HudElementId::OffhandSlot: return value.hud.offhandSlot;
    case ui::HudElementId::StatusEffects: return value.hud.statusEffects;
    case ui::HudElementId::Chat: return value.hud.chat;
    case ui::HudElementId::PaperDoll: return value.hud.paperDoll;
    case ui::HudElementId::Scoreboard: return value.hud.scoreboard;
    case ui::HudElementId::BossBars: return value.hud.bossBars;
    default: return value.hud.toast;
    }
}
// What HUD layout's show/hide switches (L-334): a Lamium element's own
// feature switch, a game part's show value. None for the player list and a
// container's contents (held keys) and for a game part that is not placed: its show value does nothing.
inline bool* hudShownField(Settings& value, ui::HudElementId id) {
    auto& info = value.information;
    switch (id) {
    case ui::HudElementId::Info: return &info.hud;
    case ui::HudElementId::Target: return &info.target;
    case ui::HudElementId::Status: return &value.ui.automationStatus;
    case ui::HudElementId::Toast: return &value.ui.toggleToasts;
    case ui::HudElementId::Magnification: return &value.camera.showMagnification;
    case ui::HudElementId::Durability: return &info.durabilityHud;
    case ui::HudElementId::Minimap: return &value.map.minimap;
    case ui::HudElementId::Schematic: return &value.schematic.hud;
    case ui::HudElementId::Inventory: return &info.inventoryHud;
    case ui::HudElementId::UsedSlots: return &info.usedSlots;
    case ui::HudElementId::OffhandSlot: return &info.offhandSlot;
    case ui::HudElementId::StatusEffects: return &info.effectsHud;
    case ui::HudElementId::Chat: return info.placesChat() ? &info.showChat : nullptr;
    case ui::HudElementId::PaperDoll: return info.placesPaperDoll() ? &info.showPaperDoll : nullptr;
    case ui::HudElementId::Scoreboard: return info.placesScoreboard() ? &info.showScoreboard : nullptr;
    case ui::HudElementId::BossBars: return info.placesBossBars() ? &info.showBossBars : nullptr;
    default: return nullptr;
    }
}
inline std::optional<bool> hudShown(Settings const& value, ui::HudElementId id) {
    auto* field = hudShownField(const_cast<Settings&>(value), id);
    return field ? std::optional(*field) : std::nullopt;
}
// A game part left Standard (or with Game HUD placement off) is the game's
// own and not in HUD layout at all (L-334): moving it would change nothing.
inline bool hudInEditor(Settings const& value, ui::HudElementId id) {
    auto const& info = value.information;
    switch (id) {
    case ui::HudElementId::Chat: return info.placesChat();
    case ui::HudElementId::PaperDoll: return info.placesPaperDoll();
    case ui::HudElementId::Scoreboard: return info.placesScoreboard();
    case ui::HudElementId::BossBars: return info.placesBossBars();
    default: return true;
    }
}
// Where Game HUD placement's layout link opens: its first part in the editor.
inline std::optional<ui::HudElementId> firstGameHudPart(Settings const& value) {
    for (auto id : {ui::HudElementId::Chat, ui::HudElementId::PaperDoll, ui::HudElementId::Scoreboard, ui::HudElementId::BossBars})
        if (hudInEditor(value, id)) return id;
    return std::nullopt;
}
// One row for a game HUD part's two saved switches: its part switch and
// its show value (L-334). Standard leaves it the game's; Hidden places it
// so that it can be hidden.
template<auto Placed, auto Shown>
constexpr Option gameHudPart(std::string_view id, std::string_view label) {
    return {id, "gameHud", label,
        [](Settings const& value) -> OptionValue {
            auto const& info = value.information;
            return ChoiceValue{gameHudPartLabels[!(info.*Placed) ? 0 : (info.*Shown) ? 1 : 2]};
        },
        [](Settings& value, int direction) {
            auto& info = value.information;
            size_t index = !(info.*Placed) ? 0 : (info.*Shown) ? 1 : 2;
            index = (index + (direction < 0 ? 2 : 1)) % 3;
            info.*Placed = index != 0;
            info.*Shown = index != 2;
        }};
}
template<ui::HudElementId Id, auto Field>
constexpr Option hudToggle(std::string_view id, std::string_view feature, std::string_view label) {
    return {id, feature, label,
        [](Settings const& value) -> OptionValue { return hudElement(value, Id).*Field; },
        [](Settings& value, int) { auto& field = hudElement(value, Id).*Field; field = !field; }};
}
template<ui::HudElementId Id, auto Field, auto const& Labels>
constexpr Option hudChoice(std::string_view id, std::string_view feature, std::string_view label) {
    return {id, feature, label,
        [](Settings const& value) -> OptionValue {
            auto index = static_cast<size_t>(hudElement(value, Id).*Field);
            return ChoiceValue{Labels[index < Labels.size() ? index : 0]};
        },
        [](Settings& value, int direction) {
            auto& field = hudElement(value, Id).*Field;
            auto index = static_cast<size_t>(field);
            if (index >= Labels.size()) index = 0;
            index = (index + (direction < 0 ? Labels.size() - 1 : 1)) % Labels.size();
            field = static_cast<std::remove_reference_t<decltype(field)>>(index);
        }};
}
template<ui::HudElementId Id, auto Field>
constexpr Option hudNumeric(std::string_view id, std::string_view feature, std::string_view label,
                            float minimum, float maximum) {
    return {id, feature, label,
        [](Settings const& value) -> OptionValue { return hudElement(value, Id).*Field; },
        [](Settings& value, int direction) {
            auto& field = hudElement(value, Id).*Field;
            field = ui::stepHudScale(field, direction);
            value.normalize();
        },
        NumericOption{minimum, maximum, [](Settings& value, float number) { hudElement(value, Id).*Field = number; }, ui::hudScaleStep}};
}
inline constexpr auto options = std::to_array<Option>({
    toggle<&Settings::interaction, &Settings::Interaction::autoAttack>("interaction.autoAttack", "periodicAttack", "autoAttack"),
    choice<&Settings::interaction, &Settings::Interaction::attackMode, interaction::autoModeLabels>("interaction.attackMode", "periodicAttack", "autoModeRow"),
    {"interaction.attackTicks", "periodicAttack", "autoInterval",
        [](Settings const& s) -> OptionValue { return s.interaction.attackTicks; },
        [](Settings& s, int direction) { s.interaction.attackTicks = nextStep(intervalSteps, s.interaction.attackTicks, direction); s.normalize(); },
        stepped(intervalSteps, [](Settings& s, float v) { s.interaction.attackTicks = v; }, .05f)},
    {"interaction.attackClicks", "periodicAttack", "autoClicks",
        [](Settings const& s) -> OptionValue { return s.interaction.attackClicks; },
        [](Settings& s, int direction) { s.interaction.attackClicks += direction; s.normalize(); },
        NumericOption{1, 10, [](Settings& s, float v) { s.interaction.attackClicks = v; }, 1, 20}},
    toggle<&Settings::interaction, &Settings::Interaction::attackHeldOnly>("interaction.attackHeldOnly", "periodicAttack", "fastHeldOnly"),
    toggle<&Settings::interaction, &Settings::Interaction::swiftMining>("interaction.swiftMining", "swiftMining", "swiftMining"),
    toggle<&Settings::interaction, &Settings::Interaction::swiftPlacement>("interaction.swiftPlacement", "swiftPlacement", "swiftPlacement"),
    toggle<&Settings::interaction, &Settings::Interaction::autoUse>("interaction.autoUse", "periodicUse", "autoUse"),
    choice<&Settings::interaction, &Settings::Interaction::useMode, interaction::autoModeLabels>("interaction.useMode", "periodicUse", "autoModeRow"),
    {"interaction.useTicks", "periodicUse", "autoInterval",
        [](Settings const& s) -> OptionValue { return s.interaction.useTicks; },
        [](Settings& s, int direction) { s.interaction.useTicks = nextStep(intervalSteps, s.interaction.useTicks, direction); s.normalize(); },
        stepped(intervalSteps, [](Settings& s, float v) { s.interaction.useTicks = v; }, .05f)},
    {"interaction.useClicks", "periodicUse", "autoClicks",
        [](Settings const& s) -> OptionValue { return s.interaction.useClicks; },
        [](Settings& s, int direction) { s.interaction.useClicks += direction; s.normalize(); },
        NumericOption{1, 10, [](Settings& s, float v) { s.interaction.useClicks = v; }, 1, 20}},
    toggle<&Settings::interaction, &Settings::Interaction::useHeldOnly>("interaction.useHeldOnly", "periodicUse", "fastHeldOnly"),
    toggle<&Settings::interaction, &Settings::Interaction::breaking>("interaction.breaking", "restrictions", "breakingRestriction"),
    toggle<&Settings::interaction, &Settings::Interaction::placement>("interaction.placement", "restrictions", "placementRestriction"),
    toggle<&Settings::interaction, &Settings::Interaction::placementFace>("interaction.placementFace", "restrictions", "placementFace"),
    choice<&Settings::interaction, &Settings::Interaction::restrictionShape, interaction::restrictionLabels>("interaction.restrictionShape", "restrictions", "restrictionShape"),
    {"interaction.restrictionHeight", "restrictions", "restrictionHeight",
        [](Settings const& s) -> OptionValue { return s.interaction.restrictionHeight; },
        [](Settings& s, int direction) { s.interaction.restrictionHeight += direction; s.normalize(); },
        // By direction, not by sign (maintainer 2026-12-21): up, down, or the anchor's row alone.
        NumericOption{-interaction::restrictionHeightLimit, interaction::restrictionHeightLimit,
                      [](Settings& s, float v) { s.interaction.restrictionHeight = v; }, 1, 0, nullptr, {}, false,
                      "restrictionHeight.zero", "restrictionHeight.down"}},
    toggle<&Settings::interaction, &Settings::Interaction::restrictionFaces>("interaction.restrictionFaces", "restrictions", "restrictionFaces"),
    {"interaction.restrictionFacesOpacity", "restrictions", "restrictionFacesOpacity",
        [](Settings const& s) -> OptionValue { return s.interaction.restrictionFacesOpacity; },
        [](Settings& s, int direction) { s.interaction.restrictionFacesOpacity += direction * 5; s.normalize(); },
        NumericOption{10, 100, [](Settings& s, float v) { s.interaction.restrictionFacesOpacity = v; }, 5}},
    toggle<&Settings::information, &Settings::Information::debug>("information.debug", "debugView", "debugView"),
    toggle<&Settings::information, &Settings::Information::debugEntityKinds>("information.debugEntityKinds", "debugView", "debugEntityKinds"),
    choice<&Settings::information, &Settings::Information::debugEntityTypes, debugEntityTypeLabels>("information.debugEntityTypes", "debugView", "debugEntityTypes"),
    choice<&Settings::information, &Settings::Information::debugLabels, debugLabelLabels>("information.debugLabels", "debugView", "debugLabelStyle"),
    toggle<&Settings::information, &Settings::Information::debugShadow>("information.debugShadow", "debugView", "hudShadow"),
    // None or a background per line: on or off, so a switch over the saved 0/1 (L-473).
    {"information.debugBackground", "debugView", "debugLineBackground",
        [](Settings const& s) -> OptionValue { return s.information.debugBackground != 0; },
        [](Settings& s, int) { s.information.debugBackground = s.information.debugBackground ? 0 : 1; }},
    toggle<&Settings::information, &Settings::Information::debugHideHud>("information.debugHideHud", "debugView", "debugHideHud"),
    toggle<&Settings::information, &Settings::Information::debugHideTarget>("information.debugHideTarget", "debugView", "debugHideTarget"),
    toggle<&Settings::map, &Settings::Map::debugHide>("map.debugHide", "debugView", "mapDebugHide"),
    toggle<&Settings::information, &Settings::Information::target>("information.target", "targetInfo", "targetInfo"),
    // What the card shows in the order it draws it (L-396), then what it targets and how far (L-468).
    toggle<&Settings::information, &Settings::Information::targetIcon>("information.targetIcon", "targetInfo", "targetIcon"),
    toggle<&Settings::information, &Settings::Information::targetIdentifier>("information.targetIdentifier", "targetInfo", "targetIdentifier"),
    choice<&Settings::information, &Settings::Information::targetHealth, healthMeterLabels>("information.targetHealth", "targetInfo", "targetHealth"),
    choice<&Settings::information, &Settings::Information::targetArmor, armorMeterLabels>("information.targetArmor", "targetInfo", "targetArmor"),
    choice<&Settings::information, &Settings::Information::targetGrowth, growthMeterLabels>("information.targetGrowth", "targetInfo", "targetGrowth"),
    toggle<&Settings::information, &Settings::Information::targetStates>("information.targetStates", "targetInfo", "targetStates"),
    toggle<&Settings::information, &Settings::Information::targetBlockData>("information.targetBlockData", "targetInfo", "targetBlockData"),
    toggle<&Settings::information, &Settings::Information::targetCoordinates>("information.targetCoordinates", "targetInfo", "targetCoordinates"),
    toggle<&Settings::information, &Settings::Information::targetMeasure>("information.targetMeasure", "targetInfo", "targetMeasure"),
    {"information.targetDistance", "targetInfo", "targetDistance",
        [](Settings const& s) -> OptionValue { return s.information.targetDistance; },
        [](Settings& s, int direction) { s.information.targetDistance += direction; s.normalize(); },
        NumericOption{2, 64, [](Settings& s, float v) { s.information.targetDistance = v; }, 1}},
    toggle<&Settings::information, &Settings::Information::targetFullRange>("information.targetFullRange", "targetInfo", "targetFullRange"),
    toggle<&Settings::information, &Settings::Information::targetSchematic>("information.targetSchematic", "targetInfo", "targetSchematic"),
    toggle<&Settings::information, &Settings::Information::targetLiquids>("information.targetLiquids", "targetInfo", "targetLiquids"),
    toggle<&Settings::information, &Settings::Information::durabilityHud>("information.durabilityHud", "durabilityHud", "durabilityHud"),
    toggle<&Settings::information, &Settings::Information::durabilityMainHand>("information.durabilityMainHand", "durabilityHud", "durabilityMainHand"),
    toggle<&Settings::information, &Settings::Information::durabilityOffhand>("information.durabilityOffhand", "durabilityHud", "durabilityOffhand"),
    toggle<&Settings::information, &Settings::Information::durabilityArmor>("information.durabilityArmor", "durabilityHud", "durabilityArmor"),
    toggle<&Settings::information, &Settings::Information::durabilityElytra>("information.durabilityElytra", "durabilityHud", "durabilityElytra"),
    toggle<&Settings::information, &Settings::Information::durabilityAmmo>("information.durabilityAmmo", "durabilityHud", "durabilityAmmo"),
    choice<&Settings::information, &Settings::Information::durabilityLook, durabilityLookLabels>("information.durabilityLook", "durabilityHud", "durabilityLook"),
    toggle<&Settings::information, &Settings::Information::offhandSlot>("information.offhandSlot", "offhandSlot", "offhandSlot"),
    toggle<&Settings::information, &Settings::Information::offhandSlotEmpty>("information.offhandSlotEmpty", "offhandSlot", "offhandSlotEmpty"),
    hudNumeric<ui::HudElementId::OffhandSlot, &ui::HudElement::scale>("hud.offhandSlot.scale", "offhandSlot", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    toggle<&Settings::information, &Settings::Information::playerListPlatform>("information.playerListPlatform", "playerList", "playerListPlatform"),
    toggle<&Settings::information, &Settings::Information::playerListDimension>("information.playerListDimension", "playerList", "playerListDimension"),
    toggle<&Settings::information, &Settings::Information::playerListDistance>("information.playerListDistance", "playerList", "playerListDistance"),
    toggle<&Settings::information, &Settings::Information::playerListMembers>("information.playerListMembers", "playerList", "playerListMembers"),
    toggle<&Settings::information, &Settings::Information::playerListPing>("information.playerListPing", "playerList", "playerListPing"),
    toggle<&Settings::information, &Settings::Information::playerListStatus>("information.playerListStatus", "playerList", "playerListStatus"),
    hudNumeric<ui::HudElementId::Container, &ui::HudElement::scale>("hud.container.scale", "lookInside", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudNumeric<ui::HudElementId::PlayerList, &ui::HudElement::scale>("hud.playerList.scale", "playerList", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::PlayerList, &ui::HudElement::background, lineBackgroundLabels>("hud.playerList.background", "playerList", "hudBackground"),
    hudToggle<ui::HudElementId::PlayerList, &ui::HudElement::shadow>("hud.playerList.shadow", "playerList", "hudShadow"),
    hudToggle<ui::HudElementId::PlayerList, &ui::HudElement::standardText>("hud.playerList.standardText", "playerList", "hudStandardText"),
    toggle<&Settings::information, &Settings::Information::inventoryHud>("information.inventoryHud", "inventoryHud", "inventoryHud"),
    toggle<&Settings::information, &Settings::Information::inventoryHotbar>("information.inventoryHotbar", "inventoryHud", "inventoryHotbar"),
    hudNumeric<ui::HudElementId::Inventory, &ui::HudElement::scale>("hud.inventory.scale", "inventoryHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Inventory, &ui::HudElement::background, elementBackgroundLabels>("hud.inventory.background", "inventoryHud", "hudBackground"),
    hudToggle<ui::HudElementId::Inventory, &ui::HudElement::shadow>("hud.inventory.shadow", "inventoryHud", "hudShadow"),
    toggle<&Settings::information, &Settings::Information::usedSlots>("information.usedSlots", "usedSlots", "usedSlots"),
    toggle<&Settings::information, &Settings::Information::usedSlotsHotbar>("information.usedSlotsHotbar", "usedSlots", "inventoryHotbar"),
    hudNumeric<ui::HudElementId::UsedSlots, &ui::HudElement::scale>("hud.usedSlots.scale", "usedSlots", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::UsedSlots, &ui::HudElement::background, elementBackgroundLabels>("hud.usedSlots.background", "usedSlots", "hudBackground"),
    hudToggle<ui::HudElementId::UsedSlots, &ui::HudElement::shadow>("hud.usedSlots.shadow", "usedSlots", "hudShadow"),
    toggle<&Settings::information, &Settings::Information::gameHud>("information.gameHud", "gameHud", "gameHud"),
    gameHudPart<&Settings::Information::chatPosition, &Settings::Information::showChat>("information.chatPosition", "chatPart"),
    hudNumeric<ui::HudElementId::Chat, &ui::HudElement::scale>("hud.chat.scale", "gameHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    gameHudPart<&Settings::Information::paperDollPosition, &Settings::Information::showPaperDoll>("information.paperDollPosition", "paperDollPart"),
    hudNumeric<ui::HudElementId::PaperDoll, &ui::HudElement::scale>("hud.paperDoll.scale", "gameHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    gameHudPart<&Settings::Information::scoreboardPosition, &Settings::Information::showScoreboard>("information.scoreboardPosition", "scoreboardPart"),
    hudNumeric<ui::HudElementId::Scoreboard, &ui::HudElement::scale>("hud.scoreboard.scale", "gameHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    gameHudPart<&Settings::Information::bossBarPosition, &Settings::Information::showBossBars>("information.bossBarPosition", "bossBarsPart"),
    hudNumeric<ui::HudElementId::BossBars, &ui::HudElement::scale>("hud.bossBars.scale", "gameHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    toggle<&Settings::information, &Settings::Information::hideGamePosition>("information.hideGamePosition", "gameHud", "hideGamePosition"),
    toggle<&Settings::information, &Settings::Information::hideGameDays>("information.hideGameDays", "gameHud", "hideGameDays"),
    toggle<&Settings::information, &Settings::Information::paperDollAlways>("information.paperDollAlways", "paperDoll", "paperDollAlways"),
    toggle<&Settings::information, &Settings::Information::effectsHud>("information.effectsHud", "statusEffects", "statusEffects"),
    // The stable id stays effectsNames: a row's own key is saved under it.
    {"information.effectsNames", "statusEffects", "effectsContent",
        [](Settings const& value) -> OptionValue { return ChoiceValue{effectsContentLabels[static_cast<size_t>(value.information.effectsContent())]}; },
        [](Settings& value, int direction) {
            int content = value.information.effectsContent() + (direction < 0 ? 2 : 1);
            value.information.setEffectsContent(content % 3);
        }},
    toggle<&Settings::information, &Settings::Information::effectsWarning>("information.effectsWarning", "statusEffects", "effectsWarning"),
    toggle<&Settings::information, &Settings::Information::effectsHideVanilla>("information.effectsHideVanilla", "statusEffects", "effectsHideVanilla"),
    hudNumeric<ui::HudElementId::StatusEffects, &ui::HudElement::scale>("hud.statusEffects.scale", "statusEffects", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::StatusEffects, &ui::HudElement::background, lineBackgroundLabels>("hud.statusEffects.background", "statusEffects", "hudBackground"),
    hudToggle<ui::HudElementId::StatusEffects, &ui::HudElement::shadow>("hud.statusEffects.shadow", "statusEffects", "hudShadow"),
    hudToggle<ui::HudElementId::StatusEffects, &ui::HudElement::standardText>("hud.statusEffects.standardText", "statusEffects", "hudStandardText"),
    toggle<&Settings::information, &Settings::Information::saturation>("information.saturation", "saturation", "saturation"),
    toggle<&Settings::information, &Settings::Information::saturationPreview>("information.saturationPreview", "saturation", "saturationPreview"),
    toggle<&Settings::information, &Settings::Information::hud>("information.hud", "infoHud", "infoHud"),
    toggle<&Settings::information, &Settings::Information::coordinates>("information.coordinates", "infoHud", "hudCoordinates"),
    toggle<&Settings::information, &Settings::Information::block>("information.block", "infoHud", "hudBlock"),
    toggle<&Settings::information, &Settings::Information::targetBlock>("information.targetBlock", "infoHud", "hudTargetBlock"),
    toggle<&Settings::information, &Settings::Information::scaledCoordinates>("information.scaledCoordinates", "infoHud", "hudScaledCoordinatesRow"),
    toggle<&Settings::information, &Settings::Information::chunk>("information.chunk", "infoHud", "hudChunk"),
    toggle<&Settings::information, &Settings::Information::slimeChunk>("information.slimeChunk", "infoHud", "hudSlimeChunk"),
    toggle<&Settings::information, &Settings::Information::dimension>("information.dimension", "infoHud", "hudDimension"),
    toggle<&Settings::information, &Settings::Information::biome>("information.biome", "infoHud", "hudBiome"),
    {"information.biomeDisplay", "infoHud", "hudBiomeDisplay",
        [](Settings const& s) -> OptionValue {
            size_t mode = !s.information.biomeId ? 0 : s.information.biomeIdOnly ? 2 : 1;
            return ChoiceValue{biomeDisplayLabels[mode]};
        },
        [](Settings& s, int direction) {
            int mode = !s.information.biomeId ? 0 : s.information.biomeIdOnly ? 2 : 1;
            mode = (mode + (direction < 0 ? 2 : 1)) % 3;
            s.information.biomeId = mode != 0;
            s.information.biomeIdOnly = mode == 2;
        }},
    toggle<&Settings::information, &Settings::Information::facing>("information.facing", "infoHud", "hudFacing"),
    toggle<&Settings::information, &Settings::Information::rotation>("information.rotation", "infoHud", "hudRotation"),
    toggle<&Settings::information, &Settings::Information::yaw>("information.yaw", "infoHud", "hudYaw"),
    toggle<&Settings::information, &Settings::Information::pitch>("information.pitch", "infoHud", "hudPitch"),
    toggle<&Settings::information, &Settings::Information::speed>("information.speed", "infoHud", "hudSpeed"),
    toggle<&Settings::information, &Settings::Information::horizontalSpeed>("information.horizontalSpeed", "infoHud", "hudHorizontalSpeed"),
    toggle<&Settings::information, &Settings::Information::verticalSpeed>("information.verticalSpeed", "infoHud", "hudVerticalSpeed"),
    toggle<&Settings::information, &Settings::Information::sprinting>("information.sprinting", "infoHud", "hudSprintingRow"),
    toggle<&Settings::information, &Settings::Information::light>("information.light", "infoHud", "hudLight"),
    toggle<&Settings::information, &Settings::Information::weather>("information.weather", "infoHud", "hudWeather"),
    toggle<&Settings::information, &Settings::Information::time>("information.time", "infoHud", "hudTime"),
    toggle<&Settings::information, &Settings::Information::moon>("information.moon", "infoHud", "hudMoon"),
    toggle<&Settings::information, &Settings::Information::difficulty>("information.difficulty", "infoHud", "debugDifficulty"),
    toggle<&Settings::information, &Settings::Information::fps>("information.fps", "infoHud", "hudFps"),
    toggle<&Settings::information, &Settings::Information::frameTime>("information.frameTime", "infoHud", "hudFrameTime"),
    toggle<&Settings::information, &Settings::Information::tps>("information.tps", "infoHud", "hudTps"),
    toggle<&Settings::information, &Settings::Information::mspt>("information.mspt", "infoHud", "hudMspt"),
    toggle<&Settings::information, &Settings::Information::ping>("information.ping", "infoHud", "hudPing"),
    toggle<&Settings::information, &Settings::Information::realTime>("information.realTime", "infoHud", "hudRealTime"),
    toggle<&Settings::information, &Settings::Information::realTimeDate>("information.realTimeDisplay", "infoHud", "hudRealTimeDisplay"),
    toggle<&Settings::inventory, &Settings::Inventory::toolSwitch>("inventory.toolSwitch", "toolSwitch", "toolSwitch"),
    toggle<&Settings::inventory, &Settings::Inventory::toolSwitchInventory>("inventory.toolSwitchInventory", "toolSwitch", "toolSwitchInventory"),
    choice<&Settings::inventory, &Settings::Inventory::toolSwitchSlot, fetchSlotLabels>("inventory.toolSwitchSlot", "toolSwitch", "fetchSlot"),
    choice<&Settings::inventory, &Settings::Inventory::toolSwitchDrop, toolDropLabels>("inventory.toolSwitchDrop", "toolSwitch", "toolDrop"),
    toggle<&Settings::inventory, &Settings::Inventory::weaponSwitch>("inventory.weaponSwitch", "weaponSwitch", "weaponSwitch"),
    toggle<&Settings::inventory, &Settings::Inventory::weaponSwitchInventory>("inventory.weaponSwitchInventory", "weaponSwitch", "weaponSwitchInventory"),
    choice<&Settings::inventory, &Settings::Inventory::weaponSwitchSlot, fetchSlotLabels>("inventory.weaponSwitchSlot", "weaponSwitch", "fetchSlot"),
    toggle<&Settings::inventory, &Settings::Inventory::handRestock>("inventory.handRestock", "handRestock", "handRestock"),
    toggle<&Settings::inventory, &Settings::Inventory::restockOffhand>("inventory.restockOffhand", "handRestock", "restockOffhand"),
    toggle<&Settings::inventory, &Settings::Inventory::restockShulkerBoxes>("inventory.restockShulkerBoxes", "handRestock", "restockShulkerBoxes"),
    toggle<&Settings::inventory, &Settings::Inventory::restockBuckets>("inventory.restockBuckets", "handRestock", "restockBuckets"),
    {"inventory.restockThreshold", "handRestock", "restockThreshold",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.inventory.restockThreshold); },
        [](Settings& s, int direction) { s.inventory.restockThreshold += direction; s.normalize(); },
        NumericOption{0, 63, [](Settings& s, float v) { s.inventory.restockThreshold = static_cast<int>(v + .5f); }, 1}},
    toggle<&Settings::inventory, &Settings::Inventory::restockFromHotbar>("inventory.restockFromHotbar", "handRestock", "restockFromHotbar"),
    choice<&Settings::inventory, &Settings::Inventory::restockOrder, restockOrderLabels>("inventory.restockOrder", "handRestock", "restockOrder"),
    toggle<&Settings::inventory, &Settings::Inventory::fakeOffhand>("inventory.fakeOffhand", "fakeOffhand", "fakeOffhand"),
    {"inventory.fakeOffhandSlot", "fakeOffhand", "fakeOffhandSlot",
        [](Settings const& s) -> OptionValue {
            constexpr std::array<std::string_view, 9> labels = {
                "hotbarSlot.1", "hotbarSlot.2", "hotbarSlot.3", "hotbarSlot.4", "hotbarSlot.5",
                "hotbarSlot.6", "hotbarSlot.7", "hotbarSlot.8", "hotbarSlot.9"};
            return ChoiceValue{labels[std::clamp(s.inventory.fakeOffhandSlot, 1, 9) - 1]};
        },
        [](Settings& s, int direction) {
            int next = s.inventory.fakeOffhandSlot + (direction < 0 ? -1 : 1);
            s.inventory.fakeOffhandSlot = next < 1 ? 9 : next > 9 ? 1 : next;
        }},
    toggle<&Settings::overlays, &Settings::Overlays::hitboxes>("overlays.hitboxes", "hitboxes", "hitboxes"),
    toggle<&Settings::overlays, &Settings::Overlays::light>("overlays.light", "lightOverlay", "lightOverlay"),
    choice<&Settings::overlays, &Settings::Overlays::lightValue, overlay::lightValueLabels>("overlays.lightValue", "lightOverlay", "lightValueRow"),
    choice<&Settings::overlays, &Settings::Overlays::lightFacing, overlay::lightFacingLabels>("overlays.lightFacing", "lightOverlay", "lightFacingRow"),
    {"overlays.lightRange", "lightOverlay", "lightRange",
        [](Settings const& s) -> OptionValue { return s.overlays.lightRange; },
        [](Settings& s, int direction) { s.overlays.lightRange += direction; s.normalize(); },
        NumericOption{4, 64, [](Settings& s, float v) { s.overlays.lightRange = v; }, 1}},
    toggle<&Settings::overlays, &Settings::Overlays::redstone>("overlays.redstone", "redstoneOverlay", "redstoneOverlay"),
    {"overlays.redstoneRange", "redstoneOverlay", "lightRange",
        [](Settings const& s) -> OptionValue { return s.overlays.redstoneRange; },
        [](Settings& s, int direction) { s.overlays.redstoneRange += direction; s.normalize(); },
        NumericOption{4, 64, [](Settings& s, float v) { s.overlays.redstoneRange = v; }, 1}},
    {"overlays.hitboxDistance", "hitboxes", "hitboxDistance",
        [](Settings const& s) -> OptionValue { return s.overlays.hitboxDistance; },
        [](Settings& s, int direction) { s.overlays.hitboxDistance += direction * 8.f; s.normalize(); },
        NumericOption{8, 128, [](Settings& s, float v) { s.overlays.hitboxDistance = v; }, 8}},
    toggle<&Settings::visuals, &Settings::Visuals::hideOffhand>("visuals.hideOffhand", "hideOffhand", "hideOffhand"),
    toggle<&Settings::visuals, &Settings::Visuals::hideEffects>("visuals.hideEffects", "hideEffects", "hideEffects"),
    toggle<&Settings::visuals, &Settings::Visuals::connectedTextures>("visuals.connectedTextures", "connectedTextures", "connectedTextures"),
    toggle<&Settings::visuals, &Settings::Visuals::connectedCorners>("visuals.connectedCorners", "connectedTextures", "connectedCorners"),
    toggle<&Settings::visuals, &Settings::Visuals::connectedPaneCorners>("visuals.connectedPaneCorners", "connectedTextures", "connectedPaneCorners"),
    toggle<&Settings::visuals, &Settings::Visuals::blockHighlight>("visuals.blockHighlight", "blockHighlight", "blockHighlight"),
    toggle<&Settings::visuals, &Settings::Visuals::highlightThroughWalls>("visuals.highlightThroughWalls", "blockHighlight", "highlightThroughWalls"),
    choice<&Settings::visuals, &Settings::Visuals::highlightColor, visuals::highlight::lookLabels>("visuals.highlightColor", "blockHighlight", "highlightColorRow"),
    {"visuals.highlightStrength", "blockHighlight", "highlightStrength",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.visuals.highlightStrength); },
        [](Settings& s, int direction) { s.visuals.highlightStrength += direction * 5; s.normalize(); },
        NumericOption{0, 100, [](Settings& s, float v) { s.visuals.highlightStrength = static_cast<int>(std::lround(v)); }, 5}},
    toggle<&Settings::visuals, &Settings::Visuals::entityHighlight>("visuals.entityHighlight", "entityHighlight", "entityHighlight"),
    toggle<&Settings::visuals, &Settings::Visuals::entityThroughWalls>("visuals.entityThroughWalls", "entityHighlight", "highlightThroughWalls"),
    choice<&Settings::visuals, &Settings::Visuals::entityHighlightColor, visuals::highlight::lookLabels>("visuals.entityHighlightColor", "entityHighlight", "highlightColorRow"),
    toggle<&Settings::visuals, &Settings::Visuals::skipServerPacks>("visuals.skipServerPacks", "skipServerPacks", "skipServerPacks"),
    toggle<&Settings::visuals, &Settings::Visuals::hideNausea>("visuals.hideNausea", "hideEffects", "hideNausea"),
    toggle<&Settings::visuals, &Settings::Visuals::hideWeather>("visuals.hideWeather", "hideEffects", "hideWeather"),
    toggle<&Settings::visuals, &Settings::Visuals::hideParticles>("visuals.hideParticles", "hideEffects", "hideParticles"),
    toggle<&Settings::visuals, &Settings::Visuals::hideWater>("visuals.hideWater", "hideEffects", "hideWater"),
    toggle<&Settings::visuals, &Settings::Visuals::hideLava>("visuals.hideLava", "hideEffects", "hideLava"),
    toggle<&Settings::visuals, &Settings::Visuals::hidePowderSnow>("visuals.hidePowderSnow", "hideEffects", "hidePowderSnow"),
    toggle<&Settings::visuals, &Settings::Visuals::hideDistanceFog>("visuals.hideDistanceFog", "hideEffects", "hideDistanceFog"),
    toggle<&Settings::visuals, &Settings::Visuals::hidePortal>("visuals.hidePortal", "hideEffects", "hidePortal"),
    toggle<&Settings::interaction, &Settings::Interaction::permanentSprint>("interaction.permanentSprint", "permanentSprint", "permanentSprint"),
    toggle<&Settings::interaction, &Settings::Interaction::edgeGuard>("interaction.edgeGuard", "edgeGuard", "edgeGuard"),
    {"interaction.edgeMargin", "edgeGuard", "edgeMargin",
        [](Settings const& s) -> OptionValue { return s.interaction.edgeMargin; },
        [](Settings& s, int direction) {
            s.interaction.edgeMargin = std::round((s.interaction.edgeMargin + direction * .01f) * 100) / 100;
            s.normalize();
        },
        NumericOption{.02f, .3f, [](Settings& s, float v) { s.interaction.edgeMargin = v; s.normalize(); }, .01f}},
    toggle<&Settings::interaction, &Settings::Interaction::sneakPlacement>("interaction.sneakPlacement", "sneakPlacement", "sneakPlacement"),
    toggle<&Settings::interaction, &Settings::Interaction::sneakPlacementInvert>("interaction.sneakPlacementInvert", "sneakPlacement", "sneakPlacementInvert"),
    choice<&Settings::interaction, &Settings::Interaction::sneakPlacementPacket, sneakMethodLabels>("interaction.sneakPlacementPacket", "sneakPlacement", "sneakPlacementMethod"),
    toggle<&Settings::interaction, &Settings::Interaction::toolGuard>("interaction.toolGuard", "toolGuard", "toolGuard"),
    toggle<&Settings::interaction, &Settings::Interaction::toolGuardStrict>("interaction.toolGuardStrict", "toolGuard", "toolGuardStrict"),
    toggle<&Settings::interaction, &Settings::Interaction::elytraSwap>("interaction.elytraSwap", "elytraSwap", "elytraSwap"),
    toggle<&Settings::interaction, &Settings::Interaction::elytraFireworkJump>("interaction.elytraFireworkJump", "elytraSwap", "elytraFireworkJump"),
    toggle<&Settings::interaction, &Settings::Interaction::elytraRiptide>("interaction.elytraRiptide", "elytraSwap", "elytraRiptide"),
    {"interaction.elytraReturnSeconds", "elytraSwap", "elytraReturnSeconds",
        [](Settings const& s) -> OptionValue { return s.interaction.elytraReturnSeconds; },
        [](Settings& s, int direction) { s.interaction.elytraReturnSeconds += direction * .5f; s.normalize(); },
        NumericOption{0, 10, [](Settings& s, float v) { s.interaction.elytraReturnSeconds = v; }, .5f}},
    toggle<&Settings::overlays, &Settings::Overlays::chunkBorders>("overlays.chunkBorders", "chunkBorders", "chunkBorders"),
    toggle<&Settings::overlays, &Settings::Overlays::simulated>("overlays.simulated", "simulatedChunks", "simulatedChunks"),
    toggle<&Settings::overlays, &Settings::Overlays::simulatedOthers>("overlays.simulatedOthers", "simulatedChunks", "simulatedOthers"),
    toggle<&Settings::overlays, &Settings::Overlays::shapes>("overlays.shapes", "shapes", "shapeRendering"),
    toggle<&Settings::overlays, &Settings::Overlays::shapesShared>("overlays.shapesShared", "shapes", "shapesShared"),
    toggle<&Settings::overlays, &Settings::Overlays::shapesMine>("overlays.shapesMine", "shapes", "shapesMine"),
    choice<&Settings::camera, &Settings::Camera::zoomToggle, activationLabels>("camera.zoomActivation", "zoom", "zoomActivation"),
    choice<&Settings::camera, &Settings::Camera::freelookToggle, activationLabels>("camera.freelookActivation", "freelook", "freelookActivation"),
    choice<&Settings::camera, &Settings::Camera::freelookStartPerspective, perspectiveLabels>("camera.freelookStartPerspective", "freelook", "freelookStartPerspective"),
    choice<&Settings::camera, &Settings::Camera::freeCameraToggle, activationLabels>("camera.freecameraActivation", "freecamera", "freecameraActivation"),
    toggle<&Settings::camera, &Settings::Camera::freeCameraLeaveOnHit>("camera.freeCameraLeaveOnHit", "freecamera", "freeCameraLeaveOnHit"),
    choice<&Settings::camera, &Settings::Camera::freeCameraWorldFixed, cameraReferenceLabels>("camera.freeCameraWorldFixed", "freecamera", "freeCameraReference"),
    {"camera.freeCameraSpeed", "freecamera", "freeCameraSpeed",
        [](Settings const& s) -> OptionValue { return s.camera.freeCameraSpeed; },
        [](Settings& s, int direction) { s.camera.freeCameraSpeed = camera::adjustFlightSpeed(s.camera.freeCameraSpeed, direction); },
        NumericOption{5, 100, [](Settings& s, float v) { s.camera.freeCameraSpeed = v; }, 5}},
    choice<&Settings::camera, &Settings::Camera::freeCameraHide, freeCameraHideLabels>("camera.freeCameraHide", "freecamera", "freeCameraHide"),
    {"camera.freeCameraUndergroundHold", "freecamera", "undergroundHold",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.camera.freeCameraUndergroundHold); },
        [](Settings& s, int direction) { s.camera.freeCameraUndergroundHold += direction; s.normalize(); },
        NumericOption{-1, 6, [](Settings& s, float v) { s.camera.freeCameraUndergroundHold = static_cast<int>(std::lround(v)); }, 1, 0,
                      undergroundHoldLabels.data()}},
    {"camera.magnification", "zoom", "magnification",
        [](Settings const& s) -> OptionValue { return s.camera.magnification; },
        [](Settings& s, int direction) { s.camera.magnification += direction * .5f; s.normalize(); },
        NumericOption{2, 50, [](Settings& s, float v) { s.camera.magnification = v; }, .5f}},
    toggle<&Settings::camera, &Settings::Camera::zoomResetOnRelease>("camera.zoomResetOnRelease", "zoom", "zoomResetOnRelease"),
    toggle<&Settings::camera, &Settings::Camera::zoomWideAngle>("camera.zoomWideAngle", "zoom", "zoomWideAngle"),
    {"camera.zoomSmoothness", "zoom", "zoomSmoothness",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.camera.zoomSmoothness); },
        [](Settings& s, int direction) { s.camera.zoomSmoothness += direction * 5; s.normalize(); },
        NumericOption{camera::smooth::minSmoothness, 100, [](Settings& s, float v) { s.camera.zoomSmoothness = static_cast<int>(std::lround(v)); s.normalize(); }, camera::smooth::smoothnessStep}},
    toggle<&Settings::camera, &Settings::Camera::showMagnification>("camera.showMagnification", "zoom", "showMagnification"),
    toggle<&Settings::camera, &Settings::Camera::smoothCamera>("camera.smoothCamera", "smoothCamera", "smoothCamera"),
    {"camera.smoothness", "smoothCamera", "smoothness",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.camera.smoothness); },
        [](Settings& s, int direction) { s.camera.smoothness += direction * 5; s.normalize(); },
        NumericOption{camera::smooth::minSmoothness, 100, [](Settings& s, float v) { s.camera.smoothness = static_cast<int>(std::lround(v)); s.normalize(); }, camera::smooth::smoothnessStep}},
    {"camera.flightSmoothness", "smoothCamera", "flightSmoothness",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.camera.flightSmoothness); },
        [](Settings& s, int direction) { s.camera.flightSmoothness += direction * 5; s.normalize(); },
        NumericOption{0, 100, [](Settings& s, float v) { s.camera.flightSmoothness = static_cast<int>(std::lround(v)); s.normalize(); }, camera::smooth::smoothnessStep}},
    {"camera.smoothCameraZoom", "smoothCamera", "smoothCameraZoom",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.camera.smoothCameraZoom); },
        [](Settings& s, int direction) { s.camera.smoothCameraZoom += direction * camera::smooth::smoothnessStep; s.normalize(); },
        NumericOption{camera::smooth::minSmoothness, 100, [](Settings& s, float v) { s.camera.smoothCameraZoom = static_cast<int>(std::lround(v)); s.normalize(); }, camera::smooth::smoothnessStep}},
    toggle<&Settings::lighting, &Settings::Lighting::nightVision>("lighting.nightVision", "nightVision", "nightVision"),
    toggle<&Settings::lighting, &Settings::Lighting::nightVisionEven>("lighting.nightVisionEven", "nightVision", "nightVisionEven"),
    toggle<&Settings::inspection, &Settings::Inspection::containerPreviews>("inspection.containerPreviews", "previews", "previews"),
    toggle<&Settings::inspection, &Settings::Inspection::shulkerPreviews>("inspection.shulkerPreviews", "previews", "shulkerPreviews"),
    toggle<&Settings::inspection, &Settings::Inspection::bundlePreviews>("inspection.bundlePreviews", "previews", "bundlePreviews"),
    toggle<&Settings::inspection, &Settings::Inspection::emptyPreviews>("inspection.emptyPreviews", "previews", "emptyPreviews"),
    toggle<&Settings::inspection, &Settings::Inspection::shulkerSlotItem>("inspection.shulkerSlotItem", "previews", "shulkerSlotItem"),
    toggle<&Settings::inspection, &Settings::Inspection::shulkerFullness>("inspection.shulkerFullness", "previews", "shulkerFullness"),
    // One heading, a switch per kind of line, in the tooltip's order (L-319).
    toggle<&Settings::inspection, &Settings::Inspection::itemTooltip>("inspection.itemTooltip", "itemDetails", "itemTooltip"),
    toggle<&Settings::inspection, &Settings::Inspection::durability>("inspection.durability", "itemDetails", "durability"),
    toggle<&Settings::inspection, &Settings::Inspection::workPenalty>("inspection.workPenalty", "itemDetails", "workPenalty"),
    toggle<&Settings::inspection, &Settings::Inspection::itemDetailsStew>("inspection.itemDetailsStew", "itemDetails", "itemDetailsStew"),
    toggle<&Settings::inspection, &Settings::Inspection::foodValues>("inspection.foodValues", "itemDetails", "foodValues"),
    toggle<&Settings::inspection, &Settings::Inspection::itemDetails>("inspection.itemDetails", "itemDetails", "itemDetails"),
    toggle<&Settings::inspection, &Settings::Inspection::itemDetailsId>("inspection.itemDetailsId", "itemDetails", "itemDetailsId"),
    toggle<&Settings::inspection, &Settings::Inspection::itemDetailsTags>("inspection.itemDetailsTags", "itemDetails", "itemDetailsTags"),
    toggle<&Settings::inspection, &Settings::Inspection::itemDetailsNbt>("inspection.itemDetailsNbt", "itemDetails", "itemDetailsNbt"),
    toggle<&Settings::inspection, &Settings::Inspection::lockedTrades>("inspection.lockedTrades", "lockedTrades", "lockedTrades"),
    toggle<&Settings::inspection, &Settings::Inspection::englishSearch>("inspection.englishSearch", "englishSearch", "englishSearch"),
    toggle<&Settings::inventory, &Settings::Inventory::sorting>("inventory.sorting", "sorting", "sorting"),
    toggle<&Settings::inventory, &Settings::Inventory::repeatTrades>("inventory.repeatTrades", "repeatTrades", "repeatTrades"),
    toggle<&Settings::inventory, &Settings::Inventory::offhandSwap>("inventory.offhandSwap", "offhandSwap", "offhandSwap"),
    toggle<&Settings::inventory, &Settings::Inventory::offhandSwapFireworks>("inventory.offhandSwapFireworks", "offhandSwap", "offhandSwapFireworks"),
    toggle<&Settings::inventory, &Settings::Inventory::deathRestore>("inventory.deathRestore", "deathRestore", "deathRestore"),
    toggle<&Settings::inventory, &Settings::Inventory::recipes>("inventory.recipes", "recipes", "recipes"),
    toggle<&Settings::inventory, &Settings::Inventory::recipesFavorites>("inventory.recipesFavorites", "recipes", "recipesFavorites"),
    toggle<&Settings::inventory, &Settings::Inventory::searchHighlight>("inventory.searchHighlight", "recipes", "searchHighlight"),
    // The HUD's word (L-454): 0 % is no backdrop. Steps of 5 so the default 50 % can be chosen again
    // (with the HUD's 4 it could not, 2026-12-08).
    {"inventory.recipesBackdrop", "recipes", "band.backdrop",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.inventory.recipesBackdrop); },
        [](Settings& s, int direction) { s.inventory.recipesBackdrop += direction * 5; s.normalize(); },
        NumericOption{0, 100, [](Settings& s, float v) { s.inventory.recipesBackdrop = static_cast<int>(std::lround(v)); }, 5}},
    toggle<&Settings::inventory, &Settings::Inventory::plan>("inventory.plan", "plan", "plan"),
    toggle<&Settings::inventory, &Settings::Inventory::stores>("inventory.stores", "stores", "stores"),
    toggle<&Settings::inventory, &Settings::Inventory::storeMarks>("inventory.storeMarks", "stores", "storeMarks"),
    toggle<&Settings::inventory, &Settings::Inventory::massCraft>("inventory.massCraft", "massCraft", "massCraft"),
    {"inventory.massCraftDelay", "massCraft", "massCraftDelay",
        [](Settings const& s) -> OptionValue { return s.inventory.massCraftDelay; },
        [](Settings& s, int direction) { s.inventory.massCraftDelay += direction * .1f; s.normalize(); },
        NumericOption{0, 1, [](Settings& s, float v) { s.inventory.massCraftDelay = v; }, .1f}},
    toggle<&Settings::inventory, &Settings::Inventory::deathRestoreAll>("inventory.deathRestoreAll", "deathRestore", "deathRestoreAll"),
    toggle<&Settings::inventory, &Settings::Inventory::enchantOrderAnvil>("inventory.enchantOrderAnvil", "enchantOrder", "enchantOrderAnvil"),
    toggle<&Settings::inventory, &Settings::Inventory::enchantOrderAnvilChoose>("inventory.enchantOrderAnvilChoose", "enchantOrder", "enchantOrderAnvilChoose"),
    toggle<&Settings::inventory, &Settings::Inventory::enchantOrderAnvilMarks>("inventory.enchantOrderAnvilMarks", "enchantOrder", "enchantOrderAnvilMarks"),
    toggle<&Settings::inventory, &Settings::Inventory::sortContainers>("inventory.sortContainers", "sorting", "storage"),
    toggle<&Settings::inventory, &Settings::Inventory::transfer>("inventory.transfer", "transfer", "transfer"),
    toggle<&Settings::inventory, &Settings::Inventory::transferWheelOne>("inventory.transferWheelOne", "transfer", "transferWheelOne"),
    toggle<&Settings::inventory, &Settings::Inventory::transferWheelStack>("inventory.transferWheelStack", "transfer", "transferWheelStack"),
    toggle<&Settings::inventory, &Settings::Inventory::transferWheelMatching>("inventory.transferWheelMatching", "transfer", "transferWheelMatching"),
    toggle<&Settings::inventory, &Settings::Inventory::transferWheelAll>("inventory.transferWheelAll", "transfer", "transferWheelAll"),
    toggle<&Settings::inventory, &Settings::Inventory::transferClickMatching>("inventory.transferClickMatching", "transfer", "transferClickMatching"),
    toggle<&Settings::inventory, &Settings::Inventory::transferClickAll>("inventory.transferClickAll", "transfer", "transferClickAll"),
    toggle<&Settings::inventory, &Settings::Inventory::transferCursorMatching>("inventory.transferCursorMatching", "transfer", "transferCursorMatching"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDropMatching>("inventory.transferDropMatching", "transfer", "transferDropMatching"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDragStack>("inventory.transferDragStack", "transfer", "transferDragStack"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDragOne>("inventory.transferDragOne", "transfer", "transferDragOne"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDragKeepOne>("inventory.transferDragKeepOne", "transfer", "transferDragKeepOne"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDropAll>("inventory.transferDropAll", "transfer", "transferDropAll"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDropOne>("inventory.transferDropOne", "transfer", "transferDropOne"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDropKeepOne>("inventory.transferDropKeepOne", "transfer", "transferDropKeepOne"),
    toggle<&Settings::inventory, &Settings::Inventory::transferDropHovered>("inventory.transferDropHovered", "transfer", "transferDropHovered"),
    toggle<&Settings::ui, &Settings::Interface::toggleToasts>("interface.toggleToasts", "toasts", "toggleToasts"),
    choice<&Settings::ui, &Settings::Interface::animations, animationLabels>("interface.animations", "settings", "animations"),
    {"interface.hudRowHeight", "hudText", "hudRowHeight",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.ui.hudRowHeight); },
        [](Settings& s, int direction) { s.ui.hudRowHeight += direction; s.normalize(); },
        NumericOption{9, 16, [](Settings& s, float v) { s.ui.hudRowHeight = static_cast<int>(std::lround(v)); }, 1}},
    {"interface.hudBackgroundOpacity", "hudText", "hudBackgroundOpacity",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.ui.hudBackgroundOpacity); },
        [](Settings& s, int direction) {
            s.ui.hudBackgroundOpacity = static_cast<int>(std::lround(nextStep({0, 100, 5}, static_cast<float>(s.ui.hudBackgroundOpacity), direction)));
            s.normalize();
        },
        NumericOption{0, 100, [](Settings& s, float v) { s.ui.hudBackgroundOpacity = static_cast<int>(std::lround(v)); }, 5}},
    toggle<&Settings::ui, &Settings::Interface::automationStatus>("interface.automationStatus", "automationStatus", "automationStatus"),
    toggle<&Settings::ui, &Settings::Interface::bookPaste>("interface.bookPaste", "bookPaste", "bookPaste"),
    hudNumeric<ui::HudElementId::Info, &ui::HudElement::scale>("hud.info.scale", "infoHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Info, &ui::HudElement::background, lineBackgroundLabels>("hud.info.background", "infoHud", "hudBackground"),
    hudToggle<ui::HudElementId::Info, &ui::HudElement::shadow>("hud.info.shadow", "infoHud", "hudShadow"),
    hudNumeric<ui::HudElementId::Target, &ui::HudElement::scale>("hud.target.scale", "targetInfo", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Target, &ui::HudElement::background, elementBackgroundLabels>("hud.target.background", "targetInfo", "hudBackground"),
    hudToggle<ui::HudElementId::Target, &ui::HudElement::shadow>("hud.target.shadow", "targetInfo", "hudShadow"),
    hudToggle<ui::HudElementId::Target, &ui::HudElement::standardText>("hud.target.standardText", "targetInfo", "hudStandardText"),
    hudNumeric<ui::HudElementId::Status, &ui::HudElement::scale>("hud.status.scale", "automationStatus", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Status, &ui::HudElement::background, lineBackgroundLabels>("hud.status.background", "automationStatus", "hudBackground"),
    hudToggle<ui::HudElementId::Status, &ui::HudElement::shadow>("hud.status.shadow", "automationStatus", "hudShadow"),
    hudNumeric<ui::HudElementId::Toast, &ui::HudElement::scale>("hud.toast.scale", "toasts", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Toast, &ui::HudElement::background, elementBackgroundLabels>("hud.toast.background", "toasts", "hudBackground"),
    hudToggle<ui::HudElementId::Toast, &ui::HudElement::shadow>("hud.toast.shadow", "toasts", "hudShadow"),
    hudNumeric<ui::HudElementId::Magnification, &ui::HudElement::scale>("hud.magnification.scale", "zoom", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Magnification, &ui::HudElement::background, elementBackgroundLabels>("hud.magnification.background", "zoom", "hudBackground"),
    hudToggle<ui::HudElementId::Magnification, &ui::HudElement::shadow>("hud.magnification.shadow", "zoom", "hudShadow"),
    hudNumeric<ui::HudElementId::Durability, &ui::HudElement::scale>("hud.durability.scale", "durabilityHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Durability, &ui::HudElement::background, lineBackgroundLabels>("hud.durability.background", "durabilityHud", "hudBackground"),
    hudToggle<ui::HudElementId::Durability, &ui::HudElement::shadow>("hud.durability.shadow", "durabilityHud", "hudShadow"),
    hudToggle<ui::HudElementId::Durability, &ui::HudElement::standardText>("hud.durability.standardText", "durabilityHud", "hudStandardText"),
    toggle<&Settings::map, &Settings::Map::minimap>("map.minimap", "minimap", "minimap"),
    {"map.zoom", "minimap", "mapZoom",
        [](Settings const& s) -> OptionValue { return static_cast<float>(map::blocksAcross(s.map.zoom)); },
        [](Settings& s, int direction) { s.map.zoom = map::clampZoomIndex(map::clampZoomIndex(s.map.zoom) + (direction < 0 ? -1 : 1)); },
        stepped(mapWidthSteps, [](Settings& s, float v) { s.map.zoom = map::zoomIndexFor(static_cast<int>(std::lround(v))); })},
    toggle<&Settings::map, &Settings::Map::rotate>("map.rotate", "minimap", "mapRotate"),
    toggle<&Settings::map, &Settings::Map::round>("map.round", "minimap", "mapRound"),
    choice<&Settings::map, &Settings::Map::caveView, caveViewLabels>("map.caveView", "minimap", "mapCaveView"),
    choice<&Settings::map, &Settings::Map::netherView, netherViewLabels>("map.netherView", "minimap", "mapNetherView"),
    toggle<&Settings::map, &Settings::Map::compass>("map.compass", "minimap", "mapCompass"),
    toggle<&Settings::map, &Settings::Map::coordinates>("map.coordinates", "minimap", "mapCoordinates"),
    toggle<&Settings::map, &Settings::Map::scaledCoordinates>("map.scaledCoordinates", "minimap", "mapScaledCoordinates"),
    toggle<&Settings::map, &Settings::Map::chunk>("map.chunk", "minimap", "mapChunk"),
    toggle<&Settings::map, &Settings::Map::biome>("map.biome", "minimap", "mapBiome"),
    // L-297: three headings of one shape, each with a "Shown on" row.
    toggle<&Settings::map, &Settings::Map::mapMarks>("map.mapMarks", "mapMarks", "mapMarks"),
    toggle<&Settings::map, &Settings::Map::worldMapWaypoints>("map.worldMapWaypoints", "mapMarks", "mapMarkWaypoints"),
    toggle<&Settings::map, &Settings::Map::worldMapSchematics>("map.worldMapSchematics", "mapMarks", "mapMarkSchematics"),
    toggle<&Settings::map, &Settings::Map::worldMapShapes>("map.worldMapShapes", "mapMarks", "mapMarkShapes"),
    choice<&Settings::map, &Settings::Map::marksShownOn, shownOnLabels>("map.marksShownOn", "mapMarks", "mapShownOn"),
    toggle<&Settings::map, &Settings::Map::radar>("map.radar", "radar", "mapRadar"),
    toggle<&Settings::map, &Settings::Map::radarPlayers>("map.radarPlayers", "radar", "mapRadarPlayers"),
    toggle<&Settings::map, &Settings::Map::radarNames>("map.radarNames", "radar", "mapRadarNames"),
    toggle<&Settings::map, &Settings::Map::radarEdge>("map.radarEdge", "radar", "mapRadarEdge"),
    toggle<&Settings::map, &Settings::Map::radarHostile>("map.radarHostile", "radar", "mapRadarHostile"),
    toggle<&Settings::map, &Settings::Map::radarPassive>("map.radarPassive", "radar", "mapRadarPassive"),
    toggle<&Settings::map, &Settings::Map::radarItems>("map.radarItems", "radar", "mapRadarItems"),
    toggle<&Settings::map, &Settings::Map::radarInvisible>("map.radarInvisible", "radar", "mapRadarInvisible"),
    choice<&Settings::map, &Settings::Map::radarShownOn, shownOnLabels>("map.radarShownOn", "radar", "mapShownOn"),
    toggle<&Settings::map, &Settings::Map::radarFaces>("map.radarFaces", "radar", "mapRadarFaces"),
    {"map.radarMarkSize", "radar", "mapRadarMarkSize",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.map.radarMarkSize); },
        [](Settings& s, int direction) { s.map.radarMarkSize += direction * 5; s.normalize(); },
        NumericOption{50, 200, [](Settings& s, float v) { s.map.radarMarkSize = static_cast<int>(std::lround(v)); }, 5}},
    toggle<&Settings::map, &Settings::Map::radarKindOutline>("map.radarKindOutline", "radar", "mapRadarKindOutline"),
    toggle<&Settings::map, &Settings::Map::worldMapSlime>("map.worldMapSlime", "slimeChunks", "mapSlimeChunks"),
    choice<&Settings::map, &Settings::Map::slimeShownOn, shownOnLabels>("map.slimeShownOn", "slimeChunks", "mapShownOn"),
    toggle<&Settings::map, &Settings::Map::mapSimulated>("map.mapSimulated", "mapSimulated", "simulatedChunks"),
    choice<&Settings::map, &Settings::Map::simulatedShownOn, shownOnLabels>("map.simulatedShownOn", "mapSimulated", "mapShownOn"),
    toggle<&Settings::map, &Settings::Map::waypoints>("map.waypoints", "waypoints", "mapWaypoints"),
    toggle<&Settings::map, &Settings::Map::waypointsWorld>("map.waypointsWorld", "waypoints", "mapWaypointsWorld"),
    toggle<&Settings::map, &Settings::Map::waypointBeam>("map.waypointBeam", "waypoints", "mapWaypointBeam"),
    toggle<&Settings::map, &Settings::Map::waypointsShared>("map.waypointsShared", "waypoints", "mapWaypointsShared"),
    toggle<&Settings::map, &Settings::Map::waypointsMine>("map.waypointsMine", "waypoints", "mapWaypointsMine"),
    choice<&Settings::map, &Settings::Map::waypointMeasure, waypointMeasureLabels>("map.waypointMeasure", "waypoints", "mapWaypointMeasure"),
    {"map.waypointDistance", "waypoints", "mapWaypointDistance",
        [](Settings const& s) -> OptionValue { return s.map.waypointDistance; },
        [](Settings& s, int direction) { s.map.waypointDistance = nextStep(waypointDistanceSteps, s.map.waypointDistance, direction); s.normalize(); },
        stepped(waypointDistanceSteps, [](Settings& s, float v) { s.map.waypointDistance = v; }, 0, "number.unlimited")},
    {"map.waypointArrival", "waypoints", "mapWaypointArrival",
        [](Settings const& s) -> OptionValue { return s.map.waypointArrival; },
        [](Settings& s, int direction) { s.map.waypointArrival += direction * 1.f; s.normalize(); },
        NumericOption{0, 32, [](Settings& s, float v) { s.map.waypointArrival = v; }, 1, 0, nullptr, {}, false, "number.never"}},
    toggle<&Settings::map, &Settings::Map::waypointsCrossScale>("map.waypointsCrossScale", "waypoints", "mapWaypointsCrossScale"),
    toggle<&Settings::map, &Settings::Map::waypointsDeath>("map.waypointsDeath", "waypoints", "mapWaypointsDeath"),
    toggle<&Settings::map, &Settings::Map::waypointsDeathTemporary>("map.waypointsDeathTemporary", "waypoints", "mapWaypointsDeathTemporary"),
    toggle<&Settings::map, &Settings::Map::worldMap>("map.worldMap", "worldMap", "worldMap"),
    toggle<&Settings::map, &Settings::Map::sharedMap>("map.sharedMap", "worldMap", "mapSharedMap"),
    toggle<&Settings::map, &Settings::Map::worldMapNames>("map.worldMapNames", "worldMap", "worldMapNames"),
    toggle<&Settings::map, &Settings::Map::seedLink>("map.seedLink", "worldMap", "mapSeedLink"),
    choice<&Settings::map, &Settings::Map::seedSite, seedSiteLabels>("map.seedSite", "worldMap", "mapSeedSite"),
    toggle<&Settings::schematic, &Settings::Schematic::enabled>("schematic.enabled", "schematic", "schematicShown"),
    toggle<&Settings::schematic, &Settings::Schematic::shared>("schematic.shared", "schematic", "schematicShared"),
    toggle<&Settings::schematic, &Settings::Schematic::mine>("schematic.mine", "schematic", "schematicMine"),
    {"schematic.ghostTint", "schematicLook", "schematicGhostTint",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.schematic.ghostTint); },
        [](Settings& s, int direction) { s.schematic.ghostTint += direction * 5; s.normalize(); },
        NumericOption{0, 100, [](Settings& s, float v) { s.schematic.ghostTint = static_cast<int>(std::lround(v)); }, 5}},
    {"schematic.ghostSize", "schematicLook", "schematicGhostSize",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.schematic.ghostSize); },
        [](Settings& s, int direction) { s.schematic.ghostSize += direction * 5; s.normalize(); },
        NumericOption{50, 100, [](Settings& s, float v) { s.schematic.ghostSize = static_cast<int>(std::lround(v)); }, 5}},
    {"schematic.ghostOpacity", "schematicLook", "schematicGhostOpacity",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.schematic.ghostOpacity); },
        [](Settings& s, int direction) { s.schematic.ghostOpacity += direction * 5; s.normalize(); },
        NumericOption{10, 100, [](Settings& s, float v) { s.schematic.ghostOpacity = static_cast<int>(std::lround(v)); }, 5}},
    {"schematic.ghostLineWidth", "schematicLook", "schematicGhostLineWidth",
        [](Settings const& s) -> OptionValue { return static_cast<float>(s.schematic.ghostLineWidth); },
        [](Settings& s, int direction) { s.schematic.ghostLineWidth += direction; s.normalize(); },
        NumericOption{0, 5, [](Settings& s, float v) { s.schematic.ghostLineWidth = static_cast<int>(std::lround(v)); }, 1, 0,
                      ghostLineWidthLabels.data()}},
    choice<&Settings::schematic, &Settings::Schematic::menuBackground, menuBackgroundLabels>("schematic.menuBackground", "schematicMenu", "schematicMenuBackground"),
    toggle<&Settings::schematic, &Settings::Schematic::menuSmall>("schematic.menuSmall", "schematicMenu", "schematicMenuSmall"),
    toggle<&Settings::schematic, &Settings::Schematic::repeatAllSteps>("schematic.repeatAllSteps", "schematicRepeat", "schematicRepeatAll"),
    toggle<&Settings::schematic, &Settings::Schematic::menuReopen>("schematic.menuReopen", "schematicMenu", "schematicMenuReopen"),
    {"schematic.outlineDistance", "schematicLook", "schematicOutlineDistance",
        [](Settings const& s) -> OptionValue { return s.schematic.outlineDistance; },
        [](Settings& s, int direction) { s.schematic.outlineDistance = nextStep(outlineDistanceSteps, s.schematic.outlineDistance, direction); s.normalize(); },
        stepped(outlineDistanceSteps, [](Settings& s, float v) { s.schematic.outlineDistance = v; }, 0, "number.unlimited")},
    toggle<&Settings::schematic, &Settings::Schematic::mistakeMarks>("schematic.mistakeMarks", "schematicCheck", "schematicMistakeMarks"),
    // Show, then classify (a wrong block becomes a wrong state, still a mistake), then the Ignore switches,
    // milder to stronger (maintainer 2026-11-17).
    toggle<&Settings::schematic, &Settings::Schematic::litAsState>("schematic.litAsState", "schematicCheck", "schematicLitAsState"),
    toggle<&Settings::schematic, &Settings::Schematic::ignoreSignal>("schematic.ignoreSignal", "schematicCheck", "schematicIgnoreSignal"),
    toggle<&Settings::schematic, &Settings::Schematic::ignoreGrowth>("schematic.ignoreGrowth", "schematicCheck", "schematicIgnoreGrowth"),
    toggle<&Settings::schematic, &Settings::Schematic::ignoreBlockEntities>("schematic.ignoreBlockEntities", "schematicCheck", "schematicIgnoreBlockEntities"),
    toggle<&Settings::schematic, &Settings::Schematic::ignoreSignText>("schematic.ignoreSignText", "schematicCheck", "schematicIgnoreSignText"),
    toggle<&Settings::schematic, &Settings::Schematic::placementAssist>("schematic.placementAssist", "schematicAssist", "schematicAssist"),
    toggle<&Settings::schematic, &Settings::Schematic::planMaterials>("schematic.planMaterials", "plan", "schematicPlanMaterials"),
    toggle<&Settings::schematic, &Settings::Schematic::hud>("schematic.hud", "schematicHud", "schematicHud"),
    toggle<&Settings::schematic, &Settings::Schematic::hudVerify>("schematic.hudVerify", "schematicHud", "schematicHudVerify"),
    toggle<&Settings::schematic, &Settings::Schematic::hudMaterials>("schematic.hudMaterials", "schematicHud", "schematicHudMaterials"),
    hudNumeric<ui::HudElementId::Schematic, &ui::HudElement::scale>("hud.schematic.scale", "schematicHud", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Schematic, &ui::HudElement::background, elementBackgroundLabels>("hud.schematic.background", "schematicHud", "hudBackground"),
    hudToggle<ui::HudElementId::Schematic, &ui::HudElement::shadow>("hud.schematic.shadow", "schematicHud", "hudShadow"),
    hudToggle<ui::HudElementId::Schematic, &ui::HudElement::standardText>("hud.schematic.standardText", "schematicHud", "hudStandardText"),
    hudNumeric<ui::HudElementId::Minimap, &ui::HudElement::scale>("hud.minimap.scale", "minimap", "hudScale", ui::hudScaleMin, ui::hudScaleMax),
    hudChoice<ui::HudElementId::Minimap, &ui::HudElement::background, elementBackgroundLabels>("hud.minimap.background", "minimap", "hudBackground"),
    hudToggle<ui::HudElementId::Minimap, &ui::HudElement::shadow>("hud.minimap.shadow", "minimap", "hudShadow"),
    hudToggle<ui::HudElementId::Minimap, &ui::HudElement::standardText>("hud.minimap.standardText", "minimap", "hudStandardText"),
});
inline Option const* find(std::string_view id) {
    for (auto const& option : options) if (option.id == id) return &option;
    return nullptr;
}
// Set one option back to its value in `defaults` through its own accessors:
// numbers are written, switches and choices are stepped until they match.
inline void resetOption(Settings& value, Option const& option, Settings const& defaults) {
    auto target = option.read(defaults);
    if (auto const* number = std::get_if<float>(&target)) {
        if (option.numeric) option.numeric->write(value, *number);
        return;
    }
    for (int i = 0; i < 16 && option.read(value) != target; ++i) option.adjust(value, 1);
}
}
