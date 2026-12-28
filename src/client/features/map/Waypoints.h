#pragma once
#include "common/SharedWaypoints.h"
#include "features/map/MapImage.h"
#include "features/map/MapTiles.h"
#include "features/map/MapView.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <compare>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace lamium::map {
// Waypoints (BACKLOG L-60 step 5, docs/demos/waypoints.html). Pure: the data,
// where markers sit on the minimap, the death point and storage names.

// Twelve colors, in the order the add prompt offers them.
inline constexpr std::array<std::uint32_t, 12> waypointColors{
    packColor(224, 74, 60), packColor(240, 154, 62), packColor(242, 204, 61), packColor(127, 214, 90),
    packColor(63, 191, 127), packColor(63, 208, 224), packColor(74, 141, 240), packColor(122, 108, 240),
    packColor(183, 124, 240), packColor(239, 127, 192), packColor(242, 242, 242), packColor(138, 143, 148)};
inline constexpr int deathColorIndex = 0; // A death's waypoint starts red.
inline constexpr int clampColor(int index) { return std::clamp(index, 0, static_cast<int>(waypointColors.size()) - 1); }
// A new waypoint takes the color after the last one used, so neighbors differ.
inline constexpr int nextColor(int last) {
    return last < 0 ? 0 : (clampColor(last) + 1) % static_cast<int>(waypointColors.size());
}

