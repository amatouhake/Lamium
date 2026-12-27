#pragma once
// Draws schematic placements as ghost blocks in the world (BACKLOG L-93),
// using the path found by the ghost probe: a private BlockTessellator,
// in-world tessellation per section, tinted vertex colors and the
// moving-block renderer's materials, lit as if fully bright. The public face
// of the ghost files (L-136): GhostRenderer.cpp runs the pass, GhostBlocks,
// GhostActors, GhostMesh, GhostVerify, AreaSave and GhostMarks hold the parts.
#include "features/schematic/GhostFaces.h"
#include "features/schematic/SaveArea.h"
#include "features/schematic/PlacementStore.h"
#include "features/schematic/Verification.h"
#include "features/schematic/LiquidShape.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
class Block;
class BlockSource;
class BaseActorRenderContext;
class BlockActor;
class BlockPos;
class Vec3;
class BlockTessellator;
class ScreenContext;
class Tessellator;
enum class BlockRenderLayer : unsigned char;
namespace lamium::schematic { class SchematicRegion; }
namespace lamium::schematic::ghosts {
// The game block for a palette entry (its name, states and version), or null.
Block const* gameBlock(PaletteBlock const& entry);
// What a palette entry is called and its item icon (binary NBT, "" if none).
struct BlockLabel {
    std::string name, icon;
};
BlockLabel blockLabel(PaletteBlock const& entry);
// The checked placement's cell at `world` as it is now (any state, Correct
// included); nullopt outside it or before the first check.
std::optional<Mismatch> mismatchAt(BlockSource& region, Point world);
// The nearest drawn ghost along a ray before a real block (L-184, the target
// card), with the placement it belongs to; this frame's block pointer only.
struct GhostAt {
    Point cell;
    Block const* block = nullptr;
    std::string placement;
    // What the file stores for that cell, when it stores anything (L-184):
    // a pointer into `structure`, which keeps it alive without a copy per frame.
    std::shared_ptr<Structure const> structure;
    nbt::Compound const* blockEntity = nullptr;
    // What the file puts right below and above the cell: a note block there
    // plays what it stands on and under. Unknown where the file says nothing
    // (outside it, a void cell, a block the game cannot resolve).
    struct Neighbor {
        bool known = false;
        Block const* block = nullptr; // known and null: air
    };
    Neighbor below, above;
    // How the placement turns the file: a head's rotation reads turned (L-303).
    Placement turn;
    // Its outline's box as drawn (shrunk with the ghost size), in the world:
    // the placement assist outlines the ghost it aims at there (L-265).
    std::array<double, 3> low{}, high{};
};
// The first ghost along a ray. Real water and lava do not stop the search
// (L-264); another real block does, unless
// `throughBlocks`: the caller knows nothing solid lies within `reach` (the
// game's own pick) and a block cell met there is only the walk grazing an
// edge (L-224). With `accept`, a ghost it turns down does not end the walk
// (the placement assist looks for the first ghost it can place, L-265).
std::optional<GhostAt> ghostAlong(BlockSource& region, int dimension, double x, double y, double z, double dx, double dy,
                                  double dz, double reach, bool throughBlocks = false,
                                  std::function<bool(GhostAt const&)> const& accept = {});
// Whether a block hides the neighbor faces it touches: an opaque full block
// that the in-world tessellation draws (a honey block draws nothing there).
bool coversNeighbors(Block const& block, BlockTessellator& tessellator, ScreenContext& screen);
// Which sides of its cell a block's mesh reaches, as bits in faces::offsets
// order (63: all six), within `epsilon` of the cell's planes; blended layers
// count only with `blendedToo`.
int sidesReached(Block const& block, BlockTessellator& tessellator, ScreenContext& screen, bool blendedToo, float epsilon);
// The sides of its cell a block's mesh covers entirely (any layer), as bits
// like sidesReached: a stair's back, not its partly open sides.
int sidesCovered(Block const& block, BlockTessellator& tessellator, ScreenContext& screen);
// Calls `visit` with each render layer a block draws in: its own, then its
// extra ones (honey and slime blocks). Liquids get one call with nullopt
// (the tessellator's default pass).
void eachLayer(Block const& block, BlockSource& region, BlockPos const& pos,
               std::function<void(std::optional<BlockRenderLayer>)> const& visit);
// Tessellates the block's geometry for one render layer (nullopt: the
// tessellator's current one) in the world at `pos`.
void tessellateLayer(BlockTessellator& tessellator, Tessellator& batch, Block const& block, BlockPos const& pos,
                     std::optional<BlockRenderLayer> layer);
// A block actor for a ghost of `block` at `pos`, with the file's block
// entity data when there is some (a skull's rotation turned by `placement`).
std::shared_ptr<BlockActor> makeBlockActor(Block const& block, BlockPos const& pos, nbt::Compound const* data,
                                           Placement const& placement, BlockSource& region);
// Draws a ghost block actor at full brightness, against `view`, which must
// answer the ghost's block at `worldPos` (a banner's mount, a head's kind),
// shrunk to `scale` about its cell's centre moved by `pivotShift` (a bed:
// half a block toward its other half, L-424).
void renderBlockActor(BaseActorRenderContext& context, SchematicRegion& view, BlockActor& actor, Block const& block,
                      Vec3 const& renderPos, BlockPos const& worldPos, float scale = 1.f, std::array<float, 3> pivotShift = {});
#ifdef LAMIUM_SCHEMATIC_PERF_TRACE
// L-426: renderBlockActor in parts since last taken: how many it drew, the
// material it names for each, and the game's own draw.
struct ActorTrace { std::uint64_t draws = 0, materialNs = 0, drawNs = 0; };
ActorTrace takeActorTrace();
#endif
// 1 for water, 2 for lava, 0 for anything else.
int liquidKind(Block const& block);
// A liquid block's liquid_depth (0 for a source or anything else).
int liquidDepth(Block const& block);
// Appends a missing liquid at `pos` as a simple shell: the faces where
// `open(side)` holds (faces::offsets order) and that no opaque neighbor
// hides, each top corner (cx, cz: 0 or 1) at `corner(cx, cz)` above the
// cell's floor (LiquidShape.h), textured with the liquid's own atlas
// texture and colored (water blue, both translucent); the top shows the
// flowing texture along `flow` when the liquid moves, else the still one.
// False when nothing was added.
bool liquidShell(BlockTessellator& tessellator, Tessellator& batch, BlockPos const& pos, Block const& liquid,
                 std::function<bool(int side)> const& open, std::function<float(int cx, int cz)> const& corner,
                 liquids::Flow flow);
// Puts a quad-list batch's quads in `order` (indices of the current quads),
// moving every vertex stream with its positions.
void reorderQuads(Tessellator& batch, std::vector<std::uint32_t> const& order);
// Replaces the batch's quads by `pieces` of them, in every vertex stream.
void cutQuads(Tessellator& batch, std::vector<faces::Piece> const& pieces);
// Whether the blended ghost pass is attached and allowed this game version:
// without it nothing in the blended meshes is drawn.
bool blendedPassRuns();
// Whether the blended mesh's material culls back faces: the game's block
// blend does, the beacon beam's used without it does not.
bool blendedCulls();
void start();
void stop();
// Native language/subpack updates can replace retained resource data.
void invalidateResources();
// The latest finished verification of the selected placement (never null).
// A pass follows the last at once only after noticeChange() or for about a
// second after wantCheck() (the Schematics screen), else after a rest (L-426).
std::shared_ptr<Verification const> verification();
void wantCheck();
void noticeChange();
// What an ignore rule's item (L-183, itemId) is called on a block of type
// `identifier`: a state's readable name, or a block entity field's label as
// the Check rows draw it.
std::string itemName(std::string_view item, std::string_view identifier);
// Progress for the Placed list (L-93 screen review): correct / total in the
// placement's shown layers, counted in the background for about a second
// after each wantProgress(); nullopt until a pass finished.
void wantProgress();
std::optional<Tally> progress(SavedPlacement const&);
// Marks a cell in the world for a while ("Show in world"), or several at
// once (selected Check rows, at most maxPointed); the next call replaces them.
inline constexpr size_t maxPointed = 64;
void point(Point cell);
void point(std::vector<Point> cells);

// Saving an area: the world render reads it in bounded steps (it needs the
// world's blocks) and writes the file when done. One save at a time.
struct SaveRequest {
    Area area;
    int dimension = 0;
    bool entities = false;
    std::filesystem::path path;
    std::string file; // the name shown in messages
};
// False while another save runs.
bool save(SaveRequest request);
// How far the running save is; `waiting` while no loaded column is left.
struct SaveStatus {
    std::string file;
    std::uint64_t done = 0, total = 0;
    bool waiting = false;
};
std::optional<SaveStatus> saveStatus();
void stopSaving();
// A finished save's message for a toast, handed out once.
std::optional<std::string> takeSaveMessage();
}
