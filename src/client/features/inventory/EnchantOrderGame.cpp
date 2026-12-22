#include "features/inventory/EnchantOrderGame.h"
#include "app/Capabilities.h"
#include "app/CapabilityHooks.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/inspection/render/DurabilityBar.h"
#include "features/inspection/render/HeldItem.h"
#include "features/inspection/render/ItemIcon.h"
#include "input/KeptPresses.h"
#include "features/inventory/EnchantChooser.h"
#include "features/inventory/EnchantLayout.h"
#include "features/inventory/EnchantSteps.h"
#include "ui/ScrollDrag.h"
#include "ui/Localization.h"
#include "ui/NumberInput.h"
#include "ui/Widgets.h"
#include "ui/WindowFade.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/Font.h"
#include "mc/client/gui/FontRepository.h"
#include "mc/client/gui/TextAlignment.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/deps/shared_types/legacy/actor/ArmorSlot.h"
#include "ui/GameFont.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/controls/renderers/HoverTextRenderer.h"
#include "mc/client/gui/screens/ScreenController.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/gui/screens/controllers/ContainerScreenController.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/locale/I18n.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/attribute/AttributeInstance.h"
#include "mc/world/attribute/AttributeInstanceConstRef.h"
#include "mc/world/containers/managers/controllers/AnvilContainerManagerController.h"
#include "mc/world/containers/managers/controllers/ContainerManagerController.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/enchanting/Enchant.h"
#include "mc/world/item/enchanting/EnchantResult.h"
#include "mc/world/item/enchanting/EnchantUtils.h"
#include "mc/world/item/enchanting/EnchantmentInstance.h"
#include "mc/world/item/enchanting/ItemEnchants.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <mutex>
#include <cmath>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string_view>

