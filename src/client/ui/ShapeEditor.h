#pragma once
#include "overlay/ShapeCollection.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lamium::ui::shape {
using overlay::ShapeDefinition;

// The shape types offered for new shapes. Adding a type means adding an entry
// here and its fields below; the screen lists and edits types generically.
struct TypeInfo { std::string_view id, name, description, group; };
inline constexpr auto types = std::to_array<TypeInfo>({
    {"circle", "shape.circleName", "shape.type.circle", "shape.group.basic"},
    {"cylinder", "shape.cylinderName", "shape.type.cylinder", "shape.group.basic"},
    {"sphere", "shape.sphereName", "shape.type.sphere", "shape.group.basic"},
    {"box", "shape.boxName", "shape.type.box", "shape.group.basic"},
    {"cone", "shape.coneName", "shape.type.cone", "shape.group.basic"},
    {"frustum", "shape.frustumName", "shape.type.frustum", "shape.group.basic"},
    {"pyramid", "shape.pyramidName", "shape.type.pyramid", "shape.group.basic"},
    {"ellipsoid", "shape.ellipsoidName", "shape.type.ellipsoid", "shape.group.basic"},
    {"dome", "shape.domeName", "shape.type.dome", "shape.group.basic"},
    {"plane", "shape.planeName", "shape.type.plane", "shape.group.basic"},
});
inline int typeIndex(ShapeDefinition const& definition) {
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) {
        switch (spec->shape) {
        case overlay::Shape::Circle: return 0;
        case overlay::Shape::Cylinder: return 1;
        case overlay::Shape::Sphere: return 2;
        case overlay::Shape::Box: return 3;
        case overlay::Shape::Cone: return 4;
        case overlay::Shape::Frustum: return 5;
        case overlay::Shape::Pyramid: return 6;
        case overlay::Shape::Ellipsoid: return 7;
        case overlay::Shape::Dome: return 8;
        }
    }
    return 9;
}
// 5x5 type glyphs, row by row, in `types` order.
inline constexpr auto typeGlyphs = std::to_array<std::string_view>({
    ".###.#...##...##...#.###.", // circle: ring
    ".###.######...##...#.###.", // cylinder: lidded side view
    ".###.#...#######...#.###.", // sphere: globe with equator
    "######...##...##...######", // box: square
    "..#...#.#..#.#.#...######", // cone: apex
    ".###..#.#.#...##...######", // frustum: flat top
    "..#...###..###.##########", // pyramid: stepped
    "......###.#...#.###......", // ellipsoid: flat oval
    "...........###.##########", // dome: half disc on a base
    "######.#.#######.#.######", // plane: lattice
});
static_assert(typeGlyphs.size() == types.size());
// What lies around a shared shape's glyph (L-507), in units from the glyph's corner: a black edge along
// its outline, then its color in rings growing fainter. What the outline encloses stays empty.
inline constexpr std::array<float, 2> glyphFade{.6f, .25f};
struct GlowRun { int x = 0, y = 0, width = 0, ring = 0; }; // Ring 0: the edge
inline std::vector<GlowRun> glyphGlow(int type) {
    constexpr int rings = 1 + static_cast<int>(glyphFade.size()), from = -rings - 1, size = 10 + 2 * (rings + 1);
    auto const glyph = typeGlyphs[static_cast<size_t>(type)];
    constexpr int unseen = -1, solid = -2;
    std::array<int, size * size> at{}; // unseen, solid, or 1 + the ring; 0: outside
    at.fill(unseen);
    auto cell = [&](int x, int y) -> int& { return at[static_cast<size_t>((y - from) * size + (x - from))]; };
    auto within = [&](int x, int y) { return x >= from && y >= from && x < from + size && y < from + size; };
    constexpr std::array<std::pair<int, int>, 4> sides{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    std::vector<std::pair<int, int>> front, walk{{from, from}};
    for (int y = 0; y < 10; ++y) for (int x = 0; x < 10; ++x)
        if (glyph[static_cast<size_t>(y / 2 * 5 + x / 2)] == '#') { cell(x, y) = solid; front.push_back({x, y}); }
    cell(from, from) = 0;
    while (!walk.empty()) {
        auto const [x, y] = walk.back();
        walk.pop_back();
        for (auto [dx, dy] : sides)
            if (within(x + dx, y + dy) && cell(x + dx, y + dy) == unseen) { cell(x + dx, y + dy) = 0; walk.push_back({x + dx, y + dy}); }
    }
    for (int ring = 0; ring < rings; ++ring) {
        std::vector<std::pair<int, int>> next;
        for (auto [x, y] : front) for (auto [dx, dy] : sides)
            if (within(x + dx, y + dy) && cell(x + dx, y + dy) == 0) { cell(x + dx, y + dy) = ring + 1; next.push_back({x + dx, y + dy}); }
        front = std::move(next);
    }
    std::vector<GlowRun> out;
    for (int y = from; y < from + size; ++y) for (int x = from; x < from + size; ++x) {
        int const ring = cell(x, y);
        if (ring <= 0) continue;
        int const start = x;
        while (x + 1 < from + size && cell(x + 1, y) == ring) ++x;
        out.push_back({start, y, x - start + 1, ring - 1});
    }
    return out;
}

// Where a new shape's center comes from. It also chooses how the center snaps:
// the standing and targeted blocks use block centers, the exact position none.
enum class Reference { StandingBlock, ExactPosition, TargetBlock };
inline constexpr auto referenceLabels = std::to_array<std::string_view>({
    "shape.ref.standing", "shape.ref.exact", "shape.ref.target"});
inline overlay::Cell blockOf(overlay::Point p) {
    return {overlay::checkedCoordinate(std::floor(p.x)), overlay::checkedCoordinate(std::floor(p.y)),
            overlay::checkedCoordinate(std::floor(p.z))};
}
// Moves a definition to a reference point, keeping its type and dimensions.
inline void place(ShapeDefinition& definition, overlay::Point point, Reference reference) {
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) {
        spec->center = point;
        spec->snap = reference == Reference::ExactPosition ? overlay::Snap::Off : overlay::Snap::BlockCenter;
    } else {
        auto& plane = std::get<overlay::PlaneSpec>(definition.geometry);
        plane.origin = blockOf(point);
    }
}
// A type's defaults, keeping name, dimension and appearance of the source.
inline ShapeDefinition withType(ShapeDefinition definition, int type, overlay::Point point, Reference reference) {
    if (type == 9) definition.geometry = overlay::PlaneSpec{{}, 9, 9, 1, overlay::Plane::XZ};
    else {
        auto shape = static_cast<overlay::Shape>(type);
        double radius = 4, topRadius = 0, heightRadius = 0;
        int height = 5;
        bool dome = false;
        switch (shape) {
        case overlay::Shape::Box: height = 3; break;
        case overlay::Shape::Cone: height = 7; break;
        case overlay::Shape::Frustum: height = 6; topRadius = 2; break;
        case overlay::Shape::Pyramid: height = 5; break;
        case overlay::Shape::Ellipsoid: height = 1; heightRadius = 2; break;
        case overlay::Shape::Dome: height = 1; dome = true; break;
        default: break;
        }
        definition.geometry = overlay::ShapeSpec{shape, {}, overlay::Snap::BlockCenter, radius, height,
            overlay::Axis::Y, topRadius, heightRadius, dome};
    }
    place(definition, point, reference);
    return definition;
}

