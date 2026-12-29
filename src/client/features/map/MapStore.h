#pragma once
#include "features/map/MapAreaImage.h"
#include "features/map/MapBlocks.h"
#include "features/map/MapRegion.h"
#include "features/map/WorldMapView.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace lamium::map { class RegionCodec; }
namespace lamium::map::store {
// The world map's saved regions (BACKLOG L-60 world map). Regions near the
// followed point stay in memory: the scan records into them and the minimap reads
// them for chunks the client has not loaded. A worker thread reads and saves
// region files and builds the world map's images; it runs while a world is
// joined and is joined on world exit and mod stop. Every call is safe from
// any thread; the game calls come from the client thread.
void start();
void stop();

// Each frame while recording: follows world changes (`world` counts joins,
// `folder` is where this world's map is saved, none uses temporary session files),
// keeps nearby regions loaded, saves changed ones, forgets far ones.
void frame(unsigned world, std::optional<std::filesystem::path> const& folder, MapLayer layer, double x, double z,
           double now);
// Before `folder` is deleted: when it is the folder in use (the joined server was given other data and no
// frame has followed), saves and lets go of it as a world exit does; the next frame attaches again. May wait
// for the worker. False when the store is busy ending and the folder may still be written.
bool release(std::filesystem::path const& folder);
void record(MapLayer layer, ChunkKey chunk, std::array<Column, 256> const& columns,
            ColumnMask const& produced, ColumnMask const& scanned);
bool needsRevision(MapLayer layer, ChunkKey chunk);
// The caller marks these as partial in each scan grid; reports are consumed once.
std::vector<ChunkKey> takeRevisionReports(MapLayer layer);
// A chunk from loaded regions; false when nothing is known there.
bool cached(MapLayer layer, ChunkKey chunk, std::array<Column, 256>& out);
// Creates the region if needed and reports whether its saved file has merged.
// A scan with stand-ins waits for this so it cannot mask saved cave columns.
bool ensureReady(MapLayer layer, ChunkKey chunk);
std::optional<Column> column(MapLayer layer, int x, int z);
// Whether a column is recorded, also far away: with `load` its region is then
// loaded, and it is Unknown until that is done.
enum class Own { No, Yes, Unknown };
Own own(MapLayer layer, int x, int z, bool load);

// What others shared (SharedMapSession.cpp) shows in the images where one's own
// record has nothing. These regions of theirs came, changed or went (`any`: some
// of it is here); `whole`: and no others are here.
struct SharedChange {
    MapLayer layer;
    RegionKey key;
    bool any = false;
};
void sharedChanged(unsigned world, std::vector<SharedChange> const& changes, bool whole);

// For sharing the map (SharedMapSession.cpp), each for the join `world` counts
// alone: one world's record must never go to another. While `on`, the chunks whose
// record changed are kept until they are taken.
void trackRecorded(bool on);
std::vector<std::pair<MapLayer, ChunkKey>> takeRecorded(unsigned world);
bool follows(unsigned world);
// Every region saved or recorded; none before the saved folder is listed.
std::optional<std::vector<std::pair<MapLayer, RegionKey>>> savedRegions(unsigned world);
// A region as it is recorded now, from its file when it is not in memory: for
// a thread that may wait. `later`: it is being read, ask again.
struct Snapshot {
    std::shared_ptr<RegionData const> data;
    bool later = false;
};
// Nothing either for a file last written before `since` (Unix milliseconds).
Snapshot snapshot(unsigned world, MapLayer layer, RegionKey key, RegionCodec& codec, std::uint64_t since = 0);

// Images are drawn in the looks of today's resource packs (L-509). The game's
// thread reads them: the blocks some image needs, at most `limit` of them, and
// their looks once read (MapBlocks.h). An image made before its blocks were
// read shows the saved colors and is built again. Forgotten with the world.
std::vector<std::uint16_t> unreadBlocks(size_t limit);
void setLook(std::uint16_t block, std::uint32_t look);

// Built images: pixels null when nothing is recorded there. Version changes
// when the image is rebuilt.
struct Image {
    std::shared_ptr<std::vector<std::uint32_t> const> pixels;
    unsigned version = 0;
};
std::optional<Image> image(MapLayer layer, TileKey tile, std::optional<int> focus = std::nullopt);
// The tiles the world map shows now, in build order; replaces the last list.
// `focus`: the cave layer view's selected height; none builds the broad view.
void want(MapLayer layer, std::vector<TileKey> tiles, std::optional<int> focus = std::nullopt);
// The world map closed: stop building the last view's tiles.
void cancelWanted();
// Wanted tiles not built yet (or being rebuilt).
size_t pending();

// Saving an area as an image (L-462): the worker composes `area` of the
// layer, one pixel per block as the world map's finest images show it, from
// resident regions or the saved files, one region a turn between its other
// work. Dropped when the world changes or the map is cleared. False while
// one is composed or before a world is joined.
bool composeArea(MapLayer layer, std::optional<int> focus, area_image::Area area);
struct AreaProgress {
    int done = 0, total = 0;
};
// None when no area is being composed.
std::optional<AreaProgress> areaProgress();
struct ComposedArea {
    std::vector<std::uint32_t> pixels; // RGBA, row by row; empty when it could not be held
    area_image::Area area;
    bool recorded = false; // Any pixel recorded.
};
// The finished image, once; the store lets go of it.
std::optional<ComposedArea> takeComposedArea();
void dropArea();

// How far the saved and recorded map of a layer reaches; none before the
// saved folder is listed or when nothing is recorded.
std::optional<ExploredIndex::Bounds> exploredBounds(MapLayer layer);

// Custom dimensions (id 3 and up) with saved or recorded regions, in id order.
std::vector<int> customDimensions();
// Bytes saved for this world, once counted; none outside a world or for a
// world kept only for the session.
std::optional<std::uint64_t> usage();
// Deletes this world's saved map. False when there is none to delete.
bool clear();
// Counts clears and world changes; the minimap forgets its scanned chunks
// when it changes so they are recorded again.
unsigned epoch();
}
