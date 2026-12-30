#include "features/inspection/SlotItem.h"
#include <cmath>
#include <vector>
void check(bool, char const*);
void slotItemTests() {
    using namespace lamium::inspection::slot_item;
    using List = std::vector<Stored>;
    check(!oneKind(List{}), "an empty box shows nothing");
    check(oneKind(List{{"minecraft:stone", 0}}), "one stack is one kind");
    check(oneKind(List{{"minecraft:stone", 0}, {"minecraft:stone", 0}, {"minecraft:stone", 0}}),
          "the same item in several slots is one kind");
    check(!oneKind(List{{"minecraft:stone", 0}, {"minecraft:dirt", 0}}), "two items show nothing");
    check(!oneKind(List{{"minecraft:potion", 5}, {"minecraft:potion", 7}}),
          "the same id with another data value is another icon, so another kind");
    check(!oneKind(List{{"minecraft:stone", 0}, {"", 0}}), "an entry with no id shows nothing");
    auto slot = corner(100, 50, 16, 16);
    check(slot.x == 108 && slot.y == 58 && slot.size == 8, "a 16-unit icon gets an 8-unit one in its bottom-right corner");
    auto halfUnit = corner(10.5f, 20.5f, 16, 16);
    check(halfUnit.x == 18.5f && halfUnit.y == 28.5f && halfUnit.size == 8,
          "a slot on a half-unit position keeps its exact bottom-right edge");
    auto scaled = wholeCorner(10.4f, 20.4f, 24, 24);
    check(scaled.size == 12 && scaled.x + scaled.size == 34 && scaled.y + scaled.size == 44,
          "the Inventory HUD's corner ends at its rounded bottom-right edge");
    check(usedSlots(List{}) == 0 && usedSlots(List{{"minecraft:stone", 0}, {"minecraft:dirt", 0}, {"", 0}}) == 2,
          "L-514: slots in use are counted whatever is in them; an entry with no id is none");
    check(fullnessUnits(0, false) == 0 && fullnessUnits(1, false) == 1 && fullnessUnits(26, false) == barUnits - 1
              && fullnessUnits(27, false) == barUnits - 1 && fullnessUnits(27, true) == fullUnits,
          "L-514: an empty box has no bar, one slot shows, and only a full box fills it");
    check(fullnessUnits(14, false) == 6 && fullnessUnits(9, false) == 4, "the bar grows with the slots in use");
    List stacks(27, {"minecraft:stone", 0, 64, 64});
    stacks[3] = {"minecraft:ender_pearl", 0, 16, 16};
    stacks[4] = {"minecraft:diamond_sword", 0, 1, 1};
    check(boxFull(stacks), "every stack at its own limit is a full box");
    stacks[26].count = 63;
    check(!boxFull(stacks), "room left on the last stack is not a full box");
    stacks[26] = {"addon:gone", 0, 64, 0};
    check(!boxFull(stacks), "a stack whose limit is not known is never called full");
    stacks[26] = {"minecraft:stone", 0, 64, 64};
    stacks.pop_back();
    check(!boxFull(stacks), "full stacks with a slot free are not a full box");
    check(fullnessRatio(1, false) == 0 && fullnessRatio(27, false) == almostFull && fullnessRatio(27, true) == 1.f
              && fullnessRatio(14, false) > fullnessRatio(9, false),
          "the bar's color climbs durability's ramp and reaches its end only when the box is full");
    auto over = overBar(100, 50, 16, 16, 3);
    check(std::round(over.size * 3) == 32 && std::round(over.x * 3) == 308 && std::round(over.y * 3) == 152,
          "with the bar on, the item is in the middle, two units up, two screen pixels to each of its own at GUI scale 3");
    check(overBar(100, 50, 16, 16, 1).size == 10, "where no whole multiple is large enough it keeps ten units");
    for (int scale = 2; scale <= 8; ++scale)
        for (float size : {16.f, 24.f, 32.f}) {
            auto at = overBar(100, 50, size, size, 1 / static_cast<double>(1.f / static_cast<float>(scale)));
            float const pixels = at.size * scale;
            check(std::abs(pixels - std::round(pixels / 16) * 16) < 0.01f && at.size >= size / 2 - 0.01f,
                  "a flat item's pixels are all the same size at every GUI scale");
            check(std::abs(at.x * scale - std::round(at.x * scale)) < 0.01f && at.x >= 100 && at.y >= 50
                      && at.y + at.size <= 50 + size * 12.5f / 16 + 0.51f / scale,
                  "it starts on a screen pixel, inside the icon and clear of the bar");
        }
}