struct Waypoint {
    std::string name;
    int color = 0;
    int x = 0, y = 0, z = 0;
    int dimension = 0; // 0 Overworld, 1 Nether, 2 End, a custom one's 3 and up (GitHub issue #93).
    bool visible = true;
    bool temporary = false; // removed on arrival, deleted without confirmation (L-261)
    std::uint64_t id = 0; // session id (app/SessionIds.h, L-139); not saved
    // Added where the player died (L-328, L-332): an ordinary waypoint in
    // every way; this only makes its mark a cross.
    bool death = false;
    std::string by{}; // Of a shared one (common::isSharedId(id)): who changed it last; not saved
    bool operator==(Waypoint const&) const = default;
};
inline bool isShared(Waypoint const& w) { return common::isSharedId(w.id); }
// How far a waypoint reads (L-350): 3D by default, or ignoring height. The
// offsets run from the player's feet to the marked block's middle and floor,
// so a waypoint added where the player stands reads 0 either way.
inline double waypointDistance(double dx, double dy, double dz, bool horizontal) {
    return horizontal ? std::hypot(dx, dz) : std::hypot(dx, dy, dz);
}
inline double waypointDistance(Waypoint const& w, double x, double y, double z, bool horizontal) {
    return waypointDistance(w.x + .5 - x, w.y - y, w.z + .5 - z, horizontal);
}
struct DeathPoint {
    int x = 0, y = 0, z = 0, dimension = 0;
    bool operator==(DeathPoint const&) const = default;
};
struct WaypointSet {
    std::vector<Waypoint> waypoints;
    // Files from before L-328 only: the session turns it into a waypoint.
    std::optional<DeathPoint> death;
    int lastColor = -1; // The next waypoint starts at color 0.
    bool lastTemporary = false; // The add prompt opens with the kind chosen last.
    std::vector<std::uint64_t> hiddenShared; // Shared ones this player does not show.
    // Not saved: whether waypoints are shared here, so lists have both headings,
    // and which side the player shows (docs/SHARED-WAYPOINTS.md).
    bool split = false, sharedShown = true, mineShown = true;
    bool operator==(WaypointSet const&) const = default;
};
// Whether the switch of its side leaves this one on the maps and in the world.
// Without the headings there is no switch to turn a side on again.
inline bool sideShown(WaypointSet const& set, Waypoint const& w) {
    return !set.split || (isShared(w) ? set.sharedShown : set.mineShown);
}
// As the server keeps it; its name in what may be sent.
inline common::SharedWaypoint sharedForm(Waypoint const& w) {
    common::SharedWaypoint out{common::plainPart(w.name, common::maxWaypointName), static_cast<std::uint8_t>(clampColor(w.color)),
                               w.x, w.y, w.z, w.dimension, w.death, w.temporary};
    if (out.name.empty()) out.name = "?";
    for (int* value : {&out.x, &out.y, &out.z})
        *value = std::clamp(*value, -common::waypointCoordinateLimit, common::waypointCoordinateLimit);
    return out;
}
inline Waypoint waypointFrom(common::SharedWaypoint const& s, std::uint64_t id, std::string by) {
    Waypoint w{s.name, s.color, s.x, s.y, s.z, s.dimension};
    w.id = id;
    w.death = s.death;
    w.temporary = s.temporary;
    w.by = std::move(by);
    return w;
}
// What a change made to the whole list means: the player's own as they are
// now, and what the server is asked. A shared one's "Show" stays here.
struct SplitChange {
    WaypointSet own;
    std::vector<common::WaypointOp> ops;
};
inline SplitChange splitChange(WaypointSet const& before, WaypointSet after) {
    SplitChange out;
    std::unordered_map<std::uint64_t, Waypoint const*> now;
    for (auto const& w : after.waypoints) if (isShared(w)) now.emplace(w.id, &w);
    for (auto const& old : before.waypoints) {
        if (!isShared(old)) continue;
        auto const found = now.find(old.id);
        if (found == now.end()) {
            out.ops.push_back({common::WaypointAct::Delete, old.id, {}});
            continue;
        }
        auto const& w = *found->second;
        if (auto form = sharedForm(w); form != sharedForm(old)) out.ops.push_back({common::WaypointAct::Edit, old.id, std::move(form)});
        if (w.visible == old.visible) continue;
        std::erase(after.hiddenShared, old.id);
        if (!w.visible) after.hiddenShared.push_back(old.id);
    }
    std::erase_if(after.waypoints, [](Waypoint const& w) { return isShared(w); });
    after.split = false;
    after.sharedShown = after.mineShown = true;
    out.own = std::move(after);
    return out;
}
// Temporary waypoints go once the player arrives: within `distance` blocks
// in 3D of the marked block's bottom middle. One that starts within reach
// (added where the player stands, or loaded there) counts only after the
// player has left it, or it would vanish on the spot. 0 never removes.
// A frame is planned before anything is saved: the reached ids, and the state
// that goes with them. The caller applies it only once the removal is saved,
// so a failed save leaves the waypoint armed and announced again (L-276).
struct ArrivalPlan {
    std::vector<std::uint64_t> reached; // Temporary waypoints reached this frame.
    std::unordered_set<std::uint64_t> armed; // Left behind since they were added.
};
class ArrivalWatch {
    // A set, not a list: every HUD frame looks each temporary waypoint up in it.
    std::unordered_set<std::uint64_t> armed;
public:
    void reset() { armed.clear(); }
    ArrivalPlan plan(std::vector<Waypoint> const& waypoints, int dimension, double x, double y, double z,
                     double distance) const {
        ArrivalPlan result;
        for (auto const& w : waypoints) {
            // A shared one already hidden has been reached, or is not wanted.
            if (!w.temporary || !w.id || (isShared(w) && !w.visible)) continue;
            bool was = armed.contains(w.id);
            if (w.dimension != dimension || !(distance > 0)) { if (was) result.armed.insert(w.id); continue; }
            double d = waypointDistance(w, x, y, z, false); // always 3D, whatever the setting (L-350)
            if (d > distance) result.armed.insert(w.id);
            else if (was) result.reached.push_back(w.id);
        }
        return result;
    }
    // Keeps the planned state; call it after the reached waypoints are saved.
    void apply(ArrivalPlan plan) { armed = std::move(plan.armed); }
};
// One frame of arrival removal (L-261): the reached temporary waypoints leave
// the set and their names come back to announce. `save` stands for the store
// and reports whether it wrote the copy; only then does the watch keep the
// planned state, so a failed save leaves the waypoint armed and announced
// again on a later frame instead of never (L-276). A shared one is only hidden
// for this player: others may still be on their way (L-502).
struct Reached {
    std::string name;
    bool shared = false;
    bool operator==(Reached const&) const = default;
};
template<class Save>
std::vector<Reached> arrivalStep(ArrivalWatch& watch, WaypointSet const& set, int dimension, double x, double y,
                                     double z, double distance, Save&& save) {
    auto plan = watch.plan(set.waypoints, dimension, x, y, z, distance);
    std::vector<Reached> names;
    if (!plan.reached.empty()) {
        auto candidate = set;
        std::erase_if(candidate.waypoints, [&](Waypoint& w) {
            if (std::find(plan.reached.begin(), plan.reached.end(), w.id) == plan.reached.end()) return false;
            names.push_back({w.name, isShared(w)});
            w.visible = !isShared(w) && w.visible;
            return !isShared(w);
        });
        if (!save(candidate)) return {};
    }
    watch.apply(std::move(plan));
    return names;
}
inline constexpr size_t maxWaypoints = 1000;
inline constexpr size_t maxNameBytes = 128;
// A death adds a waypoint (L-328): red to start with, temporary or normal as
// the setting says. Earlier ones are left alone (L-332): temporary ones go
// when reached, the rest when the player deletes them. False when the list
// is full.
// Its name carries when the player died, in local time, so the latest of
// several is told apart (L-333): "Death point 11-13 21:05".
inline std::string deathName(std::string_view base, int month, int day, int hour, int minute) {
    return std::format("{} {:02}-{:02} {:02}:{:02}", base, month, day, hour, minute);
}
inline bool recordDeath(WaypointSet& set, DeathPoint const& at, std::string name, bool temporary) {
    if (set.waypoints.size() >= maxWaypoints) return false;
    Waypoint w{std::move(name), deathColorIndex, at.x, at.y, at.z, at.dimension, true, temporary};
    w.death = true;
    set.waypoints.push_back(std::move(w));
    set.lastColor = deathColorIndex; // The next waypoint differs from the red cross.
    return true;
}
// The name a new waypoint gets: the lowest "N" not used yet.
template<class Name>
std::string defaultWaypointName(std::vector<Waypoint> const& existing, Name name) {
    for (int n = 1;; ++n) {
        auto candidate = name(n);
        if (std::none_of(existing.begin(), existing.end(), [&](Waypoint const& w) { return w.name == candidate; }))
            return candidate;
    }
}

