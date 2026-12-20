#pragma once
#include "overlay/Geometry.h"
#include "features/interaction/RestrictionMode.h"
#include <atomic>
#include <cmath>
#include <optional>
namespace lamium::interaction {
enum class Axis { X, Y, Z };
inline Axis normalAxis(overlay::Face face) {
    switch (face) {
    case overlay::Face::West: case overlay::Face::East: return Axis::X;
    case overlay::Face::Down: case overlay::Face::Up: return Axis::Y;
    case overlay::Face::North: case overlay::Face::South: return Axis::Z;
    }
    throw std::invalid_argument("Unknown restriction face");
}
struct RestrictionRegion {
    RestrictionMode mode;
    overlay::Cell anchor; // the first block of the press
    Axis axis;
    int rows = 1; // Layer only: the anchor's row and the rows above it.
    bool operator==(RestrictionRegion const&) const = default;
    Axis effectiveAxis() const { return mode == RestrictionMode::Layer ? Axis::Y : axis; }
    bool contains(overlay::Cell cell) const {
        bool x = cell.x == anchor.x, y = cell.y == anchor.y, z = cell.z == anchor.z;
        switch (mode) {
        case RestrictionMode::Layer:
            return int64_t(cell.y) >= anchor.y && int64_t(cell.y) < int64_t(anchor.y) + rows;
        case RestrictionMode::Plane:
            switch (axis) { case Axis::X: return x; case Axis::Y: return y; case Axis::Z: return z; }
            break;
        case RestrictionMode::Line:
            switch (axis) { case Axis::X: return y && z; case Axis::Y: return x && z; case Axis::Z: return x && y; }
            break;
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
