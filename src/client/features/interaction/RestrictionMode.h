#pragma once
#include <array>
#include <optional>
#include <string_view>
namespace lamium::interaction {
// The restriction shape, shared by breaking and placement (L-15): a straight
// line along the view, an upright wall facing the view or a layer, smallest
// first (maintainer 2026-12-21). Saved by name under
// interaction.restrictionShape, so the order may change.
enum class RestrictionMode { Line, Wall, Layer };
inline constexpr std::array<std::string_view,3> restrictionNames{"line","wall","layer"};
inline constexpr std::array<std::string_view,3> restrictionLabels{"mode.line","mode.wall","mode.layer"};
// The height beyond the first block's row reaches this far either way.
inline constexpr int restrictionHeightLimit = 15;
// How a height reads in the toast and the status (maintainer 2026-12-21): by
// direction, not by sign. label: the key whose "Name: ..." pattern names it
// and shows a positive value; words: the key of the value's words, the label
// itself when positive; number: the size to format.
struct HeightWords { std::string_view label, words; int number; };
inline HeightWords heightWords(RestrictionMode mode, int height) {
    bool const wall = mode == RestrictionMode::Wall;
    std::string_view const label = wall ? "restrictionDepth" : "restrictionHeight";
    if (height == 0) return {label, wall ? "restrictionDepth.zero" : "restrictionHeight.zero", 0};
    if (height < 0) return {label, wall ? "restrictionDepth.near" : "restrictionHeight.down", -height};
    return {label, label, height};
}
// A breaking mode saved by 0.11.0 or earlier (interaction.breakingMode).
// Plane becomes Layer: it was the default and always saved, so most files have
// it unchosen, and on a top face it was a level floor (maintainer 2026-12-22).
// Column becomes Line, and Height band becomes Layer with its rows.
struct LegacyMode { RestrictionMode shape; bool heightBand = false; };
inline std::optional<LegacyMode> legacyRestrictionMode(std::string_view name) {
    if (name == "plane") return LegacyMode{RestrictionMode::Layer};
    if (name == "line" || name == "column") return LegacyMode{RestrictionMode::Line};
    if (name == "layer") return LegacyMode{RestrictionMode::Layer};
    if (name == "heightBand") return LegacyMode{RestrictionMode::Layer, true};
    return std::nullopt;
}
}
