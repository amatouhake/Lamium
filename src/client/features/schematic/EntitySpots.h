#pragma once
// A missing entity to draw as its model, and the key of a frame's set of
// them (L-426): while the key holds, the meshes built for them are kept.
#include "features/schematic/Placement.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace lamium::schematic::models {
struct Spot {
    Position at;            // world position of the feet
    std::string identifier; // minecraft:wolf
    float yaw = 0;          // world facing, degrees (0 = south)
};
// Changes when a spot is added, removed, moved, turned, renamed or
// reordered, or when `look` (what the meshes were built with) does.
inline std::uint64_t spotsKey(std::vector<Spot> const& spots, std::uint64_t look) {
    std::uint64_t key = 1469598103934665603ull;
    auto mix = [&](std::uint64_t value) { key = (key ^ value) * 1099511628211ull; };
    auto bits = [](double value) {
        std::uint64_t out;
        std::memcpy(&out, &value, sizeof out);
        return out;
    };
    mix(look);
    mix(spots.size());
    for (auto const& spot : spots) {
        mix(bits(spot.at.x));
        mix(bits(spot.at.y));
        mix(bits(spot.at.z));
        mix(bits(spot.yaw));
        for (unsigned char c : spot.identifier) mix(c);
        mix(0x100); // ends the name
    }
    return key;
}
} // namespace lamium::schematic::models
