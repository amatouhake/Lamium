#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace lamium::camera {
class FreeCameraPosition {
public:
    using Vector = std::array<double, 3>;
private:
    std::optional<Vector> reference;
    bool worldFixed = false;
    static bool finite(Vector const& value) {
        return std::all_of(value.begin(), value.end(), [](double v) { return std::isfinite(v); });
    }
public:
    static std::optional<Vector> interpolatedEye(Vector const& eye, Vector const& body, Vector const& interpolatedBody) {
        if (!finite(eye) || !finite(body) || !finite(interpolatedBody)) return {};
        Vector result{};
        for (size_t i = 0; i < 3; ++i) result[i] = interpolatedBody[i] + (eye[i] - body[i]);
        return finite(result) ? std::optional{result} : std::nullopt;
    }
    bool begin(Vector const& eye, bool fixed) {
        reset();
        if (!finite(eye)) return false;
        worldFixed = fixed;
        reference = fixed ? eye : Vector{};
        return true;
    }
    std::optional<Vector> position(Vector const& eye, Vector const& displacement) const {
        if (!reference || !finite(eye) || !finite(displacement)) return {};
        Vector target{};
        for (size_t i = 0; i < 3; ++i)
            target[i] = (*reference)[i] + displacement[i] + (worldFixed ? 0 : eye[i]);
        return finite(target) ? std::optional{target} : std::nullopt;
    }
    std::optional<Vector> offset(Vector const& eye, Vector const& displacement, bool fixed) {
        auto target = position(eye, displacement);
        if (!target) return {};
        if (worldFixed != fixed) {
            // Rebase the active session so changing the reference cannot jump
            // the camera back to its activation point.
            for (size_t i = 0; i < 3; ++i)
                (*reference)[i] = (*target)[i] - displacement[i] - (fixed ? 0 : eye[i]);
            worldFixed = fixed;
        }
        Vector result{};
        for (size_t i = 0; i < 3; ++i) result[i] = (*target)[i] - eye[i];
        return finite(result) ? std::optional{result} : std::nullopt;
    }
    void reset() { reference.reset(); }
};
// Where a FreeCamera move from `from` to `to` may end (L-227): the renderer
// queues no terrain once the camera's own column has no loaded chunk, so a
// move into such a column keeps only the horizontal axes that stay loaded
// and slides along the edge; height is never held. A camera already outside
// (its column unloaded under it) moves freely, so it can come back.
// `loaded(x, z)`: the column holding that point has a chunk.
template <class Loaded>
FreeCameraPosition::Vector keepInLoaded(FreeCameraPosition::Vector const& from, FreeCameraPosition::Vector const& to,
                                        Loaded const& loaded) {
    if (!loaded(from[0], from[2]) || loaded(to[0], to[2])) return to;
    if (loaded(to[0], from[2])) return {to[0], to[1], from[2]};
    if (loaded(from[0], to[2])) return {from[0], to[1], to[2]};
    return {from[0], to[1], from[2]};
}
}
