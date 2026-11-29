#pragma once
// Missing schematic entities drawn as their game models with light-blue part
// outlines, without a live entity (BACKLOG L-115). The model comes from the
// data-driven renderer named like the entity; the pose from the bone rest
// values and the constant parts of the entity's setup animations.
#include "features/schematic/Placement.h"
#include "mc/deps/core/math/Vec3.h"
#include <glm/vec3.hpp>
#include <array>
#include <functional>
#include <string>
#include <vector>

class IClientInstance;
class ScreenContext;
namespace lamium::schematic::models {
struct Spot {
    Position at;            // world position of the feet
    std::string identifier; // minecraft:wolf
    float yaw = 0;          // world facing, degrees (0 = south)
};
// The light-blue faces of models without their skin, handed back instead of
// drawn: while ghosts are translucent for the blended block ghosts' sorted
// mesh (L-186: drawn apart, in any material, they came out in front of the
// block ghosts), and in the 3D preview to be drawn after its mesh
// (drawCollectedFaces). Camera-relative quads, one winding.
struct BlendedFaces {
    std::vector<std::array<glm::vec3, 4>> quads;
};
// Draws the spots whose entity has a model, camera-relative, each inside
// `inWorld` (which pushes the world matrix). Returns which spots were drawn;
// the rest keep the caller's stand-in. `outlines`: the light-blue part
// outlines of world ghosts (off in the screen previews).
std::vector<bool> draw(ScreenContext& screen, IClientInstance& client, Vec3 const& camera, std::vector<Spot> const& spots,
                       std::function<void(std::function<void()> const&)> const& inWorld, bool outlines = true,
                       BlendedFaces* blended = nullptr);
// Collected skinless faces drawn with the overlay's face material, which tests
// depth but writes none: drawn after the blocks they may stand behind, so a
// block in front hides them and one behind does not (the 3D preview).
void drawCollectedFaces(ScreenContext& screen, IClientInstance& client, std::vector<std::array<glm::vec3, 4>> const& quads);
// Forgets models, poses and measurements (world exit, resource reload).
void reset();
} // namespace lamium::schematic::models
