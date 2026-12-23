#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <optional>

namespace lamium {
// Session-owned displacement from the activation eye, never a player transform.
// The native adapter supplies the observed camera basis and elapsed seconds.
class DetachedCameraMotion {
public:
    using Vector = std::array<double, 3>;
private:
    mutable std::mutex mutex;
    std::optional<Vector> displacement;
    // Blocks per second; eased toward the input while Smooth camera is on (L-435).
    Vector velocity{};
    std::uint64_t owner = 0;
    static bool finite(Vector const& value) {
        return std::all_of(value.begin(), value.end(), [](double v) { return std::isfinite(v); });
    }
public:
    bool begin(std::uint64_t ownerId) {
        std::lock_guard lock{mutex};
        if (displacement || !ownerId) return false;
        displacement = Vector{};
        velocity = {};
        owner = ownerId;
        return true;
    }
    bool advance(std::uint64_t ownerId, Vector input, Vector const& right,
                 Vector const& up, Vector const& forward, double speed, double seconds, bool sprint = false,
                 double smoothing = 0) {
        std::lock_guard lock{mutex};
        if (!displacement) return false;
        if (owner != ownerId || !finite(input) || !finite(right) || !finite(up) || !finite(forward)
            || !std::isfinite(speed) || speed < 0 || !std::isfinite(seconds) || seconds < 0) {
            displacement.reset();
            return false;
        }
        // Clamp analog axes before combining them. Normalize in world space so
        // diagonals (and imperfect native basis lengths) never increase speed.
        for (auto& axis : input) axis = std::clamp(axis, -1.0, 1.0);
        Vector direction{};
        for (size_t i = 0; i < 3; ++i)
            direction[i] = input[0] * right[i] + input[1] * up[i] + input[2] * forward[i];
        double length = std::hypot(direction[0], direction[1], direction[2]);
        if (!std::isfinite(length)) { displacement.reset(); return false; }
        double step = std::min(seconds, .1);
        Vector wanted{};
        for (size_t i = 0; i < 3; ++i)
            wanted[i] = direction[i] / std::max(1.0, length) * std::min(speed, 100.0)
                * (sprint && input[2] > 0 && i != 1 ? 2.0 : 1.0);
        // Smooth camera: the velocity eases toward what the keys ask for, so
        // starting, stopping and speed changes glide instead of jumping.
        if (smoothing > 0 && std::isfinite(smoothing)) {
            double share = 1 - std::exp(-step / smoothing);
            bool settled = true;
            for (size_t i = 0; i < 3; ++i) {
                velocity[i] += (wanted[i] - velocity[i]) * share;
                if (std::abs(wanted[i] - velocity[i]) > 1e-3) settled = false;
            }
            if (settled) velocity = wanted;
        } else {
            velocity = wanted;
        }
        auto next = *displacement;
        for (size_t i = 0; i < 3; ++i) next[i] += velocity[i] * step;
        if (!finite(next)) { displacement.reset(); return false; }
        displacement = next;
        return true;
    }
    std::optional<Vector> snapshot() const {
        std::lock_guard lock{mutex};
        return displacement;
    }
    // Stops at once, keeping the position (a menu or focus loss).
    void halt() {
        std::lock_guard lock{mutex};
        velocity = {};
    }
    void cancel() {
        std::lock_guard lock{mutex};
        displacement.reset();
        velocity = {};
    }
};
}
