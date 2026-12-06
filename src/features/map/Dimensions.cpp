#include "features/map/Dimensions.h"
#include "features/map/MapRegion.h"
#include <nlohmann/json.hpp>

namespace lamium::map::dimensions {
namespace {
using Json = nlohmann::json;
constexpr size_t maxKnown = 64, maxIdentifier = 128;
bool integer(Json const& value, int low, int high, int& out) {
    if (!value.is_number_integer()) return false;
    auto number = value.get<long long>();
    if (number < low || number > high) return false;
    out = static_cast<int>(number);
    return true;
}
}
std::string encode(std::vector<Info> const& known) {
    Json list = Json::array();
    for (auto const& d : known)
        if (custom(d.id)) list.push_back({{"id", d.id}, {"identifier", d.identifier}, {"minY", d.minY}, {"maxY", d.maxY}});
    return Json{{"version", 1}, {"dimensions", list}}.dump(2);
}
std::vector<Info> decode(std::string_view text) {
    std::vector<Info> known;
    auto root = Json::parse(text, nullptr, false);
    if (!root.is_object()) return known;
    auto found = root.find("dimensions");
    if (found == root.end() || !found->is_array()) return known;
    for (auto const& entry : *found) {
        if (!entry.is_object() || known.size() >= maxKnown) continue;
        Info d;
        if (!integer(entry.value("id", Json()), 3, 1 << 30, d.id)) continue;
        if (auto name = entry.value("identifier", Json()); name.is_string()) d.identifier = name.get<std::string>().substr(0, maxIdentifier);
        int low = 0, high = 0;
        if (integer(entry.value("minY", Json()), customMinY, customMaxY, low) && integer(entry.value("maxY", Json()), customMinY, customMaxY, high)
            && low < high) {
            d.minY = low;
            d.maxY = high;
        }
        remember(known, d);
    }
    return known;
}
}