enum class Field { Type, Radius, Height, Snap, Width, Depth, Spacing, Orientation, X, Y, Z,
    Reference, MoveHere, Visible, Style, Color, TopRadius, VerticalRadius, Axis, Follow };
struct Row {
    enum class Kind { Group, Value, Switch, Button } kind;
    std::string_view label;
    Field field = Field::Type;
};
// Editor rows grouped as shape, position and display. A draft adds its type and
// takes the center reference instead of coordinates and a move action.
inline std::vector<Row> rows(ShapeDefinition const& definition, bool draft) {
    using Kind = Row::Kind;
    std::vector<Row> result;
    if (draft) {
        result.push_back({Kind::Group, "shape.group.type"});
        result.push_back({Kind::Value, "shape.field.type", Field::Type});
    }
    result.push_back({Kind::Group, "shape.group.shape"});
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) {
        result.push_back({Kind::Value, "shape.field.radius", Field::Radius});
        if (spec->shape == overlay::Shape::Cylinder || spec->shape == overlay::Shape::Box
            || overlay::shapeProfile(spec->shape) == overlay::Profile::Taper)
            result.push_back({Kind::Value, "shape.field.height", Field::Height});
        if (overlay::shapeProfile(spec->shape) == overlay::Profile::Taper)
            result.push_back({Kind::Value, "shape.field.topRadius", Field::TopRadius});
        if (spec->shape == overlay::Shape::Ellipsoid)
            result.push_back({Kind::Value, "shape.field.verticalRadius", Field::VerticalRadius});
        result.push_back({Kind::Value, "shape.field.snap", Field::Snap});
        result.push_back({Kind::Value, "shape.field.axis", Field::Axis});
    } else {
        result.push_back({Kind::Value, "shape.field.width", Field::Width});
        result.push_back({Kind::Value, "shape.field.depth", Field::Depth});
        result.push_back({Kind::Value, "shape.field.spacing", Field::Spacing});
        result.push_back({Kind::Value, "shape.field.orientation", Field::Orientation});
    }
    result.push_back({Kind::Group, "shape.group.position"});
    if (!draft) {
        result.push_back({Kind::Value, "X", Field::X});
        result.push_back({Kind::Value, "Y", Field::Y});
        result.push_back({Kind::Value, "Z", Field::Z});
    }
    result.push_back({Kind::Value, "shape.field.reference", Field::Reference});
    if (!draft) result.push_back({Kind::Button, "shape.field.moveHere", Field::MoveHere});
    if (!draft) result.push_back({Kind::Switch, "shape.field.follow", Field::Follow});
    result.push_back({Kind::Group, "shape.group.display"});
    if (!draft) result.push_back({Kind::Switch, "shape.field.visible", Field::Visible});
    result.push_back({Kind::Value, "shape.field.style", Field::Style});
    result.push_back({Kind::Value, "shape.field.color", Field::Color});
    return result;
}

