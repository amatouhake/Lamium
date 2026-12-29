#pragma once
#include "common/Shared.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace lamium::sharing {
enum class SharedEnd { Done, NotAllowed, Gone, Full, NoFile, NoAnswer };
// The client's copy of what the server keeps of one kind for everyone, waypoints,
// shapes or schematic placements (docs/SHARED-WAYPOINTS.md), and the changes on their way there. Pure;
// SharedLink.cpp sends and receives.
// The player's own change shows at once, over what the server said, and goes
// again when the server refuses it: a name typed or a stepper held would
// otherwise work on values a round trip old.
template <class Thing>
class SharedList {
public:
    using Op = common::SharedOp<Thing>;
    using Request = common::SharedRequest<Thing>;
    using Clock = std::chrono::steady_clock;
    static constexpr auto spacing = std::chrono::milliseconds(300); // The server allows five requests a second, for everything asked.
    static constexpr auto patience = std::chrono::milliseconds(1200);
    static constexpr auto listAgain = std::chrono::seconds(5);
    static constexpr int tries = 5;

    struct Item {
        std::uint64_t id = 0;
        Thing thing;
        std::string by;
        bool deleted = false;
        Clock::time_point deletedAt{};
        bool operator==(Item const&) const = default;
    };
    struct Ended { Op op; SharedEnd end = SharedEnd::Done; };

    // `rest`: an edit goes once it has not changed for so long. A placement is
    // moved a block at a time, and every step would move it on every screen.
    explicit SharedList(Clock::duration rest = {}) : rest(rest) {}
    void reset() {
        entries.clear();
        waiting.clear();
        ended.clear();
        asked.reset();
        unsure.clear();
        listed = false;
        cursor = 0;
        ++changes;
    }
    // The server stopped showing the list, or shows it again. What was being added may be there or not:
    // the list says so once it is here, else one's own would stay on its way for good.
    void restart() {
        auto adds = std::move(unsure);
        auto over = std::move(ended);
        auto const keep = [&](Op& op) { if (op.act == common::SharedAct::Add) adds.push_back(std::move(op)); };
        if (asked) for (auto& op : asked->ops) keep(op);
        for (auto& one : waiting) keep(one.op);
        reset();
        unsure = std::move(adds);
        ended = std::move(over);
    }
    // Rises with every change to what `items` returns.
    std::uint64_t revision() const { return changes; }
    // The whole list has arrived.
    bool complete() const { return listed; }

    void queue(Op op, Clock::time_point now = Clock::now()) {
        ++changes;
        // Typing a name: only the latest text needs to go.
        if (op.act == common::SharedAct::Edit)
            for (auto it = waiting.rbegin(); it != waiting.rend(); ++it) {
                if (it->op.id != op.id) continue;
                if (it->op.act != common::SharedAct::Edit) break;
                it->op.thing = std::move(op.thing);
                it->at = now;
                return;
            }
        waiting.push_back({std::move(op), now});
    }
    // What to send now, if anything. The same request goes again until it is answered.
    std::optional<Request> next(Clock::time_point now) {
        if (asked) {
            if (now - sentAt < patience) return std::nullopt;
            if (sent < tries) {
                ++sent;
                sentAt = now;
                return *asked;
            }
            bool const list = asked->ops.empty();
            auto lost = std::move(asked->ops);
            asked.reset();
            if (list) {
                quietUntil = now + listAgain;
                return std::nullopt;
            }
            for (auto& one : waiting) lost.push_back(std::move(one.op));
            waiting.clear();
            for (auto& op : lost) ended.push_back({std::move(op), SharedEnd::NoAnswer});
            ++changes;
            return std::nullopt;
        }
        if (now - sentAt < spacing || now < quietUntil) return std::nullopt;
        Request request;
        if (!listed) {
            if (cursor == 0) { entries.clear(); ++changes; }
            request.after = cursor;
        } else {
            std::vector<Waiting> later;
            for (auto& one : waiting) {
                bool const behind = std::ranges::any_of(later, [&](Waiting const& before) { return before.op.id == one.op.id; });
                bool const moving = rest > rest.zero() && one.op.act == common::SharedAct::Edit && now - one.at < rest;
                if (behind || moving || request.ops.size() >= common::maxSharedOps) later.push_back(std::move(one));
                else request.ops.push_back(std::move(one.op));
            }
            waiting = std::move(later);
            if (request.ops.empty()) return std::nullopt;
        }
        if (++lastId == 0) ++lastId; // 0 marks what the server says unasked.
        request.id = lastId;
        asked = request;
        sent = 1;
        sentAt = now;
        return request;
    }
    void accept(common::SharedReply<Thing> const& reply, Clock::time_point now) {
        bool const answers = asked && reply.request == asked->id;
        if (reply.request != 0 && !answers) return; // A second answer to a request sent twice.
        for (auto const& entry : reply.entries) take(entry, now);
        ++changes;
        if (!answers) return;
        auto const request = *std::exchange(asked, std::nullopt);
        if (request.ops.empty()) {
            if (!reply.entries.empty()) cursor = reply.entries.back().id;
            listed = !reply.more || reply.entries.empty();
            if (listed)
                for (auto& op : std::exchange(unsure, {})) {
                    bool const there = entries.contains(op.id);
                    ended.push_back({std::move(op), there ? SharedEnd::Done : SharedEnd::NoAnswer});
                }
            return;
        }
        for (std::size_t i = 0; i < request.ops.size(); ++i)
            ended.push_back({request.ops[i], i < reply.outcomes.size() ? endOf(reply.outcomes[i]) : SharedEnd::NoAnswer});
    }
    // The changes that came to an end since the last call, in order.
    std::vector<Ended> takeEnded() { return std::exchange(ended, {}); }
    bool busyWith(std::uint64_t id) const {
        auto const names = [&](Op const& op) { return op.id == id; };
        return std::ranges::any_of(waiting, names, &Waiting::op) || (asked && std::ranges::any_of(asked->ops, names));
    }
    // Those here and those deleted lately, with the player's own changes in them.
    std::vector<Item> items(Clock::time_point now) const {
        auto shown = entries;
        if (asked) for (auto const& op : asked->ops) foresee(shown, op, now);
        for (auto const& one : waiting) foresee(shown, one.op, now);
        std::vector<Item> out;
        out.reserve(shown.size());
        for (auto& [id, item] : shown) out.push_back(std::move(item));
        return out;
    }
private:
    std::map<std::uint64_t, Item> entries;
    struct Waiting { Op op; Clock::time_point at; }; // At: when it last changed
    std::vector<Waiting> waiting;
    std::vector<Op> unsure; // Adds of before `restart`
    Clock::duration rest;
    std::optional<Request> asked;
    std::vector<Ended> ended;
    Clock::time_point sentAt{}, quietUntil{};
    std::uint64_t cursor = 0, changes = 0;
    std::uint32_t lastId = 0;
    int sent = 0;
    bool listed = false;

