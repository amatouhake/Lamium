#pragma once
#include "features/map/Waypoints.h"
#include "ui/Widgets.h"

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
