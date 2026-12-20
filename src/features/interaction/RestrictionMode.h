#pragma once
#include <array>
#include <optional>
#include <string_view>
namespace lamium::interaction {
// The restriction shape, shared by breaking and placement (L-15). Saved by
// name under interaction.restrictionShape; append only.
enum class RestrictionMode { Plane, Line, Layer };
inline constexpr std::array<std::string_view,3> restrictionNames{"plane","line","layer"};
inline constexpr std::array<std::string_view,3> restrictionLabels{"mode.plane","mode.line","mode.layer"};
// A breaking mode saved before the L-15 redesign (interaction.breakingMode).
// Column became Line (a top or bottom face gives the vertical column) and
// Height band became Layer, keeping its rows.
struct LegacyMode { RestrictionMode shape; bool heightBand = false; };
inline std::optional<LegacyMode> legacyRestrictionMode(std::string_view name) {
    if (name == "plane") return LegacyMode{RestrictionMode::Plane};
    if (name == "line" || name == "column") return LegacyMode{RestrictionMode::Line};
    if (name == "layer") return LegacyMode{RestrictionMode::Layer};
    if (name == "heightBand") return LegacyMode{RestrictionMode::Layer, true};
    return std::nullopt;
}
}
