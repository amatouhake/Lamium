#pragma once
#include "overlay/Geometry.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Waypoint light beams (BACKLOG L-483): a translucent column at a waypoint,
// one block wide in world space and never thinner than two screen pixels,
// from the waypoint's Y to the build limit, fading out near the top. It is a
// flat strip turned toward the eye about its vertical axis, so it reads as a
// round column from every side: a faint middle between two brighter edges.
namespace lamium::overlay::beam {
inline constexpr double width = 1;          // blocks, near the eye
inline constexpr double minPixels = 2;      // never thinner on screen
inline constexpr double edgeShare = .14;    // each bright edge's part of the width
inline constexpr double fadeBlocks = 48;    // the top part that fades out
inline constexpr float faceAlpha = .32f;    // the middle (Fancy's blended material)
inline constexpr float edgeAlpha = .55f;    // the edges
inline constexpr float quietShare = .45f;   // death points and temporary waypoints
inline constexpr float throughShare = .3f;  // the pass drawn through blocks
inline constexpr size_t maxBeams = 128;     // the nearest ones, to bound the work

struct Column {
    double x, z;   // the axis: the middle of the waypoint's block
    double bottom; // the waypoint's Y
    float r, g, b;
    float strength; // 1, or quietShare
    double distance; // from the eye, horizontally, for the width
};
struct Quad {
    std::array<Point, 4> corners; // bottom left, bottom right, top right, top left as seen from the eye
    std::array<float, 4> alpha;
};
// How wide a column at `distance` blocks is drawn, `pixel` being one screen
// pixel's size one block from the eye (2 / (projection scale * pixel height)).
inline double widthAt(double distance, double pixel) {
    if (!std::isfinite(distance) || !std::isfinite(pixel) || pixel <= 0) return width;
    return std::max(width, minPixels * pixel * std::max(0.0, distance));
}
// The strips of one column seen from `eye`, up to `top`: the left edge, the
// middle and the right edge, each split where the fade starts. Alphas are the
// column's own (strength applied); the caller scales them per pass.
inline std::vector<Quad> columnQuads(Column const& column, double top, Point eye, double drawnWidth) {
    std::vector<Quad> quads;
    if (!(top > column.bottom) || !std::isfinite(top) || !std::isfinite(column.bottom) || !finite(eye)
        || !std::isfinite(column.x) || !std::isfinite(column.z) || !(drawnWidth > 0)) return quads;
    double dx = column.x - eye.x, dz = column.z - eye.z;
    double length = std::hypot(dx, dz);
    // Across the line of sight, horizontally; any direction straight above or below.
    double rx = 1, rz = 0;
    if (length > 1e-6) rx = -dz / length, rz = dx / length;
    double const half = drawnWidth / 2;
    double const fadeFrom = std::max(column.bottom, top - std::min(fadeBlocks, (top - column.bottom) / 2));
    float const face = faceAlpha * column.strength, edge = edgeAlpha * column.strength;
    double const edgeWidth = drawnWidth * edgeShare;
    struct Strip { double from, to; float alpha; };
    std::array<Strip, 3> const strips{{{-half, -half + edgeWidth, edge}, {-half + edgeWidth, half - edgeWidth, face},
                                       {half - edgeWidth, half, edge}}};
    auto at = [&](double across, double y) { return Point{column.x + rx * across, y, column.z + rz * across}; };
    for (auto const& strip : strips) {
        if (fadeFrom > column.bottom)
            quads.push_back({{at(strip.from, column.bottom), at(strip.to, column.bottom), at(strip.to, fadeFrom), at(strip.from, fadeFrom)},
                             {strip.alpha, strip.alpha, strip.alpha, strip.alpha}});
        quads.push_back({{at(strip.from, fadeFrom), at(strip.to, fadeFrom), at(strip.to, top), at(strip.from, top)},
                         {strip.alpha, strip.alpha, 0.f, 0.f}});
    }
    return quads;
}
// The nearest `limit` columns, nearest first.
inline void keepNearest(std::vector<Column>& columns, size_t limit = maxBeams) {
    std::sort(columns.begin(), columns.end(), [](Column const& a, Column const& b) { return a.distance < b.distance; });
    if (columns.size() > limit) columns.resize(limit);
}
} // namespace lamium::overlay::beam
