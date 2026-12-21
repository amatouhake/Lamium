#pragma once
#include "overlay/Geometry.h"
#include "features/interaction/RestrictionMode.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
namespace lamium::interaction {
enum class Axis { X, Y, Z };
// The horizontal axis the view runs along (L-15: shapes follow the view, not
// the clicked face). Bedrock's yaw: 0 looks south (+Z), 90 west (-X).
inline int viewQuarter(float yaw) {
    if (!std::isfinite(yaw)) return 0;
    return static_cast<int>(std::floor(std::fmod(std::fmod(yaw + 45.f, 360.f) + 360.f, 360.f) / 90.f)) % 4;
}
inline Axis viewAxis(float yaw) { return viewQuarter(yaw) % 2 ? Axis::X : Axis::Z; }
// +1 when the view runs toward the axis' positive end (south or east).
inline int viewSign(float yaw) {
    int const quarter = viewQuarter(yaw);
    return quarter == 0 || quarter == 3 ? 1 : -1;
}
struct RestrictionRegion {
    RestrictionMode mode;
    overlay::Cell anchor; // the first block of the press
    Axis axis;            // Line and Wall: the horizontal axis of the view at the anchor
    // Rows beyond the anchor's (L-15, maintainer 2026-12-21): Line and Layer
    // reach up for a positive height and down for a negative one; a Wall
    // thickens away from the player, or toward them when negative.
    int height = 0;
    int sign = 1; // Wall: +1 when the view at the anchor ran toward the axis' positive end
    // Placement only: the first click's face, kept for the press with Keep to
    // the first face on (maintainer 2026-12-21), and whether the first block
    // took its cell's upper half, so a slab or stair placed from a side keeps
    // to that half.
    std::optional<unsigned char> face;
    bool upper = false;
    bool operator==(RestrictionRegion const&) const = default;
    Axis effectiveAxis() const { return mode == RestrictionMode::Layer ? Axis::Y : axis; }
    static bool within(int value, int from, int64_t extent) {
        int64_t const low = std::min<int64_t>(from, from + extent), high = std::max<int64_t>(from, from + extent);
        return value >= low && value <= high;
    }
    bool contains(overlay::Cell cell) const {
        bool const inRows = within(cell.y, anchor.y, height);
        bool const alongX = axis == Axis::X;
        switch (mode) {
        case RestrictionMode::Layer: return inRows;
        case RestrictionMode::Line: return inRows && (alongX ? cell.z == anchor.z : cell.x == anchor.x);
        case RestrictionMode::Wall:
            return alongX ? within(cell.x, anchor.x, int64_t(height) * sign) : within(cell.z, anchor.z, int64_t(height) * sign);
        }
        return false;
    }
    // Whether both allow the same cells, whichever block of them anchored.
    bool sameCells(RestrictionRegion const& other) const {
        if (mode != other.mode || height != other.height) return false;
        if (mode == RestrictionMode::Layer) return anchor.y == other.anchor.y;
        if (axis != other.axis) return false;
        bool const alongX = axis == Axis::X;
        if (mode == RestrictionMode::Line)
            return anchor.y == other.anchor.y && (alongX ? anchor.z == other.anchor.z : anchor.x == other.anchor.x);
        return (height == 0 || sign == other.sign) && (alongX ? anchor.x == other.anchor.x : anchor.z == other.anchor.z);
    }
    // The region's cell nearest `cell`, which the faces are drawn around: the
    // region never ends where the player aims away from it.
    overlay::Cell nearest(overlay::Cell cell) const {
        auto clampTo = [](int value, int from, int64_t extent) {
            int64_t const low = std::min<int64_t>(from, from + extent), high = std::max<int64_t>(from, from + extent);
            return static_cast<int>(std::clamp<int64_t>(value, low, high));
        };
        bool const alongX = axis == Axis::X;
        switch (mode) {
        case RestrictionMode::Layer: cell.y = clampTo(cell.y, anchor.y, height); break;
        case RestrictionMode::Line:
            cell.y = clampTo(cell.y, anchor.y, height);
            (alongX ? cell.z : cell.x) = alongX ? anchor.z : anchor.x;
            break;
        case RestrictionMode::Wall:
            if (alongX) cell.x = clampTo(cell.x, anchor.x, int64_t(height) * sign);
            else cell.z = clampTo(cell.z, anchor.z, int64_t(height) * sign);
            break;
        }
        return cell;
    }
    // Bounded preview only. The actual restriction is not range-limited.
    // Both consumers use contains(), so the displayed cells match enforcement.
    std::set<overlay::Cell> preview(int radius) const { return preview(anchor, radius); }
    std::set<overlay::Cell> preview(overlay::Cell center, int radius) const {
        if (radius < 0 || radius > 16) throw std::invalid_argument("Restriction preview radius must be 0..16");
        std::set<overlay::Cell> result;
        for (int dx=-radius;dx<=radius;++dx) for (int dy=-radius;dy<=radius;++dy) for (int dz=-radius;dz<=radius;++dz) {
            auto x = int64_t(center.x)+dx, y = int64_t(center.y)+dy, z = int64_t(center.z)+dz;
            constexpr auto low = int64_t(std::numeric_limits<int>::min())+1;
            constexpr auto high = int64_t(std::numeric_limits<int>::max())-1;
            if (x < low || x > high || y < low || y > high || z < low || z > high) continue;
            overlay::Cell cell{static_cast<int>(x),static_cast<int>(y),static_cast<int>(z)};
            if (contains(cell)) result.insert(cell);
        }
        return result;
    }
};
// Where the faces are drawn around: the cell aimed at, moved into the region.
// It stays while the aim is within `slack` cells and then follows only as far
// as needed, and stays when nothing within reach is aimed at, so sweeping the
// view does not make the faces jump (L-15).
inline overlay::Cell facesCenter(RestrictionRegion const& region, std::optional<overlay::Cell> before,
                                 std::optional<overlay::Cell> aimed, int slack = 2) {
    if (!aimed) return region.nearest(before.value_or(region.anchor));
    auto const to = region.nearest(*aimed);
    if (!before) return to;
    auto follow = [slack](int from, int target) {
        return static_cast<int>(std::clamp<int64_t>(from, int64_t(target) - slack, int64_t(target) + slack));
    };
    return region.nearest({follow(before->x, to.x), follow(before->y, to.y), follow(before->z, to.z)});
}
// L-15: the region lives for one press of the attack button. The first block
// mined in a press anchors it; a release or a new press ends it.
class PressAnchor {
public:
    // Forgets the anchor once its press is over.
    void follow(bool held, unsigned press) {
        if (anchored && (!held || press != anchorPress)) anchored.reset();
    }
    // Anchors on the first block of the current press; later blocks must lie
    // in that region.
    template <class Make>
    bool allows(overlay::Cell cell, bool held, unsigned press, Make&& make) {
        follow(held, press);
        if (!anchored) {
            if (!held) return true; // No press to anchor (an echo after release).
            anchored = make();
            anchorPress = press;
            ++anchorCount;
            return true;
        }
        return anchored->contains(cell);
    }
    std::optional<RestrictionRegion> const& region() const { return anchored; }
    // Counts anchorings, so the caller can time the faces from the latest one.
    unsigned anchors() const { return anchorCount; }
    void reset() { anchored.reset(); }
private:
    std::optional<RestrictionRegion> anchored;
    unsigned anchorPress = 0, anchorCount = 0;
};
// L-15: the region's faces fade in from the anchoring press over a moment,
// so a short press does not flash (no delay, maintainer 2026-12-21), show for
// 1.2 seconds, fading out over the last half second, and over a quarter
// second once the press is released. Stepped so a fading mesh is rebuilt a
// few times, not every frame. Returns the opacity, 0 while hidden.
inline constexpr float facesInSeconds = .15f, facesShownSeconds = 1.2f, facesFadeSeconds = .5f, facesReleaseSeconds = .25f;
inline constexpr int facesFadeSteps = 8;
inline float facesStep(float left) { return left >= 1 ? 1.f : left <= 0 ? 0.f : std::ceil(left * facesFadeSteps) / facesFadeSteps; }
inline float facesOpacity(float sinceAnchor, std::optional<float> sinceRelease = std::nullopt) {
    if (!(sinceAnchor >= 0) || sinceAnchor >= facesShownSeconds) return 0.f; // NaN hides
    float opacity = std::min(facesStep(sinceAnchor / facesInSeconds), facesStep((facesShownSeconds - sinceAnchor) / facesFadeSeconds));
    if (sinceRelease) opacity = std::min(opacity, facesStep(1 - *sinceRelease / facesReleaseSeconds));
    return opacity;
}
// Follows one restriction's press for the faces: when its region anchored and
// when the press let go, so the faces can fade after the region is gone.
class FacesTimer {
public:
    // region: the press's region now, empty once released; anchors: the
    // anchor's count (PressAnchor::anchors); now: seconds on any steady clock.
    std::optional<std::pair<RestrictionRegion, float>> at(std::optional<RestrictionRegion> const& region, unsigned anchors, double now) {
        if (anchors != seen) {
            seen = anchors;
            if (region) {
                // Pressed again over the same cells while they still show: carry
                // on from there instead of fading in anew (maintainer 2026-12-21).
                float const before = shown && shown->sameCells(*region)
                    ? facesOpacity(static_cast<float>(now - anchoredAt), releasedAt ? std::optional<float>(static_cast<float>(now - *releasedAt)) : std::nullopt)
                    : 0.f;
                shown = region;
                anchoredAt = now - before * facesInSeconds;
                releasedAt.reset();
            }
        }
        if (!shown) return std::nullopt;
        if (!region && !releasedAt) releasedAt = now;
        auto const sinceRelease = releasedAt ? std::optional<float>(static_cast<float>(now - *releasedAt)) : std::nullopt;
        float const opacity = facesOpacity(static_cast<float>(now - anchoredAt), sinceRelease);
        if (opacity > 0) return std::pair{*shown, opacity};
        if (releasedAt || now - anchoredAt > facesShownSeconds) shown.reset();
        return std::nullopt;
    }
    void reset() { shown.reset(); releasedAt.reset(); }
private:
    std::optional<RestrictionRegion> shown;
    unsigned seen = 0;
    double anchoredAt = 0;
    std::optional<double> releasedAt;
};
// L-15 placement: where a held placement goes inside the region, so what
// happens matches where the player aims (maintainer 2026-12-21). The game's
// own target (the cell on the face the crosshair hits, from its hit test,
// which knows slabs and other shapes) when it lies in the region and is free;
// otherwise the free cell in the region along the view nearest the aimed
// point, before it and within reach, that has a solid neighbor to click.
// Faces as Bedrock numbers them: down, up, north, south, west, east.
inline constexpr std::array<std::array<int,3>,6> faceOffsets{{{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}}};
// The view's direction from Bedrock's pitch (positive looks down) and yaw.
inline std::array<double,3> lookDirection(float pitchDegrees, float yawDegrees) {
    double const pitch = pitchDegrees * std::numbers::pi / 180, yaw = yawDegrees * std::numbers::pi / 180;
    return {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}
struct PlacementTarget {
    overlay::Cell cell, neighbor; // the cell placed into and the block clicked
    unsigned char face = 1;       // the neighbor's face clicked
    std::array<float,3> click{};  // the click on that face, relative to the neighbor
    bool operator==(PlacementTarget const&) const = default;
};
// free(cell): nothing there to keep (air or a block built over) and not the
// player's own space. solid(cell): a block that can be clicked to place on.
// limit: how far the view reaches, to the aimed point or the game's reach.
// lands(cell, neighbor, face): a click on that face of the neighbor puts the
// block only where it may go (not outside the region, as a slab merging
// into a slab there; Landing).
// With the region's face set, only faces pointing that way are clicked.
// Which half of its cell the first click put its block in: a click on a top
// face places low, on a bottom face high, on a side by the height it hit.
inline bool upperHalf(unsigned char face, float clickY) { return face == 0 || (face > 1 && clickY > .5f); }
// Whether a click on this face can put a slab or stair in the wanted half: a
// top face always places low, a bottom face high, a side either way (atHalf).
inline bool givesHalf(unsigned char face, bool upper) { return face > 1 || upper == (face == 0); }
// A side click moved to the first block's half, so a slab or stair placed
// from a side keeps to the half the first one took (maintainer 2026-12-21:
// slabs came out in either half).
inline PlacementTarget atHalf(PlacementTarget target, bool upper) {
    if (target.face > 1) target.click[1] = upper ? .75f : .25f;
    return target;
}
// How a block of the held kind takes the held one into its own cell: not at
// all, surely (a slab through its open face, a block that counts its pieces
// while it has room), or maybe (one whose room is not known: a full one sends
// the new one onto its face).
enum class Takes { No, Yes, Maybe };
// Every cell a click may put the held block into: the clicked cell when it
// can be built over or takes it, the cell on the face otherwise (when free,
// or when the block there takes it), both for a maybe. Empty: nothing placed,
// also when the click would merge and `merges` is off (slabs, L-15).
struct Landing {
    std::optional<overlay::Cell> into, orInto;
    template <class Allowed> bool allows(Allowed&& allowed) const {
        return into && allowed(*into) && (!orInto || allowed(*orInto));
    }
};
inline Landing landing(overlay::Cell clicked, overlay::Cell onFace, bool builtOver, Takes clickedTakes, Takes faceTakes, bool faceFree,
                       bool merges = true) {
    if (!merges && !builtOver && (clickedTakes != Takes::No || (!faceFree && faceTakes != Takes::No))) return {};
    if (builtOver || clickedTakes == Takes::Yes) return {clicked, std::nullopt};
    bool const onFaceTaken = faceFree || faceTakes != Takes::No;
    if (clickedTakes == Takes::Maybe) return {clicked, onFaceTaken ? std::optional(onFace) : std::nullopt};
    if (onFaceTaken) return {onFace, std::nullopt};
    return {};
}
struct LandsOnFace {
    bool operator()(overlay::Cell, overlay::Cell, unsigned char) const { return true; }
};
template <class Free, class Solid, class Lands = LandsOnFace>
std::optional<PlacementTarget> placementTarget(RestrictionRegion const& region, std::array<double,3> eye,
                                               std::array<double,3> dir, double limit, Free&& free, Solid&& solid,
                                               std::optional<PlacementTarget> const& aimed = std::nullopt, Lands lands = {}) {
    auto const faceKept = [&](unsigned char face) { return !region.face || face == *region.face; };
    if (aimed && faceKept(aimed->face) && region.contains(aimed->cell) && free(aimed->cell)) return aimed;
    double const length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(length > 1e-9) || !(limit > 0) || limit > 64) return std::nullopt;
    for (auto& d : dir) d /= length;
    std::array<int64_t,3> at{}, step{};
    std::array<double,3> next{}, delta{};
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(eye[k]) || std::abs(eye[k]) > 3e7) return std::nullopt;
        at[k] = static_cast<int64_t>(std::floor(eye[k]));
        step[k] = dir[k] > 0 ? 1 : dir[k] < 0 ? -1 : 0;
        delta[k] = step[k] ? std::abs(1 / dir[k]) : INFINITY;
        next[k] = step[k] > 0 ? (static_cast<double>(at[k]) + 1 - eye[k]) * delta[k]
                : step[k] < 0 ? (eye[k] - static_cast<double>(at[k])) * delta[k] : INFINITY;
    }
    std::optional<PlacementTarget> best;
    double entered = 0;
    for (int guard = 0; guard < 256 && entered < limit; ++guard) {
        overlay::Cell const cell{static_cast<int>(at[0]), static_cast<int>(at[1]), static_cast<int>(at[2])};
        if (guard > 0 && region.contains(cell) && free(cell)) {
            std::optional<PlacementTarget> here;
            double bestDistance = INFINITY;
            for (unsigned char d = 0; d < 6; ++d) {
                auto const& o = faceOffsets[d];
                overlay::Cell const neighbor{cell.x + o[0], cell.y + o[1], cell.z + o[2]};
                unsigned char const face = d ^ 1; // the neighbor's face toward the cell
                if (!faceKept(face) || !solid(neighbor) || !lands(cell, neighbor, face)) continue;
                auto const& f = faceOffsets[face];
                std::array<float,3> click{.5f + .5f * f[0], .5f + .5f * f[1], .5f + .5f * f[2]};
                double distance = 0;
                for (int k = 0; k < 3; ++k) {
                    double const c = (k == 0 ? neighbor.x : k == 1 ? neighbor.y : neighbor.z) + click[k] - eye[k];
                    distance += c * c;
                }
                if (distance < bestDistance) bestDistance = distance, here = PlacementTarget{cell, neighbor, face, click};
            }
            if (here) best = here; // a later one lies nearer the aimed point
        }
        int const k = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        entered = next[k];
        next[k] += delta[k];
        at[k] += step[k];
    }
    return best;
}
// L-15: the shared shape key. A release steps the shape once, unless the
// wheel turned it while the key was held; the held key takes the wheel from
// the hotbar. The wheel arrives on the window's input thread, the key on the
// client thread.
struct ShapeKey {
    std::atomic<bool> down{false}, turned{false};
    void press() { turned = false; down = true; }
    // Whether the held key takes this wheel notch.
    bool wheel() {
        if (!down.load()) return false;
        turned = true;
        return true;
    }
    // Steps to take at the release: one, or none after the wheel.
    int release() {
        bool was = down.exchange(false);
        return was && !turned.exchange(false) ? 1 : 0;
    }
    void clear() { down = false; turned = false; }
};
}
