#pragma once
#include "overlay/Geometry.h"
#include "features/interaction/RestrictionMode.h"
#include <array>
#include <atomic>
#include <cmath>
#include <numbers>
#include <optional>
namespace lamium::interaction {
enum class Axis { X, Y, Z };
// The horizontal axis the view runs along (L-15: shapes follow the view, not
// the clicked face). Bedrock's yaw: 0 looks south (+Z), 90 west (-X).
inline Axis viewAxis(float yaw) {
    if (!std::isfinite(yaw)) return Axis::Z;
    int quarter = static_cast<int>(std::floor(std::fmod(std::fmod(yaw + 45.f, 360.f) + 360.f, 360.f) / 90.f)) % 4;
    return quarter % 2 ? Axis::X : Axis::Z;
}
struct RestrictionRegion {
    RestrictionMode mode;
    overlay::Cell anchor; // the first block of the press
    Axis axis;            // Line and Wall: the horizontal axis of the view at the anchor
    int rows = 1;         // Layer and Line: the anchor's row and the rows above it
    bool operator==(RestrictionRegion const&) const = default;
    Axis effectiveAxis() const { return mode == RestrictionMode::Layer ? Axis::Y : axis; }
    bool contains(overlay::Cell cell) const {
        bool const inRows = int64_t(cell.y) >= anchor.y && int64_t(cell.y) < int64_t(anchor.y) + rows;
        bool const alongX = axis == Axis::X;
        switch (mode) {
        case RestrictionMode::Layer: return inRows;
        case RestrictionMode::Line: return inRows && (alongX ? cell.z == anchor.z : cell.x == anchor.x);
        case RestrictionMode::Wall: return alongX ? cell.x == anchor.x : cell.z == anchor.z;
        }
        return false;
    }
    // Bounded preview only. The actual restriction is not range-limited.
    // Both consumers use contains(), so the displayed cells match enforcement.
    std::set<overlay::Cell> preview(int radius) const {
        if (radius < 0 || radius > 16) throw std::invalid_argument("Restriction preview radius must be 0..16");
        std::set<overlay::Cell> result;
        for (int dx=-radius;dx<=radius;++dx) for (int dy=-radius;dy<=radius;++dy) for (int dz=-radius;dz<=radius;++dz) {
            auto x = int64_t(anchor.x)+dx, y = int64_t(anchor.y)+dy, z = int64_t(anchor.z)+dz;
            constexpr auto low = int64_t(std::numeric_limits<int>::min())+1;
            constexpr auto high = int64_t(std::numeric_limits<int>::max())-1;
            if (x < low || x > high || y < low || y > high || z < low || z > high) continue;
            overlay::Cell cell{static_cast<int>(x),static_cast<int>(y),static_cast<int>(z)};
            if (contains(cell)) result.insert(cell);
        }
        return result;
    }
};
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
// L-15: the region's faces show when a press anchors it, for two seconds, and
// fade out over the last half second. Stepped so a fading mesh is rebuilt a
// few times, not every frame. Returns the opacity, 0 once hidden.
inline constexpr float facesShownSeconds = 2.f, facesFadeSeconds = .5f;
inline constexpr int facesFadeSteps = 8;
inline float facesOpacity(float elapsed) {
    if (!(elapsed >= 0)) return elapsed < 0 ? 1.f : 0.f; // NaN hides
    if (elapsed >= facesShownSeconds) return 0.f;
    float left = (facesShownSeconds - elapsed) / facesFadeSeconds;
    if (left >= 1) return 1.f;
    return std::ceil(left * facesFadeSteps) / facesFadeSteps;
}
// L-15 placement: where a held placement goes inside the region. The first
// cell along the view, within reach, that lies in the region, is free and has
// a solid neighbor to click; the ray stops at the first solid cell, as the
// player cannot place through a block. Faces as Bedrock numbers them: down,
// up, north, south, west, east.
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
// player's own space. blocks(cell): a block the view cannot pass, an
// interactive one too. solid(cell): a block that can be clicked to place on.
template <class Free, class Blocks, class Solid>
std::optional<PlacementTarget> placementTarget(RestrictionRegion const& region, std::array<double,3> eye,
                                               std::array<double,3> dir, double reach, Free&& free, Blocks&& blocks,
                                               Solid&& solid) {
    double const length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(length > 1e-9) || !(reach > 0) || reach > 64) return std::nullopt;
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
    double travelled = 0;
    for (int guard = 0; guard < 256 && travelled <= reach; ++guard) {
        overlay::Cell const cell{static_cast<int>(at[0]), static_cast<int>(at[1]), static_cast<int>(at[2])};
        if (guard > 0 && blocks(cell)) return std::nullopt;
        if (region.contains(cell) && free(cell)) {
            std::optional<PlacementTarget> best;
            double bestDistance = INFINITY;
            for (unsigned char d = 0; d < 6; ++d) {
                auto const& o = faceOffsets[d];
                overlay::Cell const neighbor{cell.x + o[0], cell.y + o[1], cell.z + o[2]};
                if (!solid(neighbor)) continue;
                unsigned char const face = d ^ 1; // the neighbor's face toward the cell
                auto const& f = faceOffsets[face];
                std::array<float,3> click{.5f + .5f * f[0], .5f + .5f * f[1], .5f + .5f * f[2]};
                double distance = 0;
                for (int k = 0; k < 3; ++k) {
                    double const c = (k == 0 ? neighbor.x : k == 1 ? neighbor.y : neighbor.z) + click[k] - eye[k];
                    distance += c * c;
                }
                if (distance < bestDistance) bestDistance = distance, best = PlacementTarget{cell, neighbor, face, click};
            }
            if (best) return best;
        }
        int const k = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        travelled = next[k];
        next[k] += delta[k];
        at[k] += step[k];
    }
    return std::nullopt;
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
