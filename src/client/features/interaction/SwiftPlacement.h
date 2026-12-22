#pragma once
#include <optional>

namespace lamium::interaction {
// L-59: held block placement without the game's delay, keeping Bedrock's
// held build rules (direction lock, bridging, interactive blocks). Vanilla
// passes buildDelayScale = 1.0 (buildingTickDelay = 200 ms = 4 ticks); 0 lets
// every continueBuildBlock call place, several a tick into free cells, the
// pace chosen after the prototype (1 tick fast enough, 2-3 ticks too slow). No brief-press guard:
// the maintainer declined one (2026-12-20) for its side effects.
inline constexpr float swiftPlacementScale = 0.0f;

// The scale to pass the game's own call, never slower than vanilla asked.
// Aimed at an interactive block (chest, door) the held call may use it
// instead of placing, or place in Sneak placement's stead: keep vanilla's
// pace there (L-59 placement only; seen 2026-12-20 on PR #126).
// So does a call that would add to a block of the held kind: a slab doubled
// at once and turtle eggs went in several at a time (maintainer 2026-12-22).
inline float swiftPlacementDelayScale(float vanillaScale, bool interactiveTarget, bool stacks) {
    if (interactiveTarget || stacks) return vanillaScale;
    return swiftPlacementScale < vanillaScale ? swiftPlacementScale : vanillaScale;
}
// The press whose block went into one of its kind, at the press or while held:
// the rest of that hold keeps vanilla's pace. The call after a slab doubled
// put the next one on top or beside in the same tick (seen 2026-12-22).
struct StackedPress {
    void note(bool held, unsigned press) { if (held) stacked = press; }
    bool slows(bool held, unsigned press) const { return held && stacked == press; }
    void reset() { stacked.reset(); }
private:
    std::optional<unsigned> stacked;
};
// Placement assist repeats a hold it took by itself every few auth inputs
// (one per tick), bypassing continueBuildBlock; Swift placement makes that
// every auth input too (L-59: the faster pace applies to its holds).
inline int heldRepeatAuths(int assistAuths, bool swift) {
    return swift && assistAuths > 1 ? 1 : assistAuths;
}
}
