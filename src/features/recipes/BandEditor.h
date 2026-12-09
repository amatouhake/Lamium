#pragma once
#include "features/recipes/BandLayout.h"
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
// does not move the targets. A lent panel takes nothing.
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
    for (int r = 0; r < regionCount; ++r)
        if (layout.regions[static_cast<size_t>(r)].empty() && regions.usable(r) && regions.boxes[static_cast<size_t>(r)].has(px, py))
            return {Kind::Fill, r};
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
    switch (target.kind) {
    case Kind::Tray:
        if (!placedPage(layout, drag.page)) return std::nullopt;
        takeOut();
        break;
    case Kind::Fill:
        if (target.region < 0 || target.region >= regionCount) return std::nullopt;
        takeOut();
        out.regions[static_cast<size_t>(target.region)] = {{drag.page, 100}};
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
        auto it = std::find_if(list.begin(), list.end(), [&](Panel const& p) { return p.page == at; });
        int const half = std::max(10, static_cast<int>(std::lround(it->share / 2.0 / 5)) * 5);
        it->share = std::max(5, it->share - half);
        list.insert(target.kind == Kind::Before ? it : it + 1, Panel{drag.page, half});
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
// The line between panels `first` and `first + 1` of a region moved `delta` units along a region `length`
// long: shares in steps of 5, neither under one row.
inline Layout resize(Layout layout, int region, int first, float startShare, float delta, float length) {
    auto& list = layout.regions[static_cast<size_t>(region)];
    if (first < 0 || first + 1 >= static_cast<int>(list.size()) || !(length > 0)) return layout;
    auto& a = list[static_cast<size_t>(first)];
    auto& b = list[static_cast<size_t>(first + 1)];
    int const sum = a.share + b.share;
    int const least = std::min(sum / 2, static_cast<int>(std::ceil(minLength(region) / length * 100 / 5)) * 5);
    int const moved = static_cast<int>(std::lround((startShare + delta / length * 100) / 5)) * 5;
    a.share = std::clamp(moved, least, sum - least);
    b.share = sum - a.share;
    return layout;
}
// The editor's own panel over the game's window: the title and the hint, the tray, the panels' background
// opacity (its name on a line, the slider with its value under it: the name does not fit beside a slider on
// the inventory's window, L-470), then Reset layout and Done at `buttonsY`.
struct OwnPanel {
    Box box, tray, name, track, value;
    float buttonsY = 0;
};
// The tray grows by a row of chips for each row past the first (`chipRows`), and what is under it moves down.
inline constexpr float chipHeight = 11, chipPitch = 13, chipGap = 3;
inline OwnPanel ownPanel(Box window, float valueWidth, int chipRows = 1) {
    float const w = std::min(window.w - 8, 230.f), x = window.x + (window.w - w) / 2, y = window.y + std::min(30.f, window.h / 4);
    float const left = x + 5, valueX = x + w - 5 - valueWidth, more = static_cast<float>(std::max(chipRows, 1) - 1) * chipPitch;
    return {{x, y, w, 98 + more}, {left, y + 25, w - 10, 26 + more}, {left, y + 56 + more, w - 10, 9},
            {left, y + 66 + more, valueX - 4 - left, 10}, {valueX, y + 67 + more, valueWidth, 9}, y + 81 + more};
}
// The pages the layout does not place: the tray.
inline std::vector<Page> unplaced(Layout const& layout) {
    std::vector<Page> out;
    for (int i = 0; i < pageCount; ++i) if (!placedPage(layout, static_cast<Page>(i))) out.push_back(static_cast<Page>(i));
    return out;
}
// The tray's chips (L-478): the pages not placed, which a drag puts back, then the placed pages whose feature is
// off. No panel shows those, so the tray says where they went; their place is kept and they cannot be dragged.
struct Chip {
    Page page = Page::Items;
    bool off = false;   // its feature is off: the chip says so
    bool fixed = false; // placed and off: not dragged
    bool operator==(Chip const&) const = default;
};
inline std::vector<Chip> trayChips(Layout const& layout, std::array<bool, pageCount> const& on) {
    std::vector<Chip> out;
    for (auto page : unplaced(layout)) out.push_back({page, !on[static_cast<size_t>(page)], false});
    for (int i = 0; i < pageCount; ++i)
        if (auto const page = static_cast<Page>(i); placedPage(layout, page) && !on[static_cast<size_t>(i)]) out.push_back({page, true, true});
    return out;
}
// Where the chips stand in a tray whose first row starts at `x`, `y` and is `width` wide: one after another, a
// chip that does not fit beside the last starting the next row (two "(off)" chips do not fit the inventory's window).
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
