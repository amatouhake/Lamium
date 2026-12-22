#pragma once
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace lamium::map {
// The world map's right-click menus on the ground and on a mark (L-460),
// by what each item is, never by position. Order: the "here" actions lead,
// the two copies sit side by side, the outside seed map goes last on the
// ground and Delete last on a mark. Marks are renamed, shown or hidden,
// opened in their own screen and deleted (L-486; Rename chooses the mark and
// types in its name field, L-489); a placement also has its explicit
// move-target action. A line goes only before the items
// that leave the game or cannot be undone, and only between shown items.
// Pure.
enum class MenuItem { AddWaypoint, Teleport, CopyCoordinates, CopySeed, OpenSeedMap, Rename, UseMoveTarget, ToggleVisible, OpenScreen, Delete };
struct MenuEntry {
    MenuItem item;
    bool lineBefore = false;
};
namespace detail {
inline std::vector<MenuEntry> withLines(std::vector<MenuItem> const& items) {
    std::vector<MenuEntry> entries;
    for (auto item : items)
        entries.push_back({item, !entries.empty() && (item == MenuItem::OpenSeedMap || item == MenuItem::Delete)});
    return entries;
}
}
// teleport: this player may /tp there; seedItems: "Seed map link and seed copy" is on in a vanilla dimension.
inline std::vector<MenuEntry> groundMenu(bool teleport, bool seedItems) {
    std::vector<MenuItem> items{MenuItem::AddWaypoint};
    if (teleport) items.push_back(MenuItem::Teleport);
    items.push_back(MenuItem::CopyCoordinates);
    if (seedItems) { items.push_back(MenuItem::CopySeed); items.push_back(MenuItem::OpenSeedMap); }
    return detail::withLines(items);
}
inline std::vector<MenuEntry> waypointMenu(bool teleport) {
    std::vector<MenuItem> items{MenuItem::Rename, MenuItem::ToggleVisible};
    if (teleport) items.push_back(MenuItem::Teleport);
    items.push_back(MenuItem::CopyCoordinates);
    items.push_back(MenuItem::OpenScreen);
    items.push_back(MenuItem::Delete);
    return detail::withLines(items);
}
// A placed schematic or a shape is travelled to and copied as the middle of
// its footprint, not as a point inside the thing itself. Only a placement can
// be made the schematic move target.
inline std::vector<MenuEntry> areaMenu(bool teleport, bool placement) {
    std::vector<MenuItem> items;
    if (placement) items.push_back(MenuItem::UseMoveTarget);
    items.push_back(MenuItem::Rename);
    items.push_back(MenuItem::ToggleVisible);
    if (teleport) items.push_back(MenuItem::Teleport);
    items.push_back(MenuItem::CopyCoordinates);
    items.push_back(MenuItem::OpenScreen);
    items.push_back(MenuItem::Delete);
    return detail::withLines(items);
}
// The block whose center best stands for a footprint [v0, v1) on one axis.
inline int areaCenter(int v0, int v1) {
    return static_cast<int>(std::floor((v0 + v1 - 1) / 2.0));
}
// What "Copy coordinates" puts on the clipboard: ready for /tp, with "~"
// where the map has no height for the place.
inline std::string coordinatesText(int x, int y, int z, bool heightKnown) {
    return heightKnown ? std::format("{} {} {}", x, y, z) : std::format("{} ~ {}", x, z);
}
}
