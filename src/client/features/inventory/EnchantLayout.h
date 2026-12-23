#pragma once
#include "ui/SettingsTable.h"
#include "ui/ShapesLayout.h"
#include <algorithm>
#include <cmath>

namespace lamium::ui {
// Enchantment order (BACKLOG L-170). Like the block highlight list it takes
// the settings table's place: a heading row with the path and Back, then on
// the left the item, the kinds as an icon grid with the main-hand item's cell
// last, the set buttons and the enchantments; on the right the goal, the totals and
// the steps (two list rows each). The left column alone is also the panel left
// of the anvil screen (fitPanel), where the anvil's left slot gets a cell too.
// A scrolling list column: the rows of a ShapesLayout between `rowsTop` and `bottom`.
inline ShapesLayout enchantColumn(float left, float width, float rowsTop, float bottom, int count, int first) {
    ShapesLayout l;
    l.left = l.listLeft = left; l.width = l.listWidth = width;
    l.rowsTop = rowsTop;
    l.fieldVisible = 1; // ShapesLayout::usable(), which its scrollbar asks
    l.listCount = std::max(0, count);
    // A little slack: a panel sliding at fractional positions made an exact fit come out a hair short, so the
    // last row hid and a scroll bar showed while the anvil window rose.
    l.listVisible = std::max(0, static_cast<int>((bottom - rowsTop - 2) / ShapesLayout::rowHeight + .01f));
    l.listFirst = SettingsTable::clampFirst(first, l.listCount, l.listVisible);
    return l;
}
// The steps' side, one for the planner screen's right column and the panel
// right of the anvil screen: the goal, the total with the player's level and
// the materials count, one or two lines of detail, the steps (two list rows
// each) and a last line saying what to do next.
struct EnchantStepsLayout {
    static constexpr float barHeight = 14, line = 11, titleHeight = 12, footHeight = 13, goalWidth = 120, detailGap = 12;
    static constexpr int stepRows = 2;
    enum class Zone { None, Goal, AtOnce, Result };
    float left{}, top{}, width{}, bottom{};
    float goalY{}, totalY{}, detailY{}, titleY{}, footY{};
    int detailLines{}, footLines{};
    // A one-line detail: where the result's text starts, set from the drawn width of the first; 0 splits the
    // line in the middle.
    float resultX{};
    ShapesLayout rows;

    bool usable() const { return width > 0; }
    // What everything but the steps takes, and the whole with `steps` of them: the anvil's panel is as tall
    // as its plan, up to the room there is.
    // The last line wraps onto up to three, so what is missing can be read whole.
    static constexpr float footLine = 12;
    static float footTall(int footLines) { return footHeight + static_cast<float>(std::clamp(footLines, 1, 3) - 1) * footLine; }
    static float fixedHeight(int detailLines, int footLines = 1) {
        return 1 + barHeight + 4 + line + detailLines * line + 6 + titleHeight + 2 + footTall(footLines);
    }
    static float neededHeight(int steps, int detailLines, int footLines = 1) {
        return fixedHeight(detailLines, footLines) + static_cast<float>(steps * stepRows) * ShapesLayout::rowHeight;
    }
    static EnchantStepsLayout fit(float left, float top, float width, float bottom, int stepCount, int first, int detailLines, int footLines = 1) {
        EnchantStepsLayout l;
        if (width < 90 || bottom - top < fixedHeight(detailLines, footLines) + ShapesLayout::rowHeight * stepRows) return l;
        l.left = left; l.top = top; l.width = width; l.bottom = bottom;
        l.detailLines = std::clamp(detailLines, 0, 2);
        l.footLines = std::clamp(footLines, 1, 3);
        l.goalY = top + 1;
        // A line under the goal sets it apart from the totals.
        l.totalY = l.goalY + barHeight + 4;
        l.detailY = l.totalY + line;
        l.titleY = l.detailY + l.detailLines * line + 6;
        l.footY = bottom - footTall(l.footLines);
        l.rows = enchantColumn(left, width, l.titleY + titleHeight, l.footY, stepCount * stepRows, first);
        return l;
    }
    float goalW() const { return std::clamp(width - 2 * SettingsTable::pad - 34, 40.0f, goalWidth); }
    float goalX() const { return left + width - SettingsTable::pad - goalW(); }
    Zone hit(float x, float y) const {
        if (!usable() || x < left || x >= left + width || y < top || y >= bottom) return Zone::None;
        if (y >= goalY && y < goalY + barHeight && x >= goalX() && x < goalX() + goalW()) return Zone::Goal;
        if (detailLines == 2 && y >= detailY && y < detailY + 2 * line) return y < detailY + line ? Zone::AtOnce : Zone::Result;
        if (detailLines == 1 && y >= detailY && y < detailY + line)
            return x < (resultX > 0 ? resultX - detailGap / 2 : left + width / 2) ? Zone::AtOnce : Zone::Result;
        return Zone::None;
    }
};
struct EnchantLayout {
    static constexpr float titleHeight = 12, barHeight = 14, cell = 20, cellGap = 2, buttonHeight = 11, stepWidth = 11;
    static constexpr float levelWidth = 22;
    static constexpr int stepRows = EnchantStepsLayout::stepRows;
    enum class Zone { None, Back, Held, Kind, SetAll, SetLast, SetClear, Row, RowMinus, RowPlus, Goal, Slot, AtOnce, Result, Plan };
    static constexpr float statusHeight = 41; // the panel's three lines of status under the rows
    struct Hit { Zone zone = Zone::None; int index = -1; };

