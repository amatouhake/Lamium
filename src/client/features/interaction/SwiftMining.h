#pragma once
#include <algorithm>
#include <limits>
#include <optional>
#include <vector>
#include "features/interaction/AutomationInput.h"

namespace lamium::interaction {
// Which breaks the release may follow (L-518). A server can be behind the client's break by a good part of its
// length; a release meanwhile cancels the server's, and the block comes back, again and again. Seen once, breaks
// about as long or longer go on holding as vanilla does. Pos: anything with ==; block: an identity, never read.
template <class Pos> class ReleaseGate {
public:
    // A block refilled later than this (a cobblestone generator) is a new one.
    static constexpr long long backWithinMs = 500;
    // Before each of the game's destroy calls; `progress` as it stands then. True when a cancelled break was learned.
    bool mining(Pos const& pos, void const* block, float progress, long long now) {
        if (progress <= 0) began = now; // the game's cooldown counts for nothing
        if (!last || !(last->pos == pos) || last->block != block || now - last->at > backWithinMs) return false;
        slow = std::min(slow, last->took * 3 / 4);
        last.reset();
        return true;
    }
    // The client broke the block and the game's cooldown began: whether the release may follow.
    bool broke(Pos const& pos, void const* block, long long now) {
        long long const took = now - began;
        began = now;
        last.reset();
        if (took > 0 && took >= slow) return false;
        last = Break{pos, block, now, took};
        return true;
    }
    long long slowMs() const { return slow; }
    void reset() { *this = {}; }

private:
    struct Break { Pos pos; void const* block; long long at, took; };
    std::optional<Break> last;
    long long began = 0, slow = std::numeric_limits<long long>::max();
};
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
    // Switching off starts no new pair, but a release that already went out
    // still gets its press: without it the game keeps a released button the
    // player physically holds, and breaking stops until a real re-press.
    void configure(bool on) {
        enabled = on;
        if (!on) pending = false;
    }
    bool on() const { return enabled; }
    // A release went out whose press has not: the pair must complete no
    // matter what the switch says now.
    bool pressOwed() const { return pressing; }
    // The client player broke a block. Remembered until the next input
    // update; several breaks in one update still re-press once.
    void broken() { pending = true; }
    // Focus loss, screen or world change: forget anything pending, an owed
    // press too. Delivering it there is the unsafe direction: the press would
    // reach the game outside gameplay input, where the player's real release
    // may not reach it, and attack could stay held after they let go. A
    // dropped press only costs a re-press.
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
