#pragma once
// L-173: a beacon's range as an ordinary Box shape, from the pyramid level
// the client reads. The sizes are the ones seen in game (L-173 Known,
// 2026-12-08), not taken from Java or the wiki.
#include "overlay/Geometry.h"
#include <algorithm>
#include <optional>

namespace lamium::overlay::beacon {
// Blocks the effect reaches sideways from the beacon block: R = 10 + 10 x level.
inline constexpr int reach(int levels) { return 10 + 10 * levels; }
// The range of a beacon at block (x, y, z) on a `levels` pyramid, in a world
// whose blocks run from `minY` to below `maxY`: square in x and z on the
// beacon block's corner, R + 1 blocks west and north and R east and south,
// from R + 2 blocks below the beacon to the top of the world. Empty without
// a pyramid (levels outside 1 to 4) or with no room in the world.
inline std::optional<ShapeSpec> rangeBox(int x, int y, int z, int levels, int minY, int maxY) {
    if (levels < 1 || levels > 4 || maxY <= minY) return std::nullopt;
    int const r = reach(levels);
    int const base = std::clamp(y - (r + 2), minY, maxY - 1);
    ShapeSpec spec;
    spec.shape = Shape::Box;
    spec.center = {static_cast<double>(x), static_cast<double>(base), static_cast<double>(z)};
    spec.snap = Snap::BlockCorner;
    spec.radius = r + 1;
    spec.height = maxY - base;
    return spec;
}
}
