#pragma once
// What a cauldron ghost's tessellation needs in the tessellator's extra-data
// map (L-497): the liquid's texture and layer, and the color the water,
// dye or potion asks for. Pure, tested in tests/SchematicTests.cpp; the
// values are what the game's own cauldron tessellation writes per content
// (probe run 2026-12-20): lava 6 opaque, powder snow 7 opaque, dyed or
// potion water 4 blended, plain water 5 blended.
#include <array>
#include <charconv>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "features/schematic/Nbt.h"

namespace lamium::schematic {
struct CauldronExtra {
    enum class Source { None, FixedColor, PotionColor, DefaultWater };
    Source source = Source::None;
    std::array<float, 4> color{1.f, 1.f, 1.f, 1.f};
    int textureIndex = 5;
    int renderLayer = 3;
    int potionId = -1;
};
// An NBT integer of any of the byte/short/int widths; nothing for other
// types or a missing key.
inline std::optional<std::int32_t> nbtInt(nbt::Compound const& data, std::string_view key) {
    auto const* tag = data.find(key);
    if (!tag) return std::nullopt;
    std::int64_t out = 0;
    if (!tag->integer(out)) return std::nullopt;
    return static_cast<std::int32_t>(out);
}
// A cauldron's saved color as ARGB (0xAARRGGBB) floats; the water is opaque
// once dyed.
inline std::array<float, 4> cauldronArgbColor(std::int32_t argb) {
    return {static_cast<float>((argb >> 16) & 0xFF) / 255.f, static_cast<float>((argb >> 8) & 0xFF) / 255.f,
            static_cast<float>(argb & 0xFF) / 255.f, 1.f};
}
// Which extra-data entry a cauldron ghost needs: none for an empty one,
// a fixed color for lava, powder snow and dyed water, the potion's
// averaged color for a potion, and the game's own water color otherwise.
inline CauldronExtra cauldronExtraFor(std::map<std::string, std::string> const& states, nbt::Compound const* data) {
    int fill = 0;
    if (auto it = states.find("fill_level"); it != states.end())
        std::from_chars(it->second.data(), it->second.data() + it->second.size(), fill);
    if (fill <= 0) return {CauldronExtra::Source::None};
    std::string_view liquid = "water";
    if (auto it = states.find("cauldron_liquid"); it != states.end()) liquid = it->second;
    if (liquid == "lava") return {CauldronExtra::Source::FixedColor, {1.f, 1.f, 1.f, 1.f}, 6, 5, -1};
    if (liquid == "powder_snow") return {CauldronExtra::Source::FixedColor, {1.f, 1.f, 1.f, 1.f}, 7, 5, -1};
    if (data)
        if (auto custom = nbtInt(*data, "CustomColor"))
            return {CauldronExtra::Source::FixedColor, cauldronArgbColor(*custom), 4, 3, -1};
    if (data)
        if (auto potion = nbtInt(*data, "PotionId"); potion && *potion >= 0)
            return {CauldronExtra::Source::PotionColor, {1.f, 1.f, 1.f, 1.f}, 4, 3, *potion};
    return {CauldronExtra::Source::DefaultWater};
}
}
