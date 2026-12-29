#pragma once
#include "features/map/MapRegion.h"
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// The blocks under the map's colors (L-509): a saved column keeps its block
// and one multiplier beside its color, so the map can be drawn in the looks
// of today's resource packs. Pure; Minimap.cpp reads the looks.
namespace lamium::map {
// Block states by a small number, for as long as the game runs. A state is
// the game's own description of it (name, states, version) as binary NBT.
// Any thread.
class BlockStates {
    mutable std::mutex mutex;
    std::unordered_map<std::string_view, std::uint16_t> ids;
    std::deque<std::string> states; // Never moved: `ids` points into it.
    size_t foreign = 0;             // Of them, first heard of from another player.
    std::uint16_t add(std::string_view state) {
        if (states.size() >= maxStates) return 0;
        states.emplace_back(state);
        auto id = static_cast<std::uint16_t>(states.size());
        ids.emplace(states.back(), id);
        return id;
    }
public:
    static constexpr size_t maxLength = 4096, maxStates = 65535;
    // 0 when it cannot be kept; the column then only has its color.
    std::uint16_t intern(std::string_view state) {
        if (state.empty() || state.size() > maxLength) return 0;
        std::lock_guard lock(mutex);
        if (auto found = ids.find(state); found != ids.end()) return found->second;
        return add(state);
    }
    // 0 when it is not kept.
    std::uint16_t find(std::string_view state) const {
        std::lock_guard lock(mutex);
        auto found = ids.find(state);
        return found == ids.end() ? std::uint16_t(0) : found->second;
    }
    // One another player sent, while there are fewer than `most` of these.
    std::uint16_t internForeign(std::string_view state, size_t most) {
        if (state.empty() || state.size() > maxLength) return 0;
        std::lock_guard lock(mutex);
        if (auto found = ids.find(state); found != ids.end()) return found->second;
        if (foreign >= most) return 0;
        auto id = add(state);
        if (id) ++foreign;
        return id;
    }
    std::string state(std::uint16_t id) const {
        std::lock_guard lock(mutex);
        return id && id <= states.size() ? states[id - 1u] : std::string{};
    }
};
inline BlockStates& blockStates() {
    static BlockStates states;
    return states;
}

// A block's look in the packs in use, by its number: its top texture's
// average, or one of these two.
inline constexpr std::uint32_t lookUnread = 0; // Not asked for yet.
inline constexpr std::uint32_t lookNone = 1;   // The game has no such block, or it has no texture.
using Looks = std::vector<std::uint32_t>;
inline std::uint32_t lookOf(Looks const& looks, std::uint16_t block) {
    return block < looks.size() ? looks[block] : lookUnread;
}
// A column's color with its block's look; the saved color without one.
inline std::uint32_t colorNow(Column const& column, std::uint32_t look) {
    return (column.color >> 24) && column.block && (look >> 24) ? lookColor(look, column.tint) : column.color;
}
// The region's colors with today's looks. Blocks not read yet keep the saved
// color and are named in `unread`, once each.
inline std::vector<std::uint32_t> colorsNow(RegionData const& region, Looks const& looks, std::vector<std::uint16_t>& unread) {
    auto out = region.colors;
    std::unordered_map<std::uint16_t, bool> named;
    for (size_t i = 0; i < out.size(); ++i) {
        auto block = region.blocks[i];
        if (!block) continue;
        auto look = lookOf(looks, block);
        if (look == lookUnread) {
            if (named.emplace(block, true).second) unread.push_back(block);
        } else out[i] = colorNow(region.at(i), look);
    }
    return out;
}
}
