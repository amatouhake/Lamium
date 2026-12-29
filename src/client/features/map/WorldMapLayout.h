#pragma once
#include "features/map/MapMarks.h"
#include "features/map/WorldMapView.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace lamium::map::world_layout {
// The world map controls' rectangles and hit list. Pure; WorldMap.cpp draws
// from these rectangles and only adds hit entries in the order the layers are
// drawn, since later entries take the cursor.

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
};
inline constexpr bool contains(Rect rect, float x, float y) {
    return x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h;
}
inline constexpr Rect inflated(Rect rect, float by) {
    return {rect.x - by, rect.y - by, rect.w + 2 * by, rect.h + 2 * by};
}

enum class Target {
    None, Overworld, Nether, End,
    OtherDimensions, OtherPanel, OtherDimension, // "+N", its panel, and a custom dimension's tab or row (L-445).
    CaveButton, CavePanel, CaveToggle, BroadToggle, HeightDown, HeightUp, HeightField, MatchHeight,
    Center, Recording, Settings, Waypoints, Close, Menu,
    LayerWaypoints, LayerSchematics, LayerShapes, // The layer switches (L-146).
    InfoButton, InfoPanel, InfoSlime, InfoRadar, InfoSimulated, InfoShared, // The Information button and its panel (L-297, L-490, L-508).
    ShareMap, AskBox, AskBefore, AskButton, // The Share switch in the bottom bar and the box it opens (L-508).
    NoticeFolder, // The saved image notice's Open folder (L-462).
    AreaPlate, AreaSave, AreaShare, // The chosen area's size plate and its buttons (L-462, L-508).
    // The side panel: its background, header buttons, list and editor.
    Panel, PanelAdd, PanelClose, Row, RowVisible, Name, Step, Coordinate, MoveHere, Teleport, Temporary, Swatch, Delete, OpenScreen,
    PanelKind, PanelKindItem, // The list's layer menu (L-204) and its items.
    Bulk, // A button of the selection pane shown while several rows are selected (L-190).
    Heading, // A kind's heading in the "All" list, which folds it (L-489).
    HeadingSwitch, Share // A side's switch in its heading, and Share or Copy to mine (L-502).
};
struct Hit {
    float x, y, w, h;
    Target target;
    int item = -1;
    MarkKey mark{}; // List rows and their switches: the entry they stand for.
};
inline constexpr Hit hit(Rect rect, Target target, int item = -1, MarkKey mark = {}) {
    return {rect.x, rect.y, rect.w, rect.h, target, item, mark};
}
inline Hit const* hitAt(std::vector<Hit> const& hits, float x, float y) {
    // Later entries are drawn on top.
    for (auto it = hits.rbegin(); it != hits.rend(); ++it)
        if (contains({it->x, it->y, it->w, it->h}, x, y)) return &*it;
    return nullptr;
}

