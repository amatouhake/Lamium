#pragma once
#include "features/information/ServerSupport.h"
#include "features/map/MapAreaImage.h"
#include "features/map/MapRegion.h"
#include "features/map/WorldMapView.h"
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>
namespace lamium::map { class SharedChunkCodec; }
namespace lamium::map::sharedMap {
// The shared map in the joined world (docs/SHARED-MAP.md): sends the player's
// own record while they share it, and receives what others shared. Client
// thread but for replies and the thread that reads and packs one's own regions.
void start();
void stop();
void frame(); // Every play frame, after the map recorded, and under Lamium's screens.
struct Status {
    information::Support seeing = information::Support::Outside, changing = information::Support::Outside;
    bool sharing = false;
    bool takingBack = false;     // The server has not said yet that it is done
    bool full = false;           // The server takes no more for now
    std::size_t regionsLeft = 0; // Of the old record
};
Status status();
// `before`: also what was recorded until now.
void share(bool before);
// `remove`: what this player shared here goes from the server.
void stopSharing(bool remove);
// Once, also while the map is not shared: every chunk the area touches.
void shareArea(MapLayer layer, area_image::Area area);

// ---- What others shared, on the maps ----
// All of it is empty while "Shared map" is off, and nothing is asked then.
// What a view shows of a layer now, in blocks: called every frame it does.
// Nothing is asked from the server before the first call in a world.
enum class Viewer { WorldMap, Area, Minimap };
void show(Viewer viewer, MapLayer layer, area_image::Area blocks);
std::optional<ExploredIndex::Bounds> reach(MapLayer layer);
std::vector<int> customDimensions();
// A chunk as someone shared it; false when none is here.
bool chunk(MapLayer layer, ChunkKey key, std::array<Column, 256>& out);
struct Land {
    Column column;
    std::string by;
    std::optional<int> daysAgo; // Not always known
};
std::optional<Land> land(MapLayer layer, int x, int z);
// Puts a region of `world`'s under one's own record, for the map store's
// thread. True when any of it shows.
bool fillUnder(unsigned world, MapLayer layer, RegionKey key, SharedChunkCodec& codec, RegionData& own);
}
