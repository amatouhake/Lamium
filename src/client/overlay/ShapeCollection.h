#pragma once
#include <optional>
#include "overlay/Geometry.h"
#include <map>
#include <string>
#include <type_traits>
#include <variant>

namespace lamium::overlay {
struct PlaneSpec {
    Cell origin;
    int width = 9, depth = 9, spacing = 1;
    Plane plane = Plane::XZ;
};
// How a shape is drawn. Faces are translucent block faces with a faint outline;
// lines are the block edges only. Further styles may be appended.
enum class ShapeStyle { Face, Line };
enum class ShapeColor { Cyan, Yellow, Pink, White };
struct ShapeDefinition {
    std::string name;
    int dimension = 0;
    bool visible = true;
    std::variant<ShapeSpec, PlaneSpec> geometry = ShapeSpec{};
    ShapeStyle style = ShapeStyle::Face;
    ShapeColor color = ShapeColor::Cyan;
    bool follow = false; // Drawn around the player; the saved place stays (L-311).
};
// How far a following shape is drawn from its saved place, for feet in `feet`:
// whole blocks, so its cells keep their snap and its mesh needs no rebuild.
inline Cell followShift(ShapeDefinition const& definition, Cell feet) {
    if (auto spec = std::get_if<ShapeSpec>(&definition.geometry))
        return {feet.x - static_cast<int>(std::floor(spec->center.x)), feet.y - static_cast<int>(std::floor(spec->center.y)),
                feet.z - static_cast<int>(std::floor(spec->center.z))};
    auto const& origin = std::get<PlaneSpec>(definition.geometry).origin;
    return {feet.x - origin.x, feet.y - origin.y, feet.z - origin.z};
}
// Following ends where the shape is drawn: that place becomes its saved one.
inline ShapeDefinition settledAt(ShapeDefinition definition, Cell feet) {
    auto const shift = followShift(definition, feet);
    if (auto spec = std::get_if<ShapeSpec>(&definition.geometry)) {
        spec->center.x += shift.x;
        spec->center.y += shift.y;
        spec->center.z += shift.z;
    } else {
        auto& origin = std::get<PlaneSpec>(definition.geometry).origin;
        origin = {origin.x + shift.x, origin.y + shift.y, origin.z + shift.z};
    }
    definition.follow = false;
    return definition;
}
using ShapeId = uint64_t;
struct ManagedShape {
    ShapeDefinition definition;
    std::vector<Line> lines;
    std::vector<CellFace> faces;
    // Changes whenever the geometry or its appearance is regenerated, so a
    // renderer can keep uploaded meshes until then.
    uint64_t revision = 0;
};
// A shape seen from above (the maps, L-139): the box around its cells in
// world blocks, [x0, x1) by [z0, z1); nothing for an empty shape.
struct ShapeFootprint {
    int x0 = 0, z0 = 0, x1 = 0, z1 = 0;
    bool operator==(ShapeFootprint const&) const = default;
};
inline std::optional<ShapeFootprint> shapeFootprint(ManagedShape const& shape) {
    if (shape.faces.empty()) return std::nullopt;
    ShapeFootprint box{shape.faces.front().cell.x, shape.faces.front().cell.z, shape.faces.front().cell.x + 1,
                       shape.faces.front().cell.z + 1};
    for (auto const& face : shape.faces) {
        box.x0 = std::min(box.x0, face.cell.x); box.x1 = std::max(box.x1, face.cell.x + 1);
        box.z0 = std::min(box.z0, face.cell.z); box.z1 = std::max(box.z1, face.cell.z + 1);
    }
    return box;
}
// Whether a shape looks round from above, so the maps draw the ellipse in
// its footprint instead of the box (L-296): round shapes (sphere, ellipsoid)
// at any axis, a dome only upright, circular sections (circle, cylinder,
// cone, frustum) only along Y. Square sections and planes are boxes.
inline bool roundFromAbove(ShapeDefinition const& definition) {
    auto const* spec = std::get_if<ShapeSpec>(&definition.geometry);
    if (!spec) return false;
    if (spec->shape == Shape::Dome || spec->dome) return spec->axis == Axis::Y;
    if (shapeProfile(spec->shape) == Profile::Round) return true;
    return shapeSection(spec->shape) == CrossSection::Circle && spec->axis == Axis::Y;
}
// Display blocks for any definition: rings, sphere volume or plane grid.
inline std::set<Cell> shapeCells(ShapeDefinition const& definition) {
    return std::visit([](auto const& spec) {
        using Spec = std::decay_t<decltype(spec)>;
        if constexpr (std::is_same_v<Spec, ShapeSpec>) {
            if (spec.snap != Snap::BlockCenter && spec.snap != Snap::BlockCorner && spec.snap != Snap::Off)
                throw std::invalid_argument("Unknown shape snapping");
            std::set<Cell> cells;
            for (auto const& face : roundFaces(spec)) cells.insert(face.cell);
            return cells;
        } else {
            if (spec.plane != Plane::XZ && spec.plane != Plane::XY && spec.plane != Plane::YZ)
                throw std::invalid_argument("Unknown plane orientation");
            return gridPlane(spec.origin, spec.width, spec.depth, spec.spacing, spec.plane);
        }
    }, definition.geometry);
}

// A world-session collection. The owner must clear it on world exit, even when
// the next world's dimension has the same numeric ID. No game pointers live here.
// Mutations belong outside drawing; readers borrow immutable cached geometry.
class ShapeCollection {
    std::map<ShapeId, ManagedShape> shapes;
    ShapeId nextId = 1;
    uint64_t nextRevision = 1;
    size_t totalLines = 0;
    size_t maximumShapes, maximumLines;

