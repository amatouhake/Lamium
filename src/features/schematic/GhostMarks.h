#pragma once
// What the schematic draws in the world besides the ghost meshes: the area
// chosen for saving, a waiting save's columns, the placement frames, missing
// entities and their name tags, and the "Show in world" point.
#include "features/schematic/EntityModels.h"
#include "features/schematic/OutlineBoxes.h"
#include "features/schematic/ResolvedPlacement.h"
#include "features/schematic/SchematicSession.h"
#include "overlay/FaceMaterial.h"
#include <glm/vec3.hpp>
#include <array>
#include <functional>
#include <vector>
class BaseActorRenderer;
class BlockSource;
class IClientInstance;
class ScreenContext;
class Vec3;
namespace mce { class MaterialPtr; }
namespace lamium::schematic::ghosts {
// Draws with the world matrix moved by `offset` (camera-relative) and pulled
// toward the eye (Depth.h), popped again also when the draw throws.
void translated(ScreenContext& screen, glm::vec3 offset, std::function<void()> const& draw);
// The area chosen for saving, as cell overlays (overlay/CellMesh.h).
void drawSelection(ScreenContext& screen, Vec3 const& camera, int dimension, overlay::FaceMaterial const& material);
// `twoSided` (overlay::FaceMaterial): the material culls, so each face also
// gets its reversed quad.
void drawWaitingColumns(ScreenContext& screen, Vec3 const& camera, mce::MaterialPtr const& faceMaterial, bool twoSided);
void drawPlacementFrames(ScreenContext& screen, session::Snapshot const& snapshot, int dimension, Vec3 const& camera);
// The ghost the placement assist would place now (L-265, assist-preview A):
// a white outline as wide as the ghosts' (game lines for none and 1 px),
// red where a press would not place it. `recorded`: the light-blue outline
// box drawn at a cell for that block (Section::boxes), whose shape the white one takes.
void drawAssistAim(ScreenContext& screen, int dimension, Vec3 const& camera,
                   std::function<OutlineBox const*(std::array<int, 3>, void const*)> const& recorded);
// `blended`: skinless models' faces drawn as the blended block ghosts are
// (translucent ghosts, L-186).
void drawEntities(ScreenContext& screen, IClientInstance& client, session::Snapshot const& snapshot, int dimension, Vec3 const& camera,
                  std::vector<Resolved> const& resolved, models::BlendedFaces* blended = nullptr);
#ifdef LAMIUM_SCHEMATIC_PERF_TRACE
// L-426: drawEntities in parts since last taken: finding the spots, the
// models, the dashed frames; and how many spots and frames a call had.
struct EntityTrace { std::uint64_t calls = 0, gatherNs = 0, modelsNs = 0, framesNs = 0, spots = 0, frames = 0; };
EntityTrace takeEntityTrace();
#endif
void drawNameTags(ScreenContext& screen, IClientInstance& client, BlockSource& region, BaseActorRenderer& renderer, Vec3 const& camera);
void drawPoint(ScreenContext& screen, Vec3 const& camera, mce::MaterialPtr const& faceMaterial, bool twoSided);
// Drops the frame meshes and the name tags (world exit, dimension change).
void resetMarks();
}
