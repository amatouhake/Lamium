#include "ui/HudEditor.h"
#include "ui/HudEditorLayout.h"
#include "ui/HudSettings.h"
#include "ui/ScrollDrag.h"
#include "ui/ListViewWidgets.h"
#include "ui/Localization.h"
#include "ui/ScreenParts.h"
#include "ui/SettingsRows.h"
#include "ui/Widgets.h"
#include "app/Runtime.h"
#include "features/information/InfoHud.h"
#include "features/information/InfoLines.h"
#include "settings/Options.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include <array>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#ifdef LAMIUM_HUD_EDITOR_TRACE
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <chrono>
#endif

namespace lamium::ui::hud_editor {
namespace {
// Everything clickable is laid out while drawing and hit-tested on the next
// press, so drawing and hit testing can never disagree.
enum class Command { Done, Reset, ResetAll, OpenSnap, OpenSettings, Snap, ScaleDown, ScaleUp, ScaleEdit, Flip, Step, LineUp, LineDown,
                     Shown, MoreSettings };
// `id`: the option a popover row writes, or the Info line its arrows move.
struct Control { Box box; Command command; int arg = 0; std::string id; };
enum class Popover { None, Snap, Settings };
// `under` is what lay under the press; `cycle` when the pressed element was
// already selected, so a click without a move goes to the one below it.
struct Drag {
    HudElementId id; float grabX, grabY, w, h, startX, startY;
    std::vector<HudElementId> under; bool cycle = false;
    bool moved = false; std::optional<Drop> drop;
    // Alt pressed once during the drag keeps it free until the button is
    // released, so letting go of Alt first does not pull it back (L-384).
    bool free = false;
};
// A scale handle being dragged: the element's anchor point stays put.
struct Resize { HudElementId id; Point anchor, handle; float scale; float start; };

std::optional<HudElementId> selected;
std::optional<Drag> drag;
std::optional<Resize> resize;
std::vector<Handle> handles; // The selected element's, as drawn.
bool editingScale = false;   // The toolbar's scale is being typed (screen::number()).
std::optional<Point> scaleField;
std::optional<Spot> spot; // Toolbar position; kept while only the look changes.
Popover popover = Popover::None;
int settingsFirst = 0;
// The Settings popover's measured size, once per opening, and where it stands.
struct SettingsFit { float width = 0, stepper = 0; };
std::optional<SettingsFit> settingsFit;
std::optional<Box> settingsBox;
Boxes lastBoxes;
std::vector<Control> controls;
std::optional<Box> toolbarBox, popoverBox;
// The Settings popover as drawn, for its scroll bar.
std::optional<SettingsLayout> settingsShown;
float screenW = 0, screenH = 0;
bool resetArmed = false; // "Reset layout" asks for a second press.

constexpr std::array<std::string_view, 11> growLabels{
    "grow.topLeft", "grow.topCenter", "grow.topRight", "grow.middleLeft", "grow.center",
    "grow.middleRight", "grow.bottomLeft", "grow.bottomCenter", "grow.bottomRight", "grow.middleLeft", "grow.bottomRight"};
std::string_view elementName(HudElementId id) {
    switch (id) {
    case HudElementId::Info: return "feature.infoHud";
    case HudElementId::Target: return "feature.targetInfo";
    case HudElementId::Status: return "feature.automationStatus";
    case HudElementId::Magnification: return "hudEditor.magnification";
    case HudElementId::Durability: return "feature.durabilityHud";
    case HudElementId::Minimap: return "feature.minimap";
    case HudElementId::Schematic: return "feature.schematicHud";
    case HudElementId::PlayerList: return "feature.playerList";
    case HudElementId::Container: return "feature.lookInside";
    case HudElementId::Inventory: return "feature.inventoryHud";
    case HudElementId::UsedSlots: return "feature.usedSlots";
    case HudElementId::OffhandSlot: return "feature.offhandSlot";
    case HudElementId::StatusEffects: return "feature.statusEffects";
    case HudElementId::Chat: return "chatPosition";
    case HudElementId::PaperDoll: return "paperDollPosition";
    case HudElementId::Scoreboard: return "scoreboardPosition";
    case HudElementId::BossBars: return "bossBarPosition";
    default: return "hudEditor.toast";
    }
}
HudElement& layoutElement(Settings::Hud& hud, HudElementId id) {
    switch (id) {
    case HudElementId::Info: return hud.info;
    case HudElementId::Target: return hud.target;
    case HudElementId::Status: return hud.status;
    case HudElementId::Magnification: return hud.magnification;
    case HudElementId::Durability: return hud.durability;
    case HudElementId::Minimap: return hud.minimap;
    case HudElementId::Schematic: return hud.schematic;
    case HudElementId::PlayerList: return hud.playerList;
    case HudElementId::Container: return hud.container;
    case HudElementId::Inventory: return hud.inventory;
    case HudElementId::UsedSlots: return hud.usedSlots;
    case HudElementId::OffhandSlot: return hud.offhandSlot;
    case HudElementId::StatusEffects: return hud.statusEffects;
    case HudElementId::Chat: return hud.chat;
    case HudElementId::PaperDoll: return hud.paperDoll;
    case HudElementId::Scoreboard: return hud.scoreboard;
    case HudElementId::BossBars: return hud.bossBars;
    default: return hud.toast;
    }
}
// The toolbar steps the scale through its option, as the popover's rows do theirs.
settings::Option const* lookOption(HudElementId id, std::string_view field) {
    return settings::find("hud." + std::string(hudElementKey(id)) + "." + std::string(field));
}
// Opens or closes a popover; the Settings one is measured and placed anew.
void show(Popover next) {
    popover = next;
    settingsFirst = 0;
    settingsFit.reset();
    settingsBox.reset();
}
// The element went elsewhere: its toolbar and popover follow.
void unplace() {
    spot.reset();
    settingsBox.reset();
}
void save(Settings const& value) {
    screen::setMessage(Runtime::instance().save(value) ? std::string{} : translated("saveError"));
}
void moveTo(HudElementId id, float x, float y, Box const& box) {
    auto value = Runtime::instance().preferences();
    auto& element = settings::hudElement(value, id);
    element = placeAt(element, x, y, box.w, box.h, screenW, screenH);
    save(value);
    unplace();
}
// `open`: its popover is showing, so it draws as on.
void button(MinecraftUIRenderContext& context, Box box, std::string text, bool hovered, bool open = false, bool dropdown = false) {
    Rgb color = drawButtonBox(context, box.x, box.y, box.w, box.h, hovered, open ? ButtonKind::Primary : ButtonKind::Plain);
    float textW = dropdown ? box.w - 9 : box.w;
    label(context, box.x, box.y + boxTextInset(), textW, std::move(text), color, Align::Center);
    if (dropdown) chevron(context, box.x + box.w - 9, box.y + 3, true, color);
}
bool hovering(Box const& box, float px, float py) { return box.contains(px, py); }

// ---- Toolbar ----
// The toolbar, its popovers and the action bar are opaque: element previews
// (the chat sample) showed through them (L-221).
constexpr float barHeight = 15, itemHeight = 11, pad = 2, gap = 3;
// A popover row's name as the settings table has it; a row that belongs to
// another one there names it too, since the two may be far apart here.
std::string rowName(settings::Option const& option) {
    auto name = splitLabel(translated(option.label)).name;
    auto const* under = rowUnder(option.id);
    auto const* parent = under ? settings::find(under->under) : nullptr;
    return parent ? splitLabel(translated(parent->label)).name + ": " + name : name;
}
std::string valueText(settings::Option const& option, settings::OptionValue const& value) {
    return optionValueText(option, value, [](std::string_view key) { return translated(key); });
}
// As wide as the longest row, its steppers as wide as their longest value, in
// every language, and the same whatever is chosen and however far it is scrolled.
SettingsFit measureSettings(MinecraftUIRenderContext& context, std::vector<SettingsEntry> const& entries) {
    SettingsFit fit{settingsWidthMin, stepperWidthMin};
    std::vector<std::pair<SettingsEntry const*, settings::Option const*>> rows;
    for (auto const& entry : entries)
        if (auto option = entry.kind == EntryKind::Heading ? nullptr : settings::find(entry.option)) rows.push_back({&entry, option});
    for (auto const& [entry, option] : rows)
        if (entry->kind == EntryKind::Stepper)
            for (auto const& value : stepperValues(*option))
                fit.stepper = std::max(fit.stepper, textWidth(context, valueText(*option, value)) + 2 * stepperCell + 4);
    fit.stepper = std::min(std::ceil(fit.stepper), stepperWidthMax);
    for (auto const& [entry, option] : rows)
        fit.width = std::max(fit.width, settingsRowWidth(textWidth(context, rowName(*option)),
                                                         entry->kind == EntryKind::Stepper ? fit.stepper : switchWidth, !entry->line.empty()));
    fit.width = std::min(std::ceil(fit.width), settingsWidthMax);
    return fit;
}
// `keepClear`: the element, its name tag and the tag's switch.
void drawSettings(MinecraftUIRenderContext& context, Settings const& value, Box bar, std::vector<Box> const& keepClear, float px, float py) {
    auto const entries = settingsOf(*selected, value.information.lineOrder);
    if (!settingsFit) settingsFit = measureSettings(context, entries);
    if (!settingsBox || !settingsPlaceHolds(*settingsBox, bar, keepClear, screenW, screenH))
        settingsBox = settingsPlace(bar, keepClear, static_cast<int>(entries.size()), std::min(settingsFit->width, screenW - 4), screenW, screenH);
    if (scroll_drag::holding(&settingsFirst)) scroll_drag::follow(py);
    auto layout = layoutSettings(*settingsBox, entries, settingsFirst, settingsFit->stepper, switchWidth, switchHeight);
    settingsFirst = layout.first;
    popoverBox = layout.box;
    std::vector<SettingsPopoverRow> rows(entries.size());
    for (auto const& place : layout.rows) {
        auto const& entry = entries[static_cast<size_t>(place.index)];
        auto& row = rows[static_cast<size_t>(place.index)];
        if (entry.kind == EntryKind::Heading) { row.name = translated(entry.option); continue; }
        // Each row is the settings row's own option, so it writes the same field.
        auto option = settings::find(entry.option);
        if (!option) continue;
        auto const now = option->read(value);
        row.name = rowName(*option);
        row.dim = rowPause(option->feature, option->id, value) == RowPause::NeededRow && rowUnder(option->id)->also.empty();
        if (entry.kind == EntryKind::Switch) {
            if (auto flag = std::get_if<bool>(&now)) row.on = *flag;
            controls.push_back({place.toggle, Command::Flip, 0, entry.option});
            if (place.up) controls.push_back({*place.up, Command::LineUp, 0, entry.line});
            if (place.down) controls.push_back({*place.down, Command::LineDown, 0, entry.line});
            continue;
        }
        row.value = valueText(*option, now);
        // Presses are tested from the last control back: the end cells go after the whole box. A press on
        // a choice's value steps on; a number only steps at its ends.
        if (auto number = std::get_if<float>(&now); number && option->numeric) {
            float const at = settings::stepFraction(option->numeric->steps(), *number);
            row.numeric = true;
            row.lowEnabled = at > 0;
            row.highEnabled = at < 1;
            controls.push_back({place.stepper, Command::Step, 0, entry.option});
        } else controls.push_back({place.stepper, Command::Step, 1, entry.option});
        controls.push_back({place.less, Command::Step, -1, entry.option});
        controls.push_back({place.more, Command::Step, 1, entry.option});
    }
    drawSettingsPopover(context, layout, rows, px, py, scroll_drag::holding(&settingsFirst), translated("hudEditor.moreSettings"));
    controls.push_back({layout.link, Command::MoreSettings});
    settingsShown = std::move(layout);
}
void drawToolbar(MinecraftUIRenderContext& context, Settings const& value, Box element, std::vector<Box> const& keepClear, float px, float py) {
    auto id = *selected;
    auto const& current = settings::hudElement(value, id);
    // Measure first so the spot can be computed from the real width.
    std::string snapText = translated("hudEditor.snap");
    std::string scaleText = std::format("{}%", static_cast<int>(current.scale));
    std::string settingsText = translated("hudEditor.settings");
    std::string resetText = translated("resetShort");
    float snapW = textWidth(context, snapText) + 17, scaleW = textWidth(context, "150%") + 24;
    float settingsW = textWidth(context, settingsText) + 17;
    // The element's reset stands apart from the other controls, behind a divider.
    float resetW = textWidth(context, resetText) + 8;
    float width = pad + snapW + gap + scaleW + gap + settingsW + gap + 1 + gap + resetW + pad;
    if (!spot || element.overlaps(Box{spot->x, spot->y, width, barHeight}))
        spot = toolbarSpot(element, width, barHeight, screenW, screenH);
    Box bar{spot->x, spot->y, width, barHeight};
    toolbarBox = bar;
    panel(context, bar.x, bar.y, bar.w, bar.h, opacity::screen);
    frame(context, bar.x, bar.y, bar.w, bar.h, palette::white, .14f);
    float x = bar.x + pad, y = bar.y + (barHeight - itemHeight) / 2;
    auto add = [&](float w, Command command) {
        Box box{x, y, w, itemHeight};
        controls.push_back({box, command});
        x += w + gap;
        return box;
    };
    auto snap = add(snapW, Command::OpenSnap);
    button(context, snap, snapText, hovering(snap, px, py), popover == Popover::Snap, true);
    {
        // Scale: arrows at both ends of one field; a click on the value types it.
        Box scaleBox{x, y, scaleW, itemHeight};
        controls.push_back({{scaleBox.x, y, 10, itemHeight}, Command::ScaleDown});
        controls.push_back({{scaleBox.x + scaleW - 10, y, 10, itemHeight}, Command::ScaleUp});
        controls.push_back({{scaleBox.x + 10, y, scaleW - 20, itemHeight}, Command::ScaleEdit});
        bool valid = !editingScale || screen::number().parsed(hudScaleMin, hudScaleMax).has_value();
        int hot = hovering({scaleBox.x, y, 10, itemHeight}, px, py) ? -1 : hovering({scaleBox.x + scaleW - 10, y, 10, itemHeight}, px, py) ? 1 : 0;
        drawStepper(context, scaleBox.x, y, scaleW, itemHeight, true, scaleText,
            {.editing = editingScale ? &screen::number() : nullptr, .warn = !valid, .hot = hot, .cell = 10});
        if (editingScale) scaleField = Point{scaleBox.x + 11, y};
        x += scaleW + gap;
    }
    auto settingsButton = add(settingsW, Command::OpenSettings);
    button(context, settingsButton, settingsText, hovering(settingsButton, px, py), popover == Popover::Settings, true);
    fill(context, x, bar.y + 3, 1, barHeight - 6, palette::white, .14f);
    x += 1 + gap;
    auto resetBox = add(resetW, Command::Reset);
    button(context, resetBox, resetText, hovering(resetBox, px, py));
    if (popover == Popover::Snap) {
        float cellW = 14, cellH = 9, cellGap = 2;
        std::string readout = translated("hudEditor.anchorReadout",
            translated(settings::anchorLabels[static_cast<size_t>(current.anchor)]),
            translated(growLabels[static_cast<size_t>(current.anchor)]));
        float w = std::max(3 * cellW + 2 * cellGap, textWidth(context, readout)) + 12;
        float h = 6 + 3 * cellH + 2 * cellGap + 4 + 12;
        auto at = popoverSpot(*spot, barHeight, w, h, screenW, screenH);
        popoverBox = Box{at.x, at.y, w, h};
        panel(context, at.x, at.y, w, h, opacity::screen);
        frame(context, at.x, at.y, w, h, palette::keyEdge);
        for (int i = 0; i < 9; ++i) {
            Box cell{at.x + 6 + (i % 3) * (cellW + cellGap), at.y + 6 + (i / 3) * (cellH + cellGap), cellW, cellH};
            bool on = static_cast<int>(current.anchor) == i;
            fill(context, cell.x, cell.y, cell.w, cell.h, on ? palette::accent : palette::keyFill);
            frame(context, cell.x, cell.y, cell.w, cell.h, hovering(cell, px, py) ? palette::white : palette::keyEdge);
            controls.push_back({cell, Command::Snap, i});
        }
        label(context, at.x + 6, at.y + 6 + 3 * cellH + 2 * cellGap + 3, w - 12, readout, palette::faint);
    } else if (popover == Popover::Settings) drawSettings(context, value, bar, keepClear, px, py);
}
// "Reset layout" and "Done" in a small titled panel, shown only while nothing
// is selected: every corner may hold an element (L-321).
void drawIdlePanel(MinecraftUIRenderContext& context, float px, float py) {
    std::string title = translated("nav.hudLayout"), hint = translated("hudEditor.hint"), freeHint = translated("hudEditor.hintFree");
    std::string const resetLabel = translated("hudEditor.resetAll"), resetConfirm = translated("confirm.resetLayout");
    std::string done = translated("hudEditor.done");
    // Reset holds both its labels, so arming moves nothing.
    float resetW = armedWidth(context, resetLabel, resetConfirm, 10), doneW = textWidth(context, done) + 10;
    std::string reset = armedLabel(context, resetLabel, resetConfirm, resetArmed, resetW);
    float buttons = resetW + gap + doneW;
    constexpr float rowH = 11, edge = 6;
    // The legend (L-334): the line is the state (dashed shows by situation,
    // the gray hatching is switched off), light blue (info) is the game's own HUD.
    std::string situational = translated("hudEditor.situational"), hidden = translated("hudEditor.switchedOff");
    std::string game = translated("hudEditor.gameHud"), gameSettings = translated("hudEditor.gameHudSettings");
    constexpr float swatchW = 12, swatchH = 7, swatchGap = 4, pairGap = 16, legendTop = 4, legendBottom = 6, linkDrop = 4, footerPad = 1;
    float legend = 2 * (swatchW + swatchGap) + textWidth(context, situational) + pairGap + textWidth(context, hidden);
    float gameSettingsW = textWidth(context, gameSettings) + 8;
    float gameLegend = swatchW + swatchGap + textWidth(context, game);
    float w = std::max({buttons, textWidth(context, title), textWidth(context, hint), textWidth(context, freeHint), legend, gameLegend, gameSettingsW}) + 2 * edge;
    float h = edge + 6 * rowH + legendTop + legendBottom + itemHeight + edge + footerPad;
    Box box = idlePanel(w, h, screenW, screenH);
    panel(context, box.x, box.y, box.w, box.h, opacity::screen);
    frame(context, box.x, box.y, box.w, box.h, palette::white, .14f);
    label(context, box.x, box.y + edge, box.w, title, palette::text, Align::Center);
    label(context, box.x, box.y + edge + rowH, box.w, hint, palette::faint, Align::Center);
    label(context, box.x, box.y + edge + 2 * rowH, box.w, freeHint, palette::faint, Align::Center);
    Box gameSettingsBox;
    {
        float lx = box.x + (box.w - legend) / 2, ly = box.y + edge + 3 * rowH + legendTop;
        float sy = ly + (rowH - swatchH) / 2;
        std::vector<ImageRect> swatch;
        for (auto const& dash : dashedFrame({lx, sy, swatchW, swatchH}, 2, 1))
            swatch.push_back({dash.x, dash.y, dash.horizontal ? dash.length : 1, dash.horizontal ? 1 : dash.length});
        fills(context, swatch, palette::white, .6f);
        lx += swatchW + swatchGap;
        label(context, lx, ly, textWidth(context, situational) + 2, situational, palette::dim, Align::Left);
        lx += textWidth(context, situational) + pairGap;
        std::vector<ImageRect> dots;
        for (auto const& square : hatch({lx, sy, swatchW, swatchH}, 4, 40, 1)) dots.push_back({square.x, square.y, square.w, square.h});
        fills(context, dots, palette::faint, .9f);
        frame(context, lx, sy, swatchW, swatchH, palette::faint, .9f);
        lx += swatchW + swatchGap;
        label(context, lx, ly, textWidth(context, hidden) + 2, hidden, palette::dim, Align::Left);
        lx = box.x + (box.w - gameLegend) / 2;
        ly += rowH;
        frame(context, lx, ly + (rowH - swatchH) / 2, swatchW, swatchH, palette::info, .9f);
        lx += swatchW + swatchGap;
        label(context, lx, ly, textWidth(context, game) + 2, game, palette::dim, Align::Left);
        gameSettingsBox = {box.x + (box.w - gameSettingsW) / 2, ly + rowH + linkDrop, gameSettingsW, rowH};
    }
    if (hovering(gameSettingsBox, px, py)) fill(context, gameSettingsBox.x, gameSettingsBox.y, gameSettingsBox.w, gameSettingsBox.h, palette::white, opacity::hover);
    label(context, gameSettingsBox.x, gameSettingsBox.y + 1, gameSettingsBox.w, gameSettings, palette::accent, Align::Center);
    float y = box.y + edge + 6 * rowH + legendTop + legendBottom + footerPad, x = box.x + (box.w - buttons) / 2;
    Box resetBox{x, y, resetW, itemHeight}, doneBox{x + resetW + gap, y, doneW, itemHeight};
    drawDangerButton(context, resetBox.x, resetBox.y, resetBox.w, resetBox.h, reset, hovering(resetBox, px, py), resetArmed);
    drawButton(context, doneBox.x, doneBox.y, doneBox.w, doneBox.h, done, hovering(doneBox, px, py), ButtonKind::Primary);
    // Only the controls take a press: the panel's passive parts let it reach
    // an element placed behind them.
    controls.push_back({gameSettingsBox, Command::MoreSettings});
    controls.push_back({resetBox, Command::ResetAll});
    controls.push_back({doneBox, Command::Done});
}
void resetElements(Settings& value, std::optional<HudElementId> only) {
    for (auto id : drawOrder)
        if (!only || *only == id) settings::hudElement(value, id) = defaultHudElement(id);
    // The Info HUD's own reset also restores its line order (L-221).
    if (!only || *only == HudElementId::Info) value.information.lineOrder = information::defaultLineOrder();
    settingsFirst = 0;
    unplace();
}
void run(Control const& control) {
    auto value = Runtime::instance().preferences();
    if (control.command == Command::ResetAll) {
        if (!resetArmed) { resetArmed = true; return; }
        resetArmed = false;
        resetElements(value, std::nullopt);
        save(value);
        return;
    }
    resetArmed = false;
    if (control.command == Command::OpenSnap) { show(popover == Popover::Snap ? Popover::None : Popover::Snap); return; }
    if (control.command == Command::OpenSettings) { show(popover == Popover::Settings ? Popover::None : Popover::Settings); return; }
    // The switch on the selected name tag: the element's own switch (L-334).
    if (control.command == Command::Shown) {
        if (auto* field = settings::hudShownField(value, static_cast<HudElementId>(control.arg))) {
            *field = !*field;
            save(value);
        }
        return;
    }
    if (!selected) return;
    auto id = *selected;
    switch (control.command) {
    // Applied at once, like the binding row's Reset.
    case Command::Reset: resetElements(value, id); break;
    case Command::ScaleEdit:
        editingScale = true;
        screen::number().begin(settings::hudElement(value, id).scale);
        return;
    case Command::Snap: {
        auto& element = settings::hudElement(value, id);
        element = snapTo(element, static_cast<Anchor>(control.arg));
        unplace();
        break;
    }
    case Command::ScaleDown: case Command::ScaleUp:
        if (auto option = lookOption(id, "scale"))
            for (int i = 0, times = screen::heldShift() ? 10 : 1; i < times; ++i) option->adjust(value, control.command == Command::ScaleUp ? 1 : -1);
        break;
    case Command::Flip:
        if (auto option = settings::find(control.id)) option->adjust(value, 1);
        break;
    case Command::Step: {
        if (!control.arg) return;
        auto option = settings::find(control.id);
        if (!option) return;
        // As in the settings table: Shift steps a number ten, a choice ignores it.
        for (int i = 0, times = option->numeric && screen::heldShift() ? 10 : 1; i < times; ++i) option->adjust(value, control.arg);
        break;
    }
    case Command::LineUp: case Command::LineDown: {
        auto order = information::moveLineOrder(value.information.lineOrder, control.id,
                                                 control.command == Command::LineUp ? -1 : 1);
        if (order == value.information.lineOrder) return;
        value.information.lineOrder = std::move(order);
        break;
    }
    default: return;
    }
    save(value);
}
}
void reset() {
    selected.reset();
    drag.reset();
    resize.reset();
    handles.clear();
    editingScale = false;
    scaleField.reset();
    spot.reset();
    show(Popover::None);
    resetArmed = false;
    lastBoxes = {};
    controls.clear();
    toolbarBox.reset();
    popoverBox.reset();
    settingsShown.reset();
    if (scroll_drag::holding(&settingsFirst)) scroll_drag::release();
}
void select(std::optional<HudElementId> id) {
    // Drawing is what refreshes these boxes: a stale one would keep eating
    // presses until the next frame.
    if (selected != id) {
        spot.reset();
        show(Popover::None);
        toolbarBox.reset();
        popoverBox.reset();
        settingsShown.reset();
        resetArmed = false;
        editingScale = false;
    }
    selected = id;
}
std::optional<HudElementId> selection() { return selected; }
#ifdef LAMIUM_HUD_EDITOR_TRACE
// While a drag runs: one line a second with the editor's frames, how many saw
// the pointer move, time in render and between renders, and how far the
// game's pointer trails the OS cursor (in GUI units).
struct DragTrace {
    using Clock = std::chrono::steady_clock;
    Clock::time_point windowStart{}, lastCall{};
    int calls = 0, moved = 0;
    double renderSum = 0, renderMax = 0, gapSum = 0, gapMax = 0, lagSum = 0, lagMax = 0;
    int lagCount = 0;
    float lastX = -1, lastY = -1;
    // Inside render: the settings copy, the two drawHud passes, drawHud's parts.
    double prefs = 0, pass1 = 0, pass2 = 0;
    // renderFrame by stretch: setup, shade/anchors/hotbar, pass 1 + flush,
    // pass 2 + flush, tags, handles, flush/toolbar/panel.
    std::array<double, 7> stretch{};
    // The tags stretch by kind: switched off (veil, hatch, frame), dashed
    // frame, plain frame, tags drawn; with the rectangles each drew.
    std::array<double, 4> kindMs{};
    std::array<long, 4> kindRects{};
    int offElements = 0;
    Clock::time_point markAt{};
    void mark(int i) {
        auto now = Clock::now();
        stretch[static_cast<size_t>(i)] += std::chrono::duration<double, std::milli>(now - markAt).count();
        markAt = now;
    }
    std::array<double, information::hudTraceSections> sections{};
    void reset() { *this = DragTrace{}; }
    void frame(bool dragging, float px, float py, float w, float h, double renderMs) {
        auto now = Clock::now();
        if (!dragging) { if (calls) flush(now); reset(); information::takeHudTrace(); return; }
        if (!calls) windowStart = now;
        else {
            double gap = std::chrono::duration<double, std::milli>(now - lastCall).count();
            gapSum += gap; gapMax = std::max(gapMax, gap);
        }
        lastCall = now;
        ++calls;
        if (px != lastX || py != lastY) ++moved;
        lastX = px; lastY = py;
        renderSum += renderMs; renderMax = std::max(renderMax, renderMs);
        auto parts = information::takeHudTrace();
        for (size_t i = 0; i < parts.size(); ++i) sections[i] += parts[i];
        if (HWND window = GetForegroundWindow()) {
            POINT cursor;
            RECT client;
            if (GetCursorPos(&cursor) && ScreenToClient(window, &cursor) && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0) {
                double ox = cursor.x * double(w) / client.right, oy = cursor.y * double(h) / client.bottom;
                double lag = std::hypot(ox - px, oy - py);
                lagSum += lag; lagMax = std::max(lagMax, lag); ++lagCount;
            }
        }
        if (now - windowStart >= std::chrono::seconds(1)) { flush(now); reset(); }
    }
    void flush(Clock::time_point now) {
        double seconds = std::chrono::duration<double>(now - windowStart).count();
        Runtime::instance().self().getLogger().info(std::format(
            "HUD editor drag: {} frames in {:.2f} s, pointer moved in {}; render avg {:.2f} max {:.2f} ms; between renders avg {:.2f} max {:.2f} ms; "
            "game pointer behind OS cursor avg {:.2f} max {:.2f} units",
            calls, seconds, moved, renderSum / calls, renderMax, calls > 1 ? gapSum / (calls - 1) : 0., gapMax,
            lagCount ? lagSum / lagCount : 0., lagMax));
        Runtime::instance().self().getLogger().info(std::format(
            "HUD editor drag, avg ms: settings copy {:.2f}, drawHud pass 1 {:.2f}, pass 2 {:.2f}; parts: game {:.2f} minimap {:.2f} status {:.2f} "
            "target {:.2f} durability/effects {:.2f} inventory {:.2f} schematic {:.2f} zoom/toast {:.2f} info/list {:.2f}",
            prefs / calls, pass1 / calls, pass2 / calls, sections[0] / calls, sections[1] / calls, sections[2] / calls, sections[3] / calls,
            sections[4] / calls, sections[5] / calls, sections[6] / calls, sections[7] / calls, sections[8] / calls));
        Runtime::instance().self().getLogger().info(std::format(
            "HUD editor drag, avg ms by stretch: setup {:.2f}, shade/anchors/hotbar {:.2f}, pass 1+flush {:.2f}, pass 2+flush {:.2f}, "
            "tags {:.2f}, handles {:.2f}, flush/toolbar {:.2f}",
            stretch[0] / calls, stretch[1] / calls, stretch[2] / calls, stretch[3] / calls, stretch[4] / calls, stretch[5] / calls,
            stretch[6] / calls));
        Runtime::instance().self().getLogger().info(std::format(
            "HUD editor drag, tags stretch avg per frame: off {:.2f} ms {} rects ({} elements), dashed {:.2f} ms {} rects, "
            "plain frame {:.2f} ms {} rects, tags {:.2f} ms {} rects",
            kindMs[0] / calls, kindRects[0] / calls, offElements / calls, kindMs[1] / calls, kindRects[1] / calls,
            kindMs[2] / calls, kindRects[2] / calls, kindMs[3] / calls, kindRects[3] / calls));
    }
};
DragTrace dragTrace;
struct TraceTimer {
    double& into;
    DragTrace::Clock::time_point start = DragTrace::Clock::now();
    ~TraceTimer() { into += std::chrono::duration<double, std::milli>(DragTrace::Clock::now() - start).count(); }
};
#define HUD_EDITOR_TIME(field) TraceTimer traceTimer##field{dragTrace.field}
#define HUD_EDITOR_MARK_START() (dragTrace.markAt = DragTrace::Clock::now())
#define HUD_EDITOR_MARK(i) dragTrace.mark(i)
struct KindTimer {
    int kind; long rects;
    DragTrace::Clock::time_point start = DragTrace::Clock::now();
    ~KindTimer() {
        dragTrace.kindMs[static_cast<size_t>(kind)] += std::chrono::duration<double, std::milli>(DragTrace::Clock::now() - start).count();
        dragTrace.kindRects[static_cast<size_t>(kind)] += rects;
    }
};
#define HUD_EDITOR_KIND(k, n) KindTimer kindTimer{k, static_cast<long>(n)}
#define HUD_EDITOR_OFF() (++dragTrace.offElements)
#else
#define HUD_EDITOR_KIND(k, n)
#define HUD_EDITOR_OFF()
#define HUD_EDITOR_TIME(field)
#define HUD_EDITOR_MARK_START()
#define HUD_EDITOR_MARK(i)
#endif
void renderFrame(MinecraftUIRenderContext& context, float width, float height, float pointerX, float pointerY);
void render(MinecraftUIRenderContext& context, float width, float height, float pointerX, float pointerY) {
#ifdef LAMIUM_HUD_EDITOR_TRACE
    auto start = DragTrace::Clock::now();
    renderFrame(context, width, height, pointerX, pointerY);
    dragTrace.frame(drag && drag->moved, pointerX, pointerY, width, height,
                    std::chrono::duration<double, std::milli>(DragTrace::Clock::now() - start).count());
#else
    renderFrame(context, width, height, pointerX, pointerY);
#endif
}
void renderFrame(MinecraftUIRenderContext& context, float width, float height, float pointerX, float pointerY) {
    HUD_EDITOR_MARK_START();
    screenW = width;
    screenH = height;
    controls.clear();
    auto const value = [] { HUD_EDITOR_TIME(prefs); return Runtime::instance().preferences(); }();
    information::HudPreview preview{value.hud};
    // Game parts left Standard are not here at all (L-334).
    if (selected && !settings::hudInEditor(value, *selected)) select(std::nullopt);
    for (auto id : drawOrder)
        if (!settings::hudInEditor(value, id)) preview.hidden[static_cast<size_t>(id)] = true;
    scaleField.reset();
    bool const overUi = popoverBox && popoverBox->contains(pointerX, pointerY);
    toolbarBox.reset();
    popoverBox.reset();
    settingsShown.reset();
    if (resize) {
        // From the box drawn at the scale being tried, so a box that does not grow in proportion still follows.
        if (auto const& box = lastBoxes[static_cast<size_t>(resize->id)])
            resize->scale = followScale(resize->scale, resize->anchor, *box, resize->handle, {pointerX, pointerY});
        else resize->scale = dragScale(resize->start, resize->anchor, resize->handle, {pointerX, pointerY});
        layoutElement(preview.layout, resize->id).scale = resize->scale;
    }
    if (drag) {
        drag->free = drag->free || screen::heldAlt();
        auto next = dragBox(pointerX, pointerY, drag->grabX, drag->grabY, drag->w, drag->h, width, height, drag->free);
        if (dragMoved(pointerX, pointerY, drag->startX + drag->grabX, drag->startY + drag->grabY,
                      next.box, drag->startX, drag->startY)) drag->moved = true;
        if (drag->moved) {
            drag->drop = next;
            auto& element = layoutElement(preview.layout, drag->id);
            element = placeAt(element, next.box.x, next.box.y, next.box.w, next.box.h, width, height);
        }
    }
    HUD_EDITOR_MARK(0);
    fill(context, 0, 0, width, height, palette::shade, .25f);
    std::optional<HudElementId> focus = drag ? std::optional(drag->id) : resize ? std::optional(resize->id) : selected;
    // Elements that appear only by situation are drawn faint (half) with a
    // dashed frame and their name; switched-off ones (L-334) are a gray hatched
    // box with their name and no contents, faint contents only while
    // selected. Both are drawn in full while pointed at or selected.
    auto hovered = drag || resize || overUi ? std::nullopt : topmost(lastBoxes, pointerX, pointerY);
    // The selected element keeps the pointer even under another one, as it
    // keeps a press: what lies below shows no name over it.
    if (hovered && focus)
        if (auto const& box = lastBoxes[static_cast<size_t>(*focus)]; box && box->contains(pointerX, pointerY)) hovered = focus;
    std::array<bool, std::tuple_size_v<Boxes>> off{};
    for (auto id : drawOrder) {
        auto shown = settings::hudShown(value, id);
        off[static_cast<size_t>(id)] = shown && !*shown;
    }
    auto isOff = [&](HudElementId id) { return off[static_cast<size_t>(id)]; };
    auto framed = [&](HudElementId id) { return hudConditional(id) && !isOff(id) && focus != id && hovered != id; };
    constexpr float situationalOpacity = .5f, offOpacity = .3f;
    for (auto id : drawOrder) {
        auto& opacity = preview.opacity[static_cast<size_t>(id)];
        if (isOff(id)) opacity = focus == id ? offOpacity : 0.f;
        else if (framed(id)) opacity = situationalOpacity;
    }
    std::optional<Anchor> active;
    if (focus) active = layoutElement(preview.layout, *focus).anchor;
    for (int i = 0; i < 9; ++i) {
        auto anchor = static_cast<Anchor>(i);
        auto point = anchorPoint(anchor, width, height);
        float x = std::clamp(point.x - 2, 1.f, width - 6), y = std::clamp(point.y - 2, 1.f, height - 6);
        if (active && *active == anchor) fill(context, x, y, 5, 5, palette::accent);
        else frame(context, x, y, 5, 5, palette::white, .35f);
    }
    // The game's hotbar where it sits in play, to place elements beside it;
    // only a picture, not an element of the layout.
    auto hotbar = information::editorHotbar(width, height);
    float unit = hotbar.h / 22;
    images(context, "textures/ui/hotbar_start_cap", {{hotbar.x, hotbar.y, unit, hotbar.h}}, .6f);
    std::vector<ImageRect> cells;
    for (int i = 0; i < 9; ++i) cells.push_back({hotbar.x + (1 + 20 * i) * unit, hotbar.y, 20 * unit, hotbar.h});
    images(context, "textures/ui/hotbar_0", cells, .6f);
    images(context, "textures/ui/hotbar_end_cap", {{hotbar.x + 181 * unit, hotbar.y, unit, hotbar.h}}, .6f);
    // The focused element is drawn in a second pass, on top of the others,
    // so it can be read where it overlaps them.
    std::optional<Box> behind;
    if (focus) {
        if (auto const& box = lastBoxes[static_cast<size_t>(*focus)])
            for (auto id : drawOrder)
                if (auto const& other = lastBoxes[static_cast<size_t>(id)]; other && id != *focus && !framed(id) && !isOff(id) && box->overlaps(*other))
                    behind = *box;
        preview.hidden[static_cast<size_t>(*focus)] = true;
    }
    HUD_EDITOR_MARK(1);
    auto boxes = [&] { HUD_EDITOR_TIME(pass1); return information::drawHud(context, width, height, value.information, &preview); }();
    // The elements' text first: what follows goes over it.
    context.flushText(0, std::nullopt);
    HUD_EDITOR_MARK(2);
    if (focus) {
        // Only where it lies on another element: a darker ground sets it apart.
        if (behind) fill(context, behind->x, behind->y, behind->w, behind->h, palette::shade, .45f);
        preview.hidden.fill(true);
        preview.hidden[static_cast<size_t>(*focus)] = !settings::hudInEditor(value, *focus);
        auto front = [&] { HUD_EDITOR_TIME(pass2); return information::drawHud(context, width, height, value.information, &preview); }();
        boxes[static_cast<size_t>(*focus)] = front[static_cast<size_t>(*focus)];
        context.flushText(0, std::nullopt);
    }
    HUD_EDITOR_MARK(3);
    lastBoxes = boxes;
    if (drag && drag->drop) {
        if (drag->drop->lineX) fill(context, *drag->drop->lineX - .5f, 0, 1, height, palette::warning, .8f);
        if (drag->drop->lineY) fill(context, 0, *drag->drop->lineY - .5f, width, 1, palette::warning, .8f);
    }
    // The focused element's tag takes its place first, then the pointed-at
    // one's; the others keep clear of them, of each other and of the
    // elements drawn in full. A tag hangs from the element's anchored side.
    // The focused tag carries the show/hide switch (the settings screen's)
    // joined on the side away from the anchor, so the name never moves.
    struct Tag { Box box; std::string name; bool focus, off; };
    std::vector<Tag> tags;
    std::vector<Box> taken;
    std::optional<Box> focusTag;
    std::optional<std::pair<Box, bool>> focusSwitch;
    auto rightSide = [&](HudElementId id) { return anchorFactors(layoutElement(preview.layout, id).anchor).x == 1; };
    if (focus)
        if (auto const& box = lastBoxes[static_cast<size_t>(*focus)]) {
            auto name = translated(elementName(*focus));
            if (resize) name += std::format(" {}%", static_cast<int>(resize->scale));
            // The tag is placed with the switch's room, so both keep clear of
            // others; the name keeps the end at the element's corner and the
            // switch takes the end toward the element's middle.
            auto shown = settings::hudShown(value, *focus);
            constexpr float switchRoom = switchWidth + 4;
            float nameW = textWidth(context, name) + 6;
            auto whole = nameTag(*box, nameW + (shown ? switchRoom : 0), width, height, {}, rightSide(*focus));
            auto parts = splitTag(whole, *box, nameW);
            focusTag = parts.name;
            tags.push_back({*focusTag, std::move(name), true, isOff(*focus)});
            if (shown) focusSwitch = std::pair{parts.toggle, *shown};
        }
    if (focusTag) taken.push_back(*focusTag);
    if (focusSwitch) taken.push_back(focusSwitch->first);
    // No other name lies on the selected element.
    if (focus)
        if (auto const& box = lastBoxes[static_cast<size_t>(*focus)]) taken.push_back(*box);
    if (hovered && hovered != focus && !drag && !resize)
        if (auto const& box = lastBoxes[static_cast<size_t>(*hovered)]) {
            auto name = translated(elementName(*hovered));
            auto place = nameTag(*box, textWidth(context, name) + 6, width, height, taken, rightSide(*hovered));
            taken.push_back(place);
            tags.push_back({place, std::move(name), false, isOff(*hovered)});
        }
    for (auto id : drawOrder)
        if (auto const& box = lastBoxes[static_cast<size_t>(id)]; box && !isOff(id)) taken.push_back(*box);
    auto watched = [&](Box const& tag) {
        for (auto id : {focus, hovered})
            if (id)
                if (auto const& box = lastBoxes[static_cast<size_t>(*id)]; box && tag.overlaps(*box)) return true;
        return false;
    };
    auto addTag = [&](Box const& element, HudElementId id) {
        auto name = translated(elementName(id));
        auto box = nameTag(element, textWidth(context, name) + 6, width, height, taken, rightSide(id));
        if (watched(box)) return;
        taken.push_back(box);
        tags.push_back({box, std::move(name), false, isOff(id)});
    };
    for (auto id : drawOrder) {
        auto const& box = lastBoxes[static_cast<size_t>(id)];
        if (!box) continue;
        bool isFocus = focus && *focus == id, isHovered = hovered && *hovered == id;
        float opacity = isFocus ? .9f : isHovered ? .6f : framed(id) ? .35f : .2f;
        Box outer{box->x - 1, box->y - 1, box->w + 2, box->h + 2};
        if (isOff(id)) {
            // Switched off: a dark veil like a disabled settings row, gray
            // hatching, and a quieter frame than a shown element's.
            std::vector<ImageRect> lines;
            for (auto const& square : hatch(*box)) lines.push_back({square.x, square.y, square.w, square.h});
            HUD_EDITOR_KIND(0, lines.size() + 5);
            HUD_EDITOR_OFF();
            fill(context, box->x, box->y, box->w, box->h, palette::shade, .35f);
            fills(context, lines, palette::faint, .6f);
            // The hatching is the state, the frame's color who draws it.
            frame(context, outer.x, outer.y, outer.w, outer.h,
                  isFocus ? palette::accent : hudGameDrawn(id) ? palette::info : palette::white, isFocus ? .9f : isHovered ? .6f : .35f);
            if (!isFocus && !isHovered) addTag(*box, id);
            continue;
        }
        // The game's own elements stand apart from Lamium's by their frame color.
        if (!framed(id)) {
            HUD_EDITOR_KIND(2, 4);
            frame(context, outer.x, outer.y, outer.w, outer.h,
                  isFocus ? palette::accent : hudGameDrawn(id) ? palette::info : palette::white, hudGameDrawn(id) && !isFocus ? opacity + .25f : opacity);
            continue;
        }
        // One batch per frame: a flush per dash made the editor crawl.
        std::vector<ImageRect> dashRects;
        for (auto const& dash : dashedFrame(outer))
            dashRects.push_back({dash.x, dash.y, dash.horizontal ? dash.length : 1, dash.horizontal ? 1 : dash.length});
        HUD_EDITOR_KIND(1, dashRects.size());
        fills(context, dashRects, hudGameDrawn(id) ? palette::info : palette::white, hudGameDrawn(id) ? opacity + .4f : opacity + .15f);
        // Its faint contents say what it is: named only when pointed at or
        // selected, as a shown element is. Only a hidden one keeps its name.
    }
    if (focus && active) {
        if (auto const& box = lastBoxes[static_cast<size_t>(*focus)]) {
            std::vector<ImageRect> dots;
            for (auto const& dot : dashes(anchorPoint(*active, width, height), elementPoint(*active, *box)))
                dots.push_back({dot.x - .5f, dot.y - .5f, 1, 1});
            fills(context, dots, palette::accent);
        }
    }
    // After every frame, so a tag is never crossed by another frame's dashes:
    // the same tag for every named element, in the accent color when focused
    // and a darker gray when switched off.
    {
        HUD_EDITOR_KIND(3, tags.size());
        for (auto const& tag : tags) {
            fill(context, tag.box.x, tag.box.y, tag.box.w, tag.box.h,
                 tag.focus ? palette::accent : tag.off ? palette::faint : palette::dim, tag.focus || tag.off ? 1.f : .75f);
            labelScaled(context, tag.box.x + 3, tag.box.y + boxTextInset(), tag.box.w - 4, tag.name, 1.f, palette::panel, Align::Left, false);
        }
    }
    if (focusSwitch && focus) {
        auto const& [box, shown] = *focusSwitch;
        fill(context, box.x, box.y, box.w, box.h, palette::accent);
        toggleSwitch(context, box.x + 2, box.y + (box.h - switchHeight) / 2, shown);
        controls.push_back({box, Command::Shown, static_cast<int>(*focus)});
    }
    HUD_EDITOR_MARK(4);
    // Scale handles on the corners away from the anchor; the chat is placed only.
    handles.clear();
    if (selected && active && !(drag && drag->moved))
        if (auto const& box = lastBoxes[static_cast<size_t>(*selected)]) {
            handles = scaleHandles(*active, *box, width, height);
            for (auto const& handle : handles) {
                fill(context, handle.box.x, handle.box.y, handle.box.w, handle.box.h, palette::white);
                frame(context, handle.box.x, handle.box.y, handle.box.w, handle.box.h, palette::panel);
            }
        }
    HUD_EDITOR_MARK(5);
    context.flushText(0, std::nullopt);
    if (selected && !resize && !(drag && drag->moved)) {
        if (auto const& box = lastBoxes[static_cast<size_t>(*selected)]) {
            // Clear of the name tag and its switch, above or below the element.
            Box clear = *box;
            auto join = [&](Box const& other) {
                float top = std::min(clear.y, other.y), bottom = std::max(clear.y + clear.h, other.y + other.h);
                clear.y = top;
                clear.h = bottom - top;
            };
            if (focusTag) join(*focusTag);
            if (focusSwitch) join(focusSwitch->first);
            std::vector<Box> keepClear{*box};
            if (focusTag) keepClear.push_back(*focusTag);
            if (focusSwitch) keepClear.push_back(focusSwitch->first);
            drawToolbar(context, value, clear, keepClear, pointerX, pointerY);
        }
    } else if (!selected && !drag) drawIdlePanel(context, pointerX, pointerY);
    context.flushText(0, std::nullopt);
    HUD_EDITOR_MARK(6);
}
Result press(float x, float y) {
    // Controls drawn last sit on top, so test them in reverse.
    for (auto it = controls.rbegin(); it != controls.rend(); ++it) {
        if (!it->box.contains(x, y)) continue;
        if (it->command == Command::ScaleEdit && editingScale) return Result::Stay;
        screen::finishEditing();
        if (it->command == Command::Done) return Result::Exit;
        if (it->command == Command::MoreSettings) return Result::Settings;
        run(*it);
        return Result::Stay;
    }
    screen::finishEditing();
    resetArmed = false;
    if (settingsShown && onSettingsTrack(*settingsShown, x, y)) {
        auto const& t = *settingsShown->track;
        scroll_drag::hold(rowScrollBar(t.x + 1, t.top, t.track, settingsShown->count, settingsShown->visible, settingsFirst, 6), y,
                          scroll_drag::firstRow(settingsFirst), &settingsFirst);
        return Result::Stay;
    }
    if (popoverBox && popoverBox->contains(x, y)) return Result::Stay;
    show(Popover::None);
    if (selected)
        if (auto const& box = lastBoxes[static_cast<size_t>(*selected)])
            for (auto const& handle : handles) {
                if (!grabs(handle, x, y)) continue;
                auto const& element = settings::hudElement(Runtime::instance().preferences(), *selected);
                resize = Resize{*selected, elementPoint(element.anchor, *box), handle.corner, element.scale, element.scale};
                return Result::Stay;
            }
    // The selected element keeps the press even under another one, so it can
    // be dragged; a click without a move then goes to the element below.
    auto under = stackAt(lastBoxes, x, y);
    bool held = selected && std::find(under.begin(), under.end(), *selected) != under.end();
    auto id = held ? selected : under.empty() ? std::nullopt : std::optional(under.front());
    select(id);
    if (id) {
        auto const& box = *lastBoxes[static_cast<size_t>(*id)];
        drag = Drag{*id, x - box.x, y - box.y, box.w, box.h, box.x, box.y, std::move(under), held};
    }
    return Result::Stay;
}
void pressRight(float x, float y) {
    if (drag || resize || scroll_drag::holding(&settingsFirst)) return;
    // A press that does nothing leaves a scale being typed, and an armed button, as they are.
    auto taken = [] { screen::finishEditing(); resetArmed = false; };
    // On a stepper a right press steps down like `-`; buttons and switches take only a left one (DESIGN "Controls").
    for (auto it = controls.rbegin(); it != controls.rend(); ++it) {
        if (!it->box.contains(x, y)) continue;
        bool const scale = it->command == Command::ScaleDown || it->command == Command::ScaleUp || it->command == Command::ScaleEdit;
        if (!scale && it->command != Command::Step) return;
        taken();
        run({it->box, scale ? Command::ScaleDown : Command::Step, -1, it->id});
        return;
    }
    for (auto const& box : {toolbarBox, popoverBox}) if (box && box->contains(x, y)) return;
    // The shortcut to an element's settings: the popover its toolbar opens, on this screen. As with a
    // left press, the selected element keeps it even under another one.
    auto const under = stackAt(lastBoxes, x, y);
    if (under.empty()) return;
    taken();
    bool const held = selected && std::find(under.begin(), under.end(), *selected) != under.end();
    select(held ? *selected : under.front());
    if (popover != Popover::Settings) show(Popover::Settings);
}
void release() {
    if (scroll_drag::holding(&settingsFirst)) scroll_drag::release();
    if (auto finished = std::exchange(resize, std::nullopt)) {
        auto value = Runtime::instance().preferences();
        auto& element = settings::hudElement(value, finished->id);
        if (element.scale == finished->scale) return;
        element.scale = finished->scale;
        save(value);
        unplace();
        return;
    }
    if (!drag) return;
    auto finished = *drag;
    drag.reset();
    if (!finished.moved) {
        if (finished.cycle && finished.under.size() > 1) select(nextBelow(finished.under, finished.id));
        return;
    }
    if (!finished.drop || !(screenW > 0) || !(screenH > 0)) return;
    moveTo(finished.id, finished.drop->box.x, finished.drop->box.y, finished.drop->box);
}
void wheel(int step, float x, float y) {
    if (settingsShown && settingsShown->box.contains(x, y)) settingsFirst = std::max(0, settingsFirst + step);
}
bool editingNumber() { return editingScale && selected.has_value(); }
void applyNumber() {
    if (!editingNumber()) return;
    auto parsed = screen::number().parsed(hudScaleMin, hudScaleMax);
    if (!parsed) return;
    auto value = Runtime::instance().preferences();
    auto& element = settings::hudElement(value, *selected);
    float scale = std::round(*parsed);
    if (element.scale == scale) return;
    element.scale = scale;
    save(value);
}
void endEditing() { editingScale = false; }
void editKey(int key) {
    switch (key) {
    case 0x08: if (screen::number().backspace()) screen::numberTyped(); break;
    case 0x41: if (screen::heldCtrl()) screen::number().selectAll(); break;
    }
}
std::optional<Point> caret() { return editingNumber() ? scaleField : std::nullopt; }
Result key(int key, bool shift) {
    if (editingScale) {
        if (key == 0x1b) screen::cancelEditing();
        else if (key == 0x0d || key == 0x09) screen::finishEditing();
        return Result::Stay;
    }
    float amount = shift ? 10.f : 1.f;
    float dx = 0, dy = 0;
    switch (key) {
    case 0x1b:
        if (resize) { resize.reset(); return Result::Stay; }
        if (drag) { drag.reset(); return Result::Stay; }
        if (resetArmed) { resetArmed = false; return Result::Stay; }
        if (popover != Popover::None) { show(Popover::None); return Result::Stay; }
        if (selected) { select(std::nullopt); return Result::Stay; }
        return Result::Exit;
    case 0x25: dx = -amount; break;
    case 0x27: dx = amount; break;
    case 0x26: dy = -amount; break;
    case 0x28: dy = amount; break;
    default: return Result::Stay;
    }
    if (!selected) return Result::Stay;
    auto const& box = lastBoxes[static_cast<size_t>(*selected)];
    if (!box) return Result::Stay;
    // With Alt the arrows go past the edge as a drag does (L-384).
    bool const free = screen::heldAlt();
    float x = free ? keepOnScreen(box->x + dx, box->w, screenW) : std::clamp(box->x + dx, 0.f, std::max(0.f, screenW - box->w));
    float y = free ? keepOnScreen(box->y + dy, box->h, screenH) : std::clamp(box->y + dy, 0.f, std::max(0.f, screenH - box->h));
    moveTo(*selected, x, y, *box);
    return Result::Stay;
}
}
