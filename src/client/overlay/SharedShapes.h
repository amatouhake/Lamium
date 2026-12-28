#pragma once
#include "common/SharedShapes.h"
#include "overlay/ShapeCollection.h"
#include <map>
#include <unordered_set>

namespace lamium::overlay {
// The shapes the server keeps for everyone (docs/SHARED-SHAPES.md) as this
// client draws them. Pure; ShapeSession.cpp keeps them in step with the server.
inline bool isShared(ShapeId id) { return common::isSharedId(id); }
// As the server keeps it; a size past the limits stays, and common::sound() says so.
inline common::SharedShape sharedForm(ShapeDefinition const& definition) {
    common::SharedShape out;
    out.name = common::plainPart(definition.name, common::maxShapeName);
    if (out.name.find_first_not_of(' ') == std::string::npos) out.name = "?";
    out.dimension = definition.dimension;
    out.color = static_cast<std::uint8_t>(definition.color);
    out.style = static_cast<std::uint8_t>(definition.style);
    if (auto const* spec = std::get_if<ShapeSpec>(&definition.geometry)) {
        out.type = static_cast<common::SharedShapeType>(spec->shape);
        out.x = spec->center.x;
        out.y = spec->center.y;
        out.z = spec->center.z;
        out.axis = static_cast<std::uint8_t>(spec->axis);
        out.snap = static_cast<std::uint8_t>(spec->snap);
        out.radius = spec->radius;
        out.topRadius = spec->topRadius;
        out.heightRadius = spec->heightRadius;
        out.height = spec->height;
        out.upperHalf = spec->dome;
        return out;
    }
    auto const& plane = std::get<PlaneSpec>(definition.geometry);
    out.type = common::SharedShapeType::Plane;
    out.x = plane.origin.x;
    out.y = plane.origin.y;
    out.z = plane.origin.z;
    out.axis = static_cast<std::uint8_t>(plane.plane);
    out.width = plane.width;
    out.depth = plane.depth;
    out.spacing = plane.spacing;
    return out;
}
// Of a sound one.
inline ShapeDefinition shapeFrom(common::SharedShape const& shape) {
    ShapeDefinition out;
    out.name = shape.name;
    out.dimension = shape.dimension;
    out.color = static_cast<ShapeColor>(shape.color);
    out.style = static_cast<ShapeStyle>(shape.style);
    if (shape.type == common::SharedShapeType::Plane)
        out.geometry = PlaneSpec{{static_cast<int>(shape.x), static_cast<int>(shape.y), static_cast<int>(shape.z)},
                                 shape.width, shape.depth, shape.spacing, static_cast<Plane>(shape.axis)};
    else
        out.geometry = ShapeSpec{static_cast<Shape>(shape.type), {shape.x, shape.y, shape.z}, static_cast<Snap>(shape.snap), shape.radius,
                                 shape.height, static_cast<Axis>(shape.axis), shape.topRadius, shape.heightRadius, shape.upperHalf};
    return out;
}
inline bool sameGeometry(common::SharedShape a, common::SharedShape b) {
    for (auto* shape : {&a, &b}) {
        shape->name.clear();
        shape->dimension = shape->color = shape->style = 0;
    }
    return a == b;
}
// The box from above without its blocks, for one that is not drawn.
inline ShapeFootprint roughFootprint(ShapeDefinition const& definition) {
    auto const low = [](double v) { return static_cast<int>(std::floor(v)); };
    auto const high = [](double v) { return static_cast<int>(std::ceil(v)); };
    if (auto const* spec = std::get_if<ShapeSpec>(&definition.geometry)) {
        double const reach = std::max(spec->radius, spec->topRadius);
        return {low(spec->center.x - reach), low(spec->center.z - reach), high(spec->center.x + reach), high(spec->center.z + reach)};
    }
    auto const& plane = std::get<PlaneSpec>(definition.geometry);
    int const x = plane.plane == Plane::YZ ? 1 : plane.width, z = plane.plane == Plane::XY ? 1 : plane.depth;
    return {plane.origin.x, plane.origin.z, plane.origin.x + x, plane.origin.z + z};
}
class SharedShapeSet {
public:
    struct Held {
        ManagedShape shape; // Its lines and faces are the last ones made; none while it does not fit
        std::string by;     // Who changed it last
        bool stale = true;  // To be made from its definition
        bool tooLarge = false; // Past the lines this client draws: listed, not drawn
        size_t room = 0;    // The lines there were then
    };
    struct Told {
        ShapeId id = 0;
        common::SharedShape shape;
        std::string by;
    };
    auto const& entries() const { return held; }
    Held const* find(ShapeId id) const {
        auto const found = held.find(id);
        return found == held.end() ? nullptr : &found->second;
    }
    void clear() { held.clear(); }
    void update(std::vector<Told> const& told, std::unordered_set<ShapeId> const& hidden) {
        std::map<ShapeId, Held> next;
        for (auto const& one : told) {
            Held at;
            auto const before = held.find(one.id);
            if (before != held.end()) at = std::move(before->second);
            auto const old = sharedForm(at.shape.definition);
            if (before == held.end() || old != one.shape) {
                if (before == held.end() || !sameGeometry(old, one.shape)) at.stale = true;
                at.shape.definition = shapeFrom(one.shape);
                at.shape.revision = ++revisions;
            }
            at.shape.definition.visible = !hidden.contains(one.id);
            at.by = one.by;
            next.emplace(one.id, std::move(at));
        }
        held = std::move(next);
    }
    // The player's own change, made at once; throws when it does not fit beside `ownLines`.
    void edit(ShapeId id, ShapeDefinition definition, size_t ownLines) {
        auto& at = held.at(id);
        definition.follow = false;
        definition.visible = at.shape.definition.visible;
        if (at.stale || !sameGeometry(sharedForm(at.shape.definition), sharedForm(definition))) {
            at.shape = ShapeCollection::build(std::move(definition), roomFor(at, ownLines), ++revisions);
            at.stale = at.tooLarge = false;
        } else {
            at.shape.definition = std::move(definition);
            at.shape.revision = ++revisions;
        }
    }
    // Makes at most one, since a large one takes a while. True when it did.
    bool makeOne(size_t ownLines) {
        for (auto& [id, at] : held) {
            size_t const room = roomFor(at, ownLines);
            if (!at.stale && !(at.tooLarge && room > at.room)) continue;
            at.stale = false;
            at.room = room;
            try {
                at.shape = ShapeCollection::build(at.shape.definition, room, ++revisions);
                at.tooLarge = false;
            } catch (std::exception const&) {
                at.shape.lines.clear();
                at.shape.faces.clear();
                at.shape.revision = ++revisions;
                at.tooLarge = true;
            }
            return true;
        }
        return false;
    }
private:
    std::map<ShapeId, Held> held;
    uint64_t revisions = 0; // Never starts again, so a mesh kept from before is not taken for a new one

    size_t roomFor(Held const& one, size_t ownLines) const {
        size_t used = ownLines;
        for (auto const& [id, at] : held) if (&at != &one) used += at.shape.lines.size();
        return used < ShapeCollection::defaultLines ? ShapeCollection::defaultLines - used : 0;
    }
};
}
