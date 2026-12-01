#pragma once
#include "ui/SettingsRows.h"
#include <string_view>

namespace lamium::ui {
struct SettingsNavigation {
    int current = 0;
    int remembered = 0;

    void reopenNormal() { current = remembered; }
    void select(int index, bool temporary = false) {
        current = index;
        if (!temporary) remembered = index;
    }
};
// Navigation items: All, each section, then the tools pinned to the
// sidebar's bottom (Hotkeys, Shapes, Waypoints, Schematics, the world map,
// the HUD layout). The calculator opens from its row instead (L-220).
namespace nav {
inline constexpr int count = static_cast<int>(sections.size()) + 7;
inline constexpr int hotkeys = count - 6;
inline constexpr int shapes = count - 5;
inline constexpr int waypoints = count - 4;
inline constexpr int schematics = count - 3;
// The world map is never the current item: choosing it opens the map over
// the panel, and closing the map returns to where the settings were.
inline constexpr int worldMap = count - 2;
// The HUD layout editor replaces the whole panel.
inline constexpr int hud = count - 1;
// Views made of one world's data; outside a world they do not open (L-175).
inline constexpr bool needsWorld(int index) {
    return index == shapes || index == waypoints || index == schematics || index == worldMap || index == hud;
}
// The header button's label key: it says what Esc does (L-417). Back where
// Esc returns to the settings (a row page or the calculator reached from
// them) and on Waypoints opened from the map; Close where Esc closes the
// screen (the settings, a page opened by its key).
inline constexpr std::string_view headerButtonKey(bool escReturns, bool fromMap) {
    return fromMap ? "worldMap.back" : escReturns ? "backButton" : "closeButton";
}
// Tab's next item: cycles before the world map, skipping world views
// outside a world.
inline constexpr int next(int current, bool back, bool inWorld) {
    int index = current;
    do index = (index + (back ? worldMap - 1 : 1)) % worldMap;
    while (!inWorld && needsWorld(index));
    return index;
}
}
}
