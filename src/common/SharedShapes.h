#pragma once
#include "common/Shared.h"
#include <bit>
#include <cmath>

namespace lamium::common {
// Shapes kept on the server for everyone there (docs/SHARED-SHAPES.md). The
// client's own ShapeDefinition with the same limits as its editor, checked at
// both ends: a large one costs every client.
inline constexpr std::size_t maxShapeName = 128;
inline constexpr int shapeSizeLimit = 512;
inline constexpr int planeBlockLimit = 250000;
inline constexpr std::uint8_t shapeColorCount = 4, shapeStyleCount = 2;
// The order of overlay::Shape, then the grid plane. Saved by name, sent by number: append only.
enum class SharedShapeType : std::uint8_t { Circle, Cylinder, Sphere, Box, Cone, Frustum, Pyramid, Ellipsoid, Dome, Plane, Count };
struct SharedShape {
    static constexpr std::size_t most = 32, mostDeleted = 100;
    static constexpr std::size_t mostBytes = 2 + maxShapeName + 4 + 3 + 24 + 1 + 1 + 24 + 4 + 1;
    std::string name;
    int dimension = 0;
    std::uint8_t color = 0, style = 0;
    SharedShapeType type = SharedShapeType::Sphere;
    double x = 0, y = 0, z = 0; // The center; of a plane its first block
    std::uint8_t axis = 0;      // Y, X, Z; of a plane XZ, XY, YZ
    // Not of a plane.
    std::uint8_t snap = 0; // Block center, block corner, off
    double radius = 4, topRadius = 0, heightRadius = 0;
    int height = 1;
    bool upperHalf = false;
    // Of a plane alone.
    int width = 1, depth = 1, spacing = 1;
    bool operator==(SharedShape const&) const = default;
};
inline bool sound(SharedShape const& s) {
    auto const size = [](double value, double low) { return value >= low && value <= shapeSizeLimit; }; // Not a number: no
    auto const at = [](double value) { return value >= -sharedCoordinateLimit && value <= sharedCoordinateLimit; };
    if (s.name.empty() || s.name.size() > maxShapeName || !plainText(s.name) || s.name.find_first_not_of(' ') == std::string::npos) return false;
    if (s.type >= SharedShapeType::Count || s.color >= shapeColorCount || s.style >= shapeStyleCount || s.dimension < 0 || s.axis > 2
        || !at(s.x) || !at(s.y) || !at(s.z)) return false;
    if (s.type == SharedShapeType::Plane)
        return size(s.width, 1) && size(s.depth, 1) && size(s.spacing, 1) && s.width * s.depth <= planeBlockLimit
            && std::trunc(s.x) == s.x && std::trunc(s.y) == s.y && std::trunc(s.z) == s.z;
    return s.snap <= 2 && size(s.radius, 0) && size(s.topRadius, 0) && size(s.heightRadius, 0) && size(s.height, 1);
}
inline void putThing(WireWriter& out, SharedShape const& s) {
    auto const real = [&](double value) { out.number(std::bit_cast<std::uint64_t>(value)); };
    out.text(s.name, maxShapeName);
    out.number(s.dimension);
    out.number(s.color);
    out.number(s.style);
    out.number(static_cast<std::uint8_t>(s.type));
    for (double value : {s.x, s.y, s.z}) real(value);
    out.number(s.axis);
    if (s.type == SharedShapeType::Plane) {
        for (int value : {s.width, s.depth, s.spacing}) out.number(value);
        return;
    }
    out.number(s.snap);
    for (double value : {s.radius, s.topRadius, s.heightRadius}) real(value);
    out.number(s.height);
    out.number(static_cast<std::uint8_t>(s.upperHalf));
}
inline SharedShape takeThing(WireReader& in, Kind<SharedShape>) {
    auto const real = [&] { return std::bit_cast<double>(in.number<std::uint64_t>()); };
    SharedShape s;
    s.name = in.text(maxShapeName);
    s.dimension = in.number<int>();
    s.color = in.number<std::uint8_t>();
    s.style = in.number<std::uint8_t>();
    s.type = static_cast<SharedShapeType>(in.number<std::uint8_t>());
    for (double* value : {&s.x, &s.y, &s.z}) *value = real();
    s.axis = in.number<std::uint8_t>();
    if (s.type == SharedShapeType::Plane) {
        for (int* value : {&s.width, &s.depth, &s.spacing}) *value = in.number<int>();
        return s;
    }
    s.snap = in.number<std::uint8_t>();
    for (double* value : {&s.radius, &s.topRadius, &s.heightRadius}) *value = real();
    s.height = in.number<int>();
    s.upperHalf = in.number<std::uint8_t>() != 0;
    return s;
}
inline bool isTemporary(SharedShape const&) { return false; }
inline void keepFixed(SharedShape&, SharedShape const&) {}
}
