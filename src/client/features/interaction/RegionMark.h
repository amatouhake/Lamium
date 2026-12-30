#pragma once
#include "features/interaction/RestrictionRegion.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// What Show region draws for a restriction (L-520): thin faces over the
// region's surface (for placement where there is room), fading out around the aim so the region
// reads as going on, and with a Height the first block's own rows framed.
// Pure; WorldOverlay.cpp draws it.
namespace lamium::interaction {
struct MarkStrip {
    std::array<overlay::Point, 4> corners;
    std::array<float, 4> alpha;
};
inline constexpr int markReach = 5;                          // cells drawn around the center
inline constexpr double fadeInner = 2.5, fadeOuter = 5.5;    // whole within, none from
inline constexpr float faceShare = .46f;                     // of a shape's faces: 13% in Fancy
inline constexpr float usualOpacity = 50;                    // the setting's value these strengths are for, its default
// Strips, not lines: a one-pixel line was lost against wood before (L-369).
inline constexpr double markWidth = .025;
inline constexpr float frameAlpha = .7f;
// Where the faces are drawn around: the cell aimed at, moved into the region.
// It stays while the aim is within `slack` cells and then follows only as far
// as needed, and stays when nothing within reach is aimed at, so sweeping the
// view does not make the faces jump (L-15).
inline overlay::Cell markCenter(RestrictionRegion const& region, std::optional<overlay::Cell> before,
                                std::optional<overlay::Cell> aimed, int slack = 2) {
    if (!aimed) return region.nearest(before.value_or(region.anchor));
    auto const to = region.nearest(*aimed);
    if (!before) return to;
    auto follow = [slack](int from, int target) {
        return static_cast<int>(std::clamp<int64_t>(from, int64_t(target) - slack, int64_t(target) + slack));
    };
    return region.nearest({follow(before->x, to.x), follow(before->y, to.y), follow(before->z, to.z)});
}
// The rows, columns or depth the region is held to, by axis; none where it goes on.
struct MarkLimit { int low, high; }; // both inside
inline std::array<std::optional<MarkLimit>, 3> markLimits(RestrictionRegion const& region) {
    std::array<std::optional<MarkLimit>, 3> out;
    auto span = [](int from, int extent) { return MarkLimit{std::min(from, from + extent), std::max(from, from + extent)}; };
    bool const alongX = region.axis == Axis::X;
    if (region.mode == RestrictionMode::Wall) {
        out[alongX ? 0 : 2] = span(alongX ? region.anchor.x : region.anchor.z, region.height * region.sign);
        return out;
    }
    out[1] = span(region.anchor.y, region.height);
    if (region.mode == RestrictionMode::Line) out[alongX ? 2 : 0] = span(alongX ? region.anchor.z : region.anchor.x, 0);
    return out;
}
inline float markFade(double distance) {
    double const t = std::clamp((fadeOuter - distance) / (fadeOuter - fadeInner), 0., 1.);
    return static_cast<float>(t * t * (3 - 2 * t));
}
// left(cell): whether it still belongs in the picture; for placement, whether
// a block can go in. A face shows while any cell behind it, through the
// region, does: what is built looks as it is.
template <class Left>
std::vector<MarkStrip> regionMark(RestrictionRegion const& region, overlay::Cell center, overlay::Point eye, float faceAlpha,
                                  Left&& left) {
    using overlay::Point;
    std::vector<MarkStrip> out;
    auto const limits = markLimits(region);
    std::array<int, 3> const middle{center.x, center.y, center.z}, anchor{region.anchor.x, region.anchor.y, region.anchor.z};
    std::array<double, 3> const from{eye.x, eye.y, eye.z};
    auto point = [](std::array<double, 3> const& p) { return Point{p[0], p[1], p[2]}; };
    // Outside the region its near sides are drawn, never a far one behind them, which doubled the white; inside,
    // as in a tunnel, all of them.
    bool inside = true;
    for (int k = 0; k < 3; ++k) inside = inside && (!limits[k] || (from[k] >= limits[k]->low && from[k] <= limits[k]->high + 1.));
    for (int axis = 0; axis < 3; ++axis) {
        if (!limits[axis]) continue;
        int const a = (axis + 1) % 3, b = (axis + 2) % 3;
        auto reach = [&](int k) { return limits[k].value_or(MarkLimit{middle[k] - markReach, middle[k] + markReach}); };
        MarkLimit const across = reach(a), up = reach(b);
        // Fades along the ways the region goes on alone: a far row of a high region is no less its surface.
        auto fade = [&](int u, int v) {
            double const du = limits[a] ? 0 : u - middle[a] - .5, dv = limits[b] ? 0 : v - middle[b] - .5;
            return faceAlpha * markFade(std::sqrt(du * du + dv * dv));
        };
        for (bool high : {false, true}) {
            double const plane = high ? limits[axis]->high + 1. : limits[axis]->low;
            if (!inside && !(high ? from[axis] > plane : from[axis] < plane)) continue;
            for (int u = across.low; u <= across.high; ++u) for (int v = up.low; v <= up.high; ++v) {
                std::array<float, 4> const alpha{fade(u, v), fade(u + 1, v), fade(u + 1, v + 1), fade(u, v + 1)};
                if (std::ranges::all_of(alpha, [](float value) { return value <= 0; })) continue;
                bool open = false;
                for (int w = limits[axis]->low; w <= limits[axis]->high && !open; ++w) {
                    std::array<int, 3> cell{};
                    cell[axis] = w, cell[a] = u, cell[b] = v;
                    open = left(overlay::Cell{cell[0], cell[1], cell[2]});
                }
                if (!open) continue;
                auto at = [&](int du, int dv) {
                    std::array<double, 3> p{};
                    p[axis] = plane, p[a] = u + du, p[b] = v + dv;
                    return point(p);
                };
                out.push_back({{at(0, 0), at(1, 0), at(1, 1), at(0, 1)}, alpha});
            }
        }
    }
    if (!region.height) return out;
    // How high (a Wall: how deep) the region is, on the first block: it stays put.
    std::array<double, 3> low{}, high{};
    for (int k = 0; k < 3; ++k) low[k] = limits[k] ? limits[k]->low : anchor[k], high[k] = (limits[k] ? limits[k]->high : anchor[k]) + 1.;
    for (int normal = 0; normal < 3; ++normal) for (double plane : {low[normal], high[normal]}) {
        int const a = (normal + 1) % 3, b = (normal + 2) % 3;
        auto strip = [&](double a0, double a1, double b0, double b1) {
            auto at = [&](double av, double bv) {
                std::array<double, 3> p{};
                p[normal] = plane, p[a] = av, p[b] = bv;
                return point(p);
            };
            out.push_back({{at(a0, b0), at(a1, b0), at(a1, b1), at(a0, b1)}, {frameAlpha, frameAlpha, frameAlpha, frameAlpha}});
        };
        double const w = markWidth;
        strip(low[a], high[a], low[b], low[b] + w);
        strip(low[a], high[a], high[b] - w, high[b]);
        strip(low[a], low[a] + w, low[b] + w, high[b] - w);
        strip(high[a] - w, high[a], low[b] + w, high[b] - w);
    }
    return out;
}
}
