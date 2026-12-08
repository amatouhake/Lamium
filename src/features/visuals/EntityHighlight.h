#pragma once
#include "overlay/Geometry.h"
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Entity highlight (BACKLOG L-449). Pure: the listed entity types and which
// of the entities in view get a box. The glue (WorldOverlay.cpp) reads the
// client's entities each frame and draws the boxes.
namespace lamium::visuals::entity_highlight {
inline constexpr size_t maxTypes = 32;
// Boxes drawn at most in one frame, nearest first (as Block highlight keeps
// the nearest faces).
inline constexpr size_t maxBoxes = 128;
// The rainbow's hue is quantized to this many colors, one line draw each; with
// the 3 s turn a box changes color 16 times a second (12 showed steps, the
// maintainer 2026-12-08).
inline constexpr size_t rainbowSteps = 48;
enum class Change { Added, Removed, Full, Invalid };
// Adds the type, or removes it when already listed.
inline Change toggle(std::vector<std::string>& types, std::string_view name) {
    if (name.empty()) return Change::Invalid;
    auto found = std::find(types.begin(), types.end(), name);
    if (found != types.end()) { types.erase(found); return Change::Removed; }
    if (types.size() >= maxTypes) return Change::Full;
    types.emplace_back(name);
    return Change::Added;
}
// Drops empty and repeated names, keeps the first of each and at most maxTypes.
inline void normalize(std::vector<std::string>& types) {
    std::vector<std::string> out;
    for (auto& name : types) {
        if (name.empty() || out.size() >= maxTypes || std::find(out.begin(), out.end(), name) != out.end()) continue;
        out.push_back(std::move(name));
    }
    types = std::move(out);
}
// What the list screen offers before anything is typed: entities people
// usually look for. Names missing from the game are skipped by the caller.
inline constexpr std::string_view suggestedNames[] = {
    "minecraft:villager_v2", "minecraft:wandering_trader", "minecraft:item", "minecraft:player", "minecraft:iron_golem",
    "minecraft:cat", "minecraft:wolf", "minecraft:horse", "minecraft:creeper", "minecraft:enderman", "minecraft:slime",
    "minecraft:armor_stand"};
// The language key of an entity type's name: vanilla keys leave out "minecraft:".
inline std::string nameKey(std::string_view identifier) {
    if (identifier.starts_with("minecraft:")) identifier.remove_prefix(10);
    return "entity." + std::string(identifier) + ".name";
}
inline bool listed(std::vector<std::string> const& types, std::string_view name) {
    return std::find(types.begin(), types.end(), name) != types.end();
}
// Whether to say that the limit left boxes out: once when it starts, and
// again only after the count fell well below the limit, as entities come and
// go at the edge of it.
struct CapNotice {
    bool capped = false;
    bool update(size_t seen, size_t limit) {
        if (seen > limit) { bool fresh = !capped; capped = true; return fresh; }
        if (seen <= limit * 3 / 4) capped = false;
        return false;
    }
};
// Set by the overlay (render thread) when boxes were left out; taken and
// cleared by the play frame to say so once.
inline std::atomic<size_t> cappedShown{0};
inline void reportCapped(size_t shown) { cappedShown.store(shown, std::memory_order_relaxed); }
inline size_t takeCapped() { return cappedShown.exchange(0, std::memory_order_relaxed); }
// An entity seen this frame: its box and its squared distance to the eye.
struct Seen {
    overlay::Point min, max;
    double distanceSquared = 0;
};
// Keeps the nearest `limit` boxes (reorders `seen`); true when some were left out.
inline bool keepNearest(std::vector<Seen>& seen, size_t limit) {
    if (seen.size() <= limit) return false;
    std::nth_element(seen.begin(), seen.begin() + static_cast<std::ptrdiff_t>(limit), seen.end(),
                     [](Seen const& a, Seen const& b) { return a.distanceSquared < b.distanceSquared; });
    seen.resize(limit);
    return true;
}
}
