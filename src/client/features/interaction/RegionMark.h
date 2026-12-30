#pragma once
#include "features/interaction/RestrictionRegion.h"
#include "overlay/CellSurface.h"
#include <array>
#include <vector>

// What Show region draws for a restriction (L-520): the cell the next block
// goes into, framed, and thin lines from it along the ways the region goes
// on. It replaced white faces over every allowed cell, which hid the view
// while building. Pure; WorldOverlay.cpp draws it.
namespace lamium::interaction {
struct MarkStrip {
    std::array<overlay::Point, 4> corners;
    std::array<float, 4> alpha;
};
// Strips, not lines: a one-pixel line was lost against wood before (L-369).
inline constexpr double markWidth = .025, markReach = 3;
inline constexpr float frameAlpha = .95f, wayAlpha = .85f;
// The cell the mark is around: where the next block goes, else the cell aimed
// at moved into the region, else where it was.
inline overlay::Cell markCell(RestrictionRegion const& region, std::optional<overlay::Cell> next,
                              std::optional<overlay::Cell> aimed, std::optional<overlay::Cell> before) {
    if (next) return *next;
    return region.nearest(aimed ? *aimed : before.value_or(region.anchor));
}
// framed: whether `cell` is where the next block goes. Without one (breaking,
// whose block the game outlines itself, or nowhere to place) only the lines.
inline std::vector<MarkStrip> regionMark(RestrictionRegion const& region, overlay::Cell cell, bool framed, overlay::Point eye) {
    using overlay::Point;
    std::vector<MarkStrip> out;
    std::array<double, 3> const low{double(cell.x), double(cell.y), double(cell.z)}, from{eye.x, eye.y, eye.z};
    // A strip in the plane across `normal`, from a0 to a1 along `a` and b0 to b1 along the third axis.
    auto strip = [&](int normal, double plane, int a, double a0, double a1, double b0, double b1, float start, float end) {
        int const b = 3 - normal - a;
        auto at = [&](double av, double bv) {
            std::array<double, 3> p{};
            p[normal] = plane;
            p[a] = av;
            p[b] = bv;
            return Point{p[0], p[1], p[2]};
        };
        out.push_back({{at(a0, b0), at(a1, b0), at(a1, b1), at(a0, b1)}, {start, end, end, start}});
    };
    if (framed) {
        int const seen = overlay::facesSeen(cell, eye);
        for (int f = 0; f < 6; ++f) {
            if (!(seen >> f & 1)) continue;
            int const normal = f / 2, a = (normal + 1) % 3, b = (normal + 2) % 3;
            double const plane = low[normal] + f % 2, w = markWidth;
            strip(normal, plane, a, low[a], low[a] + 1, low[b], low[b] + w, frameAlpha, frameAlpha);
            strip(normal, plane, a, low[a], low[a] + 1, low[b] + 1 - w, low[b] + 1, frameAlpha, frameAlpha);
            strip(normal, plane, b, low[b] + w, low[b] + 1 - w, low[a], low[a] + w, frameAlpha, frameAlpha);
            strip(normal, plane, b, low[b] + w, low[b] + 1 - w, low[a] + 1 - w, low[a] + 1, frameAlpha, frameAlpha);
        }
    }
    // On the cell's side toward the eye: along the blocks already there, which would hide a line inside them.
    int const along = region.axis == Axis::X ? 0 : 2;
    int const normal = region.mode == RestrictionMode::Wall ? along : 1;
    double const plane = low[normal] + (from[normal] > low[normal] + .5 ? 1 : 0);
    for (int way = 0; way < 3; ++way) {
        if (way == normal || (region.mode == RestrictionMode::Line && way != along)) continue;
        int const across = 3 - normal - way;
        double const middle = low[way] + .5, side = low[across] + .5;
        for (int sign : {-1, 1}) {
            double const start = middle + sign * .5, end = middle + sign * (.5 + markReach);
            strip(normal, plane, way, start, end, side - markWidth / 2, side + markWidth / 2, wayAlpha, 0);
        }
    }
    return out;
}
}
