#include "ui/EnchantView.h"
#include "features/inventory/EnchantChooser.h"
#include "features/inventory/EnchantLayout.h"
#include "features/inventory/EnchantRowKeys.h"
#include "features/inventory/EnchantSteps.h"
#include "ui/ListViewWidgets.h"
#include "ui/Localization.h"
#include "ui/ScreenParts.h"
#include "ui/SettingsRows.h"
#include "ui/SettingsTableView.h"
#include "ui/Widgets.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/inventory/EnchantOrderGame.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/world/item/ItemStack.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace lamium::ui::enchant_view {
namespace {
using Zone = EnchantLayout::Zone;
namespace order = inventory::enchantOrder;
namespace game = inventory::enchantOrder::game;
bool open = false;
int rowFirst = 0, stepFirst = 0;
int typingRow = -1;  // a level being typed (digits), -1 when none
int selectedRow = -1; // the row the keys act on (L-417), -1 when none; a click does not move it
// The item the rows were chosen for: another item's rows are other enchantments.
int selectedKind = -1;
std::string selectedItem;
NumberInput typed;
// Enter, Tab or a click elsewhere keeps it; Esc drops it.
void endTyping(bool keep) {
    if (typingRow < 0) return;
    if (keep)
        if (auto level = typed.committedPrecise(1, 255, true)) game::setRowLevel(typingRow, static_cast<int>(*level));
    typingRow = -1;
}
EnchantLayout last;
glm::vec2 lastPointer{};

void back() { screen::endDirectTool(); reset(); table_view::rebuild(true); }
void beginTyping(int row) {
    if (typingRow == row) return;
    endTyping(true);
    typingRow = row;
    typed.beginPrecise(game::view().rows[static_cast<size_t>(row)].level);
}
void revealSelected() {
    if (selectedRow < 0 || !last.usable()) return;
    rowFirst = SettingsTable::clampFirst(SettingsTable::reveal(rowFirst, selectedRow, last.rows.listVisible), last.rows.listCount,
        last.rows.listVisible);
}
// Icons are collected while the view draws and drawn in one call at the end,
// each from a stack of its own: that is how glints survive (the container
// previews do the same).
std::vector<inspection::render::IconAt> icons;
}
bool begin() {
    reset();
    auto* client = screen::client();
    if (!client) { screen::setMessage(translated("worldOnly")); return false; }
    table_view::endSearch();
    screen::finishEditing();
    std::string problem;
    if (!game::open(*client, problem)) { screen::setMessage(translated(problem)); return false; }
    open = true;
    return true;
}
bool opened() { return open; }
void calm() { endTyping(true); }
void reset() {
    typingRow = selectedRow = selectedKind = -1;
    selectedItem.clear();
    if (open) game::close();
    open = false;
    rowFirst = stepFirst = 0;
    last = {};
}
bool click(float x, float y, bool right) {
    if (!last.usable() || x < last.left || x >= last.left + last.width || y < last.headTop || y >= last.footerTop) return false;
    if (right) return true;
    if (screen::pressScrollbar(last.rows, rowFirst, x, y) || screen::pressScrollbar(last.side.rows, stepFirst, x, y)) return true;
    auto hit = enchant_chooser::settle(game::view(), last.hit(x, y));
    screen::clearMessage();
    if (hit.zone == Zone::Row && last.onLevel(x) && enchant_chooser::levelStepper(game::view(), hit.index)) {
        beginTyping(hit.index);
        return true;
    }
    endTyping(true);
    switch (hit.zone) {
    case Zone::Back: back(); return true;
    case Zone::Goal: game::flipGoal(); stepFirst = 0; return true;
    default: {
        // The choosing part's zones, shared with the anvil's panel.
        std::string message;
        auto const pressed = enchant_chooser::press(hit, message);
        if (!message.empty()) screen::setMessage(message);
        if (pressed == enchant_chooser::Pressed::NewItem) { rowFirst = 0; selectedRow = -1; }
        if (pressed != enchant_chooser::Pressed::No && hit.zone != Zone::RowMinus && hit.zone != Zone::RowPlus) stepFirst = 0;
        return true;
    }
    }
}
void key(int key) {
    if (typingRow >= 0) {
        if (typed.digitKey(key)) {}
        else if (key == 0x0d || key == 0x09) endTyping(true);
        else if (key == 0x1b) endTyping(false);
        return;
    }
    if (key == 0x1b) {
        // A warning such as the book limit leaves with the page, as it does by Back (L-419).
        screen::clearMessage();
        if (!screen::leaveDirectTool()) back();
        return;
    }
    using enchant_keys::RowKey;
    auto const& v = game::view();
    int const count = static_cast<int>(v.rows.size());
    if (selectedRow >= count) selectedRow = count - 1;
    auto const state = selectedRow >= 0 ? v.rows[static_cast<size_t>(selectedRow)].state : game::RowState::Off;
    bool const on = state == game::RowState::On || state == game::RowState::Fixed;
    auto const pressed = enchant_keys::rowKey(key, enchant_chooser::levelStepper(v, selectedRow), on);
    if (pressed == RowKey::Up || pressed == RowKey::Down) {
        selectedRow = enchant_keys::moveRow(selectedRow, pressed == RowKey::Up ? -1 : 1, count);
        revealSelected();
        return;
    }
    if (selectedRow < 0 || pressed == RowKey::None) return;
    if (pressed == RowKey::Type) { beginTyping(selectedRow); return; }
    screen::clearMessage();
    std::string message;
    enchant_chooser::press({pressed == RowKey::Minus ? Zone::RowMinus : pressed == RowKey::Plus ? Zone::RowPlus : Zone::Row, selectedRow},
        message);
    if (!message.empty()) screen::setMessage(message);
    if (pressed == RowKey::Toggle) stepFirst = 0; // as a press: - and + keep the steps' scroll
}
void wheel(int amount) {
    if (lastPointer.x < last.dividerX) rowFirst = SettingsTable::clampFirst(rowFirst + amount, last.rows.listCount, last.rows.listVisible);
    else stepFirst = SettingsTable::clampFirst(stepFirst + amount, last.side.rows.listCount, last.side.rows.listVisible);
}
void release() {}
void renderContent(MinecraftUIRenderContext& context, SettingsTable const& t, glm::vec2 pointer) {
    lastPointer = pointer;
    icons.clear();
    int itemsDrawn = 0;
    auto const& v = game::view();
    // Where the player stands with the plan, from the inventory as it is now.
    if (auto* client = screen::client()) game::followInventory(*client);
    if (auto notice = game::takeNotice(); !notice.empty()) screen::setMessage(translated(notice));
    auto const& info = game::steps();
    int const stepCount = info.planned ? static_cast<int>(info.steps.size()) : 0;
    auto fit = [&](int detailLines, int footLines) {
        return EnchantLayout::fit(t, static_cast<int>(v.kinds.size()), v.planCell, v.heldCell, static_cast<int>(v.rows.size()), rowFirst, stepCount, stepFirst,
            detailLines, footLines);
    };
    last = fit(1, 1);
    // The two details go on a line each where the column does not hold them side by side, and the last line
    // wraps where it is long.
    if (last.usable() && last.side.usable()) {
        int const lines = enchant_steps::detailLines(context, info, last.side.width), foot = enchant_steps::footLines(context, info, last.side.width);
        if (lines != 1 || foot != 1) last = fit(lines, foot);
    }
    if (!last.usable()) return;
    last.side.resultX = enchant_steps::resultX(context, info, last.side);
    rowFirst = last.rows.listFirst = SettingsTable::clampFirst(last.rows.listFirst, last.rows.listCount, last.rows.listVisible);
    stepFirst = last.side.rows.listFirst = SettingsTable::clampFirst(last.side.rows.listFirst, last.side.rows.listCount, last.side.rows.listVisible);
    // The rows follow the inventory: another item lets the chosen row go, a shorter list clamps it.
    if (v.kind != selectedKind || v.itemName != selectedItem) {
        selectedRow = -1;
        selectedKind = v.kind;
        selectedItem = v.itemName;
    }
    if (selectedRow >= static_cast<int>(v.rows.size())) selectedRow = static_cast<int>(v.rows.size()) - 1;
    auto hover = enchant_chooser::settle(v, last.hit(pointer.x, pointer.y));
    float const pad = SettingsTable::pad;

    // Heading row: where this screen belongs, and the way back to it.
    drawPageHeading(context, t, featureSection("enchantOrder"), "feature.enchantOrder", last.backX, hover.zone == Zone::Back);
    fill(context, last.dividerX, t.rowsTop, 1, last.footerTop - t.rowsTop, palette::white, .14f);

    // Left: the item, the kinds and the main hand's cell, the sets, the rows.
    enchant_chooser::draw(context, last, v, hover, icons, itemsDrawn,
        screen::scrollHeld(&rowFirst) || last.rows.onScrollbar(pointer.x, pointer.y), typingRow, &typed, selectedRow);

    // Right: the goal, the totals, the steps. The same drawing as right of the anvil screen.
    auto const tip = enchant_steps::draw(context, last.side, info, pointer.x, pointer.y, true, icons);

    // Footer, as in the table: status first, then what the screen is, then the limit.
    fill(context, t.left, t.footerTop, t.width, 1, palette::white, .14f);
    float const textLeft = t.left + pad, footWidth = t.width - 2 * pad;
    std::string status = screen::message();
    Rgb statusColor = screen::messageColor();
    if (status.empty()) {
        statusColor = palette::text;
        status = enchant_chooser::status(v, hover);
        if (status.empty()) status = enchant_steps::status(info, last.side, pointer.x, pointer.y);
        // The row the keys act on says what it is, a conflict's reason too.
        if (status.empty() && selectedRow >= 0) status = enchant_chooser::status(v, {Zone::Row, selectedRow});
        if (status.empty()) status = translated("enchantOrder.fresh");
    }
    label(context, textLeft, t.footerTop + 3, footWidth, status, statusColor);
    label(context, textLeft, t.footerTop + 16, footWidth, translated("help.enchantOrderList"), palette::dim);
    label(context, textLeft, t.footerTop + 30, footWidth, translated(v.creative ? "enchantOrder.limit.creative" : "enchantOrder.limit"), palette::faint);
    context.flushText(0, std::nullopt);
    if (!icons.empty()) inspection::render::drawItemIcons(context, icons, 17);
    icons.clear();
    enchant_steps::drawTip(context, tip);
}
}