struct Numeric { double value, minimum, maximum; bool integer = false; double step = 1; };
// A stored number as a field draws it: its decimals whatever its size (L-312),
// and no trailing zeros, so a typed 1.25 and a stepped 100.5 both read as stored.
inline std::string numberText(double value) {
    auto text = std::format("{:.3f}", value);
    text.erase(text.find_last_not_of('0') + 1);
    if (text.back() == '.') text.pop_back();
    return text;
}
inline std::optional<Numeric> numeric(ShapeDefinition const& definition, Field field) {
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) {
        switch (field) {
        case Field::X: return Numeric{spec->center.x, -30000000, 30000000};
        case Field::Y: return Numeric{spec->center.y, -30000000, 30000000};
        case Field::Z: return Numeric{spec->center.z, -30000000, 30000000};
        case Field::Radius: return Numeric{spec->radius, 0, 512, false, .5};
        case Field::Height: return Numeric{double(spec->height), 1, 512, true};
        case Field::TopRadius: return Numeric{spec->topRadius, 0, 512, false, .5};
        case Field::VerticalRadius: return Numeric{spec->heightRadius, 0, 512, false, .5};
        default: return {};
        }
    }
    auto const& plane = std::get<overlay::PlaneSpec>(definition.geometry);
    switch (field) {
    case Field::X: return Numeric{double(plane.origin.x), -30000000, 30000000, true};
    case Field::Y: return Numeric{double(plane.origin.y), -30000000, 30000000, true};
    case Field::Z: return Numeric{double(plane.origin.z), -30000000, 30000000, true};
    case Field::Width: return Numeric{double(plane.width), 1, 512, true};
    case Field::Depth: return Numeric{double(plane.depth), 1, 512, true};
    case Field::Spacing: return Numeric{double(plane.spacing), 1, 512, true};
    default: return {};
    }
}
// Throws std::invalid_argument when outside the field's range.
inline ShapeDefinition setNumber(ShapeDefinition definition, Field field, double number) {
    auto range = numeric(definition, field);
    if (!range || !std::isfinite(number) || number < range->minimum || number > range->maximum
        || (range->integer && std::trunc(number) != number)) throw std::invalid_argument("Invalid shape value");
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) {
        switch (field) {
        case Field::X: spec->center.x = number; break;
        case Field::Y: spec->center.y = number; break;
        case Field::Z: spec->center.z = number; break;
        case Field::Radius: spec->radius = number; break;
        case Field::Height: spec->height = static_cast<int>(number); break;
        case Field::TopRadius: spec->topRadius = number; break;
        case Field::VerticalRadius: spec->heightRadius = number; break;
        default: break;
        }
    } else {
        auto& plane = std::get<overlay::PlaneSpec>(definition.geometry);
        int value = static_cast<int>(number);
        switch (field) {
        case Field::X: plane.origin.x = value; break;
        case Field::Y: plane.origin.y = value; break;
        case Field::Z: plane.origin.z = value; break;
        case Field::Width: plane.width = value; break;
        case Field::Depth: plane.depth = value; break;
        case Field::Spacing: plane.spacing = value; break;
        default: break;
        }
    }
    return definition;
}
// Steps a number or cycles a choice. Type and reference are owned by the caller.
inline ShapeDefinition adjust(ShapeDefinition definition, Field field, int direction) {
    int step = direction < 0 ? -1 : 1;
    auto cycle = [&](auto value, int count) {
        return static_cast<decltype(value)>((static_cast<int>(value) + step + count) % count);
    };
    if (auto range = numeric(definition, field))
        return setNumber(definition, field, std::clamp(range->value + step * range->step, range->minimum, range->maximum));
    switch (field) {
    case Field::Snap:
        if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) spec->snap = cycle(spec->snap, 3);
        break;
    case Field::Orientation:
        if (auto plane = std::get_if<overlay::PlaneSpec>(&definition.geometry)) plane->plane = cycle(plane->plane, 3);
        break;
    case Field::Axis:
        if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) spec->axis = cycle(spec->axis, 3);
        break;
    case Field::Style: definition.style = cycle(definition.style, 2); break;
    case Field::Color: definition.color = cycle(definition.color, 4); break;
    case Field::Visible: definition.visible = !definition.visible; break;
    case Field::Follow: definition.follow = !definition.follow; break;
    default: break;
    }
    return definition;
}
inline constexpr auto snapLabels = std::to_array<std::string_view>({"shape.blockCenter", "shape.blockCorner", "shape.noSnap"});
inline constexpr auto orientationLabels = std::to_array<std::string_view>({"shape.plane.xz", "shape.plane.xy", "shape.plane.yz"});
inline constexpr auto axisLabels = std::to_array<std::string_view>({"shape.axis.y", "shape.axis.x", "shape.axis.z"});
inline constexpr auto styleLabels = std::to_array<std::string_view>({"shape.style.face", "shape.style.line"});
inline constexpr auto colorLabels = std::to_array<std::string_view>({"shape.color.cyan", "shape.color.yellow", "shape.color.pink", "shape.color.white"});
// The translation key of a choice value, or empty for numbers and actions.
inline std::string_view choiceLabel(ShapeDefinition const& definition, Field field, Reference reference) {
    switch (field) {
    case Field::Type: return types[typeIndex(definition)].name;
    case Field::Snap:
        if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) return snapLabels[static_cast<size_t>(spec->snap)];
        return {};
    case Field::Orientation:
        if (auto plane = std::get_if<overlay::PlaneSpec>(&definition.geometry)) return orientationLabels[static_cast<size_t>(plane->plane)];
        return {};
    case Field::Axis:
        if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) return axisLabels[static_cast<size_t>(spec->axis)];
        return {};
    case Field::Reference: return referenceLabels[static_cast<size_t>(reference)];
    case Field::Style: return styleLabels[static_cast<size_t>(definition.style)];
    case Field::Color: return colorLabels[static_cast<size_t>(definition.color)];
    default: return {};
    }
}

