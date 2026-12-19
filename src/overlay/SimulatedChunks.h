#pragma once
#include "overlay/Geometry.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <tuple>
#include <vector>

// Simulated chunks (BACKLOG L-249): the outer edge of the chunks the game
// ticks around players, as a sparse lattice independent of the terrain:
// vertical lines at the edge's chunk corners and the edge redrawn every 16
// blocks of height. Pure: the area's shape, its outer edge and the lattice.
namespace lamium::overlay::simulated {
inline constexpr int levelSpacing = 16; // blocks between the horizontal lines
inline constexpr float ringAlpha = .4f;  // the horizontal edge lines
inline constexpr float postAlpha = .65f; // the vertical corner lines
inline constexpr int maxRange = 32;      // a larger number reads as unknown
inline constexpr size_t maxPlayers = 64; // the nearest other players' areas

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
struct Lattice {
    std::vector<Line> rings; // the outer edge at each 16-block level
    std::vector<Line> posts; // full-height lines at its chunk corners
    bool operator==(Lattice const&) const = default;
};
// The heights of the horizontal lines: multiples of 16 inside [minY, maxY].
inline std::vector<int> latticeLevels(int minY, int maxY) {
    std::vector<int> levels;
    if (maxY < minY) return levels;
    int const first = static_cast<int>(std::ceil(minY / double(levelSpacing))) * levelSpacing;
    for (int y = first; y <= maxY; y += levelSpacing) levels.push_back(y);
    return levels;
}
// The lattice along the edges. Touching pieces of a straight side join, so a
// long boundary does not redraw every chunk seam at every height.
inline Lattice lattice(std::span<Edge const> edges, int minY, int maxY) {
    Lattice out;
    auto const levels = latticeLevels(minY, maxY);
    std::map<std::tuple<bool, int, int>, std::vector<std::pair<int, int>>> pieces;
    std::set<std::pair<int, int>> corners;
    for (auto const& edge : edges) {
        int const fixed = edge.alongX ? edge.z : edge.x;
        int const start = edge.alongX ? edge.x : edge.z;
        for (int y : levels) pieces[{edge.alongX, fixed, y}].push_back({start, start + 16});
        corners.insert({edge.x, edge.z});
        corners.insert({edge.alongX ? edge.x + 16 : edge.x, edge.alongX ? edge.z : edge.z + 16});
    }
    for (auto& [key, runs] : pieces) {
        std::sort(runs.begin(), runs.end());
        int start = 0, end = 0;
        bool open = false;
        auto close = [&] {
            if (!open) return;
            auto const [alongX, fixed, y] = key;
            if (alongX) out.rings.push_back({{double(start), double(y), double(fixed)}, {double(end), double(y), double(fixed)}});
            else out.rings.push_back({{double(fixed), double(y), double(start)}, {double(fixed), double(y), double(end)}});
        };
        for (auto [from, to] : runs) {
            if (open && from <= end) {
                end = std::max(end, to);
                continue;
            }
            close();
            start = from;
            end = to;
            open = true;
        }
        close();
    }
    for (auto [x, z] : corners) out.posts.push_back({{double(x), double(minY), double(z)}, {double(x), double(maxY), double(z)}});
    return out;
}
// Merged outer edges in chunk coordinates for the maps (L-490). An edge with
// `locator` true comes only from locator-based distant players, whose X/Z can
// lag while they move.
struct MapEdge {
    int x0, z0, x1, z1;
    bool locator = false;
    auto operator<=>(MapEdge const&) const = default;
};
inline std::vector<MapEdge> mapOuterEdges(std::span<Chunk const> exactPlayers,
                                          std::span<Chunk const> locatorPlayers, int range) {
    std::vector<MapEdge> out;
    if (range < 1 || range > maxRange) return out;
    auto const exact = area(exactPlayers, range);
    auto const locator = area(locatorPlayers, range);
    if (exact.empty() && locator.empty()) return out;
    std::set<Chunk> all = exact;
    all.insert(locator.begin(), locator.end());
    std::map<std::tuple<bool, int, bool>, std::vector<std::pair<int, int>>> pieces;
    auto has = [&](int x, int z) { return all.count({x, z}) > 0; };
    for (auto const& c : all) {
        bool const locOnly = exact.count(c) == 0;
        if (!has(c.x, c.z - 1)) pieces[{true, c.z, locOnly}].push_back({c.x, c.x + 1});
        if (!has(c.x, c.z + 1)) pieces[{true, c.z + 1, locOnly}].push_back({c.x, c.x + 1});
        if (!has(c.x - 1, c.z)) pieces[{false, c.x, locOnly}].push_back({c.z, c.z + 1});
        if (!has(c.x + 1, c.z)) pieces[{false, c.x + 1, locOnly}].push_back({c.z, c.z + 1});
    }
    for (auto& [key, runs] : pieces) {
        auto const [alongX, fixed, locOnly] = key;
        std::sort(runs.begin(), runs.end());
        int start = runs[0].first, end = runs[0].second;
        auto close = [&] {
            if (alongX) out.push_back({start, fixed, end, fixed, locOnly});
            else out.push_back({fixed, start, fixed, end, locOnly});
        };
        for (size_t i = 1; i < runs.size(); ++i) {
            if (runs[i].first <= end) end = std::max(end, runs[i].second);
            else { close(); start = runs[i].first; end = runs[i].second; }
        }
        close();
    }
    return out;
}
} // namespace lamium::overlay::simulated
