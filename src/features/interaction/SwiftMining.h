#pragma once
#include <vector>
#include "features/interaction/AutomationInput.h"

namespace lamium::interaction {
// Swift mining (L-493): while the attack button is held, a block break is
// followed by one release+press pair, because releasing clears the game's
// 250 ms post-break cooldown and the next break can start at once. The pair
// ends pressed, like a Fast click burst, so it never lets go of a button the
// user holds; it is input a player could produce by hand. Nothing is held
// between updates, so nothing can stick.
class SwiftMining {
public:
    void configure(bool on) {
        enabled = on;
        if (!on) pending = false;
    }
    bool on() const { return enabled; }
    // The client player broke a block. Remembered until the next input
    // update; several breaks in one update still re-press once.
    void broken() { pending = true; }
    // Focus loss, screen or world change: a break before it is not re-pressed.
    void reset() { pending = false; }
    // Once per native input update. The pair is emitted only when the button
    // is still held (physically or synthetically); a break with the button
    // already released needs nothing.
    std::vector<InputEdge> update(bool held) {
        if (!pending) return {};
        pending = false;
        if (!enabled || !held) return {};
        return {InputEdge::Release, InputEdge::Press};
    }

private:
    bool enabled = false, pending = false;
};
}
