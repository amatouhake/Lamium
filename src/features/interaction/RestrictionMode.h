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
// A breaking mode saved by 0.11.0 or earlier (interaction.breakingMode).
// Plane became Wall, Column became Line, and Height band became Layer with
// its rows.
struct LegacyMode { RestrictionMode shape; bool heightBand = false; };
inline std::optional<LegacyMode> legacyRestrictionMode(std::string_view name) {
    if (name == "plane") return LegacyMode{RestrictionMode::Wall};
    if (name == "line" || name == "column") return LegacyMode{RestrictionMode::Line};
    if (name == "layer") return LegacyMode{RestrictionMode::Layer};
    if (name == "heightBand") return LegacyMode{RestrictionMode::Layer, true};
    return std::nullopt;
}
}
