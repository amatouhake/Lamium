#include "features/information/TargetInfo.h"
#include "app/PlayerEye.h"
#include "app/Capabilities.h"
#include "features/information/BlockEntityRows.h"
#include "features/information/NoteInstrument.h"
#include "features/information/NoteSounds.h"
#include "features/information/PlayerList.h"
#include "features/information/SchematicTarget.h"
#include "features/information/ServerContents.h"
#include "features/information/TargetPick.h"
#include "features/schematic/BlockEntityCheck.h"
#include "features/schematic/GhostRenderer.h"
#include "features/schematic/LiquidName.h"
#include "features/schematic/RayCells.h"
#include "features/schematic/SchematicSession.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "ui/Localization.h"
#include "features/information/TargetCard.h"
#include "features/camera/CameraSessions.h"
#include "mc/client/options/IOptionRegistry.h"
#include "features/information/EntityIcon.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemInstance.h"
#include "mc/world/item/registry/ItemRegistryRef.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/multiplayer/ClientLevel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/block/BlockGraphics.h"
#include "mc/client/renderer/texture/TextureUVCoordinateSet.h"
#include "mc/world/actor/Mob.h"
#include "mc/world/actor/item/ItemActor.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/world/phys/HitResult.h"
#include "mc/world/phys/AABB.h"
#include "mc/world/phys/AABBHitResult.h"
#include "mc/world/level/ShapeType.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <cmath>
#include <mutex>
#include <unordered_map>
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/BlockPalette.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/block/actor/BlockActorType.h"
#include "mc/world/level/block/actor/NoteBlockActor.h"
#include "mc/world/level/block/components/BlockInstrumentComponent.h"
#include "mc/world/item/SaveContextFactory.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/locale/I18n.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/shared_types/v1_26_20/block/NoteBlockInstrumentEnum.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <set>
#include <span>

