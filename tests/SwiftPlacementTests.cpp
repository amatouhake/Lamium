#include "features/interaction/SwiftPlacement.h"
void check(bool, char const*);
void swiftPlacementTests() {
    using lamium::interaction::clampSwiftPlacementTicks;
    using lamium::interaction::swiftPlacementDelayScale;
    using lamium::interaction::maxSwiftPlacementTicks;
    using lamium::interaction::minSwiftPlacementTicks;
    check(clampSwiftPlacementTicks(0) == minSwiftPlacementTicks && clampSwiftPlacementTicks(-5) == minSwiftPlacementTicks,
          "the interval never goes under one tick");
    check(clampSwiftPlacementTicks(2) == 2, "a value inside the range stays");
    check(clampSwiftPlacementTicks(4) == maxSwiftPlacementTicks && clampSwiftPlacementTicks(100) == maxSwiftPlacementTicks,
          "the interval never goes over three ticks");
    check(swiftPlacementDelayScale(1, 1.f) == 0.f, "L-59: one tick asks the game for no delay");
    check(swiftPlacementDelayScale(2, 1.f) == 0.5f, "two ticks scale the delay by a half");
    check(swiftPlacementDelayScale(3, 1.f) == 0.75f, "three ticks scale the delay by three quarters");
    check(swiftPlacementDelayScale(1, 0.5f) == 0.f, "the scale still shortens a smaller vanilla scale");
    check(swiftPlacementDelayScale(3, 0.5f) == 0.5f, "L-59: never slower than the scale vanilla asked for");
    check(swiftPlacementDelayScale(0, 1.f) == 0.f && swiftPlacementDelayScale(9, 1.f) == 0.75f,
          "a setting outside the range is clamped, not trusted");
}
