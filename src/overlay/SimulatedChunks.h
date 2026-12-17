#pragma once
#include "overlay/Geometry.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <span>
#include <vector>

// Simulated chunks (BACKLOG L-249): the outer edge of the chunks the game
// ticks around players, as a curtain standing on the ground along the chunk
// lines. Pure: the area's shape, its outer edge and the curtain's pieces.
namespace lamium::overlay::simulated {
inline constexpr double curtainHeight = 14; // blocks above the ground
inline constexpr float curtainAlpha = .3f;  // at the foot, fading to 0 at the top
inline constexpr float footAlpha = .85f;    // the solid line at the foot
inline constexpr float throughShare = .3f;  // the pass drawn through blocks
inline constexpr int maxRange = 32;         // a larger number reads as unknown
inline constexpr size_t maxPlayers = 64;    // the nearest other players' areas

struct Chunk {
    int x, z;
    auto operator<=>(Chunk const&) const = default;
};
inline Chunk chunkAt(double x, double z) {
    return {static_cast<int>(std::floor(x / 16)), static_cast<int>(std::floor(z / 16))};
}
// The game's rule, read in game (L-249 "Known"): chunk offsets from the
// player's chunk within the range on both axes, and the corners cut.
inline bool inRange(int dx, int dz, int range) {
    return std::abs(dx) <= range && std::abs(dz) <= range && std::abs(dx) + std::abs(dz) <= range + 1;
}
// A range the game reports, or nothing when it does not (0) or the number
// cannot be one.
inline std::optional<int> knownRange(long long reported) {
    if (reported < 1 || reported > maxRange) return std::nullopt;
    return static_cast<int>(reported);
}
// Every chunk within range of any of the players' chunks, as one area.
inline std::set<Chunk> area(std::span<Chunk const> players, int range) {
    std::set<Chunk> chunks;
    if (range < 1 || range > maxRange) return chunks;
    for (auto const& center : players)
        for (int dz = -range; dz <= range; ++dz)
            for (int dx = -range; dx <= range; ++dx)
                if (inRange(dx, dz, range)) chunks.insert({center.x + dx, center.z + dz});
    return chunks;
}
// One chunk side with no chunk of the area beyond it: the line from (x, z)
// 16 blocks along x (alongX) or z, the area's chunk lying on the `inside`
// side (+1: the larger coordinate, -1: the smaller).
struct Edge {
    int x, z;
    bool alongX;
    int inside;
    auto operator<=>(Edge const&) const = default;
};
inline std::vector<Edge> outerEdges(std::set<Chunk> const& chunks) {
    std::vector<Edge> edges;
    auto has = [&](int x, int z) { return chunks.count({x, z}) > 0; };
    for (auto const& c : chunks) {
        int const x = c.x * 16, z = c.z * 16;
        if (!has(c.x, c.z - 1)) edges.push_back({x, z, true, 1});
        if (!has(c.x, c.z + 1)) edges.push_back({x, z + 16, true, -1});
        if (!has(c.x - 1, c.z)) edges.push_back({x, z, false, 1});
        if (!has(c.x + 1, c.z)) edges.push_back({x + 16, z, false, -1});
    }
    return edges;
}
struct Face {
    std::array<Point, 4> corners; // foot start, foot end, top end, top start
    std::array<float, 4> alpha;
};
struct Curtain {
    std::vector<Face> faces;
    std::vector<Line> foot;
    bool operator==(Curtain const&) const = default;
};
// The curtain along the edges. `ground(x, z)` gives the height a block
// column's surface stands at (the Y of the space above its top block), or
// nothing where the column is not known (not loaded). Each block step of a
// line stands on the higher of the two columns beside it, so the curtain
// follows slopes and cliff tops; steps at one height are joined into one
// face, and the foot line climbs between steps.
template <class Ground>
Curtain curtain(std::span<Edge const> edges, Ground&& ground) {
    Curtain out;
    for (auto const& edge : edges) {
        auto at = [&](int step, double y) {
            return edge.alongX ? Point{double(edge.x + step), y, double(edge.z)} : Point{double(edge.x), y, double(edge.z + step)};
        };
        auto base = [&](int step) -> std::optional<int> {
            int const along = (edge.alongX ? edge.x : edge.z) + step;
            int const line = edge.alongX ? edge.z : edge.x;
            int const in = edge.inside > 0 ? line : line - 1, out = edge.inside > 0 ? line - 1 : line;
            auto a = edge.alongX ? ground(along, in) : ground(in, along);
            auto b = edge.alongX ? ground(along, out) : ground(out, along);
            if (a && b) return std::max(*a, *b);
            return a ? a : b;
        };
        std::optional<int> runY;
        int runStart = 0;
        auto close = [&](int end) {
            if (!runY) return;
            double const y = *runY;
            out.faces.push_back({{at(runStart, y), at(end, y), at(end, y + curtainHeight), at(runStart, y + curtainHeight)},
                                 {curtainAlpha, curtainAlpha, 0.f, 0.f}});
            out.foot.push_back({at(runStart, y), at(end, y)});
        };
        for (int step = 0; step < 16; ++step) {
            auto y = base(step);
            if (y != runY) {
                close(step);
                if (y && runY) out.foot.push_back({at(step, *runY), at(step, *y)});
                runY = y, runStart = step;
            }
        }
        close(16);
    }
    return out;
}
} // namespace lamium::overlay::simulated