// The top bar's adaptive form. 2: one row with named switches, 1: one row of
// symbols, 0: switches on a second row, -1 when even that does not fit.
inline int topBarShape(float screenW, float brandW, float dimensionsW, float extraW, float reserveW,
                       float rightW, float namedW, float iconsW) {
    auto fit = [&](float width) { return 4 + brandW + dimensionsW + extraW + reserveW + 8 + width + 8 + rightW + 4 <= screenW; };
    return fit(namedW) ? 2 : fit(iconsW) ? 1 : fit(-8) ? 0 : -1;
}
struct TopBarForm {
    bool compact = false, oneRow = true;
    float switchesW = 0;
};
inline TopBarForm topBarForm(float screenW, float brandW, float dimensionsW, float terrainW,
                             float rightW, float namedW, float iconsW) {
    auto fits = [&](float width) { return 4 + brandW + dimensionsW + terrainW + 8 + width + 8 + rightW + 4 <= screenW; };
    bool const namedFits = fits(namedW), iconFits = fits(iconsW);
    TopBarForm out{!namedFits, namedFits || iconFits, namedFits ? namedW : iconsW};
    if (!out.oneRow) {
        // The switches alone move to a second row; keep their names if they
        // fit there, otherwise use the symbols.
        out.compact = 4 + namedW > screenW;
        out.switchesW = out.compact ? iconsW : namedW;
    }
    return out;
}
// Rectangles of the top bar's controls after its widths and form are known.
// `tabWidths` is in draw order: the three vanilla dimensions, then custom ones.
struct TopBarInput {
    float screenW = 0, brandW = 0;
    std::vector<float> tabWidths;
    bool more = false;
    float moreWidth = 0, moreGap = 0;
    bool terrain = false;
    float terrainWidth = 0;
    float closeW = 0, centerW = 0, waypointsW = 0;
    std::array<float, 3> switchWidths{};
    float infoW = 0, switchesW = 0;
    bool compact = false, oneRow = true;
    float buttonH = 0, rowH = 0;
};
struct TopBarLayout {
    float top = 0;
    float brandX = 4, brandY = 2;
    std::vector<Rect> tabs;
    std::optional<Rect> more, terrain;
    Rect close, waypoints, center;
    std::array<Rect, 3> switches{};
    Rect info;
};
inline TopBarLayout topBar(TopBarInput const& in) {
    TopBarLayout out;
    out.top = in.oneRow ? in.rowH : 2 * in.rowH;
    float x = 4 + in.brandW, y = 2;
    for (float width : in.tabWidths) {
        out.tabs.push_back({x, y, width, in.buttonH});
        x += width;
    }
    if (in.more) {
        x += in.moreGap;
        out.more = Rect{x, y, in.moreWidth, in.buttonH};
        x += in.moreWidth;
    }
    x += 8;
    if (in.terrain) out.terrain = Rect{x, y, in.terrainWidth, in.buttonH};
    float right = in.screenW - 4 - in.closeW;
    out.close = {right, 2, in.closeW, in.buttonH};
    right -= 3 + in.waypointsW;
    out.waypoints = {right, 2, in.waypointsW, in.buttonH};
    right -= 3 + in.centerW;
    out.center = {right, 2, in.centerW, in.buttonH};
    if (in.oneRow) { x = right - 8 - in.switchesW; y = 2; }
    else { x = 4; y = in.rowH + 2; }
    for (size_t i = 0; i < 3; ++i) {
        out.switches[i] = {x, y, in.switchWidths[i], in.buttonH};
        x += in.switchWidths[i] - 1;
    }
    out.info = {x + 4, y, in.infoW, in.buttonH};
    return out;
}

// A small popup under its button: aligned with it, kept on screen beside the
// side panel. The terrain panel also keeps its bottom out of the bottom bar.
inline Rect popupPanel(Rect anchor, float screenW, float screenH, float panelWidth, float topBar, float bottomBar,
                       float width, float height, bool clampBottom) {
    float available = screenW - panelWidth - 3;
    float left = std::clamp(anchor.x, 3.f, std::max(3.f, available - width));
    float top = std::max(anchor.y + anchor.h + 1, topBar + 1);
    if (clampBottom && top + height > screenH - bottomBar) top = std::max(topBar + 1.f, screenH - bottomBar - height);
    return {left, top, width, height};
}
// One row inside a popup panel, counted from the panel's top.
inline Rect panelRow(Rect panel, float topPad, float rowH, size_t index, float sideInset = 0, float heightTrim = 0) {
    return {panel.x + sideInset, panel.y + topPad + static_cast<float>(index) * rowH,
            panel.w - 2 * sideInset, rowH - heightTrim};
}

// The side panel docked at the right, 30% of the screen within its bounds.
inline Rect sidePanel(float screenW, float top, float bottom) {
    float width = std::clamp(screenW * .3f, 124.f, 160.f);
    return {screenW - width, top, width, bottom - top};
}
// A switch at the panel's right edge; its hit rect is one unit wider on each side.
inline Rect switchHit(float switchX, float rowY, float rowH, float switchWidth) {
    return {switchX - 1, rowY, switchWidth + 2, rowH};
}
// The recording switch's hit rect reaches two units around its text and switch.
inline Rect recordingHit(float x, float y, float width, float barHeight) {
    return {x - 2, y + 1, width + 4, barHeight - 1};
}
// The link to the map's settings after the Record switch (L-487): a thin line, then its text. The room it
// takes ends at `right`; presses stay clear of the switch's.
struct SettingsLink { float ruleX = 0, textX = 0, width = 0; Rect hit; };
inline SettingsLink settingsLink(float right, float top, float textWidth, float barHeight) {
    float const width = textWidth + 5, x = right - width;
    return {x, x + 5, width, {x + 1, top + 1, width + 2, barHeight - 1}};
}
// A stepper's two end cells and the value field between them.
struct StepperHits {
    Rect down, up, field;
};
inline StepperHits stepperHits(float x, float y, float width, float cell, float height) {
    return {{x, y, cell, height}, {x + width - cell, y, cell, height}, {x + cell, y, width - 2 * cell, height}};
}

