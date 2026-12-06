#include "features/map/DimensionSession.h"
#include "features/map/MapRegion.h"
#include "features/map/WaypointSession.h"
#include "app/AtomicFile.h"
#include "app/Runtime.h"
#include "ui/Localization.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/dimension/Dimension.h"
#include <filesystem>
#include <fstream>
#include <mutex>

namespace lamium::map::dimensions {
namespace {
std::mutex mutex;
unsigned world = 0;
std::optional<std::filesystem::path> file;
std::vector<Info> remembered;
int lastDimension = -1;
void log(std::string const& text) {
    try { Runtime::instance().self().getLogger().warn("Dimensions: {}", text); } catch (...) {}
}
// Follows the joined world: reads its remembered dimensions. Between worlds
// (left, the next not joined yet) nothing is remembered or written. Caller holds the lock.
bool follow() {
    auto place = waypoints::place();
    if (!place.active) {
        world = 0;
        remembered.clear();
        lastDimension = -1;
        file.reset();
        return false;
    }
    if (place.world == world) return true;
    world = place.world;
    remembered.clear();
    lastDimension = -1;
    file.reset();
    if (!place.mapFolder) return true;
    file = *place.mapFolder / "dimensions.json";
    std::error_code error;
    if (!std::filesystem::exists(*file, error)) return true;
    std::ifstream in(*file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    remembered = decode(text);
    return true;
}
}
void frame(IClientInstance& client) {
    auto* player = client.getLocalPlayer();
    std::lock_guard lock(mutex);
    if (!follow() || !player) return;
    int id = static_cast<int>(player->getDimensionId());
    if (id == lastDimension) return;
    lastDimension = id;
    if (!custom(id)) return;
    auto& dimension = player->getDimension();
    Info seen{id, dimension.mName.get(), dimension.mHeightRange->mMin, dimension.mHeightRange->mMax - 1};
    if (seen.minY >= seen.maxY || seen.minY < customMinY || seen.maxY > customMaxY) {
        seen.minY = heightMin(id);
        seen.maxY = heightMax(id);
    }
    if (!remember(remembered, seen) || !file) return;
    try {
        std::filesystem::create_directories(file->parent_path());
        writeFileReplacing(*file, encode(remembered), "dimensions");
    } catch (std::exception const& error) { log(std::string("could not save: ") + error.what()); }
}
std::vector<Info> known() {
    std::lock_guard lock(mutex);
    return remembered;
}
Info info(int id) {
    std::lock_guard lock(mutex);
    for (auto const& d : remembered)
        if (d.id == id) return d;
    return {id, {}, heightMin(id), heightMax(id)};
}
std::string label(int id, bool mapWords) {
    if (!custom(id)) {
        if (mapWords) return ui::translated(id == 1 ? "worldMap.nether" : id == 2 ? "worldMap.end" : "worldMap.overworld");
        return ui::translated(id == 1 ? "dimension.nether" : id == 2 ? "dimension.end" : "dimension.overworld");
    }
    auto name = displayName(info(id).identifier);
    return name.empty() ? ui::translated("dimension.custom", id) : name;
}
}
