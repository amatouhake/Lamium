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
}
