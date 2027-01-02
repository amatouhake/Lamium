#pragma once
#include "ui/HudEditorLayout.h"
#include "ui/ScrollBar.h"
#include "settings/Options.h"
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

namespace lamium::ui::hud_editor {
// The HUD layout editor's "Settings" popover (L-523): every setting that
// changes how the selected element is drawn, in one list, each row the
// settings table's own option. First how it looks, then what it shows. What
// changes how a feature behaves (a distance, a key, what is searched) stays in
// the settings table, where the last row leads (L-487).
enum class EntryKind { Heading, Switch, Stepper };
struct SettingsEntry {
    EntryKind kind = EntryKind::Switch;
    std::string option; // the settings option's id; a heading's translation key
    std::string line;   // Info line id, for reordering; empty elsewhere
};
// How it looks: the element's own choices, then the ones every element shares.
inline std::vector<std::string> looksOf(HudElementId id) {
    std::vector<std::string> out;
    switch (id) {
    case HudElementId::Minimap: out = {"map.zoom", "map.rotate", "map.round"}; break;
    case HudElementId::Target: out = {"information.targetHealth", "information.targetArmor", "information.targetGrowth"}; break;
    case HudElementId::StatusEffects: out = {"information.effectsNames", "information.effectsWarning"}; break;
    case HudElementId::Durability: out = {"information.durabilityLook"}; break;
    case HudElementId::Info: out = {"information.biomeDisplay", "information.realTimeDisplay"}; break;
    default: break;
    }
    for (std::string_view field : {"background", "shadow", "standardText"}) {
        if (field == "standardText" && !hudTextChoice(id)) continue;
        auto option = "hud." + std::string(hudElementKey(id)) + "." + std::string(field);
        if (settings::find(option)) out.push_back(std::move(option));
    }
    return out;
}
// What it shows (L-336): a switch each. Only the Info HUD's lines, listed
// apart, can also be reordered; other elements keep the order their layout gives.
inline std::vector<std::string> contentsOf(HudElementId id) {
    switch (id) {
    case HudElementId::Target:
        return {"information.targetIcon", "information.targetIdentifier", "information.targetStates", "information.targetBlockData",
                "information.targetCoordinates", "information.targetMeasure"};
    case HudElementId::Durability:
        return {"information.durabilityMainHand", "information.durabilityOffhand", "information.durabilityArmor", "information.durabilityElytra",
                "information.durabilityAmmo"};
    case HudElementId::Inventory: return {"information.inventoryHotbar"};
    // Map text (GitHub #80): in the order it is drawn, under the map.
    case HudElementId::Minimap: return {"map.compass", "map.coordinates", "map.scaledCoordinates", "map.chunk", "map.biome"};
    case HudElementId::UsedSlots: return {"information.usedSlotsHotbar"};
    case HudElementId::OffhandSlot: return {"information.offhandSlotEmpty"};
    case HudElementId::PlayerList:
        return {"information.playerListPlatform", "information.playerListDimension", "information.playerListDistance", "information.playerListMembers",
                "information.playerListPing", "information.playerListStatus"};
    case HudElementId::Schematic: return {"schematic.hudVerify", "schematic.hudMaterials"};
    default: return {};
    }
}
// The popover's rows, headings included: they scroll with the rest. A game
// part has none, and its popover is the link to the settings alone.
inline std::vector<SettingsEntry> settingsOf(HudElementId id, std::vector<std::string> const& lineOrder) {
    static Settings const defaults;
    std::vector<SettingsEntry> out;
    auto add = [&](std::string option, std::string line = {}) {
        auto const* row = settings::find(option);
        bool const toggles = row && std::holds_alternative<bool>(row->read(defaults));
        out.push_back({toggles ? EntryKind::Switch : EntryKind::Stepper, std::move(option), std::move(line)});
    };
    if (auto looks = looksOf(id); !looks.empty()) {
        out.push_back({EntryKind::Heading, "hudEditor.look", {}});
        for (auto& option : looks) add(std::move(option));
    }
    auto contents = contentsOf(id);
    bool const lines = id == HudElementId::Info;
    if (!contents.empty() || (lines && !lineOrder.empty())) {
        out.push_back({EntryKind::Heading, "hudEditor.contents", {}});
        for (auto& option : contents) add(std::move(option));
        if (lines) for (auto const& line : lineOrder) add("information." + line, line);
    }
    return out;
}
// Every value a stepper can show, to size it by the widest: it must not change
// its width, and move its arrows, as it is stepped.
inline std::vector<settings::OptionValue> stepperValues(settings::Option const& option) {
    std::vector<settings::OptionValue> out;
    if (option.numeric) {
        for (float value : settings::widestValues(*option.numeric)) out.push_back(value);
        return out;
    }
    Settings probe;
    for (auto value = option.read(probe); std::find(out.begin(), out.end(), value) == out.end() && out.size() < 16; value = option.read(probe)) {
        out.push_back(value);
        option.adjust(probe, 1);
    }
    return out;
}
// The settings row an element's link selects when its feature's own row would
// not say which: the game's parts share one feature. Empty: the feature row.
inline std::string_view settingsOption(HudElementId id) {
    switch (id) {
    case HudElementId::Chat: return "information.chatPosition";
    case HudElementId::PaperDoll: return "information.paperDollPosition";
    case HudElementId::Scoreboard: return "information.scoreboardPosition";
    case HudElementId::BossBars: return "information.bossBarPosition";
    default: return {};
    }
}

// Rows are 12 units; the scroll bar has its own strip on the right. As a
// settings row: the name on the left, the switch or the stepper at the right
// end; the Info lines put up and down arrows before the switch, the first
// line's up and the last line's down drawn off. The link to the settings is
// the last row, behind a line, and stays put while the others scroll. Rows
// meet the one-unit frame and the line, as the world map's menus do, so no
// thin band of background reads as a gap (DESIGN "Colors").
inline constexpr float settingsRowHeight = 12, popoverEdge = 1, settingsRule = 1;
// The popover is as wide as its longest row, the stepper as its longest value, within these.
inline constexpr float settingsWidthMin = 168, settingsWidthMax = 212, stepperWidthMin = 64, stepperWidthMax = 108, stepperCell = 10;
inline constexpr float rowPadLeft = 5, rowPadRight = 4, rowNameGap = 3, lineArrowsWidth = 28;
inline constexpr int settingsFewRows = 4; // fewer are not worth a place clear of the element
struct SettingsRowBox {
    int index = 0;           // into the entries
    EntryKind kind = EntryKind::Switch;
    Box row;                 // the hover band
    Box toggle;              // flips the switch
    Box stepper, less, more; // the stepper and its end cells
    std::optional<Box> up, down;
    bool canUp = false, canDown = false;
    Point switchAt, labelAt, upAt, downAt; // top-left corners to draw at
    float labelWidth = 0;
};
struct SettingsTrack { float x = 0, top = 0, track = 0; };
struct SettingsLayout {
    Box box;
    int first = 0, visible = 0, count = 0;
    std::optional<SettingsTrack> track;
    std::vector<SettingsRowBox> rows;
    Box link;                  // the whole row to the settings
    std::optional<float> rule; // the line above it, when rows are listed
};
// The width a row asks for: its name, its control (and arrows), and the scroll bar's strip.
inline float settingsRowWidth(float nameWidth, float controlWidth, bool arrows) {
    return rowPadLeft + nameWidth + rowNameGap + (arrows ? lineArrowsWidth : 0) + controlWidth + rowPadRight + rowBarGutter;
}
inline float settingsHeight(int visible, int count) {
    return static_cast<float>(visible) * settingsRowHeight + 2 * popoverEdge + settingsRowHeight + (count ? settingsRule : 0.f);
}
// Where the popover opens: under its toolbar, else beside it where more rows
// fit, else above it. A place over the element (or its name tag: `keepClear`)
// is taken only when no place clear of them has room for a few rows, since
// what the rows change should be seen. Never over the toolbar; whole rows only.
inline Box settingsPlace(Box bar, std::vector<Box> const& keepClear, int count, float w, float screenW, float screenH) {
    constexpr float gap = 2, margin = 2;
    std::optional<Box> best;
    std::tuple<bool, bool, int> bestRank; // clear with a few rows, holds the link at all, rows
    auto offer = [&](float x, float room, auto top) {
        int const rows = std::clamp(static_cast<int>((room - settingsHeight(0, count)) / settingsRowHeight), 0, count);
        float const h = settingsHeight(rows, count);
        Box const place{x, top(h), w, h};
        bool const clear = std::none_of(keepClear.begin(), keepClear.end(), [&](Box const& other) { return place.overlaps(other); });
        bool const holds = room >= settingsHeight(0, count);
        std::tuple const rank{holds && clear && rows >= std::min(count, settingsFewRows), holds, rows};
        if (best && bestRank >= rank) return;
        best = place;
        bestRank = rank;
    };
    float const x = std::clamp(bar.x, margin, std::max(margin, screenW - w - margin));
    float const under = bar.y + bar.h + gap;
    offer(x, screenH - under - margin, [&](float) { return under; });
    for (float side : {bar.x - gap - w, bar.x + bar.w + gap})
        if (side >= margin && side + w <= screenW - margin)
            offer(side, screenH - 2 * margin, [&](float h) { return std::clamp(bar.y, margin, std::max(margin, screenH - h - margin)); });
    offer(x, bar.y - gap - margin, [&](float h) { return bar.y - gap - h; });
    return *best;
}
// A flipped row can resize the element, and the toolbar may move with it: an
// open popover stays where it is, under the pointer, until something it must
// not cover reaches it.
inline bool settingsPlaceHolds(Box place, Box bar, std::vector<Box> const& keepClear, float screenW, float screenH) {
    return !place.overlaps(bar) && place.x + place.w <= screenW && place.y + place.h <= screenH
        && std::none_of(keepClear.begin(), keepClear.end(), [&](Box const& other) { return place.overlaps(other); });
}
inline SettingsLayout layoutSettings(Box box, std::vector<SettingsEntry> const& entries, int first, float stepperW, float switchW, float switchH) {
    SettingsLayout out;
    constexpr float rowH = settingsRowHeight;
    int const count = static_cast<int>(entries.size());
    out.box = box;
    out.count = count;
    out.visible = std::clamp(static_cast<int>((box.h - settingsHeight(0, count)) / rowH + .01f), 0, count);
    float const listTop = box.y + popoverEdge, listH = static_cast<float>(out.visible) * rowH;
    out.link = {box.x + popoverEdge, box.y + box.h - popoverEdge - rowH, box.w - 2 * popoverEdge, rowH};
    if (count) out.rule = out.link.y - settingsRule;
    out.first = std::clamp(first, 0, std::max(0, count - out.visible));
    if (out.visible < count && out.visible > 0) out.track = SettingsTrack{box.x + box.w - 5, listTop, listH};
    // Rows and their columns end short of the bar while it shows.
    float const gutter = out.track ? rowBarGutter : 0.f, right = box.x + box.w - rowPadRight - gutter;
    for (int i = 0; i < out.visible; ++i) {
        SettingsRowBox row;
        row.index = out.first + i;
        auto const& entry = entries[static_cast<size_t>(row.index)];
        row.kind = entry.kind;
        float const ry = listTop + static_cast<float>(i) * rowH;
        row.row = {box.x + popoverEdge, ry, box.w - 2 * popoverEdge - gutter, rowH};
        row.labelAt = {box.x + rowPadLeft, ry + 1};
        float nameEnd = right;
        if (row.kind == EntryKind::Stepper) {
            row.stepper = {right - stepperW, ry + 1, stepperW, rowH - 2};
            row.less = {row.stepper.x, row.stepper.y, stepperCell, row.stepper.h};
            row.more = {row.stepper.x + stepperW - stepperCell, row.stepper.y, stepperCell, row.stepper.h};
            nameEnd = row.stepper.x;
        } else if (row.kind == EntryKind::Switch) {
            // The whole row flips the switch; the arrows, tested first, take their own cells.
            row.toggle = {row.row.x, ry, right - row.row.x, rowH}; // to the switch's end, short of the scroll bar
            row.switchAt = {right - switchW, ry + (rowH - switchH) / 2};
            nameEnd = row.switchAt.x;
            if (!entry.line.empty()) {
                row.up = Box{row.switchAt.x - lineArrowsWidth, ry, 11, rowH};
                row.down = Box{row.switchAt.x - 17, ry, 13, rowH};
                row.canUp = row.index > 0 && !entries[static_cast<size_t>(row.index) - 1].line.empty();
                row.canDown = row.index + 1 < count && !entries[static_cast<size_t>(row.index) + 1].line.empty();
                row.upAt = {row.up->x + 4, ry + 4};
                row.downAt = {row.down->x + 4, ry + 4};
                nameEnd = row.up->x;
            }
        }
        row.labelWidth = nameEnd - row.labelAt.x - rowNameGap;
        out.rows.push_back(row);
    }
    return out;
}
// The scroll bar takes a press a little wider than it is drawn.
inline bool onSettingsTrack(SettingsLayout const& layout, float px, float py) {
    return layout.track && px >= layout.track->x + 1 - barReach && px < layout.track->x + 5 && py >= layout.track->top
        && py < layout.track->top + layout.track->track;
}
}
