#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace lamium::map::dimensions {
// A custom dimension (id 3 and up, L-445): saved data keeps its number, and
// the game's identifier and height range are remembered beside the world's
// map (`dimensions.json`) to name it and to bound its cave layers.
struct Info {
    int id = 0;
    std::string identifier; // As the game names it, e.g. "example:sky_islands"; empty when not seen yet.
    int minY = -64, maxY = 319;
    bool operator==(Info const&) const = default;
};
inline constexpr bool custom(int id) { return id >= 3; }
// The words of the identifier after its namespace, each capitalized:
// "example:sky_islands" -> "Sky Islands". Empty when there are none.
inline std::string displayName(std::string_view identifier) {
    if (auto colon = identifier.rfind(':'); colon != std::string_view::npos) identifier.remove_prefix(colon + 1);
    std::string out;
    bool start = true;
    for (char c : identifier) {
        if (c == '_' || c == '-' || c == ' ' || c == '.') {
            if (!out.empty() && out.back() != ' ') out += ' ';
            start = true;
            continue;
        }
        out += start ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        start = false;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
// Vanilla heights, and what a custom dimension is taken to span until seen.
inline constexpr int heightMin(int id) { return id == 1 || id == 2 ? 0 : -64; }
inline constexpr int heightMax(int id) { return id == 1 ? 127 : id == 2 ? 255 : 319; }
// Adds or replaces `info` by id, kept in id order; true when anything changed.
inline bool remember(std::vector<Info>& known, Info const& info) {
    auto at = known.begin();
    while (at != known.end() && at->id < info.id) ++at;
    if (at != known.end() && at->id == info.id) {
        if (*at == info) return false;
        *at = info;
        return true;
    }
    known.insert(at, info);
    return true;
}
// Another data's remembered dimensions merged in with its map (a data merge): each one this data has not
// seen, or has no identifier for, is taken; true when anything changed.
inline bool mergeKnown(std::vector<Info>& known, std::vector<Info> const& other) {
    bool changed = false;
    for (auto const& d : other) {
        auto at = std::find_if(known.begin(), known.end(), [&](Info const& k) { return k.id == d.id; });
        if (at == known.end() || (at->identifier.empty() && !d.identifier.empty())) changed = remember(known, d) || changed;
    }
    return changed;
}
// The custom dimensions that get a tab of their own on the world map
// (custom-dimensions-2.html 4, custom-dimensions-3.html A): all of `ids` while
// `fits(tabs, more)` holds, `more` being how many go under "+N". Otherwise the
// most `priority` (then id order) allows, kept in id order so tabs do not
// trade places; the first of `priority` (else the lowest id) alone when not
// even one fits, so the player's own dimension never hides in the list.
template <class Fits>
std::vector<int> tabsThatFit(std::vector<int> const& ids, std::vector<int> const& priority, Fits&& fits) {
    if (ids.empty() || fits(ids, size_t{0})) return ids;
    auto has = [](std::vector<int> const& list, int id) { return std::find(list.begin(), list.end(), id) != list.end(); };
    std::vector<int> order;
    for (int id : priority)
        if (has(ids, id) && !has(order, id)) order.push_back(id);
    for (int id : ids)
        if (!has(order, id)) order.push_back(id);
    for (size_t n = order.size() - 1; n >= 1; --n) {
        std::vector<int> tabs;
        for (int id : ids)
            if (std::find(order.begin(), order.begin() + n, id) != order.begin() + n) tabs.push_back(id);
        if (fits(tabs, ids.size() - n)) return tabs;
    }
    return {order.front()};
}
// The identifier a command names a dimension by: vanilla ones fixed; empty
// for a custom one (its identifier comes from DimensionSession's info).
inline std::string_view vanillaIdentifier(int id) {
    return id == 0 ? "minecraft:overworld" : id == 1 ? "minecraft:the_nether" : id == 2 ? "minecraft:the_end" : "";
}
// The document beside the map (`fileName` in its folder): custom dimensions
// only, unknown keys and out-of-range values dropped.
inline constexpr char const* fileName = "dimensions.json";
std::string encode(std::vector<Info> const&);
std::vector<Info> decode(std::string_view);
}
