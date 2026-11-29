#include "features/schematic/EntitySpots.h"
void check(bool, char const*);
void entitySpotsTests() {
    using namespace lamium::schematic::models;
    std::vector<Spot> spots{{{1, 64, 2}, "minecraft:wolf", 90}, {{5, 64, 2}, "minecraft:zombie", 0}};
    auto const key = spotsKey(spots, 3);
    check(key == spotsKey(spots, 3) && key == spotsKey(std::vector<Spot>(spots), 3), "the same entity ghosts give the same key");
    check(key != spotsKey(spots, 2), "another look gives another key");
    auto moved = spots;
    moved[1].at.x = 5.5;
    auto turned = spots;
    turned[0].yaw = 91;
    auto renamed = spots;
    renamed[0].identifier = "minecraft:fox";
    check(key != spotsKey(moved, 3) && key != spotsKey(turned, 3) && key != spotsKey(renamed, 3),
          "a ghost moved, turned or of another kind gives another key");
    auto fewer = spots;
    fewer.pop_back();
    auto swapped = spots;
    std::swap(swapped[0], swapped[1]);
    check(key != spotsKey(fewer, 3) && key != spotsKey(swapped, 3) && spotsKey({}, 3) != spotsKey({}, 2),
          "a ghost fewer, another order and an empty set are told apart");
    std::vector<Spot> joined{{{0, 0, 0}, "ab", 0}, {{0, 0, 0}, "c", 0}}, split{{{0, 0, 0}, "a", 0}, {{0, 0, 0}, "bc", 0}};
    check(spotsKey(joined, 0) != spotsKey(split, 0), "names do not run into each other");
}
