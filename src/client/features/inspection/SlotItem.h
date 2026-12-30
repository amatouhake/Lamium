#pragma once
#include "features/inspection/render/PreviewLayout.h"
#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>

// L-494: a shulker box that holds one kind of item shows that item small in the corner of its slot.
// L-514: a bar where durability has its own shows how many of the box's slots are in use.
namespace lamium::inspection::slot_item {
// One stack the box's `Items` list stores: its id and data value, which choose its icon, how many it has and how many
// it can have (0: not known).
struct Stored {
    std::string_view name;
    int damage = 0;
    int count = 0, most = 0;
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
// Nothing more fits: every slot is in use and every stack is as large as it gets.
inline bool boxFull(std::span<Stored const> stored) {
    return usedSlots(stored) >= boxSlots
        && std::all_of(stored.begin(), stored.end(), [](Stored const& s) { return s.most > 0 && s.count >= s.most; });
}
// The bar's fill in whole units of durability's 12: none for an empty box, which shows no bar at all, at least one
// for anything in it, and only for a full box the whole strip, one unit more than durability ever fills.
inline constexpr int barUnits = 12, fullUnits = 13;
inline int fullnessUnits(int used, bool full) {
    if (used <= 0) return 0;
    if (full) return fullUnits;
    return std::clamp((used * barUnits * 2 + boxSlots) / (boxSlots * 2), 1, barUnits - 1);
}
// Where the bar's color is on durability's ramp (render/DurabilityBar.h): red with one slot in use to lime with
// all. Green, the ramp's end, is only for a full box, so room left on the last stacks shows in the color too.
inline constexpr float almostFull = 0.625f;
inline float fullnessRatio(int used, bool full) {
    if (full) return 1.f;
    return std::clamp(used - 1, 0, boxSlots - 1) * almostFull / (boxSlots - 1);
}
struct Corner {
    float x, y, size;
};
inline float cornerSize(float width, float height) { return std::max(1.f, std::round(std::min(width, height) / 2)); }
// Half the slot icon's box, in its bottom-right corner, where a stack's count goes (a box never stacks). The game's
// hotbar can sit on a half-unit position, so a game slot keeps its exact edge.
inline Corner corner(float x, float y, float width, float height) {
    float const size = cornerSize(width, height);
    return {x + width - size, y + height - size, size};
}
// With the bar on, which would cross the corner: the middle of the icon, `overBarRise` of its 16 units up. A flat
// item's picture is 16 pixels wide, so at a size that is not a multiple of 16 screen pixels some of its columns come
// out thinner than others: the largest such multiple that ends above the bar, unless that is under half the icon.
inline constexpr float overBarRise = 2;
inline Corner overBar(float x, float y, float width, float height, double pixelsPerUnit, float rise = overBarRise) {
    float const icon = std::min(width, height);
    float size = std::max(1.f, icon * 10 / 16);
    if (std::isfinite(pixelsPerUnit) && pixelsPerUnit > 0) {
        // A thousandth of a pixel for the scale's rounding: the game keeps its inverse in a float.
        double const crisp = std::floor((icon * 11 / 16 * pixelsPerUnit + 0.001) / 16) * 16 / pixelsPerUnit;
        if (crisp + 0.001 >= icon / 2) size = static_cast<float>(crisp);
    }
    return {render::onPixel(x + (width - size) / 2, pixelsPerUnit),
            render::onPixel(y + (height - size) / 2 - height / 16 * rise, pixelsPerUnit), size};
}
// The Inventory HUD draws layered icons on whole GUI units; fractional layer positions showed seams.
inline Corner wholeCorner(float x, float y, float width, float height) {
    float const size = cornerSize(width, height);
    return {std::round(x + width) - size, std::round(y + height) - size, size};
}
}