    static SharedEnd endOf(common::SharedOutcome outcome) {
        switch (outcome) {
        case common::SharedOutcome::Done: return SharedEnd::Done;
        case common::SharedOutcome::NotAllowed: return SharedEnd::NotAllowed;
        case common::SharedOutcome::Full: return SharedEnd::Full;
        case common::SharedOutcome::NoFile: return SharedEnd::NoFile;
        default: return SharedEnd::Gone;
        }
    }
    void take(common::SharedEntry<Thing> const& entry, Clock::time_point now) {
        if (entry.state == common::SharedState::Gone) { entries.erase(entry.id); return; }
        // A server's word is bounded too.
        if (!entries.contains(entry.id) && entries.size() >= 2 * (Thing::most + Thing::mostDeleted)) return;
        entries[entry.id] = {entry.id, entry.thing, entry.by, entry.state == common::SharedState::Deleted,
                             now - std::chrono::seconds(entry.deletedAgo)};
    }
    // Shows a change as if it were done. A new one is not shown: it is still among the player's own.
    static void foresee(std::map<std::uint64_t, Item>& shown, Op const& op, Clock::time_point now) {
        auto const at = shown.find(op.id);
        if (at == shown.end()) return;
        auto& item = at->second;
        switch (op.act) {
        case common::SharedAct::Edit: if (!item.deleted) item.thing = op.thing; break;
        case common::SharedAct::Delete:
            if (!item.deleted) item.deletedAt = now;
            item.deleted = true;
            break;
        case common::SharedAct::Restore: item.deleted = false; break;
        case common::SharedAct::Forget: if (item.deleted) shown.erase(at); break;
        default: break;
        }
    }
};
// One's own being moved to the server: it stays among one's own, under its own
// id, until the server has it.
class Moves {
    std::map<std::uint64_t, std::uint64_t> moving, moved; // Own id to shared id
    std::set<std::uint64_t> asked; // Own ids whose Add the list has: it says what became of them
public:
    bool underWay(std::uint64_t own) const { return moving.contains(own); }
    void begin(std::uint64_t own, std::uint64_t shared) {
        moving[own] = shared;
        asked.erase(own);
    }
    void ask(std::uint64_t own) { if (underWay(own)) asked.insert(own); }
    bool isAsked(std::uint64_t own) const { return asked.contains(own); }
    // Nobody will say what became of these. One asked for may be there: forgotten, it would stand twice.
    void dropUnasked() { std::erase_if(moving, [&](auto const& m) { return !asked.contains(m.first); }); }
    // The own one an ended Add was for; it has moved when the server took it.
    std::optional<std::uint64_t> end(std::uint64_t shared, bool done) {
        auto const at = std::ranges::find_if(moving, [&](auto const& m) { return m.second == shared; });
        if (at == moving.end()) return std::nullopt;
        auto const own = at->first;
        moving.erase(at);
        asked.erase(own);
        if (done) moved[own] = shared;
        return own;
    }
    // The id one on its way will have there.
    std::optional<std::uint64_t> sharedId(std::uint64_t own) const {
        auto const at = moving.find(own);
        return at == moving.end() ? std::nullopt : std::optional(at->second);
    }
    void drop(std::uint64_t own) {
        moving.erase(own);
        asked.erase(own);
    }
    std::optional<std::uint64_t> to(std::uint64_t own) const {
        auto const at = moved.find(own);
        return at == moved.end() ? std::nullopt : std::optional(at->second);
    }
    void clear() {
        moving.clear();
        moved.clear();
        asked.clear();
    }
};
inline int daysSince(std::chrono::steady_clock::time_point then, std::chrono::steady_clock::time_point now) {
    return static_cast<int>(std::max<std::int64_t>(0, std::chrono::duration_cast<std::chrono::hours>(now - then).count() / 24));
}
}
