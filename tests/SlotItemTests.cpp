#include "features/inspection/SlotItem.h"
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
    check(fullnessUnits(0) == 0 && fullnessUnits(1) == 1 && fullnessUnits(26) == barUnits - 1 && fullnessUnits(27) == fullUnits,
          "L-514: an empty box has no bar, one slot shows, and only a full box fills it");
    check(fullnessUnits(14) == 6 && fullnessUnits(9) == 4 && fullnessUnits(40) == fullUnits, "the bar grows with the slots in use");
    check(fullnessRatio(1) == 0 && fullnessRatio(26) == almostFull && fullnessRatio(27) == 1.f && fullnessRatio(14) > fullnessRatio(9),
          "the bar's color climbs durability's ramp and reaches its end only when the box is full");
    auto over = overBar(100, 50.5f, 16, 16);
    check(over.x == 104 && over.y == 53.5f && over.size == 8, "with the bar on, the item is in the middle, one unit up");
    auto wholeOver = wholeOverBar(100, 50, 24, 24);
    check(wholeOver.x == 106 && wholeOver.y == 54 && wholeOver.y + wholeOver.size <= 50 + 24 * 12.5f / 16,
          "the Inventory HUD's stays on whole units and clear of the bar");
}
