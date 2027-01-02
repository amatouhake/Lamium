#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

namespace lamium::ui {
// HUD element placement model (BACKLOG L-04a, docs/HUD.md, docs/demos/hud.html).
// Elements are info lines, target, status, toast and the zoom magnification.
// The debug view is not an element: it is fixed to the screen edges. Pure
// math; InfoHud draws. Append new ids: they index saved boxes.
enum class HudElementId { Info, Target, Status, Toast, Magnification, Durability, Minimap, Schematic, PlayerList, Inventory, UsedSlots, StatusEffects, Chat, PaperDoll, Scoreboard, BossBars, Container, OffhandSlot };
// How many elements there are: arrays indexed by HudElementId take their size from here.
inline constexpr size_t hudElementCount = static_cast<size_t>(HudElementId::OffhandSlot) + 1;
enum class Anchor {
    TopLeft, TopCenter, TopRight,
    MiddleLeft, Center, MiddleRight,
    BottomLeft, BottomCenter, BottomRight,
    // Its left edge hangs from the screen's middle, so it keeps its gap to the crosshair at any size (L-501).
    // Only a default: a drop or a snap gives one of the nine above.
    BesideCrosshair,
    // Left of the game's hotbar, wherever the game puts that (L-522). Only a default too. The hotbar's
    // place is not known here: offhand::besideHotbar gives the offsets from the screen's bottom middle.
    BesideHotbar,
};
struct AnchorFactors { float x, y; };
inline constexpr AnchorFactors anchorFactors(Anchor anchor) {
    switch (anchor) {
    case Anchor::TopLeft: return {0, 0};
    case Anchor::TopCenter: return {.5f, 0};
    case Anchor::TopRight: return {1, 0};
    case Anchor::MiddleLeft: return {0, .5f};
    case Anchor::Center:
    case Anchor::BesideCrosshair: return {.5f, .5f};
    case Anchor::MiddleRight: return {1, .5f};
    case Anchor::BottomLeft: return {0, 1};
    case Anchor::BottomCenter:
    case Anchor::BesideHotbar: return {.5f, 1};
    default: return {1, 1};
    }
}
// The point of the element that sits there: the same share of its size, but for the ones beside the crosshair and the hotbar.
inline constexpr AnchorFactors elementFactors(Anchor anchor) {
    return anchor == Anchor::BesideCrosshair ? AnchorFactors{0, .5f}
        : anchor == Anchor::BesideHotbar ? AnchorFactors{1, 1} : anchorFactors(anchor);
}
// Line: a background behind each line (Info, Status and the player list; L-98, L-128). Append: saved as ints.
enum class ElementBackground { None, Card, Line };
// Placement is an anchor plus an offset, but the anchor is never chosen
// directly: where an element is dropped decides it (docs/HUD.md).
struct HudElement {
    Anchor anchor = Anchor::TopLeft;
    float dx = 0, dy = 0; // GUI-unit offset from the anchor point.
    float scale = 100; // Percent, hudScaleMin-hudScaleMax.
    ElementBackground background = ElementBackground::None;
    bool shadow = true;
    // Text at the standard size (as at 100 %) whatever the scale; off: the text follows the scale (L-357).
    bool standardText = false;
};
// Scale bounds and the step of the editor's buttons and handles (L-321);
// a typed value may be any whole percent. 25-400 % since L-384: below 50 %
// text needs "standard size" to stay readable.
inline constexpr float hudScaleMin = 25, hudScaleMax = 400, hudScaleStep = 5;
// An element pushed past the screen edge (Alt while moving it, L-384) keeps
// at least this much of each side on the screen, so it can always be grabbed.
inline constexpr float hudKeepVisible = 8;
// Saved offsets are kept within this: wide enough for a 400 % element pushed
// past the edge and for inward offsets on any screen, only bounding nonsense.
inline constexpr float hudOffsetLimit = 4096;
// The range an element's left (or top) may take along one axis when it may
// leave the screen: all but hudKeepVisible of it outside either edge.
inline float keepOnScreen(float start, float size, float screen) {
    float const keep = std::min(hudKeepVisible, std::max(0.f, size));
    return std::clamp(start, keep - size, std::max(keep - size, screen - keep));
}
inline float clampHudScale(float scale) {
    return std::clamp(std::isfinite(scale) ? scale : 100.f, hudScaleMin, hudScaleMax);
}
// One press of - or +: to the next multiple of the step, so a typed 123 goes
// to 120 or 125.
inline float stepHudScale(float scale, int direction) {
    float units = clampHudScale(scale) / hudScaleStep;
    float next = direction < 0 ? std::ceil(units) - 1 : std::floor(units) + 1;
    return clampHudScale(next * hudScaleStep);
}
// Elements that appear only in some situations: the layout editor shows them
// as a named frame until selected (L-321).
inline constexpr bool hudConditional(HudElementId id) {
    return id == HudElementId::Target || id == HudElementId::Status || id == HudElementId::Toast
        || id == HudElementId::Magnification || id == HudElementId::Schematic || id == HudElementId::PlayerList
        || id == HudElementId::Scoreboard || id == HudElementId::BossBars || id == HudElementId::Container;
}
// Drawn by the game and only moved by Lamium (L-174, L-309): the editor
// frames them in another color and offers position and scale but no look
// controls.
inline constexpr bool hudGameDrawn(HudElementId id) {
    return id == HudElementId::Chat || id == HudElementId::PaperDoll || id == HudElementId::Scoreboard
        || id == HudElementId::BossBars;
}
// Gap from the screen edge used by defaults and snap-to; flush is allowed.
inline constexpr float hudInset = 4;
// Defaults match docs/demos/hud-editor.html.
// Elements with graphics beside their text, whose text may keep the standard size while the
// element is scaled (L-357). Text-only elements keep their scale as their text; text drawn on
// graphics (a slot's count) follows the scale.
inline constexpr bool hudTextChoice(HudElementId id) {
    return id == HudElementId::Minimap || id == HudElementId::Durability || id == HudElementId::StatusEffects
        || id == HudElementId::Target || id == HudElementId::Schematic || id == HudElementId::PlayerList;
}
// The zoom an element's text is drawn at, for its scale (1 = 100 %).
inline float hudTextZoom(HudElementId id, HudElement const& element) {
    return hudTextChoice(id) && element.standardText ? 1.f : clampHudScale(element.scale) / 100;
}
// Text follows the scale by default, on new installs and a reset too (maintainer 2026-11-30); the
// minimap's starts at the standard size: its text need not grow with the map (L-457, 2026-12-07).
inline constexpr HudElement defaultHudElement(HudElementId id) {
    switch (id) {
    // Info per line and Status on a card: chosen in game for L-98 (2026-10-06).
    case HudElementId::Info: return {Anchor::TopLeft, hudInset, hudInset, 100, ElementBackground::Line, true};
    case HudElementId::Target: return {Anchor::TopCenter, 0, hudInset, 100, ElementBackground::Card, false};
    case HudElementId::Status: return {Anchor::MiddleRight, -hudInset, -20, 100, ElementBackground::Card, true};
    // Small and away from the crosshair so it does not compete with the view.
    case HudElementId::Magnification: return {Anchor::Center, 0, 36, 75, ElementBackground::None, true};
    case HudElementId::Durability: return {Anchor::BottomLeft, hudInset, -hudInset, 100, ElementBackground::None, true};
    case HudElementId::Minimap: return {Anchor::TopRight, -hudInset, hudInset, 100, ElementBackground::None, true, true};
    // Left, below where the info lines usually end (docs/demos/schematic.html).
    case HudElementId::Schematic: return {Anchor::MiddleLeft, hudInset, 0, 100, ElementBackground::Card, false};
    // Top center while its key is held (docs/demos/player-list.html).
    case HudElementId::PlayerList: return {Anchor::TopCenter, 0, hudInset, 100, ElementBackground::Card, true};
    // Bottom right: the used-slot counter in the corner and the grid above it,
    // clear of the hotbar (chosen in game 2026-10-11).
    case HudElementId::Inventory: return {Anchor::BottomRight, -hudInset, -hudInset - 17, 100, ElementBackground::Card, true};
    case HudElementId::UsedSlots: return {Anchor::BottomRight, -hudInset, -hudInset, 100, ElementBackground::Card, true};
    // Right middle, where the game shows its effect icons, below the
    // automation status (L-147, maintainer 2026-10-12).
    case HudElementId::StatusEffects: return {Anchor::MiddleRight, -hudInset, 48, 100, ElementBackground::Card, true};
    // Flush left, above two default durability rows with a 4-unit gap (L-174).
    case HudElementId::Chat: return {Anchor::BottomLeft, 0, -44, 100, ElementBackground::None, true};
    // The game's own place on desktop UI: the top left corner (L-309).
    case HudElementId::PaperDoll: return {Anchor::TopLeft, 0, 0, 100, ElementBackground::None, true};
    // The game's own place: the middle of the right edge (L-321).
    case HudElementId::Scoreboard: return {Anchor::MiddleRight, 0, 0, 100, ElementBackground::None, true};
    // The game's own place on desktop UI: top center, its grid 2 units down (L-323).
    case HudElementId::BossBars: return {Anchor::TopCenter, 0, 2, 100, ElementBackground::None, true};
    // Right of the crosshair, clear of it (docs/demos/container-look.html).
    case HudElementId::Container: return {Anchor::BesideCrosshair, 12, 0, 100, ElementBackground::None, false};
    // The hotbar's own look and place, as if it were one more of its slots (L-75).
    case HudElementId::OffhandSlot: return {Anchor::BesideHotbar, 0, 0, 100, ElementBackground::None, false};
    // Above the armor and absorption rows over the hotbar.
    default: return {Anchor::BottomCenter, 0, -72, 100, ElementBackground::Card, false};
    }
}
inline constexpr std::string_view hudElementKey(HudElementId id) {
    switch (id) {
    case HudElementId::Info: return "info";
    case HudElementId::Target: return "target";
    case HudElementId::Status: return "status";
    case HudElementId::Magnification: return "magnification";
    case HudElementId::Durability: return "durability";
    case HudElementId::Minimap: return "minimap";
    case HudElementId::Schematic: return "schematic";
    case HudElementId::PlayerList: return "playerList";
    case HudElementId::Inventory: return "inventory";
    case HudElementId::UsedSlots: return "usedSlots";
    case HudElementId::StatusEffects: return "statusEffects";
    case HudElementId::Chat: return "chat";
    case HudElementId::PaperDoll: return "paperDoll";
    case HudElementId::Scoreboard: return "scoreboard";
    case HudElementId::BossBars: return "bossBars";
    case HudElementId::Container: return "container";
    case HudElementId::OffhandSlot: return "offhandSlot";
    default: return "toast";
    }
}
inline float scaledExtent(float size, float scale) {
    if (!std::isfinite(size) || size < 0) return 0;
    return size * clampHudScale(scale) / 100;
}
struct ElementPlacement { float x, y; };
// Top-left of an element whose anchor point sits `factor` across the screen.
inline float anchorOrigin(float screen, float size, float factor) { return (screen - size) * factor; }
// One axis of placeElement: inside the screen, unless the offset points out
// past the edge the element is held by; then it may stay out (L-384), all
// but hudKeepVisible of it. So an element moved in by a smaller window still
// comes back in, and one put past the edge stays there. One wider than the
// screen (a 400 % element) is held by the middle when its overhangs are
// alike, so it may stay out wherever it is held.
inline float placeAxis(float origin, float offset, float size, float screen, float factor) {
    float const at = origin + offset;
    if (size > screen || (factor == 0 && offset < 0) || (factor == 1 && offset > 0)) return keepOnScreen(at, size, screen);
    return std::clamp(at, 0.f, std::max(0.f, screen - size));
}
// The anchor point stays put when the element grows; clamp to the screen.
inline ElementPlacement placeElement(float screenW, float screenH, float elemW, float elemH,
                                     HudElement const& element) {
    if (!std::isfinite(screenW) || !std::isfinite(screenH) || screenW <= 0 || screenH <= 0
        || !std::isfinite(elemW) || !std::isfinite(elemH) || elemW < 0 || elemH < 0) return {};
    auto factors = anchorFactors(element.anchor), own = elementFactors(element.anchor);
    float dx = std::isfinite(element.dx) ? element.dx : 0;
    float dy = std::isfinite(element.dy) ? element.dy : 0;
    return {placeAxis(screenW * factors.x - elemW * own.x, dx, elemW, screenW, factors.x),
            placeAxis(screenH * factors.y - elemH * own.y, dy, elemH, screenH, factors.y)};
}
// 0 start, 1 middle, 2 end along one axis. The nearer screen edge holds the
// element, so it grows away from that edge; only an element whose gaps to
// both edges are within a sixth of the screen of each other is centered. (The
// screen third of its center was used before; a tall Info HUD near the top
// then anchored to the middle and moved when it grew, 2026-10-06.)
inline int anchorSlot(float start, float size, float screen) {
    float before = start, after = screen - start - size;
    if (std::abs(before - after) <= screen / 6) return 1;
    return before < after ? 0 : 2;
}
inline Anchor anchorFor(float x, float y, float elemW, float elemH, float screenW, float screenH) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(elemW) || !std::isfinite(elemH)
        || !std::isfinite(screenW) || !std::isfinite(screenH) || screenW <= 0 || screenH <= 0) return Anchor::TopLeft;
    constexpr Anchor grid[3][3] = {{Anchor::TopLeft, Anchor::TopCenter, Anchor::TopRight},
                                   {Anchor::MiddleLeft, Anchor::Center, Anchor::MiddleRight},
                                   {Anchor::BottomLeft, Anchor::BottomCenter, Anchor::BottomRight}};
    return grid[anchorSlot(y, elemH, screenH)][anchorSlot(x, elemW, screenW)];
}
// Store a drop with its top-left at x,y: anchorFor picks the anchor; the
// offset keeps it exactly where it was dropped.
inline HudElement placeAt(HudElement element, float x, float y, float elemW, float elemH, float screenW, float screenH) {
    element.anchor = anchorFor(x, y, elemW, elemH, screenW, screenH);
    auto factors = anchorFactors(element.anchor);
    element.dx = std::round(x - anchorOrigin(screenW, elemW, factors.x));
    element.dy = std::round(y - anchorOrigin(screenH, elemH, factors.y));
    if (!std::isfinite(element.dx)) element.dx = 0;
    if (!std::isfinite(element.dy)) element.dy = 0;
    return element;
}
// "Snap to" one of the nine positions, keeping the inset from the edges.
inline HudElement snapTo(HudElement element, Anchor anchor) {
    auto factors = anchorFactors(anchor);
    element.anchor = anchor;
    element.dx = factors.x == 0 ? hudInset : factors.x == 1 ? -hudInset : 0;
    element.dy = factors.y == 0 ? hudInset : factors.y == 1 ? -hudInset : 0;
    return element;
}
// Drag magnet: pull a coordinate onto the edge, the inset or the center when
// within `reach`; returns the guide line position that caught it.
struct Magnet { float position; std::optional<float> line; };
inline Magnet magnet(float position, float size, float screen, float reach = 3) {
    struct Candidate { float at, line; };
    Candidate candidates[] = {{0, 0}, {hudInset, hudInset}, {screen - size, screen},
                              {screen - size - hudInset, screen - hudInset}, {(screen - size) / 2, screen / 2}};
    Magnet best{position, std::nullopt};
    float distance = reach;
    for (auto const& c : candidates) {
        float d = std::abs(position - c.at);
        if (d < distance || (d == distance && !best.line)) { distance = d; best = {c.at, c.line}; }
    }
    return best;
}
}
