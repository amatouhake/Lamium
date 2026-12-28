#pragma once
#include "features/map/Waypoints.h"
#include "settings/Settings.h"
#include <optional>
#include <string>
#include <vector>
class MinecraftUIRenderContext;
class IClientInstance;
namespace lamium::map::markers {
// Waypoint markers in the world (BACKLOG L-60 step 5b): a diamond in the
// waypoint's color with its distance, the name when the crosshair is near.
// Drawn on the HUD from the camera copied at the last world render.
void draw(MinecraftUIRenderContext&, float width, float height, Settings::Map const&);
// A waypoint the world display shows now: where (its block's middle, its Y),
// how far by the distance setting, and how it is drawn.
struct WorldMark {
    double x, y, z, distance;
    std::string name;
    int color;
    bool temporary, cross; // cross: a death point, drawn as a cross
    bool shared = false;
};
// The waypoints the diamonds show: none while the world display is off or
// flipped off by the held key, the HUD is hidden (F1, FreeCamera's hide) or
// no world was rendered yet; else those within "Show up to", converted
// across dimensions when that is on. The light beams (L-483) use the same.
std::vector<WorldMark> shown(IClientInstance&, Settings::Map const&);
// One screen pixel's size one block from the eye, from the last HUD frame.
double pixelAtUnitDistance();
// The camera of the last world render, in world space; other HUD labels
// in the world (schematic entities) project with it.
std::optional<CameraView> lastCamera();
// The hold key hides them while held.
void setHidden(bool held);
void start();
void stop();
}
