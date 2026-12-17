#include "overlay/SimulatedChunks.h"
#include <algorithm>
#include <map>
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

    std::set<Chunk> single{{0, 0}};
    auto square = outerEdges(single);
    check(square.size() == 4, "a lone chunk has four sides");
    auto flat = curtain(square, [](int, int) -> std::optional<int> { return 64; });
    check(flat.faces.size() == 4 && flat.foot.size() == 4, "flat ground: one face and one foot line a side");
    for (auto const& face : flat.faces) {
        check(face.corners[0].y == 64 && face.corners[2].y == 64 + curtainHeight, "the curtain rises from the ground");
        check(face.alpha[0] == curtainAlpha && face.alpha[2] == 0, "and fades toward its top");
    }
    auto north = std::find_if(square.begin(), square.end(), [](Edge const& e) { return e.alongX && e.inside == 1; });
    check(north != square.end() && north->z == 0 && north->x == 0, "the side at the smaller z has the chunk beyond it");

    // A cliff along the north side: the area's column (z 0) at 80, outside (z -1) at 64; the curtain stands on top.
    Edge northOnly[] = {*north};
    auto cliff = curtain(northOnly, [](int, int z) -> std::optional<int> { return z >= 0 ? 80 : 64; });
    check(cliff.faces.size() == 1 && cliff.faces[0].corners[0].y == 80, "it stands on the higher side of the line");
    // A slope: x 0-7 at 64, x 8-15 at 66; the foot climbs at x 8.
    auto slope = curtain(northOnly, [](int x, int) -> std::optional<int> { return x < 8 ? 64 : 66; });
    check(slope.faces.size() == 2 && slope.foot.size() == 3 && slope.faces[1].corners[0].x == 8 && slope.faces[1].corners[0].y == 66,
          "steps at one height join; the foot line climbs between them");
    // Columns not known yet: those steps are left out, the known beside them still drawn.
    auto partly = curtain(northOnly, [](int x, int) -> std::optional<int> { if (x < 4) return std::nullopt; return 70; });
    check(partly.faces.size() == 1 && partly.faces[0].corners[0].x == 4 && partly.faces[0].corners[1].x == 16,
          "unknown columns leave a gap");
    auto halfKnown = curtain(northOnly, [](int, int z) -> std::optional<int> { if (z < 0) return std::nullopt; return 70; });
    check(halfKnown.faces.size() == 1 && halfKnown.faces[0].corners[0].y == 70, "one known side is enough");
    auto none = curtain(northOnly, [](int, int) -> std::optional<int> { return std::nullopt; });
    check(none.faces.empty() && none.foot.empty(), "nothing where nothing is known");
}
