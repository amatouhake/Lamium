#pragma once
#include <string>
class ItemStackBase;
class Level;
class MinecraftUIRenderContext;
namespace lamium::inspection {
// An item's hover text with Lamium's lines, for a tip Lamium draws itself.
std::string hoverText(ItemStackBase const&, Level&);
bool start();
void stop();
// Called right before the game draws an item tooltip, inside the screen's
// own drawing: what it paints is above the screen's controls and under the
// tooltip (L-170's list beside the anvil). One painter; null removes it.
// Client thread.
void setBeforeTooltip(void (*painter)(MinecraftUIRenderContext&));
// While `wants` answers true, the game's tooltip is not drawn inside the
// screen but after every after-render painter, on top of them (the recipe
// list's bands). `dropDeferredTooltip` throws this frame's away, the
// container preview too (a slot under Lamium's open window). One asker; null removes it. Client thread.
void setDeferTooltip(bool (*wants)());
void dropDeferredTooltip();
// The Food values icons (L-92) on a tip Lamium draws itself (L-363), on the line of `blanks` blank glyphs the
// stack's hover text reserved, whose left end is x and top y: as in the game's tooltip. Nothing when the
// stack is no food or its icons are not what the line was made for.
void drawFoodLine(MinecraftUIRenderContext&, ItemStackBase const&, int blanks, float x, float y);
// Whether it draws anything: Food values on, the stack a food whose icons the line was made for.
bool foodLineFits(ItemStackBase const&, int blanks);
}
