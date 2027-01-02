#pragma once
#include "settings/Settings.h"
#include "ui/HudEditorLayout.h"
#include <optional>
class MinecraftUIRenderContext;
class ScreenView;
class ItemStack;
namespace lamium::information {
// Layout editor preview: draw with this layout instead of the saved one, show
// every element whether or not its feature is on, and fill empty elements
// with sample content so they can be placed.
// Elements marked in `outline` are measured and placed but not drawn: the
// editor shows them as a named frame (L-321).
// Elements marked in `hidden` are left out altogether: the editor draws the
// selected element in a second pass, on top of the others.
// `opacity` scales one element's drawing (HUD layout's hidden elements,
// L-334); at 0 it is measured but nothing is drawn.
struct HudPreview {
    Settings::Hud layout;
    std::array<bool, ui::hudElementCount> outline{}, hidden{};
    std::array<float, ui::hudElementCount> opacity = [] { std::array<float, ui::hudElementCount> all; all.fill(1); return all; }();
};
// Returns where each element was drawn this frame (for editor hit tests).
#ifdef LAMIUM_HUD_EDITOR_TRACE
#include <array>
// Sections: game parts, minimap, status, target, durability and effects,
// inventory, schematic, magnification and toast, info and player list.
inline constexpr size_t hudTraceSections = 9;
std::array<double, hudTraceSections> takeHudTrace();
#endif
ui::hud_editor::Boxes drawHud(MinecraftUIRenderContext&, float width, float height, Settings::Information const&,
                              HudPreview const* preview = nullptr);
// The offhand item beside the game's hotbar (L-75); `view` is the HUD view.
void drawOffhandSlot(MinecraftUIRenderContext&, ScreenView const& view, Settings::Information const&);
// Remembers where the game laid out the hotbar on the HUD view, for the
// layout editor, which draws it there (it opens over another screen).
void noteHotbar(ScreenView const& view);
struct HotbarPlace { float x, y, w, h; };
// Whether the Info HUD drawn this frame covers the game's paper doll or its
// position line, for hiding them there (L-145, option on).
void noteCoveredVanilla(ScreenView const& view, ui::hud_editor::Boxes const& drawn, Settings::Information const&);
HotbarPlace editorHotbar(float width, float height);
// The offhand slot beside that hotbar, where play draws it (L-75); nothing
// where play would draw none.
std::optional<HotbarPlace> editorOffhandSlot(HotbarPlace const& hotbar, float width, float height);
// A biome's name in the game's language, or its id when it has none.
std::string biomeName(std::string const& identifier);
// Forget the status effect row order (L-247): the next frame sorts afresh.
// Called when the effects feature stops and on world exit, so an effect in a
// new world cannot inherit a row order kept from the old one.
void forgetEffectRows();
// Water's icon is its own texture in the water color, not the water item's
// untinted gray (L-294). Draws it and returns true for a water stack; any
// other stack is the caller's to draw. x, y and size in ui::imageUv's units.
bool drawWaterIcon(MinecraftUIRenderContext&, ItemStack const&, float x, float y, float size);
}
