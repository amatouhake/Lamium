#pragma once
#include "features/map/MapMarks.h"
#include "features/map/Waypoints.h"
#include "features/schematic/Placement.h"
#include <cstdint>
#include <string>
#include <vector>

// Layers of the minimap and the world map beside waypoints (BACKLOG L-139):
// marks filled by the features that own them. A provider whose feature is
// off returns nothing, so its marks, and any selection or menu on them, go
// with it. Storage stays with each feature.
namespace lamium::map {
// Shared through the server side; placements are not yet (L-506).
inline bool isShared(MarkKey key) { return key.layer != MarkLayer::Placement && common::isSharedId(key.id); }
// A footprint mark: a schematic placement or a shape seen from above.
struct AreaMark {
    MarkKey key;
    schematic::Footprint area; // world blocks, [x0, x1) by [z0, z1)
    std::string name;
    std::uint32_t color = 0;
    bool visible = true;
    bool selected = false; // placements: the schematic's selected one
    bool round = false;    // shapes: drawn as the ellipse in the area (L-296)
    bool sideShown = true; // Off: only listed (its side of the list is switched off)
    std::string by{};      // Of a shared one: who changed it last
    bool shared() const { return isShared(key); }
};
// The map palette's cyan; the outline shape tells it from a waypoint.
inline constexpr std::uint32_t placementColor = waypointColors[5];
// Schematic placements in this dimension while Schematics are on. At most
// 64, and a footprint is arithmetic on the placement, so they are listed
// as they are.
std::vector<AreaMark> placementMarks(int dimension);
// Shapes in this dimension while shapes are drawn; their boxes are cached
// by the overlay until a shape changes.
std::vector<AreaMark> shapeMarks(int dimension);

// Actions the maps share. Each finds its entry by id when it runs: an
// entry that is gone is left alone (false).
bool toggleVisible(MarkKey key);
// Shows or hides several waypoints, placements and shapes, one save per kind
// (L-190); false when a save failed.
bool setVisible(std::vector<MarkKey> const& keys, bool visible);
// Deletes several waypoints, placements and shapes, one save per kind (the
// side panel's Delete for several rows); false when a save failed.
bool remove(std::vector<MarkKey> const& keys);
// Renames a placement or a shape (L-489); false when it is gone, the name is
// the same or the save failed. Waypoints are renamed through their own set.
bool rename(MarkKey key, std::string const& name);
// Makes a placement the schematic's selected one (keys, HUD, Check tab).
bool selectPlacement(MarkKey key);
}
