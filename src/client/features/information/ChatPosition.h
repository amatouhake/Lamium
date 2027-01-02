#pragma once
#include "ui/HudEditorLayout.h"
#include <cmath>
#include <optional>
class MinecraftUIRenderContext;

namespace lamium::information::chatPosition {
// Translation and a uniform scale only: the game's measured layout (line
// breaks, spacing) and all of its styling stay. `chatW`, `chatH` are the
// game's measured size; the placed box has the element's scale applied.
// Shared with the scoreboard (L-321). Scaled larger than the screen it is
// still placed, partly off screen (L-384); only the game's own size must fit.
inline float zoom(ui::HudElement const& element) { return ui::clampHudScale(element.scale) / 100; }
inline std::optional<ui::hud_editor::Box> placed(float width, float height, float chatW, float chatH,
                                               ui::HudElement const& element) {
    for (float v : {width, height, chatW, chatH}) if (!std::isfinite(v)) return std::nullopt;
    float w = chatW * zoom(element), h = chatH * zoom(element);
    if (width <= 0 || height <= 0 || chatW <= 0 || chatH <= 0 || chatW > width || chatH > height)
        return std::nullopt;
    auto at = ui::placeElement(width, height, w, h, element);
    return ui::hud_editor::Box{at.x, at.y, w, h};
}
inline std::optional<ui::hud_editor::Point> translated(float width, float height, ui::hud_editor::Box panel,
                                                     ui::hud_editor::Point position, ui::HudElement const& element) {
    for (float v : {panel.x, panel.y, position.x, position.y}) if (!std::isfinite(v)) return std::nullopt;
    auto box = placed(width, height, panel.w, panel.h, element);
    if (!box) return std::nullopt;
    // A part keeps its place inside the panel, scaled with it.
    float z = zoom(element);
    ui::hud_editor::Point point{box->x + (position.x - panel.x) * z, box->y + (position.y - panel.y) * z};
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) return std::nullopt;
    return point;
}
// The box a label as wide as its text is drawn in at `scale` (the scoreboard's
// labels and the boss bars' names; the chat's box is fixed and wraps its text).
// The game measures text in whole units, so a box scaled to 34.2 is too narrow
// for text measured 35, and the game cuts it to "...". A label that fits gets
// the width of the next whole scale, which holds its text however the font
// rounds. One at its maximum width may be cut by the game already: it is only
// rounded up, or more of it would show over what is beside it.
// `x` is the scaled label's; the text stays where it was. `side` is the text's
// place in its box: 0 left, .5 center, 1 right.
struct LabelSpan { float x, width; };
inline LabelSpan labelSpan(float x, float width, float maxWidth, float scale, float side) {
    float const scaled = width * scale;
    if (scale == 1 || !std::isfinite(scaled) || scaled <= 0) return {x, scaled};
    bool const atMaximum = std::isfinite(maxWidth) && maxWidth > 0 && width > maxWidth - .01f;
    float const room = atMaximum ? std::ceil(scaled) : width * std::ceil(scale);
    return {x - (room - scaled) * side, room};
}
void start() noexcept;
void stop();
// A sample in the editor; only owned geometry from play is remembered.
std::optional<ui::hud_editor::Box> preview(MinecraftUIRenderContext&, float width, float height,
                                         ui::HudElement const&);
}
