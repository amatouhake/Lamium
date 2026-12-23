#pragma once
#include "overlay/Geometry.h"
#include <algorithm>
#include <cmath>
#include <tuple>
#include <array>
#include <set>
#include <span>
#include <vector>

// The faces and outline of a set of cells (BACKLOG L-138): one builder for
// the overlays that mark cells (Shapes, the breaking restriction, the
// schematic save area). Faces lie on the cells' own planes, never inset into
// a cell that may be solid (Depth.h rule 1); the glue (CellMesh) pulls the
// whole mesh toward the eye (rule 2). Not for schematic ghost blocks, whose
// real block shapes stay in the schematic renderer.
namespace lamium::overlay {
struct CellSurface {
    std::vector<CellFace> faces;
    std::vector<Line> lines;
};
// The exposed faces of `cells` and the unit grid on them.
inline CellSurface cellSurface(std::set<Cell> const& cells) { return {boundaryFaces(cells), gridSurfaceLines(cells)}; }
// The share of a mark's alpha at `p` around `center`: whole within `inner`,
// none from `outer`, smooth between. A mark drawn around the aim fades at its
// edge, so a region it shows reads as going on past it (L-15).
inline float edgeFade(Point p, Point center, double inner, double outer) {
    double const dx = p.x - center.x, dy = p.y - center.y, dz = p.z - center.z;
    double const d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(outer > inner)) return d <= inner ? 1.f : 0.f;
    double const t = std::clamp((outer - d) / (outer - inner), 0.0, 1.0);
    return static_cast<float>(t * t * (3 - 2 * t));
}
// The faces of one cell that `eye` sees (it lies past their planes), as bits
// in Face order; every face when the eye is inside the cell.
inline int facesSeen(Cell cell, Point eye) {
    int seen = (eye.x < cell.x ? 1 : 0) | (eye.x > cell.x + 1 ? 2 : 0) | (eye.y < cell.y ? 4 : 0) | (eye.y > cell.y + 1 ? 8 : 0)
        | (eye.z < cell.z ? 16 : 0) | (eye.z > cell.z + 1 ? 32 : 0);
    return seen ? seen : 63;
}
// One cell's faces in `seen` and their edges, each edge once. A translucent
// mark over a see-through block changed with the eye's distance when its
// far side was drawn too: the pull toward the eye grows with distance, so the
// far side came out in front of the real block's near face or behind it.
inline CellSurface seenCellSurface(Cell cell, int seen) {
    CellSurface out;
    std::vector<std::pair<Point, Point>> edges;
    auto key = [](Point a, Point b) {
        auto less = [](Point p, Point q) { return std::tie(p.x, p.y, p.z) < std::tie(q.x, q.y, q.z); };
        return less(a, b) ? std::pair{a, b} : std::pair{b, a};
    };
    for (int f = 0; f < 6; ++f) {
        if (!(seen >> f & 1)) continue;
        CellFace face{cell, static_cast<Face>(f)};
        out.faces.push_back(face);
        auto v = faceVertices(face);
        for (int k = 0; k < 4; ++k) {
            auto e = key(v[static_cast<size_t>(k)], v[static_cast<size_t>((k + 1) % 4)]);
            if (std::find(edges.begin(), edges.end(), e) == edges.end()) edges.push_back(e);
        }
    }
    for (auto const& [a, b] : edges) out.lines.push_back({a, b});
    return out;
}
// The twelve edges of a box of whole cells, `low` to `high` inclusive: the
// outline of an area too large to build cell by cell.
inline std::vector<Line> boxOutline(Cell low, Cell high) {
    auto edges = wireBox({double(low.x), double(low.y), double(low.z)},
                         {double(high.x) + 1, double(high.y) + 1, double(high.z) + 1});
    return {edges.begin(), edges.end()};
}
// The cell meshes are built relative to: the first face's cell, else the
// first line's start.
inline Cell surfaceOrigin(std::span<CellFace const> faces, std::span<Line const> lines) {
    if (!faces.empty()) return faces.front().cell;
    if (!lines.empty()) return {static_cast<int>(lines.front().from.x), static_cast<int>(lines.front().from.y),
                                static_cast<int>(lines.front().from.z)};
    return {};
}
// The corners to upload, four per face in its winding. A material that
// culls (`bothWindings`) gets each face again reversed so it shows from
// inside too; a material that draws both sides must not, as a second quad
// in the same plane flickers.
inline std::vector<Point> faceCorners(std::span<CellFace const> faces, bool bothWindings) {
    std::vector<Point> out;
    out.reserve(faces.size() * (bothWindings ? 8 : 4));
    for (auto const& face : faces) {
        auto corners = faceVertices(face);
        out.insert(out.end(), corners.begin(), corners.end());
        if (bothWindings) out.insert(out.end(), corners.rbegin(), corners.rend());
    }
    return out;
}
// An outline over faces is faint so the block grid stays readable; full
// without faces, or where faces may not show (Vibrant Visuals).
inline float outlineAlpha(bool faces, bool strongLines) { return faces && !strongLines ? .45f : 1.f; }
}