namespace lamium::inventory::enchantOrder::game {
namespace {
using enchantPlan::Goal;
using enchantPlan::Plan;
// One item per enchant slot: what goes on an item follows the slot, not the
// material. An id the game does not have, or a slot seen before, is skipped.
// A kind is named by the game's own creative group where it has one
// ("Swords"), else by the item ("Bow"), so the words are the game's in
// every language.
struct KindItem { std::string_view id, group; };
constexpr std::array<KindItem, 27> kindItems{{
    {"minecraft:diamond_sword", "itemGroup.name.sword"}, {"minecraft:diamond_pickaxe", "itemGroup.name.pickaxe"},
    {"minecraft:diamond_axe", "itemGroup.name.axe"}, {"minecraft:diamond_shovel", "itemGroup.name.shovel"},
    {"minecraft:diamond_hoe", "itemGroup.name.hoe"}, {"minecraft:bow", ""}, {"minecraft:crossbow", ""}, {"minecraft:trident", ""},
    {"minecraft:mace", ""}, {"minecraft:diamond_spear", "itemGroup.name.spear"}, {"minecraft:iron_spear", "itemGroup.name.spear"},
    {"minecraft:diamond_helmet", "itemGroup.name.helmet"}, {"minecraft:diamond_chestplate", "itemGroup.name.chestplate"},
    {"minecraft:diamond_leggings", "itemGroup.name.leggings"}, {"minecraft:diamond_boots", "itemGroup.name.boots"},
    {"minecraft:fishing_rod", ""}, {"minecraft:elytra", ""}, {"minecraft:shield", ""}, {"minecraft:shears", ""},
    {"minecraft:flint_and_steel", ""}, {"minecraft:brush", ""}, {"minecraft:carrot_on_a_stick", ""},
    {"minecraft:warped_fungus_on_a_stick", ""}, {"minecraft:compass", ""}, {"minecraft:carved_pumpkin", ""},
    {"minecraft:skeleton_skull", "itemGroup.name.skull"}, {"minecraft:enchanted_book", "itemGroup.name.enchantedBook"}}};
constexpr std::string_view bookItem = "minecraft:enchanted_book";

struct EnchantInfo { int type = 0, maxLevel = 1, frequency = 0, reach = 0; };
// Books alone (several enchanted books merged into one) have no enchant
// slot of their own; the kind uses this one.
constexpr int bookSlot = -1;
struct Kind {
    int slot = 0;
    std::string name;
    std::vector<Offer> offers; // in the game's order, curses last
    ItemStack icon;
};
struct Held {
    bool present = false, stateKnown = false;
    int kind = -1, work = 0;
    std::string name;
    std::vector<Enchantment> base;
    ItemStack icon;
};
// Read at open, dropped at close: the stacks point at the world's items.
std::vector<EnchantInfo> enchants;
std::vector<Kind> kinds;
Conflicts conflicts;
// The items offered as cells: the main hand's, and the anvil's left slot's while the anvil's panel is open.
Held held, slotItem;
ItemStack book;
bool opened = false, anvilOpened = false;
// The session's choices; values only, kept after the screen closes.
int chosenSlot = 0;
bool creativeNow = false;
// The item the plan is made from when it is not a fresh one of the kind: a record of what it was when the plan
// began (when its cell was chosen, or when the plan was made again from what it had taken on).
struct PlanItem {
    bool use = false;
    int slot = 0, work = 0;
    std::string id, name;
    std::vector<Enchantment> base;
} planItem;
ItemStack planIcon; // rebuilt at open
// Where the plan's item is now and in which stage of the plan (L-443): looked for every frame among the stacks
// at hand. `live` is that stack as read; without one the record stands in.
struct Found {
    Where place = Where::Away;
    Stage stage = Stage::Away;
    unsigned mask = 0;
    Held live;
} planAt;
bool overAnvil = false;   // the planner view lies over the anvil screen, whose slots it cannot read
bool inAnvilLast = false; // at the last anvil frame the plan's item lay in one of the anvil's slots
unsigned planSerial = 0;  // counts the plans made, so stacks read against an older one are read again
std::string notice;
Goal goal = Goal::FewestLevels;
std::vector<Enchantment> wanted;
std::map<int, std::vector<Enchantment>> lastBySlot;
View shown;
// The plan the anvil list follows.
struct Active {
    bool valid = false;
    int slot = 0;
    Goal goal = Goal::FewestLevels;
    std::string itemId, itemName;
    bool fromItem = false; // input 0 is an item as it was: only that very item is it, not another of its kind
    bool heldBook = false; // input 0 is an enchanted book the player held
    int itemWork = 0;      // input 0's anvil uses when the plan was made
    bool otherKnown = false, sameForBoth = false; // the other goal's outcome, for the goal's help
    int otherTotal = 0, otherWork = 0;
    std::vector<Enchantment> base, wanted;
    Plan plan;
    std::vector<StepLine> lines;
} active;
ItemStack anvilItemIcon, anvilBookIcon, anvilItemGlint;
bool anvilIconsMade = false;
// One stack per drawn icon: a stack drawn several times in a frame lost its glint, and the others' with it
// (seen 2026-11-12 with two or more steps; the container previews draw a stack per slot).
constexpr size_t iconPool = 48;
std::vector<ItemStack> anvilItems, anvilBooks, screenItems, anvilGlints;
ItemStack const* pooled(std::vector<ItemStack>& pool, ItemStack const& source, int number) {
    if (source.isNull() || number < 0 || static_cast<size_t>(number) >= iconPool) return source.isNull() ? nullptr : &source;
    // Reserved once: pointers into the pool are held for the frame and must not move as it grows.
    pool.reserve(iconPool);
    while (pool.size() <= static_cast<size_t>(number)) {
        pool.emplace_back(source);
        pool.back().mShowPickUp = false;
        pool.back().mWasPickedUp = false;
    }
    return &pool[static_cast<size_t>(number)];
}
std::chrono::steady_clock::time_point anvilSeen{};
// The anvil's chooser opened on an unfinished plan: whether its item is at hand is known once the anvil's left
// slot has been read, on the next frame.
bool checkAtHand = false;
ll::event::ListenerPtr renderListener, exitListener, enterListener;

bool curse(int type) {
    return type == static_cast<int>(Enchant::Type::CurseOfBinding) || type == static_cast<int>(Enchant::Type::CurseOfVanishing);
}
// Formatting codes are not for Lamium's labels.
std::string plain(std::string text) {
    for (size_t at = 0; (at = text.find("\xC2\xA7", at)) != std::string::npos;) text.erase(at, std::min<size_t>(3, text.size() - at));
    return text;
}
std::string nameOf(int type, int level) {
    try { return plain(EnchantUtils::getEnchantNameAndLevel(static_cast<Enchant::Type>(type), level)); } catch (...) { return {}; }
}
// The name without a level: the game only offers both together, so it is
// what the texts for level 1 and level 5 ("I" and "V") share.
std::string nameOnly(int type) {
    std::string const one = nameOf(type, 1), five = nameOf(type, 5);
    size_t same = 0;
    while (same < one.size() && same < five.size() && one[same] == five[same]) ++same;
    // Never end inside a multi-byte character.
    while (same > 0 && same < one.size() && (static_cast<unsigned char>(one[same]) & 0xC0) == 0x80) --same;
    std::string name = one.substr(0, same);
    while (!name.empty() && name.back() == ' ') name.pop_back();
    return name.empty() ? one : name;
}
std::string gameText(std::string_view key) {
    if (key.empty()) return {};
    try {
        std::string const id(key);
        std::string text = getI18n().get(id, getI18n().getCurrentLanguage());
        return text == id ? std::string{} : plain(std::move(text));
    } catch (...) { return {}; }
}
ItemStack stackOf(std::string_view id) {
    ItemStack stack;
    try { stack.reinit(id, 1, 0); } catch (...) { stack = ItemStack(); }
    stack.mShowPickUp = false;
    stack.mWasPickedUp = false;
    return stack;
}
// The item with one of the plan's enchantments on it, for its glint at the steps where it has one.
ItemStack enchantedCopy(ItemStack const& source, std::vector<Enchantment> const& from) {
    ItemStack out{source};
    if (out.isNull() || from.empty()) return out;
    EnchantmentInstance one;
    one.mEnchantType = static_cast<Enchant::Type>(from.front().type);
    one.mLevel = from.front().level;
    try { EnchantUtils::applyEnchant(out, one, true); } catch (...) { out = ItemStack{source}; }
    return out;
}
std::vector<Enchantment> enchantsOn(ItemStack const& stack) {
    std::vector<Enchantment> out;
    try {
        for (auto const& e : stack.constructItemEnchantsFromUserData().getAllEnchants())
            out.push_back({static_cast<int>(static_cast<Enchant::Type>(e.mEnchantType)), static_cast<int>(e.mLevel)});
    } catch (...) { out.clear(); }
    return out;
}
bool goesOn(ItemStack const& stack, EnchantInfo const& info) {
    EnchantmentInstance wantedOne;
    wantedOne.mEnchantType = static_cast<Enchant::Type>(info.type);
    wantedOne.mLevel = info.maxLevel;
    return static_cast<EnchantResultType>(EnchantUtils::canEnchant(stack, wantedOne, false).result) != EnchantResultType::Fail;
}
bool readCatalog() {
    enchants.clear(); kinds.clear(); conflicts.pairs.clear();
    auto const& registry = Enchant::mEnchants();
    for (auto const& enchant : registry) {
        if (!enchant || static_cast<bool>(enchant->mIsDisabled)) continue;
        auto const slots = static_cast<unsigned>(static_cast<int>(enchant->mPrimarySlots)) | static_cast<unsigned>(static_cast<int>(enchant->mSecondarySlots));
        enchants.push_back({static_cast<int>(static_cast<Enchant::Type>(enchant->mEnchantType)), std::max(1, enchant->getMaxLevel()),
            static_cast<int>(static_cast<Enchant::Frequency>(enchant->mFrequency)), std::popcount(slots)});
    }
    for (auto const& a : registry) {
        if (!a) continue;
        for (auto const& b : registry) {
            if (!b || a.get() == b.get()) continue;
            int const x = static_cast<int>(static_cast<Enchant::Type>(a->mEnchantType)),
                      y = static_cast<int>(static_cast<Enchant::Type>(b->mEnchantType));
            if (!a->isCompatibleWith(static_cast<Enchant::Type>(y)) && !conflicts.between(x, y)) conflicts.pairs.emplace_back(x, y);
        }
    }
    for (auto const& item : kindItems) {
        ItemStack stack = stackOf(item.id);
        if (stack.isNull() || !stack.mItem) continue;
        bool const isBook = item.id == bookItem;
        int const slot = isBook ? bookSlot : stack.mItem->getEnchantSlot();
        if (slot == 0 || std::ranges::any_of(kinds, [&](Kind const& k) { return k.slot == slot; })) continue;
        Kind kind{slot, {}, {}, std::move(stack)};
        std::vector<Offer> found;
        for (auto const& info : enchants)
            if (goesOn(kind.icon, info)) found.push_back({info.type, info.maxLevel, info.frequency, curse(info.type), info.reach});
        // A book takes every enchantment; if the game's check says otherwise for the book item, offer them all.
        if (isBook && found.empty())
            for (auto const& info : enchants) found.push_back({info.type, info.maxLevel, info.frequency, curse(info.type), info.reach});
        if (found.empty()) continue;
        kind.offers = grouped(found, conflicts);
        kind.name = gameText(item.group);
        if (kind.name.empty()) try { kind.name = plain(kind.icon.getName()); } catch (...) {}
        kinds.push_back(std::move(kind));
    }
    return !enchants.empty() && !kinds.empty();
}
void readItem(Held& held, ItemStack const& stack) {
    held = {};
    if (stack.isNull() || !stack.mItem) return;
    // An enchanted book has no enchant slot of its own; it belongs to the book kind.
    // Only the enchanted book. A plain book has the same "everything" slot value and an anvil does enchant it
    // from an enchanted book (read in game 2026-11-12), but it is not offered: once through the anvil the list
    // could not tell it from the fresh books. Open in BACKLOG L-170.
    bool const isBook = stack.getTypeName() == bookItem;
    int const slot = isBook ? bookSlot : stack.mItem->getEnchantSlot();
    auto found = std::ranges::find_if(kinds, [&](Kind const& k) { return k.slot == slot; });
    if (slot == 0 || (slot == bookSlot && !isBook) || found == kinds.end()) return;
    held.present = true;
    held.kind = static_cast<int>(found - kinds.begin());
    held.base = enchantsOn(stack);
    try { held.name = plain(stack.getName()); } catch (...) {}
    try {
        if (auto uses = enchantPlan::priorUses(stack.getBaseRepairCost())) { held.work = *uses; held.stateKnown = true; }
    } catch (...) {}
    held.icon = ItemStack(stack);
    held.icon.mShowPickUp = false;
    held.icon.mWasPickedUp = false;
}
int chosenKind() {
    auto found = std::ranges::find_if(kinds, [&](Kind const& k) { return k.slot == chosenSlot; });
    return found == kinds.end() ? -1 : static_cast<int>(found - kinds.begin());
}
bool usingItem(int kind) { return planItem.use && kind >= 0 && kinds[static_cast<size_t>(kind)].slot == planItem.slot; }
std::optional<unsigned> sideOf(ItemStack const& stack);
// A stack as a part of the plan. Without steps (nothing wanted yet, an order the anvil refuses) the plan's
// item is known by its record alone.
std::optional<unsigned> partOf(ItemStack const& stack) {
    if (active.valid) return sideOf(stack);
    if (!planItem.use || stack.isNull() || !stack.mItem || stack.getTypeName() != planItem.id) return std::nullopt;
    return sameSet(enchantsOn(stack), planItem.base) ? std::optional{1u} : std::nullopt;
}
Stage stageFor(unsigned mask) { return active.valid ? stageOf(active.plan, mask) : mask == 1u ? Stage::Untouched : Stage::Away; }
// The item becomes the plan's, as it is now.
void take(Held const& item, Where place) {
    Held copy = item; // `item` may be planAt.live
    planItem = {true, kinds[static_cast<size_t>(copy.kind)].slot, copy.work, {}, copy.name, copy.base};
    try { planItem.id = copy.icon.getTypeName(); } catch (...) {}
    planIcon = ItemStack(copy.icon);
    planAt = {place, Stage::Untouched, 1u, std::move(copy)};
}
void remember() { if (chosenSlot && !wanted.empty()) lastBySlot[chosenSlot] = wanted; }
// An offered item takes the plan over; what was wanted stays for another item of the same kind.
void adopt(Held const& item, Where place) {
    int const slot = kinds[static_cast<size_t>(item.kind)].slot;
    if (slot != chosenSlot) { remember(); wanted.clear(); chosenSlot = slot; }
    take(item, place);
}
// What the main hand or the anvil's left slot holds, for the plan.
Holds holds(Held const& cell) {
    if (!cell.present || !cell.stateKnown) return Holds::Nothing;
    try {
        if (auto const mask = partOf(cell.icon)) {
            if (!(*mask & 1u) || planItem.use) return Holds::Part;
            // A kind's plan: its own item midway stays its part; a fresh, finished or otherwise joined one can be bound.
            return stageFor(*mask) == Stage::Progressed ? Holds::Part : Holds::SameKind;
        }
    } catch (...) { return Holds::Nothing; }
    // Books joined into one have no item: an enchanted book that is none of theirs is another item.
    return chosenSlot != bookSlot && kinds[static_cast<size_t>(cell.kind)].slot == chosenSlot ? Holds::SameKind : Holds::Other;
}
bool finishedAtAnvil = false;
Standing standing() {
    Standing s;
    s.plan = wanted.empty() && !active.valid ? PlanOf::None : planItem.use ? PlanOf::Item : PlanOf::Kind;
    s.heldBook = planItem.use && planItem.slot == bookSlot;
    s.finished = finishedAtAnvil;
    s.item = planAt.stage;
    s.hand = holds(held);
    s.slot = holds(slotItem);
    return s;
}
// The plan starts anew from what its item carries now; what it has taken on leaves the wanted rows when the
// plan is made. False when that item cannot be read.
bool canRebase() {
    return opened && planAt.live.present && planAt.live.stateKnown && kinds[static_cast<size_t>(planAt.live.kind)].slot == chosenSlot;
}
bool rebase() {
    if (!canRebase()) return false;
    take(planAt.live, planAt.place);
    return true;
}
// The stack that is the plan's item, of those looked at.
struct Locating {
    ItemStack const* stack = nullptr;
    Where place = Where::Away;
    Stage stage = Stage::Away;
    unsigned mask = 0;
};
void consider(Locating& best, Where place, ItemStack const& stack, std::optional<unsigned> mask) {
    if (!mask || !(*mask & 1u)) return;
    Stage const stage = stageFor(*mask);
    if (stage == Stage::Away || (best.stack && !nearer(stage, place, best.stage, best.place))) return;
    best = {&stack, place, stage, *mask};
}
void showPlaces();
void settle(Locating const& best) {
    Found now;
    if (best.stack) {
        now.place = best.place; now.stage = best.stage; now.mask = best.mask;
        if (planAt.live.present && planAt.place == best.place && planAt.mask == best.mask) now.live = std::move(planAt.live);
        else readItem(now.live, *best.stack);
    } else if (overAnvil && inAnvilLast) now.place = Where::Slot; // under the planner view, where it was a moment ago
    bool const changed = now.place != planAt.place || now.mask != planAt.mask || now.live.present != planAt.live.present;
    planAt = std::move(now);
    if (changed) { screenItems.clear(); showPlaces(); }
}
bool onlyCurses(std::vector<Enchantment> const& list, unsigned mask) {
    bool any = false;
    for (size_t k = 0; k < list.size(); ++k)
        if (mask >> (k + 1) & 1u) { if (!curse(list[k].type)) return false; any = true; }
    return any;
}
void rebuildPlan() {
    screenItems.clear();
    shown = {};
    shown.goal = goal;
    shown.creative = creativeNow;
    for (size_t i = 0; i < kinds.size(); ++i) shown.kinds.push_back({kinds[i].name, held.present && held.kind == static_cast<int>(i)});
    int const kind = chosenKind();
    shown.kind = kind;
    if (kind < 0) { active = {}; return; }
    auto const& chosen = kinds[static_cast<size_t>(kind)];
    // A held book is input 0 like an item, but it may be the sacrificed side.
    bool const fromHeld = usingItem(kind), heldBook = fromHeld && chosen.slot == bookSlot, withItem = chosen.slot != bookSlot || heldBook;
    shown.inHand = held.present && held.kind == kind;
    shown.stateKnown = held.stateKnown;
    shown.useItem = fromHeld;
    shown.bookKind = !withItem;
    shown.itemName = fromHeld && !planItem.name.empty() ? planItem.name : chosen.name;
    std::vector<Enchantment> const base = fromHeld ? planItem.base : std::vector<Enchantment>{};
    // A held book's own enchantments are not raised: it may end up the sacrificed side, which was not read from the anvil.
    if (heldBook) std::erase_if(wanted, [&](Enchantment const& e) { return has(base, e.type); });
    prune(wanted, chosen.offers, base, conflicts);
    shown.wanted = static_cast<int>(wanted.size());
    if (auto last = lastBySlot.find(chosenSlot); last != lastBySlot.end()) shown.hasLast = last->second != wanted;
    // One order whether the held state is used or not: what the item has
    // stays in its place, fixed. Anything on it that the kind does not
    // offer comes last.
    for (auto const& offer : chosen.offers) {
        if (auto on = std::ranges::find_if(base, [&](Enchantment const& e) { return e.type == offer.type; }); on != base.end()) {
            // It stays on; a level above what the item has is a wanted book raising it.
            int const level = std::max(on->level, levelOf(wanted, on->type));
            Row fixed{on->type, level, heldBook ? on->level : std::max(on->level, offer.maxLevel), nameOf(on->type, level), {}, RowState::Fixed, offer.curse};
            fixed.name = nameOnly(on->type);
            fixed.carried = on->level;
            if (offer.maxLevel > 1 && fixed.label.size() > fixed.name.size() && fixed.label.starts_with(fixed.name)) {
                fixed.levelText = fixed.label.substr(fixed.name.size());
                while (!fixed.levelText.empty() && fixed.levelText.front() == ' ') fixed.levelText.erase(0, 1);
            }
            shown.rows.push_back(std::move(fixed));
            continue;
        }
        Row row{offer.type, offer.maxLevel, offer.maxLevel, {}, {}, RowState::Off, offer.curse};
        if (auto on = std::ranges::find_if(wanted, [&](Enchantment const& e) { return e.type == offer.type; }); on != wanted.end()) {
            row.level = on->level;
            row.state = RowState::On;
        } else if (int by = blocker(offer.type, base, wanted, conflicts); by >= 0) {
            row.state = RowState::Blocked;
            row.reason = nameOnly(by);
        } else if (static_cast<int>(wanted.size()) >= maxBooks) row.state = RowState::Full;
        row.label = nameOf(offer.type, row.level);
        row.name = nameOnly(offer.type);
        // The level alone is what the full text has after the name.
        if (offer.maxLevel > 1 && row.label.size() > row.name.size() && row.label.starts_with(row.name)) {
            row.levelText = row.label.substr(row.name.size());
            while (!row.levelText.empty() && row.levelText.front() == ' ') row.levelText.erase(0, 1);
        }
        shown.rows.push_back(std::move(row));
    }
    for (auto const& e : base)
        if (std::ranges::none_of(chosen.offers, [&](Offer const& o) { return o.type == e.type; }))
            shown.rows.push_back({e.type, e.level, e.level, nameOf(e.type, e.level), {}, RowState::Fixed, curse(e.type)});
    active = {};
    if (wanted.empty()) return;
    std::optional<int> heldValue;
    if (heldBook) {
        heldValue = bookValue(base, chosen.offers);
        if (!heldValue) { shown.costUnknown = true; return; }
    }
    auto made = inputs(wanted, chosen.offers, fromHeld ? planItem.work : 0, withItem, heldValue, base);
    if (!made) { shown.costUnknown = true; return; }
    int const limit = creativeNow ? 0 : 40;
    auto mine = enchantPlan::plan(*made, {limit, goal});
    auto other = enchantPlan::plan(*made, {limit, goal == Goal::FewestLevels ? Goal::LeastPriorWork : Goal::FewestLevels});
    if (!mine) { shown.refused = true; return; }
    // Bit 0 is the item and bit i + 1 is wanted[i], with or without an item.
    int const shift = withItem ? 0 : 1;
    auto side = [&](unsigned mask) {
        if (mask & 1u) return shown.itemName;
        std::string text;
        for (size_t i = 0; i < wanted.size(); ++i) {
            if (!(mask >> (i + 1) & 1u)) continue;
            if (!text.empty()) text += ", ";
            text += nameOf(wanted[i].type, wanted[i].level);
        }
        return text;
    };
    auto parts = [&](unsigned mask) {
        std::vector<NamePart> out;
        if (mask & 1u) { out.push_back({shown.itemName, 1u}); return out; }
        for (size_t i = 0; i < wanted.size(); ++i)
            if (mask >> (i + 1) & 1u) out.push_back({nameOf(wanted[i].type, wanted[i].level), 1u << (i + 1)});
        return out;
    };
    bool itemEnchanted = !base.empty();
    for (auto& step : mine->steps) {
        // The step's cost is the sacrificed side's levels plus both surcharges.
        // On the item a raising book adds only the difference.
        bool const ontoItem = withItem && !heldBook && (step.target & 1u);
        int value = 0;
        for (size_t i = 0; i < made->size(); ++i)
            if (step.sacrifice >> i & 1u) value += ontoItem && (*made)[i].onItem >= 0 ? (*made)[i].onItem : (*made)[i].value;
        step.target <<= shift; step.sacrifice <<= shift;
        shown.steps.push_back({side(step.target), side(step.sacrifice), (step.target & 1u) != 0, step.cost, step.cost - value,
            onlyCurses(wanted, step.target), onlyCurses(wanted, step.sacrifice)});
        if (shown.steps.back().keptIsItem) shown.steps.back().keptEnchanted = std::exchange(itemEnchanted, true);
        shown.steps.back().keptParts = parts(step.target);
        shown.steps.back().goneParts = parts(step.sacrifice);
    }
    shown.total = mine->total; shown.highest = mine->highest; shown.work = mine->work;
    shown.planned = true;
    if (other) {
        shown.otherKnown = true;
        shown.otherTotal = other->total; shown.otherWork = other->work;
        shown.sameForBoth = other->total == mine->total && other->work == mine->work;
    }
    if (mine->steps.empty()) return;
    active.valid = true;
    active.slot = chosen.slot;
    active.goal = goal;
    try { active.itemId = fromHeld && !planItem.id.empty() ? planItem.id : chosen.icon.getTypeName(); } catch (...) {}
    active.itemName = shown.itemName;
    active.base = base;
    active.fromItem = fromHeld && !heldBook;
    active.heldBook = heldBook;
    active.itemWork = fromHeld ? planItem.work : 0;
    active.otherKnown = shown.otherKnown; active.sameForBoth = shown.sameForBoth;
    active.otherTotal = shown.otherTotal; active.otherWork = shown.otherWork;
    active.wanted = wanted;
    active.plan = *mine;
    active.lines = shown.steps;
    anvilIconsMade = false;
    finishedAtAnvil = false;
}
// The item cells (L-443): the plan's item has the first, always chosen, wherever the item is; the main hand
// and the anvil's left slot are offered only where they hold another item, never a part of the plan.
void showPlaces() {
    shown.planCell = shown.useItem;
    shown.place = shown.useItem ? planAt.place : Where::None;
    auto offered = [](Held const& cell) { auto const has = holds(cell); return has == Holds::SameKind || has == Holds::Other; };
    shown.heldCell = shown.kind >= 0 && offered(held);
    shown.heldName = held.name;
    shown.slotCell = shown.kind >= 0 && offered(slotItem);
    shown.slotName = slotItem.name;
}
void rebuild() {
    rebuildPlan();
    ++planSerial;
    showPlaces();
}
// A change of the rows, the sets or the goal: see `decide`.
void beforeEdit() {
    if (opened && decide(Event::Edit, standing()) == Act::Rebase && rebase()) rebuild();
}
// Each frame, once the stacks at hand have been looked at. True when the plan was made again.
bool onFrame() {
    if (!canRebase() || decide(Event::Frame, standing()) != Act::Rebase) return false;
    remember();
    rebase();
    notice = "enchantOrder.rerouted";
    rebuild();
    return true;
}

// The panels beside the anvil screen (the choosing panel, the steps and the Change button): which side of the
// anvil a stack belongs on for the plan, if any.
std::optional<unsigned> sideOf(ItemStack const& stack) {
    if (stack.isNull() || !stack.mItem) return std::nullopt;
    bool const isBook = stack.getTypeName() == bookItem;
    bool const isItem = !isBook && active.slot != bookSlot && stack.mItem->getEnchantSlot() == active.slot
        && (!active.fromItem || stack.getTypeName() == active.itemId);
    if (!isBook && !isItem) return std::nullopt;
    auto const on = enchantsOn(stack);
    if (isBook && active.heldBook) {
        auto const asHeld = enchantPlan::carried(true, on, active.base, active.wanted);
        auto const asFresh = enchantPlan::carried(false, on, active.base, active.wanted);
        // Where both readings fit its enchantments, the anvil uses tell them apart (L-419): a plain held
        // book joined with a wanted one carries what that fresh book does.
        if (asHeld && asFresh) {
            if (auto const uses = enchantPlan::priorUses(stack.getBaseRepairCost())) {
                bool const held = enchantPlan::usesOf(active.plan, *asHeld, active.itemWork) == uses;
                bool const fresh = enchantPlan::usesOf(active.plan, *asFresh, active.itemWork) == uses;
                if (held != fresh) return held ? asHeld : asFresh;
            }
        }
        // Otherwise the held book is told from the fresh ones by carrying everything it had; one that had
        // nothing, by having nothing.
        bool const looksHeld = active.base.empty() ? on.empty()
            : std::ranges::all_of(active.base, [&](Enchantment const& e) { return std::ranges::find(on, e) != on.end(); });
        return looksHeld ? asHeld : asFresh;
    }
    return enchantPlan::carried(isItem, on, active.base, active.wanted);
}
std::string sideText(unsigned mask) {
    if (mask & 1u) return active.itemName;
    std::string text;
    for (size_t i = 0; i < active.wanted.size(); ++i) {
        if (!(mask >> (i + 1) & 1u)) continue;
        if (!text.empty()) text += ", ";
        text += nameOf(active.wanted[i].type, active.wanted[i].level);
    }
    return text;
}
// One stack at hand: its part in the plan for the steps' side, and whether it is the plan's item.
std::optional<unsigned> look(Where place, ItemStack const& stack, std::vector<unsigned>* raw, Locating* best) {
    auto const mask = active.valid ? sideOf(stack) : std::nullopt;
    if (mask && raw) raw->push_back(*mask);
    if (best) consider(*best, place, stack, active.valid ? mask : partOf(stack));
    return mask;
}
// Armor worn and the off hand are at hand too: an item planned while worn is not "away".
void lookWorn(Player& player, std::vector<unsigned>* raw, Locating* best) {
    using SharedTypes::Legacy::ArmorSlot;
    for (auto slot : {ArmorSlot::Head, ArmorSlot::Torso, ArmorSlot::Legs, ArmorSlot::Feet}) look(Where::Worn, player.getArmor(slot), raw, best);
    look(Where::Worn, player.getOffhandSlot(), raw, best);
}
// The planner view: the player's own stacks.
void lookPlayer(Player& player, std::vector<unsigned>* raw, Locating* best) {
    look(Where::Hand, player.getSelectedItem(), nullptr, best); // counted with the inventory
    auto& inventory = player.getInventory();
    for (int slot = 0; slot < 36; ++slot) look(Where::Inventory, inventory.getItem(slot), raw, best);
    lookWorn(player, raw, best);
}
StepsInfo info;
void makeInfo(std::span<unsigned const> raw, int level, bool creative) {
    info = {};
    info.goal = goal;
    info.creative = creative;
    info.level = creative ? -1 : level;
    if (!active.valid || active.lines.empty()) {
        info.message = ui::translated(!opened ? "enchantOrder.anvil.noPlan" : shown.costUnknown ? "enchantOrder.unknownCost"
            : shown.refused ? "enchantOrder.refused" : shown.planned ? "enchantOrder.noSteps" : "enchantOrder.empty");
        info.warning = opened && (shown.costUnknown || shown.refused);
        return;
    }
    info.planned = true;
    info.goal = active.goal;
    info.total = active.plan.total; info.highest = active.plan.highest; info.work = active.plan.work;
    info.otherKnown = active.otherKnown; info.sameForBoth = active.sameForBoth;
    info.otherTotal = active.otherTotal; info.otherWork = active.otherWork;
    info.steps = active.lines;
    info.following = follow(raw, active.plan);
    auto const& f = info.following;
    if (f.next < 0) { info.note = ui::translated("enchantOrder.anvil.finished"); info.noteTone = 1; return; }
    // The next step when it can be taken; else everything the plan still lacks.
    std::string lacking;
    for (unsigned bit = 1; bit != 0 && bit <= f.full; bit <<= 1)
        if (f.lacks(bit)) { if (!lacking.empty()) lacking += ", "; lacking += sideText(bit); }
    if (f.ready || lacking.empty()) info.note = ui::translated("enchantOrder.anvil.next", f.next + 1);
    else { info.note = ui::translated("enchantOrder.anvil.missing", lacking); info.noteTone = 2; }
}
void ensureStepIcons() {
    if (anvilIconsMade) return;
    anvilItemIcon = stackOf(active.itemId);
    anvilBookIcon = stackOf(bookItem);
    anvilItemGlint = enchantedCopy(anvilItemIcon, active.wanted);
    anvilItems.clear(); anvilGlints.clear();
    anvilBooks.clear();
    anvilIconsMade = true;
}
// What the list shows, worked out once a frame after the anvil screen has
// drawn. It is painted from here, or one frame later from inside the
// screen's own drawing, right before the game's tooltip, which then stays on
// top while the list is above the screen's dark layer.
struct ListState {
    bool ready = false;
    std::chrono::steady_clock::time_point at{};
    float left = 0, top = 0, width = 0, height = 0;
    float opacity = 1;
    float pointerX = -1, pointerY = -1;
    bool free = false;    // nothing on the pointer: a press beside the window would drop it
    bool planned = false; // there are steps to list; else one line says there is no plan
    bool chooser = false; // the choosing panel is shown left of the window
    ui::EnchantLayout choose;
    ui::EnchantStepsLayout steps;
    // The next step's two stacks, outlined where they lie, and the anvil slot each goes in (L-170 trial).
    enum class Tone { Left, Right, Wrong, Good, Warn };
    struct Mark {
        Box box;
        Tone tone = Tone::Left;
        bool placed = false; // an anvil slot holding the right stack: said more strongly
    };
    std::vector<Mark> marks;
} list;
// What can be pressed beside the anvil, as last drawn, for presses that arrive from the window procedure; and
// the presses taken there, which the client thread acts on with the next frame.
std::mutex pressLock;
struct PressState {
    std::chrono::steady_clock::time_point at{};
    float pointerX = -1, pointerY = -1;
    bool live = false; // fully shown and nothing on the pointer
    Box change, panel; // an empty box takes no press
    ui::EnchantLayout choose;
    ui::EnchantStepsLayout steps;
    bool goalLive = false;
    bool typing = false; // a row's level is being typed: the keys are kept from the game
} pressState;
struct Pending {
    ui::EnchantLayout::Hit hit;
    bool goal = false, scrollbar = false, stepsScrollbar = false;
    bool level = false; // on a row's level value, which is typed after a press
    bool outside = false; // a press the game kept, which ends the typing
    float y = 0;
};
std::vector<Pending> pendingPresses;
// A level being typed beside the anvil, as on the planner screen: the row and its text on the client thread;
// the keys kept for it and those still held, under pressLock.
int typingRow = -1;
ui::NumberInput typedLevel;
std::vector<int> pendingKeys;
input::KeptPresses keptKeys;
std::atomic<bool> dropTyping{false};
void endTyping(bool keep) {
    if (typingRow < 0) return;
    int const row = std::exchange(typingRow, -1);
    if (!keep || !opened) return;
    if (auto level = typedLevel.committedPrecise(1, 255, true)) setRowLevel(row, static_cast<int>(*level));
}
bool pendingRelease = false; // the left button went up (a held scroll bar lets go)
int pendingWheel = 0, pendingStepsWheel = 0;
bool pressSwallow = false;
int chooserFirst = 0, stepsFirst = 0;
std::string chooserMessage;
std::chrono::steady_clock::time_point chooserMessageAt{};
bool insideAnvil = false, paintedInside = false, tooltipHookInstalled = false;
using inspection::render::HeldIcon;
using Icons = std::vector<inspection::render::IconAt>;
// The marks on the slots. Drawn over the items (Lamium cannot draw under them): a half-strength tint over the
// whole slot, chosen in game 2026-11-13 over frames and fainter tints - the colour has to be seen, the item
// under it only recognised. The stack that goes left and its slot in the shapes' cyan, the right one in
// their pink, so the accent green is left to "this pair is right", the curses' red to "wrong" and the
// warning yellow to "the cost differs". What an anvil slot says once something lies in it has a frame too.
void paintMarks(MinecraftUIRenderContext& context) {
    using namespace lamium::ui;
    using Tone = ListState::Tone;
    constexpr Rgb cyan = palette::shapeCyan, pink = palette::shapePink;
    constexpr float tint = .5f;
    for (auto const& mark : list.marks) {
        auto const& b = mark.box;
        Rgb const color = mark.tone == Tone::Left ? cyan : mark.tone == Tone::Right ? pink
            : mark.tone == Tone::Good ? palette::accent : mark.tone == Tone::Wrong ? palette::vanilla::curse : palette::warning;
        fill(context, b.x, b.y, b.w, b.h, color, tint);
        if (mark.placed || mark.tone == Tone::Wrong || mark.tone == Tone::Good || mark.tone == Tone::Warn) frame(context, b.x, b.y, b.w, b.h, color);
    }
}
// The choosing panel left of the window: the planner screen's own column (ui/EnchantChooser), with two lines
// of status under it.
void paintChooser(MinecraftUIRenderContext& context, Icons& icons) {
    using namespace lamium::ui;
    auto const& l = list.choose;
    if (!l.usable() || !opened) return;
    float const pad = SettingsTable::pad;
    panel(context, l.left, l.headTop, l.width, l.footerTop + EnchantLayout::statusHeight - l.headTop, opacity::screen);
    frame(context, l.left, l.headTop, l.width, l.footerTop + EnchantLayout::statusHeight - l.headTop, palette::white, .14f);
    auto const hover = list.free ? enchant_chooser::settle(shown, l.hit(list.pointerX, list.pointerY)) : EnchantLayout::Hit{};
    size_t const before = icons.size();
    int itemsDrawn = 0;
    enchant_chooser::draw(context, l, shown, hover, icons, itemsDrawn,
        ui::scroll_drag::holding(&chooserFirst) || (list.free && l.rows.onScrollbar(list.pointerX, list.pointerY)), typingRow, &typedLevel);
    // In their turn and not in batches, so an item held on the pointer, drawn last, is above them all.
    for (size_t i = before; i < icons.size(); ++i) { icons[i].alpha = list.opacity; icons[i].direct = true; }
    fill(context, l.left, l.footerTop, l.width, 1, palette::white, .14f);
    bool const said = !chooserMessage.empty() && std::chrono::steady_clock::now() - chooserMessageAt < std::chrono::seconds(4);
    std::string text = said ? chooserMessage : enchant_chooser::status(shown, hover);
    // The steps' side has no status line of its own: its help is said here too.
    if (text.empty() && list.free) text = enchant_steps::status(info, list.steps, list.pointerX, list.pointerY);
    if (!text.empty()) paragraph(context, l.left + pad, l.footerTop + 3, l.width - 2 * pad, text, 3, said ? palette::warning : palette::text);
}
// The Change button, in a row of its own at the bottom right: it opens the planner screen where the choosing
// panel is not shown.
void paintChange(MinecraftUIRenderContext& context, Box& change) {
    using namespace lamium::ui;
    std::string const text = translated("enchantOrder.anvil.change");
    change = changeButton(list.left, list.top, list.width, list.height, textWidth(context, text), 4);
    bool const over = list.free && list.opacity > .98f && change.has(list.pointerX, list.pointerY);
    fill(context, change.x, change.y, change.w, change.h, palette::white, over ? .22f : .08f);
    label(context, change.x, change.y + 1, change.w, text, over ? palette::text : palette::dim, Align::Center);
}
// The steps right of the window: the planner screen's own right column (ui/EnchantSteps).
ui::enchant_steps::Tip paintSteps(MinecraftUIRenderContext& context, Icons& icons, Box& change) {
    using namespace lamium::ui;
    auto const& l = list.steps;
    if (!l.usable()) return {};
    panel(context, list.left, list.top, list.width, list.height, opacity::screen);
    frame(context, list.left, list.top, list.width, list.height, palette::white, .14f); // the outline Lamium's screen has
    size_t const before = icons.size();
    // No pointer while an item is on it.
    auto const tip = enchant_steps::draw(context, l, info, list.free ? list.pointerX : -1e6f, list.free ? list.pointerY : -1e6f, list.chooser, icons);
    // In their turn and not in batches, so an item held on the pointer, drawn last, is above them all.
    for (size_t i = before; i < icons.size(); ++i) { icons[i].alpha = list.opacity; icons[i].direct = true; }
    if (!list.chooser) paintChange(context, change);
    return tip;
}
void paintList(MinecraftUIRenderContext& context, HeldIcon const* held = nullptr) {
    using namespace lamium::ui;
    if (list.opacity <= .02f) return;
    DrawOpacity const fade{list.opacity};
    Icons icons;
    Box change, panelBox;
    paintMarks(context);
    if (list.chooser) {
        paintChooser(context, icons);
        auto const& l = list.choose;
        panelBox = {l.left, l.headTop, l.width, l.footerTop + EnchantLayout::statusHeight - l.headTop};
    }
    auto const tip = paintSteps(context, icons, change);
    {
        std::scoped_lock lock(pressLock);
        pressState = {std::chrono::steady_clock::now(), list.pointerX, list.pointerY, list.free && list.opacity > .98f, change, panelBox,
            list.chooser ? list.choose : EnchantLayout{}, list.steps, list.chooser, typingRow >= 0};
    }
    context.flushText(0, std::nullopt);
    // The held item goes with the panels' own icons, last so it is on top: a
    // glint drawn after another batch of icons does not show (ItemIcon.cpp).
    if (held) icons.push_back({held->stack, held->x, held->y, held->size / 16, 0, list.opacity, true, true});
    if (!icons.empty()) inspection::render::drawItemIcons(context, icons, 17);
    enchant_steps::drawTip(context, tip);
    if (held) inspection::render::drawHeldMarks(context, *held, list.opacity);
}
// The game's tooltip is about to be drawn in the anvil screen. Painted here
// the panels are above the screen's dark layer and under the tooltip. (Painting
// from the slot renderer instead broke the game's item drawing.)
void beforeTooltip(MinecraftUIRenderContext& context) {
    if (!insideAnvil || paintedInside || !list.ready || std::chrono::steady_clock::now() - list.at > std::chrono::milliseconds(250)) return;
    paintedInside = true;
    paintList(context);
}
// Enchantment Order's own layer: the same tooltip draw Inspection uses, but
// not dependent on Inspection's hooks having started.
LL_TYPE_INSTANCE_HOOK(EnchantOrderTooltipPainter, ll::memory::HookPriority::Normal, HoverTextRenderer,
    &HoverTextRenderer::$render, void, MinecraftUIRenderContext& context, IClientInstance& client, UIControl& owner, int pass) {
    try { beforeTooltip(context); } catch (...) {}
    origin(context, client, owner, pass);
}
float windowRest = 0;
bool isAnvil(ScreenView& view) {
    return view.mHasFocus && view.mController && view.mController->_isContainerScreen() && view.getScreenName() == "anvil_screen";
}
void enterScreen(ll::event::UIRenderEvent& event) {
    insideAnvil = isAnvil(event.screenView());
    if (insideAnvil) paintedInside = false;
}
// Everything Lamium attaches to the anvil screen goes with it.
void endAnvil() {
    if (anvilOpened) close();
    if (ui::scroll_drag::holding(&chooserFirst) || ui::scroll_drag::holding(&stepsFirst)) ui::scroll_drag::release();
    chooserMessage.clear();
    typingRow = -1;
    std::scoped_lock lock(pressLock);
    pressState = {};
    pendingPresses.clear();
    pendingKeys.clear();
    pendingWheel = pendingStepsWheel = 0;
}
// An item cell follows what is in its place while the anvil is open. True when it changed.
bool see(Held& cell, ItemStack const& stack) {
    Held now;
    readItem(now, stack);
    bool const same = now.present == cell.present
        && (!now.present || (now.kind == cell.kind && now.work == cell.work && now.stateKnown == cell.stateKnown
               && now.name == cell.name && sameSet(now.base, cell.base)));
    if (same) return false;
    cell = std::move(now);
    return true;
}
// What changes the plan by itself at the anvil (`decide`), once the cells and the stacks at hand have been
// read: on the first frame, when the slot's item changed, and when the item has left the plan's steps.
void settlePlan(bool handChanged, bool slotChanged) {
    bool changed = false;
    if (std::exchange(checkAtHand, false) && decide(Event::Opening, standing()) == Act::FromHand) {
        remember();
        adopt(held, Where::Hand);
        rebuild();
        changed = true;
    }
    if (!changed && slotChanged)
        switch (decide(Event::SlotChanged, standing())) {
        case Act::Adopt:
            // A finished plan's enchantments are on its item; they stay in "Last choice".
            remember();
            wanted.clear();
            adopt(slotItem, Where::Slot);
            rebuild();
            changed = true;
            break;
        case Act::Bind:
            remember(); // the item may conflict with a wanted row, which then leaves
            take(slotItem, Where::Slot);
            rebuild();
            changed = true;
            break;
        default: break;
        }
    if (!changed) changed = onFrame();
    if (changed) chooserFirst = 0;
    else if (handChanged || slotChanged) rebuild();
}
// The presses and wheel turns taken since the last frame.
void applyPresses() {
    std::vector<Pending> presses;
    std::vector<int> keys;
    int wheel = 0, stepsWheel = 0;
    bool released = false;
    {
        std::scoped_lock lock(pressLock);
        presses.swap(pendingPresses);
        keys.swap(pendingKeys);
        released = std::exchange(pendingRelease, false);
        wheel = std::exchange(pendingWheel, 0);
        stepsWheel = std::exchange(pendingStepsWheel, 0);
    }
    // A level being typed: digits, Enter keeps it, Esc leaves it. Any press ends it, kept; so does the
    // row going away. Losing the window drops it.
    if (dropTyping.exchange(false) || !opened || !list.chooser || !ui::enchant_chooser::levelStepper(shown, typingRow)) endTyping(false);
    for (int key : keys) {
        if (typingRow < 0) break;
        if (key == 0x1B) endTyping(false);
        else if (key == 0x0D || key == 0x09) endTyping(true);
        else typedLevel.digitKey(key);
    }
    if (!presses.empty()) endTyping(true);
    auto const& rows = list.choose.rows;
    auto const& stepRows = list.steps.rows;
    if (wheel) chooserFirst = ui::SettingsTable::clampFirst(chooserFirst + wheel, rows.listCount, rows.listVisible);
    if (stepsWheel) stepsFirst = ui::SettingsTable::clampFirst(stepsFirst + stepsWheel, stepRows.listCount, stepRows.listVisible);
    for (auto const& press : presses) {
        if (press.outside) continue;
        if (press.goal) { if (opened) { flipGoal(); stepsFirst = 0; } continue; }
        // The bars are the shared ones (ScrollDrag.h): held until the button goes up.
        if (press.stepsScrollbar) { ui::scroll_drag::hold(stepRows.scrollBar(), press.y, ui::scroll_drag::firstRow(stepsFirst), &stepsFirst); continue; }
        if (press.scrollbar) { ui::scroll_drag::hold(rows.scrollBar(), press.y, ui::scroll_drag::firstRow(chooserFirst), &chooserFirst); continue; }
        if (!opened) continue;
        // The level between a stepper's ends is typed, as on the planner screen (not a toggle).
        if (press.level && ui::enchant_chooser::levelStepper(shown, press.hit.index)) {
            typingRow = press.hit.index;
            typedLevel.beginPrecise(shown.rows[static_cast<size_t>(typingRow)].level);
            continue;
        }
        std::string message;
        auto const pressed = ui::enchant_chooser::press(ui::enchant_chooser::settle(shown, press.hit), message);
        if (pressed == ui::enchant_chooser::Pressed::NewItem) chooserFirst = 0;
        if (!message.empty()) { chooserMessage = std::move(message); chooserMessageAt = std::chrono::steady_clock::now(); }
        else if (pressed != ui::enchant_chooser::Pressed::No) chooserMessage.clear();
    }
    if (ui::scroll_drag::holding(&chooserFirst) || ui::scroll_drag::holding(&stepsFirst)) {
        ui::scroll_drag::follow(pressState.pointerY);
        if (released) ui::scroll_drag::release();
    }
}
// Beside the anvil screen: the steps right of the window and, with room and the setting, the choosing panel
// left of it. A finished plan leaves once the anvil has been closed.
void drawBeside(ll::event::UIRenderEvent& event) {
    auto& view = event.screenView();
    auto const clock = std::chrono::steady_clock::now();
    if (!isAnvil(view)) {
        // Other screens draw beside the anvil's each frame (one of them also reports the focus while the anvil
        // is open, which turned every press away). No anvil drawn for a moment means it closed: a press must
        // not hit the panels its last frame left (L-419). The rest waits for 500 ms.
        if (clock - anvilSeen > std::chrono::milliseconds(200)) {
            std::scoped_lock lock(pressLock);
            pressState.live = false;
        }
        if (clock - anvilSeen > std::chrono::milliseconds(500)) {
            // Not under the planner view: opened on the plan, it is being changed there and stays as shown.
            if (finishedAtAnvil && (!opened || anvilOpened)) {
                // Its enchantments go to "Last choice", so the next anvil starts empty.
                remember();
                wanted.clear();
                planItem.use = false;
                active = {};
                planAt = {};
            }
            finishedAtAnvil = false;
            if (anvilOpened) endAnvil();
        }
        return;
    }
    insideAnvil = false;
    bool const painted = std::exchange(paintedInside, false);
    list.ready = false;
    anvilSeen = clock;
    auto const preferences = Runtime::instance().preferences().inventory;
    if (!preferences.enchantOrderAnvil || !versionSensitiveAllowed(capabilities::Id::EnchantOrder)) { endAnvil(); return; }
    auto* tree = view.mVisualTree.get();
    if (!tree) return;
    static std::string const windowName = "root_panel";
    auto window = tree->getControlByName(windowName, true);
    if (!window || window->mCachedPositionDirty) return;
    glm::vec2 const at = *window->mCachedPosition, size = *window->mSize, screen = *view.mSize;
    if (size.x <= 0 || size.y <= 0 || size.x >= screen.x - 1) return; // not laid out yet
    constexpr float gap = 4, wide = 200, narrow = 110, chooseWide = 190, chooseNarrow = 130, chooseTall = 300;
    float const roomRight = screen.x - (at.x + size.x) - 2 * gap, roomLeft = at.x - 2 * gap;
    auto& context = event.uiRenderContext();
    // The choosing panel needs both sides: itself on the left, the steps on the right.
    bool chooser = preferences.enchantOrderAnvilChoose && roomRight >= narrow && roomLeft >= chooseNarrow;
    if (chooser && !anvilOpened) {
        std::string problem;
        chooser = open(context.mClient, problem, true);
        chooserFirst = 0;
    } else if (!chooser && anvilOpened) endAnvil();
    float width = std::min(wide, roomRight), left = at.x + size.x + gap;
    if (width < narrow) {
        width = std::min(wide, roomLeft);
        left = at.x - gap - width;
    }
    if (width < narrow) return;
    // The panels stand where the window rests and fade as it slides in and away (WindowFade.h, L-366).
    static ui::WindowFade windowFade;
    windowRest = windowFade.see("anvil_screen", at.y, size.y, screen.y,
        std::chrono::duration<double, std::milli>(clock.time_since_epoch()).count());

    // What the slots and the inventory hold, as planner inputs.
    int now = -1, gameCost = -1, level = -1;
    bool both = false, creative = false;
    ItemStack const* heldItem = nullptr; // the stack on the pointer; the manager's, valid for this frame
    ItemStack const* inHand = nullptr;   // the main hand's; the player's, valid for this frame
    std::optional<unsigned> target, sacrifice;
    std::vector<unsigned> raw;
    std::array<unsigned, 36> slotMasks{}; // the hotbar's nine, then the inventory's twenty-seven; 0 for no part of the plan
    bool inputEmpty = true, materialEmpty = true;
    unsigned pointerMask = 0;
    try {
        auto* player = context.mClient.getLocalPlayer();
        if (player) {
            creative = player->isCreative();
            inHand = &player->getSelectedItem();
            if (auto const* attribute = player->getAttribute(Player::LEVEL()).mPtr) level = static_cast<int>(attribute->mCurrentValue);
        }
        auto& screenController = static_cast<ContainerScreenController&>(*view.mController);
        if (auto manager = screenController.mContainerManagerController; manager && !manager->mContainersClosed) {
            auto const& input = manager->getItemStack("anvil_input_items", 0);
            auto const& material = manager->getItemStack("anvil_material_items", 0);
            auto const& onPointer = manager->getItemStack("cursor_items", 0);
            if (!onPointer.isNull()) heldItem = &onPointer;
            // The stacks at hand as parts of the plan, and where the plan's item is among them. Read again
            // when the plan was made anew meanwhile: the masks are the plan's.
            unsigned readFor = 0;
            auto read = [&] {
                readFor = planSerial;
                inAnvilLast = false;
                now = -1; gameCost = -1; both = false;
                target.reset(); sacrifice.reset(); raw.clear(); slotMasks.fill(0u); pointerMask = 0;
                // The choosing panel follows the plan's item; without it nothing is asked of the record.
                bool const locating = chooser && opened;
                if (!active.valid && !(locating && planItem.use)) { if (locating) settle({}); return; }
                Locating best;
                auto* where = locating ? &best : nullptr;
                if (!input.isNull()) target = look(Where::Slot, input, &raw, where);
                if (!material.isNull()) sacrifice = look(Where::Slot, material, &raw, where);
                // Also without the choosing panel: the planner view opened by "Change" asks.
                inAnvilLast = ((target.value_or(0u) | sacrifice.value_or(0u)) & 1u) != 0;
                both = !input.isNull() && !material.isNull();
                if (active.valid && target && sacrifice) now = enchantPlan::stepFor(active.plan, *target, *sacrifice);
                if (active.valid && both) gameCost = static_cast<AnvilContainerManagerController&>(*manager).mCost;
                if (auto mask = look(Where::Inventory, onPointer, &raw, where)) pointerMask = *mask;
                if (inHand) look(Where::Hand, *inHand, nullptr, where); // counted with the hotbar
                // The two collections apart, so a slot's place on the screen is known: its grid and its index there.
                auto grid = [&](char const* collection, int count, size_t first) {
                    int const there = std::min(count, manager->getContainerSize(collection));
                    for (int i = 0; i < there; ++i)
                        if (auto mask = look(Where::Inventory, manager->getItemStack(collection, i), &raw, where))
                            slotMasks[first + static_cast<size_t>(i)] = *mask;
                };
                grid("hotbar_items", 9, 0);
                grid("inventory_items", 27, 9);
                if (player) lookWorn(*player, &raw, where);
                // On the frame that decides whether the plan gives way, the player's own slots too: the
                // screen's collections may not be filled yet.
                if (player && checkAtHand) lookPlayer(*player, nullptr, where);
                if (locating) settle(best);
            };
            inputEmpty = input.isNull();
            materialEmpty = material.isNull();
            // First what changes the plan, then the plan against the slots.
            bool handChanged = false, slotChanged = false;
            if (chooser && opened) {
                handChanged = inHand && see(held, *inHand);
                slotChanged = see(slotItem, input);
                if (handChanged || slotChanged) showPlaces();
            }
            read();
            if (chooser && opened) settlePlan(handChanged, slotChanged);
            applyPresses();
            if (readFor != planSerial) read();
            if (auto key = takeNotice(); !key.empty()) { chooserMessage = ui::translated(key); chooserMessageAt = clock; }
        }
    } catch (...) { now = -1; both = false; raw.clear(); }
    makeInfo(raw, level, creative);
    bool const planned = info.planned;
    if (planned) {
        // The pair lying in the slots is what the last line speaks of.
        info.inSlots = now;
        if (both && now >= 0 && gameCost != active.lines[static_cast<size_t>(now)].cost) {
            info.note = ui::translated("enchantOrder.anvil.costDiffers", gameCost);
            info.noteTone = 2;
        } else if (both && now >= 0) {
            info.note = ui::translated("enchantOrder.anvil.match", now + 1);
            info.noteTone = 1;
        } else if (both) {
            info.note = ui::translated(!target ? "enchantOrder.anvil.leftNot" : !sacrifice ? "enchantOrder.anvil.rightNot" : "enchantOrder.anvil.notInPlan");
            info.noteTone = 2;
        }
    }
    finishedAtAnvil = planned && info.following.next < 0;
    // What the anvil's three slots say, and the stacks to place next where they lie.
    std::vector<ListState::Mark> marks;
    if (planned && preferences.enchantOrderAnvilMarks) {
        try {
            using Tone = ListState::Tone;
            // A stack lying in the other anvil slot is at hand too: the empty slot it belongs in still asks for it.
            auto atHand = [&](unsigned side) {
                return pointerMask == side || target.value_or(0u) == side || sacrifice.value_or(0u) == side
                    || std::ranges::find(slotMasks, side) != slotMasks.end();
            };
            auto const say = anvilSay(active.plan, info.following.next, !inputEmpty, target.value_or(0u), !materialEmpty, sacrifice.value_or(0u), gameCost,
                atHand);
            auto box = [&](char const* name) -> std::optional<Box> {
                static std::string key;
                key = name;
                auto control = tree->getControlByName(key, true);
                if (!control || control->mCachedPositionDirty) return std::nullopt;
                glm::vec2 const where = *control->mCachedPosition, extent = *control->mSize;
                return Box{where.x, where.y, extent.x, extent.y};
            };
            auto slot = [&](int index) -> std::optional<Box> {
                auto grid = box(index < 9 ? "hotbar_grid" : "inventory_grid");
                if (!grid) return std::nullopt;
                return gridSlot(grid->x, grid->y, index < 9 ? index : index - 9);
            };
            // The anvil's slots (`input_item_slot`, `material_item_slot`, `result_item_slot`, 18 units; read from
            // the log 2026-11-13).
            auto place = [&](char const* name, SlotSay state, Tone tone) {
                if (state == SlotSay::None) return;
                if (auto b = box(name)) marks.push_back({*b, state == SlotSay::Wrong ? Tone::Wrong : tone, state == SlotSay::Right});
            };
            place("input_item_slot", say.left, Tone::Left);
            place("material_item_slot", say.right, Tone::Right);
            if (say.result != ResultSay::None)
                if (auto b = box("result_item_slot"))
                    marks.push_back({*b, say.result == ResultSay::Match ? Tone::Good : say.result == ResultSay::CostDiffers ? Tone::Warn : Tone::Wrong});
            // In the inventory: the stacks that step still wants. A side that lies in its anvil slot or is being
            // carried on the pointer is not looked for; the other one keeps its mark meanwhile. A slot holding
            // something else has not placed its side, so that side keeps its mark too.
            if (say.step >= 0) {
                auto const& step = active.plan.steps[static_cast<size_t>(say.step)];
                auto const stacks = nextStacks(step, slotMasks, pointerMask == step.target ? step.target : target.value_or(0u),
                    pointerMask == step.sacrifice ? step.sacrifice : sacrifice.value_or(0u));
                if (stacks.left >= 0) if (auto b = slot(stacks.left)) marks.push_back({*b, Tone::Left});
                if (stacks.right >= 0) if (auto b = slot(stacks.right)) marks.push_back({*b, Tone::Right});
            }
        } catch (...) { marks.clear(); }
    }

    ui::EnchantLayout choose;
    if (chooser) {
        float const chooseWidth = std::min(chooseWide, roomLeft), chooseHeight = std::min(chooseTall, screen.y - 2 * gap);
        float const chooseTop = std::clamp(windowRest + (size.y - chooseHeight) / 2, gap, std::max(gap, screen.y - gap - chooseHeight));
        // One height whatever the kind: a panel as tall as its rows changed size with every press (tried 2026-11-12).
        choose = ui::EnchantLayout::fitPanel(at.x - gap - chooseWidth, chooseTop, chooseWidth, chooseHeight, static_cast<int>(kinds.size()),
            shown.planCell, shown.heldCell, shown.slotCell, static_cast<int>(shown.rows.size()), chooserFirst);
        chooserFirst = choose.rows.listFirst;
        chooser = choose.usable();
    }
    // The steps: as tall as the plan needs, scrolling where the screen is not.
    float const changeSpace = chooser ? 0 : changeRow, room = screen.y - 2 * gap;
    int const stepCount = static_cast<int>(info.steps.size());
    int const lines = planned ? ui::enchant_steps::detailLines(context, info, width) : 1;
    int const foot = planned ? ui::enchant_steps::footLines(context, info, width) : 1;
    // Without a plan the same side with its goal, and a few lines saying what to do, in the room of two steps.
    float const height = std::min(room, ui::EnchantStepsLayout::neededHeight(planned ? stepCount : 2, lines, foot) + changeSpace + 2);
    // Level with the choosing panel's top where there is one, so the two start on one line; else with the window's.
    float const rest = chooser ? choose.headTop : windowRest;
    float const top = std::clamp(rest, gap, std::max(gap, screen.y - gap - height));
    auto stepsLayout =
        ui::EnchantStepsLayout::fit(left, top + 1, width, top + height - changeSpace - 1, planned ? stepCount : 0, stepsFirst, lines, foot);
    if (!stepsLayout.usable()) return;
    stepsLayout.resultX = ui::enchant_steps::resultX(context, info, stepsLayout);
    stepsFirst = stepsLayout.rows.listFirst;
    // The game's window fades as it slides away on closing; the panels fade with the distance, or with the
    // window's own opacity when that is lower.
    float const slide = std::max(0.f, at.y - windowRest);
    float opacity = windowFade.opacity(at.y, screen.y);
    // Only while it is moving and only a value that looks like a fade: at rest the member may not be the drawn opacity.
    if (float const own = window->mAlpha; slide > .5f && std::isfinite(own) && own > 0 && own < opacity) opacity = own;
    list.ready = true;
    list.at = clock;
    list.left = left; list.top = top; list.width = width; list.height = height;
    list.opacity = opacity;
    list.pointerX = view.mPointerLocationPrevious->x; list.pointerY = view.mPointerLocationPrevious->y;
    list.free = heldItem == nullptr;
    list.planned = planned;
    list.chooser = chooser;
    list.choose = choose;
    list.steps = stepsLayout;
    list.marks = std::move(marks);
    // Painted after the screen, the panels cover the item held on the pointer. The game draws that item in the
    // control `selected_item_icon` (21 units, following the pointer; read from the log 2026-11-12), so while
    // it overlaps one of them it is drawn once more in the same box, with them.
    HeldIcon onTop;
    if (!painted && heldItem && opacity > .02f)
        onTop = inspection::render::heldOver(view, heldItem, [&](float x, float y, float w, float h) {
            auto over = [&](float bx, float by, float bw, float bh) { return x < bx + bw && x + w > bx && y < by + bh && y + h > by; };
            return over(left, top, width, height)
                || (chooser && over(choose.left, choose.headTop, choose.width, choose.footerTop + ui::EnchantLayout::statusHeight - choose.headTop));
        });
    // Not painted from inside the screen this frame (no tooltip, or the first frame): paint it now.
    if (!painted) paintList(context, onTop.stack ? &onTop : nullptr);
}
void dropStacks() {
    kinds.clear();
    held = {};
    slotItem = {};
    planAt = {};
    planIcon = ItemStack();
    book = ItemStack();
    anvilItemIcon = ItemStack();
    anvilBookIcon = ItemStack();
    anvilItemGlint = ItemStack();
    anvilItems.clear(); anvilBooks.clear(); screenItems.clear(); anvilGlints.clear();
    anvilIconsMade = false;
    opened = false;
}
}

bool open(IClientInstance& client, std::string& problem, bool atAnvil) {
    close();
    auto* player = client.getLocalPlayer();
    if (!player) { problem = "worldOnly"; return false; }
    if (!versionSensitiveAllowed(capabilities::Id::EnchantOrder)) { problem = "enchantOrder.unverified"; return false; }
    try {
        if (!readCatalog()) { dropStacks(); problem = "enchantOrder.noCatalog"; return false; }
        readItem(held, player->getSelectedItem());
        creativeNow = player->isCreative();
        book = stackOf(bookItem);
    } catch (...) { dropStacks(); problem = "enchantOrder.noCatalog"; return false; }
    opened = true;
    anvilOpened = atAnvil;
    checkAtHand = false;
    overAnvil = !atAnvil && std::chrono::steady_clock::now() - anvilSeen < std::chrono::milliseconds(500);
    if (active.valid && chosenKind() >= 0) {
        // An unfinished plan opens as it was left while its item is anywhere at hand, in whatever stage; an
        // item's plan whose item is nowhere gives way to the hand's item (L-443, `decide`). At the anvil that
        // is known on the next frame, with the slots read; the planner view over the anvil ("Change") cannot
        // read them and keeps the plan. Once open, a plan gives way only to a press.
        checkAtHand = atAnvil;
        bool replaced = false;
        if (!atAnvil) {
            try {
                Locating best;
                lookPlayer(*player, nullptr, &best);
                settle(best);
            } catch (...) { planAt = {}; }
            if (!overAnvil && decide(Event::Opening, standing()) == Act::FromHand) {
                remember();
                adopt(held, Where::Hand);
                replaced = true;
            }
        }
        if (planItem.use && !replaced) planIcon = enchantedCopy(stackOf(planItem.id), planItem.base);
    } else if (held.present) {
        // Without one: the main hand's item when it can be enchanted, else the kind left last.
        int const slot = kinds[static_cast<size_t>(held.kind)].slot;
        if (slot != chosenSlot) { remember(); wanted.clear(); chosenSlot = slot; }
        if (held.stateKnown) take(held, Where::Hand); else planItem.use = false;
    } else {
        planItem.use = false;
        if (chosenKind() < 0) { wanted.clear(); chosenSlot = kinds.front().slot; }
    }
    rebuild();
    return true;
}
void close() {
    anvilOpened = false;
    overAnvil = false;
    if (!opened) return;
    remember();
    dropStacks();
    shown = {};
}
View const& view() { return shown; }
void pickKind(int index) {
    if (!opened || index < 0 || index >= static_cast<int>(kinds.size())) return;
    int const slot = kinds[static_cast<size_t>(index)].slot;
    if (slot == chosenSlot) {
        // The plan's item's own kind: the same item from fresh, keeping what it carries as wanted.
        if (!usingItem(index)) return;
        beforeEdit();
        release(wanted, planItem.base, kinds[static_cast<size_t>(index)].offers);
    } else {
        remember();
        wanted.clear();
        chosenSlot = slot;
    }
    planItem.use = false;
    planAt = {};
    rebuild();
}
namespace {
void pickItem(Held const& item) {
    if (!opened || !item.present || !item.stateKnown) return;
    adopt(item, &item == &slotItem ? Where::Slot : Where::Hand);
    rebuild();
}
}
void pickHeld() { pickItem(held); }
void pickSlot() { pickItem(slotItem); }
Change toggleRow(int row) {
    if (!opened || row < 0 || row >= static_cast<int>(shown.rows.size())) return Change::Blocked;
    beforeEdit();
    if (row >= static_cast<int>(shown.rows.size())) return Change::Blocked;
    int const kind = chosenKind();
    if (kind < 0) return Change::Blocked;
    auto const& offers = kinds[static_cast<size_t>(kind)].offers;
    int const type = shown.rows[static_cast<size_t>(row)].type;
    auto offer = std::ranges::find_if(offers, [&](Offer const& o) { return o.type == type; });
    if (offer == offers.end()) return Change::Fixed;
    auto change = toggle(wanted, *offer, usingItem(kind) ? planItem.base : std::vector<Enchantment>{}, conflicts);
    rebuild();
    return change;
}
void stepRow(int row, int delta) {
    if (!opened || row < 0 || row >= static_cast<int>(shown.rows.size())) return;
    beforeEdit();
    if (row >= static_cast<int>(shown.rows.size())) return;
    int const kind = chosenKind();
    if (kind < 0) return;
    auto const& offers = kinds[static_cast<size_t>(kind)].offers;
    int const type = shown.rows[static_cast<size_t>(row)].type;
    auto offer = std::ranges::find_if(offers, [&](Offer const& o) { return o.type == type; });
    bool const raising = usingItem(kind) && kinds[static_cast<size_t>(kind)].slot != bookSlot;
    if (offer != offers.end() && step(wanted, *offer, delta, raising ? levelOf(planItem.base, type) : 0)) rebuild();
}
void setRowLevel(int row, int level) {
    for (int guard = 0; guard < 16 && row >= 0 && row < static_cast<int>(shown.rows.size()); ++guard) {
        int const now = shown.rows[static_cast<size_t>(row)].level;
        if (now == level) return;
        stepRow(row, level > now ? 1 : -1);
        if (shown.rows[static_cast<size_t>(row)].level == now) return; // the rules stop it here
    }
}
void setAllHighest() {
    int const kind = chosenKind();
    if (!opened || kind < 0) return;
    beforeEdit();
    auto all = allHighest(kinds[static_cast<size_t>(kind)].offers, usingItem(kind) ? planItem.base : std::vector<Enchantment>{}, conflicts);
    // A held book's own enchantments are not raised.
    if (usingItem(kind) && kinds[static_cast<size_t>(kind)].slot == bookSlot)
        std::erase_if(all, [&](Enchantment const& e) { return has(planItem.base, e.type); });
    if (all == wanted) return;
    remember();
    wanted = std::move(all);
    rebuild();
}
void restoreLast() {
    auto last = lastBySlot.find(chosenSlot);
    if (!opened || last == lastBySlot.end()) return;
    auto previous = last->second;
    beforeEdit();
    if (previous == wanted) return;
    remember();
    wanted = std::move(previous);
    rebuild();
}
void clearWanted() {
    if (!opened || wanted.empty()) return;
    beforeEdit();
    remember();
    wanted.clear();
    rebuild();
}
void flipGoal() {
    // The other goal orders the steps otherwise: an item midway is planned from what it carries.
    beforeEdit();
    goal = goal == Goal::FewestLevels ? Goal::LeastPriorWork : Goal::FewestLevels;
    if (opened) rebuild();
}
int anvilPress(bool left, bool down) {
    std::scoped_lock lock(pressLock);
    if (!left) return 0;
    if (!down) {
        pendingRelease = true;
        return std::exchange(pressSwallow, false) ? 1 : 0;
    }
    pressSwallow = false;
    auto const& state = pressState;
    // What a frame drew a moment ago: the panels are gone or moved otherwise.
    if (!state.live || std::chrono::steady_clock::now() - state.at > std::chrono::milliseconds(300)) return 0;
    float const x = state.pointerX, y = state.pointerY;
    if (state.change.has(x, y)) { pressSwallow = true; return 2; }
    if (state.steps.usable()) {
        if (state.goalLive && state.steps.hit(x, y) == ui::EnchantStepsLayout::Zone::Goal) {
            Pending press;
            press.goal = true;
            pendingPresses.push_back(press);
            pressSwallow = true;
            return 1;
        }
        if (state.steps.rows.onScrollbar(x, y)) {
            Pending press;
            press.stepsScrollbar = true;
            press.y = y;
            pendingPresses.push_back(press);
            pressSwallow = true;
            return 1;
        }
    }
    if (state.panel.has(x, y)) {
        Pending press;
        press.y = y;
        if (state.choose.rows.onScrollbar(x, y)) press.scrollbar = true;
        else {
            press.hit = state.choose.hit(x, y);
            press.level = press.hit.zone == ui::EnchantLayout::Zone::Row && state.choose.onLevel(x);
        }
        pendingPresses.push_back(press);
        pressSwallow = true;
        return 1;
    }
    if (state.typing) {
        Pending press;
        press.outside = true;
        pendingPresses.push_back(press);
    }
    return 0;
}
bool anvilKey(int code, bool down) {
    // The modifier keys stay the game's.
    if (code == 0x10 || code == 0x11 || code == 0x12 || (code >= 0xA0 && code <= 0xA5)) return false;
    std::scoped_lock lock(pressLock);
    bool const typing = pressState.typing && std::chrono::steady_clock::now() - pressState.at <= std::chrono::milliseconds(300);
    // Decided at the key's press (KeptPresses): one held since before the typing began stays the game's.
    bool first = false;
    if (!keptKeys.decide(code, down, typing, &first)) return false;
    // Digits and Backspace repeat while held; ending the typing happens once.
    if (down && typing && (first || (code != 0x1B && code != 0x0D && code != 0x09)) && pendingKeys.size() < 64) pendingKeys.push_back(code);
    return true;
}
bool anvilTyping() {
    std::scoped_lock lock(pressLock);
    return pressState.typing && std::chrono::steady_clock::now() - pressState.at <= std::chrono::milliseconds(300);
}
void anvilFocusLost() {
    std::scoped_lock lock(pressLock);
    keptKeys = {};
    pendingKeys.clear();
    dropTyping = true;
}
bool anvilWheel(int rows) {
    std::scoped_lock lock(pressLock);
    auto const& state = pressState;
    if (!state.live || std::chrono::steady_clock::now() - state.at > std::chrono::milliseconds(300)) return false;
    float const x = state.pointerX, y = state.pointerY;
    if (state.panel.has(x, y)) { pendingWheel += rows; return true; }
    auto const& steps = state.steps;
    if (steps.usable() && x >= steps.left && x < steps.left + steps.width && y >= steps.top && y < steps.bottom) {
        pendingStepsWheel += rows;
        return true;
    }
    return false;
}
void followInventory(IClientInstance& client) {
    std::vector<unsigned> raw;
    int level = -1;
    bool creative = creativeNow;
    try {
        if (auto* player = client.getLocalPlayer()) {
            creative = player->isCreative();
            if (auto const* attribute = player->getAttribute(Player::LEVEL()).mPtr) level = static_cast<int>(attribute->mCurrentValue);
            // Twice when the item had left the plan's steps and the plan was made again from it.
            for (int pass = 0; pass < 2; ++pass) {
                raw.clear();
                Locating best;
                lookPlayer(*player, &raw, opened ? &best : nullptr);
                if (!opened) break;
                settle(best);
                if (!onFrame()) break;
            }
        }
    } catch (...) { raw.clear(); }
    makeInfo(raw, level, creative);
}
StepsInfo const& steps() { return info; }
std::string takeNotice() { return std::exchange(notice, {}); }
ItemStack const* stepItemIcon(int number, bool enchanted) {
    if (!active.valid) return nullptr;
    ensureStepIcons();
    return enchanted ? pooled(anvilGlints, anvilItemGlint, number) : pooled(anvilItems, anvilItemIcon, number);
}
ItemStack const* stepBookIcon(int number) {
    if (!active.valid) return nullptr;
    ensureStepIcons();
    return pooled(anvilBooks, anvilBookIcon, number);
}
ItemStack const* kindIcon(int index) {
    if (index < 0 || index >= static_cast<int>(kinds.size()) || kinds[static_cast<size_t>(index)].icon.isNull()) return nullptr;
    return &kinds[static_cast<size_t>(index)].icon;
}
ItemStack const* itemIcon() {
    int const kind = chosenKind();
    if (kind < 0) return nullptr;
    // The item as it is now where it was found, so it shows what it has taken on; else as it was.
    if (usingItem(kind) && planAt.live.present && !planAt.live.icon.isNull()) return &planAt.live.icon;
    if (usingItem(kind) && !planIcon.isNull()) return &planIcon;
    return kindIcon(kind);
}
ItemStack const* heldIcon() { return held.present && !held.icon.isNull() ? &held.icon : nullptr; }
ItemStack const* slotIcon() { return slotItem.present && !slotItem.icon.isNull() ? &slotItem.icon : nullptr; }
ItemStack const* bookIcon() { return book.isNull() ? nullptr : &book; }
ItemStack const* itemIcon(int number) {
    auto const* source = itemIcon();
    return source ? pooled(screenItems, *source, number) : nullptr;
}

bool start() {
    auto& bus = ll::event::EventBus::getInstance();
    renderListener = bus.emplaceListener<ll::event::AfterUIRenderEvent>([](auto& event) { try { drawBeside(event); } catch (...) {} });
    enterListener = bus.emplaceListener<ll::event::BeforeUIRenderEvent>([](auto& event) { try { enterScreen(event); } catch (...) {} });
    try { capabilities::attachHook<EnchantOrderTooltipPainter>(tooltipHookInstalled, {capabilities::Id::EnchantOrder}); } catch (...) {}
    if (!tooltipHookInstalled)
        try { Runtime::instance().self().getLogger().warn("Enchantment order cannot hook the tooltip renderer; its panels draw after the anvil screen"); } catch (...) {}

    exitListener = bus.emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { dropStacks(); shown = {}; });
    return true;
}
void stop() {
    auto& bus = ll::event::EventBus::getInstance();
    capabilities::detachHook<EnchantOrderTooltipPainter>(tooltipHookInstalled, {capabilities::Id::EnchantOrder});

    for (auto* listener : {&renderListener, &exitListener, &enterListener})
        if (*listener) { bus.removeListener(*listener); listener->reset(); }
    endAnvil();
    dropStacks();
    shown = {};
    active = {};
}
}