// The terrain panel's interactive rows. The label rows are returned too, so
// the drawing does not keep a second copy of the same arithmetic.
struct CaveLayout {
    Rect panel;
    float x = 0;
    float titleY = 0, caveRowY = 0, broadRowY = 0, dividerY = 0, heightRowY = 0, matchY = 0;
    std::optional<Rect> caveToggle, broadToggle, matchHeight;
    StepperHits height{};
    float heightX = 0, heightY = 0;
};
inline CaveLayout cavePanel(Rect panel, bool cave, bool fixedCave, bool editingHeight, bool matchEnabled,
                            float switchWidth, float switchHeight, float stepperCell, float stepperWidth, float stepperHeight) {
    CaveLayout out;
    out.panel = panel;
    float x = panel.x + 5, y = panel.y + 4;
    out.x = x;
    out.titleY = y;
    y += 10;
    out.caveRowY = y;
    if (!fixedCave) out.caveToggle = Rect{x + 54, y + 4, switchWidth, switchHeight};
    y += 18;
    if (cave) {
        out.broadRowY = y;
        out.broadToggle = Rect{x + 54, y + 4, switchWidth, switchHeight};
        y += 18;
        out.dividerY = y;
        y += 4;
        out.heightRowY = y;
        out.heightX = x + 54;
        out.heightY = y;
        out.height = stepperHits(out.heightX, y, stepperWidth, stepperCell, stepperHeight);
        if (editingHeight) out.height.field = {};
        y += 18;
        out.matchY = y;
        if (matchEnabled) out.matchHeight = Rect{x, y, panel.w - 10, 15};
    } else {
        out.broadRowY = y;
    }
    return out;
}

// The chosen area's size plate: below the area while it fits before the
// bottom bar, otherwise inside its bottom edge; clamped beside the side panel.
inline Rect areaPlate(float areaX, float areaY, float areaH, float plateW, float plateH,
                      float screenW, float screenH, float panelWidth, float topBar, float bottomBar) {
    float top = topBar + 2, bottom = screenH - bottomBar - 2;
    float x = areaX, y = areaY + areaH + 3;
    if (y + plateH > bottom) {
        x = areaX + 2;
        y = std::max(top, std::min(areaY + areaH, bottom) - 2 - plateH);
    }
    x = std::clamp(x, 2.f, std::max(2.f, screenW - panelWidth - plateW - 2));
    return {x, y, plateW, plateH};
}

// The chosen area's plate: its size, then its buttons in the same row, or in a second one where they do
// not fit within `room`. From the plate's own corner.
struct AreaRow {
    float width = 0, height = 0;
    std::vector<Rect> buttons;
};
inline AreaRow areaRow(float textW, std::vector<float> const& buttonW, float room, float pad, float rowH, float buttonH) {
    constexpr float gap = 3;
    float buttons = -gap;
    for (float w : buttonW) buttons += w + gap;
    AreaRow out;
    out.width = pad + textW + 6 + buttons + 2;
    bool const second = out.width > room;
    if (second) out.width = std::max(textW, buttons) + 2 * pad;
    out.height = second ? 2 * rowH - 2 : rowH;
    float x = second ? pad : out.width - buttons - 2;
    for (float w : buttonW) {
        out.buttons.push_back({x, second ? rowH : 2.f, w, buttonH});
        x += w + gap;
    }
    return out;
}
// The box above the bottom bar that asks when sharing the map is turned on or off (L-508): lines of text,
// a row with a switch, and its buttons, one under the other where they do not fit beside each other.
struct AskLayout {
    Rect box;
    float textX = 0, textY = 0;
    std::optional<Rect> check;
    std::vector<Rect> buttons;
};
inline constexpr float askPad = 6, askLine = 11, askCheck = 16, askButton = 12;
inline AskLayout askBox(float left, float right, float bottom, std::vector<float> const& lineW, std::optional<float> checkW,
                        std::vector<float> const& buttonW) {
    constexpr float gap = 3;
    float inner = checkW.value_or(0), row = -gap;
    for (float w : lineW) inner = std::max(inner, w);
    for (float w : buttonW) row += w + gap;
    bool const stacked = row + 2 * askPad > right - left;
    for (float w : buttonW) inner = std::max(inner, stacked ? w : row);
    float const n = static_cast<float>(buttonW.size());
    float const h = 2 * askPad + static_cast<float>(lineW.size()) * askLine + (checkW ? askCheck : 0) + gap
        + (stacked ? n * askButton + (n - 1) * gap : askButton);
    AskLayout out;
    float const w = inner + 2 * askPad;
    out.box = {std::max(left, right - w), bottom - h, w, h};
    out.textX = out.box.x + askPad;
    out.textY = out.box.y + askPad;
    float y = out.textY + static_cast<float>(lineW.size()) * askLine;
    if (checkW) {
        out.check = Rect{out.textX, y, inner, 14};
        y += askCheck;
    }
    float x = out.textX;
    y += gap;
    for (float each : buttonW) {
        out.buttons.push_back({x, y, each, askButton});
        if (stacked) y += askButton + gap;
        else x += each + gap;
    }
    return out;
}

