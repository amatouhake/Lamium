#include "overlay/BeaconRange.h"
void check(bool, char const*);
// L-173: the range a beacon gives, as seen in game (2026-12-08), as a Box.
void beaconRangeTests() {
    using namespace lamium::overlay;
    check(beacon::reach(1) == 20 && beacon::reach(4) == 50, "a level reaches 10 + 10 x level blocks");
    check(!beacon::rangeBox(0, 64, 0, 0, -64, 320) && !beacon::rangeBox(0, 64, 0, 5, -64, 320),
          "no pyramid, or more than four levels, makes no range");
    auto one = beacon::rangeBox(100, 64, -40, 1, -64, 320);
    check(one && one->shape == Shape::Box && one->snap == Snap::BlockCorner, "the range is a Box on the beacon block's corner");
    {
        auto columns = profileColumns(*one);
        check(columns.x0 == 100 - 21 && columns.width == 42 && columns.z0 == -40 - 21 && columns.depth == 42,
              "level 1 covers 21 blocks west and north and 20 east and south of the beacon block");
    }
    check(one->center.y == 64 - 22 && one->height == 320 - (64 - 22), "level 1 reaches 22 blocks down and up to the top of the world");
    auto four = beacon::rangeBox(0, 64, 0, 4, -64, 320);
    check(four && profileColumns(*four).x0 == -51 && profileColumns(*four).width == 102, "level 4 covers 51 west and 50 east");
    auto low = beacon::rangeBox(0, -60, 0, 4, -64, 320);
    check(low && low->center.y == -64 && low->height == 384, "the bottom stops at the bottom of the world");
    check(beacon::sameBox(*four, *beacon::rangeBox(0, 64, 0, 4, -64, 320)) && !beacon::sameBox(*four, *beacon::rangeBox(0, 64, 0, 3, -64, 320))
              && !beacon::sameBox(*four, *beacon::rangeBox(1, 64, 0, 4, -64, 320)),
          "only the same beacon at the same level is the same range");
    beacon::Beacon const decoration{2, 64, 0, 0}, near{10, 64, 0, 1}, far{0, 64, 40, 4};
    beacon::Beacon const all[]{far, decoration, near}, bare[]{{30, 64, 0, 0}, decoration};
    auto chosen = beacon::nearest(all, {0, 64, 0});
    check(chosen && chosen->x == 10, "the nearest beacon with a pyramid is taken, past one without");
    chosen = beacon::nearest(bare, {0, 64, 0});
    check(chosen && chosen->x == 2 && !beacon::nearest({}, {0, 64, 0}), "without any pyramid the nearest beacon is named, none when there is none");
}
