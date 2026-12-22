#pragma once
#include "features/interaction/RestrictionRegion.h"
#include <optional>
class Block;
class BlockPos;
class BlockSource;

// How a held block goes into cells that hold its own kind: shared by the
// placement restriction (L-15) and Swift placement (L-59).
namespace lamium::interaction {
bool countsPieces(Block const* held);
bool hasHalves(Block const* held);
Takes takesHeld(BlockSource& source, BlockPos const& pos, Block const* held, std::optional<unsigned char> face = std::nullopt);
// Whether a click on `face` of `pos` may add the held block to one of its kind,
// clicked or on that face: the game runs a tick's held calls on one hit result,
// so the later ones meet the block the first just placed on the face.
bool stacksOnto(BlockSource& source, BlockPos const& pos, unsigned char face, Block const* held);
}
