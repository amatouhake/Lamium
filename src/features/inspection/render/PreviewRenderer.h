#pragma once
#include "features/inspection/render/BundleBox.h"
#include "features/inspection/render/PreviewLayout.h"
#include <optional>
#include <string>
#include <vector>

class ItemStack;

class MinecraftUIRenderContext;
class ScreenView;

namespace lamium::inspection::preview {
struct ContainerPreview;
}

namespace lamium::inspection::render {

/// Draws a ContainerPreview as an overlay on top of a container screen.
///
/// Must be called from the AfterUIRenderEvent of the ScreenView that owns the
/// hovered slot: at that point the engine has already flushed its own UI
/// batches, so everything drawn here is flushed explicitly.
/// The game's hover text this frame: its box and the pointer position it was placed from.
struct HoverTextBox {
    Rect  box;
    float cursorX, cursorY;
    bool  attach = false; // Sit right above it even when apart (the bundle tooltip, drawn below the pointer)
};

// One box for a bundle in the game's panel's place (L-448): what the game's panel would show, worked out by Lamium.
struct BundleBoxView {
    bundle_box::Layout layout;
    std::optional<int> chosen; // the stack (newest first) the game's selection names
    int reachable = 0;         // the first stacks the game's wheel reaches; the rest are dimmed
    std::string bundleName, chosenName, emptyText, fullText;
    float fullness = 0;
    bool full = false;
};

class PreviewRenderer {
public:
    // With `hoverText`, the frame follows the same pointer position as the hover text and keeps clear of its box.
    void render(ScreenView& view, MinecraftUIRenderContext& context, preview::ContainerPreview const& preview,
        std::optional<HoverTextBox> hoverText = std::nullopt);
    // The grid alone, its first cell's top-left at (x, y): a shulker box's contents in the room its hover text
    // keeps for them (L-463).
    void renderGrid(MinecraftUIRenderContext& context, preview::ContainerPreview const& preview, float x, float y);
    // The bundle box; the preview's stacks are oldest first, the box shows them newest first.
    void renderBundleBox(MinecraftUIRenderContext& context, preview::ContainerPreview const& preview, BundleBoxView const& view);
private:
    struct CellAt { ItemStack const* stack; Rect cell; bool dim = false; };
    void drawCells(MinecraftUIRenderContext& context, std::vector<CellAt> const& cells, std::optional<Rect> chosen = std::nullopt);
    void drawContents(MinecraftUIRenderContext& context, preview::ContainerPreview const& preview, PreviewLayout const& layout);
};

} // namespace lamium::inspection::render