namespace lamium::information {
namespace {
// What a detached camera looks at: the nearest block or entity box along the
// ray. Only owned values and this frame's pointers leave this function.
struct Pick { HitResultType type = HitResultType::NoHit; BlockPos block; Actor* entity = nullptr; std::optional<double> distance = std::nullopt; };
Pick pickAlong(LocalPlayer& player, ViewRay const& ray) {
    Vec3 from{static_cast<float>(ray.x), static_cast<float>(ray.y), static_cast<float>(ray.z)};
    Vec3 to{static_cast<float>(ray.x + ray.dx * ray.reach), static_cast<float>(ray.y + ray.dy * ray.reach),
            static_cast<float>(ray.z + ray.dz * ray.reach)};
    auto distance = [&](Vec3 const& p) {
        double dx = p.x - from.x, dy = p.y - from.y, dz = p.z - from.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    auto& source = player.getDimensionBlockSource();
    // Like the game's own pick, look through water and lava.
    auto solid = [](Block const& block) { return !schematic::isLiquidName(block.getTypeName()); };
    Pick pick;
    double best = ray.reach;
    auto hit = source.clip(from, to, false, ShapeType::Outline, static_cast<int>(ray.reach) + 1, false, false, nullptr,
        [&](BlockSource const&, Block const& block, bool) { return solid(block); }, false);
    std::optional<CellHit> game;
    if (hit.mType == HitResultType::Tile) game = CellHit{{hit.mBlock.x, hit.mBlock.y, hit.mBlock.z}, distance(hit.mPos)};
    // The game's clip can name the block above the aimed one (L-217): check
    // the cells up to its hit and keep the nearest face.
    auto cellHit = nearestCellHit(ray.x, ray.y, ray.z, ray.dx, ray.dy, ray.dz, ray.reach, game,
        [&](schematic::Point const& cell) -> std::optional<double> {
            BlockPos pos{cell.x, cell.y, cell.z};
            auto const& block = source.getBlock(pos);
            if (block.isAir() || !solid(block)) return std::nullopt;
            auto result = block.clip(source, pos, from, to, ShapeType::Outline, {});
            if (result.mType != HitResultType::Tile) return std::nullopt;
            return distance(result.mPos);
        },
        [&](schematic::Point const& cell) { return !source.getChunkAt(BlockPos{cell.x, cell.y, cell.z}); });
    if (cellHit) {
        pick = {HitResultType::Tile, BlockPos{cellHit->cell.x, cellHit->cell.y, cellHit->cell.z}, nullptr, cellHit->distance};
        best = cellHit->distance;
    }
    // Short boxes along the ray, up to the nearest hit so far: one box around a
    // long diagonal ray would span about a thousand chunks every frame (L-308).
    constexpr double segment = 16;
    for (double start = 0; start < best; start += segment) {
        double const end = std::min(start + segment, best);
        auto along = [&](double t) {
            return Vec3{static_cast<float>(ray.x + ray.dx * t), static_cast<float>(ray.y + ray.dy * t),
                        static_cast<float>(ray.z + ray.dz * t)};
        };
        Vec3 const a = along(start), b = along(end);
        AABB area{Vec3{std::min(a.x, b.x) - 1, std::min(a.y, b.y) - 1, std::min(a.z, b.z) - 1},
                  Vec3{std::max(a.x, b.x) + 1, std::max(a.y, b.y) + 1, std::max(a.z, b.z) + 1}};
        for (Actor* actor : source.fetchEntities(&player, area, true, false)) {
            if (!actor || actor->mRemoved) continue;
            auto result = actor->getAABB().clip(from, to);
            if (!result.mIsHit) continue;
            double d = distance(result.mPos);
            if (d < best) { best = d; pick = {HitResultType::Entity, {}, actor, d}; }
        }
    }
    return pick;
}
ll::event::ListenerPtr exitListener;
// Mobs show their spawn egg, other entities an item of their kind (EntityIcon.h).
TargetIcon entityIcon(IClientInstance& client, std::string const& identifier) {
    if (auto item = entityIconItem(client, identifier); !item.empty()) return {IconKind::Item, std::move(item), 0};
    return {};
}
// A block's own texture as an icon; the uv keeps one animation frame instead
// of the whole vertical strip.
TargetIcon textureIcon(Block const& block) {
    std::string texture;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    float textureW = 0, textureH = 0, sourceW = 0, sourceH = 0;
    {
        try {
            auto const* graphics = BlockGraphics::getForBlock(block);
            if (graphics) {
                auto const& uv = graphics->getTexture(graphics->mIconTextureIndex, 0);
                // The ui loader wants the pack-relative path; getFullPath()
                // would prepend the file system the uv set was stored in.
                Core::PathBuffer<std::string> const& rawPath = uv.sourceFileLocation.get().mPath;
                texture = rawPath.value;
                if (texture.empty()) return {};
                textureW = uv._texSizeW;
                textureH = uv._texSizeH;
                sourceW = uv._sourceImageWidth;
                sourceH = uv._sourceImageHeight;
                // The uv set carries its own end coordinates; the size ratio is
                // only a stand-in for sets that leave them unset.
                u0 = uv._u0;
                v0 = uv._v0;
                if (uv._u1 > u0 && uv._v1 > v0) {
                    u1 = uv._u1;
                    v1 = uv._v1;
                } else if (uv._sourceImageWidth > 0 && uv._sourceImageHeight > 0 && uv._texSizeW > 0
                           && uv._texSizeH > 0) {
                    u1 = std::min(1.f, u0 + static_cast<float>(uv._texSizeW) / uv._sourceImageWidth);
                    v1 = std::min(1.f, v0 + static_cast<float>(uv._texSizeH) / uv._sourceImageHeight);
                }
                // L-294: water draws its tile of the terrain atlas, which the
                // game animates and blends as it does for the water item's icon;
                // the source file would show one still frame.
                if (schematic::isWaterName(block.getTypeName())) {
                    TargetIcon water{IconKind::Texture, "atlas.terrain", 0, u0, v0, u1, v1};
                    water.tinted = true;
                    return water;
                }
                // The set addresses the stitched atlas while the icon draws
                // the source file, so restate one frame in file coordinates.
                auto frame = fileFrameUv(TargetIcon{IconKind::Texture, texture, 0, u0, v0, u1, v1}, textureW,
                                         textureH, sourceW, sourceH);
                u0 = frame.u0;
                v0 = frame.v0;
                u1 = frame.u1;
                v1 = frame.v1;
#ifdef LAMIUM_RESEARCH_TRACE
                // L-58: one line per block kind proves what the fallback picked.
                static std::string logged;
                if (logged != texture) {
                    logged = texture;
                    auto& location = uv.sourceFileLocation.get();
                    ResourceFileSystem fileSystem = location.mFileSystem;
                    Runtime::instance().self().getLogger().info(
                        "L-58 texture {} -> {} fs={} tex={}x{} source={}x{} raw_uv={:.4f},{:.4f}-{:.4f},{:.4f}"
                        " uv={:.4f},{:.4f}-{:.4f},{:.4f}",
                        block.getTypeName(), texture, static_cast<int>(fileSystem), uv._texSizeW, uv._texSizeH,
                        uv._sourceImageWidth, uv._sourceImageHeight, uv._u0, uv._v0, uv._u1, uv._v1, u0, v0, u1, v1);
                }
#endif
            }
        } catch (...) { return {}; }
    }
    auto icon = chooseBlockIcon({}, 0, std::move(texture));
    icon.u0 = u0;
    icon.v0 = v0;
    icon.u1 = u1;
    icon.v1 = v1;
    return icon;
}
// Blocks without an item (portal, fire, ...) draw their own texture, and so
// does water (L-294).
// An icon's item data (L-393). Several lookups a frame ask, and a full
// shulker box would be saved whole each time, so one target's data is read at
// most every 250 ms. One item: a pile's size changes as piles merge, and each
// new string would be another decoded stack to keep.
struct StackDataCache {
    std::string key;
    std::chrono::steady_clock::time_point read{};
    std::string stack;
};
StackDataCache droppedStackCache, blockStackCache;
template <class Read> std::string const& stackData(StackDataCache& cached, std::string key, Read&& read) {
    auto now = std::chrono::steady_clock::now();
    if (cached.key != key || now - cached.read >= std::chrono::milliseconds(250)) {
        cached = {std::move(key), now, {}};
        try { cached.stack = read(); } catch (...) { cached.stack.clear(); }
    }
    return cached.stack;
}
std::string savedStackData(ItemStackBase const& stack) {
    auto context = SaveContextFactory::createCloneSaveContext();
    auto tag = context ? stack.save(*context) : nullptr;
    if (!tag) return {};
    tag->putByte("Count", 1);
    return tag->toBinaryNbt();
}
void forgetStackData() { droppedStackCache = blockStackCache = {}; }
TargetIcon blockIcon(BlockSource& source, BlockPos const& pos, Block const& block) {
    if (schematic::isWaterName(block.getTypeName())) return textureIcon(block);
    std::string pick;
    short aux = 0;
    std::string data;
    try {
        auto item = block.asItemInstance(source, pos, true);
        if (!item.isNull() && item.mItem) {
            pick = item.mItem->mFullName->getString();
            aux = item.getAuxValue();
            // A frame picks the item it holds, but without that item's data
            // (no glint or dye, 2026-11-23); its saved data has it. Other
            // blocks keep name and aux: their data is their contents, which
            // an icon does not show.
            auto const& type = block.getTypeName();
            bool const frame = type == "minecraft:frame" || type == "minecraft:glow_frame";
            // A banner's pick item has its color (the aux) but not its
            // patterns, which are in the saved data too (L-394).
            bool const banner = type == "minecraft:standing_banner" || type == "minecraft:wall_banner";
            if (frame || banner)
                data = stackData(blockStackCache,
                                 std::format("{} {} {} {}", static_cast<int>(source.getDimensionId()), pos.x, pos.y,
                                             pos.z),
                                 [&] {
                                     auto saved = savedBlockEntity(source, pos);
                                     if (!saved) return std::string();
                                     return frame ? framedItemData(*saved) : bannerItemData(pick, aux, *saved);
                                 });
        }
    } catch (...) {}
    if (!pick.empty()) {
        auto icon = chooseBlockIcon(std::move(pick), aux, {});
        icon.stack = std::move(data);
        return icon;
    }
    return textureIcon(block);
}
// A dropped stack shows the item it holds; its own identifier is
// "minecraft:item", which names no item of its own.
TargetIcon droppedIcon(Actor& entity) {
    try {
        if (!entity.hasType(ActorType::ItemEntity)) return {};
        auto& stack = static_cast<ItemActor&>(entity).item();
        if (!stack.mItem) return {};
        TargetIcon icon{IconKind::Item, stack.mItem->mFullName->getString(), stack.getAuxValue()};
        icon.stack = stackData(droppedStackCache, std::to_string(entity.getRuntimeID().rawID),
                               [&] { return savedStackData(stack); });
        return icon;
    } catch (...) { return {}; }
}
// A falling block carries no item. The client learns the carried block only
// from the actor's variant (a network block id): mFallingBlockId/Data stay 0:0
// on the client and name info_update, which was the wrong icon before.
TargetIcon fallingIcon(Actor& entity, LocalPlayer& player) {
    try {
        if (!entity.hasType(ActorType::FallingBlock)) return {};
        auto network = static_cast<uint>(entity.getVariant());
        auto const& block = entity.getLevel().getBlockPalette().getBlock(network);
        if (block.getTypeName() == "minecraft:air") return {};
        auto const& at = entity.getPosition();
        BlockPos where{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)),
                       static_cast<int>(std::floor(at.z))};
        return blockIcon(player.getDimensionBlockSource(), where, block);
    } catch (...) { return {}; }
}
// L-300: a stored field's two names - the item and the block a row may hold -
// plus the label the card draws for a field it knows. A name the game cannot
// give back leaves the id standing, so a row is never dropped for a lookup.
BlockEntityNames blockEntityNames() {
    BlockEntityNames names;
    names.item = [](std::string_view id) -> std::string {
        try {
            // The game names an item from its stack; the smallest one is enough.
            schematic::nbt::Root root;
            root.compound.set("Name", {std::string(id)});
            // A byte: the game reads a count of another type as none. std::uint8_t would be stored as an int.
            root.compound.set("Count", {std::int8_t{1}});
            if (auto tag = CompoundTag::fromBinaryNbt(schematic::nbt::write(root))) {
                auto stack = ItemStack::fromTag(*tag);
                if (!stack.isNull()) return stack.getName();
            }
        } catch (...) {}
        return {};
    };
    names.block = [](std::string_view id) -> std::string {
        try {
            if (auto block = Block::tryGetFromRegistry(HashedString(std::string(id))))
                return block->buildDescriptionName();
        } catch (...) {}
        return {};
    };
    names.label = [](std::string_view key) -> std::string {
        std::string translation = std::format("blockEntity.{}", key);
        std::string text = ui::translated(translation);
        return text == translation ? std::string{} : text;
    };
    return names;
}
// Built once: the card asks every frame, for real blocks and ghosts alike.
BlockEntityNames const& sharedBlockEntityNames() {
    static BlockEntityNames const names = blockEntityNames();
    return names;
}
// A field the client never refreshes: it keeps current only what it draws. A
// container's contents (seen only by opening it) and a note block's pitch are
// the copy the world loaded with, so a row would read as the value now (L-300).
std::span<std::string_view const> staleFields(BlockActorType type) {
    static constexpr std::string_view items[] = {"Items"};
    switch (type) {
    case BlockActorType::Chest:
    case BlockActorType::BarrelBlock:
    case BlockActorType::Hopper:
    case BlockActorType::Dispenser:
    case BlockActorType::Dropper:
    case BlockActorType::Furnace:
    case BlockActorType::BlastFurnace:
    case BlockActorType::Smoker:
    case BlockActorType::BrewingStand:
    case BlockActorType::ShulkerBox:
    case BlockActorType::Crafter: return items;
    default: return {};
    }
}
// A ghost's stored fields are current, but how a container's contents show
// (card rows or an expanded view) is still open in L-184; until then a ghost
// leaves out the same container fields a real block does.
std::span<std::string_view const> ghostHeldBackFields(BlockActorType type) { return staleFields(type); }
// The instrument as the player reads it; its number when Lamium has no name.
std::string instrumentName(SharedTypes::v1_26_20::NoteBlockInstrument instrument) {
    static constexpr std::string_view keys[] = {
        "harp", "bassDrum", "snare", "hat", "bass", "flute", "bell", "guitar", "chime",
        "xylophone", "ironXylophone", "cowBell", "didgeridoo", "bit", "banjo", "pling", "trumpet",
        "trumpetExposed", "trumpetWeathered", "trumpetOxidized", "zombie", "skeleton", "creeper",
        "dragon", "witherSkeleton", "piglin"};
    auto index = static_cast<std::size_t>(instrument);
    if (index < std::size(keys)) {
        std::string key = std::format("blockEntity.instrument.{}", keys[index]);
        if (auto text = ui::translated(key); text != key) return text;
    }
    return std::to_string(index);
}
void appendInstrument(std::vector<TargetInfo::DetailRow>& rows,
                      std::optional<SharedTypes::v1_26_20::NoteBlockInstrument> instrument) {
    if (instrument && *instrument != SharedTypes::v1_26_20::NoteBlockInstrument::None)
        rows.push_back({"blockEntity.instrument", instrumentName(*instrument), false, {}, DetailKind::BlockEntity});
}
// L-184: a ghost note block's instrument as the file decides it, from the
// file's blocks below and above - never the world's, which the file does not
// promise. Where the file leaves it open, the row says so instead of guessing.
// A block declares two instruments: [0] for a note block under it, [1] for
// one standing on it (seen in game on 1.26.51.01).
Declared<SharedTypes::v1_26_20::NoteBlockInstrument> declaredBy(schematic::ghosts::GhostAt::Neighbor neighbor,
                                                                std::size_t side) {
    using SharedTypes::v1_26_20::NoteBlockInstrument;
    Declared<NoteBlockInstrument> result{neighbor.known, std::nullopt};
#ifndef LAMIUM_MCAPI_PENDING
    if (neighbor.block)
        if (auto const* component = neighbor.block->tryGetComponent<BlockInstrumentComponent>())
            result.instrument = declaresNoInstrument(component->mInstruments.get()[side], NoteBlockInstrument::None);
#endif
    return result;
}
void appendGhostInstrument(std::vector<TargetInfo::DetailRow>& rows, schematic::ghosts::GhostAt const& ghost) {
    using SharedTypes::v1_26_20::NoteBlockInstrument;
#ifdef LAMIUM_MCAPI_PENDING
    return; // L-305: no row until the instrument component's lookup is exported.
#endif
    if (!versionSensitiveAllowed(capabilities::Id::NoteBlockInstrument)) return;
    if (auto instrument = noteInstrument(declaredBy(ghost.above, 0), declaredBy(ghost.below, 1), NoteBlockInstrument::Harp))
        appendInstrument(rows, instrument);
    else
        rows.push_back({"blockEntity.instrument", "blockEntity.instrument.notInFile", true, {}, DetailKind::BlockEntity});
}
// What a block keeps in its block entity, as card rows: every saved field, so
// the card never decides that one is unimportant. The note block's instrument
// is the exception - the block under it decides, and nothing stores it.
std::vector<TargetInfo::DetailRow> readBlockEntityDetails(BlockSource& source, BlockPos const& pos,
                                                          BlockActorType type, int dimension) {
    std::vector<TargetInfo::DetailRow> rows;
    if (auto saved = savedBlockEntity(source, pos)) {
        // L-301: the block stores the note it loaded with; the sound
        // events report the pitch every time it plays.
        auto note = type == BlockActorType::Music ? playedNote(pos, dimension) : std::nullopt;
        try {
            rows = blockEntityRows(*saved, sharedBlockEntityNames(), staleFields(type), note);
        } catch (...) {} // A block entity that will not read must not replace the card.
    }
    if (type == BlockActorType::Music) {
        try { appendInstrument(rows, NoteBlockActor::getInstrument(source, pos)); } catch (...) {}
    }
    return rows;
}
// The card asks every frame; a save and a parse of the same block each time is
// wasted work, so the rows are read again only for a new block or after a short
// while (the stored fields change rarely and by another player's hand).
struct BlockEntityRowsCache {
    int x = 0, y = 0, z = 0, dimension = -1;
    std::string identifier;
    std::chrono::steady_clock::time_point read;
    std::vector<TargetInfo::DetailRow> rows;
};
BlockEntityRowsCache blockEntityRowsCache;
// A world that closes must not answer for the next one before its first read.
void forgetBlockEntityRows() { blockEntityRowsCache = {}; }
std::vector<TargetInfo::DetailRow> blockEntityDetails(BlockSource& source, BlockPos const& pos,
                                                      Block const& block, int dimension) {
    auto type = block.getBlockType().mBlockEntityType;
    if (type == BlockActorType::Undefined) return {};
    auto& cached = blockEntityRowsCache;
    auto now = std::chrono::steady_clock::now();
    auto const& identifier = block.getTypeName();
    if (cached.dimension != dimension || cached.x != pos.x || cached.y != pos.y || cached.z != pos.z
        || cached.identifier != identifier || now - cached.read >= std::chrono::milliseconds(250)) {
        cached = {pos.x, pos.y, pos.z, dimension, identifier, now,
                  readBlockEntityDetails(source, pos, type, dimension)};
    }
    return cached.rows;
}
}
std::optional<schematic::nbt::Compound> savedBlockEntity(BlockSource& source, BlockPos const& pos) {
    auto const* actor = static_cast<BlockSource const&>(source).getBlockEntity(pos);
    if (!actor) return std::nullopt;
    CompoundTag tag;
    auto context = SaveContextFactory::createCloneSaveContext();
    if (!context || !actor->save(tag, *context)) return std::nullopt;
    try {
        auto bytes = tag.toBinaryNbt();
        return schematic::nbt::read({reinterpret_cast<std::uint8_t const*>(bytes.data()), bytes.size()}).compound;
    } catch (...) { return std::nullopt; }
}
BlockEntityNames const& gameBlockEntityNames() { return sharedBlockEntityNames(); }
std::optional<std::pair<std::string, std::string>> noteInstrumentMismatch(BlockSource& source, BlockPos const& pos,
                                                                         bool aboveKnown, Block const* above,
                                                                         bool belowKnown, Block const* below) {
    using SharedTypes::v1_26_20::NoteBlockInstrument;
#ifdef LAMIUM_MCAPI_PENDING
    // L-305: nothing tells what the file's neighbors declare, and every note
    // block would be expected to play the harp.
    return std::nullopt;
#endif
    if (!versionSensitiveAllowed(capabilities::Id::NoteBlockInstrument)) return std::nullopt;
    auto expected = noteInstrument(declaredBy({aboveKnown, above}, 0), declaredBy({belowKnown, below}, 1),
                                   NoteBlockInstrument::Harp);
    if (!expected) return std::nullopt;
    std::optional<NoteBlockInstrument> actual;
    try { actual = NoteBlockActor::getInstrument(source, pos); } catch (...) {}
    if (!actual || *actual == NoteBlockInstrument::None || *actual == *expected) return std::nullopt;
    return std::pair{instrumentName(*expected), instrumentName(*actual)};
}
TargetIcon waterIcon() {
    try {
        // Looked up each time: a block pointer kept across a registry reload crashed elsewhere.
        auto found = Block::tryGetFromRegistry(HashedString{"minecraft:water"});
        Block const* water = found ? &*found : nullptr;
        return water ? textureIcon(*water) : TargetIcon{};
    } catch (...) { return {}; }
}
// The block's states as card rows (named where L-112 knows them) and the
// rest as raw "key: value" lines, leaving out `fixed` (shown by the
// schematic rows instead).
void appendStates(TargetInfo& result, Block const& block, std::set<std::string> const& fixedStates, bool nether) {
    auto const& tags = block.mSerializationId->mTags;
    auto found = tags.find("states");
    if (found != tags.end()) {
        if (auto* states = std::get_if<CompoundTag>(&found->second.mTagStorage)) {
            for (auto const& [key,value] : states->mTags) {
                if (fixedStates.contains(key)) continue;
                std::optional<TargetInfo::DetailRow> detail;
                if (auto* v = std::get_if<ByteTag>(&value.mTagStorage))
                    detail = interpretBlockState(key, StateKind::Integer, v->data, {}, result.identifier, nether);
                else if (auto* v = std::get_if<IntTag>(&value.mTagStorage))
                    detail = interpretBlockState(key, StateKind::Integer, v->data, {}, result.identifier, nether);
                else if (auto* v = std::get_if<StringTag>(&value.mTagStorage))
                    detail = interpretBlockState(key, StateKind::Text, 0, *v, result.identifier, nether);
                if (detail) {
                    result.details.push_back(std::move(*detail));
                    continue;
                }
                std::optional<std::string> text;
                if (auto* v = std::get_if<ByteTag>(&value.mTagStorage)) text = std::to_string(v->data);
                else if (auto* v = std::get_if<IntTag>(&value.mTagStorage)) text = std::to_string(v->data);
                else if (auto* v = std::get_if<StringTag>(&value.mTagStorage)) text = *v;
                if (text) result.states.push_back(key + ": " + *text);
            }
        }
    }
}
// The nearest schematic ghost in front of the aimed block (L-184): its block
// as the card's target, marked as a block still to place.
std::optional<TargetInfo> ghostTarget(LocalPlayer& player, BlockSource& source, bool includeStates, std::optional<ViewRay> const& ray,
                                      bool throughBlocks, bool includeBlockEntity) {
    double x, y, z, dx, dy, dz, reach;
    if (ray) { x = ray->x; y = ray->y; z = ray->z; dx = ray->dx; dy = ray->dy; dz = ray->dz; reach = ray->reach; }
    else {
        Vec3 eye = playerEye(player), view = player.getViewVector(1.f);
        x = eye.x; y = eye.y; z = eye.z; dx = view.x; dy = view.y; dz = view.z;
        reach = 6;
    }
    if (!(reach > 0)) return std::nullopt;
    auto ghost = schematic::ghosts::ghostAlong(source, static_cast<int>(player.getDimensionId()), x, y, z, dx, dy, dz, reach,
                                                   throughBlocks);
    if (!ghost || !ghost->block) return std::nullopt;
    Block const& block = *ghost->block;
    BlockPos pos{ghost->cell.x, ghost->cell.y, ghost->cell.z};
    TargetInfo result{block.buildDescriptionName(), block.getTypeName()};
    if (result.name.empty()) result.name = result.identifier;
    result.blockPosition = TargetInfo::BlockPosition{pos.x, pos.y, pos.z};
    result.icon = blockIcon(source, pos, block);
    if (includeStates) appendStates(result, block, {}, static_cast<int>(player.getDimensionId()) == 1);
    // L-184: the file's own block entity data and the instrument it will play,
    // so a ghost and the block it becomes read alike.
    if (includeBlockEntity) {
        auto type = block.getBlockType().mBlockEntityType;
        // A head's rotation as the turned placement wants it, as its model is drawn.
        if (ghost->blockEntity)
            for (auto& row : blockEntityRows(schematic::entitycheck::placedEntity(*ghost->blockEntity, ghost->turn),
                                             sharedBlockEntityNames(), ghostHeldBackFields(type), std::nullopt))
                result.details.push_back(std::move(row));
        if (type == BlockActorType::Music)
            try { appendGhostInstrument(result.details, *ghost); } catch (...) {}
    }
    // A ghost of the selected placement on an ignored place keeps its ghost
    // (L-183) and says it is ignored instead of still to place.
    auto checked = schematic::ghosts::mismatchAt(source, ghost->cell);
    result.details.push_back(checked && checked->ignore == schematic::IgnoreMark::Place ? ignoredRow() : ghostRow());
    result.ghost = true;
    result.distance = schematic::entryDistance(x, y, z, dx, dy, dz, {ghost->cell.x, ghost->cell.y, ghost->cell.z});
    return result;
}
// The first real water or lava along the ray, before any other block (L-264).
// `entered` reports how far along the ray it lies, for L-304.
std::optional<TargetInfo> liquidTarget(BlockSource& source, bool includeStates, ViewRay const& ray, bool nether,
                                       double& entered) {
    for (auto const& cell : schematic::CellWalk(ray.x, ray.y, ray.z, ray.dx, ray.dy, ray.dz, ray.reach)) {
        BlockPos pos{cell.x, cell.y, cell.z};
        if (!source.getChunkAt(pos)) return std::nullopt;
        Block const& block = source.getBlock(pos);
        if (!schematic::ghosts::liquidKind(block)) {
            if (block.isAir()) continue;
            return std::nullopt;
        }
        TargetInfo result{block.buildDescriptionName(), block.getTypeName()};
        if (result.name.empty()) result.name = result.identifier;
        result.blockPosition = TargetInfo::BlockPosition{pos.x, pos.y, pos.z};
        result.icon = blockIcon(source, pos, block);
        if (includeStates) appendStates(result, block, {}, nether);
        entered = schematic::entryDistance(ray.x, ray.y, ray.z, ray.dx, ray.dy, ray.dz, cell);
        result.distance = entered;
        return result;
    }
    return std::nullopt;
}
std::optional<ViewRay> detachedTargetRay(IClientInstance& client, float targetDistance, bool targetFullRange) {
    auto* player = client.getLocalPlayer();
    auto view = player ? CameraSessions::instance().detachedViewRay(client) : std::nullopt;
    if (!view) return std::nullopt;
    auto const& height = player->getDimension().mHeightRange;
    double reach = schematic::reachInHeight(view->y, view->dy,
        targetReach(targetDistance, targetFullRange, client.getOptions().getViewDistanceChunks()), height->mMin, height->mMax);
    return ViewRay{view->x, view->y, view->z, view->dx, view->dy, view->dz, reach, true};
}
std::optional<ViewRay> targetRay(IClientInstance& client, float targetDistance, bool targetFullRange) {
    if (auto detached = detachedTargetRay(client, targetDistance, targetFullRange)) return detached;
    auto* player = client.getLocalPlayer();
    if (!player) return std::nullopt;
    auto const& height = player->getDimension().mHeightRange;
    Vec3 eye = playerEye(*player), view = player->getViewVector(1.f);
    double reach = schematic::reachInHeight(eye.y, view.y,
        targetReach(targetDistance, targetFullRange, client.getOptions().getViewDistanceChunks()), height->mMin, height->mMax);
    return ViewRay{eye.x, eye.y, eye.z, view.x, view.y, view.z, reach};
}
std::optional<TargetInfo> collectTargetInfo(IClientInstance& client, bool includeStates, std::optional<ViewRay> ray,
                                            bool includeSchematic, bool includeLiquids, bool includeBlockEntity, bool includeContents) {
    auto* player = client.getLocalPlayer();
    if (!player) return {};
    Pick pick;
    auto const& latest = client.getLatestHitResult();
    bool gameHit = latest.mType == HitResultType::Tile || latest.mType == HitResultType::Entity;
    std::optional<double> gameDistance;
    if (gameHit && ray && !ray->detached) {
        // The length of the game's own ray, which is what the row shows (GitHub
        // issue 87); the eye stands in when that ray starts elsewhere.
        auto const& start = latest.mStartPos;
        double ox = start.x - ray->x, oy = start.y - ray->y, oz = start.z - ray->z;
        bool const own = ox * ox + oy * oy + oz * oz < 1;
        double dx = latest.mPos.x - (own ? start.x : ray->x), dy = latest.mPos.y - (own ? start.y : ray->y),
               dz = latest.mPos.z - (own ? start.z : ray->z);
        gameDistance = std::sqrt(dx * dx + dy * dy + dz * dz);
        gameHit = *gameDistance <= ray->reach;
        // L-285: the block under the feet, which the game reports as an
        // indirect hit when its ray meets nothing, is not the aimed block; the
        // card then looks along the view as the ghost pick does.
        if (gameHit && latest.mIndirectHit) {
            gameHit = false;
            gameDistance.reset();
        }
    }
    auto ghostRay = ray;
    bool onGameLine = false;
    if (ray && (ray->detached || !gameHit)) pick = pickAlong(*player, *ray);
    else {
        // Ghosts are searched on the game's own ray (its start and direction
        // from the hit), up to just short of its hit. The eye ray and the
        // frame's view run a little off that ray, which at a block's or a
        // ghost's edge met other cells and flickered (L-222, L-224). An entity
        // hit counts too: a ghost in front of it is the target.
        if (ray && gameDistance) {
            auto const& from = latest.mStartPos;
            auto const& way = latest.mRayDir;
            double length = std::sqrt(double(way.x) * way.x + double(way.y) * way.y + double(way.z) * way.z);
            double ex = latest.mPos.x - from.x, ey = latest.mPos.y - from.y, ez = latest.mPos.z - from.z;
            double d = std::sqrt(ex * ex + ey * ey + ez * ez);
            double ox = from.x - ray->x, oy = from.y - ray->y, oz = from.z - ray->z;
            // Trust the game's ray only when it starts near the eye.
            if (length > 0 && std::isfinite(d) && d > 0 && ox * ox + oy * oy + oz * oz < 1) {
                ghostRay = ViewRay{from.x, from.y, from.z, way.x / length, way.y / length, way.z / length, d - .05};
                onGameLine = true;
            }
            // Otherwise: back from the game's hit along the frame's view.
            double view = std::sqrt(ray->dx * ray->dx + ray->dy * ray->dy + ray->dz * ray->dz);
            if (!onGameLine && view > 0) {
                double ux = ray->dx / view, uy = ray->dy / view, uz = ray->dz / view, back = *gameDistance;
                ghostRay = ViewRay{latest.mPos.x - ux * back, latest.mPos.y - uy * back, latest.mPos.z - uz * back,
                                   ux, uy, uz, back - .05};
                onGameLine = true;
            }
        }
        pick.type = latest.mType;
        pick.block = latest.mBlock;
        if (latest.mType == HitResultType::Entity) pick.entity = latest.getEntity();
    }
    struct { HitResultType mType; BlockPos mBlock; } hit{pick.type, pick.block};
    auto const hitDistance = ray && (ray->detached || !gameHit) ? pick.distance : gameDistance;
    // Real water and lava, when the option is on, are the target only in front
    // of a ghost, as the option's help says (L-278): the nearest of the two
    // wins, and a ghost at the same distance keeps the target, so a ghost in
    // front of water is never replaced by the water behind it (L-304).
    std::optional<TargetInfo> liquid;
    double liquidEntered = 0;
    if (includeLiquids && ghostRay && (hit.mType != HitResultType::Entity || onGameLine))
        liquid = liquidTarget(player->getDimensionBlockSource(), includeStates, *ghostRay,
                              static_cast<int>(player->getDimensionId()) == 1, liquidEntered);
    // A ghost in front of the aimed block (or in the air) is the target.
    if (includeSchematic && (hit.mType != HitResultType::Entity || onGameLine)) {
        auto ghostRayLimited = ghostRay;
        if (liquid && ghostRayLimited) ghostRayLimited->reach = schematic::ghostReach(liquidEntered, ghostRayLimited->reach);
        if (auto ghost = ghostTarget(*player, player->getDimensionBlockSource(), includeStates, ghostRayLimited,
                                     onGameLine, includeBlockEntity))
            return ghost;
    }
    if (liquid) return liquid;
    if (hit.mType == HitResultType::Entity) {
        auto* entity = pick.entity;
        if (!entity || entity == player || entity->mRemoved
            || entity->getDimensionId() != player->getDimensionId()) return {};
        // Respect the game's filtered name, then use its localized entity type.
        // The weak hit reference is resolved only for this snapshot.
        TargetInfo result{entity->getFilteredNameTag(),entity->getTypeName()};
        result.icon = droppedIcon(*entity);
        if (result.icon.kind == IconKind::None) result.icon = fallingIcon(*entity, *player);
        if (result.icon.kind == IconKind::None) result.icon = entityIcon(client, result.identifier);
        if (result.name.empty()) {
            auto key = entity->getEntityLocNameString();
            result.name = getI18n().get(key,getI18n().getCurrentLanguage());
            if (result.name.empty() || result.name == key) result.name = result.identifier;
        }
        // Mob details need no hook beyond the hit reference already held.
        if (includeStates && entity->hasType(ActorType::Mob)) {
            int health = entity->getHealth(), maxHealth = entity->getMaxHealth();
            if (maxHealth > 0 && health >= 0) {
                float progress = std::clamp(static_cast<float>(health) / maxHealth, 0.f, 1.f);
                result.details.push_back({"target.health",
                    std::to_string(health) + " / " + std::to_string(maxHealth), false, progress, DetailKind::Health,
                    health, maxHealth});
            }
            int armor = static_cast<Mob*>(entity)->getArmorValue();
            if (armor > 0)
                result.details.push_back({"target.armor", std::to_string(armor), false,
                                          std::clamp(static_cast<float>(armor) / 20.f, 0.f, 1.f), DetailKind::Armor});
            result.details.push_back({"target.age", entity->isBaby() ? "target.baby" : "target.adult", true, {}});
            // The synced flag only: the client has no breeding timers (L-33). Shown for adult animals, the mobs
            // feeding can put in love; "no" says only that it is not in love now (a cooldown looks the same).
            if (entity->hasType(ActorType::Animal) && !entity->isBaby())
                result.details.push_back({"target.inLove", entity->getStatusFlag(ActorFlags::Inlove) ? "target.yes" : "target.no", true, {}});
            if (entity->isTame()) {
                std::string owner = "target.yes";
                bool ownerIsKey = true;
                if (auto* ownerMob = entity->getOwner()) {
                    auto name = ownerMob->getFilteredNameTag();
                    if (!name.empty()) { owner = std::move(name); ownerIsKey = false; }
                }
                result.details.push_back({"target.tamed", std::move(owner), ownerIsKey, {}});
            }
        }
        result.distance = hitDistance;
        return result;
    }
    if (hit.mType != HitResultType::Tile) return {};
    auto const& range = player->getDimension().mHeightRange;
    if (hit.mBlock.y < range->mMin || hit.mBlock.y >= range->mMax) return {};
    auto& source = player->getDimensionBlockSource();
    if (!source.getChunkAt(hit.mBlock)) return {};
    auto const& block = source.getBlock(hit.mBlock);
    if (block.isAir()) return {};
    TargetInfo result{block.buildDescriptionName(),block.getTypeName()};
    result.blockPosition = TargetInfo::BlockPosition{hit.mBlock.x,hit.mBlock.y,hit.mBlock.z};
    // The pick-block item (seeds for crops, the block item otherwise).
    result.icon = blockIcon(source, hit.mBlock, block);
    if (result.name.empty()) result.name = result.identifier;
    // The selected schematic placement's block here, when it differs (L-93):
    // its rows replace the card's own rows for the same states.
    std::vector<TargetInfo::DetailRow> schematicDetails;
    std::set<std::string> fixedStates;
    if (auto& runtime = Runtime::instance(); includeSchematic && runtime.enabled() && runtime.snapshot()->schematic.enabled) {
        auto verification = schematic::ghosts::verification();
        auto snapshot = schematic::session::snapshot();
        int index = verification->placement;
        if (!verification->stale && verification->revision == snapshot.revision && index == snapshot.selected
            && index >= 0 && static_cast<size_t>(index) < snapshot.placements.size()) {
            auto const& shown = snapshot.placements[static_cast<size_t>(index)];
            auto const& placement = shown.placement;
            schematic::Point offset{hit.mBlock.x - placement.placement.origin.x,
                hit.mBlock.y - placement.placement.origin.y, hit.mBlock.z - placement.placement.origin.z};
            if (shown.structure && placement.visible && placement.dimension == static_cast<int>(player->getDimensionId())
                && schematic::layerShown(placement.layers, shown.structure->size, placement.placement, offset)) {
                // Read just this cell now; the capped background list may be old or omit it.
                // L-183: an ignored place says so; a cell whose differences
                // rules all cover reads as correct, and ruled differences of
                // a wrong state are not listed.
                auto m = schematic::ghosts::mismatchAt(source, {hit.mBlock.x, hit.mBlock.y, hit.mBlock.z});
                if (m && !m->entity && m->ignore == schematic::IgnoreMark::Place) schematicDetails.push_back(ignoredRow());
                else if (m && !m->entity && m->ignore == schematic::IgnoreMark::None) {
                    std::erase_if(m->states, [](auto const& d) { return d.ruled; });
                    schematicDetails = schematicRows(m->state, m->expectedName, m->expected, m->states,
                        result.identifier, [](std::string_view key) { return ui::translated(key); });
                    for (auto const& d : m->states) fixedStates.insert(d.key);
                    // A state's row carries its key, a block entity row the label
                    // as it is drawn (`entityStates` in GhostVerify.cpp); the
                    // card's own rows are matched against either.
                }
            }
        }
    }
    if (includeStates) appendStates(result, block, fixedStates, static_cast<int>(player->getDimensionId()) == 1);
    // What the block keeps outside its states (L-300); read only when the card
    // shows details, so the option off costs no lookup.
    // A field the schematic row already shows, with the value now, is left
    // out like a fixed state (L-303: the instrument read twice).
    if (includeBlockEntity)
        for (auto& row : blockEntityDetails(source, hit.mBlock, block, static_cast<int>(player->getDimensionId())))
            if (!fixedStates.contains(row.labelIsKey ? ui::translated(row.label) : row.label))
                result.details.push_back(std::move(row));
    // What only the server side knows, asked for only while the card shows it.
    if (includeContents) {
        auto const type = block.getBlockType().mBlockEntityType;
        if (type == BlockActorType::Chest || type == BlockActorType::BarrelBlock || type == BlockActorType::ShulkerBox)
            serverContents::append(result, static_cast<int>(player->getDimensionId()), hit.mBlock.x, hit.mBlock.y,
                                   hit.mBlock.z);
    }
    // A listed highlight type says so (L-320), shown like the schematic rows
    // whether or not other details are.
    try {
        auto settings = Runtime::instance().snapshot();
        auto const& listed = settings->visuals.highlightBlocks;
        if (std::any_of(listed.begin(), listed.end(), [&](auto const& e) { return e.name == result.identifier; }))
            result.details.push_back({"target.highlight", "target.highlight.listed", true, {}, DetailKind::Highlight});
    } catch (...) {}
    for (auto& row : schematicDetails) result.details.push_back(std::move(row));
    result.distance = hitDistance;
    return result;
}
void startTargetIcons() {
    exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>(
        [](auto&) {
            clearSpawnEggIndex();
            forgetNoteSounds();
            forgetBlockEntityRows();
            forgetStackData();
            playerList::forget();
        });
}
void stopTargetIcons() {
    if (exitListener) {
        ll::event::EventBus::getInstance().removeListener(exitListener);
        exitListener.reset();
    }
    clearSpawnEggIndex();
    forgetNoteSounds();
    capabilities::stop(capabilities::Id::NoteBlockSounds);
}
}
