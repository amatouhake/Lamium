#pragma once
#include "features/inspection/SlotItem.h"
#include <span>
class ItemStack;
class ItemStackBase;
class MinecraftUIRenderContext;
class ScreenView;

// L-494, L-514: a shulker box shows how full it is as a bar on its slot, and one that holds one kind of item shows
// it small in the slot's bottom-right corner: in the game's
// slots (hotbar, inventory, containers), found through their item renderer, and in the Inventory HUD. Client thread
// only.
namespace lamium::inspection::slot_item {
// What `box` shows, nothing when it is not a shulker box or is empty. `only`: null with two kinds or more (SlotItem.h),
// kept until the world is left, one stack per kind. The switches are the caller's.
struct Contents {
    ItemStack const* only = nullptr;
    int used = 0;
    bool full = false; // Every slot in use, every stack at its limit; asked only while the bar is on
};
Contents contentsOf(ItemStackBase const& box);
// The boxes' only items at their corners, with the glint of enchanted ones.
struct CornerItem {
    ItemStack const* item;
    Corner at;
};
void drawCorners(MinecraftUIRenderContext& context, std::span<CornerItem const> corners);
// Screen pixels per GUI unit, for overBar.
double pixelsPerUnit(MinecraftUIRenderContext& context);
// The bar over an icon of `size` units at (x, y); nothing for an empty box.
void drawFullness(MinecraftUIRenderContext& context, float x, float y, float size, Contents const& inside);
// The game's slots that draw a shulker box, recorded while their screen draws, by their collection and index. Their
// real stacks are read and the corners drawn by Inspection's last after-render listener of that screen, before a held
// tooltip goes on top.
bool pending();
void drawPending(ScreenView& screen, MinecraftUIRenderContext& context);
void forget();
void start();
void stop();
}
