#pragma once
// The light-blue outline box each drawn ghost of a section got, kept so the
// placement assist's white aim draws the same box. A meshed ghost's outline
// is its mesh's bounds (a short grass tuft, the eggs a turtle egg state
// holds), which the block's own outline does not follow. Pure.
#include <array>
#include <optional>
#include <utility>
#include <vector>
namespace lamium::schematic::ghosts {
struct OutlineBox {
    std::array<int, 3> cell{};
    std::array<float, 3> low{}, high{}; // world coordinates, as drawn
    void const* block = nullptr;        // the ghost's block, so a stale or other placement's box is not taken
};
using OutlineBoxes = std::vector<OutlineBox>;
// The box drawn for `cell` with `block` (any block when null), if the section drew one there.
inline OutlineBox const* recordedOutline(OutlineBoxes const& boxes, std::array<int, 3> cell, void const* block = nullptr) {
    for (auto const& box : boxes)
        if (box.cell == cell && (!block || box.block == block)) return &box;
    return nullptr;
}
// The assist's aim box: the ghost's recorded outline, else `fallback` (the
// block's outline) while its section is not built.
inline std::pair<std::array<double, 3>, std::array<double, 3>> aimOutline(OutlineBox const* recorded,
                                                                           std::pair<std::array<double, 3>, std::array<double, 3>> fallback) {
    if (!recorded) return fallback;
    return {{recorded->low[0], recorded->low[1], recorded->low[2]}, {recorded->high[0], recorded->high[1], recorded->high[2]}};
}
}
