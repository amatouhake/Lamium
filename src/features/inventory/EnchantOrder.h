#pragma once
#include "features/inventory/EnchantPlan.h"
#include <algorithm>
#include <bit>
#include <optional>
#include <span>
#include <utility>
#include <vector>

// L-170: what the enchantment order screen edits, without game types. The
// item is input 0 of the planner and wanted[i] is input i + 1.
namespace lamium::inventory::enchantOrder {
using enchantPlan::Enchantment;
inline constexpr int maxBooks = enchantPlan::maxInputs - 1;

// An enchantment that goes on the chosen item.
struct Offer {
    int type = 0, maxLevel = 1, frequency = 0;
    bool curse = false;
    int reach = 0; // how many kinds of item it goes on; fewer is more particular
};
// Pairs the game calls incompatible, in either order.
struct Conflicts {
    std::vector<std::pair<int, int>> pairs;
    bool between(int a, int b) const {
        return std::ranges::any_of(pairs, [&](auto const& p) { return (p.first == a && p.second == b) || (p.first == b && p.second == a); });
    }
};
inline bool has(std::span<Enchantment const> list, int type) {
    return std::ranges::any_of(list, [&](Enchantment const& e) { return e.type == type; });
}
// The level of `type` in the list, or 0.
inline int levelOf(std::span<Enchantment const> list, int type) {
    auto found = std::ranges::find_if(list, [&](Enchantment const& e) { return e.type == type; });
    return found == list.end() ? 0 : found->level;
}
// The same enchantments at the same levels, in any order.
inline bool sameSet(std::span<Enchantment const> a, std::span<Enchantment const> b) {
    return a.size() == b.size() && std::ranges::all_of(a, [&](Enchantment const& e) { return levelOf(b, e.type) == e.level; });
}
// The enchantment already on the item or wanted that keeps `type` off, or -1.
inline int blocker(int type, std::span<Enchantment const> base, std::span<Enchantment const> wanted, Conflicts const& conflicts) {
    for (auto list : {base, wanted})
        for (auto const& e : list)
            if (e.type != type && conflicts.between(e.type, type)) return e.type;
    return -1;
}
// The game's order with each enchantment moved next to the ones it excludes
// (the four protections together), curses last.
inline std::vector<Offer> grouped(std::span<Offer const> offers, Conflicts const& conflicts) {
    std::vector<Offer> out;
    for (bool curses : {false, true})
        for (auto const& offer : offers) {
            if (offer.curse != curses) continue;
            auto at = out.end();
            for (auto it = out.begin(); it != out.end(); ++it)
                if (it->curse == curses && conflicts.between(it->type, offer.type)) at = it + 1;
            out.insert(at, offer);
        }
    return out;
}
enum class Change { Added, Removed, Fixed, Blocked, Full };
// Turns an offered enchantment on at its highest level, or off.
inline Change toggle(std::vector<Enchantment>& wanted, Offer const& offer, std::span<Enchantment const> base, Conflicts const& conflicts) {
    if (has(base, offer.type)) return Change::Fixed;
    if (auto found = std::ranges::find_if(wanted, [&](Enchantment const& e) { return e.type == offer.type; }); found != wanted.end()) {
        wanted.erase(found);
        return Change::Removed;
    }
    if (blocker(offer.type, base, wanted, conflicts) >= 0) return Change::Blocked;
    if (static_cast<int>(wanted.size()) >= maxBooks) return Change::Full;
    wanted.push_back({offer.type, std::max(1, offer.maxLevel)});
    return Change::Added;
}
// One level up or down. Going below 1 turns the enchantment off, so the
// level buttons are enough to drop one; above the highest nothing happens.
// `carried` is the level the item already has: a level above it is a wanted
// book that raises it, and coming back down to it drops that book. False
// when nothing changed.
inline bool step(std::vector<Enchantment>& wanted, Offer const& offer, int delta, int carried = 0) {
    int const highest = std::max(1, offer.maxLevel);
    for (auto it = wanted.begin(); it != wanted.end(); ++it) {
        if (it->type != offer.type) continue;
        if (it->level + delta <= carried) { wanted.erase(it); return true; }
        int const next = std::min(it->level + delta, highest);
        return std::exchange(it->level, next) != next;
    }
    if (carried < 1 || delta < 1 || carried >= highest || static_cast<int>(wanted.size()) >= maxBooks) return false;
    wanted.push_back({offer.type, std::min(carried + delta, highest)});
    return true;
}
// Every offered enchantment at its highest level, without curses. Of a group
// that excludes each other one is taken: the most common in the game's own
// weights, then the most particular to the item, then the first.
inline std::vector<Enchantment> allHighest(std::span<Offer const> offers, std::span<Enchantment const> base, Conflicts const& conflicts) {
    // What the item carries below its highest level is raised to it.
    std::vector<Offer const*> order;
    for (auto const& offer : offers)
        if (!offer.curse && levelOf(base, offer.type) < std::max(1, offer.maxLevel) && blocker(offer.type, base, {}, conflicts) < 0)
            order.push_back(&offer);
    std::ranges::stable_sort(order, [](Offer const* a, Offer const* b) {
        return a->frequency != b->frequency ? a->frequency > b->frequency : a->reach < b->reach;
    });
    std::vector<int> taken;
    for (auto const* offer : order) {
        if (static_cast<int>(taken.size()) >= maxBooks) break;
        if (std::ranges::none_of(taken, [&](int type) { return conflicts.between(type, offer->type); })) taken.push_back(offer->type);
    }
    std::vector<Enchantment> out;
    for (auto const& offer : offers)
        if (std::ranges::find(taken, offer.type) != taken.end()) out.push_back({offer.type, std::max(1, offer.maxLevel)});
    return out;
}
// What is still offered, not on the item and not blocked by it; a kind
// change or another held item can leave stale entries behind.
inline void prune(std::vector<Enchantment>& wanted, std::span<Offer const> offers, std::span<Enchantment const> base, Conflicts const& conflicts) {
    std::erase_if(wanted, [&](Enchantment const& e) {
        auto offer = std::ranges::find_if(offers, [&](Offer const& o) { return o.type == e.type; });
        return offer == offers.end() || e.level < 1 || e.level > offer->maxLevel || e.level <= levelOf(base, e.type)
            || blocker(e.type, base, {}, conflicts) >= 0;
    });
}
// Leaving the held item's state: what it carries becomes wanted, ahead of
// the rest, so the plan turns into "this item from fresh" and nothing chosen
// is lost. Levels above the offered highest are lowered to it.
inline void release(std::vector<Enchantment>& wanted, std::span<Enchantment const> base, std::span<Offer const> offers) {
    std::vector<Enchantment> out;
    for (auto const& e : base) {
        auto offer = std::ranges::find_if(offers, [&](Offer const& o) { return o.type == e.type; });
        // A level it was being raised to is kept.
        int const level = std::max(e.level, levelOf(wanted, e.type));
        if (offer != offers.end() && level >= 1) out.push_back({e.type, std::min(level, std::max(1, offer->maxLevel))});
    }
    for (auto const& e : wanted)
        if (!has(out, e.type)) out.push_back(e);
    if (static_cast<int>(out.size()) > maxBooks) out.resize(static_cast<size_t>(maxBooks));
    wanted = std::move(out);
}
// The planner's inputs: the item with its earlier anvil uses when there is
// one (a plan of books alone has none), then a fresh book per wanted
// enchantment. Nothing when a frequency is not one the cost rule covers.
// A held enchanted book is input 0 as well, but with a value: unlike an item
// it may be the sacrificed side.
// `base` is what the item carries: a wanted level above it is charged the
// difference when the book reaches the item.
inline std::optional<std::vector<enchantPlan::Input>> inputs(std::span<Enchantment const> wanted, std::span<Offer const> offers, int itemWork,
    bool withItem = true, std::optional<int> bookValue = std::nullopt, std::span<Enchantment const> base = {}) {
    std::vector<enchantPlan::Input> out;
    if (withItem) out.push_back({bookValue.value_or(0), std::max(0, itemWork), !bookValue});
    for (auto const& e : wanted) {
        auto offer = std::ranges::find_if(offers, [&](Offer const& o) { return o.type == e.type; });
        if (offer == offers.end()) return std::nullopt;
        auto const cost = enchantPlan::levelCost(offer->frequency, true);
        if (!cost) return std::nullopt;
        int const carried = withItem && !bookValue ? std::min(levelOf(base, e.type), e.level) : 0;
        out.push_back({e.level * *cost, 0, false, carried > 0 ? (e.level - carried) * *cost : -1});
    }
    return out;
}
// A finished item at hand (a stack holding every input) says the plan is
// done. But with another item of the plan at hand that is not finished, the
// player is making a second one, so the finished ones are left out.
// And a stack the plan never makes (an item finished earlier with some of
// these enchantments, a book merged another way) is not a part of it: only
// the inputs and the steps' results count.
inline std::vector<unsigned> progress(std::span<unsigned const> stacks, enchantPlan::Plan const& plan) {
    std::vector<unsigned> out(stacks.begin(), stacks.end());
    if (plan.steps.empty()) return out;
    std::erase_if(out, [&](unsigned mask) {
        return std::popcount(mask) != 1
            && std::ranges::none_of(plan.steps, [&](enchantPlan::Step const& step) { return (step.target | step.sacrifice) == mask; });
    });
    unsigned const full = plan.steps.back().target | plan.steps.back().sacrifice;
    if ((full & 1u) && std::ranges::any_of(out, [&](unsigned mask) { return (mask & 1u) && mask != full; }))
        std::erase(out, full);
    return out;
}
// ---- Whose plan it is and where its item stands (L-443) ----
// The plan's item as a stack at hand: as the plan was made from it, at a step's result, finished, or in a
// state the plan never makes (joined in another order). `mask`: the stack as planner inputs.
enum class Stage { Away, Untouched, Progressed, Finished, OffPlan };
inline Stage stageOf(enchantPlan::Plan const& plan, unsigned mask) {
    if (!(mask & 1u)) return Stage::Away;
    if (mask == 1u) return Stage::Untouched;
    if (plan.steps.empty()) return Stage::OffPlan;
    if (mask == (plan.steps.back().target | plan.steps.back().sacrifice)) return Stage::Finished;
    return std::ranges::any_of(plan.steps, [&](enchantPlan::Step const& step) { return (step.target | step.sacrifice) == mask; })
        ? Stage::Progressed : Stage::OffPlan;
}
// Where it is, nearest first. `None`: the plan is of a kind and has no item of its own.
enum class Where { None, Slot, Hand, Inventory, Worn, Away };
// Of two stacks that are the plan's item, the one spoken of: one still worked on before a finished one, a
// stage of the plan before another state, then the nearer place.
inline bool nearer(Stage a, Where at, Stage b, Where bt) {
    auto rank = [](Stage s) { return s == Stage::Untouched || s == Stage::Progressed ? 0 : s == Stage::Finished ? 1 : 2; };
    return rank(a) != rank(b) ? rank(a) < rank(b) : at < bt;
}
// When a plan changes by itself. A plan otherwise gives way only to a press.
enum class PlanOf { None, Kind, Item }; // nothing wanted yet; a fresh item of a kind; an item as it was
// What the main hand or the anvil's left slot holds: nothing to plan from; a part of the plan (its item, one
// of its books); another item of the plan's kind (for a kind's plan also a fresh or finished one); another item.
enum class Holds { Nothing, Part, SameKind, Other };
enum class Event { Opening, SlotChanged, Edit, Frame };
// Rebase: the plan starts anew from what its item carries now. FromHand, Adopt: the hand's or the slot's item
// becomes the plan's. Bind: a kind's plan becomes that item's, keeping what is wanted.
enum class Act { Keep, Rebase, FromHand, Adopt, Bind };
struct Standing {
    PlanOf plan = PlanOf::None;
    bool heldBook = false; // the item is an enchanted book, which may end up the sacrificed side: never rebased
    // A kind's plan is never rebased either: any item of the kind carrying some of what is wanted would pull
    // it onto itself (the item just left by "this item from fresh"). It reaches an item through the slot.
    bool finished = false; // every step is done
    Stage item = Stage::Away;
    Holds hand = Holds::Nothing, slot = Holds::Nothing;
};
inline Act decide(Event event, Standing const& s) {
    bool const movable = s.plan == PlanOf::Item && !s.heldBook;
    switch (event) {
    // Joined in another order than the plan's: the plan cannot be followed from there.
    case Event::Frame: return movable && s.item == Stage::OffPlan ? Act::Rebase : Act::Keep;
    // What the item has taken on cannot come off: a change to the rows or the goal counts from there.
    case Event::Edit:
        return movable && (s.item == Stage::Progressed || s.item == Stage::Finished || s.item == Stage::OffPlan) ? Act::Rebase : Act::Keep;
    case Event::Opening:
        if (movable && s.item == Stage::OffPlan) return Act::Rebase;
        return s.plan == PlanOf::Item && s.item == Stage::Away && (s.hand == Holds::SameKind || s.hand == Holds::Other) ? Act::FromHand
            : Act::Keep;
    case Event::SlotChanged:
        if (s.slot == Holds::Nothing) return Act::Keep;
        // A finished plan is as good as none: also the finished item itself, put back to take more.
        if (s.plan == PlanOf::None || s.finished) return Act::Adopt;
        return s.plan == PlanOf::Kind && s.slot == Holds::SameKind ? Act::Bind : Act::Keep;
    }
    return Act::Keep;
}
// What a book costs as the sacrificed side: its levels at the book rate.
// Nothing when an enchantment on it is not offered or has an unknown rate.
inline std::optional<int> bookValue(std::span<Enchantment const> on, std::span<Offer const> offers) {
    int value = 0;
    for (auto const& e : on) {
        auto offer = std::ranges::find_if(offers, [&](Offer const& o) { return o.type == e.type; });
        if (offer == offers.end()) return std::nullopt;
        auto const cost = enchantPlan::levelCost(offer->frequency, true);
        if (!cost) return std::nullopt;
        value += e.level * *cost;
    }
    return value;
}
// The anvil list's "Change" button: a row of its own at the bottom, at the right edge.
struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return w > 0 && h > 0 && px >= x && px < x + w && py >= y && py < y + h; }
};
inline constexpr float changeRow = 13, changeHeight = 11;
inline Box changeButton(float left, float top, float width, float height, float textWidth, float pad = 4) {
    float const w = std::clamp(textWidth + 10, 0.f, std::max(0.f, width - 2 * pad));
    return {left + width - pad - w, top + height - pad - changeHeight, w, changeHeight};
}
// A slot's box in a grid of slots laid out row by row from the grid's corner (the game's inventory grids:
// nine columns of 18 units).
inline Box gridSlot(float gridX, float gridY, int index, int columns = 9, float size = 18) {
    if (index < 0 || columns <= 0) return {};
    return {gridX + static_cast<float>(index % columns) * size, gridY + static_cast<float>(index / columns) * size, size, size};
}
// The next step's two stacks among the player's slots, for outlining them: the first slot holding exactly
// the kept side and the first holding exactly the sacrificed side, or -1 where the side is already in its
// anvil slot or not in a slot at all. `slots` are the planner-input masks of the slots, 0 for none.
struct NextStacks { int left = -1, right = -1; };
inline NextStacks nextStacks(enchantPlan::Step const& step, std::span<unsigned const> slots, unsigned inLeft, unsigned inRight) {
    NextStacks out;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (out.left < 0 && inLeft != step.target && slots[i] == step.target) out.left = static_cast<int>(i);
        else if (out.right < 0 && inRight != step.sacrifice && slots[i] == step.sacrifice) out.right = static_cast<int>(i);
    }
    return out;
}
// What the anvil's own slots say about the plan, so a pair can be checked where it is placed. The step they
// are held against is the one the placed pair makes, else the next step.
enum class SlotSay { None, Wanted, Right, Wrong }; // empty and its stack is at hand; holds its stack; holds something else
enum class ResultSay { None, Match, CostDiffers, NotAStep };
struct AnvilSay {
    int step = -1;
    SlotSay left = SlotSay::None, right = SlotSay::None;
    ResultSay result = ResultSay::None;
};
// `leftMask` / `rightMask`: the placed stacks as planner inputs, 0 for a stack that is no part of the plan.
// `leftAtHand` / `rightAtHand`: tells whether a stack holding exactly that side is in a slot or on the pointer.
template <class AtHand>
AnvilSay anvilSay(enchantPlan::Plan const& plan, int next, bool leftFilled, unsigned leftMask, bool rightFilled, unsigned rightMask, int gameCost,
                  AtHand&& atHand) {
    AnvilSay out;
    int const made = leftFilled && rightFilled && leftMask && rightMask ? enchantPlan::stepFor(plan, leftMask, rightMask) : -1;
    out.step = made >= 0 ? made : next;
    if (leftFilled && rightFilled)
        out.result = made < 0 ? ResultSay::NotAStep : gameCost == plan.steps[static_cast<std::size_t>(made)].cost ? ResultSay::Match : ResultSay::CostDiffers;
    if (out.step < 0 || out.step >= static_cast<int>(plan.steps.size())) return out;
    auto const& step = plan.steps[static_cast<std::size_t>(out.step)];
    out.left = leftFilled ? (leftMask == step.target ? SlotSay::Right : SlotSay::Wrong) : atHand(step.target) ? SlotSay::Wanted : SlotSay::None;
    out.right = rightFilled ? (rightMask == step.sacrifice ? SlotSay::Right : SlotSay::Wrong) : atHand(step.sacrifice) ? SlotSay::Wanted : SlotSay::None;
    return out;
}
// Following a plan with what the player carries: a step is done when one
// stack holds everything the step joins. `stacks` are the planner-input
// masks of the stacks at hand (enchantPlan::carried).
inline bool done(enchantPlan::Step const& step, std::span<unsigned const> stacks) {
    unsigned const joined = step.target | step.sacrifice;
    return std::ranges::any_of(stacks, [&](unsigned mask) { return (mask & joined) == joined; });
}
// The first step not done yet, or -1 when the plan is finished.
inline int nextStep(enchantPlan::Plan const& plan, std::span<unsigned const> stacks) {
    for (size_t i = 0; i < plan.steps.size(); ++i)
        if (!done(plan.steps[i], stacks)) return static_cast<int>(i);
    return -1;
}
inline bool atHand(unsigned side, std::span<unsigned const> stacks) {
    return std::ranges::find(stacks, side) != stacks.end();
}
// Where the player stands with a plan, for the steps' side of both screens:
// which steps are done, the next one and whether its two sides are at hand,
// and which of the plan's inputs are held at all (alone or inside a merged
// stack), as a count of materials.
struct Following {
    std::vector<unsigned> stacks; // the stacks that are part of the plan
    std::vector<bool> done;
    int next = -1;
    bool ready = false;
    unsigned held = 0, full = 0;
    int have = 0, need = 0;
    bool lacks(unsigned bit) const { return (full & bit) != 0 && (held & bit) == 0; }
};
inline Following follow(std::span<unsigned const> raw, enchantPlan::Plan const& plan) {
    Following out;
    out.stacks = progress(raw, plan);
    if (plan.steps.empty()) return out;
    out.full = plan.steps.back().target | plan.steps.back().sacrifice;
    for (unsigned mask : out.stacks) out.held |= mask;
    out.held &= out.full;
    out.need = std::popcount(out.full);
    out.have = std::popcount(out.held);
    for (auto const& step : plan.steps) out.done.push_back(done(step, out.stacks));
    out.next = nextStep(plan, out.stacks);
    if (out.next >= 0) {
        auto const& step = plan.steps[static_cast<size_t>(out.next)];
        out.ready = atHand(step.target, out.stacks) && atHand(step.sacrifice, out.stacks);
    }
    return out;
}
}