// Where a waypoint shows from the current dimension: its own, or with the
// cross-dimension option, Overworld ones in the Nether at 1/8 and Nether ones
// in the Overworld at 8x. Heights are kept.
struct Shown { double x, y, z; bool scaled; };
inline std::optional<Shown> shownPosition(int x, int y, int z, int dimension, int current, bool crossScale) {
    if (dimension == current) return Shown{x + .5, double(y), z + .5, false};
    if (!crossScale) return std::nullopt;
    if (dimension == 0 && current == 1) return Shown{x / 8.0 + .5, double(y), z / 8.0 + .5, true};
    if (dimension == 1 && current == 0) return Shown{x * 8.0 + .5, double(y), z * 8.0 + .5, true};
    return std::nullopt;
}

// A waypoint diamond: black edge, colored inside. A temporary waypoint's
// (L-261) is hollow: a colored ring around a black middle.
inline void drawDiamond(std::vector<std::uint32_t>& pixels, int n, double cx, double cy, double size, std::uint32_t color,
                        bool hollow = false) {
    double outer = size / 2, inner = outer * .72, hole = outer * .36;
    int x0 = std::max(0, int(std::floor(cx - outer - 1))), x1 = std::min(n - 1, int(std::ceil(cx + outer + 1)));
    int y0 = std::max(0, int(std::floor(cy - outer - 1))), y1 = std::min(n - 1, int(std::ceil(cy + outer + 1)));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            double d = std::abs(x + .5 - cx) + std::abs(y + .5 - cy); // Diamond distance.
            float edge = static_cast<float>(std::clamp(outer + .5 - d, 0.0, 1.0));
            if (edge <= 0) continue;
            auto& pixel = pixels[static_cast<size_t>(y) * n + x];
            pixel = over(pixel, 0, 0, 0, edge);
            float fill = static_cast<float>(std::clamp(inner + .5 - d, 0.0, 1.0));
            if (fill > 0) pixel = over(pixel, channel(color, 0), channel(color, 1), channel(color, 2), fill);
            float middle = hollow ? static_cast<float>(std::clamp(hole + .5 - d, 0.0, 1.0)) : 0.f;
            if (middle > 0) pixel = over(pixel, 0, 0, 0, middle);
        }
}
// What glows around a shared waypoint's mark (L-502): its color, strong right
// outside the black edge and weaker outwards, in rings as wide as the edge.
inline constexpr std::array<float, 3> sharedFade{.7f, .4f, .18f};
// The mark's outline in whole units from its middle: a diamond, or with `reach`
// a cross of squares, `half` units each way, along both diagonals.
struct HaloShape {
    int half = 3, reach = 0, ring = 1; // ring: one ring's width
    auto operator<=>(HaloShape const&) const = default;
    static constexpr HaloShape diamond(int size) { return {size / 2, 0, std::max(1, size / 7)}; }
    // How far a unit lies outside, counted along the axes; 0 inside.
    int beyond(int x, int y) const {
        if (reach == 0) return std::max(0, std::abs(x) + std::abs(y) - half);
        int nearest = std::numeric_limits<int>::max();
        for (int i = -reach; i <= reach; ++i)
            for (int side : {i, -i})
                nearest = std::min(nearest, std::max(0, std::abs(x - i) - half) + std::max(0, std::abs(y - side) - half));
        return nearest;
    }
};
inline constexpr HaloShape smallCross{1, 2, 1}; // the lists', the maps' and the world's cross
// Rows of units `width` wide from `x`, the widest ring first. Each covers the
// rings inside it too, so their opacities add up to sharedFade's.
struct HaloRow { int x = 0, y = 0, width = 0; float opacity = 0; };
inline std::vector<HaloRow> haloRows(HaloShape shape) {
    std::vector<HaloRow> rows;
    int const extent = shape.half + shape.reach + static_cast<int>(sharedFade.size()) * shape.ring;
    float under = 0;
    for (int ring = static_cast<int>(sharedFade.size()); ring > 0; --ring) {
        float const wanted = sharedFade[static_cast<size_t>(ring - 1)], opacity = (wanted - under) / (1 - under);
        under = wanted;
        for (int y = -extent; y <= extent; ++y)
            for (int x = -extent; x <= extent; ++x) {
                if (shape.beyond(x, y) > ring * shape.ring) continue;
                int const from = x;
                while (x < extent && shape.beyond(x + 1, y) <= ring * shape.ring) ++x;
                rows.push_back({from, y, x - from + 1, opacity});
            }
    }
    return rows;
}
// The same without steps, `rings` ring widths outside the mark.
inline float haloOpacity(double rings) {
    if (rings >= sharedFade.size()) return 0;
    double const at = std::max(0.0, rings - .5);
    auto const step = static_cast<size_t>(at);
    float const next = step + 1 < sharedFade.size() ? sharedFade[step + 1] : 0.f;
    return static_cast<float>(sharedFade[step] + (next - sharedFade[step]) * (at - static_cast<double>(step)) * (step + 1 < sharedFade.size() ? 1 : 2));
}
// How far a pixel lies outside drawCross's black edge.
inline double beyondCross(double px, double py, double size) {
    double const half = size / 2, thick = std::max(1.0, size / 5);
    auto arm = [&](double sign) {
        double const along = std::clamp((px + sign * py) / 2, -half, half);
        return std::hypot(px - along, py - sign * along);
    };
    return std::min(arm(1), arm(-1)) - thick;
}
// `size` is the mark's: drawDiamond's, or with `cross` drawCross's.
inline void drawSharedHalo(std::vector<std::uint32_t>& pixels, int n, double cx, double cy, double size, std::uint32_t color,
                           bool cross = false) {
    double const ring = std::max(1.0, size / 7), outer = size / 2 + (cross ? size / 5 : 0) + sharedFade.size() * ring;
    int x0 = std::max(0, int(std::floor(cx - outer - 1))), x1 = std::min(n - 1, int(std::ceil(cx + outer + 1)));
    int y0 = std::max(0, int(std::floor(cy - outer - 1))), y1 = std::min(n - 1, int(std::ceil(cy + outer + 1)));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            double const px = x + .5 - cx, py = y + .5 - cy;
            float const fill = haloOpacity((cross ? beyondCross(px, py, size) : std::abs(px) + std::abs(py) - size / 2) / ring);
            if (fill <= 0) continue;
            auto& pixel = pixels[static_cast<size_t>(y) * n + x];
            pixel = over(pixel, channel(color, 0), channel(color, 1), channel(color, 2), fill);
        }
}
// A death's waypoint is a cross with a black edge, red to start with: white
// read as a passive mob's dot (maintainer, 2026-10-01); its shape tells it
// from the red hostile dots.
inline void drawCross(std::vector<std::uint32_t>& pixels, int n, double cx, double cy, double size,
                      std::uint32_t color = waypointColors[deathColorIndex]) {
    double half = size / 2, thick = std::max(1.0, size / 5);
    int x0 = std::max(0, int(std::floor(cx - half - thick))), x1 = std::min(n - 1, int(std::ceil(cx + half + thick)));
    int y0 = std::max(0, int(std::floor(cy - half - thick))), y1 = std::min(n - 1, int(std::ceil(cy + half + thick)));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            double px = x + .5 - cx, py = y + .5 - cy;
            if (std::max(std::abs(px), std::abs(py)) > half + thick) continue;
            // Distance to the nearer diagonal.
            double d = std::min(std::abs(px - py), std::abs(px + py)) / std::sqrt(2.0);
            if (std::max(std::abs(px), std::abs(py)) > half) d = std::max(d, std::max(std::abs(px), std::abs(py)) - half);
            float ring = static_cast<float>(std::clamp(thick + .5 - d, 0.0, 1.0));
            if (ring <= 0) continue;
            auto& pixel = pixels[static_cast<size_t>(y) * n + x];
            pixel = over(pixel, 0, 0, 0, ring);
            float fill = static_cast<float>(std::clamp(thick / 2 + .5 - d, 0.0, 1.0));
            if (fill > 0) pixel = over(pixel, channel(color, 0), channel(color, 1), channel(color, 2), fill);
        }
}

