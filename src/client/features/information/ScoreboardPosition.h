#pragma once
#include "ui/HudEditorLayout.h"
#include <cmath>
#include <optional>
#include <string_view>
class MinecraftUIRenderContext;

namespace lamium::information::scoreboardPosition {
// Places the game's scoreboard sidebar from the HUD layout (L-321), the way
// Chat position places the chat: translation only, the game's measured size
// and all of its styling stay.
// The vanilla hud_screen names the sidebar panel `sidebar`; its parts have
// generic names (`main`, the factory-made rows), so a part is recognized by
// that ancestor.
inline bool sidebarControl(std::string_view name) { return name == "sidebar"; }
// The box a label is drawn in at `scale`. The sidebar's labels are as wide as
// their text and the game measures text in whole units, so a box scaled to
// 34.2 is too narrow for text measured 35, and the game cuts it to "...". A
// label that fits gets the width of the next whole scale, which holds its text
// however the font rounds. One at its maximum width may be cut by the game
// already: it is only rounded up, or more of it would show over the scores.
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
// The editor's stand-in size until the game has drawn a sidebar.
inline constexpr float sampleWidth = 76, sampleHeight = 40;
void start() noexcept;
void stop();
// A sample in the editor; only owned geometry from play is remembered.
// `outline` measures and places it without drawing.
std::optional<ui::hud_editor::Box> preview(MinecraftUIRenderContext&, float width, float height,
                                           ui::HudElement const&, bool outline);
}