// Top-down block layout for the preview: one layer of a round shape relative
// to its center block, or a plane seen along its normal. Rows are merged into
// runs so a filled grid draws as few rectangles as possible.
struct PreviewRun { int u, v, length; };
struct Preview {
    std::vector<PreviewRun> runs;
    int cells = 0;
    int minU = 0, maxU = 0, minV = 0, maxV = 0; // Bounds over all layers.
    int lowLayer = 0, highLayer = 0;
};
inline Preview preview(ShapeDefinition const& definition, int layer) {
    Preview result;
    std::set<overlay::Cell> cells;
    overlay::Cell center{};
    // X/Z shapes preview in their own frame: the center permutes to a local
    // spec and the layer index runs in that frame.
    ShapeDefinition working = definition;
    if (auto local = std::get_if<overlay::ShapeSpec>(&working.geometry);
        local && local->axis != overlay::Axis::Y) {
        local->center = overlay::swapShapeAxes(local->center, local->axis);
        local->axis = overlay::Axis::Y;
    }
    auto spec = std::get_if<overlay::ShapeSpec>(&working.geometry);
    if (spec) {
        // Round shapes: only the requested layer, from the column model, so
        // large radii stay cheap. Bounds cover every column.
        auto columns = overlay::roundColumns(*spec);
        center = blockOf(overlay::snapped(spec->center, spec->snap));
        bool any = false;
        for (int x = columns.x0; x < columns.x0 + columns.width; ++x)
            for (int z = columns.z0; z < columns.z0 + columns.depth; ++z) {
                auto [lo, hi] = columns.at(x, z);
                if (lo > hi) continue;
                int u = x - center.x, v = z - center.z;
                if (!any) { result.minU = result.maxU = u; result.minV = result.maxV = v; any = true; }
                result.minU = std::min(result.minU, u); result.maxU = std::max(result.maxU, u);
                result.minV = std::min(result.minV, v); result.maxV = std::max(result.maxV, v);
            }
        if (!any) return result;
        result.lowLayer = columns.low - center.y;
        result.highLayer = columns.high - center.y;
        std::map<std::pair<int,int>, bool> layerCells;
        bool round = overlay::shapeProfile(spec->shape) == overlay::Profile::Round;
        for (auto const& c : overlay::roundLayer(columns, center.y + layer, round))
            layerCells[{c.z - center.z, c.x - center.x}] = true;
        result.cells = static_cast<int>(layerCells.size());
        for (auto it = layerCells.begin(); it != layerCells.end();) {
            auto [v, u] = it->first;
            int length = 1;
            auto next = std::next(it);
            while (next != layerCells.end() && next->first.first == v && next->first.second == u + length) { ++length; ++next; }
            result.runs.push_back({u, v, length});
            it = next;
        }
        return result;
    } else {
        auto const& plane = std::get<overlay::PlaneSpec>(definition.geometry);
        cells = overlay::shapeCells(definition);
        center = plane.origin;
    }
    auto project = [&](overlay::Cell c) -> std::array<int,3> { // u, v, layer
        if (spec) return {c.x - center.x, c.z - center.z, c.y - center.y};
        auto orientation = std::get<overlay::PlaneSpec>(definition.geometry).plane;
        if (orientation == overlay::Plane::XY) return {c.x - center.x, center.y - c.y, 0};
        if (orientation == overlay::Plane::YZ) return {c.z - center.z, center.y - c.y, 0};
        return {c.x - center.x, c.z - center.z, 0};
    };
    bool first = true;
    std::map<std::pair<int,int>, bool> layerCells;
    for (auto const& c : cells) {
        auto [u, v, l] = project(c);
        if (first) { result.minU = result.maxU = u; result.minV = result.maxV = v; result.lowLayer = result.highLayer = l; first = false; }
        result.minU = std::min(result.minU, u); result.maxU = std::max(result.maxU, u);
        result.minV = std::min(result.minV, v); result.maxV = std::max(result.maxV, v);
        result.lowLayer = std::min(result.lowLayer, l); result.highLayer = std::max(result.highLayer, l);
        if (l == layer) layerCells[{v, u}] = true;
    }
    result.cells = static_cast<int>(layerCells.size());
    for (auto it = layerCells.begin(); it != layerCells.end();) {
        auto [v, u] = it->first;
        int length = 1;
        auto next = std::next(it);
        while (next != layerCells.end() && next->first.first == v && next->first.second == u + length) { ++length; ++next; }
        result.runs.push_back({u, v, length});
        it = next;
    }
    return result;
}
}
