#include "features/schematic/GhostVerify.h"
#include "features/schematic/GhostRenderer.h"
#include "features/schematic/BlockChanges.h"
#include "features/schematic/CheckRules.h"
#include "features/schematic/CheckIgnores.h"
#include "features/schematic/BlockEntityCheck.h"
#include "features/information/BlockEntityRows.h"
#include "features/information/NoteSounds.h"
#include "features/information/SchematicTarget.h"
#include "ui/Localization.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/block/actor/BlockActorType.h"
#include "mc/world/level/block/actor/ShulkerBoxBlockActor.h"
#include "app/Versions.h"
#include "mc/world/level/chunk/ChunkState.h"
#include "mc/world/level/chunk/LevelChunk.h"
#include "mc/world/level/material/Material.h"
#include "mc/world/phys/AABB.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <format>
#include <map>
#include <mutex>

namespace lamium::schematic::ghosts {
namespace {
// Entities are looked up this often, and only this close to the player: the
// client does not know entities beyond its tracking range.
constexpr std::chrono::milliseconds entityRefresh{250};
constexpr double entityRange = 48;
Clock::time_point entitiesChecked{};
// Verification of the selected placement, a bounded number of cells per
// frame; a finished pass is published and the next begins.
constexpr std::uint64_t scanBudget = 16384;
// L-256: the scan also stops after this long in a frame (it took about 1.1
// ms of 4-5 ms with 2428 sections, 2026-10-26); a pass then takes more
// frames. Looked at every 256 cells.
constexpr std::chrono::microseconds scanTime{500}, progressTime{250};
// The card and the Check pane re-classify the aimed cell every frame, and a
// block entity read costs a save and a parse (L-303). One read is kept for them
// for as long as the card keeps its own rows; a pass walks each cell once, so it
// always reads fresh and never fills this (it would evict the aimed cell).
struct EntityRead {
    Point world;
    int dimension = 0;
    std::int32_t cell = 0;
    Structure const* structure = nullptr;
    Clock::time_point read;
    std::optional<nbt::Compound> saved;
};
EntityRead lastEntityRead;
std::optional<nbt::Compound> entityRead(BlockSource& region, BlockPos const& pos, int dimension,
                                        std::int32_t cell, Structure const* structure, bool reuse) {
    if (!reuse) return information::savedBlockEntity(region, pos);
    auto now = Clock::now();
    bool same = lastEntityRead.structure == structure && lastEntityRead.cell == cell
        && lastEntityRead.dimension == dimension && lastEntityRead.world == Point{pos.x, pos.y, pos.z};
    if (same && now - lastEntityRead.read < std::chrono::milliseconds(250)) return lastEntityRead.saved;
    lastEntityRead = {Point{pos.x, pos.y, pos.z}, dimension, cell, structure, now,
                      information::savedBlockEntity(region, pos)};
    return lastEntityRead.saved;
}
struct Cell {
    bool inside = false;      // false: outside the structure or a structure void
    CellState state = CellState::Unknown;
    int palette = -1;
    bool air = false, visible = false;
    Point world, offset, local{-1, -1, -1};
    Block const* expected = nullptr;
    Block const* actual = nullptr;
    // The second layer: the file's liquid and the world's extra block (null: none).
    Block const* expectedLiquid = nullptr;
    Block const* actualLiquid = nullptr;
    // A shulker box's opening, kept in block entity data (L-179): the file's,
    // turned with the placement, and the world's; -1 when not compared.
    int expectedFace = -1, actualFace = -1;
    // L-303: the compared block entity fields that differ, as the card names
    // them; and whether the world's block entity was read (it costs a save).
    std::vector<StateDifference> entityStates;
    bool readEntity = false;
    bool entitySkipped = false; // EntityUse::Skip met a block entity to compare: nothing after it is filled
    IgnoreMark mark = IgnoreMark::None; // what the placement's ignore entries make of it (L-183)
};
struct Scan {
    std::uint64_t revision = 0;
    std::string key; // checkKey of the placement being checked
    std::string drawn; // its drawKey: what the rows' cells depend on
    int placement = -1;
    std::uint64_t next = 0;
    Tally tally;
    std::vector<Mismatch> mismatches;
    // The nearest cells of each kind (missing, other mistakes), kept as
    // max-heaps on distance; turned into rows when the pass ends. Cells the
    // entries take out have their own, so they use none of the others' places.
    std::vector<std::pair<double, Cell>> nearMissing, nearMistakes, nearIgnored;
    std::map<std::string, MaterialLine> all, shown;
    std::set<std::tuple<int, int, int>> entityMistakes, entityIgnored;
};
Scan scan;
// L-426: a pass ran every frame whether or not anything changed. When the
// last one ended, whether a change was noticed since a pass began, and when
// the Schematics screen last asked (steady-clock milliseconds).
constexpr std::chrono::milliseconds passRest{2000};
Clock::time_point passEnded{};
std::atomic<bool> changeNoticed{true};
std::atomic<std::int64_t> checkWanted{0};
std::mutex resultMutex;
std::shared_ptr<Verification const> published = std::make_shared<Verification const>();
std::shared_ptr<EntityMistakes const> publishedEntityMistakes = std::make_shared<EntityMistakes const>();
void publishEntityMistakes(std::string key, std::set<std::tuple<int, int, int>> cells,
                           std::set<std::tuple<int, int, int>> ignored) {
    auto value = std::make_shared<EntityMistakes>();
    value->key = std::move(key);
    value->cells = std::move(cells);
    value->ignored = std::move(ignored);
    std::lock_guard lock(resultMutex);
    // Sections draw these verdicts as marks and learn of new ones by
    // hashing: at the old pace for a moment (L-426).
    if (publishedEntityMistakes->key != value->key || publishedEntityMistakes->cells != value->cells
        || publishedEntityMistakes->ignored != value->ignored)
        changes::hurry(std::chrono::milliseconds(2500));
    publishedEntityMistakes = std::move(value);
}
void publish(std::shared_ptr<Verification const> value) {
    std::lock_guard lock(resultMutex);
    published = std::move(value);
}
}

int expectedShulkerFace(Structure const& structure, std::int32_t cell, Placement const& placement) {
    auto found = structure.blockEntities.find(cell);
    if (found == structure.blockEntities.end()) return -1;
    auto const* id = found->second.find("id");
    auto const* facing = found->second.find("facing");
    if (!id || !id->as<std::string>() || *id->as<std::string>() != "ShulkerBox" || !facing || !facing->as<std::int8_t>()) return -1;
    return toWorldFace(*facing->as<std::int8_t>(), placement);
}
int actualShulkerFace(BlockSource& region, Point world) {
    if (!versionSensitiveAllowed(capabilities::Id::SchematicShulker)) return -1;
    auto const* actor = static_cast<BlockSource const&>(region).getBlockEntity(BlockPos{world.x, world.y, world.z});
    if (!actor || actor->getType() != BlockActorType::ShulkerBox) return -1;
    return static_cast<ShulkerBoxBlockActor const*>(actor)->mFacing;
}
// A differing field as a row of the card and the Check list: the card's own
// label and value for it, "-" for a side that holds nothing. The name is the
// label as it is drawn - already translated, or the stored key - because the
// card's own row for the same field carries its key and the two are matched by
// the text the card shows (TargetInfo.cpp `fixedStates`).
std::string fieldLabel(entitycheck::Field const& f) {
    auto const& names = information::gameBlockEntityNames();
    auto label = [&](std::string_view key) {
        std::string text = names.label ? names.label(key) : std::string{};
        return text.empty() ? std::string(key) : text;
    };
    return f.within.empty() ? label(f.key)
        : f.key == "Text"   ? label(f.within)
                            : std::format("{} {}", label(f.within), label(f.key));
}
std::vector<StateDifference> entityStates(std::vector<entitycheck::Difference> const& differences) {
    auto const& names = information::gameBlockEntityNames();
    std::vector<StateDifference> out;
    for (auto const& d : differences) {
        auto const& f = *d.field;
        auto value = [&](std::optional<nbt::Tag> const& tag) -> std::string {
            if (!tag) return "-";
            std::int64_t flag = 0;
            if (tag->type() == nbt::Type::Byte && tag->integer(flag) && (flag == 0 || flag == 1)
                && (f.key.starts_with("has") || f.key.starts_with("Ignore")))
                return ui::translated(flag ? "target.yes" : "target.no");
            auto text = information::blockEntityValue(f.key, *tag, names);
            return text.empty() ? "-" : text;
        };
        out.push_back({fieldLabel(f), value(d.expected), value(d.actual), true, entitycheck::itemId(f)});
    }
    return out;
}

void checkEntities(BlockSource& region, LocalPlayer& player, session::Snapshot const& snapshot, int dimension,
                   std::vector<Resolved>& resolved) {
    auto now = Clock::now();
    if (now - entitiesChecked < entityRefresh) return;
    entitiesChecked = now;
    Vec3 feet = player.getFeetPos();
    // The selected placement's entities reach the check's rows only when a
    // pass ends (L-426): one found or lost asks for a pass.
    size_t const selected = snapshot.selected >= 0 ? static_cast<size_t>(snapshot.selected) : resolved.size();
    auto const before = selected < resolved.size() ? resolved[selected].entityPlaced : std::vector<std::optional<bool>>{};
    for (size_t i = 0; i < snapshot.placements.size() && i < resolved.size(); ++i) {
        auto const& shown = snapshot.placements[i];
        auto& r = resolved[i];
        std::fill(r.entityPlaced.begin(), r.entityPlaced.end(), std::nullopt);
        bool wanted = shown.placement.visible || static_cast<int>(i) == snapshot.selected;
        if (r.entities.empty() || !shown.structure || !shown.placement.entities || !wanted || shown.placement.dimension != dimension)
            continue;
        std::vector<EntitySpot> expected;
        std::vector<size_t> judged;
        double lowX = 1e18, lowY = 1e18, lowZ = 1e18, highX = -1e18, highY = -1e18, highZ = -1e18;
        for (size_t e = 0; e < r.entities.size(); ++e) {
            auto const& at = r.entities[e].at;
            double dx = at.x - feet.x, dy = at.y - feet.y, dz = at.z - feet.z;
            if (dx * dx + dy * dy + dz * dz > entityRange * entityRange) continue;
            BlockPos pos{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), static_cast<int>(std::floor(at.z))};
            auto* chunk = region.getChunkAt(pos);
            if (!chunk || chunk->mLoadState->load() < ChunkState::Loaded) continue;
            expected.push_back({r.entities[e].identifier, at.x, at.y, at.z});
            judged.push_back(e);
            lowX = std::min(lowX, at.x); lowY = std::min(lowY, at.y); lowZ = std::min(lowZ, at.z);
            highX = std::max(highX, at.x); highY = std::max(highY, at.y); highZ = std::max(highZ, at.z);
        }
        if (expected.empty()) continue;
        constexpr float grow = static_cast<float>(entityReach) + .5f;
        AABB area{Vec3{static_cast<float>(lowX) - grow, static_cast<float>(lowY) - grow, static_cast<float>(lowZ) - grow},
                  Vec3{static_cast<float>(highX) + grow, static_cast<float>(highY) + grow, static_cast<float>(highZ) + grow}};
        // Owned copies: the actors are not kept past this call.
        std::vector<std::string> names;
        std::vector<Vec3> positions;
        for (Actor* actor : region.fetchEntities(&player, area, false, false)) {
            if (!actor || actor->mRemoved || names.size() >= 4 * maxEntities) continue;
            names.push_back(actor->getTypeName());
            positions.push_back(actor->getFeetPos());
        }
        std::vector<EntitySpot> actual;
        for (size_t a = 0; a < names.size(); ++a) actual.push_back({names[a], positions[a].x, positions[a].y, positions[a].z});
        auto placed = matchEntities(expected, actual);
        for (size_t k = 0; k < judged.size(); ++k) r.entityPlaced[judged[k]] = placed[k];
    }
    if (selected < resolved.size() && resolved[selected].entityPlaced != before) changeNoticed = true;
}
namespace {
// The schematic's entities in the finished pass: their own material lines
// and a "not placed" row for each one missing in the shown layers.
void addEntityResults(Verification& result, session::Shown const& shown, Resolved const& r) {
    if (!shown.placement.entities) return;
    std::map<std::string, MaterialLine> all, visible;
    for (size_t e = 0; e < r.entities.size(); ++e) {
        auto const& ghost = r.entities[e];
        bool here = r.entityPlaced[e].value_or(false);
        bool inLayer = layerShown(shown.placement.layers, shown.structure->size, shown.placement.placement, ghost.offset);
        for (auto* lines : {&all, &visible}) {
            if (lines == &visible && !inLayer) continue;
            auto& line = (*lines)[ghost.identifier];
            if (line.name.empty()) { line.item = ghost.placer; line.name = ghost.name; line.icon = ghost.icon; line.entity = true; }
            ++line.needed;
            if (here) ++line.placed;
        }
        if (inLayer && r.entityPlaced[e] == false && result.mismatches.size() < maxMismatches) {
            Point cell{static_cast<int>(std::floor(ghost.at.x)), static_cast<int>(std::floor(ghost.at.y)), static_cast<int>(std::floor(ghost.at.z))};
            result.mismatches.push_back({CellState::Missing, cell, ghost.icon, {}, ghost.name, {}, true});
        }
    }
    for (auto& [key, line] : all) result.materials.push_back(std::move(line));
    for (auto& [key, line] : visible) result.visibleMaterials.push_back(std::move(line));
}

// A wrong-state cell's differences: its block states (those the settings
// leave out not listed, L-262), a shulker box's opening, block entity fields,
// then waterlogging. All of them: an ignore entry (L-183) may cover any.
std::vector<StateDifference> cellDifferences(Cell const& c) {
    std::vector<StateDifference> out;
    if (!c.expected || !c.actual || c.actual->isAir()) return out;
    if (c.actual != c.expected) {
        auto expected = blockStates(*c.expected), actual = blockStates(*c.actual);
        if (unsigned on = checkRules())
            for (auto* states : {&expected, &actual}) std::erase_if(*states, [on](auto const& s) { return rules::ignoredState(s.first, on); });
        // An off/on pair (L-262) differs by name: say which is on.
        auto shouldBe = rules::switchedOn(c.expected->getTypeName()), now = rules::switchedOn(c.actual->getTypeName());
        if (shouldBe && now && shouldBe->on != now->on) {
            expected[std::string(shouldBe->state)] = shouldBe->on ? "1" : "0";
            actual[std::string(shouldBe->state)] = now->on ? "1" : "0";
        }
        out = stateDifferences(expected, actual, SIZE_MAX);
    }
    if (c.expectedFace >= 0 && c.actualFace >= 0 && c.expectedFace != c.actualFace)
        out.push_back(faceDifference(c.expectedFace, c.actualFace));
    out.insert(out.end(), c.entityStates.begin(), c.entityStates.end());
    // Listed with the others, so ignoring the block's states cannot pass a
    // cell whose water is still wrong. An air cell's liquid is its block.
    if (!c.air && c.expectedLiquid != c.actualLiquid) out.push_back(liquidDifference(c.expectedLiquid, c.actualLiquid));
    return out;
}
// One cell of a placement, the n-th of its placed box (x, then y, then z
// fastest), compared with the world. The world's block entity: a pass over
// the whole placement always reads fresh; a caller asking every frame about
// the same cell (the card) may keep its read for a short while; a section
// build must not read at all (up to a section's cells in one frame).
enum class EntityUse { Fresh, Reuse, Skip };
Cell classifyCell(BlockSource& region, session::Shown const& shown, Resolved const& blocks, Size placed, std::uint64_t n,
                  EntityUse entity = EntityUse::Fresh) {
    Cell c;
    auto const& structure = *shown.structure;
    auto const& placement = shown.placement;
    int ox = static_cast<int>(n / (static_cast<std::uint64_t>(placed.y) * placed.z));
    int oy = static_cast<int>(n / placed.z % placed.y);
    int oz = static_cast<int>(n % placed.z);
    c.offset = {ox, oy, oz};
    c.world = {placement.placement.origin.x + ox, placement.placement.origin.y + oy, placement.placement.origin.z + oz};
    auto local = toLocal(structure.size, placement.placement, c.world);
    if (!local) return c;
    auto paletteIndex = structure.blocks[static_cast<size_t>(structure.cell(local->x, local->y, local->z))];
    if (paletteIndex == voidCell || static_cast<size_t>(paletteIndex) >= blocks.blocks.size()) return c;
    c.inside = true;
    c.local = *local;
    c.palette = static_cast<int>(paletteIndex);
    c.air = structure.palette[static_cast<size_t>(paletteIndex)].isAir();
    c.expected = blocks.blocks[static_cast<size_t>(paletteIndex)];
    c.visible = layerShown(placement.layers, structure.size, placement.placement, c.offset, *local);
    BlockPos pos{c.world.x, c.world.y, c.world.z};
    auto* chunk = region.getChunkAt(pos);
    if (!chunk || chunk->mLoadState->load() < ChunkState::Loaded) { c.state = CellState::Unknown; return c; }
    c.actual = &region.getBlock(pos);
    auto const* actual = c.actual;
    auto cellIndex = static_cast<size_t>(structure.cell(local->x, local->y, local->z));
    if (cellIndex < structure.liquids.size())
        if (auto index = structure.liquids[cellIndex]; index != voidCell && static_cast<size_t>(index) < blocks.blocks.size())
            if (auto const* liquid = blocks.blocks[static_cast<size_t>(index)]; liquid && liquidKind(*liquid)) c.expectedLiquid = liquid;
    if (Block const& extra = region.getExtraBlock(pos); !extra.isAir()) c.actualLiquid = &extra;
    // Air with water in the second layer is judged against the water.
    Block const* against = c.air ? c.expectedLiquid : c.expected;
    bool same = against && actual == against;
    bool sameType = against && &actual->getBlockType() == &against->getBlockType();
    // L-262: the relaxations the settings turn on, for blocks only.
    if (against && !same && !c.air && !actual->isAir())
        if (unsigned on = checkRules()) {
            same = relaxedSame(*against, *actual, on);
            sameType = relaxedSameType(*against, *actual, on);
        }
    if (same && !c.air) {
        c.expectedFace = expectedShulkerFace(structure, static_cast<std::int32_t>(cellIndex), placement.placement);
        if (c.expectedFace >= 0) c.actualFace = actualShulkerFace(region, c.world);
        // Unreadable is not a mistake: the block alone decides, as before.
        if (c.actualFace >= 0 && c.actualFace != c.expectedFace) same = false;
    }
    // L-303: the block entity fields the client keeps current; read only for
    // a file entry that carries one. Unreadable passes, as above. Also for a
    // block of the right kind in other states: an empty flower pot's states
    // differ from a planted one's, and the row must still name the plant.
    if ((same || sameType) && !c.air && !actual->isAir()) {
        bool ignoreSign = signTextIgnored();
        if (auto found = structure.blockEntities.find(static_cast<std::int32_t>(cellIndex));
            found != structure.blockEntities.end() && !blockEntitiesIgnored() && entitycheck::compared(found->second, ignoreSign)) {
            if (entity == EntityUse::Skip) { c.entitySkipped = true; return c; }
            c.readEntity = true;
            if (auto saved = entityRead(region, pos, placement.dimension, static_cast<std::int32_t>(cellIndex),
                                        shown.structure.get(), entity == EntityUse::Reuse)) {
                // L-301: the stored note is the one the world loaded with.
                if (auto note = information::playedNote(pos, placement.dimension)) saved->set("note", {std::int32_t{*note}});
                auto fileStates = blockStates(*against);
                auto differences = entitycheck::differences(found->second, *saved, placement.placement, ignoreSign, &fileStates);
                if (!differences.empty()) {
                    same = false;
                    c.entityStates = entityStates(differences);
                }
            }
            // A note block's instrument comes from the blocks above and
            // below; the file's decide it where both stand in the file.
            if (entitycheck::entityId(found->second) == "Music") {
                auto fileAt = [&](int dy) -> std::pair<bool, Block const*> {
                    int y = local->y + dy;
                    if (y < 0 || y >= structure.size.y) return {false, nullptr};
                    auto index = structure.blocks[static_cast<size_t>(structure.cell(local->x, y, local->z))];
                    if (index == voidCell || static_cast<size_t>(index) >= blocks.blocks.size()) return {false, nullptr};
                    if (structure.palette[static_cast<size_t>(index)].isAir()) return {true, nullptr};
                    auto const* block = blocks.blocks[static_cast<size_t>(index)];
                    return {block != nullptr, block};
                };
                auto [aboveKnown, above] = fileAt(1);
                auto [belowKnown, below] = fileAt(-1);
                if (auto instrument = information::noteInstrumentMismatch(region, pos, aboveKnown, above, belowKnown, below)) {
                    same = false;
                    c.entityStates.push_back({ui::translated("blockEntity.instrument"), instrument->first, instrument->second, true,
                                              std::string(instrumentItem)});
                }
            }
        }
    }
    c.state = classifyReading({.placeholder = actual->getMaterial().mType == SharedTypes::v1_26_20::MaterialType::ClientRequestPlaceholder,
                               .expectsAir = c.air,
                               .expectsLiquid = c.expectedLiquid != nullptr,
                               .known = c.expected != nullptr,
                               .same = same,
                               .sameType = sameType,
                               .actualAir = actual->isAir(),
                               .liquidsMatch = c.expectedLiquid == c.actualLiquid},
                              placement.countExtras);
    // L-183: the state stays what the world shows; the mark says how the
    // entries count it. Differences are read only for a wrong state a rule
    // may cover. An extra's air cell takes a place too.
    {
        auto const& name = structure.palette[static_cast<size_t>(paletteIndex)].name;
        if (placement.ignored.touches(c.local, name)) {
            std::vector<StateDifference> all;
            if (c.state == CellState::State) all = cellDifferences(c);
            c.mark = judgeIgnores(c.state, all, placement.ignored, c.local, name, c.state == CellState::State && all.empty());
        }
    }
    return c;
}
// A classified cell as a row of the Check list, with every difference and
// what covers each (L-183): the Check tab dims the ignored ones.
constexpr size_t listedDifferences = 8;
Mismatch mismatchFor(Cell const& c, Resolved const& blocks, session::Shown const& shown) {
    Mismatch m{c.state, c.world, {}, {}, {}, {}};
    m.ignore = c.mark;
    std::string_view fileBlock;
    if (c.palette >= 0) {
        if (!c.air) {
            auto const& info = blocks.items[static_cast<size_t>(c.palette)];
            m.expected = info.icon;
            m.expectedName = info.name;
        }
        fileBlock = shown.structure->palette[static_cast<size_t>(c.palette)].name;
        m.local = c.local;
        m.fileBlock = std::string(fileBlock);
    }
    if (c.actual && !c.actual->isAir()) {
        auto info = describe(*c.actual, c.actual->getTypeName());
        m.actual = info.icon;
        m.actualName = info.name;
        if (c.state == CellState::State && c.expected) {
            m.states = cellDifferences(c);
            if (!c.air) markRuled(m.states, shown.placement.ignored, fileBlock);
            if (m.states.size() > listedDifferences) { m.states.resize(listedDifferences); m.statesCut = true; }
            m.identifier = c.expected->getTypeName();
        }
    }
    return m;
}
// Progress of every placement for the Placed list: correct / total in its
// shown layers, counted in the background only while the list is on screen.
// The selected placement takes its numbers from the full check instead.
constexpr std::uint64_t progressBudget = 8192;
std::atomic<std::int64_t> progressWanted{0}; // steady-clock milliseconds of the last request
struct ProgressScan {
    size_t index = 0;
    std::string key;
    std::uint64_t next = 0;
    Tally tally;
} progressScan;
std::mutex progressMutex;
std::map<std::string, Tally> progressDone; // by drawKey
void recordProgress(std::string const& key, Tally const& tally) {
    std::lock_guard lock(progressMutex);
    progressDone[key] = tally;
}
std::int64_t steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}
}

