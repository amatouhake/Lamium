#pragma once
// Missing schematic entities drawn as their game models with light-blue part
// outlines, without a live entity (BACKLOG L-115). The model comes from the
// data-driven renderer named like the entity; the pose from the bone rest
// values and the constant parts of the entity's setup animations.
#include "features/schematic/EntitySpots.h"
#include "features/schematic/Placement.h"
#include "mc/deps/core/math/Vec3.h"
#include <glm/vec3.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class IClientInstance;
class ScreenContext;
namespace lamium::schematic::models {
// The light-blue faces of models without their skin, handed back instead of
// drawn: for the blended block ghosts' sorted mesh (L-186: drawn apart, in
// any material, they came out in front of the block ghosts), and in the 3D
// preview to be drawn after its mesh (drawCollectedFaces). Camera-relative
// quads, one winding.
struct BlendedFaces {
    std::vector<std::array<glm::vec3, 4>> quads;
    // drawKept only: the quads are relative to `anchor`, and are handed over
    // (`changed`) only when the caller came with another `revision`.
    glm::dvec3 anchor{};
    std::uint64_t revision = 0;
    bool changed = false;
};
// Draws the spots whose entity has a model, camera-relative, each inside
// `inWorld` (which pushes the world matrix). Returns which spots were drawn;
// the rest keep the caller's stand-in. `outlines`: the light-blue part
// outlines of world ghosts (off in the screen previews).
std::vector<bool> draw(ScreenContext& screen, IClientInstance& client, Vec3 const& camera, std::vector<Spot> const& spots,
                       std::function<void(std::function<void()> const&)> const& inWorld, bool outlines = true,
                       BlendedFaces* blended = nullptr);
// The world's ghosts (L-426): what draw() draws with outlines, built once
// into uploaded meshes (one per skinned kind, one of outlines) and kept
// while the spots and the look stay the same; a change builds them again.
// `placed` draws at an offset from the camera. The light-blue faces go to
// `blended`: kept as a mesh of their own they flickered (2026-11-30).
std::vector<bool> drawKept(ScreenContext& screen, IClientInstance& client, Vec3 const& camera, std::vector<Spot> const& spots,
                           std::function<void(glm::vec3 const&, std::function<void()> const&)> const& placed, BlendedFaces& blended);
// What is kept now and how often it was built, for the stage trace.
struct KeptStats { std::size_t models = 0, meshes = 0; std::uint64_t builds = 0; double lastBuildMs = 0, longestBuildMs = 0; };
KeptStats keptStats();
// Collected skinless faces drawn with the overlay's face material, which tests
// depth but writes none: drawn after the blocks they may stand behind, so a
// block in front hides them and one behind does not (the 3D preview).
void drawCollectedFaces(ScreenContext& screen, IClientInstance& client, std::vector<std::array<glm::vec3, 4>> const& quads);
// Forgets models, poses and measurements (world exit, resource reload).
void reset();
} // namespace lamium::schematic::models