// A popup menu snapped to whole screen pixels. `lineBefore` is one entry per
// row; the rows are the full menu width and take clicks in the frame.
struct MenuLayout {
    Rect frame;
    std::vector<Rect> rows;
};
inline MenuLayout contextMenu(float x, float y, float width, float height, float screenW, float screenH,
                              float bottomBar, double pixelsPerUnit, std::vector<bool> const& lineBefore) {
    x = std::min(x, screenW - width - 2);
    y = std::min(y, screenH - bottomBar - height - 2);
    auto snap = [&](float units) { return static_cast<float>(snapToPixel(units, pixelsPerUnit)); };
    float right = snap(x + width), bottom = snap(y + height);
    x = snap(x);
    y = snap(y);
    width = right - x;
    height = bottom - y;
    MenuLayout out;
    out.frame = {x, y, width, height};
    float rowY = y + 10;
    for (bool line : lineBefore) {
        if (line) rowY += 1;
        out.rows.push_back({x, rowY, width, 11});
        rowY += 11;
    }
    return out;
}
// The layer menu under the side panel's header: rows begin one unit into it.
inline Rect menuRow(Rect frame, float rowH, size_t index) {
    return {frame.x, frame.y + 1 + static_cast<float>(index) * rowH, frame.w, rowH};
}
// The layer menu (L-489): "All" first, then the three layers.
// `index` counts the drawn rows from the top.
inline constexpr float kindMenuHeight(float rowH) { return 4 * rowH + 2; }
inline Rect kindMenuRow(Rect frame, float rowH, size_t index) {
    return {frame.x, frame.y + 1 + static_cast<float>(index) * rowH, frame.w, rowH};
}
// The list value each drawn row of the layer menu stands for.
inline constexpr std::array<int, 4> kindMenuOrder{allKinds, 0, 1, 2};

