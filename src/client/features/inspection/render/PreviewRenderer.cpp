#include "features/inspection/render/PreviewRenderer.h"

#include "app/Runtime.h"
#include "features/inspection/preview/ContainerPreview.h"
#include "features/inspection/render/DurabilityBar.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/inspection/render/PreviewLayout.h"

#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/Font.h"
#include "mc/client/gui/GuiData.h"
#include "ui/GameFont.h"
#include "ui/Widgets.h"
#include "ui/VanillaFrame.h"
#include "mc/client/gui/FontRepository.h"
#include "mc/client/gui/TextAlignment.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/controls/MeasureResult.h"
#include "mc/client/gui/controls/UIMeasureStrategy.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/actor/ItemRenderer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/core/utility/NonOwnerPointer.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/world/item/Item.h"

#include <algorithm>
#include <optional>
#include <vector>
#include <string>

namespace lamium::inspection::render {

namespace {

// Material the UI uses for plain coloured quads (fillRectangle/drawRectangle).
HashedString const kFillMaterial{"ui_fillColor"};

// The box is the game's item tooltip (L-448, maintainer 2026-12-08): the
// preview sits on the game's tooltip, and a half copy read as neither.
constexpr auto kTooltipFill = ui::palette::vanilla::tooltipFill;
constexpr auto kTooltipLine = ui::palette::vanilla::tooltipLine;
constexpr mce::Color kFrameFill{kTooltipFill.r, kTooltipFill.g, kTooltipFill.b, 1.0f};
constexpr mce::Color kFrameLine{kTooltipLine.r, kTooltipLine.g, kTooltipLine.b, 1.0f};
constexpr auto kCell = ui::palette::vanilla::bundleCell; // as the game's bundle tooltip draws a stack's cell
constexpr mce::Color kSlotBackground{kCell.r, kCell.g, kCell.b, 1.0f};
constexpr mce::Color kCountText{1.0f, 1.0f, 1.0f, 1.0f};
constexpr mce::Color kWhite{1.0f, 1.0f, 1.0f, 1.0f};
constexpr mce::Color kDurabilityBackground{0.0f, 0.0f, 0.0f, 1.0f};

constexpr float kSlotAlpha  = 1.0f;
constexpr int   kItemZOrder = 17;

// Vanilla's stack count is a plain UI label ("font_size": "normal", shadow,
// anchored bottom-right of the 18x18 slot panel with offset [0, 1]); see
// common.stack_count_label in the vanilla ui_common.json. Mirror those values.
constexpr float kCountFontSize     = 1.0f;
constexpr float kCountOffsetY      = 1.0f;
constexpr int   kCountMeasureLimit = 1000; // no wrapping/clipping for a few digits

RectangleArea toArea(Rect const& r) { return RectangleArea{r.x0, r.x1, r.y0, r.y1}; }

} // namespace

void PreviewRenderer::render(
    ScreenView&                      view,
    MinecraftUIRenderContext&        context,
    preview::ContainerPreview const& preview,
    std::optional<HoverTextBox>      hoverText
) {
    if (preview.columns <= 0 || preview.rows <= 0) {
        // Defensive only: providers report a real frame even for empty
        // containers (Bundle: minimal 3x1, Shulker: fixed 9x3), so a 0x0 grid
        // only arises from a malformed preview and has no frame to anchor.
        return;
    }
    if (preview.slots.size() < static_cast<size_t>(preview.slotCount())) {
        return;
    }

    // The hover text is placed from its own pointer position, which can differ from the view's by a frame;
    // following it keeps the two from shaking against each other.
    glm::vec2 const pointer = hoverText ? glm::vec2{hoverText->cursorX, hoverText->cursorY} : glm::vec2(*view.mPointerLocationPrevious);
    glm::vec2 const screen  = view.mSize;
    auto layout = PreviewLayout::anchored(preview.columns, preview.rows, pointer.x, pointer.y, screen.x, screen.y);
    if (hoverText) layout = layout.clearOf(hoverText->box, 2.0f, screen.y, hoverText->attach);
    layout = layout.snapped();

    static bool sLoggedFirstRender = false;
    if (!sLoggedFirstRender) {
        sLoggedFirstRender = true;
        Runtime::instance().self().getLogger().debug(
            "First preview render: pointer=({}, {}) screen=({}, {}) frame=({}, {})-({}, {})",
            pointer.x,
            pointer.y,
            screen.x,
            screen.y,
            layout.frame.x0,
            layout.frame.y0,
            layout.frame.x1,
            layout.frame.y1
        );
    }

    // 1. The game's tooltip box and slot backgrounds. These are batched by the context, so
    //    flush them before drawing anything that must appear on top. Each
    //    slot only fills its 16x16 icon area so the 2-unit gaps between cells
    //    keep the grid visible even when the box is empty.
    for (auto const& r : ui::vanilla_frame::tooltip(layout.frame.x0, layout.frame.y0, layout.frame.width(), layout.frame.height()))
        context.fillRectangle(RectangleArea{r.x, r.x + r.w, r.y, r.y + r.h},
                              r.part == ui::vanilla_frame::Part::Border ? kFrameLine : kFrameFill, 1.0f);
    drawContents(context, preview, layout);
}

void PreviewRenderer::renderGrid(MinecraftUIRenderContext& context, preview::ContainerPreview const& preview, float x, float y) {
    if (preview.columns <= 0 || preview.rows <= 0 || preview.slots.size() < static_cast<size_t>(preview.slotCount())) return;
    // On the screen pixel the hover text's frame lands on, so the two step together (L-463, 2026-12-09).
    double const inverse = context.mClient.getGuiData()->mInvGuiScale;
    double const pixelsPerUnit = std::isfinite(inverse) && inverse > 0 ? 1 / inverse : 1;
    float const left = onPixel(x, pixelsPerUnit) - PreviewLayout::kPadding, top = onPixel(y, pixelsPerUnit) - PreviewLayout::kPadding;
    PreviewLayout const layout{preview.columns, preview.rows,
        Rect{left, top, left + PreviewLayout::frameWidth(preview.columns), top + PreviewLayout::frameHeight(preview.rows)}};
    drawContents(context, preview, layout);
}

void PreviewRenderer::drawContents(MinecraftUIRenderContext& context, preview::ContainerPreview const& preview, PreviewLayout const& layout) {
    std::vector<CellAt> cells;
    for (int slot = 0; slot < preview.slotCount(); ++slot) cells.push_back({&preview.slots[static_cast<size_t>(slot)], layout.cell(slot)});
    drawCells(context, cells);
}

void PreviewRenderer::renderBundleBox(MinecraftUIRenderContext& context, preview::ContainerPreview const& preview, BundleBoxView const& view) {
    auto const& layout = view.layout;
    int const stacks = std::min(layout.stacks, preview.filledSlotCount());
    auto frame = [&](Rect const& box) {
        for (auto const& r : ui::vanilla_frame::tooltip(box.x0, box.y0, box.width(), box.height()))
            context.fillRectangle(RectangleArea{r.x, r.x + r.w, r.y, r.y + r.h},
                                  r.part == ui::vanilla_frame::Part::Border ? kFrameLine : kFrameFill, 1.0f);
    };
    frame(layout.frame);
    if (layout.nameBox) frame(*layout.nameBox);
    context.flushImages(kWhite, 1.0f, kFillMaterial);
    Rect const name = layout.nameLine();
    ui::gameText(context, name.x0, name.y0, name.width(), view.bundleName);
    if (layout.nameBox) {
        Rect const box = *layout.nameBox;
        float const inset = bundle_box::nameBoxInset;
        // The game's white label, centered, in a box sized by the width Lamium lays it out at (sized by
        // gameTextWidth the box came out far wider than its Japanese name, 2026-12-09).
        ui::label(context, box.x0 + inset, box.y0 + inset, box.width() - 2 * inset, view.chosenName, ui::palette::text, ui::Align::Center);
    }
    std::vector<CellAt> cells;
    for (int i = 0; i < stacks; ++i)
        cells.push_back({&preview.slots[static_cast<size_t>(stacks - 1 - i)], layout.cellOf(i), i >= view.reachable});
    std::optional<Rect> chosen;
    if (view.chosen && *view.chosen < stacks) chosen = layout.cellOf(*view.chosen);
    drawCells(context, cells, chosen);
    // The bar as the game draws it (measured on its panel, 2026-12-09): a one-unit edge with notched corners and an
    // inner corner unit each, filled from the left inside it. The fill takes its color from the game's own fill
    // texture's middle (the textures are nine-slices; stretched whole they drew a stepped fill and a thick edge).
    Rect const bar = layout.bar();
    ui::ImageRect const whole{bar.x0, bar.y0, bar.width(), bar.height()};
    float const fill = view.full ? whole.w - 2 : std::round((whole.w - 2) * view.fullness);
    if (fill > 0)
        ui::imageUv(context, view.full ? "textures/ui/container_weight_bar_full" : "textures/ui/container_weight_bar_fill",
            {whole.x + 1, whole.y + 1, fill, whole.h - 2}, .5f, .5f, .5f, .5f);
    float const r = whole.x + whole.w, b = whole.y + whole.h;
    ui::fills(context, {{whole.x + 1, whole.y, whole.w - 2, 1}, {whole.x + 1, b - 1, whole.w - 2, 1}, {whole.x, whole.y + 1, 1, whole.h - 2},
        {r - 1, whole.y + 1, 1, whole.h - 2}, {whole.x + 1, whole.y + 1, 1, 1}, {r - 2, whole.y + 1, 1, 1}, {whole.x + 1, b - 2, 1, 1},
        {r - 2, b - 2, 1, 1}}, ui::palette::vanilla::bundleBarEdge);
    std::string const& onBar = view.full ? view.fullText : stacks == 0 ? view.emptyText : std::string{};
    if (!onBar.empty()) ui::label(context, whole.x, whole.y + (whole.h - 9) / 2, whole.w, onBar, ui::palette::text, ui::Align::Center);
    context.flushText(0.0f, std::nullopt);
}

void PreviewRenderer::drawCells(MinecraftUIRenderContext& context, std::vector<CellAt> const& cells, std::optional<Rect> chosen) {
    auto const iconOf = [](Rect const& cell) {
        float const inset = (PreviewLayout::kCellSize - PreviewLayout::kIconSize) / 2;
        return Rect{cell.x0 + inset, cell.y0 + inset, cell.x1 - inset, cell.y1 - inset};
    };
    for (auto const& at : cells) context.fillRectangle(toArea(iconOf(at.cell)), kSlotBackground, kSlotAlpha);
    context.flushImages(kWhite, 1.0f, kFillMaterial);
    // The game's bundle panel marks its chosen cell under the item: green inside a one-unit white edge (measured).
    if (chosen) {
        float const x = chosen->x0, y = chosen->y0, w = chosen->width(), h = chosen->height();
        ui::fills(context, {{x + 1, y + 1, w - 2, h - 2}}, ui::palette::vanilla::bundleChosen);
        ui::fills(context, {{x, y, w, 1}, {x, y + h - 1, w, 1}, {x, y + 1, 1, h - 2}, {x + w - 1, y + 1, 1, h - 2}}, ui::palette::white);
    }

    // 2. Item icons, drawn the way vanilla slots draw them, with the glint
    //    overlay.
    IClientInstance& client       = context.mClient;
    ItemRenderer*    itemRenderer = client.getItemRenderer();
    if (itemRenderer) {
        Mob* const          holder = client.getLocalPlayer();
        std::vector<IconAt> icons;
        for (auto const& at : cells) {
            ItemStack const& stack = *at.stack;
            if (stack.isNull() || !stack.mItem) continue;
            // Same frame source as a vanilla inventory slot: the item decides
            // (clock, compass, crossbow, ...); static items return 0.
            int const frame = stack.mItem->getAnimationFrameFor(holder, false, &stack, true);
            Rect const icon = iconOf(at.cell);
            icons.push_back({&stack, icon.x0, icon.y0, 1.0f, frame, 1.0f, true});
        }
        drawItemIcons(context, icons, kItemZOrder);
    }

    // 3. Durability bars, drawn after the icons and glint (as in vanilla, the
    //    overlay sits on top of the sprite) but before the stack counts, so
    //    counts stay legible. Uses the stack's own damageable/damaged/max-damage
    //    state directly: no NBT decode or ItemStack rebuild in the render loop,
    //    just a few tiny rectangles for <=64 cells.
    for (auto const& at : cells) {
        ItemStack const& stack = *at.stack;
        if (stack.isNull() || !stack.mItem) continue;
        int const maxDamage = static_cast<int>(stack.mItem->getMaxDamage());
        if (!shouldShowDurabilityBar(stack.isDamageableItem(), stack.getDamageValue(), maxDamage)) continue;
        float const         ratio      = durabilityRatio(stack.getDamageValue(), maxDamage);
        Rect const          background = durabilityBackground(iconOf(at.cell));
        Rect const          foreground = durabilityForeground(background, ratio);
        DurabilityRgb const rgb        = durabilityColor(ratio);
        context.fillRectangle(toArea(background), kDurabilityBackground, kSlotAlpha);
        // The background stays unconditional so a nearly-broken item still
        // shows the black strip; the fill rounds to zero width below 1/24
        // remaining, as in the vanilla slot.
        if (foreground.width() > 0.0f) context.fillRectangle(toArea(foreground), mce::Color{rgb.r, rgb.g, rgb.b, 1.0f}, kSlotAlpha);
    }
    context.flushImages(kWhite, 1.0f, kFillMaterial);
    // 4. Stack counts, laid out like vanilla's stack_count_label: the font a
    //    "default" UI label resolves to (locale and font overrides included),
    //    measured by the UI's own strategy, anchored bottom-right of the cell.
    auto const& fontHandle = client.getMinecraftGame_DEPRECATED().getFontRepository()->getFontFromFontType("default");
    Font&       font       = ui::fontOf(fontHandle);
    Bedrock::NotNullNonOwnerPtr<FontHandle const> const fontRef{Bedrock::NonOwnerPointer<FontHandle const>{fontHandle}};
    TextMeasureData const  textData{kCountFontSize, 0.0f, true, false, false, ::ui::TextAlignment::Right};
    CaretMeasureData const caretData{-1, false};
    auto&                  measure = context.getMeasureStrategy();
    bool                   anyText = false;
    for (auto const& at : cells) {
        ItemStack const& stack = *at.stack;
        if (stack.isNull() || stack.mCount <= 1) continue;
        std::string     text = std::to_string(static_cast<int>(stack.mCount));
        glm::vec2 const size =
            measure.measureText(fontRef, text, kCountMeasureLimit, kCountMeasureLimit, textData, caretData).mSize;
        Rect const& cell = at.cell;
        Rect const  textRect{cell.x1 - size.x, cell.y1 + kCountOffsetY - size.y, cell.x1, cell.y1 + kCountOffsetY};
        context.drawText(font, toArea(textRect), std::move(text), kCountText, 1.0f, ::ui::TextAlignment::Right, textData, caretData);
        anyText = true;
    }
    if (anyText) context.flushText(0.0f, std::nullopt);
    // 5. The cells the game's wheel does not reach (a bundle box) go dark over all of it.
    std::vector<ui::ImageRect> dim;
    for (auto const& at : cells)
        if (at.dim) dim.push_back({at.cell.x0, at.cell.y0, at.cell.width(), at.cell.height()});
    if (!dim.empty()) ui::fills(context, dim, ui::palette::shade, .55f);
}

} // namespace lamium::inspection::render

