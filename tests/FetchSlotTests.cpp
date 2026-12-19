#include "features/inventory/FetchSlot.h"
#include "features/inventory/HandPick.h"
#include "features/inventory/PickConfirm.h"
#include "ui/SettingsRows.h"
#include <cstddef>
void check(bool, char const*);
void fetchSlotTests() {
    using lamium::inventory::fetchSlot;
    check(fetchSlot(3, 0, std::nullopt) == 3, "by default a fetch goes to the selected slot");
    check(fetchSlot(3, 1, std::nullopt) == 0 && fetchSlot(3, 9, std::nullopt) == 8, "a fixed slot 1-9 is hotbar index 0-8");
    check(fetchSlot(3, 4, std::nullopt) == 3, "a fixed slot that is selected stays selected");
    check(fetchSlot(3, 9, 8) == 3, "Fake Offhand's slot is never a fetch destination; the selected slot is used");
    check(fetchSlot(3, 9, 7) == 8, "another Fake Offhand slot does not matter");
    check(fetchSlot(3, 12, std::nullopt) == 3 && fetchSlot(3, -1, std::nullopt) == 3, "an invalid setting means the selected slot");
    // The settings screen warns about a fetch slot that is Fake Offhand's slot.
    lamium::Settings value;
    value.inventory.toolSwitch = value.inventory.toolSwitchInventory = true;
    value.inventory.fakeOffhand = true;
    value.inventory.fakeOffhandSlot = 9;
    value.inventory.toolSwitchSlot = 9;
    using lamium::ui::optionWarning;
    check(optionWarning("inventory.toolSwitchSlot", value) && optionWarning("inventory.fakeOffhandSlot", value)
        && !optionWarning("inventory.weaponSwitchSlot", value), "both colliding rows warn, the other does not");
    value.inventory.fakeOffhand = false;
    check(!optionWarning("inventory.toolSwitchSlot", value), "no warning while Fake Offhand is off");
    value.inventory.fakeOffhand = true;
    value.inventory.toolSwitchInventory = false;
    check(!optionWarning("inventory.toolSwitchSlot", value), "no warning while the fetch is off");
    // L-263: where a ghost's block is picked from.
    using lamium::inventory::HandPick;
    using lamium::inventory::HandSlots;
    using lamium::inventory::pickFor;
    HandSlots slots{};
    auto hold = [&slots](int slot, char const* name, short aux = 0) {
        slots[static_cast<size_t>(slot)].name = name;
        slots[static_cast<size_t>(slot)].aux = aux;
    };
    hold(2, "minecraft:stone");
    hold(5, "minecraft:stone");
    hold(20, "minecraft:glass");
    check(pickFor(slots, 5, "minecraft:stone", 0).kind == HandPick::Select && pickFor(slots, 5, "minecraft:stone", 0).slot == 5,
          "the selected slot wins when it holds the block");
    check(pickFor(slots, 0, "minecraft:stone", 0).slot == 2, "otherwise the first hotbar slot holding it is selected");
    auto swap = pickFor(slots, 0, "minecraft:glass", 0);
    check(swap.kind == HandPick::Swap && swap.slot == 20, "from the inventory it is swapped into the hand");
    check(pickFor(slots, 0, "minecraft:dirt", 0).kind == HandPick::None && pickFor(slots, 0, "", 0).kind == HandPick::None
              && pickFor(slots, 9, "minecraft:stone", 0).kind == HandPick::None,
          "nothing when it is not carried or no hotbar slot is selected");
    // L-273: a variant shares the item name, so the data value has to match
    // as well or the pick selects or swaps a different variant.
    HandSlots variants{};
    variants[1] = {"minecraft:skull", 0};        // skeleton
    variants[4] = {"minecraft:monster_egg", 0};  // stone
    variants[13] = {"minecraft:skull", 1};       // wither skeleton
    struct AuxCase {
        int selected;
        char const* item;
        short aux;
        HandPick::Kind kind;
        int slot;
        char const* why;
    };
    AuxCase const auxCases[] = {
        {0, "minecraft:skull", 1, HandPick::Swap, 13, "another variant is swapped, never the one in the hotbar"},
        {1, "minecraft:skull", 0, HandPick::Select, 1, "the variant already in the selected slot is kept"},
        {0, "minecraft:skull", 2, HandPick::None, -1, "a variant that is not carried is nothing"},
        {0, "minecraft:monster_egg", 1, HandPick::None, -1, "a name carried only in another variant is nothing"},
        {0, "minecraft:monster_egg", 0, HandPick::Select, 4, "the carried variant is selected"},
    };
    for (auto const& item : auxCases) {
        auto pick = pickFor(variants, item.selected, item.item, item.aux);
        check(pick.kind == item.kind && pick.slot == item.slot, item.why);
    }
    using lamium::inventory::creativeSlotFor;
    check(creativeSlotFor(slots, 4) == 4, "creative: an empty selected slot takes the block");
    check(creativeSlotFor(slots, 2) == 0, "creative: else the first empty hotbar slot");
    HandSlots full{};
    for (int slot = 0; slot < 9; ++slot) full[static_cast<size_t>(slot)].name = "minecraft:dirt";
    check(creativeSlotFor(full, 3) == 3 && creativeSlotFor(full, 9) == -1,
          "creative: a full hotbar replaces the selected slot; nothing without a selected hotbar slot");
    // L-274: a pick is confirmed from the slot on a later frame, not from the
    // transaction being sent.
    using lamium::inventory::PickPending;
    using lamium::inventory::pickConfirmFrames;
    using lamium::inventory::pickConfirmed;
    struct ConfirmCase {
        char const* held;
        short heldAux;
        char const* wanted;
        short wantedAux;
        bool confirmed;
        char const* why;
    };
    ConfirmCase const confirmCases[] = {
        {"minecraft:skull", 1, "minecraft:skull", 1, true, "the asked item and its variant confirm"},
        {"minecraft:skull", 0, "minecraft:skull", 1, false, "another variant of the same name does not confirm"},
        {"minecraft:stone", 0, "minecraft:skull", 0, false, "another item does not confirm"},
        {"", 0, "minecraft:skull", 0, false, "a slot the server left empty does not confirm"},
        {"minecraft:stone", 0, "", 0, false, "a pick without an item does not confirm"},
    };
    for (auto const& item : confirmCases) check(pickConfirmed(item.held, item.heldAux, item.wanted, item.wantedAux) == item.confirmed, item.why);

    PickPending pending;
    check(!pending.waiting() && !pending.due(1000), "no pick waits at first");
    pending = PickPending{3, 100, "minecraft:skull", 1};
    check(pending.waiting(), "a sent pick waits for its read");
    check(!pending.due(101), "the frame after the pick is too early for the server's answer");
    check(!pending.due(100 + pickConfirmFrames - 1), "one frame before the wait ends is still too early");
    check(pending.due(100 + pickConfirmFrames), "the pick is read once the wait is over");
    check(pending.due(100 + pickConfirmFrames + 5), "and it stays due if a frame was missed");
    pending.slot = -1;
    check(!pending.due(1000), "a pick without a slot is never due");
    pending = PickPending{3, 100, "", 0};
    check(!pending.due(1000), "a pick without an item is never due");
    PickPending cleared{3, 100, "minecraft:skull", 1};
    cleared.clear();
    check(!cleared.waiting() && !cleared.due(1000), "clearing forgets the pick");

    // L-496: the creative list's aux decides whether a name's aux is a
    // variant or a legacy quirk (a dropper is listed under its facing aux
    // 3 while asItemInstance and a crafted stack say 0).
    using lamium::inventory::CreativeAuxChoice;
    using lamium::inventory::creativeAuxChoice;
    {
        auto empty = creativeAuxChoice({}, 0);
        check(!empty.listed && empty.giveAux == 0 && empty.matchAux == 0, "not listed: the wanted aux stands");
        short const single[] = {3};
        auto dropper = creativeAuxChoice(single, 0);
        check(dropper.listed && dropper.giveAux == 3 && dropper.matchAux == -1,
              "L-496: one listed aux is no variant: any carried dropper matches, the give asks aux 3");
        short const repeated[] = {0, 0};
        auto rep = creativeAuxChoice(repeated, 0);
        check(rep.listed && rep.giveAux == 0 && rep.matchAux == -1, "the same aux listed twice is still one");
        short const multi[] = {0, 1, 2, 3};
        auto variant = creativeAuxChoice(multi, 1);
        check(variant.listed && variant.giveAux == 1 && variant.matchAux == 1, "a listed variant is matched by its aux");
        auto missing = creativeAuxChoice(multi, 9);
        check(!missing.listed && missing.giveAux == 9 && missing.matchAux == 9,
              "an unlisted variant aux is not given or matched");
    }
    // A stack carried under any aux counts when matchAux is -1.
    HandSlots droppers{};
    droppers[6] = {"minecraft:dropper", 3}; // grabbed from the creative inventory
    check(pickFor(droppers, 6, "minecraft:dropper", -1).kind == HandPick::Select
              && pickFor(droppers, 6, "minecraft:dropper", -1).slot == 6,
          "L-496: a creative dropper's facing aux still counts as carried");
    HandSlots crafted{};
    crafted[2] = {"minecraft:dropper", 0}; // crafted and moved in survival
    auto picked = pickFor(crafted, 0, "minecraft:dropper", -1);
    check(picked.kind == HandPick::Select && picked.slot == 2, "L-496: a crafted dropper counts too");
    check(pickFor(droppers, 6, "minecraft:dropper", 0).kind == HandPick::None,
          "L-496: the old exact aux would have missed the carried dropper");
    check(pickConfirmed("minecraft:dropper", 3, "minecraft:dropper", -1)
              && pickConfirmed("minecraft:dropper", 0, "minecraft:dropper", -1),
          "L-496: the pick confirms a dropper under any aux");
    check(!pickConfirmed("minecraft:skull", 0, "minecraft:skull", 1),
          "L-496: a variant's aux still decides the confirm");
}