// ---- The side panel's list (L-489) ----
// Rows under "All"'s headings are indented this far; the headings are not.
inline constexpr float allRowIndent = 4;
// One line of the list: a group's heading or a row, counted within its
// group's rows, nearest first.
struct ListLine {
    bool heading = false;
    int kind = 0; // The group
    int row = -1;
    friend bool operator==(ListLine const&, ListLine const&) = default;
};
// The list's groups: the three kinds, each with what is shared and one's own
// together, and each kind's two sides (docs/SHARED-WAYPOINTS.md).
inline constexpr int listGroups = 9;
inline constexpr int sideGroup(int kind, bool shared) { return 3 + 2 * kind + (shared ? 0 : 1); }
inline constexpr bool isSide(int group) { return group >= 3; }
inline constexpr bool sharedSide(int group) { return isSide(group) && (group - 3) % 2 == 0; }
inline constexpr int groupKind(int group) { return isSide(group) ? (group - 3) / 2 : group; }
// The groups listed, in order: all kinds, one kind, or with `split` its two sides.
inline std::vector<int> shownGroups(int shown, bool split) {
    if (shown == allKinds) return {0, 1, 2};
    int const kind = clampListKind(shown);
    if (split) return {sideGroup(kind, true), sideGroup(kind, false)};
    return {kind};
}
// "All": the kinds that have rows, each under its heading, a folded one with
// its heading alone. One kind: its rows, or where it is shared its two sides
// under headings, which stand without rows too.
inline std::vector<ListLine> listLines(std::array<int, listGroups> counts, int shown, std::array<bool, listGroups> folded,
                                       bool split = false) {
    std::vector<ListLine> out;
    for (int group : shownGroups(shown, split)) {
        int const count = counts[static_cast<size_t>(group)];
        if (shown == allKinds && count <= 0) continue;
        bool const headed = shown == allKinds || split;
        if (headed) out.push_back({true, group, -1});
        if (headed && folded[static_cast<size_t>(group)]) continue;
        for (int r = 0; r < count; ++r) out.push_back({false, group, r});
    }
    return out;
}
// The lines drawn from `first` in the list's fixed room. A heading has a gap
// above it unless it is the top line. Scrolled into a kind's rows, that kind's
// heading stays pinned at the top and the rows start under it.
struct ListWindow {
    int first = 0;         // the first line drawn under the pinned heading, if any
    int lastFirst = 0;     // the largest `first`: the end of the list fills the room
    int pinned = -1;       // the kind whose heading is pinned, or -1
    std::vector<int> lines;  // the lines drawn, in order
    std::vector<float> tops; // each one's top, from the room's top
};
namespace detail {
inline ListWindow fill(std::vector<ListLine> const& lines, int first, float room, float rowH, float gap) {
    ListWindow out;
    out.first = first;
    bool const headed = std::ranges::any_of(lines, [](ListLine const& l) { return l.heading; });
    float y = 0;
    if (headed && first < static_cast<int>(lines.size()) && !lines[static_cast<size_t>(first)].heading) {
        out.pinned = lines[static_cast<size_t>(first)].kind;
        y = rowH;
    }
    for (int i = first; i < static_cast<int>(lines.size()); ++i) {
        float top = y + (lines[static_cast<size_t>(i)].heading && (i != first || out.pinned >= 0) ? gap : 0);
        if (top + rowH > room + .01f) break;
        out.lines.push_back(i);
        out.tops.push_back(top);
        y = top + rowH;
    }
    return out;
}
}
inline ListWindow listWindow(std::vector<ListLine> const& lines, int first, float room, float rowH, float gap) {
    int const count = static_cast<int>(lines.size());
    int last = std::max(0, count - 1);
    for (int f = 0; f < count; ++f)
        if (static_cast<int>(detail::fill(lines, f, room, rowH, gap).lines.size()) == count - f) { last = f; break; }
    auto out = detail::fill(lines, std::clamp(first, 0, last), room, rowH, gap);
    out.lastFirst = last;
    return out;
}
// The `first` that brings line `target` into view (L-491): the current one
// when the line is already drawn; above it, the line at the top (with its
// heading when that is the line just before); below it, the smallest first
// that draws it, at the bottom. Below, it steps back from the line itself,
// so it lays out no more windows than the room has lines.
inline int revealLine(std::vector<ListLine> const& lines, int target, int first, float room, float rowH, float gap) {
    if (target < 0 || target >= static_cast<int>(lines.size())) return first;
    auto drawn = [&](ListWindow const& w) { return std::ranges::find(w.lines, target) != w.lines.end(); };
    auto now = listWindow(lines, first, room, rowH, gap);
    if (drawn(now)) return now.first;
    if (target < now.first) return target > 0 && lines[static_cast<size_t>(target - 1)].heading ? target - 1 : target;
    int f = target;
    while (f > 0 && drawn(detail::fill(lines, f - 1, room, rowH, gap))) --f;
    return std::min(f, now.lastFirst);
}
// The lines a wheel notch scrolls: three, or fewer when fewer rows are drawn
// (under a pinned heading), so none is skipped.
inline int wheelStep(ListWindow const& window, int notch = 3) {
    return std::clamp(static_cast<int>(window.lines.size()), 1, notch);
}
// The tallest details, a waypoint's (L-489): its name field, its place, the
// three axes, Move to feet, Share, Teleport, Shown, Temporary, the colors, Open
// and Delete.
inline constexpr float waypointDetailsHeight = 14 + 9 + 3 * 12 + 13 + 13 + 13 + 12 + 12 + 12 + 26;
// The list's fixed height: from its top down to the rule over the details,
// which leaves the tallest details room, so no row moves when the selection
// changes. At least `minRows` rows.
inline float listRoom(float listTop, float panelBottom, float details, float rowH, int minRows = 3) {
    constexpr float rule = 6; // the gap, the rule and the gap under the list
    return std::max(static_cast<float>(minRows) * rowH, std::floor((panelBottom - listTop - rule - details) / rowH) * rowH);
}
// A heading's parts (L-489): the fold chevron at the left, then the white
// name and count. The name gives way first; the count stays whole.
struct HeadingLayout {
    float chevronX = 0, titleX = 0, titleW = 0, countX = 0;
};
inline HeadingLayout heading(float x, float inner, float titleW, float countW) {
    float const titleX = x + 10;
    float const end = x + std::max(0.f, inner);
    float const room = std::max(0.f, end - titleX - 4 - countW);
    float const w = std::min(titleW, room);
    return {x + 1, titleX, w, titleX + w + 4};
}
}
