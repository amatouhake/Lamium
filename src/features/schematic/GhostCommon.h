#pragma once
// What the schematic ghost files share (BACKLOG L-136): the ghost pass
// (GhostRenderer.cpp), its section meshes (GhostMesh), the verification
// (GhostVerify), the area save (AreaSave) and the in-world marks
// (GhostMarks). Game glue; the pure rules are in GhostFaces.h,
// LiquidShape.h and Verify.h.
#include "features/schematic/Structure.h"
#include "overlay/Depth.h"
#include <array>
#include <chrono>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
class Block;
class BlockPos;
class BlockTessellator;
enum class BlockRenderLayer : unsigned char;
namespace lamium::schematic::ghosts {
using Clock = std::chrono::steady_clock;
inline constexpr double drawDistance = 192; // Sections and entities farther than this are not built or drawn.
inline constexpr size_t maxEntities = 512;  // per placement, and per saved area
inline constexpr float towardEye = overlay::depth::ghostPull; // Depth rules: overlay/Depth.h.

void log(std::string const& text);
bool blended(BlockRenderLayer layer);
// What one palette entry asks the player to place.
struct ItemInfo {
    std::string item, name, icon; // icon: the item as binary NBT for ItemStack::fromTag
    // Items one cell of this entry asks for: 0 for a second half or a flowing
    // liquid cell, which the game fills from a source (L-289).
    int perBlock = 1;
};
// The game block for a palette entry, looked up again each call.
Block const* lookup(PaletteBlock const& entry);
ItemInfo describe(Block const& block, std::string_view fallback);
// A block's states as text, for naming what differs (the target card).
std::map<std::string, std::string> blockStates(Block const& block);
// The offset to the other cell of a model the game draws over two cells (a
// bed's halves), or zero: a shrunk ghost of it shrinks as one (L-424).
std::array<int, 3> modelPartner(Block const& block);
// The check relaxations the settings turn on (rules::Category bits, L-262),
// and whether `actual` passes for `expected`, or for its kind, under them.
unsigned checkRules();
// "Ignore sign text" (L-303): a sign's block entity fields are not compared.
bool signTextIgnored();
// "Ignore block entities" (L-303): no block entity field is compared.
bool blockEntitiesIgnored();
// A block whose mesh is only its base: its block actor draws the rest from
// the file's data (a piston's head, L-178; a lectern's book, a framed item,
// L-302), so its ghost needs both. A potted plant is not one (PotPlant).
bool actorDrawsOverMesh(Block const& block);
// A pot's tessellation draws its plant from the tessellator's own table of
// pots (filled from the world's actors when the game builds a chunk), so a
// ghost pot came out empty. While one lives, the file's plant is in that
// table for `pos`, and the game draws it as in a real pot (L-302). Nothing
// without a plant in `data`, or when block tessellation is not verified.
class PotPlant {
public:
    PotPlant(BlockTessellator& tessellator, BlockPos const& pos, Block const& pot, nbt::Compound const* data);
    ~PotPlant();
    PotPlant(PotPlant const&) = delete;
    PotPlant& operator=(PotPlant const&) = delete;

private:
    BlockTessellator* tessellator = nullptr;
    int x = 0, y = 0, z = 0;
};
// The same for a cauldron's contents (L-497): the tessellator draws the
// liquid from its own extra-data map, filled from the world's actors when
// a chunk is built — and the game lazily caches a plain-water entry at
// `pos` that is never erased, so a ghost lava cauldron drew as water.
// While one lives, the file's entry (or none, so empty stays empty and
// plain water computes its own biome color) is in the map for `pos`, and
// any leftover entry is erased again on destruction.
class CauldronContents {
public:
    CauldronContents(BlockTessellator& tessellator, BlockPos const& pos, Block const& cauldron, nbt::Compound const* data);
    ~CauldronContents();
    CauldronContents(CauldronContents const&) = delete;
    CauldronContents& operator=(CauldronContents const&) = delete;

private:
    BlockTessellator* tessellator = nullptr;
    int x = 0, y = 0, z = 0;
};
bool relaxedSame(Block const& expected, Block const& actual, unsigned on);
bool relaxedSameType(Block const& expected, Block const& actual, unsigned on);
}
