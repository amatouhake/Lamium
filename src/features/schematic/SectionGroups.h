#pragma once
// Opaque face meshes of standing sections drawn as one (L-426): which cube
// of a placement's sections a section belongs to, and when a cube's
// sections may be joined into one mesh. A section stays 8 blocks wide and
// is rebuilt alone; a rebuild drops its cube's joined mesh until the cube
// has stood again.
#include <chrono>
#include <cstdint>
#include <tuple>

namespace lamium::schematic::groups {
using Key = std::tuple<int, int, int, int>; // placement, x, y, z: a section, or a cube of them
inline constexpr int span = 4;              // sections a side: 32 blocks
// A size the game is known to take: the sorted blended mesh holds as many.
inline constexpr std::uint64_t maxVertices = 120000;
// How long every section of a cube must have stood before they are joined.
inline constexpr std::chrono::milliseconds rest{1000};

inline int cubeOf(int section) { return section >= 0 ? section / span : -((span - 1 - section) / span); }
inline Key cubeOf(Key const& section) {
    return {std::get<0>(section), cubeOf(std::get<1>(section)), cubeOf(std::get<2>(section)), cubeOf(std::get<3>(section))};
}

// A cube's sections that no joined mesh draws, as they stand now.
struct Cube {
    int faces = 0;              // sections with opaque faces
    std::uint64_t vertices = 0; // in those
    bool unsettled = false;     // one is not built yet, will be built again, or was built within `rest`
};
// What one built section adds: `faceVertices` 0 without opaque faces.
inline void add(Cube& cube, std::uint32_t faceVertices, bool complete, bool due, std::chrono::nanoseconds stood) {
    if (!complete || due || stood < rest) cube.unsettled = true;
    if (!faceVertices) return;
    ++cube.faces;
    cube.vertices += faceVertices;
}
// One section alone gains nothing from a joined mesh.
inline bool joinable(Cube const& cube) { return !cube.unsettled && cube.faces >= 2 && cube.vertices <= maxVertices; }
} // namespace lamium::schematic::groups
