#pragma once
#include "overlay/SimulatedChunks.h"
#include <vector>

class LocalPlayer;
namespace lamium::map {
struct KnownPlayerChunk {
    double distance2;
    overlay::simulated::Chunk chunk;
    bool locator = false; // True when sourced from vanilla's locator state (may lag while moving).
};
// Other players whose X/Z the client can know: loaded players exactly, and
// the locator state for the rest (the same vanilla-owned source as the map's
// distant players, L-89). It is absent for players the locator hides, carries
// no dimension field, and can lag while someone moves.
std::vector<KnownPlayerChunk> otherPlayerChunks(LocalPlayer& self);
} // namespace lamium::map
