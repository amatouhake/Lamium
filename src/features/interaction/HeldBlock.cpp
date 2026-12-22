#include "features/interaction/HeldBlock.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/IntTag.h"
#include "mc/deps/nbt/StringTag.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace lamium::interaction {
namespace {
// Vanilla states that count how many of a block share its cell (turtle eggs,
// sea pickles, candles, petals and leaf litter, snow layers, lichen's faces):
// a block with one takes one more of its kind into its own cell. The game
// tells this nowhere else: Item::calculatePlacePos gave the face's cell either
// way (seen in game 2026-12-21), so these names are the one vanilla list, each
// with its value when full (none: lichen's faces, whose room depends on the
// click).
struct AddingState { std::string_view name, fullText; int full; };
constexpr std::array<AddingState, 6> addingStates{{{"turtle_egg_count", "four_egg", -1}, {"cluster_count", {}, 3}, {"candles", {}, 3},
                                                   {"growth", {}, 3}, {"height", {}, 7}, {"multi_face_direction_bits", {}, -1}}};
CompoundTag const* statesOf(Block const& block) {
    auto const& tags = block.mSerializationId->mTags;
    auto found = tags.find("states");
    return found == tags.end() ? nullptr : std::get_if<CompoundTag>(&found->second.mTagStorage);
}
}
bool countsPieces(Block const* held) {
    auto const* states = held ? statesOf(*held) : nullptr;
    return states && std::ranges::any_of(addingStates, [&](auto const& adding) { return states->mTags.contains(std::string(adding.name)); });
}
// A slab, stair or trapdoor sits in one half of its cell, told by the vanilla
// state it has for that.
bool hasHalves(Block const* held) {
    auto const* states = held ? statesOf(*held) : nullptr;
    return states && (states->mTags.contains("minecraft:vertical_half") || states->mTags.contains("upside_down_bit"));
}
// How the block at `pos` takes a held block of `held`'s kind into its own
// cell (Takes): a slab of the kind (the double slab is another kind) surely
// through its open face (a bottom half's top, a top half's bottom; any face
// when `face` is not given, for the block on the clicked face), and a block
// of the kind that counts its pieces while it has room, only when clicked
// itself: a click on the face it stands on was refused (seen 2026-12-21).
Takes takesHeld(BlockSource& source, BlockPos const& pos, Block const* held, std::optional<unsigned char> face) {
    if (!held) return Takes::No;
    auto const& block = source.getBlock(pos);
    auto const& type = block.getBlockType();
    if (&type != &held->getBlockType()) return Takes::No;
    auto const* states = statesOf(block);
    if (type.isSlabBlock()) {
        if (!face) return Takes::Yes;
        if (*face > 1) return Takes::No;
        if (states)
            if (auto half = states->mTags.find("minecraft:vertical_half"); half != states->mTags.end())
                if (auto const* text = std::get_if<StringTag>(&half->second.mTagStorage))
                    return *face == (static_cast<std::string const&>(*text) == "top" ? 0 : 1) ? Takes::Yes : Takes::No;
        return Takes::Yes;
    }
    if (!states || !face) return Takes::No;
    for (auto const& adding : addingStates) {
        auto const state = states->mTags.find(std::string(adding.name));
        if (state == states->mTags.end()) continue;
        if (auto const* text = std::get_if<StringTag>(&state->second.mTagStorage); text && !adding.fullText.empty())
            return static_cast<std::string const&>(*text) == adding.fullText ? Takes::No : Takes::Yes;
        if (auto const* count = std::get_if<IntTag>(&state->second.mTagStorage); count && adding.full >= 0)
            return count->data >= adding.full ? Takes::No : Takes::Yes;
        return Takes::Maybe;
    }
    return Takes::No;
}
bool stacksOnto(BlockSource& source, BlockPos const& pos, unsigned char face, Block const* held) {
    if (!held || face > 5) return false;
    if (takesHeld(source, pos, held, face) != Takes::No) return true;
    auto const& o = faceOffsets[face];
    BlockPos const onFace{pos.x + o[0], pos.y + o[1], pos.z + o[2]};
    return takesHeld(source, onFace, held) != Takes::No || takesHeld(source, onFace, held, face) != Takes::No;
}
}
