#pragma once
#include "features/schematic/Placement.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Comparing a placed schematic with what the client sees, and counting what
// is left to place (BACKLOG L-93). Blocks are identified by name and by the
// state key from PaletteBlock::key(); reading them from the world is glue.
namespace lamium::schematic {
enum class CellState : std::uint8_t {
    Ignored,  // structure void, or an extra block while extras are ignored
    Unknown,  // chunk not loaded; never counted as placed or wrong
    Correct,
    Missing,  // nothing (air) where a block belongs
    Wrong,    // a different block
    State,    // the right block with other states (facing, half...)
    Extra,    // a block where the schematic has air
};
struct WorldBlock {
    std::string_view name;
    std::string_view key;
    bool air() const { return name == "minecraft:air"; }
};
// `expected` is null for structure void. `world` is null when not loaded.
inline CellState classify(PaletteBlock const* expected, std::string_view expectedKey,
                          std::optional<WorldBlock> world, bool countExtras) {
    if (!expected) return CellState::Ignored;
    if (!world) return CellState::Unknown;
    if (expected->isAir()) {
        if (world->air()) return CellState::Correct;
        return countExtras ? CellState::Extra : CellState::Ignored;
    }
    if (world->air()) return CellState::Missing;
    if (world->name != expected->name) return CellState::Wrong;
    return world->key == expectedKey ? CellState::Correct : CellState::State;
}

// The second layer (water in a waterlogged block), judged once the block
// itself is right: the file's liquid there and the world's must be the same
// (none on both sides included). Any difference is a state mistake, like
// any other differing state (strict check, decided 2026-10-09).
inline CellState withLiquid(CellState block, bool liquidMatches) {
    return block == CellState::Correct && !liquidMatches ? CellState::State : block;
}

// What the client reads at a placement's cell, compared by the glue: `same`
// and `sameType` against the expected block, or against the file's liquid
// where the file has air with a liquid in the second layer.
struct CellReading {
    bool placeholder = false; // the client's stand-in block while a chunk arrives
    bool expectsAir = false, expectsLiquid = false;
    bool known = true;        // the expected block is a known game block
    bool same = false, sameType = false, actualAir = false;
    bool liquidsMatch = true; // the file's liquid and the world's are the same (none on both included)
};
// A loaded cell's state. Air with a liquid in the second layer is water
// standing there, judged against the liquid; any other block is judged
// first, then its waterlogging (withLiquid).
inline CellState classifyReading(CellReading const& r, bool countExtras) {
    CellState state;
    if (r.placeholder) state = CellState::Unknown;
    else if (r.expectsAir && r.expectsLiquid)
        return r.same ? CellState::Correct : r.actualAir ? CellState::Missing : r.sameType ? CellState::State : CellState::Wrong;
    else if (r.expectsAir) state = r.actualAir ? CellState::Correct : countExtras ? CellState::Extra : CellState::Ignored;
    else if (!r.known) state = CellState::Unknown;
    else if (r.same) state = CellState::Correct;
    else if (r.actualAir) state = CellState::Missing;
    else state = r.sameType ? CellState::State : CellState::Wrong;
    return r.expectsAir ? state : withLiquid(state, r.liquidsMatch);
}

// L-183: what the ignore entries (CheckIgnores.h) make of a cell: left out
// as a place, or a wrong state whose every difference a rule covers, counted
// as correct.
enum class IgnoreMark : std::uint8_t { None, Place, Items };

// For a block of the right kind in the wrong state: which states differ, in
// key order, at most `limit` of them. A state only one side has shows "-".
struct StateDifference {
    std::string key, expected, actual;
    // Not a block state (block entity data, a shulker box's opening).
    bool fixed = false;
    // L-183: what a rule names: empty for a block state (its key), else a
    // language-independent id starting with '#' (`key` is then the label as
    // drawn, which the target card matches on).
    std::string item;
    bool ruled = false; // a rule covers it
    bool operator==(StateDifference const&) const = default;
};
// The item a rule names for a difference: a block state's name, or the '#'
// id of a block entity field, note block instrument or shulker box opening.
inline std::string const& itemId(StateDifference const& d) { return d.item.empty() ? d.key : d.item; }
inline constexpr std::string_view instrumentItem = "#instrument", openingItem = "#opening";
inline std::vector<StateDifference> stateDifferences(std::map<std::string, std::string> const& expected,
                                                     std::map<std::string, std::string> const& actual,
                                                     size_t limit = 3) {
    std::vector<StateDifference> result;
    auto e = expected.begin(), a = actual.begin();
    while ((e != expected.end() || a != actual.end()) && result.size() < limit) {
        if (a == actual.end() || (e != expected.end() && e->first < a->first)) {
            result.push_back({e->first, e->second, "-", false, {}}); ++e;
        } else if (e == expected.end() || a->first < e->first) {
            result.push_back({a->first, "-", a->second, false, {}}); ++a;
        } else {
            if (e->second != a->second) result.push_back({e->first, e->second, a->second, false, {}});
            ++e; ++a;
        }
    }
    return result;
}

// The row naming a waterlogging difference in a mistake's state list.
inline StateDifference liquidDifference(bool expected, bool actual) {
    return {"waterlogged", expected ? "true" : "false", actual ? "true" : "false", false, {}};
}

// The row naming a shulker box's opening (block entity data, L-179); faces
// in the game's order: down, up, north, south, west, east, under the named
// facing state's key so the card and the Check pane name it (L-112).
inline StateDifference faceDifference(int expected, int actual) {
    constexpr char const* names[6] = {"down", "up", "north", "south", "west", "east"};
    auto name = [&](int face) { return face >= 0 && face < 6 ? std::string(names[face]) : std::to_string(face); };
    return {"minecraft:facing_direction", name(expected), name(actual), true, std::string(openingItem)};
}

// What a cell adds to the counts once ignore entries apply (L-183): nothing
// for a place (like extras' "do not count"); a correct block for a wrong
// state whose differences are all ruled.
inline std::optional<CellState> countedState(CellState state, IgnoreMark mark) {
    if (mark == IgnoreMark::Place) return std::nullopt;
    if (mark == IgnoreMark::Items) return CellState::Correct;
    return state;
}
struct Tally {
    std::uint64_t correct = 0, missing = 0, wrong = 0, state = 0, extra = 0, unknown = 0;
    // Blocks the schematic asks for (air excluded): what "correct / total" counts.
    std::uint64_t total() const { return correct + missing + wrong + state + unknown; }
    std::uint64_t mistakes() const { return wrong + state + extra; }
    void add(CellState state, bool expectsBlock) {
        switch (state) {
        case CellState::Correct: if (expectsBlock) ++correct; break;
        case CellState::Missing: ++missing; break;
        case CellState::Wrong: ++wrong; break;
        case CellState::State: ++this->state; break;
        case CellState::Extra: ++extra; break;
        case CellState::Unknown: if (expectsBlock) ++unknown; break;
        case CellState::Ignored: break;
        }
    }
    void add(CellState state, bool expectsBlock, IgnoreMark mark) {
        if (auto counted = countedState(state, mark)) add(*counted, expectsBlock);
    }
};

// Entities are checked by type and place only: one of the same type standing
// at the spot counts, and each entity in the world counts for one spot.
// "At" is within half a block across (a neighbor on the next block is
// another spot) and a block up or down (slabs, carpets).
struct EntitySpot {
    std::string_view identifier;
    double x = 0, y = 0, z = 0;
};
inline constexpr double entityReach = 1.0, entityReachAcross = .5;
inline std::vector<bool> matchEntities(std::span<EntitySpot const> expected, std::span<EntitySpot const> actual,
                                       double reach = entityReach) {
    std::vector<bool> placed(expected.size()), used(actual.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        auto const& want = expected[i];
        size_t best = actual.size();
        double bestDistance = entityReachAcross * entityReachAcross;
        for (size_t j = 0; j < actual.size(); ++j) {
            auto const& have = actual[j];
            if (used[j] || have.identifier != want.identifier || std::abs(have.y - want.y) > reach) continue;
            double dx = have.x - want.x, dz = have.z - want.z, distance = dx * dx + dz * dz;
            if (distance <= bestDistance) { bestDistance = distance; best = j; }
        }
        if (best < actual.size()) { used[best] = true; placed[i] = true; }
    }
    return placed;
}
// The item a player places this entity with, if a survival player can hold
// one (armor stand, painting, minecarts, end crystal); empty for mobs and the
// rest: a spawn egg stands for a mob in icons only, and a boat's item depends
// on its wood. What the Materials tab counts as carried and hands to the plan.
inline std::string entityPlacer(std::string_view identifier) {
    if (identifier == "minecraft:ender_crystal") return "minecraft:end_crystal";
    for (std::string_view same : {"minecraft:armor_stand", "minecraft:painting", "minecraft:minecart", "minecraft:chest_minecart",
                                  "minecraft:hopper_minecart", "minecraft:tnt_minecart", "minecraft:command_block_minecart"})
        if (identifier == same) return std::string(same);
    return {};
}
// The language key of an entity's name: vanilla keys leave out "minecraft:".
inline std::string entityNameKey(std::string_view identifier) {
    if (identifier.starts_with("minecraft:")) identifier.remove_prefix(10);
    return "entity." + std::string(identifier) + ".name";
}

// Per palette block name: how many the schematic needs and how many are placed.
struct Material {
    std::uint64_t needed = 0, placed = 0;
    std::uint64_t remaining() const { return needed - placed; }
};
using Materials = std::map<std::string, Material>;
// Whether the next verification pass of the selected placement starts now
// (L-426): at once after a change was noticed or while the check is on
// screen, else once `rest` has passed since the last one ended. The rest is
// for what nothing notices: block entity data, blocks beyond the drawn
// sections.
inline bool passStarts(bool noticed, bool onScreen, std::chrono::nanoseconds sinceLast, std::chrono::nanoseconds rest) {
    return noticed || onScreen || sinceLast >= rest;
}
inline void addMaterial(Materials& materials, PaletteBlock const& expected, CellState state) {
    if (expected.isAir()) return;
    auto& material = materials[expected.name];
    ++material.needed;
    if (state == CellState::Correct) ++material.placed;
}
}
