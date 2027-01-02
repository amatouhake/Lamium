#include "ui/HudContents.h"
#include "ui/HudLook.h"
#include "features/information/InfoLines.h"
#include "settings/Options.h"
void check(bool, char const*);
void hudContentsTests() {
    using namespace lamium::ui;
    using namespace lamium::ui::hud_editor;
    auto order = lamium::information::defaultLineOrder();
    auto info = contentsOf(HudElementId::Info, order);
    check(info.reorder && info.entries.size() == order.size(), "the Info HUD lists every line and can reorder them");
    check(info.entries.front().line == order.front() && info.entries.front().option == "information." + order.front(),
          "an Info entry is its line's settings option, in the saved order");
    for (auto id : {HudElementId::Target, HudElementId::Durability, HudElementId::Inventory, HudElementId::UsedSlots}) {
        auto contents = contentsOf(id, order);
        check(!contents.reorder && !contents.entries.empty(), "other elements get switches only");
        for (auto const& entry : contents.entries) check(entry.line.empty(), "only Info entries carry a line to reorder");
    }
    for (auto id : {HudElementId::Status, HudElementId::Chat, HudElementId::Toast})
        check(contentsOf(id, order).entries.empty(), "an element without content switches lists the link to its settings alone");
    check(contentsOf(HudElementId::PlayerList, order).entries.size() == 6 && contentsOf(HudElementId::Schematic, order).entries.size() == 2,
          "the player list and the schematic HUD list their own switches (L-487)");
    auto minimap = contentsOf(HudElementId::Minimap, order);
    check(minimap.entries.size() == 5 && minimap.entries.front().option == "map.compass" && minimap.entries.back().option == "map.biome"
              && !minimap.reorder,
          "the minimap's Contents are the Map text switches in their drawn order (#80)");
    auto durability = contentsOf(HudElementId::Durability, order);
    check(durability.entries.size() == 5 && durability.entries[0].option == "information.durabilityMainHand"
          && durability.entries[1].option == "information.durabilityOffhand"
          && durability.entries[4].option == "information.durabilityAmmo", "Durability: main hand, offhand, armor, elytra, ammo");
    check(contentsOf(HudElementId::Inventory, order).entries[0].option == "information.inventoryHotbar"
          && contentsOf(HudElementId::UsedSlots, order).entries[0].option == "information.usedSlotsHotbar",
          "Inventory and Used slots: the hotbar switch each keeps");
    check(contentsOf(HudElementId::OffhandSlot, order).entries.size() == 1
              && contentsOf(HudElementId::OffhandSlot, order).entries[0].option == "information.offhandSlotEmpty",
          "Offhand slot: its empty frame (L-522)");
    // Every switch is a settings row's own on/off option: no new saved keys,
    // and no look choice (Target's health, armor and growth meters) slips in.
    lamium::Settings value;
    for (int i = 0; i < static_cast<int>(hudElementCount); ++i)
        for (auto const& entry : contentsOf(static_cast<HudElementId>(i), order).entries) {
            auto option = lamium::settings::find(entry.option);
            check(option != nullptr, "a Contents entry is an option of the settings table");
            if (!option) continue;
            auto current = option->read(value);
            check(std::holds_alternative<bool>(current), "a Contents entry is an on/off setting");
            option->adjust(value, 1);
            auto flipped = option->read(value);
            check(std::holds_alternative<bool>(flipped) && std::get<bool>(flipped) != std::get<bool>(current),
                  "the switch flips the settings row's own field");
        }

    // Info rows keep today's geometry: 136 wide, 12-unit rows, arrows at the end.
    Spot below{100, 100, true};
    auto layout = layoutContents(below, 15, 3, true, 0, 640, 360, 18, 9);
    check(layout.box.x == 100 && layout.box.y == 117 && layout.box.w == 136 && layout.box.h == 3 * 12 + 2 + 13,
          "the popover opens under its toolbar, sized to its rows");
    check(layout.rows.size() == 3 && !layout.track, "rows that fit need no scroll bar");
    check(layout.link.y + layout.link.h == layout.box.y + layout.box.h - 1 && layout.rule
              && *layout.rule == layout.rows.back().row.y + 12 && *layout.rule + 1 == layout.link.y,
          "the link to the settings is the last row, under a line (L-487)");
    check(layout.rows[0].row.y == layout.box.y + 1 && layout.rows[0].row.x == layout.box.x + 1 && layout.rows[0].row.w == layout.box.w - 2
              && layout.link.x == layout.box.x + 1 && layout.link.w == layout.box.w - 2,
          "rows and the link meet the frame on every side");
    auto const& top = layout.rows[0];
    check(top.toggle.x == 101 && top.toggle.w == 131 && top.switchAt.x == 100 + 136 - 4 - 18
              && top.up && top.down && top.down->x + top.down->w == top.switchAt.x - 4 && top.up->x + top.up->w == top.down->x,
          "a reorderable row: the name, up and down cells, then the switch at the right end (L-357)");
    check(!top.canUp && top.canDown && layout.rows[1].canUp && layout.rows[1].canDown && !layout.rows[2].canDown,
          "the first row cannot move up and the last cannot move down");
    check(top.switchAt.y == 118 + 1.5f && top.labelAt.x == 105 && top.labelAt.x + top.labelWidth < top.up->x,
          "the name starts the row and stops before the arrows");
    auto plain = layoutContents(below, 15, 4, false, 0, 640, 360, 18, 9);
    check(plain.rows.size() == 4 && !plain.rows[0].up && !plain.rows[0].down, "a switch-only row has no arrows");
    check(plain.rows[0].toggle.w == 136 - 5 && plain.rows[0].switchAt.x == top.switchAt.x
              && plain.rows[0].labelAt.x + plain.rows[0].labelWidth < plain.rows[0].switchAt.x,
          "a switch-only row flips anywhere along it; its name runs up to the switch");

    // Too little room: the list scrolls and keeps its first row in range.
    Spot low{100, 300, true};
    auto scrolled = layoutContents(low, 15, 40, true, 50, 640, 360, 18, 9);
    check(scrolled.visible > 0 && scrolled.visible < 40 && scrolled.track, "a long list scrolls with a bar");
    check(scrolled.first == 40 - scrolled.visible, "the first row is clamped so the list ends at its last row");
    check(scrolled.rows.back().index == 39 && !scrolled.rows.back().canDown, "the last row shown is the last line");
    check(scrolled.box.y + scrolled.box.h <= 300 - 2 + .01f, "opening upward, the popover hugs the toolbar's top");
    check(onContentsTrack(scrolled, scrolled.track->x, scrolled.track->top + 1), "the bar takes a press");
    check(scrolled.rows[0].toggle.x + scrolled.rows[0].toggle.w <= scrolled.track->x - 2,
          "a row's switch stops short of the scroll bar");
    check(scrolled.link.y + scrolled.link.h == scrolled.box.y + scrolled.box.h - 1 && scrolled.link.y >= scrolled.rows.back().row.y + 12,
          "the link keeps its place under a scrolled list");
    auto alone = layoutContents(below, 15, 0, false, 0, 640, 360, 18, 9);
    check(alone.rows.empty() && !alone.rule && alone.box.h == 12 + 2 && alone.link.y == alone.box.y + 1, "without switches the link is the only row");
    // Every element's link leads to a feature, and to its own row where several share one.
    for (int i = 0; i < static_cast<int>(hudElementCount); ++i) {
        auto id = static_cast<HudElementId>(i);
        auto scale = lamium::settings::find("hud." + std::string(lamium::ui::hudElementKey(id)) + ".scale");
        check(scale && !scale->feature.empty(), "an element's feature is found from its scale");
        auto row = settingsOption(id);
        check(row.empty() || (lamium::settings::find(row) && scale && lamium::settings::find(row)->feature == scale->feature),
              "the row an element's link selects belongs to its feature");
    }

    // L-357: the Look popover.
    auto look = layoutLook(below, 15, true, true, true, 640, 360, 18, 9);
    check(look.items.size() == 3 && look.box.y == 117 && look.box.h == 3 * 12 + 2 && look.box.w == lookWidth,
          "Look opens under its toolbar with background, shadow and the text choice");
    auto const& bg = look.items[0];
    check(bg.kind == LookRow::Background && bg.stepper.x + bg.stepper.w == 100 + lookWidth - 4 && bg.less.w == lookCell
              && bg.more.x + bg.more.w == bg.stepper.x + bg.stepper.w && bg.labelAt.x + bg.labelWidth < bg.stepper.x,
          "the background row: its name, then a stepper whose ends step the choice");
    check(look.items[1].kind == LookRow::Shadow && look.items[1].toggle.w == lookWidth - 2 && look.items[0].row.y == look.box.y + 1 && look.items[2].kind == LookRow::StandardText
              && look.items[1].switchAt.x + 18 == bg.stepper.x + bg.stepper.w && look.items[1].labelAt.x == bg.labelAt.x,
          "the switch rows flip anywhere along them; names and right ends line up with the background row");
    auto noText = layoutLook(below, 15, true, true, false, 640, 360, 18, 9);
    check(noText.items.size() == 2 && noText.items.back().kind == LookRow::Shadow, "an element without the text choice has no such row");
    check(layoutLook(below, 15, false, false, false, 640, 360, 18, 9).items.empty(), "nothing to choose, no rows");
    Spot bottom{100, 340, false};
    auto up = layoutLook(bottom, 15, true, true, true, 640, 360, 18, 9);
    check(up.box.y + up.box.h <= 340 - 2 + .01f, "near the bottom, Look opens above its toolbar");
}
