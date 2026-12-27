#include "features/schematic/AssistPlan.h"
#include "features/schematic/OutlineBoxes.h"
#include <cmath>
void check(bool, char const*);
void assistPlanTests() {
    using namespace lamium::schematic::assist;
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-3f; };

    for (unsigned char d = 0; d < 6; ++d) {
        auto const& o = offsets[d];
        auto const& back = offsets[opposite(d)];
        check(o[0] == -back[0] && o[1] == -back[1] && o[2] == -back[2], "L-265: a face and its opposite point apart");
    }
    auto side = clickOn(2, 0.75f);
    check(near(side[1], 0.75f) && near(side[2], 0.0f), "L-265: a north face click sits on z = 0 at the given height");
    auto top = clickOn(1, 0.25f);
    check(near(top[1], 1.0f) && near(top[0], 0.5f), "L-265: a top face click is the middle of the top");

    auto ls = looks(30, 45);
    check(!ls.empty() && !ls[0].faked && near(ls[0].pitch, 30) && near(ls[0].yaw, 45), "L-265: the player's own look comes first");
    bool restFaked = true;
    for (size_t i = 1; i < ls.size(); ++i) restFaked = restFaked && ls[i].faked;
    check(restFaked && ls.size() == 13, "L-265: then twelve faked looks (four facings, level, down, up)");
    check(near(wrapYaw(270), -90) && near(wrapYaw(-190), 170) && near(wrapYaw(180), -180), "L-265: yaws wrap into [-180, 180)");

    std::array<bool, 6> onlyBelow{true, false, false, false, false, false};
    auto below = candidates(onlyBelow, 30, 45);
    check(below.size() == ls.size() && below[0].dir == 0 && below[0].face == 1 && !below[0].look.faked,
        "L-265: with only the ground, one top-face click per look, the unfaked one first");
    std::array<bool, 6> wallNorth{false, false, true, false, false, false};
    auto wall = candidates(wallNorth, 0, 0);
    check(wall.size() == 2 * ls.size() && wall[0].face == 3 && near(wall[0].click[1], 0.25f) && near(wall[1].click[1], 0.75f),
        "L-265: a side neighbor is clicked low and high on the face toward the cell");
    std::array<bool, 6> all{true, true, true, true, true, true};
    auto every = candidates(all, 0, 0);
    size_t firstFaked = 0;
    while (firstFaked < every.size() && !every[firstFaked].look.faked) ++firstFaked;
    bool afterAllFaked = true;
    for (size_t i = firstFaked; i < every.size(); ++i) afterAllFaked = afterAllFaked && every[i].look.faked;
    check(firstFaked == 10 && afterAllFaked, "L-265: every unfaked click is tried before any faked look");
    check(candidates({}, 0, 0).empty(), "L-265: no clickable neighbor, no candidate");
    check(clickInReach({0.5, 1.62, 0.5}, {0, -1, 4}, {0.5f, 1.0f, 0.5f}, 5.7)
              && !clickInReach({0.5, 1.62, 0.5}, {0, -1, 6}, {0.5f, 1.0f, 0.5f}, 5.7),
          "L-265: a click point within the game's reach is kept, one past it left out");
    check(!collides({0, 0, 0}, {0, 0, 0}) && !collides({3, 64, 3}, {4, 64, 4}) && collides({3, 64, 3}, {4, 64.125f, 4}),
          "L-503: a block without a volume to bump into is never in the player's way, a thin one can be");
    check(reachesInto({0.2f, 64, 0.2f}, {0.8f, 65.8f, 0.8f}, {0, 65, 0}) && !reachesInto({0.2f, 64, 0.2f}, {0.8f, 65.8f, 0.8f}, {0, 63, 0})
              && !reachesInto({0.4f, 64, 0.2f}, {1.0f, 65.8f, 0.8f}, {1, 64, 0}),
          "L-503: a body reaches into the cells it stands in, not those it only touches");

    States stair{{"weirdo_direction", "2"}, {"upside_down_bit", "0"}, {"minecraft:corner", "none"}};
    States ghostStair{{"weirdo_direction", "2"}, {"upside_down_bit", "0"}, {"minecraft:corner", "outer_left"}};
    check(placesAs("minecraft:oak_stairs", stair, "minecraft:oak_stairs", ghostStair),
        "L-265: a stair's corner shape is left to the neighbors");
    ghostStair["upside_down_bit"] = "1";
    check(!placesAs("minecraft:oak_stairs", stair, "minecraft:oak_stairs", ghostStair), "L-265: upside down is the placement's");
    check(!placesAs("minecraft:oak_stairs", stair, "minecraft:spruce_stairs", stair), "L-265: another block never counts");
    States door{{"direction", "1"}, {"open_bit", "0"}, {"door_hinge_bit", "0"}, {"upper_block_bit", "0"}};
    States openDoor = door;
    openDoor["open_bit"] = "1";
    check(placesAs("minecraft:wooden_door", door, "minecraft:wooden_door", openDoor), "L-265: an open ghost door is placed closed");
    States lone{{"minecraft:connection_north", "0"}, {"minecraft:connection_south", "0"}};
    States joined{{"minecraft:connection_north", "1"}, {"minecraft:connection_south", "0"}};
    check(placesAs("minecraft:oak_fence", lone, "minecraft:oak_fence", joined),
          "L-265: a fence placed before its neighbor counts; the neighbor connects it");
    openDoor["door_hinge_bit"] = "1";
    check(!placesAs("minecraft:wooden_door", door, "minecraft:wooden_door", openDoor), "L-265: the hinge side is the placement's");
    States slab{{"minecraft:vertical_half", "bottom"}};
    check(!placesAs("minecraft:oak_slab", slab, "minecraft:oak_slab", {}), "L-265: a state the ghost lacks is a difference");

    check(firstDifference(stair, ghostStair) == "upside_down_bit 0 not 1" && firstDifference(stair, stair).empty(),
        "L-265: the log names the first state the placement could not make");
    Move forward{0, 1};
    auto back = turnedMove(forward, 0, 180);
    check(near(back.forward, -1) && near(back.strafe, 0), "L-265: turned around, walking on needs the back key");
    auto quarter = turnedMove(forward, 0, 90);
    // Facing +z at yaw 0; at yaw 90 the player faces -x, and +z is on the left.
    check(near(quarter.forward, 0) && near(quarter.strafe, 1), "L-265: a quarter turn makes forward a strafe");
    auto round = turnedMove(turnedMove(Move{0.6f, -0.8f}, 30, 200), 200, 30);
    check(near(round.strafe, 0.6f) && near(round.forward, -0.8f), "L-265: turning there and back gives the move back");
    auto keys = keysOf(Move{0.71f, -0.71f});
    check(keys.left && keys.down && !keys.up && !keys.right, "L-265: keys follow the move vector's signs");
    auto view = viewOf(0, 90);
    check(near(view[0], -1) && near(view[1], 0) && near(view[2], 0), "L-265: yaw 90 looks toward -x");
    check(near(viewOf(90, 0)[1], -1), "L-265: pitch 90 looks straight down");
    // L-437: finishing the state in the placing press.
    States loneDust{{"redstone_signal", "0"}, {"redstone_east", "side"}, {"redstone_north", "none"}, {"redstone_south", "none"}, {"redstone_west", "side"}};
    States climbingDust{{"redstone_signal", "15"}, {"redstone_east", "up"}, {"redstone_north", "side"}, {"redstone_south", "side"}, {"redstone_west", "none"}};
    check(placesAs("minecraft:redstone_wire", loneDust, "minecraft:redstone_wire", climbingDust)
              && placesFirst("minecraft:redstone_wire", loneDust, "minecraft:redstone_wire", climbingDust)
              && !usesAfter("minecraft:redstone_wire", loneDust, "minecraft:redstone_wire", climbingDust)
              && placesAs("minecraft:redstone_wire", loneDust, "minecraft:redstone_wire", {{"redstone_signal", "0"}}),
          "L-503: redstone dust is placed whatever its shape and signal: its neighbors set them");
    check(placesAs("minecraft:activator_rail", {{"rail_direction", "0"}, {"rail_data_bit", "0"}}, "minecraft:activator_rail",
                   {{"rail_direction", "2"}, {"rail_data_bit", "1"}}),
          "L-503: a rail is placed whatever its direction: the rails beside it turn it");
    check(!placesAs("minecraft:hopper", {{"facing_direction", "5"}, {"toggle_bit", "0"}}, "minecraft:hopper",
                    {{"facing_direction", "3"}, {"toggle_bit", "1"}}),
          "L-503: a hopper facing elsewhere would have to be placed again");
    check(!placesAs("other:block", {{"other:kind", "a"}}, "other:block", {{"other:kind", "b"}}),
          "L-503: a state nobody knows counts as the placement's");
    check(placesAs("minecraft:vine", {{"vine_direction_bits", "2"}}, "minecraft:vine", {{"vine_direction_bits", "3"}})
              && !placesAs("minecraft:vine", {{"vine_direction_bits", "4"}}, "minecraft:vine", {{"vine_direction_bits", "3"}})
              && !placesAs("minecraft:vine", {{"vine_direction_bits", "0"}}, "minecraft:vine", {{"vine_direction_bits", "3"}}),
          "L-503: a vine on one of the ghost's faces is a start, one on another face is not");
    States repeater{{"direction", "2"}, {"repeater_delay", "0"}, {"output_lit_bit", "false"}};
    States slowRepeater{{"direction", "2"}, {"repeater_delay", "3"}, {"output_lit_bit", "false"}};
    check(placesFirst("minecraft:unpowered_repeater", repeater, "minecraft:unpowered_repeater", slowRepeater),
          "L-437: a repeater with a longer delay is placed first");
    check(!placesAs("minecraft:unpowered_repeater", repeater, "minecraft:unpowered_repeater", slowRepeater),
          "L-437: the placement alone is not the ghost's repeater");
    check(usesAfter("minecraft:unpowered_repeater", repeater, "minecraft:unpowered_repeater", slowRepeater)
              && moreItems("minecraft:unpowered_repeater", repeater, "minecraft:unpowered_repeater", slowRepeater) == 0,
          "L-437: the delay is set by using it, with no more items");
    check(nextFinish("minecraft:unpowered_repeater", repeater, "minecraft:unpowered_repeater", slowRepeater).kind == FinishStep::Use,
          "L-437: a delay short of the ghost's is used");
    check(nextFinish("minecraft:unpowered_repeater", slowRepeater, "minecraft:unpowered_repeater", slowRepeater).kind == FinishStep::Done,
          "L-437: the ghost's delay is done");
    States turned{{"direction", "1"}, {"repeater_delay", "0"}, {"output_lit_bit", "false"}};
    check(!placesFirst("minecraft:unpowered_repeater", turned, "minecraft:unpowered_repeater", slowRepeater)
              && nextFinish("minecraft:unpowered_repeater", turned, "minecraft:unpowered_repeater", slowRepeater).kind == FinishStep::Stuck,
          "L-437: another facing is no start and cannot be finished");

    States comparator{{"direction", "0"}, {"output_subtract_bit", "false"}, {"output_lit_bit", "false"}};
    States subtract{{"direction", "0"}, {"output_subtract_bit", "true"}, {"output_lit_bit", "true"}};
    check(placesFirst("minecraft:unpowered_comparator", comparator, "minecraft:unpowered_comparator", subtract)
              && nextFinish("minecraft:unpowered_comparator", comparator, "minecraft:unpowered_comparator", subtract).kind == FinishStep::Use,
          "L-437: a subtracting comparator is placed, then used; its lit state is not asked");

    States closed{{"direction", "1"}, {"open_bit", "false"}, {"upside_down_bit", "false"}};
    States open{{"direction", "1"}, {"open_bit", "true"}, {"upside_down_bit", "false"}};
    check(nextFinish("minecraft:trapdoor", closed, "minecraft:trapdoor", open).kind == FinishStep::Use,
          "L-437: an open trapdoor ghost is opened after placing");
    check(nextFinish("minecraft:iron_trapdoor", closed, "minecraft:iron_trapdoor", open).kind == FinishStep::Done
              && !usesAfter("minecraft:iron_trapdoor", closed, "minecraft:iron_trapdoor", open),
          "L-437: an iron trapdoor is not opened by hand");
    States barrelShut{{"facing_direction", "1"}, {"open_bit", "false"}}, barrelOpen{{"facing_direction", "1"}, {"open_bit", "true"}};
    check(nextFinish("minecraft:barrel", barrelShut, "minecraft:barrel", barrelOpen).kind == FinishStep::Done
              && !usesAfter("minecraft:barrel", barrelShut, "minecraft:barrel", barrelOpen)
              && nextFinish("minecraft:spruce_fence_gate", closed, "minecraft:spruce_fence_gate", open).kind == FinishStep::Use,
          "L-437: a barrel saved open is not used; a fence gate is opened");

    States oneCandle{{"candles", "0"}, {"lit", "false"}};
    States threeCandles{{"candles", "2"}, {"lit", "false"}};
    check(placesFirst("minecraft:red_candle", oneCandle, "minecraft:red_candle", threeCandles)
              && moreItems("minecraft:red_candle", oneCandle, "minecraft:red_candle", threeCandles) == 2,
          "L-437: three candles start with one and need two more");
    check(nextFinish("minecraft:red_candle", oneCandle, "minecraft:red_candle", threeCandles).kind == FinishStep::Add,
          "L-437: a candle short is placed into the cell");
    check(nextFinish("minecraft:red_candle", threeCandles, "minecraft:red_candle", oneCandle).kind == FinishStep::Stuck,
          "L-437: more candles than the ghost's cannot be taken back");
    States twoEggs{{"turtle_egg_count", "two_egg"}, {"cracked_state", "no_cracks"}};
    States oneEgg{{"turtle_egg_count", "one_egg"}, {"cracked_state", "no_cracks"}};
    check(moreItems("minecraft:turtle_egg", oneEgg, "minecraft:turtle_egg", twoEggs) == 1, "L-437: egg counts read by name");
    States snow{{"height", "0"}, {"covered_bit", "false"}};
    States deepSnow{{"height", "5"}, {"covered_bit", "false"}};
    check(moreItems("minecraft:snow_layer", snow, "minecraft:snow_layer", deepSnow) == 5, "L-437: snow layers counted by height");

    States bottom{{"minecraft:vertical_half", "bottom"}};
    States topSlab{{"minecraft:vertical_half", "top"}};
    check(placesFirst("minecraft:oak_slab", topSlab, "minecraft:oak_double_slab", bottom)
              && moreItems("minecraft:oak_slab", topSlab, "minecraft:oak_double_slab", bottom) == 1,
          "L-437: a double slab starts with either slab and needs one more");
    auto onTop = nextFinish("minecraft:oak_slab", bottom, "minecraft:oak_double_slab", bottom);
    auto under = nextFinish("minecraft:oak_slab", topSlab, "minecraft:oak_double_slab", bottom);
    check(onTop.kind == FinishStep::Add && onTop.face == 1 && under.kind == FinishStep::Add && under.face == 0,
          "L-437: the second slab is clicked on the first's open side");
    check(nextFinish("minecraft:oak_double_slab", topSlab, "minecraft:oak_double_slab", bottom).kind == FinishStep::Done
              && placesAs("minecraft:oak_double_slab", topSlab, "minecraft:oak_double_slab", bottom),
          "L-437: a double slab's half does not matter");
    check(!placesFirst("minecraft:spruce_slab", bottom, "minecraft:oak_double_slab", bottom), "L-437: another slab is no start");
    check(itemsInCell("minecraft:oak_slab", bottom, "minecraft:oak_double_slab", bottom) == std::pair{1, 2}
              && itemsInCell("minecraft:red_candle", oneCandle, "minecraft:red_candle", threeCandles) == std::pair{1, 3},
          "L-437: the not-enough toast counts the cell against the ghost");

    {
        using namespace lamium::schematic::ghosts;
        // A short grass ghost's box (its mesh), not the block's outline.
        OutlineBoxes boxes{{{4, 70, -3}, {4.2f, 70.f, -2.8f}, {4.8f, 70.6f, -2.2f}}, {{5, 70, -3}, {5.f, 70.f, -3.f}, {6.f, 71.f, -2.f}}};
        std::pair<std::array<double, 3>, std::array<double, 3>> const block{{4, 70, -3}, {5, 71, -2}};
        auto grass = aimOutline(recordedOutline(boxes, {4, 70, -3}), block);
        check(near(float(grass.first[0]), 4.2f) && near(float(grass.second[1]), 70.6f), "assist aim: the ghost's drawn box wins over the block's outline");
        auto unbuilt = aimOutline(recordedOutline(boxes, {4, 71, -3}), block);
        check(unbuilt == block, "assist aim: a cell with no drawn box keeps the block's outline");
        check(recordedOutline(boxes, {5, 70, -3}) == &boxes[1], "assist aim: a cell finds its own box, not a neighbor's");
        int grassBlock = 0, stoneBlock = 0;
        boxes[0].block = &grassBlock;
        check(recordedOutline(boxes, {4, 70, -3}, &grassBlock) == &boxes[0], "assist aim: the box of the aimed ghost's block is taken");
        check(!recordedOutline(boxes, {4, 70, -3}, &stoneBlock), "assist aim: a box of another block (stale, another placement) is not taken");
    }

    // L-496: on/off block names are one kind, and states the world or a
    // later use changes never refuse the placement.
    States litTorch{{"torch_facing_direction", "west"}};
    States unlitTorch{{"torch_facing_direction", "west"}};
    check(placesAs("minecraft:redstone_torch", litTorch, "minecraft:unlit_redstone_torch", unlitTorch)
              && placesFirst("minecraft:redstone_torch", litTorch, "minecraft:unlit_redstone_torch", unlitTorch),
        "L-496: an unlit torch ghost takes the lit torch it places");
    States otherTorch{{"torch_facing_direction", "east"}};
    check(!placesAs("minecraft:redstone_torch", otherTorch, "minecraft:unlit_redstone_torch", unlitTorch)
              && !placesFirst("minecraft:redstone_torch", otherTorch, "minecraft:unlit_redstone_torch", unlitTorch),
        "L-496: the torch's facing still decides");

    States dropper{{"facing_direction", "1"}, {"triggered_bit", "0"}};
    States ghostDropper{{"facing_direction", "1"}, {"triggered_bit", "1"}};
    check(placesAs("minecraft:dropper", dropper, "minecraft:dropper", ghostDropper)
              && placesFirst("minecraft:dropper", dropper, "minecraft:dropper", ghostDropper),
        "L-496: an untriggered dropper counts as the triggered ghost");
    check(!placesAs("minecraft:dropper", {{"facing_direction", "0"}, {"triggered_bit", "0"}}, "minecraft:dropper", ghostDropper),
        "L-496: the dropper's facing still decides");

    States crafter{{"orientation", "down_east"}, {"crafting", "0"}, {"triggered_bit", "0"}};
    States ghostCrafter{{"orientation", "down_east"}, {"crafting", "1"}, {"triggered_bit", "1"}};
    check(placesAs("minecraft:crafter", crafter, "minecraft:crafter", ghostCrafter)
              && placesFirst("minecraft:crafter", crafter, "minecraft:crafter", ghostCrafter),
        "L-496: a quiet crafter counts as the crafting ghost");
    check(!placesAs("minecraft:crafter", {{"orientation", "up_north"}, {"crafting", "0"}, {"triggered_bit", "0"}},
                    "minecraft:crafter", ghostCrafter),
        "L-496: the crafter's orientation still decides");

    check(placesFirst("minecraft:unpowered_repeater", repeater, "minecraft:powered_repeater", slowRepeater)
              && !placesAs("minecraft:unpowered_repeater", repeater, "minecraft:powered_repeater", slowRepeater)
              && usesAfter("minecraft:unpowered_repeater", repeater, "minecraft:powered_repeater", slowRepeater)
              && nextFinish("minecraft:unpowered_repeater", repeater, "minecraft:powered_repeater", slowRepeater).kind
                  == FinishStep::Use,
        "L-496: a powered slow repeater is placed unpowered, then used");
    check(nextFinish("minecraft:unpowered_repeater", slowRepeater, "minecraft:powered_repeater", slowRepeater).kind
                  == FinishStep::Done
              && nextFinish("minecraft:powered_repeater", slowRepeater, "minecraft:powered_repeater", slowRepeater).kind
                  == FinishStep::Done
              && placesAs("minecraft:unpowered_repeater", slowRepeater, "minecraft:powered_repeater", slowRepeater),
        "L-496: either form at the ghost's delay is done");
    check(placesFirst("minecraft:unpowered_comparator", comparator, "minecraft:powered_comparator", subtract)
              && usesAfter("minecraft:unpowered_comparator", comparator, "minecraft:powered_comparator", subtract)
              && nextFinish("minecraft:unpowered_comparator", comparator, "minecraft:powered_comparator", subtract).kind
                  == FinishStep::Use,
        "L-496: a powered subtracting comparator is placed unpowered, then used");
    check(placesAs("minecraft:redstone_lamp", {}, "minecraft:lit_redstone_lamp", {}),
        "L-496: a lit lamp ghost takes the lamp it places");

    check(placesFirst("minecraft:daylight_detector", {}, "minecraft:daylight_detector_inverted", {})
              && !placesAs("minecraft:daylight_detector", {}, "minecraft:daylight_detector_inverted", {})
              && usesAfter("minecraft:daylight_detector", {}, "minecraft:daylight_detector_inverted", {})
              && nextFinish("minecraft:daylight_detector", {}, "minecraft:daylight_detector_inverted", {}).kind
                  == FinishStep::Use
              && nextFinish("minecraft:daylight_detector_inverted", {}, "minecraft:daylight_detector_inverted", {}).kind
                  == FinishStep::Done,
        "L-496: an inverted detector is placed normal, then inverted by use");

    States rail{{"rail_direction", "0"}, {"rail_data_bit", "0"}};
    States poweredRail{{"rail_direction", "0"}, {"rail_data_bit", "1"}};
    check(placesAs("minecraft:golden_rail", rail, "minecraft:golden_rail", poweredRail)
              && placesFirst("minecraft:golden_rail", rail, "minecraft:golden_rail", poweredRail),
        "L-496: an unpowered rail counts as the powered ghost");
    check(placesAs("minecraft:golden_rail", {{"rail_direction", "1"}, {"rail_data_bit", "0"}}, "minecraft:golden_rail",
                    poweredRail),
        "L-503: a powered rail is placed whatever its direction too");

    check(placesAs("minecraft:cauldron", {{"cauldron_liquid", "water"}, {"fill_level", "0"}}, "minecraft:cauldron",
                   {{"cauldron_liquid", "lava"}, {"fill_level", "6"}})
              && placesAs("minecraft:campfire", {{"extinguished", "0"}}, "minecraft:campfire", {{"extinguished", "1"}})
              && placesAs("minecraft:copper_bulb", {{"lit", "0"}, {"powered_bit", "0"}}, "minecraft:copper_bulb",
                          {{"lit", "1"}, {"powered_bit", "1"}})
              && placesAs("minecraft:oak_leaves", {{"persistent_bit", "1"}}, "minecraft:oak_leaves",
                          {{"persistent_bit", "0"}}),
        "L-496: contents, fire, power and leaves decay are fixed after placing");
    check(!placesAs("minecraft:oak_log", {{"pillar_axis", "x"}}, "minecraft:oak_log", {{"pillar_axis", "y"}})
              && !placesFirst("minecraft:oak_log", {{"pillar_axis", "x"}}, "minecraft:oak_log", {{"pillar_axis", "y"}}),
        "L-496: the log's axis is the placement's");

    // The item id a Lit pair is carried under: the off form, except the
    // redstone torch whose lit block is the item.
    using lamium::schematic::rules::obtainableLitName;
    check(obtainableLitName("minecraft:redstone_torch") == "minecraft:redstone_torch"
              && obtainableLitName("minecraft:unlit_redstone_torch") == "minecraft:redstone_torch",
        "L-496: both torch forms name the carried redstone torch");
    check(obtainableLitName("minecraft:daylight_detector_inverted") == "minecraft:daylight_detector"
              && obtainableLitName("minecraft:lit_redstone_lamp") == "minecraft:redstone_lamp"
              && obtainableLitName("minecraft:lit_furnace") == "minecraft:furnace",
        "L-496: other Lit pairs name their off-form item");
    check(obtainableLitName("minecraft:dropper") == "minecraft:dropper"
              && obtainableLitName("minecraft:stone") == "minecraft:stone",
        "L-496: a name outside the pairs stays itself");
}
