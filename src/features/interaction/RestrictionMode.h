#pragma once
#include <array>
#include <optional>
#include <string_view>
namespace lamium::interaction {
// The restriction shape, shared by breaking and placement (L-15): a layer of
// rows, a straight line along the view, or an upright wall facing the view.
// Saved by name under interaction.restrictionShape; append only.
enum class RestrictionMode { Layer, Line, Wall };
inline constexpr std::array<std::string_view,3> restrictionNames{"layer","line","wall"};
inline constexpr std::array<std::string_view,3> restrictionLabels{"mode.layer","mode.line","mode.wall"};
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
