#pragma once
#include "common/Shared.h"

namespace lamium::common {
// Waypoints kept on the server for everyone there (docs/SHARED-WAYPOINTS.md).
inline constexpr std::size_t maxWaypointName = 128;
inline constexpr std::uint8_t waypointColorCount = 12;
struct SharedWaypoint {
    static constexpr std::size_t most = 1000, mostDeleted = 1000;
    static constexpr std::size_t mostBytes = 2 + maxWaypointName + 1 + 16 + 2;
    std::string name;
    std::uint8_t color = 0;
    int x = 0, y = 0, z = 0, dimension = 0;
    bool death = false;
    bool temporary = false; // Hidden for each player who arrives, gone for everyone after a day
    bool operator==(SharedWaypoint const&) const = default;
};
inline bool sound(SharedWaypoint const& w) {
    auto const within = [](int value) { return value >= -sharedCoordinateLimit && value <= sharedCoordinateLimit; };
    return !w.name.empty() && w.name.size() <= maxWaypointName && plainText(w.name) && w.color < waypointColorCount
        && within(w.x) && within(w.y) && within(w.z) && w.dimension >= 0;
}
inline void putThing(WireWriter& out, SharedWaypoint const& w) {
    out.text(w.name, maxWaypointName);
    out.number(w.color);
    for (int value : {w.x, w.y, w.z, w.dimension}) out.number(value);
    out.number(static_cast<std::uint8_t>(w.death));
    out.number(static_cast<std::uint8_t>(w.temporary));
}
inline SharedWaypoint takeThing(WireReader& in, Kind<SharedWaypoint>) {
    SharedWaypoint w;
    w.name = in.text(maxWaypointName);
    w.color = in.number<std::uint8_t>();
    for (int* value : {&w.x, &w.y, &w.z, &w.dimension}) *value = in.number<int>();
    w.death = in.number<std::uint8_t>() != 0;
    w.temporary = in.number<std::uint8_t>() != 0;
    return w;
}
// Gone a day after it was shared, for everyone.
inline bool isTemporary(SharedWaypoint const& w) { return w.temporary; }
// What an edit never changes.
inline void keepFixed(SharedWaypoint& changed, SharedWaypoint const& old) { changed.death = old.death; }
}
