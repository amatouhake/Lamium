#pragma once
#include "overlay/LightOverlay.h"

// Redstone power overlay (BACKLOG L-414): the power (0-15) of redstone dust
// as floor digits, drawn like the light overlay's. Only the dust's own block
// state is read: it follows the server, a comparator's level does not.
namespace lamium::overlay {
struct RedstoneMarker {
    Cell wire;
    unsigned power = 0;
    bool operator==(RedstoneMarker const&) const = default;
};
// Every dust cell in an inclusive box, at most one chunk column of the
// tallest dimension; `sample` returns a power only for a loaded dust cell.
template <class Sample>
std::vector<RedstoneMarker> sampleRedstoneBox(Cell low, Cell high, Sample&& sample) {
    if (low.x > high.x || low.y > high.y || low.z > high.z
        || double(high.x) - low.x > 128 || double(high.z) - low.z > 128 || double(high.y) - low.y > 512)
        throw std::invalid_argument("Redstone overlay range out of bounds");
    std::vector<RedstoneMarker> result;
    for (int x = low.x; x <= high.x; ++x)
        for (int z = low.z; z <= high.z; ++z)
            for (int y = low.y; y <= high.y; ++y) {
                Cell cell{x, y, z};
                auto power = sample(cell);
                if (power && *power >= 0 && *power <= 15) result.push_back({cell, static_cast<unsigned>(*power)});
            }
    return result;
}
// The dust lies in its own cell, a little above the floor: the digits sit
// above a sixteenth of a block so the dust's face does not cover them (at
// 3 cm it did from some angles, 2026-12-08).
inline constexpr double redstoneDigitLift = .07, redstoneLineLift = .073;
// Unpowered dust still reads 0, told apart by a grey at full ink: no signal
// and 1 mean very different things, and a fainter white read like a digit
// (maintainer 2026-12-08).
inline constexpr float redstoneZeroGrey = .55f;
struct RedstoneTint { float r, g, b, a; };
inline RedstoneTint redstoneTint(unsigned power, float ink) {
    float const shade = power ? 1.f : redstoneZeroGrey;
    return {shade, shade, shade, ink};
}
inline void appendRedstoneQuads(std::vector<Quad>& quads, RedstoneMarker const& marker, Facing facing) {
    for (auto r : lightDigitRects(marker.power))
        quads.push_back({{floorPoint(marker.wire, facing, r.u0, r.v0, redstoneDigitLift),
                          floorPoint(marker.wire, facing, r.u1, r.v0, redstoneDigitLift),
                          floorPoint(marker.wire, facing, r.u1, r.v1, redstoneDigitLift),
                          floorPoint(marker.wire, facing, r.u0, r.v1, redstoneDigitLift)}});
}
inline void appendRedstoneLines(std::vector<Line>& lines, RedstoneMarker const& marker, Facing facing) {
    for (auto s : lightDigitStrokes(marker.power))
        lines.push_back({floorPoint(marker.wire, facing, s.u0, s.v0, redstoneLineLift),
                         floorPoint(marker.wire, facing, s.u1, s.v1, redstoneLineLift)});
}
}