// The rendered camera, copied each frame: where it is, its axes, and the
// projection's scale on each screen axis (1 / tan of the half field of view).
struct CameraView {
    double x = 0, y = 0, z = 0;
    std::array<double, 3> right{1, 0, 0}, up{0, 1, 0}, forward{0, 0, 1};
    double scaleX = 1, scaleY = 1;
};
struct ScreenPoint { double x, y, depth; };
// A world point on a screen of width x height GUI units; nothing when behind
// the camera or outside the screen (with `margin` units to spare).
inline std::optional<ScreenPoint> project(CameraView const& c, double wx, double wy, double wz, double width,
                                          double height, double margin = 0) {
    double rx = wx - c.x, ry = wy - c.y, rz = wz - c.z;
    auto dot = [&](std::array<double, 3> const& a) { return rx * a[0] + ry * a[1] + rz * a[2]; };
    double depth = dot(c.forward);
    if (!(depth > .05) || !std::isfinite(depth)) return std::nullopt;
    double nx = dot(c.right) * c.scaleX / depth, ny = dot(c.up) * c.scaleY / depth;
    double sx = (nx + 1) / 2 * width, sy = (1 - ny) / 2 * height;
    if (!std::isfinite(sx) || !std::isfinite(sy) || sx < -margin || sy < -margin || sx > width + margin || sy > height + margin)
        return std::nullopt;
    return ScreenPoint{sx, sy, depth};
}
// "Show in the world" is a switch; its command row's key flips what shows for as long
// as it is held (L-471).
inline constexpr bool worldMarkersShown(bool on, bool held) { return on != held; }
// The value saved before it was a switch: 0 always, 1 only while the key is held, 2 off.
// Only "always" showed the markers without a key.
inline constexpr bool worldMarkersOn(int saved) { return saved <= 0; }
// The name shows when the crosshair is near the marker.
inline bool nearCrosshair(double sx, double sy, double width, double height) {
    return std::abs(sx - width / 2) < 20 && std::abs(sy - height / 2) < 30;
}
// A temporary waypoint's mark is hollow (L-261): a black middle half as wide
// as the colored diamond, the same in every view.
inline int hollowSize(int colored) { return std::max(1, colored / 2) | 1; }
// Pixel rows of a diamond `size` units across (odd): half-width per row.
inline std::vector<int> diamondRows(int size) {
    size = std::max(1, size | 1);
    std::vector<int> rows;
    int half = size / 2;
    for (int r = -half; r <= half; ++r) rows.push_back(half - std::abs(r));
    return rows;
}

