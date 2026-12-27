#pragma once
// Placement assist (L-265, docs/PLACEMENT-ASSIST.md): the pure part. Which
// clicks and looks to try for a ghost cell, in which order, whether a
// predicted block counts as the ghost's, and the faked look's auth input
// values. The game glue (PlacementAssist.cpp) asks the block's own
// placement rule for each candidate and sends the first that matches.
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "features/schematic/CheckRules.h"

namespace lamium::schematic::assist {
// Faces as the game numbers them: 0 down, 1 up, 2 north (-z), 3 south (+z),
// 4 west (-x), 5 east (+x).
inline constexpr std::array<std::array<int, 3>, 6> offsets{{{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}}};
inline constexpr unsigned char opposite(unsigned char face) { return static_cast<unsigned char>(face ^ 1); }

struct Look {
    float pitch = 0, yaw = 0;
    bool faked = false;
};
// One way to place into the cell: click the neighbor in direction `dir` from
// the cell on its face `face` (which looks at the cell), at `click` relative
// to that neighbor, while looking `look`.
struct Candidate {
    unsigned char dir = 0, face = 1;
    std::array<float, 3> click{};
    Look look;
};

// The point on `face` of a block, relative to the block; side faces at
// height `y` (0..1), top and bottom at their middle.
inline std::array<float, 3> clickOn(unsigned char face, float y) {
    std::array<float, 3> at{0.5f, y, 0.5f};
    switch (face) {
    case 0: at[1] = 0; break;
    case 1: at[1] = 1; break;
    case 2: at[2] = 0; break;
    case 3: at[2] = 1; break;
    case 4: at[0] = 0; break;
    default: at[0] = 1; break;
    }
    return at;
}
inline float wrapYaw(float yaw) {
    yaw = std::fmod(yaw, 360.0f);
    if (yaw >= 180.0f) yaw -= 360.0f;
    if (yaw < -180.0f) yaw += 360.0f;
    return yaw;
}
// The looks to try: the player's own first (nothing faked), then the four
// horizontal facings level, then each facing looking steeply down and up
// (blocks that face up or down follow the pitch).
inline std::vector<Look> looks(float pitch, float yaw) {
    std::vector<Look> out{{pitch, yaw, false}};
    for (float p : {0.0f, 80.0f, -80.0f})
        for (float y : {0.0f, 90.0f, 180.0f, -90.0f}) out.push_back({p, wrapYaw(y), true});
    return out;
}
// Neighbors in this order: below first (placing on the ground, as most
// building goes), then the four sides, then above.
inline constexpr std::array<unsigned char, 6> neighborOrder{0, 2, 3, 4, 5, 1};
// Every candidate for a cell whose neighbor in direction d can be clicked
// when clickable[d]. Unfaked looks come first, so a placement the player's
// own look already makes sends nothing extra.
inline std::vector<Candidate> candidates(std::array<bool, 6> const& clickable, float pitch, float yaw) {
    std::vector<Candidate> out;
    for (Look const& look : looks(pitch, yaw))
        for (unsigned char dir : neighborOrder) {
            if (!clickable[dir]) continue;
            unsigned char const face = opposite(dir);
            if (face <= 1) out.push_back({dir, face, clickOn(face, 0.5f), look});
            else
                for (float y : {0.25f, 0.75f}) out.push_back({dir, face, clickOn(face, y), look});
        }
    return out;
}

// Whether a candidate's click point (on the neighbor at `neighbor`, `click`
// relative to it) is within `reach` of the eye: a placement carries only a
// click the player could make by hand (maintainer 2026-11-29; the server
// refused beyond about 7 blocks).
inline bool clickInReach(std::array<double, 3> eye, std::array<int, 3> neighbor, std::array<float, 3> click, double reach) {
    double sum = 0;
    for (int i = 0; i < 3; ++i) {
        double const d = neighbor[i] + static_cast<double>(click[i]) - eye[i];
        sum += d * d;
    }
    return sum <= reach * reach;
}

// Whether a block's collision box has any volume: the game places one without
// (redstone dust, a torch) where the player stands.
inline bool collides(std::array<float, 3> low, std::array<float, 3> high) {
    return high[0] > low[0] && high[1] > low[1] && high[2] > low[2];
}
// Whether a body's box reaches into a cell; touching its side is outside.
inline bool reachesInto(std::array<float, 3> low, std::array<float, 3> high, std::array<int, 3> cell) {
    for (int i = 0; i < 3; ++i)
        if (low[i] >= static_cast<float>(cell[i] + 1) || high[i] <= static_cast<float>(cell[i])) return false;
    return true;
}

using States = std::map<std::string, std::string>;
// On/off forms of one block (the check's Lit name rules) count as the same
// block: power or use changes one into the other, never a replace.
inline bool sameBlockKind(std::string_view actualName, std::string_view ghostName) {
    return rules::sameType(actualName, ghostName, rules::Lit);
}
// The one Lit pair whose on form is not power but a use: a daylight
// detector inverted by hand.
inline bool needsInvert(std::string_view actualName, std::string_view ghostName) {
    return actualName == "minecraft:daylight_detector" && ghostName == "minecraft:daylight_detector_inverted";
}
// The rule (maintainer 2026-12-28, L-503): a state that differs keeps a ghost
// from being placed only when the block would have to be broken and placed
// again to get it. These states come right, or can be made right, without
// that: the neighbors set them (a stair's corner, a wall's connections, a
// rail's curve), later use and redstone do (open, powered, signal,
// crafting), or contents, growth and the world. A ghost differing only in
// these still counts as placed; the Check judges them as usual. Checked
// against VanillaStates.h (SDK 26.60.4); a state not listed counts as the
// placement's, so an unknown one is never placed wrong.
inline bool derivedState(std::string_view name) {
    // The check's signal and growth states: power and time, never placement.
    if (rules::ignoredState(name, rules::Signal | rules::Growth)) return true;
    static constexpr std::string_view names[] = {
        // Neighbor connections and post-placement shape.
        "minecraft:corner", "wall_post_bit", "wall_connection_type_east", "wall_connection_type_north",
        "wall_connection_type_south", "wall_connection_type_west", "open_bit", "in_wall_bit", "toggle_bit",
        "output_subtract_bit", "attached_bit", "disarmed_bit", "suspended_bit", "occupied_bit",
        // A fence's connections follow its neighbors (2026-11-28 run).
        "minecraft:connection_east", "minecraft:connection_north", "minecraft:connection_south",
        "minecraft:connection_west",
        // Redstone dust turns to its neighbors (none, side, up; L-503).
        "redstone_east", "redstone_north", "redstone_south", "redstone_west",
        // Rails turn, curve and climb to the rails beside them; shelves join.
        "rail_direction", "powered_shelf_type",
        // Mechanism, power and world state the placement does not set.
        "crafting", "lit", "active", "bloom", "can_summon", "creaking_heart_state", "natural", "ominous",
        "trial_spawner_state", "vault_state", "conditional_bit", "stability", "stability_check", "update_bit",
        "persistent_bit", "covered_bit", "drag_down", "explode_bit", "infiniburn_bit",
        // Contents, fill, charge, moisture, fire and wear changed later.
        "fill_level", "cauldron_liquid", "composter_fill_level", "bookshelf_occupied_slots", "books_stored",
        "brewing_stand_slot_a_bit", "brewing_stand_slot_b_bit", "brewing_stand_slot_c_bit", "honey_level",
        "respawn_anchor_charge", "end_portal_eye_bit", "extinguished", "bite_counter", "moisturized_amount",
        "brushed_progress", "rehydration_level", "cracked_state", "item_frame_map_bit", "item_frame_photo_bit",
        // Set in the block's own screen, by what lies around it, or without a meaning.
        "structure_block_type", "potent_sulfur_state", "deprecated",
        // Plants and dripstone the neighbors or the world shape.
        "dripstone_thickness", "big_dripleaf_head", "big_dripleaf_tilt", "tip",
        "pale_moss_carpet_side_east", "pale_moss_carpet_side_north", "pale_moss_carpet_side_south",
        "pale_moss_carpet_side_west"};
    for (auto n : names)
        if (n == name) return true;
    return false;
}
// A double slab: the second slab placed into the first (L-437). Its half
// says nothing once both are there.
inline bool doubleSlab(std::string_view name) { return name.ends_with("double_slab"); }
inline std::string singleSlabOf(std::string_view name) {
    return std::string{name.substr(0, name.size() - std::string_view{"double_slab"}.size())} + "slab";
}
inline bool ignoredState(std::string_view ghostName, std::string_view state) {
    return derivedState(state) || (doubleSlab(ghostName) && state == "minecraft:vertical_half");
}
// Vines and lichens hold one bit per face and take more faces one placement
// at a time: some of the ghost's faces are a start, never a wrong block.
inline bool sameOrPart(std::string_view state, std::string_view value, std::string_view ghost) {
    if (value == ghost) return true;
    if (state != "vine_direction_bits" && state != "multi_face_direction_bits") return false;
    unsigned has = 0, wants = 0;
    if (std::from_chars(value.data(), value.data() + value.size(), has).ec != std::errc{}
        || std::from_chars(ghost.data(), ghost.data() + ghost.size(), wants).ec != std::errc{})
        return false;
    return has != 0 && (has & ~wants) == 0;
}
// Whether `predicted` (what the placement would make) counts as the ghost's
// block: the same block, and every state the placement decides equal.
inline bool placesAs(std::string_view predictedName, States const& predicted, std::string_view ghostName, States const& ghost) {
    if (!sameBlockKind(predictedName, ghostName) || needsInvert(predictedName, ghostName)) return false;
    for (auto const& [name, value] : ghost) {
        if (ignoredState(ghostName, name)) continue;
        auto found = predicted.find(name);
        if (found == predicted.end() || !sameOrPart(name, found->second, value)) return false;
    }
    for (auto const& [name, value] : predicted)
        if (!ignoredState(ghostName, name) && !ghost.contains(name)) return false;
    return true;
}

// L-437: the press that places a block also finishes its state by hand's
// means: using it (a repeater's delay, a comparator's mode, open) or placing
// more of the item into the cell (a count, the other slab). A block already
// there is never adjusted.
inline bool usedLater(std::string_view block, std::string_view state) {
    // Doors, trapdoors and fence gates open by hand, iron ones by redstone
    // only; a barrel is open only while someone looks inside.
    if (state == "open_bit")
        return (block.ends_with("door") || block.ends_with("fence_gate")) && block.find("iron_") == std::string_view::npos;
    return state == "repeater_delay" || state == "output_subtract_bit";
}
struct CountState {
    std::string state;
    int value = 0; // items in the cell minus one
};
// The state that counts items placed into one cell, and its value.
inline std::optional<CountState> countState(std::string_view block, States const& states) {
    char const* name = nullptr;
    if (block == "minecraft:sea_pickle") name = "cluster_count";
    else if (block == "minecraft:snow_layer") name = "height";
    else if (block == "minecraft:turtle_egg") name = "turtle_egg_count";
    else if (block.ends_with("candle")) name = "candles";
    if (!name) return std::nullopt;
    auto found = states.find(name);
    if (found == states.end()) return std::nullopt;
    std::string const& v = found->second;
    if (block == "minecraft:turtle_egg") {
        static constexpr std::string_view eggs[] = {"one_egg", "two_egg", "three_egg", "four_egg"};
        for (int i = 0; i < 4; ++i)
            if (v == eggs[i]) return CountState{name, i};
        return std::nullopt;
    }
    int value = 0;
    if (std::from_chars(v.data(), v.data() + v.size(), value).ec != std::errc{}) return std::nullopt;
    return CountState{name, value};
}
// Whether one placement making `predicted` can be finished into the ghost's
// block in the same press: the same block (or one slab of a double slab),
// every state the placement decides equal, a count not above the ghost's.
inline bool placesFirst(std::string_view predictedName, States const& predicted, std::string_view ghostName, States const& ghost) {
    if (doubleSlab(ghostName)) return predictedName == singleSlabOf(ghostName);
    if (!sameBlockKind(predictedName, ghostName)) return false;
    auto const count = countState(predictedName, predicted), wanted = countState(ghostName, ghost);
    if (count.has_value() != wanted.has_value() || (count && count->value > wanted->value)) return false;
    for (auto const& [name, value] : ghost) {
        if (ignoredState(ghostName, name) || usedLater(ghostName, name) || (wanted && name == wanted->state)) continue;
        auto found = predicted.find(name);
        if (found == predicted.end() || !sameOrPart(name, found->second, value)) return false;
    }
    for (auto const& [name, value] : predicted)
        if (!ignoredState(ghostName, name) && !usedLater(ghostName, name) && !ghost.contains(name)) return false;
    return true;
}
// Items the press needs beyond the first: the other slab, the rest of a count.
inline int moreItems(std::string_view predictedName, States const& predicted, std::string_view ghostName, States const& ghost) {
    if (doubleSlab(ghostName)) return predictedName == ghostName ? 0 : 1;
    auto const count = countState(predictedName, predicted), wanted = countState(ghostName, ghost);
    return count && wanted && wanted->value > count->value ? wanted->value - count->value : 0;
}
// Items in the cell against the ghost's (a slab 1 of 2, candles 1 of 3),
// for the "not enough" toast.
inline std::pair<int, int> itemsInCell(std::string_view blockName, States const& block, std::string_view ghostName, States const& ghost) {
    if (doubleSlab(ghostName)) return {blockName == ghostName ? 2 : blockName == singleSlabOf(ghostName) ? 1 : 0, 2};
    auto const count = countState(blockName, block), wanted = countState(ghostName, ghost);
    return {count ? count->value + 1 : 0, wanted ? wanted->value + 1 : 1};
}
// Whether the press uses the block after placing it.
inline bool usesAfter(std::string_view predictedName, States const& predicted, std::string_view ghostName, States const& ghost) {
    if (!sameBlockKind(predictedName, ghostName)) return false;
    if (needsInvert(predictedName, ghostName)) return true;
    for (auto const& [name, value] : ghost)
        if (usedLater(ghostName, name)) {
            auto found = predicted.find(name);
            if (found == predicted.end() || found->second != value) return true;
        }
    return false;
}
// The next action that brings the block in the cell to the ghost's: none
// left, use it, place one more (clicking `face`), or nothing by hand can.
struct FinishStep {
    enum Kind { Done, Use, Add, Stuck } kind = Done;
    unsigned char face = 1;
};
inline FinishStep nextFinish(std::string_view blockName, States const& block, std::string_view ghostName, States const& ghost) {
    if (doubleSlab(ghostName)) {
        if (blockName == ghostName) return {FinishStep::Done};
        if (blockName != singleSlabOf(ghostName)) return {FinishStep::Stuck};
        auto half = block.find("minecraft:vertical_half");
        // The second slab goes on the first's open side.
        return {FinishStep::Add, static_cast<unsigned char>(half != block.end() && half->second == "top" ? 0 : 1)};
    }
    if (!sameBlockKind(blockName, ghostName)) return {FinishStep::Stuck};
    auto const count = countState(blockName, block), wanted = countState(ghostName, ghost);
    if (count.has_value() != wanted.has_value()) return {FinishStep::Stuck};
    bool use = needsInvert(blockName, ghostName);
    for (auto const& [name, value] : ghost) {
        auto found = block.find(name);
        bool const same = found != block.end() && found->second == value;
        if (usedLater(ghostName, name)) use = use || !same;
        else if (!ignoredState(ghostName, name) && !(wanted && name == wanted->state) && !same) return {FinishStep::Stuck};
    }
    if (count && count->value < wanted->value) return {FinishStep::Add, 1};
    if (count && count->value > wanted->value) return {FinishStep::Stuck};
    return {use ? FinishStep::Use : FinishStep::Done};
}

// The first state that keeps `predicted` from counting as the ghost's, for
// the log when nothing places it (so the derived list can grow); empty when
// the blocks differ or nothing does.
inline std::string firstDifference(States const& predicted, States const& ghost) {
    for (auto const& [name, value] : ghost) {
        if (derivedState(name)) continue;
        auto found = predicted.find(name);
        if (found == predicted.end()) return name + " missing";
        if (found->second != value) return name + " " + found->second + " not " + value;
    }
    for (auto const& [name, value] : predicted)
        if (!derivedState(name) && !ghost.contains(name)) return name + " not in the ghost";
    return {};
}

// The faked look's auth input values (L-265 traces: the move input turned
// with the look leaves the movement as it was). `strafe` is positive to the
// left, as the game's move vector; yaw in degrees, 0 facing +z.
struct Move {
    float strafe = 0, forward = 0;
};
inline constexpr float degrees = 3.14159265358979f / 180.0f;
inline Move turnedMove(Move move, float yaw, float newYaw) {
    float const a = yaw * degrees, b = newYaw * degrees;
    // World direction: forward along (-sin a, cos a), left along (cos a, sin a).
    float const wx = -std::sin(a) * move.forward + std::cos(a) * move.strafe;
    float const wz = std::cos(a) * move.forward + std::sin(a) * move.strafe;
    return {wx * std::cos(b) + wz * std::sin(b), -wx * std::sin(b) + wz * std::cos(b)};
}
// The direction keys a move vector reads as (forward, back, left, right).
struct Keys {
    bool up = false, down = false, left = false, right = false;
};
inline Keys keysOf(Move move) {
    constexpr float threshold = 0.3f;
    return {move.forward > threshold, move.forward < -threshold, move.strafe > threshold, move.strafe < -threshold};
}
// The unit view vector of a look, as the auth input's camera orientation.
inline std::array<float, 3> viewOf(float pitch, float yaw) {
    float const p = pitch * degrees, y = yaw * degrees;
    return {-std::sin(y) * std::cos(p), -std::sin(p), std::cos(y) * std::cos(p)};
}
}
