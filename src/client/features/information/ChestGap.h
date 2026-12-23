#pragma once
#include "common/Messages.h"
#include "features/schematic/RayCells.h"
#include <algorithm>
#include <optional>

// The two halves of a large chest have a narrow space between them that no
// shape of the game's fills: a ray through it goes on to what is behind.
// Pure; the caller knows the blocks, and the server side which two chests are
// one.
namespace lamium::information {
struct ChestGap {
    schematic::Point cell; // One of the two, the first the ray passes
    common::OtherHalf half = common::OtherHalf::None;
};
// Where the ray enters the box, if it does within `limit`.
inline std::optional<double> entersBox(double const (&from)[3], double const (&way)[3], double const (&low)[3],
                                       double const (&high)[3], double limit) {
    double near = 0, far = limit;
    for (int i = 0; i < 3; ++i) {
        if (way[i] == 0) {
            if (from[i] < low[i] || from[i] > high[i]) return std::nullopt;
            continue;
        }
        double const a = (low[i] - from[i]) / way[i], b = (high[i] - from[i]) / way[i];
        near = std::max(near, std::min(a, b));
        far = std::min(far, std::max(a, b));
    }
    return near < far ? std::optional(near) : std::nullopt;
}
// Two chests side by side whose common box the ray meets before `limit`, the
// distance of the block it hits: having hit neither, it passes between them.
template <class IsChest>
std::optional<ChestGap> chestGap(double x, double y, double z, double dx, double dy, double dz, double limit, IsChest&& isChest) {
    // Inside the chest's own shape, so a ray past the pair's outer sides or over it does not count.
    constexpr double side = 1. / 16, height = 14. / 16;
    using common::OtherHalf;
    for (auto const& cell : schematic::CellWalk(x, y, z, dx, dy, dz, limit)) {
        if (!isChest(cell)) continue;
        for (auto half : {OtherHalf::East, OtherHalf::West, OtherHalf::South, OtherHalf::North}) {
            auto const other = common::halfAt({0, cell.x, cell.y, cell.z}, half);
            if (!isChest(schematic::Point{other.x, other.y, other.z})) continue;
            if (entersBox({x, y, z}, {dx, dy, dz},
                          {std::min(cell.x, other.x) + side, static_cast<double>(cell.y), std::min(cell.z, other.z) + side},
                          {std::max(cell.x, other.x) + 1 - side, cell.y + height, std::max(cell.z, other.z) + 1 - side}, limit))
                return ChestGap{cell, half};
        }
    }
    return std::nullopt;
}
}
