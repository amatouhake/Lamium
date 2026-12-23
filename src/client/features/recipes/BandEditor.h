#pragma once
#include "features/recipes/BandLayout.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

// L-375: arranging the bands by dragging (L-371 "Decided: the bands' arrangement", docs/demos/band-layout.html).
// A panel is grabbed anywhere and dropped where it goes; the layout after the drop shows while dragging.
// Pure.
namespace lamium::recipes::band::editor {
// What is dragged: a panel of the layout (`region`, `index`), or a page from the tray (`region` -1).
struct Drag {
    Page page = Page::Items;
    int region = -1, index = -1;
    bool fromTray() const { return region < 0; }
};
enum class Kind { None, Self, Swap, Before, After, Fill, Tray };
struct Target {
    Kind kind = Kind::None;
    int region = -1, index = -1;
    bool operator==(Target const&) const = default;
};
// Where a drop at a point goes. Hits are taken on the panels as they were when the drag began, so the preview
// does not move the targets. A lent panel takes nothing. A region none of whose own panels shows takes the
// drop whole: an empty one, and one whose pages are all switched off (it is drawn as empty, L-478).
inline Target hit(std::vector<Placed> const& placed, Regions const& regions, Layout const& layout, Drag const& drag, float px,
                  float py, Box tray) {
    if (tray.has(px, py)) return {Kind::Tray};
    for (auto const& panel : placed) {
        if (panel.shownIn != panel.region || !panel.box.has(px, py)) continue;
        if (!drag.fromTray() && panel.region == drag.region && panel.index == drag.index) return {Kind::Self, panel.region, panel.index};
        if (!drag.fromTray() && panel.region == drag.region) return {Kind::Swap, panel.region, panel.index};
        bool const first = across(panel.region) ? px < panel.box.x + panel.box.w / 2 : py < panel.box.y + panel.box.h / 2;
        return {first ? Kind::Before : Kind::After, panel.region, panel.index};
    }
    (void)layout;
    for (int r = 0; r < regionCount; ++r) {
        bool const shows = std::any_of(placed.begin(), placed.end(), [&](Placed const& p) { return p.region == r; });
        if (!shows && regions.usable(r) && regions.boxes[static_cast<size_t>(r)].has(px, py)) return {Kind::Fill, r};
    }
    return {};
}
inline bool placedPage(Layout const& layout, Page page) {
    for (auto const& list : layout.regions)
        for (auto const& panel : list) if (panel.page == page) return true;
    return false;
}
// The layout after a drop; nothing where it changes nothing or cannot go.
inline std::optional<Layout> apply(Layout const& layout, Drag const& drag, Target const& target) {
    if (target.kind == Kind::None || target.kind == Kind::Self) return std::nullopt;
    Layout out = layout;
    auto takeOut = [&] {
        for (auto& list : out.regions) std::erase_if(list, [&](Panel const& p) { return p.page == drag.page; });
    };
    auto const validIndex = [&](int region, int index) {
        return region >= 0 && region < regionCount && index >= 0 && index < static_cast<int>(layout.regions[static_cast<size_t>(region)].size());
    };
    // The dropped page beside `at`, taking half of its share.
    auto split = [&](std::vector<Panel>& list, std::vector<Panel>::iterator at, bool before) {
        int const half = std::max(10, static_cast<int>(std::lround(at->share / 2.0 / 5)) * 5);
        at->share = std::max(5, at->share - half);
        list.insert(before ? at : at + 1, Panel{drag.page, half});
    };
    switch (target.kind) {
    case Kind::Tray:
        if (!placedPage(layout, drag.page)) return std::nullopt;
        takeOut();
        break;
    case Kind::Fill:
        if (target.region < 0 || target.region >= regionCount) return std::nullopt;
        takeOut();
        // Pages of the region that are switched off keep their place (L-478): the dropped one goes after them.
        if (auto& list = out.regions[static_cast<size_t>(target.region)]; list.empty()) list = {{drag.page, 100}};
        else split(list, list.end() - 1, false);
        break;
    case Kind::Swap: {
        if (!validIndex(target.region, target.index) || !validIndex(drag.region, drag.index) || target.region != drag.region) return std::nullopt;
        auto& list = out.regions[static_cast<size_t>(target.region)];
        std::swap(list[static_cast<size_t>(target.index)], list[static_cast<size_t>(drag.index)]);
        break;
    }
    case Kind::Before:
    case Kind::After: {
        if (!validIndex(target.region, target.index)) return std::nullopt;
        Page const at = layout.regions[static_cast<size_t>(target.region)][static_cast<size_t>(target.index)].page;
        if (at == drag.page) return std::nullopt;
        takeOut();
        auto& list = out.regions[static_cast<size_t>(target.region)];
        split(list, std::find_if(list.begin(), list.end(), [&](Panel const& p) { return p.page == at; }), target.kind == Kind::Before);
        break;
    }
    default: return std::nullopt;
    }
    return normalized(out);
}
// A drag as it stands: where a drop goes now and the layout it gives. Taken on the press as well as on every
// frame after it, so the press's own frame does not call the panel's own place a refusal.
struct Aim {
    Target target;
    std::optional<Layout> preview;
};
inline Aim aim(std::vector<Placed> const& placed, Regions const& regions, Layout const& layout, Drag const& drag, float px, float py,
               Box tray) {
    Target const target = hit(placed, regions, layout, drag, px, py, tray);
    return {target, apply(layout, drag, target)};
}
// The label at the pointer says a drop here takes nothing: not over the panel's own place, nor a tray page over the tray.
inline bool refused(Drag const& drag, Aim const& aim) {
    return !aim.preview && aim.target.kind != Kind::Self && !(aim.target.kind == Kind::Tray && drag.fromTray());
}
// The line between panels `first` and `second` of a region moved `delta` units along a region `length`
// long: shares in steps of 5, neither under one row. `second` is the next panel shown, `first + 1` unless
// switched-off pages lie between; with pages off, `length` is what 100 shares would be long (`shareLength`).
inline Layout resize(Layout layout, int region, int first, float startShare, float delta, float length, int second = -1) {
    auto& list = layout.regions[static_cast<size_t>(region)];
    if (second < 0) second = first + 1;
    if (first < 0 || second <= first || second >= static_cast<int>(list.size()) || !(length > 0)) return layout;
    auto& a = list[static_cast<size_t>(first)];
    auto& b = list[static_cast<size_t>(second)];
    int const sum = a.share + b.share;
    int const least = std::min(sum / 2, static_cast<int>(std::ceil(minLength(region) / length * 100 / 5)) * 5);
    int const moved = static_cast<int>(std::lround((startShare + delta / length * 100) / 5)) * 5;
    a.share = std::clamp(moved, least, sum - least);
    b.share = sum - a.share;
    return layout;
}
// How long 100 shares of a region `length` long are while only the panels in `shown` (indices of its list) show:
// the shares of pages switched off go to the others (place()).
inline float shareLength(Layout const& layout, int region, std::vector<int> const& shown, float length) {
    int total = 0;
    auto const& list = layout.regions[static_cast<size_t>(region)];
    for (int index : shown) if (index >= 0 && index < static_cast<int>(list.size())) total += list[static_cast<size_t>(index)].share;
    return total > 0 ? length * 100 / static_cast<float>(total) : length;
}
// The editor's own panel over the game's window: the title and the hint, the tray, the panels' background
// opacity (its name on a line, the slider with its value under it: the name does not fit beside a slider on
// the inventory's window, L-470), then Reset layout and Done at `buttonsY`. Between the tray and the opacity,
// while a page's feature is off, `off`: the line that names those pages, its button at the right end (L-479).
struct OwnPanel {
    Box box, tray, name, track, value;
    float buttonsY = 0, chipsY = 0;
    Box off;
};
// The hint and the tray's line wrap where the game's window is narrow (the inventory's, in every language), and
// the tray grows by a row of chips for each row past the first (`chipRows`): what is under them moves down, and
// the panel stays on the game's window while it fits. Its four groups (title and hint, the tray with the off line,
// the opacity, the buttons) stand `groupGap` further apart than the lines within one (L-479).
inline constexpr float chipHeight = 11, chipPitch = 13, chipGap = 3, linePitch = 10, hintInset = 3, trayInset = 3, offPitch = 14, groupGap = 4;
inline OwnPanel ownPanel(Box window, float valueWidth, int chipRows = 1, int hintLines = 1, int trayLines = 1, int offLines = 0) {
    auto const past = [](int count, float pitch) { return static_cast<float>(std::max(count, 1) - 1) * pitch; };
    float const hintMore = past(hintLines, linePitch), trayMore = past(trayLines, linePitch), chipMore = past(chipRows, chipPitch);
    float const offMore = offLines > 0 ? offPitch + past(offLines, linePitch) : 0;
    float const w = std::min(window.w - 8, 230.f), h = 98 + 3 * groupGap + hintMore + trayMore + chipMore + offMore, x = window.x + (window.w - w) / 2;
    float const y = std::max(window.y + 2, std::min(window.y + std::min(30.f, window.h / 4), window.y + window.h - h - 2));
    float const left = x + 5, valueX = x + w - 5 - valueWidth, trayY = y + 25 + hintMore + groupGap, trayEnd = trayY + 26 + trayMore + chipMore;
    float const under = trayEnd + offMore + groupGap;
    return {{x, y, w, h}, {left, trayY, w - 10, trayEnd - trayY}, {left, under + 5, w - 10, 9}, {left, under + 15, valueX - 4 - left, 10},
            {valueX, under + 16, valueWidth, 9}, under + 30 + groupGap, trayY + 13 + trayMore,
            offLines > 0 ? Box{left, trayEnd + 3, w - 10, offMore - 2} : Box{}};
}
// The pages the layout does not place: the tray.
inline std::vector<Page> unplaced(Layout const& layout) {
    std::vector<Page> out;
    for (int i = 0; i < pageCount; ++i) if (!placedPage(layout, static_cast<Page>(i))) out.push_back(static_cast<Page>(i));
    return out;
}
// The pages whose feature is off, placed or not (L-478, L-479): no panel shows them and a placed one keeps its
// place, so the editor names them on a line under the tray, with a button to the settings at the first one's
// switch. The tray holds only what can be dragged.
inline std::vector<Page> offPages(std::array<bool, pageCount> const& on) {
    std::vector<Page> out;
    for (int i = 0; i < pageCount; ++i) if (!on[static_cast<size_t>(i)]) out.push_back(static_cast<Page>(i));
    return out;
}
// The switch of a page that is off, in the settings: its feature's heading row, or, for Favorites while Recipes is
// on, that feature's option.
struct Switch {
    std::string_view feature, option;
    bool operator==(Switch const&) const = default;
};
inline Switch switchOf(Page page, bool recipesOn) {
    if (page == Page::Plan) return {"plan", {}};
    if (page == Page::Favorites && recipesOn) return {"recipes", "inventory.recipesFavorites"};
    return {"recipes", {}};
}
// Where the chips stand in a tray whose first row starts at `x`, `y` and is `width` wide: one after another, a
// chip that does not fit beside the last starting the next row.
struct ChipRows {
    std::vector<Box> boxes;
    int rows = 1;
};
inline ChipRows chipRows(std::vector<float> const& widths, float x, float y, float width) {
    ChipRows out;
    float at = x;
    for (float w : widths) {
        if (at > x && at + w > x + width) at = x, ++out.rows;
        out.boxes.push_back({at, y + static_cast<float>(out.rows - 1) * chipPitch, w, chipHeight});
        at += w + chipGap;
    }
    return out;
}
}
