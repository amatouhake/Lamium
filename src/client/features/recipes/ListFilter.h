#pragma once
#include "features/recipes/RecipeIndex.h"
#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// L-359: narrowing the item list: by what is typed, and to what can be made
// from what is held. Pure.
namespace lamium::recipes {
// ASCII letters only: the rest of UTF-8 has no case here and compares as it is.
inline std::string lowered(std::string_view text) {
    std::string out(text);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}
// The open screen as a place to lay a recipe in (L-380): the crafting grid (`side` 2 or 3), or a station whose
// slots take a recipe's cells one each: the furnaces' and the stonecutter's input, the smithing table's template,
// base and addition. `Other`: none.
struct Bench {
    Station station = Station::Other;
    int side = 0;
    bool operator==(Bench const&) const = default;
};
inline int benchSlots(Station station) {
    switch (station) {
    case Station::Furnace: case Station::BlastFurnace: case Station::Smoker: case Station::Stonecutter: return 1;
    case Station::Smithing: return 3;
    case Station::BrewingStand: return 2; // the ingredient and the bottle before (L-361); the stand's own slots differ
    default: return 0;
    }
}
inline bool benchAny(Bench const& bench) { return bench.station == Station::Crafting ? bench.side > 0 : benchSlots(bench.station) > 0; }
// Whether the bench can take the recipe: a crafting recipe that fits the grid, or one its station does with as many
// cells as it has slots.
inline bool benchMakes(Bench const& bench, Recipe const& recipe) {
    if (bench.station == Station::Crafting) return bench.side > 0 && recipe.station == Station::Crafting && fitsGrid(recipe, bench.side);
    int const slots = benchSlots(bench.station);
    return slots > 0 && static_cast<int>(recipe.cells.size()) == slots
        && std::find(recipe.stations.begin(), recipe.stations.end(), bench.station) != recipe.stations.end();
}
// The view's tab whose recipes the bench takes: crafting, or the station's process.
inline Kind benchKind(Bench const& bench) { return bench.station == Station::Crafting ? Kind::Crafting : kindOf(bench.station); }
// Per item: whether a recipe for it can be made once from `held` as it is, without making anything first: at a
// bench (`bench`), one it takes; elsewhere a crafting recipe of any size. An ingredient any of several items
// satisfies takes them together.
inline std::vector<bool> canMakeNow(Index const& index, std::map<Item, Count> const& held, Bench const& bench = {}) {
    std::vector<bool> out(index.items.size(), false);
    for (auto const& recipe : index.recipes) {
        if (recipe.own || out[static_cast<size_t>(recipe.makes)]) continue;
        if (benchAny(bench) ? !benchMakes(bench, recipe) : recipe.station != Station::Crafting) continue;
        bool enough = !recipe.uses.empty();
        for (auto const& part : recipe.uses)
            if (heldOf(index, held, part.group ? index.groupItem(part.id) : part.id) < part.count) { enough = false; break; }
        if (enough) out[static_cast<size_t>(recipe.makes)] = true;
    }
    return out;
}
}
