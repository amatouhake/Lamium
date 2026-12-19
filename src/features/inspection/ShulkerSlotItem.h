#pragma once
class ItemStack;
class ItemStackBase;
class MinecraftUIRenderContext;
class ScreenView;

// L-494: a shulker box that holds one kind of item shows it small in its slot's bottom-right corner: in the game's
// slots (hotbar, inventory, containers), found through their item renderer, and in the Inventory HUD. Client thread
// only.
namespace lamium::inspection::slot_item {
// The item to show for `box`, or null: not a shulker box, empty, or two kinds (SlotItem.h). Kept until the world is
// left, one stack per kind. The switch is the caller's.
ItemStack const* shownFor(ItemStackBase const& box);
// The game's slots that draw a shulker box, recorded while their screen draws, by their collection and index. Their
// real stacks are read and the corners drawn by Inspection's last after-render listener of that screen, before a held
// tooltip goes on top.
bool pending();
void drawPending(ScreenView& screen, MinecraftUIRenderContext& context);
void forget();
void start();
void stop();
}
