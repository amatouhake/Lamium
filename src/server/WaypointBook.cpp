#include "server/WaypointBook.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace lamium::server {
using common::WaypointAct;
using common::WaypointOutcome;
namespace {
constexpr std::int64_t keptFor = std::int64_t{common::daysDeletedKept} * common::secondsADay;
}
std::size_t WaypointBook::here() const {
    return static_cast<std::size_t>(std::count_if(kept.begin(), kept.end(), [](auto const& e) { return !e.second.deletedAt; }));
}
void WaypointBook::dropOldestDeleted() {
    if (kept.size() - here() <= common::maxDeletedWaypoints) return;
    auto oldest = kept.end();
    for (auto it = kept.begin(); it != kept.end(); ++it)
        if (it->second.deletedAt && (oldest == kept.end() || it->second.deletedAt < oldest->second.deletedAt)) oldest = it;
    if (oldest != kept.end()) kept.erase(oldest);
}
WaypointBook::Result WaypointBook::apply(common::WaypointOp const& op, std::string const& by, std::int64_t now) {
    auto const found = kept.find(op.id);
    bool const known = found != kept.end(), deleted = known && found->second.deletedAt != 0;
    auto const since = [&](common::SharedWaypoint const& w) { return w.temporary ? std::max<std::int64_t>(now, 1) : 0; };
    auto const full = [&] { return here() >= common::maxSharedWaypoints; };
    switch (op.act) {
    case WaypointAct::Add:
        if (known) return {};
        if (full()) return {WaypointOutcome::Full};
        kept.emplace(op.id, Kept{op.waypoint, by, 0, since(op.waypoint)});
        return {WaypointOutcome::Done, true};
    case WaypointAct::Edit: {
        if (!known || deleted) return {WaypointOutcome::Gone};
        auto changed = op.waypoint;
        changed.death = found->second.waypoint.death;
        if (changed == found->second.waypoint) return {};
        if (changed.temporary != found->second.waypoint.temporary) found->second.temporarySince = since(changed);
        found->second.waypoint = std::move(changed);
        found->second.by = by;
        return {WaypointOutcome::Done, true};
    }
    case WaypointAct::Delete:
        if (!known) return {WaypointOutcome::Gone};
        if (deleted) return {};
        found->second.by = by;
        found->second.deletedAt = std::max<std::int64_t>(now, 1);
        dropOldestDeleted();
        return {WaypointOutcome::Done, true};
    case WaypointAct::Restore:
        if (!known) return {WaypointOutcome::Gone};
        if (!deleted) return {};
        if (full()) return {WaypointOutcome::Full};
        found->second.by = by;
        found->second.deletedAt = 0;
        found->second.temporarySince = since(found->second.waypoint); // Its day starts again, or it would go at once.
        return {WaypointOutcome::Done, true};
    case WaypointAct::Forget:
        if (!known) return {};
        if (!deleted) return {WaypointOutcome::Gone}; // Put back by someone else meanwhile: it stays.
        kept.erase(found);
        return {WaypointOutcome::Done, true};
    default: return {WaypointOutcome::NotAllowed};
    }
}
std::vector<std::uint64_t> WaypointBook::prune(std::int64_t now) {
    std::vector<std::uint64_t> gone;
    std::erase_if(kept, [&](auto const& e) {
        auto const& at = e.second;
        bool const over = at.deletedAt ? now - at.deletedAt >= keptFor
                                       : at.waypoint.temporary && now - at.temporarySince >= std::int64_t{common::temporaryKept};
        if (over) gone.push_back(e.first);
        return over;
    });
    return gone;
}
common::WaypointEntry WaypointBook::entry(std::uint64_t id, std::int64_t now) const {
    common::WaypointEntry out;
    out.id = id;
    auto const found = kept.find(id);
    if (found == kept.end()) {
        out.state = common::WaypointState::Gone;
        return out;
    }
    auto const& at = found->second;
    out.state = at.deletedAt ? common::WaypointState::Deleted : common::WaypointState::Here;
    out.waypoint = at.waypoint;
    out.by = at.by;
    // A clock set back since then reads as deleted just now.
    if (at.deletedAt) out.deletedAgo = static_cast<std::uint32_t>(std::clamp<std::int64_t>(now - at.deletedAt, 0, keptFor));
    return out;
}
std::vector<common::WaypointEntry> WaypointBook::page(std::uint64_t after, std::int64_t now, bool& more) const {
    std::vector<common::WaypointEntry> out;
    auto it = kept.upper_bound(after);
    for (; it != kept.end() && out.size() < common::waypointEntriesPerMessage; ++it) out.push_back(entry(it->first, now));
    more = it != kept.end();
    return out;
}

std::string WaypointBook::encode() const {
    auto list = nlohmann::ordered_json::array();
    for (auto const& [id, at] : kept) {
        auto const& w = at.waypoint;
        nlohmann::ordered_json entry{{"id", id}, {"name", w.name}, {"color", w.color}, {"x", w.x}, {"y", w.y}, {"z", w.z},
                                     {"dimension", w.dimension}};
        if (w.death) entry["death"] = true;
        if (w.temporary) entry["temporarySince"] = at.temporarySince;
        entry["by"] = at.by;
        if (at.deletedAt) entry["deletedAt"] = at.deletedAt;
        list.push_back(std::move(entry));
    }
    return nlohmann::ordered_json{{"version", 1}, {"waypoints", std::move(list)}}.dump(1);
}
WaypointBook WaypointBook::decode(std::string_view text) {
    auto const root = nlohmann::json::parse(text);
    if (!root.is_object() || root.value("version", 0) != 1 || !root.contains("waypoints") || !root.at("waypoints").is_array())
        throw std::invalid_argument("not a list of shared waypoints this version knows");
    WaypointBook book;
    for (auto const& entry : root.at("waypoints")) {
        try {
            Kept at;
            auto const id = entry.at("id").get<std::uint64_t>();
            auto const whole = [&](char const* key) {
                auto const value = entry.at(key).get<std::int64_t>();
                if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) throw std::out_of_range(key);
                return static_cast<int>(value);
            };
            at.waypoint.name = entry.at("name").get<std::string>();
            at.waypoint.color = static_cast<std::uint8_t>(std::clamp(whole("color"), 0, common::waypointColorCount - 1));
            at.waypoint.x = whole("x");
            at.waypoint.y = whole("y");
            at.waypoint.z = whole("z");
            at.waypoint.dimension = whole("dimension");
            at.waypoint.death = entry.value("death", false);
            at.temporarySince = std::max<std::int64_t>(entry.value("temporarySince", std::int64_t{0}), 0);
            at.waypoint.temporary = at.temporarySince != 0;
            at.by = common::plainPart(entry.value("by", std::string{}), common::maxPlayerName);
            at.deletedAt = std::max<std::int64_t>(entry.value("deletedAt", std::int64_t{0}), 0);
            if (!common::isSharedId(id) || !common::sound(at.waypoint)) continue;
            if (!at.deletedAt && book.here() >= common::maxSharedWaypoints) continue;
            book.kept.emplace(id, std::move(at));
        } catch (std::exception const&) {} // One entry edited by hand must not lose the rest.
    }
    return book;
}
}
