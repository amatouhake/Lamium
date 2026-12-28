#pragma once
#include "features/map/Waypoints.h"
#include "ui/Widgets.h"
#include <map>
#include <vector>

namespace lamium::map {
struct WaypointDiamondLook {
    float opacity = 1;
    bool hollow = false;
    bool edged = true;
    float hollowOpacity = -1; // Negative: the edge's opacity.
};
inline void fillDiamondRows(MinecraftUIRenderContext& context, float cx, float cy, int size, ui::Rgb color, float opacity) {
    auto rows = diamondRows(size);
    float top = cy - static_cast<float>(rows.size()) / 2;
    for (size_t i = 0; i < rows.size(); ++i) {
        float half = static_cast<float>(rows[i]) + .5f;
        ui::fill(context, cx - half, top + i, 2 * half, 1, color, opacity);
    }
}
// Behind a shared waypoint's mark: its color fading outwards from the black
// edge (L-502), which such a mark needs everywhere, or the two run together.
inline void drawSharedHalo(MinecraftUIRenderContext& context, float cx, float cy, HaloShape shape, ui::Rgb color, float opacity = 1) {
    thread_local std::map<HaloShape, std::vector<HaloRow>> made; // The few shapes the screens use
    auto& rows = made[shape];
    if (rows.empty()) rows = haloRows(shape);
    for (auto const& row : rows)
        ui::fill(context, cx + static_cast<float>(row.x) - .5f, cy + static_cast<float>(row.y) - .5f, static_cast<float>(row.width), 1,
                 color, row.opacity * opacity);
}
// A waypoint diamond as rows of rectangles. `edged` is the world marker's black edge;
// a flat glyph uses the color over the whole size (the waypoints screen's rows).
inline void drawWaypointDiamond(MinecraftUIRenderContext& context, float cx, float cy, int size, ui::Rgb color,
                                WaypointDiamondLook look = {}) {
    if (look.edged) fillDiamondRows(context, cx, cy, size, ui::palette::shade, ui::opacity::edge * look.opacity);
    int const colored = look.edged ? size - 2 : size;
    fillDiamondRows(context, cx, cy, colored, color, look.opacity);
    if (!look.hollow) return;
    float const opacity = look.hollowOpacity >= 0 ? look.hollowOpacity : ui::opacity::edge * look.opacity;
    fillDiamondRows(context, cx, cy, hollowSize(colored), ui::palette::shade, opacity);
}
}
