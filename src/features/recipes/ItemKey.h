#pragma once
#include <charconv>
#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// L-359: an item as the recipe code names it. Most items are their name. The
// few the game tells apart by an aux value (bed and banner colors, tipped
// arrows, stews, firework stars, map kinds) carry it: "minecraft:bed@14".
// Aux 0 is the bare name, so an item without variants never changes its key.
// "name@*" is how the game's table says "any aux"; it is never an item.
// L-363: the few told apart by data alone carry the data that makes them what
// they are, as SNBT after the rest: "minecraft:enchanted_book{ench:[{id:9s,lvl:5s}]}".
// A key is worked out from the stack alone, so a carried stack and a creative
// entry meet; the recipe table's keys never carry data.
namespace lamium::recipes {
inline constexpr int anyAux = 32767;
// Longest data a key carries (keys are saved, up to 400 bytes, RecipeNotesStore.cpp): a rocket of three explosions
// fits; longer data is left out and the item keys as its name (a rocket of more stars as the bare rocket).
inline constexpr size_t maxKeyData = 340;
inline std::string itemKey(std::string_view name, int aux, std::string_view data = {}) {
    std::string out(name);
    if (aux == anyAux) out += "@*";
    else if (aux != 0) out += "@" + std::to_string(aux);
    out += data;
    return out;
}
struct ItemKeyParts {
    std::string_view name;
    int aux = 0;
    std::string_view data; // "{...}", empty for none
};
// The key without its data: what the recipe table and a name's lookups know.
inline std::string_view baseKey(std::string_view key) {
    auto const brace = key.find('{'); // an item's name never holds one; its data may hold '@'
    return brace == std::string_view::npos || key.back() != '}' ? key : key.substr(0, brace);
}
inline ItemKeyParts splitItemKey(std::string_view key) {
    std::string_view const base = baseKey(key);
    std::string_view const data = key.substr(base.size());
    auto const at = base.rfind('@');
    if (at == std::string_view::npos) return {base, 0, data};
    auto const tail = base.substr(at + 1);
    if (tail == "*") return {base.substr(0, at), anyAux, data};
    int aux = 0;
    auto const end = tail.data() + tail.size();
    auto const read = std::from_chars(tail.data(), end, aux);
    if (read.ec != std::errc{} || read.ptr != end) return {base, 0, data}; // not a key's tail: the name has an '@' of its own
    return {base.substr(0, at), aux, data};
}
// The top-level user data tags that make an item what it is (seen in the creative list, VALIDATION-LOG
// 2026-11-24), each with the value (SNBT) that adds nothing: every banner color has Type 0, the ominous one 1.
// A banner's patterns count too, though no creative banner has any (a carried one keeps them); none is plain.
struct IdentityTag {
    std::string_view tag;
    std::string_view plain; // empty: every value counts
};
inline std::span<IdentityTag const> identityTags(std::string_view name) {
    static constexpr IdentityTag book[]{{"ench", ""}}, rocket[]{{"Fireworks", ""}}, banner[]{{"Type", "0"}, {"Patterns", "[]"}};
    if (name == "minecraft:enchanted_book") return book;
    if (name == "minecraft:firework_rocket") return rocket;
    if (name == "minecraft:banner") return banner;
    return {};
}
// A key's data from the identity tags a stack holds: `valueOf` gives a tag's value as SNBT, nothing where the
// stack lacks it. Empty where nothing counts or the data is too long to keep.
inline std::string identityData(std::span<IdentityTag const> tags, std::function<std::optional<std::string>(std::string_view tag)> const& valueOf) {
    std::string out;
    for (auto const& [tag, plain] : tags) {
        auto const value = valueOf(tag);
        if (!value || value->empty() || (!plain.empty() && *value == plain)) continue;
        out += (out.empty() ? "{" : ",") + std::string(tag) + ":" + *value;
    }
    if (out.empty()) return out;
    out += "}";
    return out.size() <= maxKeyData ? out : std::string();
}
inline std::string identityData(std::string_view name, std::function<std::optional<std::string>(std::string_view tag)> const& valueOf) {
    return identityData(identityTags(name), valueOf);
}
// An item outside that table whose creative entries share a name and aux (an add-on's items under one id) is told
// apart by the tags those entries differ in: what the list itself says makes each one what it is, so no add-on
// needs naming. `entries`: each entry's top-level tags as SNBT. A tag one entry lacks differs too; a tag whose
// value somewhere was too long to keep (`longValue`) is left out, or it would empty every key it is in. Of those,
// only as few as tell the entries apart as well as all of them do: a tag that merely starts differently (a gun's
// ammo or fire mode beside its id) would change with use and part a carried stack from its entry. Picked one at a
// time by how many entries each sets apart, a text value (an id) before a number on a tie: few, not always the
// fewest, which is enough for the one-id-tag case and cheap. Sorted, so a key reads the
// same every time; none where the entries are alike or need more tags than a key holds.
using StackTags = std::map<std::string, std::string, std::less<>>;
inline constexpr size_t maxLearnedTags = 8;
inline constexpr char longValue = '#'; // no SNBT starts with it
inline std::vector<std::string> differingTags(std::span<StackTags const> entries) {
    std::vector<std::string> out;
    if (entries.size() < 2) return out;
    StackTags const& first = entries.front();
    std::map<std::string_view, bool> differs; // every tag any entry holds: whether some entry is unlike the first
    for (auto const& entry : entries)
        for (auto const& [tag, value] : entry) {
            auto const mine = first.find(tag);
            bool const unlike = mine == first.end() || mine->second != value;
            auto [seen, added] = differs.emplace(tag, unlike);
            if (!added && unlike) seen->second = true;
        }
    for (auto const& [tag, value] : first)
        for (auto const& entry : entries)
            if (!entry.contains(tag)) { differs[tag] = true; break; }
    for (auto const& [tag, unlike] : differs) {
        if (!unlike || tag.empty() || tag.size() > 64) continue;
        bool kept = true;
        for (auto const& entry : entries)
            if (auto found = entry.find(tag); found != entry.end() && found->second.starts_with(longValue)) { kept = false; break; }
        if (kept) out.emplace_back(tag);
    }
    if (out.empty() || out.size() > 64) return {};
    constexpr std::string_view absent = "\x01"; // no SNBT is this
    auto apart = [&](std::vector<std::string> const& tags) {
        std::set<std::string> seen;
        for (auto const& entry : entries) {
            std::string sign;
            for (auto const& tag : tags) {
                auto const found = entry.find(tag);
                sign += found == entry.end() ? absent : std::string_view(found->second);
                sign += '\0';
            }
            seen.insert(std::move(sign));
        }
        return seen.size();
    };
    // A value that is no number, list or compound: quoted or not, as the game writes it.
    auto number = [](std::string_view v) {
        if (!v.empty() && (v.back() == 'b' || v.back() == 's' || v.back() == 'l' || v.back() == 'f' || v.back() == 'd'
                           || v.back() == 'B' || v.back() == 'S' || v.back() == 'L' || v.back() == 'F' || v.back() == 'D'))
            v.remove_suffix(1);
        if (!v.empty() && (v.front() == '-' || v.front() == '+')) v.remove_prefix(1);
        bool digit = false;
        for (char c : v)
            if (c >= '0' && c <= '9') digit = true;
            else if (c != '.') return false;
        return digit;
    };
    auto text = [&](std::string const& tag) {
        for (auto const& entry : entries)
            if (auto found = entry.find(tag); found != entry.end()) {
                std::string_view const v = found->second;
                if (v.empty() || v.front() == '{' || v.front() == '[' || number(v)) return false;
            }
        return true;
    };
    auto valueIn = [&](StackTags const& entry, std::string const& tag) {
        auto const found = entry.find(tag);
        return found == entry.end() ? absent : std::string_view(found->second);
    };
    size_t const goal = apart(out);
    std::vector<std::string> chosen;
    std::vector<std::string> signs(entries.size()); // each entry's values of `chosen`, so a try adds one value
    std::set<std::string> seen;
    for (size_t now = 1; now < goal;) {
        if (chosen.size() == maxLearnedTags) return {};
        std::string const* best = nullptr;
        size_t bestApart = now;
        bool bestText = false;
        for (auto const& tag : out) {
            if (std::ranges::find(chosen, tag) != chosen.end()) continue;
            seen.clear();
            for (size_t i = 0; i < entries.size(); ++i) seen.insert(signs[i] + std::string(valueIn(entries[i], tag)));
            size_t const n = seen.size();
            bool const isText = text(tag);
            if (n > bestApart || (n == bestApart && best && isText && !bestText)) best = &tag, bestApart = n, bestText = isText;
        }
        if (!best) return {}; // cannot be: a pair still alike under `chosen` differs in some tag of `out`
        chosen.push_back(*best);
        for (size_t i = 0; i < entries.size(); ++i) (signs[i] += valueIn(entries[i], *best)) += '\0';
        now = bestApart;
    }
    std::ranges::sort(chosen);
    return chosen;
}
}
