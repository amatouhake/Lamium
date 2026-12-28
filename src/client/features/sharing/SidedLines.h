#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace lamium::sharing {
// The lines of a list screen (Waypoints, Shapes). Where the kind is shared the two sides and
// what was deleted lately always stand under headings, a folded one with its heading alone.
enum class Side { Shared, Mine, Deleted };
struct SidedLine {
    enum class Kind { Heading, Thing, Deleted } kind = Kind::Thing;
    Side side = Side::Mine;
    std::size_t index = 0; // Into the list, or into the deleted ones
    std::size_t count = 0; // A heading's
    bool operator==(SidedLine const&) const = default;
};
// `order` runs over both sides; `shared(i)` tells the side of one.
template <class IsShared>
std::vector<SidedLine> sidedLines(bool split, std::vector<std::size_t> const& order, IsShared shared, std::size_t deleted,
                                  std::array<bool, 3> folded) {
    using Kind = SidedLine::Kind;
    std::vector<SidedLine> out;
    if (!split) {
        for (auto i : order) out.push_back({Kind::Thing, Side::Mine, i});
        return out;
    }
    for (auto side : {Side::Shared, Side::Mine}) {
        auto const heading = out.size();
        out.push_back({Kind::Heading, side});
        std::size_t count = 0;
        for (auto i : order) {
            if (shared(i) != (side == Side::Shared)) continue;
            ++count;
            if (!folded[static_cast<std::size_t>(side)]) out.push_back({Kind::Thing, side, i});
        }
        out[heading].count = count;
    }
    out.push_back({Kind::Heading, Side::Deleted, 0, deleted});
    if (!folded[static_cast<std::size_t>(Side::Deleted)])
        for (std::size_t i = 0; i < deleted; ++i) out.push_back({Kind::Deleted, Side::Deleted, i});
    return out;
}
}
