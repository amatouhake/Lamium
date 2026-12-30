#include "features/inspection/ShulkerSlotItem.h"
#include "app/Capabilities.h"
#include "app/CapabilityHooks.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/inspection/SlotItem.h"
#include "features/inspection/preview/ShulkerPreviewProvider.h"
#include "features/inspection/render/DurabilityBar.h"
#include "features/inspection/render/ItemIcon.h"
#include "ui/Widgets.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/screens/ScreenController.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/gui/screens/controllers/ContainerScreenController.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/gui/controls/renderers/InventoryItemRenderer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/deps/nbt/StringTag.h"
#include "mc/deps/nbt/Tag.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/containers/managers/controllers/ContainerManagerController.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/ItemStackBase.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lamium::inspection::slot_item {
namespace {
// One stack per kind seen, kept until the world is left: its item belongs to that world's registry. Map nodes stay
// put, so a stack handed out stays valid while more are added; past the limit a new kind shows nothing.
std::unordered_map<std::string, ItemStack> kinds;
constexpr size_t kindLimit = 1024;
// How many of an item stack, by id and data value: asked of a decoded stack once, for a box with every slot in use.
std::unordered_map<std::string, int> stackLimits;
// A box holds 27 stacks; a longer list is not a box's.
constexpr size_t storedLimit = 64;
// A slot that draws a shulker box, by the collection and index its control belongs to: the item the renderer
// draws carries no user data (seen in game 2026-12-19), so the box's contents are read from the real stack there.
struct Recorded {
    std::string collection;
    int index = -1;
    Item const* item = nullptr; // The drawn item's kind, compared only, within the same frame
    float x = 0, y = 0, w = 0, h = 0; // Its icon
};
std::vector<Recorded> recorded;
constexpr size_t recordedLimit = 128;
bool hookInstalled = false;
// Whether an item kind is a shulker box, asked once per kind: the hook runs for every slot each frame. Kept by the
// item's address, which a new world builds anew (cleared with the kinds).
std::unordered_map<Item const*, bool> boxKinds;
bool boxKind(ItemStack const& stack) {
    if (stack.isNull() || !stack.mItem) return false;
    auto const* item = stack.mItem.get();
    if (auto found = boxKinds.find(item); found != boxKinds.end()) return found->second;
    static preview::ShulkerPreviewProvider const shulker;
    bool const box = shulker.supports(stack);
    if (boxKinds.size() < kindLimit) boxKinds.emplace(item, box);
    return box;
}
// The collection and index a slot control sits in, as Search highlight finds them (L-378): the first collection
// name the control knows of, then its index there. The renderer's control is inside the slot's, so its parents are
// asked too.
std::pair<std::string, int> slotOf(UIControl& owner) {
    UIControl* control = &owner;
    std::shared_ptr<UIControl> held;
    for (int depth = 0; control && depth < 4; ++depth) {
        std::string collection;
        control->findAllCollectionIndices([&](std::string const& name, int) {
            if (collection.empty()) collection = name;
        });
        if (!collection.empty()) {
            int const index = control->findCollectionIndex(collection);
            if (index >= 0) return {std::move(collection), index};
        }
        held = control->mParent.lock();
        control = held.get();
    }
    return {{}, -1};
}

template <class T>
bool present(T const& value) {
    if constexpr (requires { value.has_value(); }) return value.has_value(); else return true;
}
bool wanted() {
    auto& runtime = Runtime::instance();
    if (!runtime.enabled()) return false;
    auto const settings = runtime.snapshot();
    return settings->inspection.containerPreviews
        && (settings->inspection.shulkerSlotItem || settings->inspection.shulkerFullness);
}
// A slot's item is drawn in its renderer's control, whose cached box is where the game places it this frame.
// Asked by the hook before it reads the renderer's item: on an unverified game nothing of it is read.
bool recording() {
    return recorded.size() < recordedLimit && wanted() && versionSensitiveAllowed(capabilities::Id::ShulkerSlotItem);
}
void record(ItemStack const& drawn, UIControl& owner) {
    if (!boxKind(drawn)) return;
    if (owner.mCachedPositionDirty) owner._setCachedPosition();
    // A drawn control is laid out, but stripping an empty optional is UB no catch can stop.
    if (!present(owner.mCachedPosition) || !present(owner.mSize)) return;
    glm::vec2 const at = *owner.mCachedPosition, size = *owner.mSize;
    if (!(size.x > 0 && size.y > 0)) return;
    auto [collection, index] = slotOf(owner);
    if (index < 0) return;
    recorded.push_back({std::move(collection), index, drawn.mItem.get(), at.x, at.y, size.x, size.y});
}
// The real stack in a recorded slot: the screen's container manager knows its collections (the inventory, the
// hotbar, a container's); without one (the HUD's hotbar) only the hotbar is read, from the player's inventory.
ItemStack const* realStack(ScreenView& screen, MinecraftUIRenderContext& context, Recorded const& slot) {
    if (screen.mController && screen.mController->_isContainerScreen()) {
        auto manager = static_cast<ContainerScreenController&>(*screen.mController).mContainerManagerController;
        if (!manager || manager->mContainersClosed || slot.index >= manager->getContainerSize(slot.collection)) return nullptr;
        return &manager->getItemStack(slot.collection, slot.index);
    }
    if (slot.collection.find("hotbar") == std::string::npos || slot.index > 8) return nullptr;
    auto* player = context.mClient.getLocalPlayer();
    if (!player) return nullptr;
    return &player->getInventory().getItem(slot.index);
}
int stackLimit(Stored const& one, CompoundTag const& entry) {
    std::string key{one.name};
    key += '#';
    key += std::to_string(one.damage);
    if (auto found = stackLimits.find(key); found != stackLimits.end()) return found->second;
    if (stackLimits.size() >= kindLimit) return 0;
    int most = 0;
    try {
        auto const stack = ItemStack::fromTag(entry);
        if (!stack.isNull()) most = static_cast<int>(stack.getMaxStackSize());
    } catch (...) { most = 0; }
    return stackLimits.emplace(std::move(key), most).first->second;
}
}
// After the game's own drawing, so the slot stays as vanilla draws it; the game draws a box in one pass.
LL_TYPE_INSTANCE_HOOK(ShulkerSlotCorner, ll::memory::HookPriority::Normal, InventoryItemRenderer,
    &InventoryItemRenderer::$render, void, MinecraftUIRenderContext& context, IClientInstance& client, UIControl& owner,
    int pass) {
    origin(context, client, owner, pass);
    if (pass != 0) return;
    try { if (recording()) record(*this->mItemInstance, owner); } catch (...) {}
}
Contents contentsOf(ItemStackBase const& box) {
    if (box.isNull() || !box.mItem || !box.mUserData) return {};
    auto const& tags = box.mUserData->mTags;
    auto const items = tags.find("Items");
    if (items == tags.end() || !items->second.is_array()) return {};
    static preview::ShulkerPreviewProvider const shulker;
    if (!shulker.supports(box)) return {};
    auto const& list = items->second.get<ListTag>();
    if (list.empty() || list.size() > storedLimit) return {};
    std::array<Stored, storedLimit> stored{};
    size_t count = 0;
    std::array<CompoundTag const*, storedLimit> tagsOf{};
    CompoundTag const* first = nullptr;
    for (auto const& entryPointer : list) {
        if (!entryPointer || entryPointer->getId() != Tag::Type::Compound) return {};
        auto const& entry = entryPointer->as<CompoundTag>();
        tagsOf[count] = &entry;
        Stored& one = stored[count++];
        if (auto name = entry.mTags.find("Name"); name != entry.mTags.end() && name->second.is_string())
            one.name = static_cast<std::string const&>(name->second.get<StringTag>());
        if (auto damage = entry.mTags.find("Damage"); damage != entry.mTags.end() && damage->second.is_number_integer())
            one.damage = static_cast<int>(damage->second);
        if (auto amount = entry.mTags.find("Count"); amount != entry.mTags.end() && amount->second.is_number_integer())
            one.count = static_cast<int>(amount->second);
        if (!first) first = &entry;
    }
    std::span<Stored const> const entries{stored.data(), count};
    int const used = usedSlots(entries);
    bool full = false;
    if (used >= boxSlots && Runtime::instance().snapshot()->inspection.shulkerFullness) {
        for (size_t i = 0; i < count; ++i) stored[i].most = stackLimit(stored[i], *tagsOf[i]);
        full = boxFull(entries);
    }
    if (!first || !oneKind(entries)) return {nullptr, used, full};
    // The decoded stack draws with its own data too (a dyed tunic's color, a banner's patterns), so the kept stack is
    // keyed by that as well; which box shows is still decided by id and data value alone.
    std::string key{stored[0].name};
    key += '#';
    key += std::to_string(stored[0].damage);
    if (auto data = first->mTags.find("tag"); data != first->mTags.end() && data->second.hold(Tag::Type::Compound)) {
        key += '#';
        key += std::to_string(data->second.get().hash());
    }
    auto found = kinds.find(key);
    if (found == kinds.end()) {
        if (kinds.size() >= kindLimit) return {nullptr, used, full};
        ItemStack stack;
        // fromTag resolves the name through the item registry; an unknown one gives a null stack, kept as such.
        try { stack = ItemStack::fromTag(*first); } catch (...) { stack = ItemStack{}; }
        // A decoded stack counts as just picked up; the renderer would keep playing the pickup squash on it.
        stack.mShowPickUp = false;
        stack.mWasPickedUp = false;
        found = kinds.emplace(std::move(key), std::move(stack)).first;
    }
    return {found->second.isNull() ? nullptr : &found->second, used, full};
}
double pixelsPerUnit(MinecraftUIRenderContext& context) {
    double const inverse = context.mClient.getGuiData()->mInvGuiScale;
    return std::isfinite(inverse) && inverse > 0 ? 1 / inverse : 1;
}
void drawCorners(MinecraftUIRenderContext& context, std::span<CornerItem const> corners) {
    if (corners.empty()) return;
    std::vector<render::IconAt> icons;
    icons.reserve(corners.size());
    // One stack per kind is kept, but a stack drawn several times in a frame loses its glint, and the others' with it
    // (docs/ENCHANT-ORDER.md Known): a glinting one is copied for each box.
    std::vector<ItemStack> copies;
    copies.reserve(corners.size());
    for (auto const& [item, at] : corners) {
        auto const* drawn = item;
        if (item->mItem && item->mItem->isGlint(*item)) {
            auto& copy = copies.emplace_back(*item);
            copy.mShowPickUp = false;
            copy.mWasPickedUp = false;
            drawn = &copy;
        }
        icons.push_back({drawn, at.x, at.y, at.size / 16, 0, 1.f, true});
    }
    render::drawItemIcons(context, icons, 17);
}
void drawFullness(MinecraftUIRenderContext& context, float x, float y, float size, Contents const& inside) {
    int const units = fullnessUnits(inside.used, inside.full);
    if (!units) return;
    float const unit = size / 16;
    auto const back = render::durabilityBackground({0, 0, 16, 16});
    ui::fill(context, x + back.x0 * unit, y + back.y0 * unit, back.width() * unit, back.height() * unit, ui::palette::shade);
    auto const color = render::durabilityColor(fullnessRatio(inside.used, inside.full));
    ui::fill(context, x + back.x0 * unit, y + back.y0 * unit, static_cast<float>(units) * unit,
             render::kDurabilityBarForegroundHeight * unit, ui::Rgb{color.r, color.g, color.b});
}
bool pending() { return !recorded.empty(); }
void drawPending(ScreenView& screen, MinecraftUIRenderContext& context) {
    if (recorded.empty()) return;
    auto slots = std::move(recorded);
    recorded.clear();
    if (!versionSensitiveAllowed(capabilities::Id::ShulkerSlotItem)) return;
    auto const settings = Runtime::instance().snapshot();
    bool const item = settings->inspection.shulkerSlotItem, bar = settings->inspection.shulkerFullness;
    double const pixels = pixelsPerUnit(context);
    std::vector<CornerItem> corners;
    std::vector<std::pair<Recorded const*, Contents>> bars;
    corners.reserve(slots.size());
    bars.reserve(slots.size());
    for (auto const& slot : slots) {
        Contents inside;
        try {
            auto const* real = realStack(screen, context, slot);
            // The stack read must be the kind of box drawn there: a slot found under the wrong collection or index, or
            // changed since, shows nothing rather than another box's item.
            if (real && !real->isNull() && real->mItem.get() == slot.item) inside = contentsOf(*real);
        } catch (...) {}
        if (item && inside.only) corners.push_back({inside.only, bar ? overBar(slot.x, slot.y, slot.w, slot.h, pixels) : corner(slot.x, slot.y, slot.w, slot.h)});
        if (bar && inside.used) bars.push_back({&slot, inside});
    }
    drawCorners(context, corners);
    for (auto const& [slot, inside] : bars) drawFullness(context, slot->x, slot->y, std::min(slot->w, slot->h), inside);
}
void forget() {
    recorded.clear();
    kinds.clear();
    stackLimits.clear();
    boxKinds.clear();
}
void start() {
    capabilities::begin(capabilities::Id::ShulkerSlotItem);
    try {
        capabilities::attachHook<ShulkerSlotCorner>(hookInstalled, {capabilities::Id::ShulkerSlotItem});
    } catch (...) {
        hookInstalled = false;
    }
    capabilities::hooks(capabilities::Id::ShulkerSlotItem, hookInstalled);
    if (!hookInstalled)
        Runtime::instance().self().getLogger().warn("A shulker box's item and how full it is cannot be shown in the game's slots; the Inventory HUD still shows them");
}
void stop() {
    capabilities::stop(capabilities::Id::ShulkerSlotItem);
    capabilities::detachHook<ShulkerSlotCorner>(hookInstalled, {capabilities::Id::ShulkerSlotItem});
    forget();
}
}
