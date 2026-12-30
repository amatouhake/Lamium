#pragma once
#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>

// L-494: a shulker box that holds one kind of item shows that item small in the corner of its slot.
// L-514: a bar where durability has its own shows how many of the box's slots are in use.
namespace lamium::inspection::slot_item {
// One stack the box's `Items` list stores: its id and data value, which choose its icon.
struct Stored {
    std::string_view name;
    int damage = 0;
};
// Every stored stack is one kind: the same id and data value, so the same icon. Names, enchantments and counts are
// not looked at. An empty box, or an entry with no id, shows nothing.
inline bool oneKind(std::span<Stored const> stored) {
    if (stored.empty()) return false;
    auto const& first = stored.front();
    return std::all_of(stored.begin(), stored.end(), [&](Stored const& s) {
        return !s.name.empty() && s.name == first.name && s.damage == first.damage;
    });
}
inline int usedSlots(std::span<Stored const> stored) {
    return static_cast<int>(std::count_if(stored.begin(), stored.end(), [](Stored const& s) { return !s.name.empty(); }));
}
inline constexpr int boxSlots = 27;
// The bar's fill in whole units of durability's 12: none for an empty box, which shows no bar at all, at least one
// for anything in it, and all twelve only when every slot is in use.
inline constexpr int barUnits = 12;
inline int fullnessUnits(int used) {
    if (used <= 0) return 0;
    if (used >= boxSlots) return barUnits;
    return std::clamp((used * barUnits * 2 + boxSlots) / (boxSlots * 2), 1, barUnits - 1);
}
struct Corner {
    float x, y, size;
};
inline float cornerSize(float width, float height) { return std::max(1.f, std::round(std::min(width, height) / 2)); }
// Half the slot icon's box, in its bottom-right corner, where a stack's count goes (a box never stacks). The game's
// hotbar can sit on a half-unit position, so a game slot keeps its exact edge.
// `aboveBar`: the bar takes the icon's lowest 3.5 units (render/DurabilityBar.h), so the item ends where it starts.
inline constexpr float barClearance = 3.5f / 16;
inline Corner corner(float x, float y, float width, float height, bool aboveBar = false) {
    float const size = cornerSize(width, height);
    return {x + width - size, y + height - size - (aboveBar ? height * barClearance : 0), size};
}
// The Inventory HUD draws layered icons on whole GUI units; fractional layer positions showed seams.
inline Corner wholeCorner(float x, float y, float width, float height, bool aboveBar = false) {
    float const size = cornerSize(width, height);
    return {std::round(x + width) - size, std::round(y + height) - size - (aboveBar ? std::ceil(height * barClearance) : 0), size};
}
}
