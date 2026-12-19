#include "overlay/SimulatedChunks.h"
#include <algorithm>
#include <map>
#include <set>
void check(bool, char const*);
void simulatedChunksTests() {
    using namespace lamium::overlay;
    using namespace lamium::overlay::simulated;
    // The points read in game (L-249 "Known").
    check(inRange(4, 1, 4) && inRange(3, 2, 4) && inRange(2, 2, 4) && !inRange(3, 3, 4) && !inRange(4, 2, 4) && !inRange(5, 0, 4),
          "range 4 keeps (4,1), (3,2), (2,2) and leaves out (3,3), (4,2), (5,0)");
    check(inRange(8, 1, 8) && inRange(5, 4, 8) && inRange(4, 4, 8) && !inRange(9, 0, 8) && !inRange(8, 2, 8) && !inRange(6, 5, 8),
          "range 8 keeps (8,1), (5,4), (4,4) and leaves out (9,0), (8,2), (6,5)");
    check(inRange(-4, -1, 4) && !inRange(-3, 3, 4), "the shape is the same on every side");
    check(!knownRange(0) && !knownRange(-1) && !knownRange(maxRange + 1) && knownRange(6) == 6, "an unknown range draws nothing");
    check(chunkAt(-0.5, 15.9) == Chunk{-1, 0} && chunkAt(16, -16) == Chunk{1, -1}, "chunks by floor of a sixteenth");

    Chunk one[] = {{0, 0}};
    auto own = area(one, 4);
    size_t expected = 0;
    for (int dz = -4; dz <= 4; ++dz)
        for (int dx = -4; dx <= 4; ++dx) expected += inRange(dx, dz, 4);
    check(own.size() == expected && own.count({4, 1}) && !own.count({4, 2}), "one player's area is the shape around its chunk");
    check(area(one, 0).empty() && area(one, maxRange + 1).empty(), "no area without a range");

    Chunk two[] = {{0, 0}, {2, 0}};
    auto both = area(two, 4);
    check(both.count({6, 1}) && both.count({-4, 1}) && both.size() < 2 * own.size(), "two areas merge into one, the overlap once");
    auto edges = outerEdges(both);
    std::map<std::pair<int, int>, int> sides;
    for (auto const& c : both)
        for (auto [nx, nz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) sides[{c.x, c.z}] += !both.count({c.x + nx, c.z + nz});
    size_t open = 0;
    for (auto const& [chunk, count] : sides) open += count;
    check(edges.size() == open, "one edge for each chunk side with nothing beyond it; none inside the merged area");

    auto overworld = latticeLevels(-64, 320);
    check(overworld.size() == 25 && overworld.front() == -64 && overworld.back() == 320,
          "horizontal lines at every 16-block boundary inside the dimension");
    auto offset = latticeLevels(-63, 319);
    check(offset.front() == -48 && offset.back() == 304, "the levels stay on 16-block boundaries outside round limits");
    check(latticeLevels(10, 0).empty(), "an empty height range has no lines");

    std::set<Chunk> single{{0, 0}};
    auto square = outerEdges(single);
    check(square.size() == 4, "a lone chunk has four sides");
    auto box = lattice(square, 0, 32);
    check(box.rings.size() == 12 && box.posts.size() == 4, "four sides at three heights and four full-height posts");
    for (auto const& post : box.posts) check(post.from.y == 0 && post.to.y == 32 && post.from.x == post.to.x && post.from.z == post.to.z,
                                             "a post runs the dimension's whole height at one chunk corner");
    int atZero = 0;
    for (auto const& line : box.rings) if (line.from.y == 0) ++atZero;
    check(atZero == 4, "one horizontal line on each side at a level");

    std::set<Chunk> pair{{0, 0}, {1, 0}};
    auto rectangle = lattice(outerEdges(pair), 0, 16);
    check(rectangle.rings.size() == 8, "touching pieces of a straight side join into one line at each height");
    check(rectangle.posts.size() == 6, "posts stay at every chunk corner, also along a straight side");
    bool north = false;
    for (auto const& line : rectangle.rings)
        if (line.from.z == 0 && line.to.z == 0 && line.from.y == 0 && line.from.x == 0 && line.to.x == 32) north = true;
    check(north, "two chunks side by side make one 32-block north line");

    // Map outer edges (L-490): merged union, locator-only edges flagged.
    std::span<Chunk const> none{};
    check(mapOuterEdges(one, none, 0).empty() && mapOuterEdges(one, none, maxRange + 1).empty(),
          "map outer edges are empty without a valid range");
    auto exactOnly = mapOuterEdges(one, none, 4);
    check(!exactOnly.empty() && std::all_of(exactOnly.begin(), exactOnly.end(), [](MapEdge const& e) { return !e.locator; }),
          "exact players alone produce only solid edges");
    auto locatorOnly = mapOuterEdges(none, one, 4);
    check(locatorOnly.size() == exactOnly.size()
              && std::all_of(locatorOnly.begin(), locatorOnly.end(), [](MapEdge const& e) { return e.locator; }),
          "locator players alone produce the same shape with locator edges");
    Chunk shifted[] = {{2, 0}};
    auto merged = mapOuterEdges(one, shifted, 4);
    bool hasSolid = std::any_of(merged.begin(), merged.end(), [](MapEdge const& e) { return !e.locator; });
    bool hasDashed = std::any_of(merged.begin(), merged.end(), [](MapEdge const& e) { return e.locator; });
    check(hasSolid && hasDashed, "overlapping exact and locator players split outer edges into solid and locator segments");
    auto covered = mapOuterEdges(one, one, 4);
    check(covered.size() == exactOnly.size()
              && std::all_of(covered.begin(), covered.end(), [](MapEdge const& e) { return !e.locator; }),
          "a locator player inside the exact area adds no locator edges");
    auto exactSingle = mapOuterEdges(one, none, 1);
    bool longSide = std::any_of(exactSingle.begin(), exactSingle.end(),
                                [](MapEdge const& e) { return e.x0 == e.x1 && std::abs(e.z1 - e.z0) == 3; });
    check(longSide, "collinear map edges of the same kind merge into one segment");
}
