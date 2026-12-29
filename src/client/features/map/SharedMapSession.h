#pragma once
#include "features/information/ServerSupport.h"
#include "features/map/MapAreaImage.h"
#include "features/map/MapRegion.h"
#include <cstddef>
#include <vector>
namespace lamium::map::sharedMap {
// The shared map in the joined world (docs/SHARED-MAP.md): sends the player's
// own record while they share it, and receives what others shared. Client
// thread but for replies and the thread that reads and packs one's own regions.
void start();
void stop();
void frame(); // Every play frame, after the map recorded.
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
// The regions of others' record to have, the most wanted first; replaces the
// last ones. Nothing is asked from the server before the first call in a world.
void want(MapLayer layer, std::vector<RegionKey> const& regions);
}