void stepProgress(BlockSource& region, session::Snapshot const& snapshot, int dimension, std::vector<Resolved> const& resolved) {
    if (steadyMs() - progressWanted.load() > 1000) return;
    size_t count = snapshot.placements.size();
    if (!count || resolved.size() != count) return;
    auto const progressUntil = Clock::now() + progressTime;
    for (std::uint64_t budget = progressBudget, tries = 0; budget && tries <= count; ) {
        if (progressScan.index >= count) progressScan.index = 0;
        auto const& shown = snapshot.placements[progressScan.index];
        bool usable = static_cast<int>(progressScan.index) != snapshot.selected && shown.structure
            && shown.placement.dimension == dimension && resolved[progressScan.index].structure == shown.structure.get();
        auto key = checkKey(shown.placement);
        if (!usable) { ++progressScan.index; progressScan.key.clear(); ++tries; continue; }
        if (progressScan.key != key) { progressScan.key = key; progressScan.next = 0; progressScan.tally = {}; }
        Size placed = placedSize(shown.structure->size, shown.placement.placement.rotation);
        std::uint64_t total = static_cast<std::uint64_t>(placed.x) * placed.y * placed.z;
        bool read = false;
        for (; progressScan.next < total && budget; ++progressScan.next, --budget) {
            if (((budget & 255) == 0 || read) && Clock::now() >= progressUntil) return;
            auto c = classifyCell(region, shown, resolved[progressScan.index], placed, progressScan.next);
            read = c.readEntity;
            if (c.inside && c.visible) progressScan.tally.add(c.state, !c.air, c.mark);
        }
        if (progressScan.next < total) return;
        recordProgress(drawKey(shown.placement), progressScan.tally);
        progressScan.key.clear();
        ++progressScan.index;
        ++tries;
    }
}
void stepScan(BlockSource& region, session::Snapshot const& snapshot, int dimension, Vec3 const& camera,
              std::vector<Resolved> const& resolved) {
    int index = snapshot.selected;
    bool valid = index >= 0 && index < static_cast<int>(snapshot.placements.size())
        && snapshot.placements[static_cast<size_t>(index)].structure
        && snapshot.placements[static_cast<size_t>(index)].placement.dimension == dimension;
    if (!valid) {
        if (scan.placement != -1) {
            scan = {};
            scan.revision = snapshot.revision;
            auto none = std::make_shared<Verification>();
            none->revision = snapshot.revision;
            publish(std::move(none));
            publishEntityMistakes({}, {}, {});
        }
        return;
    }
    // A change to another placement, or to this one's name or visibility,
    // keeps the pass going.
    auto structureKey = std::format("|{}", static_cast<void const*>(snapshot.placements[static_cast<size_t>(index)].structure.get()));
    auto key = checkKey(snapshot.placements[static_cast<size_t>(index)].placement) + structureKey;
    auto drawn = drawKey(snapshot.placements[static_cast<size_t>(index)].placement) + structureKey;
    if (scan.key != key) {
        // Only the ignore entries changed (L-183): the rows' cells are still
        // where the ghosts are, so the Check tab keeps them; their verdicts
        // wait for the next pass (outdated).
        bool moved = scan.drawn != drawn;
        scan = {};
        scan.key = key;
        scan.drawn = drawn;
        changeNoticed = true;
        std::lock_guard lock(resultMutex);
        // Another placement's block entity mistakes are not this one's.
        if (moved) publishedEntityMistakes = std::make_shared<EntityMistakes const>();
        if (published->complete && !published->stale && (moved || !published->outdated)) {
            auto kept = std::make_shared<Verification>(*published);
            (moved ? kept->stale : kept->outdated) = true;
            published = std::move(kept);
        }
    }
    // Readers hold the published revision against the session's (the target
    // card's line): another one asks for a pass.
    if (scan.revision != snapshot.revision) changeNoticed = true;
    scan.revision = snapshot.revision;
    scan.placement = index;
    auto const& shown = snapshot.placements[static_cast<size_t>(index)];
    auto const& structure = *shown.structure;
    auto const& placement = shown.placement;
    auto const& blocks = resolved[static_cast<size_t>(index)];
    Size placed = placedSize(structure.size, placement.placement.rotation);
    std::uint64_t total = static_cast<std::uint64_t>(placed.x) * placed.y * placed.z;
    auto addMaterial = [](std::map<std::string, MaterialLine>& lines, ItemInfo const& info, bool correct) {
        auto key = info.item.empty() ? "block:" + info.name : info.item;
        auto& line = lines[key];
        if (line.name.empty()) { line.item = info.item; line.name = info.name; line.icon = info.icon; }
        line.needed += static_cast<std::uint64_t>(info.perBlock);
        if (correct) line.placed += static_cast<std::uint64_t>(info.perBlock);
    };
    if (scan.next == 0
        && !passStarts(changeNoticed.exchange(false), steadyMs() - checkWanted.load() <= 1000, Clock::now() - passEnded, passRest))
        return;
    auto const scanUntil = Clock::now() + scanTime;
    // A block entity read (L-303) costs about as much as hundreds of plain
    // cells, so the clock is looked at after each one too.
    bool read = false;
    for (std::uint64_t budget = scanBudget; scan.next < total && budget; ++scan.next, --budget) {
        if (((budget & 255) == 0 || read) && Clock::now() >= scanUntil) break;
        auto c = classifyCell(region, shown, blocks, placed, scan.next);
        read = c.readEntity;
        if (!c.inside) continue;
        if (!c.entityStates.empty()) scan.entityMistakes.insert({c.world.x, c.world.y, c.world.z});
        if (c.readEntity && c.mark == IgnoreMark::Items) scan.entityIgnored.insert({c.world.x, c.world.y, c.world.z});
        auto paletteIndex = c.palette;
        bool visible = c.visible, air = c.air;
        CellState state = c.state;
        Point world = c.world;
        // L-183: an ignored place is in no count and asks for no material;
        // a cell whose differences rules all cover is placed.
        auto counted = countedState(state, c.mark);
        if (!air && counted) {
            auto const& info = blocks.items[static_cast<size_t>(paletteIndex)];
            addMaterial(scan.all, info, counted == CellState::Correct);
            if (visible) addMaterial(scan.shown, info, counted == CellState::Correct);
        }
        if (!visible) continue;
        scan.tally.add(state, !air, c.mark);
        bool mistake = state == CellState::Missing || state == CellState::Wrong || state == CellState::State || state == CellState::Extra;
        if (!mistake) continue;
        // Capped per kind and nearest first: in a large build the missing
        // blocks alone filled the list and the wrong ones never showed; nor
        // may cells the entries take out fill it (L-183).
        auto& near = c.mark != IgnoreMark::None ? scan.nearIgnored
            : state == CellState::Missing ? scan.nearMissing : scan.nearMistakes;
        double dx = world.x + .5 - camera.x, dy = world.y + .5 - camera.y, dz = world.z + .5 - camera.z;
        double distance = dx * dx + dy * dy + dz * dz;
        auto farther = [](auto const& a, auto const& b) { return a.first < b.first; };
        if (near.size() < maxMismatches) { near.push_back({distance, c}); std::push_heap(near.begin(), near.end(), farther); }
        else if (distance < near.front().first) {
            std::pop_heap(near.begin(), near.end(), farther);
            near.back() = {distance, c};
            std::push_heap(near.begin(), near.end(), farther);
        }
    }
    if (scan.next < total) return;
    auto result = std::make_shared<Verification>();
    result->revision = scan.revision;
    result->placement = index;
    result->complete = true;
    result->visible = scan.tally;
    recordProgress(drawKey(placement), scan.tally);
    for (auto* near : {&scan.nearMistakes, &scan.nearMissing})
        for (auto const& [distance, cell] : *near) scan.mismatches.push_back(mismatchFor(cell, blocks, shown));
    result->mismatches = std::move(scan.mismatches);
    for (auto& [key, line] : scan.all) result->materials.push_back(std::move(line));
    for (auto& [key, line] : scan.shown) result->visibleMaterials.push_back(std::move(line));
    addEntityResults(*result, shown, blocks);
    // After the entities, whose rows stop at the cap: ignored rows take none of it.
    for (auto const& [distance, cell] : scan.nearIgnored) result->mismatches.push_back(mismatchFor(cell, blocks, shown));
    sortMismatches(result->mismatches, camera.x, camera.y, camera.z);
    sortMaterials(result->materials);
    sortMaterials(result->visibleMaterials);
    publish(std::move(result));
    publishEntityMistakes(drawKey(placement), std::move(scan.entityMistakes), std::move(scan.entityIgnored));
    // Start the next pass.
    passEnded = Clock::now();
    scan.entityMistakes.clear();
    scan.entityIgnored.clear();
    scan.next = 0;
    scan.tally = {};
    scan.mismatches.clear();
    scan.nearMissing.clear();
    scan.nearMistakes.clear();
    scan.nearIgnored.clear();
    scan.all.clear();
    scan.shown.clear();
}

