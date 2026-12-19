#pragma once
#include <algorithm>

namespace lamium::interaction {
// L-59 prototype: shorten held block placement's delay without changing
// Bedrock's held build rules (direction lock, bridging, interactive blocks).
// Vanilla passes buildDelayScale = 1.0 (buildingTickDelay = 200 ms = 4 ticks).
inline constexpr int minSwiftPlacementTicks = 1;
inline constexpr int maxSwiftPlacementTicks = 3;

inline int clampSwiftPlacementTicks(int ticks) {
    return std::clamp(ticks, minSwiftPlacementTicks, maxSwiftPlacementTicks);
}
// The scale to pass the game's own call: the setting in ticks, never slower
// than the scale vanilla asked for.
inline float swiftPlacementDelayScale(int intervalTicks, float vanillaScale) {
    int const clamped = clampSwiftPlacementTicks(intervalTicks);
    float const scaled = clamped <= 1 ? 0.0f : static_cast<float>(clamped) * 0.25f;
    return scaled < vanillaScale ? scaled : vanillaScale;
}
}
