#pragma once
#include "ui/HudElement.h"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

namespace lamium::map {
// The minimap's text (compass letters, the lines below, player names) is at
// the element's text zoom: the standard size or its scale (L-357,
// ui::hudTextZoom).
// A settings file from before L-357 sized the minimap's text by its scale
// times "Text size" (`map.textSize`); it converts once to whichever of the
// two choices is nearer that size: true for the standard size.
inline bool standardTextNearer(float hudScale, float textSize) {
    float const scale = ui::clampHudScale(hudScale) / 100, old = scale * ui::clampHudScale(textSize) / 100;
    return std::abs(1 - old) < std::abs(scale - old);
}
// The box around a map of `side` units: compass letters straddle the frame
// (half a letter outside it), the lines below are centered under it.
struct MinimapLayout {
    float lineHeight = 0, margin = 0, compassWidth = 0, nameScale = 0;
    float contentW = 0, contentH = 0;
};
inline MinimapLayout minimapLayout(float side, float textScale, bool compass, std::size_t lines, float linesWidth) {
    MinimapLayout layout;
    layout.lineHeight = 10 * textScale;
    layout.margin = compass ? 5 * textScale : 0;
    layout.compassWidth = 20 * textScale; // Wide enough that a large letter is not cut.
    layout.nameScale = textScale * .75f;
    layout.contentW = std::max(side + 2 * layout.margin, linesWidth + 2);
    layout.contentH = side + 2 * layout.margin + (lines ? 2 + lines * layout.lineHeight : 0);
    return layout;
}
// Names on the minimap (L-453): centered under each mark, `gap` from its
// center, moved sideways to stay inside the map, above the mark only where
// it does not fit below. A name that would overlap one placed before it is
// left out (nothing); callers order them, players nearest first.
struct LabelAsk { float x, y, gap, width, height; };
struct LabelBox { float x, y, width, height; };
inline std::vector<std::optional<LabelBox>> placeLabels(std::vector<LabelAsk> const& asks, float mapX, float mapY, float size) {
    std::vector<std::optional<LabelBox>> placed;
    std::vector<LabelBox> taken;
    for (auto const& a : asks) {
        float top = a.y + a.gap + a.height <= mapY + size - 1 ? a.y + a.gap : a.y - a.gap - a.height;
        float left = std::clamp(a.x - a.width / 2, mapX + 1, std::max(mapX + 1, mapX + size - a.width - 1));
        LabelBox box{left, top, a.width, a.height};
        bool overlaps = std::any_of(taken.begin(), taken.end(), [&](LabelBox const& t) {
            return box.x < t.x + t.width && t.x < box.x + box.width && box.y < t.y + t.height && t.y < box.y + box.height;
        });
        if (overlaps) { placed.push_back(std::nullopt); continue; }
        taken.push_back(box);
        placed.push_back(box);
    }
    return placed;
}
// Names on the world map (L-457): each where it is asked, in the order given;
// one that would overlap one kept before it is left out, except those that
// must show (under the pointer, selected).
struct NameAsk { float x, y, width, height; bool must; };
inline std::vector<bool> keepApart(std::vector<NameAsk> const& asks) {
    std::vector<bool> kept;
    std::vector<NameAsk> taken;
    for (auto const& a : asks) {
        bool overlaps = std::any_of(taken.begin(), taken.end(), [&](NameAsk const& t) {
            return a.x < t.x + t.width && t.x < a.x + a.width && a.y < t.y + t.height && t.y < a.y + a.height;
        });
        kept.push_back(a.must || !overlaps);
        if (kept.back()) taken.push_back(a);
    }
    return kept;
}
}
