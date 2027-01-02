#include "ui/HudSettings.h"
#include "features/information/InfoLines.h"
#include "settings/Options.h"
#include "ui/SettingsRows.h"
#include <algorithm>
#include <array>
void check(bool, char const*);
void hudSettingsTests() {
    using namespace lamium::ui;
    using namespace lamium::ui::hud_editor;
    auto order = lamium::information::defaultLineOrder();
    auto has = [](std::vector<SettingsEntry> const& entries, std::string_view option) {
        return std::any_of(entries.begin(), entries.end(), [&](auto const& entry) { return entry.option == option; });
    };
    // One list per element (L-523): how it looks, then what it shows, each under its heading.
    auto info = settingsOf(HudElementId::Info, order);
    auto heading = [](SettingsEntry const& entry, std::string_view key) { return entry.kind == EntryKind::Heading && entry.option == key; };
    check(heading(info.front(), "hudEditor.look") && info[1].option == "information.biomeDisplay" && info[2].option == "information.realTimeDisplay"
              && info[3].option == "hud.info.background" && info[4].option == "hud.info.shadow" && heading(info[5], "hudEditor.contents"),
          "the Info HUD's own looks come first, then the background and the shadow every element has");
    check(info.size() == 6 + order.size() && info[6].line == order.front() && info[6].option == "information." + order.front(),
          "then every line in the saved order, each its settings option");
    for (auto id : {HudElementId::Target, HudElementId::Durability, HudElementId::Inventory, HudElementId::UsedSlots, HudElementId::Minimap})
        for (auto const& entry : settingsOf(id, order)) check(entry.line.empty(), "only Info lines carry a line to reorder");
    auto minimap = settingsOf(HudElementId::Minimap, order);
    check(minimap.size() == 1 + 6 + 1 + 5 && minimap[1].option == "map.zoom" && minimap[1].kind == EntryKind::Stepper
              && minimap[2].option == "map.rotate" && minimap[2].kind == EntryKind::Switch && minimap[3].option == "map.round"
              && minimap[6].option == "hud.minimap.standardText" && minimap[8].option == "map.compass" && minimap.back().option == "map.biome",
          "the minimap: width shown, turning, round, the shared looks, then the map text in its drawn order (#80)");
    check(!has(minimap, "map.caveView") && !has(minimap, "map.netherView"), "what the minimap draws underground stays in the settings table");
    auto target = settingsOf(HudElementId::Target, order);
    check(has(target, "information.targetHealth") && has(target, "information.targetArmor") && has(target, "information.targetGrowth")
              && has(target, "information.targetIcon") && !has(target, "information.targetDistance") && !has(target, "information.targetLiquids"),
          "the target card's meters are here, how far and what it targets is not");
    auto effects = settingsOf(HudElementId::StatusEffects, order);
    check(effects.size() == 1 + 5 && effects[1].option == "information.effectsNames" && effects[2].option == "information.effectsWarning"
              && !has(effects, "information.effectsHideVanilla"),
          "status effects: the content, the warning and the shared looks; hiding the game's own display stays in the table");
    auto durability = settingsOf(HudElementId::Durability, order);
    check(durability[1].option == "information.durabilityLook" && durability[6].option == "information.durabilityMainHand"
              && durability[7].option == "information.durabilityOffhand" && durability.back().option == "information.durabilityAmmo",
          "Durability: its look, the shared looks, then main hand, offhand, armor, elytra, ammo");
    auto status = settingsOf(HudElementId::Status, order);
    check(status.size() == 3 && !has(status, "hud.status.standardText"), "a text-only element has no text size choice, and no list of contents");
    auto inventory = settingsOf(HudElementId::Inventory, order);
    check(heading(inventory[inventory.size() - 2], "hudEditor.contents") && inventory.back().option == "information.inventoryHotbar"
              && settingsOf(HudElementId::UsedSlots, order).back().option == "information.usedSlotsHotbar",
          "Inventory and Used slots: the hotbar switch each keeps");
    check(has(settingsOf(HudElementId::OffhandSlot, order), "information.offhandSlotEmpty"), "Offhand slot: its empty frame (L-522)");
    check(contentsOf(HudElementId::PlayerList).size() == 6 && contentsOf(HudElementId::Schematic).size() == 2,
          "the player list and the schematic HUD list their own switches (L-487)");
    for (auto id : {HudElementId::Chat, HudElementId::PaperDoll, HudElementId::Scoreboard, HudElementId::BossBars, HudElementId::Container})
        check(settingsOf(id, order).empty(), "an element with neither looks nor contents lists the link to its settings alone");
    // Every row is an option of the settings table and writes its field: no new saved keys.
    for (int i = 0; i < static_cast<int>(hudElementCount); ++i)
        for (auto const& entry : settingsOf(static_cast<HudElementId>(i), order)) {
            if (entry.kind == EntryKind::Heading) continue;
            auto option = lamium::settings::find(entry.option);
            check(option != nullptr, "a popover row is an option of the settings table");
            if (!option) continue;
            lamium::Settings value;
            auto const before = option->read(value);
            check(std::holds_alternative<bool>(before) == (entry.kind == EntryKind::Switch), "an on/off setting is a switch, any other a stepper");
            option->adjust(value, 1);
            if (option->read(value) == before) option->adjust(value, -1); // a number at its end
            check(option->read(value) != before, "the row changes the settings row's own field");
            if (entry.kind != EntryKind::Stepper) continue;
            auto const values = stepperValues(*option);
            check(values.size() >= 2 && values.size() < 16 && std::find(values.begin(), values.end(), before) != values.end() == !option->numeric,
                  "a choice's stepper is sized by every choice, a number's by its widest");
        }
    auto const* zoom = lamium::settings::find("map.zoom");
    if (zoom && zoom->numeric) {
        lamium::Settings value;
        for (int i = 0; i < 40; ++i) zoom->adjust(value, 1);
        check(lamium::settings::stepFraction(zoom->numeric->steps(), std::get<float>(zoom->read(value))) == 1, "+ widens the minimap's view to its end");
        for (int i = 0; i < 40; ++i) zoom->adjust(value, -1);
        check(lamium::settings::stepFraction(zoom->numeric->steps(), std::get<float>(zoom->read(value))) == 0, "- narrows it to its other end");
    } else check(false, "the minimap's width is a number");
    // A row that hangs from another in the table is named with it in the popover.
    check(rowUnder("information.biomeDisplay") && lamium::settings::find(rowUnder("information.biomeDisplay")->under)
              && rowUnder("information.realTimeDisplay") && lamium::settings::find(rowUnder("information.realTimeDisplay")->under),
          "the Info HUD's two looks have a row to be named after");

    // Where it opens. Below the toolbar when every row fits there.
    constexpr float W = 640, H = 360, bar = 15;
    Box const atTop{100, 60, 171, bar};
    auto place = settingsPlace(atTop, {{100, 4, 120, 50}}, 8, settingsWidthMin, W, H);
    check(place.x == 100 && place.y == 77 && place.w == settingsWidthMin && place.h == 8 * 12 + 2 + 13, "the popover opens under its toolbar, sized to its rows");
    // The minimap's corner on a small screen: the left side of the toolbar shows every row, below does not.
    Box const element{333, 4, 90, 90}, small{254, 112, 171, bar};
    place = settingsPlace(small, {element}, 13, settingsWidthMin, 427, 240);
    check(place.x + place.w == small.x - 2 && place.h == settingsHeight(13, 13) && place.y >= 2 && place.y + place.h <= 238 && !place.overlaps(element),
          "with too little room below, it opens beside the toolbar");
    // An element at the bottom left, its toolbar above it: never down over the element.
    Box const low{4, 200, 70, 36}, above{4, 180, 171, bar};
    place = settingsPlace(above, {low}, 11, settingsWidthMin, 427, 240);
    check(!place.overlaps(low) && !place.overlaps(above) && place.h == settingsHeight(11, 11), "above an element at the bottom, it does not cover it");
    // A narrow screen, no room at either side: the larger of below and above, in whole rows.
    place = settingsPlace({60, 100, 171, bar}, {{60, 40, 100, 55}}, 30, settingsWidthMax, 320, 240);
    check(place.x == 60 && place.y == 117 && place.h == settingsHeight(8, 30) && place.y + place.h <= 238, "a narrow screen: whole rows below, the rest scrolls");
    place = settingsPlace({60, 100, 171, bar}, {{0, 0, 320, 240}}, 4, settingsWidthMin, 320, 240);
    check(place.y == 117 && place.h == settingsHeight(4, 4), "an element as large as the screen cannot be kept clear of: under the toolbar then");
    // The Inventory HUD's default place on a small screen: what is left under the toolbar is clear of it but
    // holds not even the link. Over the element then, whole and on the screen.
    place = settingsPlace({69, 163, 171, bar}, {{69, 105, 182, 54}}, 6, settingsWidthMin, 320, 180);
    check(place.h == settingsHeight(6, 6) && place.y >= 2 && place.y + place.h <= 163 - 2, "a place without room for a few rows loses to one over the element");
    place = settingsPlace({69, 20, 171, bar}, {}, 6, settingsWidthMin, 180, 60);
    check(place.y >= 0 && place.y + place.h <= 60, "on the smallest screen the link at least stays on it");
    place = settingsPlace({60, 100, 171, bar}, {{0, 0, 320, 240}}, 4, settingsWidthMin, 320, 240);
    check(settingsPlaceHolds(place, {60, 100, 171, bar}, {{0, 0, 50, 50}}, 320, 240)
              && !settingsPlaceHolds(place, {60, 120, 171, bar}, {}, 320, 240) && !settingsPlaceHolds(place, {60, 100, 171, bar}, {{60, 150, 20, 20}}, 320, 240)
              && !settingsPlaceHolds(place, {60, 100, 171, bar}, {}, 200, 240),
          "an open popover stays until its toolbar or the element reaches it, or the screen shrinks");

    // The rows.
    auto layout = layoutSettings({100, 117, settingsWidthMin, settingsHeight(static_cast<int>(durability.size()), static_cast<int>(durability.size()))},
                                 durability, 0, stepperWidthMin, 18, 9);
    check(layout.rows.size() == durability.size() && !layout.track, "rows that fit need no scroll bar");
    check(layout.link.y + layout.link.h == layout.box.y + layout.box.h - 1 && layout.rule
              && *layout.rule == layout.rows.back().row.y + 12 && *layout.rule + 1 == layout.link.y,
          "the link to the settings is the last row, under a line (L-487)");
    check(layout.rows[0].row.y == layout.box.y + 1 && layout.rows[0].row.x == layout.box.x + 1 && layout.rows[0].row.w == layout.box.w - 2
              && layout.link.x == layout.box.x + 1 && layout.link.w == layout.box.w - 2,
          "rows and the link meet the frame on every side");
    auto const& head = layout.rows[0];
    check(head.kind == EntryKind::Heading && head.toggle.w == 0 && head.stepper.w == 0 && head.labelAt.x == layout.rows[1].labelAt.x, "a heading takes no press");
    auto const& look = layout.rows[1];
    check(look.kind == EntryKind::Stepper && look.stepper.x + look.stepper.w == 100 + settingsWidthMin - 4 && look.less.w == stepperCell
              && look.more.x + look.more.w == look.stepper.x + look.stepper.w && look.labelAt.x + look.labelWidth < look.stepper.x && look.toggle.w == 0,
          "a stepper row: its name, then a stepper whose ends step the choice");
    auto const& flip = layout.rows[6];
    check(flip.kind == EntryKind::Switch && flip.switchAt.x + 18 == look.stepper.x + look.stepper.w && !flip.up && !flip.down
              && flip.toggle.x == 101 && flip.toggle.x + flip.toggle.w == flip.switchAt.x + 18 && flip.labelAt.x + flip.labelWidth < flip.switchAt.x,
          "a switch row flips anywhere along it; every control ends on one line");
    auto const infoCount = static_cast<int>(info.size());
    auto lines = layoutSettings({100, 2, settingsWidthMin, settingsHeight(10, infoCount)}, info, 0, stepperWidthMin, 18, 9);
    check(lines.visible == 10 && lines.track && !lines.rows[1].up && lines.rows[6].up && lines.rows[6].down
              && lines.rows[6].down->x + lines.rows[6].down->w == lines.rows[6].switchAt.x - 4 && lines.rows[6].up->x + lines.rows[6].up->w == lines.rows[6].down->x,
          "a line's row has up and down cells before its switch (L-357)");
    check(!lines.rows[6].canUp && lines.rows[6].canDown && lines.rows[7].canUp, "the first line cannot move up past its heading");
    check(lines.rows[0].row.x + lines.rows[0].row.w <= lines.track->x && lines.rows[6].toggle.x + lines.rows[6].toggle.w <= lines.track->x - 2,
          "rows and their controls stop short of the scroll bar");
    check(onSettingsTrack(lines, lines.track->x, lines.track->top + 1), "the bar takes a press");
    auto end = layoutSettings({100, 2, settingsWidthMin, settingsHeight(10, infoCount)}, info, 99, stepperWidthMin, 18, 9);
    check(end.first == infoCount - 10 && end.rows.back().index == infoCount - 1 && !end.rows.back().canDown && end.rows.back().canUp,
          "the first row is clamped so the list ends at its last line, which cannot move down");
    check(end.link.y + end.link.h == end.box.y + end.box.h - 1 && end.link.y >= end.rows.back().row.y + 12, "the link keeps its place under a scrolled list");
    auto alone = layoutSettings(settingsPlace(atTop, {}, 0, settingsWidthMin, W, H), {}, 0, stepperWidthMin, 18, 9);
    check(alone.rows.empty() && !alone.rule && alone.box.h == 12 + 2 && alone.link.y == alone.box.y + 1, "without rows the link is the only one");
    check(settingsRowWidth(50, 18, true) - settingsRowWidth(50, 18, false) == lineArrowsWidth, "a line's row asks for its arrows' room too");
    // Every element's link leads to a feature, and to its own row where several share one.
    for (int i = 0; i < static_cast<int>(hudElementCount); ++i) {
        auto id = static_cast<HudElementId>(i);
        auto scale = lamium::settings::find("hud." + std::string(lamium::ui::hudElementKey(id)) + ".scale");
        check(scale && !scale->feature.empty(), "an element's feature is found from its scale");
        auto row = settingsOption(id);
        check(row.empty() || (lamium::settings::find(row) && scale && lamium::settings::find(row)->feature == scale->feature),
              "the row an element's link selects belongs to its feature");
    }
}
