#pragma once
#include <vector>
#include "features/interaction/AutomationInput.h"

namespace lamium::interaction {
// Swift mining (L-493): while the attack button is held, a block break is
// followed by one release+press, because releasing clears the game's 250 ms
// post-break cooldown and the next break can start at once. The game reads
// button state per tick, not per input update (measured 2026-12-19: a
// release and press inside one update never reach it), so the release spans
// two tick boundaries before the press; the pair ends pressed, like a Fast
// click burst, and never lets go of a button the user holds. It is input a
// player could produce by hand, only with tick-exact timing.
class SwiftMining {
public:
    void configure(bool on) {
        enabled = on;
        if (!on) { pending = false; pressing = false; pressAfter = 0; }
    }
    bool on() const { return enabled; }
    // The client player broke a block. Remembered until the next input
    // update; several breaks in one update still re-press once.
    void broken() { pending = true; }
    // Focus loss, screen or world change: forget anything pending.
    void reset() { pending = false; pressing = false; pressAfter = 0; }
    // Once per client tick: the release ages toward the re-press.
    void tick() { if (pressAfter > 0) --pressAfter; }
    // Once per native input update. Nothing happens when the button is not
    // held (physically or synthetically): a break with the button already
    // released needs nothing, and a physical release since then cancels the
    // pair.
    std::vector<InputEdge> update(bool held) {
        if (!held) { pending = false; pressing = false; pressAfter = 0; return {}; }
        if (pressAfter == 0 && pressing) {
            pressing = false;
            return {InputEdge::Press};
        }
        if (!pending) return {};
        pending = false;
        if (!enabled) return {};
        pressing = true;
        pressAfter = 2;
        return {InputEdge::Release};
    }

private:
    bool enabled = false, pending = false, pressing = false;
    int pressAfter = 0;
};
}
