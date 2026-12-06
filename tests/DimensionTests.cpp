#include "features/map/Dimensions.h"
#include <string>
void check(bool, char const*);
void dimensionTests() {
    using namespace lamium::map::dimensions;
    check(displayName("example:sky_islands") == "Sky Islands" && displayName("workshop") == "Workshop"
              && displayName("a:b:deep-caves_") == "Deep Caves" && displayName("example:").empty() && displayName("").empty(),
          "a custom dimension is named by the words after its namespace, capitalized (L-445)");
    std::vector<Info> known;
    check(remember(known, {5, "example:b", 0, 255}) && remember(known, {3, "example:a", -64, 319})
              && !remember(known, {3, "example:a", -64, 319}) && remember(known, {3, "example:a2", -64, 319})
              && known.size() == 2 && known[0].id == 3 && known[0].identifier == "example:a2" && known[1].id == 5,
          "remembered dimensions stay in id order, one per id, and report a change only when one happened");
    check(decode(encode(known)) == known, "remembered dimensions round-trip");
    auto partial = decode(R"({"version":1,"dimensions":[{"id":2,"identifier":"x"},{"id":4},{"id":6,"identifier":"y","minY":10,"maxY":5},
        {"id":7,"identifier":"z","minY":-100,"maxY":100},"bad"]})");
    check(partial.size() == 3 && partial[0].id == 4 && partial[0].identifier.empty() && partial[1].minY == -64
              && partial[2].minY == -100 && partial[2].maxY == 100,
          "vanilla ids and broken entries are dropped, a bad range falls back to the default");
    check(decode("not json").empty() && decode("[]").empty(), "a broken document reads as nothing remembered");
    check(heightMin(0) == -64 && heightMax(0) == 319 && heightMin(1) == 0 && heightMax(1) == 127 && heightMax(5) == 319,
          "vanilla heights, and the default for a custom dimension not seen yet");
    // Room for `room` tabs, each "+N" costing one more.
    auto roomFor = [](size_t room) { return [room](std::vector<int> const& tabs, size_t more) { return tabs.size() + (more ? 1 : 0) <= room; }; };
    check(tabsThatFit({3, 4, 5}, {5}, roomFor(3)) == std::vector<int>{3, 4, 5} && tabsThatFit({}, {5}, roomFor(0)).empty(),
          "every custom dimension gets a tab while they fit");
    check(tabsThatFit({3, 4, 5, 6, 7, 8}, {7, 4, 4}, roomFor(3)) == std::vector<int>{4, 7},
          "when they do not fit, the shown, the player's and the last one stay, in id order");
    check(tabsThatFit({3, 4, 5, 6}, {9, 6}, roomFor(2)) == std::vector<int>{6} && tabsThatFit({3, 4, 5, 6}, {9, 6}, roomFor(0)) == std::vector<int>{6}
              && tabsThatFit({3, 4}, {}, roomFor(0)) == std::vector<int>{3},
          "priorities not offered are skipped, and one tab stays even without room");
    check(vanillaIdentifier(1) == "minecraft:the_nether" && vanillaIdentifier(4).empty(), "vanilla dimensions by their command identifiers");
}
