#ifdef LAMIUM_SERVER_COMPANION
#include "server/ContainerReader.h"
#include "server/RequestLimits.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/Container.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActorType.h"
#include "mc/world/level/block/actor/ChestBlockActor.h"

namespace lamium::server {
common::ContainerReply readContainer(ServerPlayer& player, common::ContainerRequest const& request, double reach) {
    common::ContainerReply reply;
    reply.id = request.id;
    auto const& at = request.block;
    if (static_cast<int>(player.getDimensionId()) != at.dimension) return reply;
    auto const feet = player.getFeetPos();
    if (!withinReach(feet.x, feet.y, feet.z, at, reach)) return reply;
    auto const& source = static_cast<BlockSource const&>(player.getDimensionBlockSource());
    BlockPos const pos{at.x, at.y, at.z};
    if (!source.getChunkAt(pos)) return reply;
    // Barrels and shulker boxes are chests to the game. An ender chest is a
    // type of its own: its items belong to a player, not to the block.
    auto const type = source.getBlock(pos).getBlockType().mBlockEntityType;
    if (type != BlockActorType::Chest && type != BlockActorType::BarrelBlock && type != BlockActorType::ShulkerBox)
        return reply;
    auto const* actor = source.getBlockEntity(pos);
    if (!actor || actor->mType != type) return reply;
    auto const* chest = static_cast<ChestBlockActor const*>(actor);
    ChestBlockActor const* pair = chest->mLargeChestPaired;
    if (pair) {
        BlockPos const& other = pair->getPosition();
        reply.half = common::otherHalf(other.x - pos.x, other.y - pos.y, other.z - pos.z);
    }
    if (!chest->mLootTable->empty() || (pair && !pair->mLootTable->empty())) {
        reply.status = common::ContainerStatus::LootNotMade;
        return reply;
    }
    // Only one half of a large chest answers for both.
    auto const* container = chest->getContainer();
    if (pair)
        if (auto const* whole = pair->getContainer();
            whole && (!container || whole->getContainerSize() > container->getContainerSize()))
            container = whole;
    if (!container) return reply;
    int const slots = container->getContainerSize();
    if (slots <= 0 || slots > static_cast<int>(common::maxSlots)) return reply;
    reply.slots = static_cast<std::uint8_t>(slots);
    for (int slot = 0; slot < slots; ++slot) {
        auto const& stack = container->getItem(slot);
        if (stack.isNull() || stack.mCount == 0) continue;
        reply.items.push_back({static_cast<std::uint8_t>(slot), stack.getTypeName(), stack.getAuxValue(), stack.mCount, stack.getCustomName()});
    }
    reply.status = common::ContainerStatus::Contents;
    return reply;
}
}
#endif
