#include "features/inspection/ShulkerSlotItem.h"
#include "app/Capabilities.h"
#include "app/CapabilityHooks.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/inspection/SlotItem.h"
#include "features/inspection/preview/ShulkerPreviewProvider.h"
#include "features/inspection/render/ItemIcon.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/renderers/InventoryItemRenderer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/deps/nbt/StringTag.h"
#include "mc/deps/nbt/Tag.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/ItemStackBase.h"
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace lamium::inspection::slot_item {
namespace {
// One stack per kind seen, kept until the world is left: its item belongs to that world's registry. Map nodes stay
// put, so a stack handed out stays valid while more are added; past the limit a new kind shows nothing.
std::unordered_map<std::string, ItemStack> kinds;
constexpr size_t kindLimit = 1024;
// A box holds 27 stacks; a longer list is not a box's.
constexpr size_t storedLimit = 64;
struct Recorded {
    ItemStack item; // A copy: the drawing comes after the slot's own render
    Corner at;
};
std::vector<Recorded> recorded;
constexpr size_t recordedLimit = 128;
bool hookInstalled = false;

bool wanted() {
    auto& runtime = Runtime::instance();
    if (!runtime.enabled()) return false;
    auto const settings = runtime.snapshot();
    return settings->inspection.containerPreviews && settings->inspection.shulkerSlotItem;
}
// A slot's item is drawn in its renderer's control, whose cached box is where the game places it this frame.
void record(ItemStack const& box, UIControl& owner) {
    if (!box.mUserData || recorded.size() >= recordedLimit) return;
    if (!wanted() || !versionSensitiveAllowed(capabilities::Id::ShulkerSlotItem)) return;
    auto const* item = shownFor(box);
    if (!item) return;
    if (owner.mCachedPositionDirty) owner._setCachedPosition();
    glm::vec2 const at = *owner.mCachedPosition, size = *owner.mSize;
    if (!(size.x > 0 && size.y > 0)) return;
    recorded.push_back({*item, corner(at.x, at.y, size.x, size.y)});
}
}
// After the game's own drawing, so the slot stays as vanilla draws it; the game draws a box in one pass.
LL_TYPE_INSTANCE_HOOK(ShulkerSlotCorner, ll::memory::HookPriority::Normal, InventoryItemRenderer,
    &InventoryItemRenderer::$render, void, MinecraftUIRenderContext& context, IClientInstance& client, UIControl& owner,
    int pass) {
    origin(context, client, owner, pass);
    if (pass != 0) return;
    try { record(*this->mItemInstance, owner); } catch (...) {}
}
ItemStack const* shownFor(ItemStackBase const& box) {
    if (box.isNull() || !box.mItem || !box.mUserData) return nullptr;
    auto const& tags = box.mUserData->mTags;
    auto const items = tags.find("Items");
    if (items == tags.end() || !items->second.is_array()) return nullptr;
    static preview::ShulkerPreviewProvider const shulker;
    if (!shulker.supports(box)) return nullptr;
    auto const& list = items->second.get<ListTag>();
    if (list.empty() || list.size() > storedLimit) return nullptr;
    std::array<Stored, storedLimit> stored{};
    size_t count = 0;
    CompoundTag const* first = nullptr;
    for (auto const& entryPointer : list) {
        if (!entryPointer || entryPointer->getId() != Tag::Type::Compound) return nullptr;
        auto const& entry = entryPointer->as<CompoundTag>();
        Stored& one = stored[count++];
        if (auto name = entry.mTags.find("Name"); name != entry.mTags.end() && name->second.is_string())
            one.name = static_cast<std::string const&>(name->second.get<StringTag>());
        if (auto damage = entry.mTags.find("Damage"); damage != entry.mTags.end() && damage->second.is_number_integer())
            one.damage = static_cast<int>(damage->second);
        if (!first) first = &entry;
    }
    if (!first || !oneKind(std::span<Stored const>{stored.data(), count})) return nullptr;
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
        if (kinds.size() >= kindLimit) return nullptr;
        ItemStack stack;
        // fromTag resolves the name through the item registry; an unknown one gives a null stack, kept as such.
        try { stack = ItemStack::fromTag(*first); } catch (...) { stack = ItemStack{}; }
        // A decoded stack counts as just picked up; the renderer would keep playing the pickup squash on it.
        stack.mShowPickUp = false;
        stack.mWasPickedUp = false;
        found = kinds.emplace(std::move(key), std::move(stack)).first;
    }
    return found->second.isNull() ? nullptr : &found->second;
}
bool pending() { return !recorded.empty(); }
void drawPending(MinecraftUIRenderContext& context) {
    if (recorded.empty()) return;
    auto drawn = std::move(recorded);
    recorded.clear();
    std::vector<render::IconAt> icons;
    icons.reserve(drawn.size());
    for (auto const& slot : drawn) icons.push_back({&slot.item, slot.at.x, slot.at.y, slot.at.size / 16});
    render::drawItemIcons(context, icons, 17);
}
void forget() {
    recorded.clear();
    kinds.clear();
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
        Runtime::instance().self().getLogger().warn("A shulker box's item cannot be shown in the game's slots; the Inventory HUD still shows it");
}
void stop() {
    capabilities::stop(capabilities::Id::ShulkerSlotItem);
    capabilities::detachHook<ShulkerSlotCorner>(hookInstalled, {capabilities::Id::ShulkerSlotItem});
    forget();
}
}