// The Waypoints screen lists this dimension's waypoints nearest first, then
// the others by name. Returns indices into `waypoints`.
inline std::vector<size_t> waypointOrder(std::vector<Waypoint> const& waypoints, int dimension, double x, double y, double z,
                                         bool horizontal) {
    std::vector<size_t> order(waypoints.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    auto distance = [&](Waypoint const& w) { return waypointDistance(w, x, y, z, horizontal); };
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        auto const& wa = waypoints[a];
        auto const& wb = waypoints[b];
        bool ha = wa.dimension == dimension, hb = wb.dimension == dimension;
        if (ha != hb) return ha;
        if (ha) return distance(wa) < distance(wb);
        return wa.name < wb.name;
    });
    return order;
}
// Editor rows of a selected waypoint, top to bottom. Teleport takes the row
// under Move here when /tp is available and leaves no empty row when it is not.
enum class WaypointField { X, Y, Z, MoveHere, Teleport, Visible, Temporary, Color };
inline constexpr std::array<WaypointField, 8> waypointFields{WaypointField::X, WaypointField::Y, WaypointField::Z,
    WaypointField::MoveHere, WaypointField::Teleport, WaypointField::Visible, WaypointField::Temporary, WaypointField::Color};
inline constexpr size_t waypointTeleportRow = 4;
inline constexpr size_t waypointFieldCount(bool teleport) {
    return waypointFields.size() - (teleport ? 0 : 1);
}
inline constexpr WaypointField waypointFieldAt(size_t row, bool teleport) {
    return waypointFields[row + (!teleport && row >= waypointTeleportRow ? 1 : 0)];
}
// The Waypoints screen's lines. Where waypoints are shared the two sides and what
// was deleted lately always stand under headings, a folded one with its heading alone.
enum class WaypointSide { Shared, Mine, Deleted };
struct WaypointLine {
    enum class Kind { Heading, Waypoint, Deleted } kind = Kind::Waypoint;
    WaypointSide side = WaypointSide::Mine;
    size_t index = 0; // into the set, or into the deleted ones
    size_t count = 0; // a heading's
    bool operator==(WaypointLine const&) const = default;
};
// `order` is waypointOrder's: nearest first over both sides.
inline std::vector<WaypointLine> waypointLines(WaypointSet const& set, std::vector<size_t> const& order, size_t deleted,
                                               std::array<bool, 3> folded) {
    using Kind = WaypointLine::Kind;
    std::vector<WaypointLine> out;
    if (!set.split) {
        for (auto i : order) out.push_back({Kind::Waypoint, WaypointSide::Mine, i});
        return out;
    }
    for (auto side : {WaypointSide::Shared, WaypointSide::Mine}) {
        auto const heading = out.size();
        out.push_back({Kind::Heading, side});
        size_t count = 0;
        for (auto i : order) {
            if (isShared(set.waypoints[i]) != (side == WaypointSide::Shared)) continue;
            ++count;
            if (!folded[static_cast<size_t>(side)]) out.push_back({Kind::Waypoint, side, i});
        }
        out[heading].count = count;
    }
    out.push_back({Kind::Heading, WaypointSide::Deleted, 0, deleted});
    if (!folded[static_cast<size_t>(WaypointSide::Deleted)])
        for (size_t i = 0; i < deleted; ++i) out.push_back({Kind::Deleted, WaypointSide::Deleted, i});
    return out;
}
// Coordinates the editor accepts.
inline constexpr int coordinateLimit = 30000000;

// Notices the local player's death from frame samples: alive to dead once.
class DeathWatch {
    bool wasAlive = true;
public:
    void reset() { wasAlive = true; }
    // True on the frame the player is first seen dead.
    bool update(bool alive) {
        bool died = wasAlive && !alive;
        wasAlive = alive;
        return died;
    }
};

// A file name for a server's waypoints: readable host and port, unsafe
// characters replaced. Empty when there is nothing to identify the server.
inline std::string serverFileName(std::string_view host, int port) {
    std::string name;
    for (unsigned char c : host) {
        if (name.size() >= 80) break;
        name += (std::isalnum(c) || c == '.' || c == '-') ? static_cast<char>(std::tolower(c)) : '_';
    }
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
    if (name.empty() || name.find_first_not_of('_') == std::string::npos || port <= 0 || port > 65535) return {};
    return name + "_" + std::to_string(port) + ".json";
}
}
