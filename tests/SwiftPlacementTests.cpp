#include "features/interaction/SwiftPlacement.h"
void check(bool, char const*);
void swiftPlacementTests() {
    using lamium::interaction::swiftPlacementDelayScale;
    check(swiftPlacementDelayScale(1.f, false, false) == 0.f, "L-59: held placement asks the game for no delay");
    check(swiftPlacementDelayScale(0.5f, false, false) == 0.f, "a smaller vanilla scale is still shortened");
    check(swiftPlacementDelayScale(-1.f, false, false) == -1.f, "never slower than the scale vanilla asked for");
    check(swiftPlacementDelayScale(1.f, true, false) == 1.f, "L-59: held use aimed at an interactive block keeps vanilla's pace");
    check(swiftPlacementDelayScale(1.f, false, true) == 1.f, "L-59: adding to a block of the held kind keeps vanilla's pace");
    using lamium::interaction::heldRepeatAuths;
    check(heldRepeatAuths(2, true) == 1, "L-59: Swift placement repeats the assist's held placement every auth input");
    check(heldRepeatAuths(2, false) == 2, "off, the assist keeps its own repeat");
    check(heldRepeatAuths(1, true) == 1, "never slower than the assist's own repeat");
}
