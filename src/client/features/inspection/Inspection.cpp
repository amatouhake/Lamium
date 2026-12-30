#include "features/inspection/Inspection.h"
#include <utility>
#include "features/inspection/hover/HoverTracker.h"
#include "features/inspection/preview/HoveredPreviewCache.h"
#include "features/inspection/render/PreviewRenderer.h"
#include "features/information/SaturationHud.h"
#include "features/inspection/TooltipGlyphs.h"
#include "features/inspection/ItemDetails.h"
#include "features/inspection/LockedTrades.h"
#include "features/inspection/ShulkerSlotItem.h"
#include "ui/Widgets.h"
#include "ui/VanillaFrame.h"
#include <format>
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/deps/nbt/StringTag.h"
#include "mc/deps/nbt/ByteArrayTag.h"
#include "mc/deps/nbt/IntArrayTag.h"
#include "mc/world/item/ItemTag.h"
#include "mc/locale/I18n.h"
#include "mc/world/effect/MobEffect.h"
#include "mc/world/attribute/Attribute.h"
#include "mc/world/attribute/AttributeModifier.h"
#include <optional>
#include <atomic>
#include "mc/world/item/components/FuelItemComponent.h"
#include "mc/world/item/components/UseModifiersItemComponent.h"
#include <cmath>
#include <variant>
#include "mc/world/level/block/actor/FurnaceBlockActor.h"
#include "mc/client/gui/Font.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/ScreenSizeData.h"
#include "mc/client/gui/components/NinePatchLayer.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/gui/controls/renderers/HoverTextRenderer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/world/item/components/IFoodItemComponent.h"
#include <string_view>
#include <vector>
#include "app/Capabilities.h"
#include "app/CapabilityHooks.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/inventory/EnchantPlan.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/gui/screens/ScreenController.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/gui/VisibilityFlag.h"
#include "mc/client/gui/screens/controllers/ActiveBundleData.h"
#include "mc/client/gui/screens/controllers/BundleHelper.h"
#include "mc/client/gui/screens/controllers/BundleTooltipLayoutData.h"
#include "mc/client/gui/screens/controllers/ContainerScreenController.h"
#include "mc/world/item/components/storage_item_utility/StorageItemUtility.h"
#include "mc/safety/RedactableString.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStackBase.h"
#include "mc/world/item/ShulkerBoxBlockItem.h"
#include "ui/Localization.h"
#include <algorithm>
#include <array>

