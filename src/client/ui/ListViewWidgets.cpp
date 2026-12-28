#include "ui/ListViewWidgets.h"
#include "common/Shared.h"
#include "ui/ScrollBar.h"
#include "ui/ScrollDrag.h"
#include "ui/ItemAmount.h"
#include "ui/Localization.h"
#include "ui/ScreenParts.h"
#include "ui/ShapeEditor.h"
#include "ui/TextFit.h"
#include <vector>
#include <format>
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace lamium::ui {
namespace {
void box(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool hovered, Rgb fillColor, Rgb edge) {
    fill(context,x,y,w,h,fillColor);
    if (hovered) fill(context,x,y,w,h,palette::white,.1f);
    frame(context,x,y,w,h,edge);
}
void centered(MinecraftUIRenderContext& context, float x, float y, float w, float h, std::string text, Rgb color, bool shadow = true) {
    labelScaled(context,x,y+(h-10)/2+boxTextInset()-1,w,std::move(text),1.f,color,Align::Center,shadow);
}
}
Rgb drawButtonBox(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool hovered, ButtonKind kind,
                  bool enabled) {
    bool primary = enabled && kind == ButtonKind::Primary;
    if (onWindow()) {
        // The game's raised button; one that is on keeps its green face, with its text white. A disabled one
        // is flat and darker, so it reads as not pressable at a glance.
        namespace v = palette::vanilla;
        if (!enabled) {
            fill(context,x,y,w,h,v::slot);
            frame(context,x,y,w,h,v::controlEdge);
            return v::buttonShadow;
        }
        raisedBox(context,x,y,w,h,primary ? palette::accentDeep : v::window,primary ? palette::accent : v::windowLight,
                  primary ? palette::shade : v::buttonShadow);
        if (hovered) fill(context,x+1,y+1,w-2,h-2,palette::white,primary ? .12f : .3f);
        return primary ? palette::text : v::windowInk;
    }
    box(context,x,y,w,h,enabled && hovered,primary ? palette::accentDeep : palette::keyFill,primary ? palette::accent : palette::keyEdge);
    return enabled ? palette::text : palette::faint;
}
void drawButton(MinecraftUIRenderContext& context, float x, float y, float w, float h, std::string text,
                bool hovered, ButtonKind kind, bool enabled) {
    Rgb color = drawButtonBox(context,x,y,w,h,hovered,kind,enabled);
    // Dark text on the game's grey has no shadow, as the window's own text.
    centered(context,x,y,w,h,std::move(text),color,!onWindow() || (enabled && kind == ButtonKind::Primary));
}
void drawStoreMark(MinecraftUIRenderContext& context, float x, float y, Rgb ink) {
    fill(context, x, y, 7, 1, ink); fill(context, x, y, 1, 6, ink); fill(context, x + 6, y, 1, 6, ink); fill(context, x, y + 5, 7, 1, ink);
    fill(context, x, y + 2, 7, 1, ink); fill(context, x + 3, y + 1, 1, 2, ink);
}
void drawCheckMark(MinecraftUIRenderContext& context, float x, float y, Rgb ink) {
    for (int k = 0; k < 2; ++k) fill(context, x + static_cast<float>(k), y + 3 + static_cast<float>(k), 1, 1, ink);
    for (int k = 0; k < 4; ++k) fill(context, x + 2 + static_cast<float>(k), y + 4 - static_cast<float>(k), 1, 1, ink);
}
void drawPictureButton(MinecraftUIRenderContext& context, float x, float y, float size, Picture picture, bool hovered, bool on, bool enabled) {
    Rgb const ink = drawButtonBox(context, x, y, size, size, hovered && enabled, on ? ButtonKind::Primary : ButtonKind::Plain, enabled);
    if (picture == Picture::Place || picture == Picture::Make) {
        float const o = std::floor((size - 11) / 2);
        auto q = [&](float px, float py, float w, float h) { fill(context, x + o + px, y + o + py, w, h, ink); };
        if (picture == Picture::Place) { q(5, 2, 1, 4); q(3, 5, 5, 1); q(4, 6, 3, 1); q(5, 7, 1, 1); q(2, 8, 7, 1); }
        else { q(1, 3, 2, 2); q(4, 3, 2, 2); q(1, 6, 2, 2); q(4, 6, 2, 2); q(7, 4, 1, 1); q(8, 5, 1, 1); q(7, 6, 1, 1); q(9, 3, 1, 5); }
        return;
    }
    // Drawn on a 16-unit grid, centred and scaled to the button.
    float const k = std::floor(size / 16 * 4) / 4, ox = x + std::floor((size - 16 * k) / 2), oy = y + std::floor((size - 16 * k) / 2);
    auto p = [&](float px, float py, float w, float h, Rgb color, float alpha = 1) { fill(context, ox + px * k, oy + py * k, w * k, h * k, color, alpha); };
    Rgb const lit = palette::white, dim = palette::faint;
    switch (picture) {
    case Picture::Highlight: // three by three cells, only the middle one light (L-378, picture B)
        for (int i = 0; i < 9; ++i) p(4 + static_cast<float>(i % 3) * 3, 4 + static_cast<float>(i / 3) * 3, 2, 2, i == 4 ? lit : dim, i == 4 ? 1.f : .8f);
        break;
    case Picture::Window: // a window with two tabs on its top, as the Recipes window is
        p(3, 3, 3, 2, lit); p(7, 3, 3, 2, dim);
        p(3, 5, 10, 1, lit); p(3, 5, 1, 8, lit); p(12, 5, 1, 8, lit); p(3, 12, 10, 1, lit);
        p(5, 7, 6, 1, dim); p(5, 9, 4, 1, dim);
        break;
    case Picture::Layout: // a square divided as the panels around the game's window are
        p(2, 3, 12, 1, lit); p(2, 3, 1, 10, lit); p(13, 3, 1, 10, lit); p(2, 12, 12, 1, lit);
        p(7, 3, 1, 10, lit); p(7, 7, 7, 1, lit);
        break;
    case Picture::Store: // a box with a check: this container counts
        p(3, 5, 10, 1, lit); p(3, 5, 1, 8, lit); p(12, 5, 1, 8, lit); p(3, 12, 10, 1, lit); p(3, 7, 10, 1, dim);
        p(5, 9, 1, 1, lit); p(6, 10, 1, 1, lit); p(7, 9, 1, 1, lit); p(8, 8, 1, 1, lit); p(9, 7, 1, 1, lit); p(10, 6, 1, 1, lit);
        break;
    case Picture::Keys: // a question mark in the game font's two-unit strokes, inside the button's margin (L-398)
        p(6, 3, 4, 2, lit); p(4, 5, 2, 2, lit); p(10, 5, 2, 3, lit); p(8, 8, 3, 1, lit); p(7, 9, 2, 2, lit); p(7, 12, 2, 2, lit);
        break;
    default: break;
    }
}
void drawWindowPictureButton(MinecraftUIRenderContext& context, float x, float y, float size, Picture picture, bool hovered, bool on) {
    namespace v = palette::vanilla;
    // Under the pointer the close button's face, as the game's close button beside it turns.
    if (hovered) fill(context, x, y, size, size, v::closeHover);
    if (picture == Picture::Store) {
        // A chest seen from the front, 11 by 9 units centred in whole units (odd sizes, so it sits in the middle of
        // an odd button): its outline, the lid's line and the latch; counted, a green check inside it.
        constexpr float w = 11, h = 9;
        float const ox = x + std::floor((size - w) / 2), oy = y + std::floor((size - h) / 2);
        auto p = [&](float px, float py, float pw, float ph, Rgb color) { fill(context, ox + px, oy + py, pw, ph, color); };
        Rgb const ink = v::closeMark;
        p(0, 0, w, 1, ink); p(0, 0, 1, h, ink); p(w - 1, 0, 1, h, ink); p(0, h - 1, w, 1, ink);
        p(0, 3, w, 1, ink); p(4, 2, 3, 3, ink);
        if (on) for (auto [cx, cy] : {std::pair{2, 5}, {3, 6}, {4, 5}, {5, 4}, {6, 3}, {7, 2}, {8, 1}}) p(static_cast<float>(cx), static_cast<float>(cy), 1, 1, palette::accentDeep);
    }
}
float rowButtonWidth(MinecraftUIRenderContext& context, std::string_view text) { return std::ceil(textWidth(context, text)) + 8; }
void drawRowButton(MinecraftUIRenderContext& context, float x, float y, float w, std::string text, bool hovered) {
    drawButton(context, x, y, w, rowButtonHeight, std::move(text), hovered);
}
void drawRemoveButton(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool hovered) {
    Rgb const ink = drawButtonBox(context, x, y, w, h, hovered);
    // Five by five units on whole units: a letter's place moved with the font, its shadow and the face's shadow.
    float const ox = x + std::floor((w - 5) / 2), oy = y + std::floor((h - 5) / 2);
    for (int i = 0; i < 5; ++i) {
        float const k = static_cast<float>(i);
        fill(context, ox + k, oy + k, 1, 1, ink);
        if (i != 2) fill(context, ox + 4 - k, oy + k, 1, 1, ink);
    }
}
Pager drawPager(MinecraftUIRenderContext& context, float right, float y, int page, int pages, float pointerX, float pointerY) {
    Pager out;
    out.y = y;
    out.prevOn = page > 0;
    out.nextOn = page + 1 < pages;
    // The slash keeps its place: the page ends at it, the count starts after it, each as wide as two digits
    // or what it needs, so neither the buttons nor the slash move as the numbers grow.
    std::string const now = std::to_string(page + 1), all = std::to_string(std::max(1, pages)), slash = "/";
    float const digits = textWidth(context, "88");
    float const nowW = std::max(digits, textWidth(context, now)), allW = std::max(digits, textWidth(context, all));
    // Spaces in the text are not measured alike on both sides; the room either side is given instead.
    constexpr float gap = 2;
    float const slashW = textWidth(context, slash) + 2 * gap, tw = nowW + slashW + allW;
    out.nextX = right - Pager::size;
    out.prevX = out.nextX - 6 - tw - Pager::size;
    for (bool next : {false, true}) {
        float const bx = next ? out.nextX : out.prevX;
        bool const on = next ? out.nextOn : out.prevOn;
        bool const over = next ? out.overNext(pointerX, pointerY) : out.overPrev(pointerX, pointerY);
        Rgb const mark = drawButtonBox(context, bx, y, Pager::size, Pager::size, over, ButtonKind::Plain, on);
        arrow(context, bx + 4, y + 3, !next, mark);
    }
    Rgb const ink = onWindow() ? palette::vanilla::windowInk : palette::dim;
    bool const shadow = !onWindow();
    float const textX = out.prevX + Pager::size + 3, textY = y + (Pager::size - 10) / 2 + boxTextInset();
    labelScaled(context, textX, textY, nowW, now, 1.f, ink, Align::Right, shadow);
    labelScaled(context, textX + nowW, textY, slashW, slash, 1.f, ink, Align::Center, shadow);
    labelScaled(context, textX + nowW + slashW, textY, allW, all, 1.f, ink, Align::Left, shadow);
    return out;
}
void drawOnOffButton(MinecraftUIRenderContext& context, float x, float y, float w, float h, std::string text, bool hovered, bool on) {
    if (!onWindow()) { drawButton(context,x,y,w,h,std::move(text),hovered,on ? ButtonKind::Primary : ButtonKind::Plain); return; }
    fill(context,x,y,w,h,on ? palette::accentDeep : palette::vanilla::switchTrack);
    if (hovered) fill(context,x,y,w,h,palette::white,.12f);
    frame(context,x,y,w,h,palette::vanilla::controlEdge);
    centered(context,x,y,w,h,std::move(text),palette::text);
}
void drawDangerButton(MinecraftUIRenderContext& context, float x, float y, float w, float h, std::string text,
                      bool hovered, bool armed) {
    bool red = armed || hovered;
    box(context,x,y,w,h,hovered,armed ? palette::danger : palette::keyFill,red ? palette::dangerEdge : palette::keyEdge);
    centered(context,x,y,w,h,std::move(text),red && !armed ? palette::dangerText : palette::text);
}
void drawListHeadings(MinecraftUIRenderContext& context, ListColumns const& c, float top, std::string_view ownKey) {
    auto shown = translated("shape.columnShown");
    float shownW = std::max(c.shownWidth + 12, textWidth(context, shown));
    float limit = c.headingLimit(shownW);
    auto right = [&](float columnEnd, std::string const& text) {
        float end = std::min(columnEnd, limit), w = textWidth(context, text);
        label(context,end-w,top+2,w,text,palette::faint);
        return end - w;
    };
    float nameEnd = c.nameX + c.nameWidth;
    if (c.hasOwn() && !ownKey.empty()) nameEnd = std::min(nameEnd, right(c.ownX + c.ownWidth, translated(ownKey)) - ListColumns::gap);
    if (c.hasDistance()) nameEnd = std::min(nameEnd, right(c.distanceX + c.distanceWidth, translated("waypoint.columnDistance")) - ListColumns::gap);
    label(context,c.nameX,top+2,nameEnd-c.nameX,translated("shape.columnName"),palette::faint);
    if (c.shownWidth > 0) label(context,c.shownHeadingX(shownW),top+2,shownW,shown,palette::faint,Align::Center);
}
std::string listDistanceText(int x, int z, int dimension) {
    if (dimension != screen::playerDimension()) return screen::dimensionName(dimension);
    return translated("waypoint.meters", screen::horizontalDistanceTo(x, z));
}
std::string listDistanceText(int x, int y, int z, int dimension) {
    if (dimension != screen::playerDimension()) return screen::dimensionName(dimension);
    return translated("waypoint.meters", screen::distanceTo(x, y, z));
}
void drawSideHeading(MinecraftUIRenderContext& context, ShapesLayout const& l, ListColumns const& c, float y, sharing::Side side,
                     size_t count, bool folded, std::optional<bool> on, bool hovered) {
    constexpr std::array<std::string_view, 3> names{"waypoint.sideShared", "waypoint.sideMine", "waypoint.recentlyDeleted"};
    bool const lit = on.value_or(true);
    if (hovered) fill(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,palette::white,opacity::hover);
    fill(context,l.listLeft+1,y+ShapesLayout::rowHeight-1,l.rowWidth(),1,palette::white,opacity::rule);
    chevron(context,c.markX+1,y+5,!folded,lit ? palette::dim : palette::faint);
    auto const name = translated(names[static_cast<size_t>(side)]);
    float const nameX = c.markX + 10, nameW = textWidth(context, name);
    label(context,nameX,y+3,c.shownX-nameX-4,name,lit ? palette::text : palette::faint);
    label(context,nameX+nameW+4,y+3,30,std::to_string(count),palette::faint);
    if (on) toggleSwitch(context,c.shownX,y+(ShapesLayout::rowHeight-switchHeight)/2,*on);
}
void drawDeletedRow(MinecraftUIRenderContext& context, ListColumns const& c, float y, std::string name, std::string const& by, int daysAgo) {
    auto const aside = by + " · " + daysAgoText(daysAgo);
    float const end = c.shownX + c.shownWidth, room = end - c.nameX - sideIndent;
    float const asideW = std::min(textWidth(context, aside) + 2, room * .6f);
    label(context,c.nameX+sideIndent,y+3,room-asideW-4,std::move(name),palette::faint);
    label(context,end-asideW,y+3,asideW,aside,palette::faint,Align::Right);
}
std::string daysAgoText(int days) {
    return days <= 0 ? translated("waypoint.today") : days == 1 ? translated("waypoint.yesterday") : translated("waypoint.daysAgo", days);
}
std::string daysLeftText(int daysAgo) { return translated("waypoint.daysLeft", static_cast<int>(common::daysDeletedKept) - daysAgo); }
void drawFootprintGlyph(MinecraftUIRenderContext& context, float x, float cy, Rgb color, float alpha, bool shared) {
    if (shared) {
        for (size_t i = 0; i < shape::glyphFade.size(); ++i) {
            float const out = static_cast<float>(i) + 2;
            frame(context, x - out, cy - 3 - out, 7 + 2 * out, 6 + 2 * out, color, shape::glyphFade[i] * alpha);
        }
        frame(context, x - 1, cy - 4, 9, 8, palette::shade, opacity::edge * alpha);
    }
    fill(context, x, cy - 3, 7, 6, color, .16f * alpha);
    frame(context, x, cy - 3, 7, 6, color, alpha);
    for (float dx : {-1.f, 6.f})
        for (float dy : {-4.f, 2.f}) fill(context, x + dx, cy + dy, 2, 2, color, alpha);
}
void drawKindSquare(MinecraftUIRenderContext& context, float x, float cy, Rgb color, bool hollow, float size) {
    if (hollow) frame(context, x, cy - size / 2, size, size, color);
    else fill(context, x, cy - size / 2, size, size, color);
}
namespace {
constexpr float tagText = .8f;
}
float tagWidth(MinecraftUIRenderContext& context, std::string_view text) { return textWidthScaled(context, text, tagText) + 6; }
float drawTag(MinecraftUIRenderContext& context, float x, float y, std::string text, float maxWidth) {
    float w = std::min(tagWidth(context, text), maxWidth);
    if (w <= 6) return 0;
    frame(context, x, y, w, 10, palette::dim, .8f);
    labelScaled(context, x + 3, y + (10 - 8 * tagText) / 2 - 1 + boxTextInset(), w - 4, std::move(text), tagText, palette::dim);
    return w;
}
void drawSelectionPane(MinecraftUIRenderContext& context, SelectionPaneLayout const& pane, size_t count,
                       std::vector<SelectedName> const& names, std::function<void(size_t, float, float)> const& drawMark,
                       std::vector<BulkAction> const& actions, BulkArm const& arm, float pointerX, float pointerY,
                       size_t shown, float ownWidth, std::vector<bool> const& enabled, bool shared) {
    label(context,pane.x,pane.y+3,pane.countW > 0 ? pane.countW : pane.w,translated("list.selectedCount", count));
    shown = std::min(shown, count);
    auto const confirm = bulkDeleteLabel(count, true, shared);
    bool cut = false; // Delete is armed and its button holds only "Confirm".
    for (size_t i = 0; i < actions.size() && i < pane.buttonW.size(); ++i)
        if (irreversible(actions[i]) && arm.armed == actions[i]) cut = textWidth(context, confirm) > pane.buttonW[i] - 2;
    if (pane.summary) label(context,pane.x,pane.summaryY+2,pane.w,
        shared && cut ? confirm : translated("list.shownHidden", shown, count - shown),shared && cut ? palette::warning : palette::dim);
    auto const c = listColumns(pane.x - ListColumns::pad, pane.w + 2 * ListColumns::pad, ownWidth, 0);
    float y = pane.linesTop;
    for (size_t i = 0; i < names.size() && i < static_cast<size_t>(pane.fit.names); ++i, y += pane.lineHeight) {
        auto const& line = names[i];
        Rgb ink = line.faded ? palette::faint : palette::text;
        if (drawMark) drawMark(i, c.markX + 4, y + pane.lineHeight / 2);
        label(context,c.nameX,y+2,c.nameWidth,line.name,ink);
        if (c.hasDistance()) label(context,c.distanceX,y+2,c.distanceWidth,line.distance,palette::dim,Align::Right);
        if (c.hasOwn()) label(context,c.ownX,y+2,c.ownWidth,line.own,line.faded ? palette::faint : palette::dim,Align::Right);
    }
    if (pane.fit.more > 0) label(context,c.nameX,y+2,pane.w-(c.nameX-pane.x),translated("list.moreSelected", pane.fit.more),palette::faint);
    auto text = [&](BulkAction action) {
        switch (action) {
        case BulkAction::Show: return translated("list.showSelected");
        case BulkAction::Hide: return translated("list.hideSelected");
        case BulkAction::ShowInWorld: return translated("schematic.showInWorld");
        case BulkAction::IgnorePlaces: return translated("schematic.ignore.placeShort");
        case BulkAction::Unignore: return translated("schematic.ignore.stopShort");
        default: return std::string{};
        }
    };
    for (size_t i = 0; i < actions.size() && i < pane.buttonX.size(); ++i) {
        bool on = i >= enabled.size() || enabled[i];
        if (!on) {
            drawButton(context,pane.buttonX[i],pane.buttonsY,pane.buttonW[i],pane.buttonH,text(actions[i]),false,ButtonKind::Plain,false);
            continue;
        }
        bool over = pane.at(pointerX, pointerY) == static_cast<int>(i);
        bool armed = arm.armed == actions[i];
        if (irreversible(actions[i]))
            drawDangerButton(context,pane.buttonX[i],pane.buttonsY,pane.buttonW[i],pane.buttonH,
                armedLabel(context,bulkDeleteLabel(count,false,shared),confirm,armed,pane.buttonW[i]),over,armed);
        else drawButton(context,pane.buttonX[i],pane.buttonsY,pane.buttonW[i],pane.buttonH,text(actions[i]),over);
    }
}
std::string bulkDeleteLabel(size_t count, bool armed, bool shared) {
    if (!armed) return translated("list.deleteSelected");
    return shared ? translated("waypoint.confirmForAll") : confirmDelete(static_cast<int>(count));
}
std::string armedLabel(MinecraftUIRenderContext& context, std::string label, std::string confirm, bool armed, float width) {
    if (!armed) return label;
    // Inside the button's 1-unit edges.
    return armedText(label, confirm, translated("confirm.short"), armed, width - 2,
        [&](std::string_view text) { return textWidth(context, text); });
}
std::string armedLabel(std::string label, std::string confirm, bool armed) { return armed ? confirm : label; }
float armedWidth(MinecraftUIRenderContext& context, std::string_view label, std::string_view confirm, float padding) {
    return armedTextWidth(label, confirm, [&](std::string_view text) { return textWidth(context, text); }) + padding;
}
std::string confirmDelete(std::optional<int> count) {
    return count ? translated("confirm.deleteCount", *count) : translated("confirm.delete");
}
void drawPageHeading(MinecraftUIRenderContext& context, SettingsTable const& t, std::string_view section, std::string_view feature,
                     float backX, bool backHovered, std::string const& aside) {
    float asideWidth = aside.empty() ? 0 : textWidth(context, aside) + SettingsTable::gap;
    label(context,t.nameX,t.theadTop+2,backX-t.nameX-SettingsTable::gap-asideWidth,
        translated(section) + "  >  " + translated(feature),palette::faint);
    if (!aside.empty()) label(context,backX-asideWidth,t.theadTop+2,asideWidth-SettingsTable::gap,aside,palette::faint);
    drawButton(context,backX,t.theadTop,ShapesLayout::closeWidth,11,"< " + translated(section),backHovered);
    fill(context,t.tableLeft,t.rowsTop-1,t.tableWidth,1,palette::white,.14f);
}
void drawToolHeader(MinecraftUIRenderContext& context, ShapesLayout const& l, std::string const& showAll, bool showAllOn, bool docked,
                    bool overShowAll, bool overKeys, bool overDock) {
    float top = l.top + 4;
    label(context,l.drawAllX,l.drawAllY+1+boxTextInset(),l.drawAllWidth-switchWidth-4,showAll,overShowAll ? palette::text : palette::dim,Align::Right);
    toggleSwitch(context,l.drawAllX+l.drawAllWidth-switchWidth,l.drawAllY+2,showAllOn);
    label(context,l.keysX,top+1+boxTextInset(),ShapesLayout::keysWidth,translated("shape.keys"),overKeys ? palette::text : palette::accent,Align::Center);
    fill(context,l.keysX+6,top+11,ShapesLayout::keysWidth-12,1,palette::accent,overKeys ? 1.f : .5f);
    drawButton(context,l.dockX,top,ShapesLayout::dockWidth,12,translated(docked ? "shape.undock" : "shape.dock"),overDock);
}
void drawDockedFrame(MinecraftUIRenderContext& context, ShapesLayout const& l, std::string const& title, std::string const& close,
                     bool closeHover) {
    panel(context,l.left,l.top,l.width,l.height,opacity::screen);
    frame(context,l.left,l.top,l.width,l.height,palette::white,.14f);
    label(context,l.left+ShapesLayout::pad,l.top+6,l.dockedTitleWidth(),title);
    drawButton(context,l.closeX,l.top+4,ShapesLayout::closeWidth,12,close,closeHover);
    fill(context,l.left,l.top+ShapesLayout::headerHeight-1,l.width,1,palette::white,.14f);
}
void drawTipBox(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool warns) {
    context.flushText(0, std::nullopt);
    fill(context,x,y,w,h,palette::panel,opacity::floating);
    frame(context,x,y,w,h,warns ? palette::warning : palette::keyEdge);
}
void drawNotice(MinecraftUIRenderContext& context, float centerX, float y, float maxWidth, std::string const& text, bool warns,
                bool overWorld) {
    float w = std::min(maxWidth, textWidth(context, text) + 12), x = centerX - w / 2;
    fill(context,x,y,w,12,palette::panel,overWorld ? opacity::screen : opacity::floating);
    frame(context,x,y,w,12,warns ? palette::warning : palette::keyEdge);
    label(context,x,y+1+boxTextInset()-1,w,text,warns ? palette::warning : palette::text,Align::Center);
}
NoticeButton drawNotice(MinecraftUIRenderContext& context, float centerX, float y, float maxWidth, std::string const& text,
                        std::string const& button, float pointerX, float pointerY, bool overWorld) {
    constexpr float h = 15, buttonH = 11;
    float bw = textWidth(context, button) + 8;
    float w = std::min(maxWidth, textWidth(context, text) + bw + 16), x = centerX - w / 2;
    fill(context,x,y,w,h,palette::panel,overWorld ? opacity::screen : opacity::floating);
    frame(context,x,y,w,h,palette::keyEdge);
    label(context,x+6,y+2+boxTextInset(),std::max(1.f,w-bw-14),text,palette::text);
    NoticeButton b{x + w - bw - 2, y + 2, bw, buttonH};
    bool over = pointerX >= b.x && pointerY >= b.y && pointerX < b.x + b.w && pointerY < b.y + b.h;
    drawButton(context,b.x,b.y,b.w,b.h,button,over);
    return b;
}
void drawDockedTooShort(MinecraftUIRenderContext& context, ShapesLayout const& l, float pointerX, float pointerY) {
    drawButton(context,l.dockX,l.top+4,ShapesLayout::dockWidth,12,translated("shape.undock"),
        l.hit(pointerX, pointerY).zone == ShapesLayout::Zone::Dock);
    float pad = ShapesLayout::pad;
    paragraph(context,l.left+pad,l.top+ShapesLayout::headerHeight+6,l.width-2*pad,translated("smallWindow"),3,palette::faint);
}
void drawShapeStepper(MinecraftUIRenderContext& context, ShapesLayout const& l, float y, bool numeric, std::string text,
                      NumberInput const* editing, float pointerX, float pointerY) {
    drawStepperBox(context, l.stepperX(), y, l.stepperWidth(), numeric, std::move(text), editing, pointerX, pointerY);
}
void drawStepper(MinecraftUIRenderContext& context, float x, float top, float w, float h, bool numeric, std::string text,
                 StepperLook const& look) {
    float aw = look.cell, textY = top + (h - 10) / 2 + boxTextInset();
    Rgb ink = look.warn ? palette::warning : look.dimValue ? palette::faint : look.ink;
    if (onWindow()) {
        // On the game's window: two raised end buttons and the value in a cell of the slots' grey, white.
        namespace v = palette::vanilla;
        int hotEnd = look.hot;
        if (!hotEnd && look.pointerY >= top && look.pointerY < top + h) {
            if (look.pointerX >= x && look.pointerX < x + aw) hotEnd = -1;
            else if (look.pointerX >= x + w - aw && look.pointerX < x + w) hotEnd = 1;
        }
        fill(context,x+aw,top,w-2*aw,h,v::slot);
        frame(context,x+aw-1,top,w-2*aw+2,h,look.editing ? palette::accent : look.warn ? palette::warning : v::controlEdge);
        for (int side = 0; side < 2; ++side) {
            float cx = side ? x + w - aw : x;
            bool enabled = side ? look.highEnabled : look.lowEnabled;
            raisedBox(context,cx,top,aw,h,v::window,v::windowLight,v::buttonShadow);
            if (enabled && hotEnd == (side ? 1 : -1)) fill(context,cx+1,top+1,aw-2,h-2,palette::white,.3f);
            Rgb mark = enabled ? v::windowInk : v::windowFaint;
            if (numeric) labelScaled(context,cx,textY-1,aw,side ? "+" : "-",1.f,mark,Align::Center,false);
            else arrow(context,cx+std::floor((aw-3)/2),top+std::floor((h-5)/2),side == 0,mark);
        }
        if (look.editing) drawEditField(context,x+aw+1,top+(h-12)/2,12,w-2*aw-2,*look.editing,Align::Center,ink);
        else label(context,x+aw+1,textY,w-2*aw-2,std::move(text),look.dimValue ? v::windowFaint : ink,Align::Center);
        return;
    }
    int hot = look.hot;
    if (!hot && look.pointerY >= top && look.pointerY < top + h) {
        if (look.pointerX >= x && look.pointerX < x + aw) hot = -1;
        else if (look.pointerX >= x + w - aw && look.pointerX < x + w) hot = 1;
    }
    for (int side = 0; side < 2; ++side) {
        float cx = side ? x + w - aw : x;
        bool enabled = side ? look.highEnabled : look.lowEnabled;
        fill(context,cx,top,aw,h,palette::keyFill);
        if (enabled && hot == (side ? 1 : -1)) fill(context,cx,top,aw,h,palette::white,.1f);
        Rgb mark = !enabled ? palette::faint : hot == (side ? 1 : -1) ? palette::text : palette::dim;
        if (numeric) label(context,cx,textY,aw,side ? "+" : "-",mark,Align::Center);
        else arrow(context,cx+std::floor((aw-3)/2),top+std::floor((h-5)/2),side == 0,mark);
    }
    if (look.backed) fill(context,x+aw,top,w-2*aw,h,palette::panel);
    frame(context,x,top,w,h,look.editing ? palette::accent : look.warn ? palette::warning : palette::keyEdge);
    // The typed text stands where the value did, whatever the box's height: the field lays its line out for 12 units.
    if (look.editing) drawEditField(context,x+aw+1,top+(h-12)/2,12,w-2*aw-2,*look.editing,Align::Center,ink);
    else label(context,x+aw+1,textY,w-2*aw-2,std::move(text),ink,Align::Center);
}
void drawStepperBox(MinecraftUIRenderContext& context, float x, float y, float w, bool numeric, std::string text, NumberInput const* editing,
                    float pointerX, float pointerY) {
    drawStepper(context,x,y+1,w,ShapesLayout::rowHeight-2,numeric,std::move(text),
        {.editing = editing, .pointerX = pointerX, .pointerY = pointerY});
}
namespace {
// Where the field being edited was drawn last, for clicks (L-172).
struct EditFieldPlace {
    TextEdit const* field = nullptr;
    float x = 0, top = 0, width = 0, height = 0, origin = 0;
    std::size_t start = 0;
} lastField;
}
void drawFieldBox(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool editing) {
    fill(context,x,y,w,h,palette::shade,opacity::field);
    frame(context,x,y,w,h,editing ? palette::accent : palette::keyEdge);
}
void drawWindowFieldBox(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool editing, bool hot) {
    sunkFace(context,x,y,w,h,true,true);
    if (editing) frame(context,x,y,w,h,palette::accentDeep);
    else if (hot) fill(context,x + 1,y + 1,w - 2,h - 2,palette::white,.25f);
}
float windowTagWidth(MinecraftUIRenderContext& context, std::string const& text, float room) {
    return std::min(room, textWidthScaled(context, text, .75f) + 6);
}
void drawWindowTag(MinecraftUIRenderContext& context, float x, float y, float w, std::string text, bool chosen, bool hot) {
    if (hot) fill(context,x,y,w,windowTagHeight,palette::white,.2f);
    labelScaled(context,x + 3,y + 1.5f,w - 6,std::move(text),.75f,chosen ? palette::vanilla::windowInk : palette::vanilla::windowFaint,Align::Left,false);
}
void drawTextField(MinecraftUIRenderContext& context, float x, float y, float w, float h, bool editing, TextEdit const* input,
                   std::string const& text, std::string const& placeholder, float inset, Align align, bool centred) {
    drawFieldBox(context,x,y,w,h,editing);
    float const shift = centred ? std::max(0.f, std::floor((h - 12) / 2)) : 0.f;
    float textX = x + inset, textW = w - inset - 4;
    float textY = y + shift + 1 + boxTextInset(); // where drawEditField puts typed text, so clicking does not move it
    if (editing && input) {
        if (input->value().empty() && !placeholder.empty()) label(context,textX,textY,textW,placeholder,palette::faint,align);
        drawEditField(context,textX,y + shift,h - 2 * shift,textW,*input,align);
    } else if (text.empty()) label(context,textX,textY,textW,placeholder,palette::faint,align);
    else label(context,textX,textY,textW,text,palette::text,align);
}
void caretBar(MinecraftUIRenderContext& context, float x, float top, float height, Rgb color) {
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (ms / 530 % 2 == 0) fill(context, x - 1, top + 2, 1, height - 4, color);
}
void drawEditField(MinecraftUIRenderContext& context, float x, float top, float height, float width, TextEdit const& input,
                   Align align, Rgb color, bool shadow) {
    auto const& value = input.value();
    float room = width - 3;
    // Long text scrolls so the caret stays in the field.
    std::size_t start = 0, caret = input.selectedAll() ? value.size() : input.caret();
    while (start < caret && textWidth(context, std::string_view(value).substr(start, caret - start)) > room) {
        ++start;
        while (start < value.size() && (static_cast<unsigned char>(value[start]) & 0xc0) == 0x80) ++start;
    }
    std::string shown = value.substr(start);
    float shownWidth = std::min(textWidth(context, shown), room);
    float origin = align == Align::Center ? x + std::max(0.f, (width - shownWidth) / 2)
                 : align == Align::Right ? x + std::max(0.f, room - shownWidth) : x;
    float markTop = top + 2, markHeight = height - 4;
    if (input.selectedAll() && !value.empty()) fill(context, origin - 1, markTop, shownWidth + 2, markHeight, palette::accentDeep);
    // Selected, the text stays light on the accent whatever the field's own color.
    bool const marked = input.selectedAll() && !value.empty();
    labelScaled(context, origin, top + 1 + boxTextInset(), width - (origin - x), shown, 1.f, marked ? palette::text : color, Align::Left, shadow || marked);
    // Each glyph's advance ends in a blank spacing column: the bar goes
    // there, not onto the next glyph (a "t" hid it, 2026-10-13).
    if (!input.selectedAll())
        caretBar(context, origin + std::min(textWidth(context, std::string_view(value).substr(start, caret - start)), room), top, height, color);
    lastField = {&input, x, top, width, height, origin, start};
}
bool placeCaret(MinecraftUIRenderContext& context, TextEdit& field, float x, float y) {
    auto const& place = lastField;
    if (place.field != &field || x < place.x || x > place.x + place.width || y < place.top || y > place.top + place.height) return false;
    auto const& value = field.value();
    std::size_t best = place.start;
    float bestDistance = std::abs(x - place.origin);
    for (std::size_t at = place.start; at < value.size();) {
        ++at;
        while (at < value.size() && (static_cast<unsigned char>(value[at]) & 0xc0) == 0x80) ++at;
        float distance = std::abs(x - (place.origin + textWidth(context, std::string_view(value).substr(place.start, at - place.start))));
        if (distance < bestDistance) { best = at; bestDistance = distance; }
    }
    field.place(best);
    return true;
}
void forgetEditField() { lastField = {}; }
std::string amountText(std::uint64_t count, int maxStack) {
    auto a = amountOf(count, maxStack);
    std::vector<std::string> parts;
    if (a.chests) parts.push_back(translated(a.chests == 1 ? "amount.chest" : "amount.chests", a.chests));
    if (a.stacks) parts.push_back(translated(a.stacks == 1 ? "amount.stack" : "amount.stacks", a.stacks));
    if (a.items || parts.empty()) parts.push_back(std::to_string(a.items));
    std::string out;
    for (auto const& part : parts) out += (out.empty() ? "" : " + ") + part;
    return out;
}
void listScrollbar(MinecraftUIRenderContext& context, float x, float top, float track, int count, int visible, int& first, float pointerX,
                   float pointerY, bool& pressed, bool held) {
    int const last = std::max(0, count - visible);
    first = std::clamp(first, 0, last);
    if (scroll_drag::holding(&first) && !held) scroll_drag::release();
    auto bar = rowScrollBar(x, top, track, count, visible, first);
    if (!bar.scrolls()) { if (scroll_drag::holding(&first)) scroll_drag::release(); return; }
    if (pressed && held && scroll_drag::press(bar, pointerX, pointerY, scroll_drag::firstRow(first), &first)) pressed = false;
    else if (scroll_drag::holding(&first)) scroll_drag::follow(pointerY);
    first = std::clamp(first, 0, last);
    bar = rowScrollBar(x, top, track, count, visible, first);
    drawScrollbar(context, bar.x, bar.top, bar.track, bar.thumbTop(), bar.thumb, scroll_drag::holding(&first) || bar.hit(pointerX, pointerY));
}
void drawScrollbar(MinecraftUIRenderContext& context, float x, float top, float track, float thumbTop, float thumb, bool hot) {
    if (onWindow()) {
        // On the game's window (L-370): a track sunk as a slot, a thumb raised as a button, apart from the window's
        // edge, where a thin dark line was lost in its shadow.
        // Whole units, as the slots' edges are (L-369): a track six wide, a thumb four wide inside it.
        namespace v = palette::vanilla;
        float const tx = std::floor(x) - 2, ty = std::floor(top), th = std::floor(track);
        fill(context, tx, ty, 6, th, v::slot);
        fill(context, tx, ty, 6, 1, v::slotDark);
        fill(context, tx, ty, 1, th, v::slotDark);
        fill(context, tx, ty + th - 1, 6, 1, v::slotLight);
        fill(context, tx + 5, ty, 1, th, v::slotLight);
        if (th < 8) return;
        float const mh = std::clamp(std::floor(thumb) - 2, 4.f, th - 2), my = std::clamp(std::floor(thumbTop) + 1, ty + 1, ty + th - 1 - mh);
        fill(context, tx + 1, my, 4, mh, v::window);
        fill(context, tx + 1, my, 3, 1, v::windowLight);
        fill(context, tx + 1, my, 1, mh - 1, v::windowLight);
        fill(context, tx + 1, my + mh - 1, 4, 1, v::buttonShadow);
        fill(context, tx + 4, my, 1, mh, v::buttonShadow);
        if (hot) fill(context, tx + 2, my + 1, 2, mh - 2, palette::white, .35f);
        return;
    }
    fill(context,x,top,2,track,palette::white,.08f);
    fill(context,x,thumbTop,2,thumb,hot ? palette::dim : palette::keyEdge);
}
void drawContentsPopover(MinecraftUIRenderContext& context, hud_editor::ContentsLayout const& layout,
                         std::vector<std::string> const& names, std::vector<bool> const& on, float pointerX, float pointerY,
                         bool scrollHot, std::string const& link) {
    auto const& b = layout.box;
    panel(context, b.x, b.y, b.w, b.h, opacity::screen);
    frame(context, b.x, b.y, b.w, b.h, palette::keyEdge);
    auto triangle = [&](hud_editor::Point at, bool up, Rgb color) {
        for (int i = 0; i < 3; ++i) fill(context, at.x + 2 - i, up ? at.y + i : at.y + 2 - i, 1 + 2 * i, 1, color);
    };
    for (auto const& row : layout.rows) {
        auto i = static_cast<size_t>(row.index);
        if (i >= names.size() || i >= on.size() || names[i].empty()) continue;
        if (row.row.contains(pointerX, pointerY)) fill(context, row.row.x, row.row.y, row.row.w, row.row.h, palette::white, opacity::hover);
        toggleSwitch(context, row.switchAt.x, row.switchAt.y, on[i]);
        label(context, row.labelAt.x, row.labelAt.y, row.labelWidth, names[i], palette::text);
        if (row.up) triangle(row.upAt, true, row.canUp ? palette::dim : palette::off);
        if (row.down) triangle(row.downAt, false, row.canDown ? palette::dim : palette::off);
    }
    if (auto const& t = layout.track) {
        auto thumb = hud_editor::scrollThumb(t->top, t->track, layout.count, layout.visible, layout.first);
        bool over = pointerX >= t->x + 1 - barReach && pointerX < t->x + 5 && pointerY >= t->top && pointerY < t->top + t->track;
        drawScrollbar(context, t->x + 1, t->top, t->track, thumb.top, thumb.h, scrollHot || over);
    }
    if (layout.rule) fill(context, b.x + 1, *layout.rule, b.w - 2, 1, palette::white, .14f);
    auto const& l = layout.link;
    if (l.contains(pointerX, pointerY)) fill(context, l.x, l.y, l.w, l.h, palette::white, opacity::hover);
    label(context, l.x + 4, l.y + 1, l.w - 8, link, palette::accent);
}
void drawLookPopover(MinecraftUIRenderContext& context, hud_editor::Box box, std::vector<LookPopoverRow> const& rows,
                     float pointerX, float pointerY) {
    panel(context, box.x, box.y, box.w, box.h, opacity::screen);
    frame(context, box.x, box.y, box.w, box.h, palette::keyEdge);
    for (auto const& r : rows) {
        auto const& item = r.item;
        if (item.row.contains(pointerX, pointerY)) fill(context, item.row.x, item.row.y, item.row.w, item.row.h, palette::white, opacity::hover);
        if (item.kind == hud_editor::LookRow::Background) {
            label(context, item.labelAt.x, item.labelAt.y, item.labelWidth, r.name, palette::text);
            drawStepper(context, item.stepper.x, item.stepper.y, item.stepper.w, item.stepper.h, false, r.value,
                        {.cell = hud_editor::lookCell, .pointerX = pointerX, .pointerY = pointerY});
        } else {
            toggleSwitch(context, item.switchAt.x, item.switchAt.y, r.on);
            label(context, item.labelAt.x, item.labelAt.y, item.labelWidth, r.name, palette::text);
        }
    }
}
void drawListScrollbar(MinecraftUIRenderContext& context, ShapesLayout const& l, bool hot) {
    if (l.listCount <= l.listVisible) return;
    auto bar = l.scrollBar();
    drawScrollbar(context,bar.x,bar.top,bar.track,bar.thumbTop(),bar.thumb,hot);
}
void drawEditorFrame(MinecraftUIRenderContext& context, ShapesLayout const& l, bool hot) {
    if (l.fieldCount <= 0) return;
    if (!l.picking) fill(context,l.detailLeft,l.fieldsTop-2,l.detailWidth,1,palette::white,opacity::rule);
    if (auto const bar = l.fieldBar(); bar.scrolls()) drawScrollbar(context,bar.x,bar.top,bar.track,bar.thumbTop(),bar.thumb,hot);
}
}