void wantProgress() { progressWanted = steadyMs(); }
void wantCheck() { checkWanted = steadyMs(); }
void noticeChange() { changeNoticed = true; }
std::optional<Tally> progress(SavedPlacement const& placement) {
    std::lock_guard lock(progressMutex);
    auto found = progressDone.find(drawKey(placement));
    if (found == progressDone.end()) return std::nullopt;
    return found->second;
}
std::shared_ptr<Verification const> verification() {
    std::lock_guard lock(resultMutex);
    return published;
}
std::optional<Mismatch> checkedCell(BlockSource& region, Point world, std::vector<Resolved> const& resolved) {
    std::shared_ptr<Verification const> result;
    {
        std::lock_guard lock(resultMutex);
        result = published;
    }
    auto snapshot = session::snapshot();
    int index = result->placement;
    if (index < 0 || static_cast<size_t>(index) >= snapshot.placements.size() || static_cast<size_t>(index) >= resolved.size()) return std::nullopt;
    auto const& shown = snapshot.placements[static_cast<size_t>(index)];
    if (!shown.structure || resolved[static_cast<size_t>(index)].structure != shown.structure.get()) return std::nullopt;
    Size placed = placedSize(shown.structure->size, shown.placement.placement.rotation);
    auto const& o = shown.placement.placement.origin;
    int ox = world.x - o.x, oy = world.y - o.y, oz = world.z - o.z;
    if (ox < 0 || oy < 0 || oz < 0 || ox >= placed.x || oy >= placed.y || oz >= placed.z) return std::nullopt;
    auto n = (static_cast<std::uint64_t>(ox) * placed.y + static_cast<std::uint64_t>(oy)) * placed.z + static_cast<std::uint64_t>(oz);
    auto c = classifyCell(region, shown, resolved[static_cast<size_t>(index)], placed, n, EntityUse::Reuse);
    if (!c.inside) return std::nullopt;
    return mismatchFor(c, resolved[static_cast<size_t>(index)], shown);
}
bool ignoredAt(BlockSource& region, session::Shown const& shown, Resolved const& blocks, Point world,
               EntityMistakes const* judged) {
    if (!shown.structure || shown.placement.ignored.empty()) return false;
    Size placed = placedSize(shown.structure->size, shown.placement.placement.rotation);
    auto const& o = shown.placement.placement.origin;
    int ox = world.x - o.x, oy = world.y - o.y, oz = world.z - o.z;
    if (ox < 0 || oy < 0 || oz < 0 || ox >= placed.x || oy >= placed.y || oz >= placed.z) return false;
    auto n = (static_cast<std::uint64_t>(ox) * placed.y + static_cast<std::uint64_t>(oy)) * placed.z + static_cast<std::uint64_t>(oz);
    auto c = classifyCell(region, shown, blocks, placed, n, EntityUse::Skip);
    if (c.entitySkipped)
        return shown.placement.ignored.place(c.local, shown.structure->palette[static_cast<size_t>(c.palette)].name)
            || (judged && judged->passed(world));
    return c.inside && c.mark != IgnoreMark::None;
}
std::string itemName(std::string_view item, std::string_view identifier) {
    // The target card's names (L-112), whatever the state's value type.
    auto state = [&](std::string const& key) {
        auto named = information::stateLabel(key, identifier);
        return named.labelIsKey ? ui::translated(named.label) : named.label;
    };
    if (item == instrumentItem) return ui::translated("blockEntity.instrument");
    if (item == openingItem) return state("minecraft:facing_direction");
    if (item.starts_with('#')) {
        for (auto const& f : entitycheck::fields)
            if (entitycheck::itemId(f) == item) return fieldLabel(f);
        return std::string(item.substr(1));
    }
    return state(std::string(item));
}
void resetVerification() {
    entitiesChecked = {};
    scan = {};
    passEnded = {};
    changeNoticed = true;
    lastEntityRead = {};
    publish(std::make_shared<Verification const>());
    publishEntityMistakes({}, {}, {});
}
std::shared_ptr<EntityMistakes const> entityMistakes() {
    std::lock_guard lock(resultMutex);
    return publishedEntityMistakes;
}
}