    float left{}, width{}, headTop{}, bodyTop{}, footerTop{}, backX{};
    float dividerX{}, rightLeft{}, rightWidth{};
    float itemY{}, kindsTop{}, setsY{}, rowsTitleY{};
    float setAllX{}, setLastX{}, setClearX{}, setWide{}, setNarrow{};
    int kindColumns{}, kindCount{};
    bool planCell{}, heldCell{}, slotPlace{}, slotCell{};
    ShapesLayout rows;
    EnchantStepsLayout side; // the planner screen's right column

    bool usable() const { return width > 0; }
    static ShapesLayout column(float left, float width, float rowsTop, float bottom, int count, int first) {
        return enchantColumn(left, width, rowsTop, bottom, count, first);
    }
    static EnchantLayout fit(SettingsTable const& t, int kinds, bool plan, bool held, int rowCount, int rowFirst, int stepCount, int stepFirst,
                             int detailLines = 1, int footLines = 1) {
        EnchantLayout l;
        if (!t.usable()) return l;
        float const pad = SettingsTable::pad;
        l.left = t.tableLeft; l.width = t.tableWidth;
        l.headTop = t.theadTop; l.bodyTop = t.rowsTop; l.footerTop = t.footerTop;
        l.backX = t.rowsRight() - pad - ShapesLayout::closeWidth;
        float const leftWidth = std::clamp(t.tableWidth * .46f, 150.0f, 230.0f);
        l.layColumn(leftWidth, kinds, plan, held, false, false, rowCount, rowFirst);
        l.rightLeft = l.dividerX + 1; l.rightWidth = l.left + l.width - l.rightLeft;

        l.side = EnchantStepsLayout::fit(l.rightLeft, l.bodyTop, l.rightWidth, l.footerTop, stepCount, stepFirst, detailLines, footLines);
        return l;
    }
    // The choosing column from `left`, `bodyTop` down to `footerTop`: the item's line, the cells, the set
    // buttons, the rows.
    void layColumn(float leftWidth, int kinds, bool plan, bool held, bool slotHasPlace, bool slot, int rowCount, int rowFirst) {
        float const pad = SettingsTable::pad;
        dividerX = left + leftWidth;
        kindCount = std::max(0, kinds);
        // After the last kind: the plan's item (L-443), the main-hand item, then the anvil slot's where
        // there is an anvil. Their places are kept whether or not there is an item, so nothing moves.
        planCell = plan;
        heldCell = held;
        slotPlace = slotHasPlace;
        slotCell = slotHasPlace && slot;
        kindColumns = std::max(1, static_cast<int>((leftWidth - 2 * pad + cellGap) / (cell + cellGap)));
        int const kindRows = (kindCount + 2 + (slotPlace ? 1 : 0) + kindColumns - 1) / kindColumns;
        itemY = bodyTop + 1;
        kindsTop = itemY + barHeight + 1;
        float y = kindsTop + kindRows * (cell + cellGap);
        setsY = y + 1;
        float const room = leftWidth - 2 * pad - 2 * 3;
        setWide = std::floor(room * .38f); setNarrow = room - 2 * setWide;
        setAllX = left + pad; setLastX = setAllX + setWide + 3; setClearX = setLastX + setWide + 3;
        y = setsY + buttonHeight + 3;
        rowsTitleY = y;
        rows = column(left, leftWidth, y + titleHeight, footerTop, rowCount, rowFirst);
    }
    // The choosing column on its own, as a panel: its status lines take the last `statusHeight` units.
    static EnchantLayout fitPanel(float left, float top, float width, float height, int kinds, bool plan, bool held, bool slot, int rowCount,
                                  int rowFirst) {
        EnchantLayout l;
        if (width < 120 || height < 150) return l;
        l.left = left; l.width = width;
        l.headTop = l.bodyTop = top; l.footerTop = top + height - statusHeight;
        l.backX = left + width;
        l.layColumn(width, kinds, plan, held, true, slot, rowCount, rowFirst);
        l.rightLeft = l.dividerX; l.rightWidth = 0;
        return l;
    }
    float kindX(int index) const { return left + SettingsTable::pad + (index % kindColumns) * (cell + cellGap); }
    int planIndex() const { return kindCount; }
    int heldIndex() const { return kindCount + 1; }
    int slotIndex() const { return kindCount + 2; }
    bool inCell(int index, float x, float y) const {
        return x >= kindX(index) && x < kindX(index) + cell && y >= kindY(index) && y < kindY(index) + cell;
    }
    float kindY(int index) const { return kindsTop + (index / kindColumns) * (cell + cellGap); }
    // A row reads name, then the level as a stepper (- level +), then the
    // switch at the right edge, so nothing is left empty beside it.
    float switchX() const { return rows.listLeft + rows.contentWidth() - SettingsTable::pad - 18; }
    float plusX() const { return switchX() - 6 - stepWidth; }
    float levelX() const { return plusX() - levelWidth; }
    bool onLevel(float x) const { return x >= levelX() && x < levelX() + levelWidth; }
    float minusX() const { return levelX() - stepWidth; }
    static int rowAt(ShapesLayout const& c, float x, float y) {
        if (x < c.listLeft || x >= c.listLeft + c.listWidth || y < c.rowsTop || c.onScrollbar(x, y)) return -1;
        int offset = static_cast<int>((y - c.rowsTop) / ShapesLayout::rowHeight);
        if (offset >= c.listVisible || offset + c.listFirst >= c.listCount) return -1;
        return offset + c.listFirst;
    }
    Hit hit(float x, float y) const {
        if (!usable() || x < left || x >= left + width || y < headTop || y >= footerTop) return {};
        if (y < bodyTop) return x >= backX && x < backX + ShapesLayout::closeWidth ? Hit{Zone::Back} : Hit{};
        if (x < dividerX) {
            for (int i = 0; i < kindCount; ++i)
                if (x >= kindX(i) && x < kindX(i) + cell && y >= kindY(i) && y < kindY(i) + cell) return {Zone::Kind, i};
            if (planCell && inCell(planIndex(), x, y)) return {Zone::Plan};
            if (heldCell && inCell(heldIndex(), x, y)) return {Zone::Held};
            if (slotCell && inCell(slotIndex(), x, y)) return {Zone::Slot};
            if (y >= setsY && y < setsY + buttonHeight) {
                if (x >= setAllX && x < setAllX + setWide) return {Zone::SetAll};
                if (x >= setLastX && x < setLastX + setWide) return {Zone::SetLast};
                if (x >= setClearX && x < setClearX + setNarrow) return {Zone::SetClear};
                return {};
            }
            if (int row = rowAt(rows, x, y); row >= 0) {
                if (x >= minusX() && x < minusX() + stepWidth) return {Zone::RowMinus, row};
                if (x >= plusX() && x < plusX() + stepWidth) return {Zone::RowPlus, row};
                return {Zone::Row, row};
            }
            return {};
        }
        switch (side.hit(x, y)) {
        case EnchantStepsLayout::Zone::Goal: return {Zone::Goal};
        case EnchantStepsLayout::Zone::AtOnce: return {Zone::AtOnce};
        case EnchantStepsLayout::Zone::Result: return {Zone::Result};
        default: return {};
        }
    }
};
}
