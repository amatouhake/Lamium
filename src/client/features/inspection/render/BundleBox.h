#pragma once

#include "features/inspection/preview/BundleContents.h"
#include "features/inspection/render/PreviewLayout.h"

#include <algorithm>
#include <cmath>
#include <optional>

// One box for a bundle's contents in the place of the game's bundle panel (L-448): pure geometry, no game types.
namespace lamium::inspection::render::bundle_box {

// The game's panel as the probe logged it (2026-12-09, desktop): 18x18 cells 20 apart from (5, 18), a 76x12
// fullness bar 6 below the grid and 2 in, 5 units of padding, 90 units wide for its 4 columns, the name line at
// (5, 5) and 77 wide; an empty bundle has no grid rows (90x43). The chosen item's name is in a box 21 high just
// above it, centered, its text 4 in. The panel sits at the pointer + (10, 10).
inline constexpr float pitch = 20, cell = 18, padding = 5, gridTop = 18, footer = 15, bottom = 10, barInset = 2,
    barDrop = 6, barHeight = 12, nameBoxHeight = 21, nameBoxInset = 4, offset = 10;
inline constexpr int minColumns = 4;

struct Shape {
    int columns{minColumns}, rows{0};
    constexpr bool operator==(Shape const&) const = default;
};
// The game's 4 columns, wider when the preview's grid for that many stacks is (up to 8): every stack shows.
[[nodiscard]] constexpr Shape shapeFor(int stacks) {
    if (stacks <= 0) return {};
    int const columns = std::max(minColumns, preview::BundleGrid::shapeFor(stacks).columns);
    return {columns, (stacks + columns - 1) / columns};
}

// Which stack, newest first, the game's chosen index names. The index counts the cells of the game's own grid
// (rows x columns, from its layout data), which it fills from the end with a "+n" cell last when stacks are hidden:
// with 13 stacks and 8 shown the wheel went 3 to 10, with 19 and 10 shown 1 to 10 (probe 2026-12-08/09). A part-filled
// row with nothing hidden was not seen: an index only counting from the start is read that way.
[[nodiscard]] constexpr std::optional<int> chosenStack(int selected, int rows, int columns, int shown, int hidden) {
    if (rows <= 0 || columns <= 0 || shown <= 0) return std::nullopt;
    int const at = selected - (rows * columns - shown - (hidden > 0 ? 1 : 0));
    if (at >= 0 && at < shown) return at;
    if (hidden == 0 && selected >= 0 && selected < shown) return selected;
    return std::nullopt;
}

struct Layout {
    Shape shape;
    int stacks{0};
    Rect frame;
    std::optional<Rect> nameBox;

    // Stack `i` (newest first), from the top left with the empty cells last: the game's panel fills from the end, but
    // then the stacks the wheel reaches start mid-row and spread over one row more (maintainer 2026-12-09).
    [[nodiscard]] constexpr Rect cellOf(int i) const {
        float const x = frame.x0 + padding + (i % shape.columns) * pitch + 1, y = frame.y0 + gridTop + (i / shape.columns) * pitch + 1;
        return {x, y, x + cell, y + cell};
    }
    [[nodiscard]] constexpr Rect bar() const {
        float const x = frame.x0 + padding + barInset, y = frame.y0 + gridTop + shape.rows * pitch + barDrop;
        return {x, y, x + shape.columns * pitch - 2 * barInset, y + barHeight};
    }
    [[nodiscard]] constexpr Rect nameLine() const {
        return {frame.x0 + padding, frame.y0 + padding, frame.x1 - padding - 3, frame.y0 + gridTop};
    }
};

[[nodiscard]] constexpr float frameWidth(Shape s) { return s.columns * pitch + 2 * padding; }
[[nodiscard]] constexpr float frameHeight(Shape s) { return gridTop + s.rows * pitch + footer + bottom; }

// Below right of the pointer as the game's panel, to its left or above it where the screen ends there, on whole
// units. `nameWidth` is the chosen item's name text; none, no name box. The name box keeps on the screen too.
[[nodiscard]] inline Layout place(int stacks, std::optional<float> nameWidth, float pointerX, float pointerY, float screenW,
    float screenH) {
    Shape const shape = shapeFor(stacks);
    float const w = frameWidth(shape), h = frameHeight(shape), above = nameWidth ? nameBoxHeight : 0;
    float x = pointerX + offset, y = pointerY + offset;
    if (x + w > screenW) x = pointerX - offset - w;
    if (y + h > screenH) y = pointerY - offset - h;
    x = std::round(std::clamp(x, 0.f, std::max(0.f, screenW - w)));
    y = std::round(std::clamp(y, above, std::max(above, screenH - h)));
    Layout layout{shape, std::max(stacks, 0), Rect{x, y, x + w, y + h}, std::nullopt};
    if (nameWidth) {
        float const nw = *nameWidth + 2 * nameBoxInset;
        float const nx = std::clamp(std::floor(x + (w - nw) / 2), 0.f, std::max(0.f, screenW - nw));
        layout.nameBox = Rect{nx, y - nameBoxHeight, nx + nw, y};
    }
    return layout;
}

// The fullness bar's share: the stacks' weight over the bundle's limit (64), at most all of it.
[[nodiscard]] constexpr float fullness(int weight, int limit = 64) {
    if (limit <= 0 || weight <= 0) return 0;
    return weight >= limit ? 1.f : static_cast<float>(weight) / static_cast<float>(limit);
}

} // namespace lamium::inspection::render::bundle_box
