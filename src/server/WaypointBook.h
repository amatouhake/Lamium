#pragma once
#include "common/SharedWaypoints.h"
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace lamium::server {
// The waypoints everyone on the server shares, with those deleted lately.
// Pure; Waypoints.cpp keeps it with the world. Times are Unix seconds.
class WaypointBook {
public:
    struct Kept {
        common::SharedWaypoint waypoint;
        std::string by;            // Who changed it last, or deleted it
        std::int64_t deletedAt = 0; // 0: it is there
        bool operator==(Kept const&) const = default;
    };
    struct Result {
        common::WaypointOutcome outcome = common::WaypointOutcome::Done;
        bool changed = false; // Off for a request repeated after a lost answer.
    };
    Result apply(common::WaypointOp const& op, std::string const& by, std::int64_t now);
    // Forgets what was deleted more than 30 days ago.
    bool prune(std::int64_t now);
    // As a client is told; gone when nothing is kept under the id.
    common::WaypointEntry entry(std::uint64_t id, std::int64_t now) const;
    // One message's worth of the entries past `after`; `more` when others follow.
    std::vector<common::WaypointEntry> page(std::uint64_t after, std::int64_t now, bool& more) const;
    std::size_t here() const;
    std::map<std::uint64_t, Kept> const& all() const { return kept; }
    bool operator==(WaypointBook const&) const = default;

    std::string encode() const;
    // Throws on anything but a whole document; an entry that is not sound is left out.
    static WaypointBook decode(std::string_view text);
private:
    std::map<std::uint64_t, Kept> kept;
    void dropOldestDeleted();
};
}
