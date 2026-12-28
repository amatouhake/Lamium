#include "overlay/ShapeDocument.h"
#include "common/SharedShapes.h"
#include <nlohmann/json.hpp>

namespace lamium::overlay {
namespace {
using Json = nlohmann::json;
int integer(Json const& value) {
    if (!value.is_number_integer()) throw std::invalid_argument("Expected an integer");
    auto number = value.get<double>();
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
        throw std::out_of_range("Integer outside supported range");
    return static_cast<int>(number);
}
double number(Json const& value) {
    if (!value.is_number() || !std::isfinite(value.get<double>()))
        throw std::invalid_argument("Expected a finite number");
    return value.get<double>();
}
template<class Enum, size_t N> Enum named(Json const& value, std::array<std::string_view,N> const& names) {
    auto text = value.get<std::string>();
    auto found = std::find(names.begin(),names.end(),text);
    if (found == names.end()) throw std::invalid_argument("Unknown shape option");
    return static_cast<Enum>(found-names.begin());
}
constexpr std::array<std::string_view,9> types
    {"circle","cylinder","sphere","box","cone","frustum","pyramid","ellipsoid","dome"};
constexpr std::array<std::string_view,3> snaps{"block_center","block_corner","off"};
constexpr std::array<std::string_view,3> axes{"y","x","z"};
constexpr std::array<std::string_view,3> planes{"xz","xy","yz"};
constexpr std::array<std::string_view,2> styles{"face","line"};
constexpr std::array<std::string_view,4> colors{"cyan","yellow","pink","white"};
void triple(Json const& value) {
    if (!value.is_array() || value.size()!=3) throw std::invalid_argument("Expected three coordinates");
}
}
ShapeFile decodeShapeFile(std::string_view text) {
    if (text.size() > 1024*1024) throw std::length_error("Shape document exceeds size limit");
    auto root = Json::parse(text);
    if (!root.is_object() || integer(root.at("version")) != 1) throw std::invalid_argument("Unsupported shape document");
    auto const& entries = root.at("shapes");
    if (!entries.is_array() || entries.size()>32) throw std::length_error("Invalid shape collection size");
    std::vector<ShapeDefinition> result;
    for (auto const& entry : entries) {
        ShapeDefinition definition;
        definition.name = entry.at("name").get<std::string>();
        definition.dimension = integer(entry.at("dimension"));
        definition.visible = entry.at("visible").get<bool>();
        // Appearance fields arrived after version 1 files existed; absent means defaults.
        if (entry.contains("style")) definition.style = named<ShapeStyle>(entry.at("style"),styles);
        if (entry.contains("color")) definition.color = named<ShapeColor>(entry.at("color"),colors);
        if (entry.contains("follow")) definition.follow = entry.at("follow").get<bool>();
        auto const& geometry = entry.at("geometry");
        if (geometry.at("type") == "plane") {
            auto const& origin = geometry.at("origin"); triple(origin);
            definition.geometry = PlaneSpec{{integer(origin[0]),integer(origin[1]),integer(origin[2])},
                integer(geometry.at("width")),integer(geometry.at("depth")),integer(geometry.at("spacing")),
                named<Plane>(geometry.at("plane"),planes)};
        } else {
            auto const& center = geometry.at("center"); triple(center);
            ShapeSpec spec{named<Shape>(geometry.at("type"),types),
                {number(center[0]),number(center[1]),number(center[2])},named<Snap>(geometry.at("snap"),snaps),
                number(geometry.at("radius")),integer(geometry.at("height"))};
            // Axis and taper/round parameters arrived with the newer presets;
            // absent means the legacy Y-oriented shape.
            if (geometry.contains("axis")) spec.axis = named<Axis>(geometry.at("axis"),axes);
            if (geometry.contains("topRadius")) spec.topRadius = number(geometry.at("topRadius"));
            if (geometry.contains("heightRadius")) spec.heightRadius = number(geometry.at("heightRadius"));
            if (geometry.contains("dome")) spec.dome = geometry.at("dome").get<bool>();
            definition.geometry = spec;
        }
        result.push_back(std::move(definition));
    }
    ShapeCollection validation;
    validation.replace(result);
    ShapeFile file{std::move(result), {}};
    // Never a reason to refuse the player's own shapes.
    if (auto found = root.find("hiddenShared"); found != root.end() && found->is_array())
        for (auto const& id : *found)
            if (id.is_number_unsigned() && common::isSharedId(id.get<uint64_t>()) && file.hiddenShared.size() < common::SharedShape::most + common::SharedShape::mostDeleted)
                file.hiddenShared.push_back(id.get<uint64_t>());
    return file;
}
std::vector<ShapeDefinition> decodeShapes(std::string_view text) { return decodeShapeFile(text).shapes; }
std::string encodeShapes(std::vector<ShapeDefinition> const& definitions, std::vector<uint64_t> const& hiddenShared) {
    ShapeCollection validation;
    validation.replace(definitions);
    Json root{{"version",1},{"shapes",Json::array()}};
    for (auto const& definition : definitions) {
        Json geometry;
        if (auto spec = std::get_if<ShapeSpec>(&definition.geometry)) {
            geometry = {{"type",types.at(static_cast<size_t>(spec->shape))},
                {"center",{spec->center.x,spec->center.y,spec->center.z}},
                {"snap",snaps.at(static_cast<size_t>(spec->snap))},{"radius",spec->radius},{"height",spec->height},
                {"axis",axes.at(static_cast<size_t>(spec->axis))},{"topRadius",spec->topRadius},
                {"heightRadius",spec->heightRadius},{"dome",spec->dome}};
        } else {
            auto const& plane = std::get<PlaneSpec>(definition.geometry);
            geometry = {{"type","plane"},{"origin",{plane.origin.x,plane.origin.y,plane.origin.z}},
                {"width",plane.width},{"depth",plane.depth},{"spacing",plane.spacing},
                {"plane",planes.at(static_cast<size_t>(plane.plane))}};
        }
        root["shapes"].push_back({{"name",definition.name},{"dimension",definition.dimension},
            {"visible",definition.visible},{"style",styles.at(static_cast<size_t>(definition.style))},
            {"color",colors.at(static_cast<size_t>(definition.color))},{"geometry",std::move(geometry)}});
        // Written only when on: a file without following reads as before.
        if (definition.follow) root["shapes"].back()["follow"] = true;
    }
    if (!hiddenShared.empty()) root["hiddenShared"] = hiddenShared;
    return root.dump(2) + "\n";
}
}
