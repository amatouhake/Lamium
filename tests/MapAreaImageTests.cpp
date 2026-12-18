#include "features/map/MapAreaImage.h"
#include <set>
void check(bool, char const*);
namespace {
using namespace lamium::map;
using namespace lamium::map::area_image;

void drag() {
    check(fromDrag(10.2, 20.9, 3.5, 25.1) == Area{3, 20, 11, 26}, "a drag takes the blocks under both ends, in either order");
    check(fromDrag(-0.5, -0.5, -0.5, -0.5) == Area{-1, -1, 0, 0}, "a drag that did not move is the one block under it");
    check(fromDrag(-256.0, 0, -1.0, 255.99).width() == 256 && fromDrag(-256.0, 0, -1.0, 255.99).height() == 256,
          "negative coordinates floor to their blocks");
    check(fromDrag(-1e9, 0, 1e9, 1).x0 == -30000000 && fromDrag(-1e9, 0, 1e9, 1).x1 == 30000001, "far ends stay within the world");
}
void limit() {
    check(maxPixels == 67108864, "the limit is 8192 x 8192 pixels, 256 MiB at 4 bytes a pixel");
    check(fits({0, 0, 8192, 8192}) && !fits({0, 0, 8193, 8192}), "a square of 8192 fits, one block more does not");
    check(fits({0, 0, 65536, 1024}) && !fits({0, 0, 65536, 1025}), "a long strip counts its pixels, not its side");
    check(!fits({0, 0, 0, 10}), "an empty area does not");
    check(Area{-30000000, -30000000, 30000000, 30000000}.pixels() == 3600000000000000LL && !fits({-30000000, -30000000, 30000000, 30000000}),
          "the size of a world-wide area does not overflow");
}
void name() {
    std::tm t{};
    t.tm_year = 2026 - 1900; t.tm_mon = 11; t.tm_mday = 8; t.tm_hour = 21; t.tm_min = 4; t.tm_sec = 5;
    check(fileName("My World", 0, {-900, 1150, -500, 1420}, t) == "My World_overworld_-900_1150_20261208-210405.png",
          "the file is named by world, dimension, north-west corner and local date and time");
    check(fileName("", 0, {-900, 1150, -500, 1420}, t) == "overworld_-900_1150_20261208-210405.png",
          "without a world name the file starts with the dimension");
    check(fileName("", 1, {0, 0, 1, 1}, t).starts_with("nether_0_0_") && fileName("", 2, {}, t).starts_with("end_")
              && fileName("", 7, {}, t).starts_with("dimension7_"),
          "the Nether, the End and a custom dimension by number");
    check(worldWord("a<b>c:d\"e/f\\g|h?i*j") == "a_b_c_d_e_f_g_h_i_j", "characters a file name cannot hold become _");
    check(worldWord("tab\there\x7f") == "tab_here_", "control characters become _");
    check(worldWord("  Spaced World. . ") == "Spaced World", "no spaces at the edges and no trailing dots");
    check(worldWord("\xC2\xA7" "aGreen \xC2\xA7lBold\xC2\xA7r") == "Green Bold", "formatting codes are dropped");
    check(worldWord("server.example:19132") == "server.example_19132", "a server shown as host:port");
    check(worldWord(std::string(60, 'w')).size() == worldBytes, "a long name is cut");
    std::string japanese;
    for (int i = 0; i < 20; ++i) japanese += "\xE3\x81\x82"; // 60 bytes of three-byte characters
    auto cut = worldWord(japanese);
    check(cut.size() == 39, "a long name is cut between whole characters");
    check(worldWord("").empty() && worldWord(" . ").empty() && worldWord("???").empty() && worldWord("\xC2\xA7" "a").empty(),
          "nothing usable leaves no world part");
    std::set<std::string> taken{"a.png", "a_2.png"};
    auto exists = [&](std::string const& n) { return taken.contains(n); };
    check(uniqueName("b.png", exists) == "b.png" && uniqueName("a.png", exists) == "a_3.png", "a name in use gets the next number");
}
void pieces() {
    auto in = plan({-10, 250, 300, 260});
    check(in.size() == 6, "an area across region edges touches each region once");
    check(in.front() == Piece{{-1, 0}, 246, 250, 0, 0, 10, 6}, "the first piece is the north-west region's corner");
    check(in[1] == Piece{{0, 0}, 0, 250, 10, 0, 256, 6} && in[3].region == RegionKey{-1, 1} && in[3].toZ == 6,
          "pieces go row by row and land beside each other");
    std::int64_t covered = 0;
    for (auto const& p : in) covered += std::int64_t(p.width) * p.height;
    check(covered == Area{-10, 250, 300, 260}.pixels(), "the pieces cover the image exactly");
    check(plan({0, 0, 256, 256}).size() == 1 && plan({}).empty(), "one whole region is one piece; nothing is none");

    std::vector<std::uint32_t> shaded(static_cast<size_t>(regionColumns), 0);
    shaded[static_cast<size_t>(250 * regionBlocks + 247)] = 0xFF112233;
    std::vector<std::uint32_t> image(static_cast<size_t>(310 * 10), 0);
    check(blit(image, 310, shaded, in.front()) && image[1] == 0xFF112233, "a region's pixel lands at its place in the image");
    check(!blit(image, 310, std::vector<std::uint32_t>(static_cast<size_t>(regionColumns), 0), in[1]),
          "a piece with nothing recorded says so and stays clear");
    check(!blit(image, 310, std::vector<std::uint32_t>(10, 0xFFFFFFFF), in[1]), "a wrong-sized region is not drawn");
}
void marks() {
    std::vector<WorldMark> all{{waypointKey(1), 5, 5, 5, 5}, {waypointKey(2), 50, 5, 50, 5},
                               {placementKey(3), 1, 1, 9, 9}, {placementKey(4), 8, 8, 20, 20}, {shapeKey(5), 2, 2, 4, 4},
                               {shapeKey(6), 10, 2, 12, 4}};
    Area a{0, 0, 10, 10};
    std::vector<MarkKey> mixed{waypointKey(1), placementKey(3), placementKey(4), shapeKey(5)};
    auto taken = marksInside(all, a, 0);
    check(taken.listKind == allKinds && taken.keys == mixed,
          "the current list does not filter the drag area; mixed kinds switch to All");
    taken = marksInside(all, a, 1);
    check(taken.listKind == allKinds && taken.keys == mixed,
          "a footprint the area overlaps is taken, even when only partly inside; an edge outside is not");
    std::vector<WorldMark> placements{all[2], all[3]};
    taken = marksInside(placements, a, 0);
    check(taken.listKind == 1 && taken.keys == std::vector<MarkKey>{placementKey(3), placementKey(4)},
          "one kind alone switches the list to that kind");
    check(marksInside(placements, a, 1).listKind == 1, "a list that can show every selected mark stays (L-491)");
    check(marksInside(placements, a, allKinds).listKind == allKinds, "All stays All, even when one kind was selected (L-491)");
    taken = marksInside(all, {100, 100, 110, 110}, 2);
    check(taken.listKind == 2 && taken.keys.empty(), "an empty area keeps the listed layer");
}
}
void mapAreaImageTests() {
    drag();
    limit();
    name();
    pieces();
    marks();
}
