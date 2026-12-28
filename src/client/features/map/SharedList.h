#pragma once
#include "common/SharedWaypoints.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace lamium::map {
// The client's copy of the server's shared waypoints (docs/SERVER.md) and the
// changes on their way there. Pure; SharedWaypoints.cpp sends and receives.
// The player's own change shows at once, over what the server said, and goes
// again when the server refuses it: a name typed or a stepper held would
// otherwise work on values a round trip old.
class SharedList {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto spacing = std::chrono::milliseconds(300); // The server allows five requests a second, for everything asked.
    static constexpr auto patience = std::chrono::milliseconds(1200);
    static constexpr auto listAgain = std::chrono::seconds(5);
    static constexpr int tries = 5;

    struct Item {
        std::uint64_t id = 0;
        common::SharedWaypoint waypoint;
        std::string by;
        bool deleted = false;
        Clock::time_point deletedAt{};
        bool operator==(Item const&) const = default;
    };
    enum class End { Done, NotAllowed, Gone, Full, NoAnswer };
    struct Ended { common::WaypointOp op; End end = End::Done; };

    void reset() {
        entries.clear();
        waiting.clear();
        ended.clear();
        asked.reset();
        listed = false;
        cursor = 0;
        ++changes;
    }
    // Rises with every change to what `items` returns.
    std::uint64_t revision() const { return changes; }
    // The whole list has arrived.
    bool complete() const { return listed; }

    void queue(common::WaypointOp op) {
        ++changes;
        // Typing a name: only the latest text needs to go.
        if (op.act == common::WaypointAct::Edit)
            for (auto it = waiting.rbegin(); it != waiting.rend(); ++it) {
                if (it->id != op.id) continue;
                if (it->act != common::WaypointAct::Edit) break;
                it->waypoint = std::move(op.waypoint);
                return;
            }
        waiting.push_back(std::move(op));
    }
    // What to send now, if anything. The same request goes again until it is answered.
    std::optional<common::WaypointRequest> next(Clock::time_point now) {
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
            lost.insert(lost.end(), waiting.begin(), waiting.end());
            waiting.clear();
            for (auto& op : lost) ended.push_back({std::move(op), End::NoAnswer});
            ++changes;
            return std::nullopt;
        }
        if (now - sentAt < spacing || now < quietUntil) return std::nullopt;
        common::WaypointRequest request;
        if (!listed) {
            if (cursor == 0) { entries.clear(); ++changes; }
            request.after = cursor;
        } else {
            if (waiting.empty()) return std::nullopt;
            auto const count = static_cast<std::ptrdiff_t>(std::min(waiting.size(), common::maxWaypointOps));
            request.ops.assign(waiting.begin(), waiting.begin() + count);
            waiting.erase(waiting.begin(), waiting.begin() + count);
        }
        if (++lastId == 0) ++lastId; // 0 marks what the server says unasked.
        request.id = lastId;
        asked = request;
        sent = 1;
        sentAt = now;
        return request;
    }
    void accept(common::WaypointReply const& reply, Clock::time_point now) {
        bool const answers = asked && reply.request == asked->id;
        if (reply.request != 0 && !answers) return; // A second answer to a request sent twice.
        for (auto const& entry : reply.entries) take(entry, now);
        ++changes;
        if (!answers) return;
        auto const request = *std::exchange(asked, std::nullopt);
        if (request.ops.empty()) {
            if (!reply.entries.empty()) cursor = reply.entries.back().id;
            listed = !reply.more || reply.entries.empty();
            return;
        }
        for (std::size_t i = 0; i < request.ops.size(); ++i)
            ended.push_back({request.ops[i], i < reply.outcomes.size() ? endOf(reply.outcomes[i]) : End::NoAnswer});
    }
    // The changes that came to an end since the last call, in order.
    std::vector<Ended> takeEnded() { return std::exchange(ended, {}); }
    bool busyWith(std::uint64_t id) const {
        auto const names = [&](common::WaypointOp const& op) { return op.id == id; };
        return std::ranges::any_of(waiting, names) || (asked && std::ranges::any_of(asked->ops, names));
    }
    // Those here and those deleted lately, with the player's own changes in them.
    std::vector<Item> items(Clock::time_point now) const {
        auto shown = entries;
        if (asked) for (auto const& op : asked->ops) foresee(shown, op, now);
        for (auto const& op : waiting) foresee(shown, op, now);
        std::vector<Item> out;
        out.reserve(shown.size());
        for (auto& [id, item] : shown) out.push_back(std::move(item));
        return out;
    }
private:
    std::map<std::uint64_t, Item> entries;
    std::vector<common::WaypointOp> waiting;
    std::optional<common::WaypointRequest> asked;
    std::vector<Ended> ended;
    Clock::time_point sentAt{}, quietUntil{};
    std::uint64_t cursor = 0, changes = 0;
    std::uint32_t lastId = 0;
    int sent = 0;
    bool listed = false;

    static End endOf(common::WaypointOutcome outcome) {
        switch (outcome) {
        case common::WaypointOutcome::Done: return End::Done;
        case common::WaypointOutcome::NotAllowed: return End::NotAllowed;
        case common::WaypointOutcome::Full: return End::Full;
        default: return End::Gone;
        }
    }
    void take(common::WaypointEntry const& entry, Clock::time_point now) {
        if (entry.state == common::WaypointState::Gone) { entries.erase(entry.id); return; }
        // A server's word is bounded too.
        if (!entries.contains(entry.id) && entries.size() >= 2 * (common::maxSharedWaypoints + common::maxDeletedWaypoints)) return;
        entries[entry.id] = {entry.id, entry.waypoint, entry.by, entry.state == common::WaypointState::Deleted,
                             now - std::chrono::seconds(entry.deletedAgo)};
    }
    // Shows a change as if it were done. A new one is not shown: it is still among the player's own.
    static void foresee(std::map<std::uint64_t, Item>& shown, common::WaypointOp const& op, Clock::time_point now) {
        auto const at = shown.find(op.id);
        if (at == shown.end()) return;
        auto& item = at->second;
        switch (op.act) {
        case common::WaypointAct::Edit: if (!item.deleted) item.waypoint = op.waypoint; break;
        case common::WaypointAct::Delete:
            if (!item.deleted) item.deletedAt = now;
            item.deleted = true;
            break;
        case common::WaypointAct::Restore: item.deleted = false; break;
        case common::WaypointAct::Forget: if (item.deleted) shown.erase(at); break;
        default: break;
        }
    }
};
inline int daysSince(SharedList::Clock::time_point then, SharedList::Clock::time_point now) {
    return static_cast<int>(std::max<std::int64_t>(0, std::chrono::duration_cast<std::chrono::hours>(now - then).count() / 24));
}
}
