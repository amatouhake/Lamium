#pragma once
#include "overlay/ShapeCollection.h"
#include <functional>

// What the renderer (WorldOverlay.cpp) takes from the shapes' session.
namespace lamium::overlay::shapes {
// The shape being created: drawn as lines and never saved.
inline constexpr ShapeId draftKey = ~ShapeId{0};
bool any();
// Once after the shapes were loaded again or the world was left: every uploaded mesh goes.
bool takeReload();
// Draws what is shown in a dimension, for the player's body in `feet`.
void draw(int dimension, Cell feet, std::function<void(ShapeId, ManagedShape const&)> const& drawOne);
// How many there are, drawn or not, and whether one is still there: for letting go of meshes.
size_t count();
bool held(ShapeId);
}