    static void validateName(std::string const& name) {
        if (name.empty() || name.size() > 128 || name.find_first_not_of(' ') == std::string::npos)
            throw std::invalid_argument("Shape name must contain 1 to 128 bytes of visible text");
        for (unsigned char c : name) if (c < 32 || c == 127)
            throw std::invalid_argument("Shape name cannot contain control characters");
    }

    ManagedShape prepare(ShapeDefinition definition, size_t replacedLines = 0) {
        validateName(definition.name);
        if (definition.style != ShapeStyle::Face && definition.style != ShapeStyle::Line)
            throw std::invalid_argument("Unknown shape style");
        if (static_cast<unsigned>(definition.color) > static_cast<unsigned>(ShapeColor::White))
            throw std::invalid_argument("Unknown shape color");
        return build(std::move(definition), maximumLines - (totalLines - replacedLines), nextRevision++);
    }
public:
    static constexpr size_t defaultLines = 4000000;
    // What is drawn of a definition, in at most `available` lines; throws past them.
    static ManagedShape build(ShapeDefinition definition, size_t available, uint64_t revision) {
        std::vector<Line> lines;
        std::vector<CellFace> faces;
        if (auto spec = std::get_if<ShapeSpec>(&definition.geometry)) {
            // Round shapes come straight from their columns, never the volume.
            if (spec->snap != Snap::BlockCenter && spec->snap != Snap::BlockCorner && spec->snap != Snap::Off)
                throw std::invalid_argument("Unknown shape snapping");
            faces = roundFaces(*spec, available);
            lines = faceLines(faces, available);
        } else {
            auto cells = shapeCells(definition);
            lines = gridSurfaceLines(cells, available);
            faces = boundaryFaces(cells);
        }
        return {std::move(definition), std::move(lines), std::move(faces), revision};
    }
    explicit ShapeCollection(size_t shapeLimit = 32, size_t lineLimit = defaultLines)
        : maximumShapes(shapeLimit), maximumLines(lineLimit) {}
    auto const& entries() const { return shapes; }
    size_t lineCount() const { return totalLines; }
    ManagedShape const* find(ShapeId id) const {
        auto found = shapes.find(id);
        return found == shapes.end() ? nullptr : &found->second;
    }
    ShapeId add(ShapeDefinition definition) {
        if (shapes.size() >= maximumShapes || nextId == std::numeric_limits<ShapeId>::max())
            throw std::length_error("Shape collection is full");
        auto prepared = prepare(std::move(definition));
        auto count = prepared.lines.size();
        auto id = nextId;
        shapes.emplace(id, std::move(prepared));
        ++nextId;
        totalLines += count;
        return id;
    }
    void edit(ShapeId id, ShapeDefinition definition) {
        auto& existing = shapes.at(id);
        auto prepared = prepare(std::move(definition), existing.lines.size());
        auto count = totalLines - existing.lines.size() + prepared.lines.size();
        std::swap(existing, prepared);
        totalLines = count;
    }
    void setVisible(ShapeId id, bool visible) { shapes.at(id).definition.visible = visible; }
    void rename(ShapeId id, std::string name) {
        validateName(name);
        shapes.at(id).definition.name = std::move(name);
    }
    bool remove(ShapeId id) {
        auto found = shapes.find(id);
        if (found == shapes.end()) return false;
        totalLines -= found->second.lines.size();
        shapes.erase(found);
        return true;
    }
    void clear() { shapes.clear(); totalLines = 0; }
    void replace(std::vector<ShapeDefinition> definitions) {
        ShapeCollection replacement(maximumShapes,maximumLines);
        replacement.nextId = nextId;
        replacement.nextRevision = nextRevision;
        for (auto& definition : definitions) replacement.add(std::move(definition));
        shapes.swap(replacement.shapes);
        nextId = replacement.nextId;
        nextRevision = replacement.nextRevision;
        totalLines = replacement.totalLines;
    }
    template<class Draw> void forVisible(int dimension, Draw draw) const {
        for (auto const& [id, shape] : shapes)
            if (shape.definition.visible && shape.definition.dimension == dimension) draw(id, shape);
    }
};
}
