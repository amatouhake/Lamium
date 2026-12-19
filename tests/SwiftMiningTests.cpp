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
        check(swift.update(true) == Edges{R, P}, "a break while held re-presses once");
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
        check(swift.update(true) == Edges{R, P}, "several breaks in one update re-press once");
        swift.broken();
        swift.reset();
        check(swift.update(true).empty(), "reset drops a pending break");
        swift.broken();
        swift.configure(false);
        check(swift.update(true).empty(), "switching off drops a pending break");
    }
}
