#pragma once
#include "common/SharedSchematics.h"
#include "common/SharedShapes.h"
#include "common/SharedWaypoints.h"
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace lamium::server {
// The waypoints, shapes or schematic placements everyone on the server shares, with those deleted lately.
// Pure; SharedKeeper.cpp keeps it with the world. Times are Unix seconds.
template <class Thing>
class SharedBook {
public:
    struct Kept {
        Thing thing;
        std::string by;            // Who changed it last, or deleted it
        std::int64_t deletedAt = 0; // 0: it is there
        std::int64_t temporarySince = 0; // When it was shared as a temporary one, became one or was put back; else 0
        bool operator==(Kept const&) const = default;
    };
    struct Result {
        common::SharedOutcome outcome = common::SharedOutcome::Done;
        bool changed = false; // Off for a request repeated after a lost answer.
    };
    Result apply(common::SharedOp<Thing> const& op, std::string const& by, std::int64_t now);
    // Forgets what was deleted more than 30 days ago and temporary ones a day old; returns their ids.
    std::vector<std::uint64_t> prune(std::int64_t now);
    // As a client is told; gone when nothing is kept under the id.
    common::SharedEntry<Thing> entry(std::uint64_t id, std::int64_t now) const;
    // One message's worth of the entries past `after`; `more` when others follow.
    std::vector<common::SharedEntry<Thing>> page(std::uint64_t after, std::int64_t now, bool& more) const;
    std::size_t here() const;
    std::map<std::uint64_t, Kept> const& all() const { return kept; }
    bool operator==(SharedBook const&) const = default;

    std::string encode() const;
    // Throws on anything but a whole document; an entry that is not sound is left out.
    static SharedBook decode(std::string_view text);
private:
    std::map<std::uint64_t, Kept> kept;
    void dropOldestDeleted();
};
using WaypointBook = SharedBook<common::SharedWaypoint>;
using ShapeBook = SharedBook<common::SharedShape>;
using SchematicBook = SharedBook<common::SharedSchematic>;
extern template class SharedBook<common::SharedWaypoint>;
extern template class SharedBook<common::SharedShape>;
extern template class SharedBook<common::SharedSchematic>;
}
