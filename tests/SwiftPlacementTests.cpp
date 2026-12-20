#include "features/interaction/SwiftPlacement.h"
void check(bool, char const*);
void swiftPlacementTests() {
    using lamium::interaction::swiftPlacementDelayScale;
    check(swiftPlacementDelayScale(1.f) == 0.f, "L-59: held placement asks the game for no delay");
    check(swiftPlacementDelayScale(0.5f) == 0.f, "a smaller vanilla scale is still shortened");
    check(swiftPlacementDelayScale(-1.f) == -1.f, "never slower than the scale vanilla asked for");
}
