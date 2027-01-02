#pragma once
#include "ui/HudElement.h"
#include <cmath>
#include <optional>

namespace lamium::information::offhand {
// The offhand slot, a HUD element that starts beside the hotbar (BACKLOG L-75, L-522,
// docs/demos/offhand-slot.html). Pure: placement from the hotbar control the game laid out.
struct Box { float x, y, w, h; };

// The vanilla hotbar is 22 units tall; a taller one (Pocket UI) scales the slot.
inline constexpr float hotbarUnits = 22, slotUnits = 22, gapUnits = 6;

// How large one of the hotbar's units is; the slot at 100 % is as tall as the hotbar.
inline float hotbarUnit(Box hotbar) {
    return std::isfinite(hotbar.h) && hotbar.h > 0 ? hotbar.h / hotbarUnits : 1;
}
// Where the element stands for ui::placeElement: one left beside the hotbar
// gets the offsets that put its bottom right corner a gap left of the hotbar,
// on its bottom line; one placed elsewhere is as it is. Nothing when the
// hotbar's box is unusable: the game decides where the hotbar is, and no box
// says nothing about a place.
inline std::optional<ui::HudElement> besideHotbar(ui::HudElement element, Box hotbar, float screenW, float screenH) {
    if (element.anchor != ui::Anchor::BesideHotbar) return element;
    for (float v : {hotbar.x, hotbar.y, hotbar.w, hotbar.h, screenW, screenH})
        if (!std::isfinite(v)) return std::nullopt;
    if (hotbar.w <= 0 || hotbar.h <= 0 || screenW <= 0 || screenH <= 0) return std::nullopt;
    auto const at = ui::anchorFactors(element.anchor);
    element.dx += hotbar.x - gapUnits * hotbarUnit(hotbar) - screenW * at.x;
    element.dy += hotbar.y + hotbar.h - screenH * at.y;
    return element;
}
// The 16x16 icon sits where the hotbar puts it: one cap unit, then the
// 18x18 cell centered in the 20x22 slot image. Not rounded: the hotbar can
// sit on a half unit (y 336.5 on a 360-unit screen) and its icons do too.
inline Box iconBox(Box slot) {
    float unit = slot.h / slotUnits;
    return {slot.x + 3 * unit, slot.y + 3 * unit, 16 * unit, 16 * unit};
}
inline bool shown(bool enabled, bool holding, bool emptyFrame) { return enabled && (holding || emptyFrame); }
// Where the layout editor shows the hotbar: where the game last laid it out
// on a screen of this size, else the desktop layout's place (182x22 units,
// bottom center).
inline Box editorHotbar(std::optional<Box> seen, float seenW, float seenH, float screenW, float screenH) {
    if (seen && std::abs(seenW - screenW) < .5f && std::abs(seenH - screenH) < .5f) return *seen;
    return {std::round((screenW - 182) / 2), screenH - 22, 182, 22};
}
}
