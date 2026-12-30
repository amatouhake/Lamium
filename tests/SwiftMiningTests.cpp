#include "features/interaction/SwiftMining.h"
void check(bool, char const*);
void swiftMiningTests() {
    using namespace lamium::interaction;
    using Edges = std::vector<InputEdge>;
    auto const P = InputEdge::Press, R = InputEdge::Release;
    {
        SwiftMining swift;
        swift.broken();
        check(swift.update(true).empty(), "off never re-presses");
        swift.configure(true);
        swift.broken();
        check(swift.update(true) == Edges{R}, "a break while held releases first");
        check(swift.update(true).empty(), "the press waits for tick boundaries");
        swift.tick();
        check(swift.update(true).empty(), "one boundary is not enough");
        swift.tick();
        check(swift.update(true) == Edges{P}, "the press follows after two boundaries");
        check(swift.update(true).empty(), "nothing repeats without a new break");
    }
    {
        SwiftMining swift;
        swift.configure(true);
        swift.broken();
        check(swift.update(false).empty(), "no re-press when the button is not held");
        check(swift.update(true).empty(), "a dropped break is not re-pressed later");
    }
    {
        SwiftMining swift;
        swift.configure(true);
        swift.broken();
        swift.broken();
        check(swift.update(true) == Edges{R}, "several breaks in one update release once");
        swift.broken();
        swift.reset();
        check(swift.update(true).empty(), "reset drops a pending break");
        swift.broken();
        swift.configure(false);
        check(swift.update(true).empty(), "switching off drops a pending break");
    }
    {
        SwiftMining swift;
        swift.configure(true);
        swift.broken();
        check(swift.update(true) == Edges{R}, "pair starts while on");
        swift.configure(false);
        swift.tick(); swift.tick();
        check(swift.update(true) == Edges{P}, "switching off mid-pair still lands the press");
        swift.configure(true);
        check(swift.update(true).empty(), "and nothing follows without a new break");
    }
    {
        SwiftMining swift;
        swift.configure(true);
        swift.broken();
        swift.update(true);
        check(swift.update(false).empty(), "releasing physically mid-pair cancels the press");
        swift.tick(); swift.tick();
        check(swift.update(true).empty(), "and the press never lands afterwards");
    }
    {
        int const chest = 0, air = 0, other = 0;
        ReleaseGate<int> gate;
        gate.mining(1, &chest, 0.f, 1000);
        gate.mining(1, &chest, .5f, 1200);
        check(gate.broke(1, &chest, 1450), "L-518: a slow break is released while nothing speaks against it");
        check(!gate.mining(1, &air, 0.f, 1450) && !gate.mining(2, &chest, 0.f, 1500), "L-518: air there or a block elsewhere teaches nothing");
        check(gate.mining(1, &chest, 0.f, 1560), "L-518: the same block back after the release is a cancelled break");
        gate.mining(1, &chest, .5f, 1800);
        check(!gate.broke(1, &chest, 1960), "L-518: the next break as long keeps holding");
        check(!gate.mining(1, &chest, 0.f, 2060), "L-518: a block back without a release teaches nothing");
        gate.mining(3, &other, 0.f, 3000);
        gate.mining(3, &other, .5f, 3100);
        check(gate.broke(3, &other, 3150), "L-518: quicker blocks are still released");
        check(!gate.mining(3, &other, 0.f, 3150 + ReleaseGate<int>::backWithinMs + 1), "L-518: a block refilled later is a new one");
        gate.mining(4, &chest, 0.f, 5000);
        gate.mining(4, &chest, 0.f, 5250);
        gate.mining(4, &chest, .5f, 5300);
        check(gate.broke(4, &chest, 5400), "L-518: waiting out the game's cooldown is not part of a break's length");
        gate.reset();
        gate.mining(1, &chest, 0.f, 9000);
        gate.mining(1, &chest, .5f, 9100);
        check(gate.broke(1, &chest, 9600), "L-518: another world starts anew");
    }
}