namespace lamium::inspection {
namespace {
preview::HoveredPreviewCache cache;
render::PreviewRenderer renderer;
ll::event::ListenerPtr enterListener, renderListener, exitListener;
bool tooltipHookInstalled = false, durabilityHookInstalled = false, foodHooksInstalled = false;
// Food values by the hover text that carries their glyph line. The game
// builds hover text for more items than the one shown, so the painter looks
// the drawn text up instead of trusting the latest one.
struct TooltipFood { std::string text; std::vector<information::saturation::FoodIcon> icons; };
std::vector<TooltipFood> tooltipFood;
constexpr size_t tooltipFoodKept = 32;
void rememberFood(std::string text, std::vector<information::saturation::FoodIcon> icons) {
    std::erase_if(tooltipFood, [&](TooltipFood const& entry) { return entry.text == text; });
    if (tooltipFood.size() >= tooltipFoodKept) tooltipFood.erase(tooltipFood.begin());
    tooltipFood.push_back({std::move(text), std::move(icons)});
}
// A leaf whose text grows with what it holds: its bytes or elements, else 0.
size_t leafSize(Tag const& tag) {
    switch (tag.getId()) {
    case Tag::String: return static_cast<StringTag const&>(tag).size();
    case Tag::ByteArray: return static_cast<ByteArrayTag const&>(tag).size();
    case Tag::IntArray: return static_cast<IntArrayTag const&>(tag).size();
    default: return 0;
    }
}
// "Show NBT" (L-319): the nodes of a tag, counted no further than `limit`. A long leaf counts as all of them,
// so the tag holding it is never taken for a small one.
size_t nodesUpTo(Tag const& tag, size_t limit) {
    if (leafSize(tag) > details::dataBudget) return limit;
    size_t n = 1;
    if (tag.getId() == Tag::Compound) {
        for (auto const& [key, child] : static_cast<CompoundTag const&>(tag).mTags) {
            if (n >= limit) break;
            n += nodesUpTo(child.get(), limit - n);
        }
    } else if (tag.getId() == Tag::List) {
        for (auto const& child : static_cast<ListTag const&>(tag)) {
            if (n >= limit) break;
            if (child) n += nodesUpTo(*child, limit - n);
        }
    }
    return n;
}
// A tag's SNBT, written no further than about `budget` bytes. A small tag is the game's own text; a large
// compound or list is walked here, and a long string or array is cut before it is written, so the rest is
// never serialised for a line that shows 60 characters.
void boundedSnbt(Tag const& tag, std::string& out, size_t budget) {
    if (out.size() >= budget) return;
    bool const compound = tag.getId() == Tag::Compound, list = tag.getId() == Tag::List;
    if (!compound && !list && leafSize(tag) > details::dataBudget) {
        if (tag.getId() == Tag::String) out += details::snbtText(static_cast<StringTag const&>(tag), budget - out.size());
        else out += tag.getId() == Tag::ByteArray ? "[B;\xE2\x80\xA6]" : "[I;\xE2\x80\xA6]";
        return;
    }
    if ((!compound && !list) || nodesUpTo(tag, details::smallTagNodes) < details::smallTagNodes) {
        out += tag.toSnbt(SnbtFormat::Minimize);
        return;
    }
    bool first = true;
    out += compound ? '{' : '[';
    if (compound) {
        for (auto const& [key, child] : static_cast<CompoundTag const&>(tag).mTags) {
            if (out.size() >= budget) return;
            if (!std::exchange(first, false)) out += ',';
            out += details::snbtKey(key) + ':';
            boundedSnbt(child.get(), out, budget);
        }
    } else {
        for (auto const& child : static_cast<ListTag const&>(tag)) {
            if (out.size() >= budget) return;
            if (!child) continue;
            if (!std::exchange(first, false)) out += ',';
            boundedSnbt(*child, out, budget);
        }
    }
    out += compound ? '}' : ']';
}
std::vector<information::saturation::FoodIcon> const* foodFor(std::string_view text) {
    for (auto it = tooltipFood.rbegin(); it != tooltipFood.rend(); ++it)
        if (it->text == text) return &it->icons;
    return nullptr;
}
// The effect a shown line starts with: the game's effects by their translated names, the longest that fits. Whether
// it is harmful, and what it does to attributes at its first level in the game's words. Asked again only when the
// line changes.
struct EffectInfo {
    std::optional<bool> harmful;
    std::vector<std::string> modifiers;
};
EffectInfo const& effectInfo(std::string const& shown) {
    static std::string last;
    static EffectInfo answer;
    if (shown == last) return answer;
    last = shown;
    answer = {};
    auto language = getI18n().getCurrentLanguage();
    size_t best = 0;
    for (uint id = 1; id <= 38; ++id) {
        auto const name = MobEffect::getNameById(id);
        auto const* effect = name.empty() ? nullptr : MobEffect::getByName(name);
        if (!effect) continue;
        std::string const& key = effect->mDescriptionId;
        auto const label = getI18n().get(key, language);
        if (label.size() <= best || label == key || !shown.starts_with(label)) continue;
        best = label.size();
        answer.harmful = static_cast<bool>(effect->mIsHarmful);
        answer.modifiers.clear();
        for (auto const& [attribute, modifier] : *effect->mAttributeModifiers) {
            if (!attribute || !modifier) continue;
            auto const attributeKey = "attribute.name." + attribute->mName->getString();
            auto const attributeName = getI18n().get(attributeKey, language);
            float const value = effect->getAttributeModifierValue(0, *modifier);
            if (attributeName != attributeKey && std::isfinite(value) && value != 0)
                answer.modifiers.push_back(details::modifierLine(value, static_cast<int>(modifier->mOperation), attributeName));
        }
    }
    return answer;
}
// The placeholder glyph's width as the tooltip's font measures it, for the grid's room (4 until a tooltip is drawn).
std::atomic<float> glyphUnits{static_cast<float>(tooltip::placeholderWidth)};
bool holdsItems(ItemStackBase const& stack) {
    auto const* data = stack.mUserData.get();
    if (!data) return false;
    auto const items = data->mTags.find("Items");
    return items != data->mTags.end() && items->second.is_array() && items->second.get<ListTag>().size() > 0;
}
// Whether the hover text being built gets Lamium's lines (L-516). Servers build whole screens from items' hover text,
// so only a text built for a tip gets them; the game's own stays as it is.
thread_local bool composing = false;
std::string composed(ItemStackBase const& stack, Level& level, bool category) {
    struct Restore { bool was; ~Restore() { composing = was; } } restore{std::exchange(composing, true)};
    return stack.getFormattedHovertext(level, category).mUnredactedString;
}
// A shulker box's contents as room in its tooltip (L-463): the game's own text without its list of what the box
// holds, then rows of placeholders the painter draws the grid over. Read from the tags alone: the game builds hover
// text for more items than the one shown.
LL_TYPE_INSTANCE_HOOK(ShulkerContentsText, ll::memory::HookPriority::Normal, ShulkerBoxBlockItem,
    &ShulkerBoxBlockItem::$appendFormattedHovertext, void, ItemStackBase const& stack,
    Level& level, Bedrock::Safety::RedactableString& hovertext, bool const showCategory) {
    auto& runtime = Runtime::instance();
    auto const preferences = runtime.snapshot()->inspection;
    int glyphs = 0;
    try {
        if (composing && runtime.enabled() && preferences.containerPreviews && preferences.shulkerPreviews
            && (preferences.emptyPreviews || holdsItems(stack)))
            glyphs = tooltip::gridGlyphs(glyphUnits.load());
    } catch (...) {
        glyphs = 0;
    }
    if (glyphs <= 0) return origin(stack, level, hovertext, showCategory);
    Item::$appendFormattedHovertext(stack, level, hovertext, showCategory);
    hovertext += tooltip::gridLines(glyphs);
}
// Lamium's lines at the end of the game's own tooltip (L-92): remaining
// durability in its gray, then a line of food glyphs that the painter below
// covers with hunger-bar icons. Unpainted glyphs still read as food.
LL_TYPE_INSTANCE_HOOK(DurabilityHovertext, ll::memory::HookPriority::Normal, ItemStackBase,
    &ItemStackBase::getFormattedHovertext, Bedrock::Safety::RedactableString, Level& level, bool showCategory) {
    auto text = origin(level, showCategory);
    try {
        auto& runtime = Runtime::instance();
        if (!composing || !runtime.enabled() || isNull() || !mItem) return text;
        auto const snapshot = runtime.snapshot();
        auto const& settings = snapshot->inspection;
        if (!settings.itemTooltip) return text;
        if (settings.durability && isDamageableItem()) {
            int maximum = mItem->getMaxDamage();
            if (maximum > 0) {
                int remaining = maximum - std::clamp<int>(getDamageValue(), 0, maximum);
                text += "\n\u00a77" + ui::translated("durabilityValue", remaining, maximum);
            }
        }
        // The anvil's surcharge on this item (L-319). Read the way the enchantment order reads it, and under the
        // same capability: what the number means was checked against the anvil screen for that feature.
        if (settings.workPenalty && versionSensitiveAllowed(capabilities::Id::WorkPenalty))
            if (auto const penalty = inventory::enchantPlan::workPenalty(getBaseRepairCost()))
                text += "\n\u00a77" + (penalty->uses ? ui::translated("workPenaltyValue", penalty->levels, *penalty->uses)
                                                      : ui::translated("workPenaltyOnly", penalty->levels));
        // The game tells a suspicious stew's effect only in Creative (L-319): the same lines elsewhere, where the
        // game puts them, above the food.
        // The lines below read item data whose layout a rebuild cannot check (L-338): the game's own tooltip, the
        // durability numbers and the food values stay on a game this was not checked on.
        bool const reads = versionSensitiveAllowed(capabilities::Id::ItemDetails);
        if (reads && settings.itemDetailsStew && mItem->mFullName->getString() == "minecraft:suspicious_stew") {
            auto const effect = details::plain(mItem->buildEffectDescriptionName(*this, true));
            if (!effect.empty() && !details::toldBelowName(text.mUnredactedString, effect)) {
                auto const& info = effectInfo(effect);
                auto const tint = std::string("\n\u00a7") + details::effectTint(info.harmful);
                text += tint + effect;
                for (auto const& line : info.modifiers) text += tint + line;
            }
        }
        // The glyph line goes above Lamium's detail lines; it is remembered with the whole text further down.
        std::vector<information::saturation::FoodIcon> icons;
        if (settings.foodValues)
            if (auto* food = mItem->getFood()) {
                icons = information::saturation::foodIcons(food->getNutrition(), food->getSaturationModifier());
                if (!icons.empty()) text += tooltip::glyphLine(tooltip::placeholders(static_cast<int>(icons.size())));
            }
        // The rest the game knows and does not print (L-319).
        if (reads && (settings.itemDetails || settings.itemDetailsId || settings.itemDetailsTags || settings.itemDetailsNbt)) {
            details::Item item;
            if (settings.itemDetailsId) {
                item.id = getTypeName();
                item.aux = getAuxValue();
            }
            if (settings.itemDetailsTags)
                for (auto const& tag : *mItem->mTags) item.tags.push_back(tag.getString());
            // A compound or list is its whole text, cut to a line by the pure side; past the lines shown only counted.
            if (settings.itemDetailsNbt && mUserData)
                for (auto const& [key, tag] : mUserData->mTags) {
                    std::string shown;
                    if (item.data.size() < details::dataLines) boundedSnbt(tag.get(), shown, details::dataBudget);
                    item.data.push_back({key, std::move(shown)});
                }
            if (settings.itemDetails) {
                item.enchantability = mItem->getEnchantValue();
                item.maxStack = getMaxStackSize();
                item.cooldownTicks = mItem->getCooldownDuration();
                // Seconds in the item's components. Coal's burn time is only there: the furnace's own answer for it is 0.
                auto seconds = [&](char const* id, auto read) -> float {
                    auto* component = mItem->getComponent(HashedString{id});
                    float const value = component ? read(component) : 0;
                    return std::isfinite(value) && value > 0 && value < 100000 ? value * details::ticksPerSecond : 0;
                };
                item.burnTicks = FurnaceBlockActor::getItemBurnDuration(*mItem, details::smeltTicks);
                if (!(item.burnTicks > 0))
                    item.burnTicks = seconds("minecraft:fuel", [](ItemComponent* c) { return static_cast<FuelItemComponent*>(c)->mFuelDuration; });
                // Eating and drinking times are the item's own; newer items keep theirs in a component.
                item.useTicks = static_cast<float>(mItem->mMaxUseDuration);
                if (!(item.useTicks > 0))
                    item.useTicks = seconds("minecraft:use_modifiers", [](ItemComponent* c) { return static_cast<UseModifiersItemComponent*>(c)->mUseDuration; });
            }
            for (auto const& line : details::lines(item))
                text += (line.dim ? "\n\u00a78" : "\n\u00a77") + (line.key.empty() ? line.value : ui::translated(line.key, line.value));
        }
        if (!icons.empty()) rememberFood(text.mUnredactedString, std::move(icons));
    } catch (...) {
    }
    return text;
}
// The tooltip text reaches the font in one call with its top-left corner;
// keep the call that carries the glyph line while the tooltip renders.
struct GlyphDraw { Font* font; float x, y; tooltip::GlyphRun run; std::vector<information::saturation::FoodIcon> icons; };
bool tooltipRendering = false;
void (*beforeTooltip)(MinecraftUIRenderContext&) = nullptr;
// While a feature paints after the screen over where the game's tooltip may reach (the recipe list), the
// tooltip's drawing is held back and replayed after it, so the tooltip stays on top. Held calls belong to the
// screen being drawn; they are replayed or dropped in its after-render, never kept to the next one.
bool (*deferTooltip)() = nullptr;
struct HeldTooltip { HoverTextRenderer* renderer; MinecraftUIRenderContext* context; IClientInstance* client; UIControl* owner; int pass; };
std::vector<HeldTooltip> heldTooltips;
bool replayingTooltip = false, heldTooltipsDropped = false;
// The hover text's box in this frame's UI pass, for the container preview to stay clear of. Tagged with the UI
// frame it was drawn in; the preview, drawn after the UI pass, ignores one from an earlier frame.
struct TooltipBox { render::HoverTextBox box; unsigned frame; };
std::optional<TooltipBox> tooltipBox;
std::optional<std::pair<float, float>> tooltipTextAt;
unsigned uiFrame = 0;
std::optional<GlyphDraw> glyphDraw;
// The text call that carries a shulker box's grid room (L-463), and where the grid goes in this frame's UI pass.
// The grid is drawn by the after-render listener, where item icons are known to draw, at that place.
struct GridDraw { Font* font; float x, y; tooltip::GlyphRun block; int lines; size_t bytes; };
std::optional<GridDraw> gridDraw;
// The first text with a glyph that is no grid block, and how many text calls the tooltip made, for the log (L-463).
std::string strayGlyphText;
int tooltipTextCalls = 0;
struct TooltipGrid { float x, y; unsigned frame; };
std::optional<TooltipGrid> tooltipGrid;
// Spaced like the hunger bar and counting from the right, within the room the placeholders reserve.
void drawIconsAt(MinecraftUIRenderContext& context, std::vector<information::saturation::FoodIcon> const& icons, float x, float top) {
    std::vector<ui::ImageRect> rects;
    int const count = static_cast<int>(icons.size());
    for (int i = 0; i < count; ++i) rects.push_back({x + (count - 1 - i) * 8.f, top, 9, 9});
    information::drawFoodIcons(context, icons, rects);
}
LL_TYPE_INSTANCE_HOOK(TooltipFontDraw, ll::memory::HookPriority::Normal, Font, &Font::$drawCached, void,
    ScreenContext& screenContext, std::string_view str, float x, float y, mce::Color const& color,
    bool ignoreColorFormatting, bool darken, bool drawColorSymbol, mce::MaterialPtr const* optionalMat,
    int caretPosition, bool shadow, float linePadding, mce::Color const& resetColorOverride,
    mce::Color const& shaderDarkColor, float outlineWidth, float yCaretOffset,
    OffscreenCaptureDescription const& offscreenCaptureDescription, bool autoGenNormalsAndTangents) {
    if (tooltipRendering && !tooltipTextAt) tooltipTextAt = std::pair{x, y};
    if (tooltipRendering) ++tooltipTextCalls;
    if (tooltipRendering && !gridDraw) {
        if (auto block = tooltip::findGridBlock(str))
            gridDraw = GridDraw{this, x, y, *block, static_cast<int>(std::count(str.begin(), str.end(), '\n')) + 1, str.size()};
        else if (strayGlyphText.empty() && str.find(tooltip::glyph) != std::string_view::npos)
            strayGlyphText = str;
    }
    if (tooltipRendering && !glyphDraw && !gridDraw)
        if (auto run = tooltip::findGlyphRun(str)) {
            auto const* icons = foodFor(str);
            if (icons && tooltip::placeholders(static_cast<int>(icons->size())) == run->count) glyphDraw = GlyphDraw{this, x, y, *run, *icons};
            else {
                // The drawn text should be the hover text verbatim; say once if not.
                static bool told = false;
                if (!told) {
                    told = true;
                    Runtime::instance().self().getLogger().info(
                        "Food tooltip: drawn text ({} bytes) matches none of {} remembered hover texts", str.size(),
                        tooltipFood.size());
                }
            }
        }
    origin(screenContext, str, x, y, color, ignoreColorFormatting, darken, drawColorSymbol, optionalMat, caretPosition,
           shadow, linePadding, resetColorOverride, shaderDarkColor, outlineWidth, yCaretOffset,
           offscreenCaptureDescription, autoGenNormalsAndTangents);
}
// The screen being drawn, for the trade item under the pointer; set only between its before- and after-render events.
ScreenView* drawnView = nullptr;
// The text last shown with Lamium's lines. The game's text and the hovered slot change a frame apart, so for a moment
// a text without its item keeps the lines it had.
struct ShownText { std::string game, full; std::chrono::steady_clock::time_point at; };
ShownText shownText;
// The shown text with Lamium's lines (L-516): from the hovered slot's item, or a trade row's, whose own text it has
// to be. The game may close it with more codes than the item's text has.
std::optional<std::string> textWithLines(std::string const& content, Level& level) {
    auto const shown = details::plain(content);
    auto from = [&](ItemStackBase const& stack) -> std::optional<std::string> {
        if (stack.isNull()) return std::nullopt;
        for (bool category : {false, true})
            if (details::plain(stack.getFormattedHovertext(level, category).mUnredactedString) == shown) return composed(stack, level, category);
        return std::nullopt;
    };
    auto const now = std::chrono::steady_clock::now();
    std::optional<std::string> full;
    if (auto const* stack = hover::HoverTracker::getInstance().currentItem()) full = from(*stack);
    if (!full && drawnView)
        if (auto const stack = lockedTrades::openItemUnder(*drawnView)) full = from(*stack);
    if (full) shownText = {content, *full, now};
    else if (shownText.game == content && now - shownText.at < std::chrono::milliseconds(250)) full = shownText.full;
    return full;
}
// The renderer holds the full text and its box only while it draws; what the game made comes back right after.
class DrawnText {
    HoverTextRenderer& mRenderer;
    std::optional<std::pair<std::string, std::string>> mText;
    glm::vec2 mBox{}, mAt{};
    NinePatchLayer* mFrame = nullptr;
    float mFrameW = 0, mFrameH = 0;
    std::array<std::array<float, 4>, 9> mQuads{};

public:
    explicit DrawnText(HoverTextRenderer& renderer) : mRenderer(renderer) {}
    DrawnText(DrawnText const&) = delete;
    DrawnText& operator=(DrawnText const&) = delete;
    ~DrawnText() {
        if (!mText) return;
        mRenderer.mContent->swap(mText->first);
        mRenderer.mFormattedContent->swap(mText->second);
        *mRenderer.mBoxDimensions = mBox;
        *mRenderer.mOffset = mAt;
        if (!mFrame) return;
        mFrame->w = mFrameW, mFrame->h = mFrameH;
        for (size_t i = 0; i < mQuads.size(); ++i) {
            auto& quad = *mFrame->quads[i];
            quad.x0 = mQuads[i][0], quad.x1 = mQuads[i][1], quad.y0 = mQuads[i][2], quad.y1 = mQuads[i][3];
        }
    }
    void apply(MinecraftUIRenderContext& context, IClientInstance& client) {
        if (!versionSensitiveAllowed(capabilities::Id::TooltipLines)) return;
        std::string const content = *mRenderer.mContent;
        auto* player = client.getLocalPlayer();
        glm::vec2 const box = *mRenderer.mBoxDimensions, offset = *mRenderer.mOffset, cursor = *mRenderer.mCursorPosition;
        auto* frame = mRenderer.mLayer.get();
        if (content.empty() || !player || !frame || !(box.x > 0 && box.y > 0)) return;
        // Text without its frame would run out of it: a frame laid out some other way keeps the game's tooltip.
        float const frameW = frame->w, frameH = frame->h;
        if (std::abs(frameW - box.x) > 1 || std::abs(frameH - box.y) > 1) return;
        auto shown = textWithLines(content, player->getLevel());
        if (!shown || details::plain(*shown) == details::plain(content)) return;
        auto& full = *shown;
        // The lines the game's text has not: the box already holds its own.
        float added = 0;
        std::string const own = '\n' + content + '\n';
        for (size_t start = 0; start <= full.size();) {
            auto const stop = std::min(full.find('\n', start), full.size());
            auto const line = full.substr(start, stop - start);
            if (own.find('\n' + line + '\n') == std::string::npos) added = std::max(added, ui::engineTextWidth(context, line));
            start = stop + 1;
        }
        auto const breaks = [](std::string const& text) { return static_cast<int>(std::ranges::count(text, '\n')); };
        Vec2 const screen = *client.getGuiData()->mScreenSizeData->clientUIScreenSize;
        auto const room = tooltip::resized(cursor.x + offset.x, cursor.y + offset.y, box.x, box.y, added,
            breaks(full) - breaks(content), screen.x, screen.y);
        mBox = box, mAt = offset;
        mText.emplace(full, std::move(full));
        mRenderer.mContent->swap(mText->first);
        mRenderer.mFormattedContent->swap(mText->second);
        *mRenderer.mBoxDimensions = glm::vec2{room.w, room.h};
        *mRenderer.mOffset = glm::vec2{offset.x + room.dx, offset.y + room.dy};
        // The frame's nine parts, laid out for the game's box: the edges past its middle move with the size.
        mFrameW = frameW, mFrameH = frameH;
        float const growW = room.w - box.x, growH = room.h - box.y;
        for (size_t i = 0; i < mQuads.size(); ++i) {
            auto& quad = *frame->quads[i];
            mQuads[i] = {quad.x0, quad.x1, quad.y0, quad.y1};
            if (quad.x0 > frameW / 2) quad.x0 += growW;
            if (quad.x1 > frameW / 2) quad.x1 += growW;
            if (quad.y0 > frameH / 2) quad.y0 += growH;
            if (quad.y1 > frameH / 2) quad.y1 += growH;
        }
        frame->w = frameW + growW, frame->h = frameH + growH;
        mFrame = frame;
    }
};
LL_TYPE_INSTANCE_HOOK(TooltipPainter, ll::memory::HookPriority::Normal, HoverTextRenderer, &HoverTextRenderer::$render,
    void, MinecraftUIRenderContext& context, IClientInstance& client, UIControl& owner, int pass) {
    // Held back too while a shulker box's slot item waits to be drawn after the screen (L-494): the tooltip stays
    // over it.
    if (!replayingTooltip && (deferTooltip || slot_item::pending())) {
        bool defer = slot_item::pending();
        if (!defer) try { defer = deferTooltip(); } catch (...) {}
        if (defer && heldTooltips.size() < 8) { heldTooltips.push_back({this, &context, &client, &owner, pass}); return; }
    }
    if (beforeTooltip && !replayingTooltip) try { beforeTooltip(context); } catch (...) {}
    DrawnText drawn{*this};
    try { drawn.apply(context, client); } catch (...) {}
    glyphDraw.reset();
    gridDraw.reset();
    strayGlyphText.clear();
    tooltipTextCalls = 0;
    tooltipTextAt.reset();
    tooltipRendering = true;
    origin(context, client, owner, pass);
    tooltipRendering = false;
    try {
        glm::vec2 const at = *mCursorPosition + *mOffset, size = *mBoxDimensions;
        // Glyphs drawn with no block among them: the lines as the renderer holds them and as drawn, once per distinct
        // text (how the codes after the grid's last row were found, L-463).
        if (!gridDraw && !strayGlyphText.empty()) {
            static size_t toldBytes = 0;
            static int told = 0;
            if (strayGlyphText.size() != toldBytes && told < 6) {
                toldBytes = strayGlyphText.size(), ++told;
                auto& logger = Runtime::instance().self().getLogger();
                logger.info("Shulker grid: no block in the drawn text (replayed {}, {} text calls, box {}x{}, max width {})",
                    replayingTooltip, tooltipTextCalls, size.x, size.y, static_cast<int>(mMaxWidth));
                logger.info("Shulker grid: drawn {} bytes: {}", strayGlyphText.size(), tooltip::describeLines(strayGlyphText));
                logger.info("Shulker grid: content {} bytes: {}", mContent->size(), tooltip::describeLines(*mContent));
                logger.info("Shulker grid: formatted {} bytes: {}", mFormattedContent->size(), tooltip::describeLines(*mFormattedContent));
            }
        }
        // Only a box with text: over a bundle the game draws an empty 9x18 one on some frames only, and following
        // it made the preview jump between two places.
        if (size.x > 0 && size.y > 0 && tooltipTextAt)
            tooltipBox = TooltipBox{{{at.x, at.y, at.x + size.x, at.y + size.y}, mCursorPosition->x, mCursorPosition->y}, uiFrame};
        if (gridDraw) {
            float const width = gridDraw->font->getLineLength(tooltip::glyph, 1, false);
            if (tooltip::gridGlyphs(width) > 0) glyphUnits = width;
            // The grid's place counts the text's line breaks; a line the game wrapped would move it, so a box taller
            // than those lines gets no grid (and says so) rather than a grid over the text.
            float const expected = ui::vanilla_frame::tooltipHeight(gridDraw->lines);
            bool const fits = std::abs(size.y - expected) <= 6;
            static size_t toldBytes = 0;
            static int told = 0;
            if (gridDraw->bytes != toldBytes && told < 12) {
                toldBytes = gridDraw->bytes, ++told;
                Runtime::instance().self().getLogger().info(
                    "Shulker grid: {} lines, box {}x{} at ({}, {}) (lines give {}), text at ({}, {}), grid room at line {} of {} glyphs {} "
                    "units wide, max width {}, unit {} pixels{}",
                    gridDraw->lines, size.x, size.y, at.x, at.y, expected, gridDraw->x, gridDraw->y, gridDraw->block.line,
                    gridDraw->block.count, width, static_cast<int>(mMaxWidth), 1 / client.getGuiData()->mInvGuiScale, fits ? "" : ": not drawn");
            }
            if (fits) {
                float const room = static_cast<float>(gridDraw->block.count) * glyphUnits.load();
                tooltipGrid = TooltipGrid{gridDraw->x + (room - tooltip::gridWidth) / 2,
                    gridDraw->y + gridDraw->block.line * tooltip::lineHeight + (tooltip::gridRows * tooltip::lineHeight - tooltip::gridHeight) / 2,
                    uiFrame};
            }
        }
    } catch (...) {
    }
    try {
        if (!glyphDraw) return;
        // Text is batched and drawn after the tooltip renders; draw it now so
        // the icons land on top of the glyphs.
        context.flushText(0, std::nullopt);
        static bool measured = false;
        if (!measured) {
            measured = true;
            Runtime::instance().self().getLogger().info("Food tooltip: placeholder glyph is {} units wide",
                glyphDraw->font->getLineLength(tooltip::glyph, 1, false));
        }
        drawIconsAt(context, glyphDraw->icons, glyphDraw->x, glyphDraw->y + glyphDraw->run.line * tooltip::lineHeight);
    } catch (...) {
    }
}
// The game's bundle tooltip is a UI panel ("bundle_cursor_tooltip", gameplay UI) placed by the cursor, not hover
// text; its box is the union of its shown parts (the purple background reaches past the panel). Logged 2026-11-14:
// it sits at the pointer + (10, 10), 90 units wide.
void unite(UIControl const& control, render::Rect& box, bool& any, int depth) {
    if (depth > 6 || (static_cast<int>(control.mVisible) & 1) == 0 || control.mCachedPositionDirty) return;
    glm::vec2 const at = *control.mCachedPosition, size = *control.mSize;
    if (size.x > 0 && size.y > 0) {
        render::Rect const r{at.x, at.y, at.x + size.x, at.y + size.y};
        box = any ? render::Rect{std::min(box.x0, r.x0), std::min(box.y0, r.y0), std::max(box.x1, r.x1), std::max(box.y1, r.y1)} : r;
        any = true;
    }
    for (auto const& child : *control.mChildren)
        if (child) unite(*child, box, any, depth + 1);
}
std::optional<render::Rect> bundleTooltipBox(ScreenView const& view) {
    VisualTree* tree = view.mVisualTree.get();
    if (!tree) return std::nullopt;
    auto control = tree->getControlByName("bundle_cursor_tooltip", true);
    if (!control) return std::nullopt;
    render::Rect box{};
    bool any = false;
    unite(*control, box, any, 0);
    if (!any) return std::nullopt;
    return box;
}
// L-448: the game's bundle panel is invisible for the screen's draw and restored right after, as FreeCamera hides the
// hotbar (L-191); one box of Lamium's takes its place. Hiding and drawing are one decision, made in the hook and
// tagged with the UI frame: the listener draws only a box decided in its own frame, and nothing hides without one.
// Laid out in the listener, where the text can be measured.
struct BundleBoxFrame { render::BundleBoxView view; unsigned frame; };
std::optional<BundleBoxFrame> bundleBox;
bool bundlePanelHookInstalled = false;
// TypedStorage of a trivial type is the type itself; of others a wrapper.
template <class T>
decltype(auto) stored(T const& v) {
    if constexpr (requires { v.get(); }) return v.get(); else return (v);
}
std::string gameString(char const* key) { return getI18n().get(key, getI18n().getCurrentLanguage()); }
std::optional<render::BundleBoxView> bundleBoxFor(ScreenView& view, UIControl const& panel) {
    if ((static_cast<int>(panel.mVisible) & 1) == 0) return std::nullopt;
    auto& runtime = Runtime::instance();
    auto const settings = runtime.snapshot();
    auto const& preferences = settings->inspection;
    if (!runtime.enabled() || !preferences.containerPreviews || !preferences.bundlePreviews
        || !versionSensitiveAllowed(capabilities::Id::BundlePanel))
        return std::nullopt;
    auto& screen = static_cast<ContainerScreenController&>(*view.mController);
    auto const* contents = cache.resolve(screen);
    auto const* bundle = hover::HoverTracker::getInstance().resolveItem(screen);
    if (!contents || !bundle || contents->family != preview::ContainerPreview::Family::Bundle) return std::nullopt;
    int const stacks = contents->filledSlotCount();
    if (stacks == 0 && !preferences.emptyPreviews) return std::nullopt;
    auto const& active = stored(stored(screen.mBundleHelper).mActiveBundleData);
    render::BundleBoxView box;
    box.bundleName = bundle->getHoverName();
    box.reachable = std::min(stacks, 10);
    std::optional<int> const selected = stored(active.mSelectedCollectionIndex);
    std::string grid = "none";
    if (auto const& layout = stored(active.mCachedBundleTooltipLayoutData)) {
        int const rows = stored(layout->numRows), columns = stored(layout->numCols), shown = stored(layout->numShownItemStacks),
                  hidden = stored(layout->numHiddenItemStacks);
        box.reachable = std::min(stacks, shown);
        if (selected) box.chosen = render::bundle_box::chosenStack(*selected, rows, columns, shown, hidden);
        grid = std::format("{}x{} shown {} hidden {}", rows, columns, shown, hidden);
    }
    int weight = 0;
    for (int i = 0; i < stacks; ++i) weight += StorageItemUtility::getItemWeightInStorageItem(contents->slots[static_cast<size_t>(i)], std::nullopt);
    box.fullness = render::bundle_box::fullness(weight);
    box.full = weight >= 64;
    if (box.chosen && *box.chosen < stacks) box.chosenName = details::plain(contents->slots[static_cast<size_t>(stacks - 1 - *box.chosen)].getHoverName());
    else box.chosen.reset();
    if (stacks == 0) box.emptyText = gameString("item.bundle.empty");
    if (box.full) box.fullText = gameString("item.bundle.full");
    // What Lamium worked out in place of the game's panel, once per change, to compare with the game's panel (the
    // Bundle previews row off shows it).
    static std::string told;
    static int lines = 0;
    if (lines < 40) {
        std::string line = std::format("{} stacks, game grid {}, selected {}, stack {}, reach {}, weight {}, name '{}', chosen '{}'",
            stacks, grid, selected ? std::to_string(*selected) : "none", box.chosen ? std::to_string(*box.chosen) : "none",
            box.reachable, weight, box.bundleName, box.chosenName);
        if (line != told) {
            told = std::move(line), ++lines;
            runtime.self().getLogger().info("Bundle box: {}", told);
        }
    }
    return box;
}
LL_TYPE_INSTANCE_HOOK(BundlePanelHide, ll::memory::HookPriority::Normal, ScreenView, &ScreenView::render, void,
    UIRenderContext& context) {
    std::shared_ptr<UIControl> panel;
    auto was = ::ui::VisibilityFlag::None;
    try {
        if (mController && mController->_isContainerScreen() && mVisualTree)
            if (auto control = mVisualTree->getControlByName("bundle_cursor_tooltip", true))
                if (auto box = bundleBoxFor(*this, *control)) {
                    bundleBox = BundleBoxFrame{std::move(*box), uiFrame};
                    panel = std::move(control);
                    was = static_cast<::ui::VisibilityFlag>(panel->mVisible);
                    panel->mVisible = ::ui::VisibilityFlag::None;
                }
    } catch (...) {
        panel.reset();
        bundleBox.reset();
    }
    struct Restore {
        std::shared_ptr<UIControl>& panel;
        ::ui::VisibilityFlag was;
        ~Restore() { if (panel) panel->mVisible = was; }
    } restore{panel, was};
    origin(context);
}
}
std::string hoverText(ItemStackBase const& stack, Level& level) { return composed(stack, level, false); }
void setBeforeTooltip(void (*painter)(MinecraftUIRenderContext&)) { beforeTooltip = painter; }
void setDeferTooltip(bool (*wants)()) { deferTooltip = wants; }
void dropDeferredTooltip() { heldTooltipsDropped = true; }
namespace {
std::vector<information::saturation::FoodIcon> foodLineIcons(ItemStackBase const& stack, int blanks) {
    auto const settings = Runtime::instance().snapshot();
    if (!settings->inspection.itemTooltip || !settings->inspection.foodValues || !stack.mItem) return {};
    auto* food = stack.mItem->getFood();
    if (!food) return {};
    auto icons = information::saturation::foodIcons(food->getNutrition(), food->getSaturationModifier());
    if (tooltip::placeholders(static_cast<int>(icons.size())) != blanks) icons.clear();
    return icons;
}
}
bool foodLineFits(ItemStackBase const& stack, int blanks) {
    try { return !foodLineIcons(stack, blanks).empty(); } catch (...) { return false; }
}
void drawFoodLine(MinecraftUIRenderContext& context, ItemStackBase const& stack, int blanks, float x, float y) {
    try {
        if (auto const icons = foodLineIcons(stack, blanks); !icons.empty()) drawIconsAt(context, icons, x, y);
    } catch (...) {
    }
}
namespace {
// The held tooltip drawn now, through the hooked call so the food icons and the box still come with it.
// False when the pointer's slot lies under a Lamium window this frame: neither its tooltip nor its preview shows.
bool replayHeldTooltips(MinecraftUIRenderContext& context) {
    auto held = std::move(heldTooltips);
    heldTooltips.clear();
    if (std::exchange(heldTooltipsDropped, false)) return false;
    if (held.empty()) return true;
    static bool told = false;
    if (!told) {
        told = true;
        Runtime::instance().self().getLogger().info("Tooltip replayed after the screen: {} call(s), pass {}, same context: {}", held.size(),
            held.front().pass, held.front().context == &context);
    }
    context.flushText(0, std::nullopt);
    replayingTooltip = true;
    for (auto const& call : held) try { call.renderer->$render(context, *call.client, *call.owner, call.pass); } catch (...) {}
    replayingTooltip = false;
    context.flushText(0, std::nullopt);
    return true;
}
}
bool start() {
    try {
        tooltipHookInstalled = ShulkerContentsText::hook(true) == 0;
        if (!tooltipHookInstalled) throw std::runtime_error("Could not install Shulker contents text hook");
        durabilityHookInstalled = DurabilityHovertext::hook(true) == 0;
        if (!durabilityHookInstalled) throw std::runtime_error("Could not install durability tooltip hook");
        foodHooksInstalled = TooltipFontDraw::hook(true) == 0;
        foodHooksInstalled = TooltipPainter::hook(true) == 0 && foodHooksInstalled;
        if (!foodHooksInstalled) throw std::runtime_error("Could not install food tooltip hooks");
        capabilities::begin(capabilities::Id::TooltipLines);
        capabilities::hooks(capabilities::Id::TooltipLines, foodHooksInstalled);
        hover::HoverTracker::getInstance().install();
        capabilities::begin(capabilities::Id::BundlePanel);
        capabilities::attachHook<BundlePanelHide>(bundlePanelHookInstalled, {capabilities::Id::BundlePanel});
        capabilities::hooks(capabilities::Id::BundlePanel, bundlePanelHookInstalled);
        if (!bundlePanelHookInstalled)
            Runtime::instance().self().getLogger().warn("The game's bundle panel cannot be hidden; it shows instead of the bundle box");
        auto& bus = ll::event::EventBus::getInstance();
        enterListener = bus.emplaceListener<ll::event::BeforeUIRenderEvent>([](auto& event) { drawnView = &event.screenView(); });
        // Last of the after-render listeners: a held tooltip goes over what the others painted, and the
        // container preview, which keeps clear of the tooltip's box, after that.
        renderListener = bus.emplaceListener<ll::event::AfterUIRenderEvent>([](auto& event) {
            unsigned const frame = uiFrame;
            drawnView = &event.screenView();
            struct Leave { ~Leave() { drawnView = nullptr; } } leave;
            try { slot_item::drawPending(event.screenView(), event.uiRenderContext()); } catch (...) {}
            bool const pointerFree = replayHeldTooltips(event.uiRenderContext());
            ++uiFrame;
            if (!pointerFree) return;
            auto const settings = Runtime::instance().snapshot();
            auto* controller = event.screenView().mController.get();
            if (!controller || !controller->_isContainerScreen()) return;
            // A shulker box's grid goes where its hover text kept room, whenever that text is the one shown: the game
            // keeps a slot's text for the whole hover, also past a setting changed meanwhile.
            bool const grid = tooltipGrid && tooltipGrid->frame == frame;
            bool const boxed = bundleBox && bundleBox->frame == frame;
            if (!settings->inspection.containerPreviews && !grid && !boxed) { cache.clear(); return; }
            auto const* contents = cache.resolve(*controller);
            bool const shulker = contents && contents->family == preview::ContainerPreview::Family::Shulker;
            if (grid) {
                if (shulker) renderer.renderGrid(event.uiRenderContext(), *contents, tooltipGrid->x, tooltipGrid->y);
                else {
                    static bool told = false;
                    if (!told) told = true, Runtime::instance().self().getLogger().info("Shulker grid: the hovered slot holds no shulker box");
                }
            }
            if (!contents || shulker) return;
            if (boxed) {
                auto& box = bundleBox->view;
                auto& context = event.uiRenderContext();
                std::optional<float> nameWidth;
                if (box.chosen && !box.chosenName.empty()) nameWidth = std::min(200.f, ui::labelWidth(context, box.chosenName, 1));
                glm::vec2 const pointer = event.screenView().mPointerLocationPrevious, screen = event.screenView().mSize;
                box.layout = render::bundle_box::place(contents->filledSlotCount(), nameWidth, pointer.x, pointer.y, screen.x, screen.y);
                renderer.renderBundleBox(context, *contents, box);
                return;
            }
            if (!settings->inspection.containerPreviews) return;
            auto const& preferences = settings->inspection;
            if (!preferences.bundlePreviews) return;
            if (contents->filledSlotCount() == 0 && contents->skippedSlotCount == 0 && !preferences.emptyPreviews) return;
            // The game's panel shown, not hidden for a box: it stays alone (L-448). Only a bundle the game shows no
            // panel for keeps the separate preview, never placed from the panel.
            if (bundleTooltipBox(event.screenView())) return;
            std::optional<render::HoverTextBox> hoverText;
            if (tooltipBox && tooltipBox->frame == frame) hoverText = tooltipBox->box;
            renderer.render(event.screenView(), event.uiRenderContext(), *contents, hoverText);
        }, ll::event::EventPriority::Lowest);
        exitListener = bus.emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { cache.clear(); slot_item::forget(); });
        slot_item::start();
        return true;
    } catch (std::exception const& error) {
        Runtime::instance().self().getLogger().error("Item inspection initialization failed: {}", error.what());
        stop();
        return false;
    }
}
void stop() {
    auto& bus = ll::event::EventBus::getInstance();
    for (auto* listener : {&enterListener, &renderListener, &exitListener}) {
        if (*listener) { bus.removeListener(*listener); listener->reset(); }
    }
    slot_item::stop();
    capabilities::stop(capabilities::Id::BundlePanel);
    capabilities::detachHook<BundlePanelHide>(bundlePanelHookInstalled, {capabilities::Id::BundlePanel});
    bundleBox.reset();
    cache.clear();
    heldTooltips.clear();
    drawnView = nullptr;
    shownText = {};
    capabilities::stop(capabilities::Id::TooltipLines);
    hover::HoverTracker::getInstance().uninstall();
    if (foodHooksInstalled) {
        bool removed = TooltipFontDraw::unhook(true);
        removed = TooltipPainter::unhook(true) && removed;
        if (removed) foodHooksInstalled = false;
        else Runtime::instance().self().getLogger().error("Could not remove food tooltip hooks");
    }
    if (durabilityHookInstalled) {
        if (DurabilityHovertext::unhook(true)) durabilityHookInstalled = false;
        else Runtime::instance().self().getLogger().error("Could not remove durability tooltip hook");
    }
    if (tooltipHookInstalled) {
        if (ShulkerContentsText::unhook(true)) tooltipHookInstalled = false;
        else Runtime::instance().self().getLogger().error("Could not remove Shulker contents text hook");
    }
}
}
