#include "features/map/MapRegion.h"
#include "features/map/WorldMapView.h"
#include "features/map/SeedLink.h"
#include "features/map/WorldMapMenu.h"
#include "features/map/WorldMapLayout.h"
#include "features/map/MapFaces.h"
#include "features/map/SkinGeometry.h"
#include "features/map/MapMarks.h"
#include <map>
#include <cmath>
#include <numbers>
#include <format>
void check(bool, char const*);
namespace {
using namespace lamium::map;
std::array<Column, 256> chunkOf(std::uint32_t color, std::int16_t height) {
    std::array<Column, 256> columns{};
    for (auto& c : columns) c = {color, height};
    return columns;
}
void mapMarks() {
    using namespace lamium::map;
    // L-139: a waypoint over a placement over a shape; a small placement inside a large one.
    std::vector<ScreenMark> marks{{shapeKey(7), 0, 0, 100, 100}, {placementKey(3), 10, 10, 90, 90},
                                  {placementKey(4), 40, 40, 60, 60}, {waypointKey(9), 50, 50, 50, 50}, {waypointKey(11), 80, 80, 80, 80}};
    check(markAt(marks, 52, 51) == waypointKey(9), "a waypoint over placements and shapes takes the cursor");
    check(markAt(marks, 45, 45) == placementKey(4), "of overlapping placements the smaller one is reached");
    check(markAt(marks, 20, 20) == placementKey(3) && markAt(marks, 5, 5) == shapeKey(7), "placements come before shapes");
    check(markAt(marks, 82, 81) == waypointKey(11) && !markAt(marks, 150, 150), "another point is reached where it is; empty map is nothing");
    std::vector<ScreenMark> twins{{waypointKey(1), 10, 10, 10, 10}, {waypointKey(2), 10, 10, 10, 10}};
    check(markAt(twins, 10, 10) == waypointKey(1), "two waypoints in one place stay apart by id; the first drawn wins");
    check(present(marks, placementKey(4)) && !present(marks, placementKey(5)) && !present(marks, shapeKey(3)),
          "a selection on a mark that is gone is dropped");
    LayerSwitches on{true, false, true};
    check(layerShown(on, MarkLayer::Waypoint) && !layerShown(on, MarkLayer::Placement)
              && layerShown(on, MarkLayer::Shape) && !layerShown({false, true, true}, MarkLayer::Waypoint),
          "each layer switch hides its own marks (L-146)");
    check(listKind(MarkLayer::Waypoint) == 0 && listKind(MarkLayer::Placement) == 1
              && listKind(MarkLayer::Shape) == 2 && clampListKind(5) == 0 && clampListKind(2) == 2,
          "the side panel's list follows a mark's layer; an unknown saved choice lists waypoints (L-204)");
}
void regions() {
    check(regionOfChunk({15, -1}) == RegionKey{0, -1} && regionOfChunk({16, -16}) == RegionKey{1, -1}
              && regionOfChunk({-17, 0}) == RegionKey{-2, 0}, "chunks fall into 16x16-chunk regions");
    check(regionOfBlock(-1, 256) == RegionKey{-1, 1} && regionIndex(-1, 256) == 255,
          "negative blocks index from the region's own corner");
    RegionData region;
    std::vector<bool> recorded(regionColumns, false);
    auto grass = packColor(90, 160, 60);
    check(mergeChunk(region, {-1, 2}, chunkOf(grass, 70), &recorded), "a new chunk changes the region");
    check(!mergeChunk(region, {-1, 2}, chunkOf(grass, 70), &recorded), "the same chunk again changes nothing");
    auto half = chunkOf(packColor(10, 20, 30), 64);
    for (size_t i = 0; i < 128; ++i) half[i].color = 0;
    mergeChunk(region, {-1, 2}, half);
    std::array<Column, 256> back{};
    check(copyChunk(region, {-1, 2}, back) && back[0].color == grass && back[200].height == 64,
          "unknown columns keep what was recorded; known ones replace it");
    check(!copyChunk(region, {0, 0}, back), "a chunk never recorded is unknown");
    auto partial = chunkOf(packColor(1, 2, 3), 60);
    partial[5] = {};
    partial[6] = {};
    std::array<Column, 256> saved{};
    std::array<bool, 256> provisional{};
    saved[5] = {grass, 70};
    saved[7] = {grass, 70};
    saved[8] = {grass, 70};
    saved[9] = {packColor(0, 0, 0), 70};
    provisional[8] = provisional[9] = true;
    fillFromSaved(partial, provisional, saved);
    check(partial[5].color == grass && partial[5].height == 70 && !(partial[6].color >> 24)
          && partial[7].color == packColor(1, 2, 3),
          "blocks not received yet show the saved column; received ones and unknown ones stay");
    check(partial[8].color == grass && partial[9].color == packColor(1, 2, 3),
          "stand-in tints yield to saved colors, but never to the black the tint bug saved");
    check(recorded[static_cast<size_t>(regionIndex(-16, 32))] && !recorded[0], "recording marks the columns it wrote");

    auto bytes = encodeRegion(region);
    auto decoded = decodeRegion(bytes);
    check(decoded && decoded->colors == region.colors && decoded->heights == region.heights, "a region survives saving");
    check(bytes.size() < 1000, "runs keep a mostly empty region small");
    check(!decodeRegion(bytes.substr(0, bytes.size() - 8)) && !decodeRegion("LMR1") && !decodeRegion("junk"),
          "a short or foreign file is not a region");
    auto wrong = bytes;
    wrong[4] = static_cast<char>(0xFF);
    wrong[5] = static_cast<char>(0xFF);
    check(!decodeRegion(wrong), "runs past the end are rejected");

    RegionData disk;
    mergeChunk(disk, {0, 0}, chunkOf(packColor(1, 2, 3), 5));
    mergeChunk(disk, {-1, 2}, chunkOf(packColor(4, 5, 6), 6));
    RegionData live;
    std::vector<bool> mask(regionColumns, false);
    mergeChunk(live, {-1, 2}, chunkOf(grass, 70), &mask);
    underlay(live, mask, disk);
    check(copyChunk(live, {0, 0}, back) && back[0].color == packColor(1, 2, 3), "the saved file fills what was not scanned");
    check(copyChunk(live, {-1, 2}, back) && back[0].color == grass, "what was scanned since wins over the file");
}
void images() {
    {
        // L-215: never-built images come before rebuilds of stale ones.
        std::vector<int> wanted{1, 2, 3, 4};
        auto stale = [](int id) { return id <= 2; };
        auto missingNone = [](int) { return false; };
        check(*nextBuild(wanted, [](int id) { return id == 4; }, stale) == 4
                  && *nextBuild(wanted, missingNone, stale) == 1
                  && nextBuild(wanted, missingNone, [](int) { return false; }) == wanted.end(),
              "an image never built is made before stale ones are rebuilt");
        check(*nextBuild(wanted, [](int id) { return id == 4; }, stale, false) == 1
                  && *nextBuild(wanted, [](int id) { return id == 4; }, [](int) { return false; }, false) == 4,
              "on the other turn a stale image is rebuilt first, and a never-built one when none is stale");
        check(quarterAction(true, false, true, true) == Quarter::Keep && quarterAction(false, true, true, true) == Quarter::Draw,
              "unchanged quarters are kept, rebuilt ones drawn");
        check(quarterAction(false, false, true, true) == Quarter::KeepAndRetry,
              "a recorded quarter that could not be made now keeps its pixels and is tried again");
        check(quarterAction(false, false, false, true) == Quarter::Clear && quarterAction(false, false, true, false) == Quarter::Clear,
              "only a quarter with nothing recorded, or nothing to keep, is cleared");
        check(quarterUnchanged(true, true, 7, 7, true) && !quarterUnchanged(true, true, 7, 9, true)
                  && !quarterUnchanged(true, true, 7, 7, false) && !quarterUnchanged(true, true, 0, 0, true)
                  && !quarterUnchanged(false, true, 7, 7, true),
              "a quarter is kept only while its child is the very image it was made from");
    }
    RegionData region;
    auto stone = packColor(100, 100, 100);
    mergeChunk(region, {0, 0}, chunkOf(stone, 64));
    region.heights[static_cast<size_t>(regionIndex(5, 5))] = 66;
    auto pixels = shadeRegion(region);
    check(pixels[0] == stone && pixels[static_cast<size_t>(regionIndex(20, 0))] == 0, "level ground keeps its color, unknown stays clear");
    check(channel(pixels[static_cast<size_t>(regionIndex(5, 5))], 0) > 100 && channel(pixels[static_cast<size_t>(regionIndex(6, 5))], 0) < 100,
          "a step up is lighter and the column after it darker");
    // The layer view dims a floor far from the selected height; a nearby one
    // keeps the broad image's shading.
    RegionData layered;
    mergeChunk(layered, {0, 0}, chunkOf(stone, 64));
    layered.heights[static_cast<size_t>(regionIndex(5, 5))] = 66;
    layered.heights[static_cast<size_t>(regionIndex(7, 5))] = 32;
    auto broad = shadeRegion(layered);
    auto focused = shadeRegion(layered, 66);
    check(channel(focused[static_cast<size_t>(regionIndex(7, 5))], 0)
              < channel(broad[static_cast<size_t>(regionIndex(7, 5))], 0)
          && focused[static_cast<size_t>(regionIndex(5, 5))] == broad[static_cast<size_t>(regionIndex(5, 5))],
          "the layer view dims another height and keeps the selected one");
    std::vector<std::uint32_t> parent(regionColumns, 0);
    downsampleInto(parent, pixels, 3);
    check(parent[static_cast<size_t>(128 * 256 + 128)] != 0 && parent[0] == 0 && parent[static_cast<size_t>(128 * 256 + 140)] == 0,
          "a quarter lands in its corner at half size");
    std::vector<std::uint32_t> kept(regionColumns, stone);
    clearQuadrant(kept, 1);
    check(kept[128] == 0 && kept[127] == stone && kept[static_cast<size_t>(127 * 256 + 255)] == 0
              && kept[static_cast<size_t>(128 * 256 + 255)] == stone,
          "clearing a quarter leaves the other three");
    check(layerFolder({0, 0, false}) == "overworld" && layerFolder({1, 4, true}) == "nether/y64"
              && layerFolder({0, -4, true}) == "overworld/y-64" && layerFolder({2, 0, false}) == "end",
          "each dimension, cave layer and surface layer has its folder");
    check(mapLayer(1, 70, true) == MapLayer{1, 4, true} && mapLayer(1, 0, true) == MapLayer{1, 0, true}
              && mapLayer(0, 70, true) == MapLayer{0, 4, true} && mapLayer(0, 70, false) == MapLayer{0, 0, false},
          "cave layers are 16-block bands; surfaces are one layer");
    check(caveFocusKey(0) == 0 && caveFocusKey(7) == 8 && caveFocusKey(8) == 8
              && caveFocusKey(-5) == -8 && caveFocusKey(-4) == 0,
          "cave image keys snap to the nearest focus-slack step");
    check(tileCoversRegion({0, 4, -3}, {4, -3}) && tileCoversRegion({1, 2, -2}, {4, -3})
              && !tileCoversRegion({1, 1, -2}, {4, -3}) && !tileCoversRegion({1, 2, -1}, {4, -3}),
          "a tile at its own LOD covers the region without shifting the tile again");
    check(regionFileName({-3, 7}) == "r.-3.7.lm2" && regionFileName({-3, 7}, true) == "r.-3.7.lmr",
          "new and legacy region files are named by position");
    check(regionOfFileName("r.-3.7.lmr") == RegionKey{-3, 7} && !regionOfFileName("r.3.lmr") && !regionOfFileName("r.a.1.lmr")
              && !regionOfFileName("r.1.2.lmr.tmp") && !regionOfFileName("r.-.2.lmr") && !regionOfFileName("r.99999999999.0.lmr"),
          "region file names read back; other files are not regions");
    check(layerOfFolder("overworld") == MapLayer{0, 0, false} && layerOfFolder("nether/y64") == MapLayer{1, 4, true}
              && !layerOfFolder("nether/y-16") && !layerOfFolder("nether/y128")
              && layerOfFolder("overworld/y-64") == MapLayer{0, -4, true} && layerOfFolder("end") == MapLayer{2, 0, false}
              && layerOfFolder("dimension5") == MapLayer{5, 0, false} && !layerOfFolder("nether/y7") && !layerOfFolder("nether")
              && layerOfFolder("dimension5/y-32") == MapLayer{5, -2, true} && layerFolder(caveLayer(5, -20)) == "dimension5/y-32"
              && !layerOfFolder("dimension5/y7") && !layerOfFolder("dimension5/x0") && !layerOfFolder("dimension2/y0")
              && !layerOfFolder("") && !layerOfFolder("overworld/old")
              && !layerOfFolder("overworld/y7"),
          "surface and cave layer folders read back");
    check(caveHeightAllowed(0, -64) && caveHeightAllowed(0, 319) && !caveHeightAllowed(0, -65)
              && !caveHeightAllowed(0, 320) && caveHeightAllowed(1, 0) && caveHeightAllowed(1, 127)
              && !caveHeightAllowed(1, -1) && !caveHeightAllowed(1, 128) && !caveHeightAllowed(2, 64)
              && caveHeightAllowed(3, -500) && caveHeightAllowed(7, 1000) && !caveHeightAllowed(3, customMaxY + 1),
          "cave recording stays inside each dimension's build range, add-on ones within the store's bound, and never records End caves");
    check(layerOfFolder("overworld/y304") == MapLayer{0, 19, true} && !layerOfFolder("overworld/y-80")
              && !layerOfFolder("overworld/y320") && !layerOfFolder("nether/y2147483632")
              && layerAllowed({0, -4, true}) && layerAllowed({1, 7, true})
              && !layerAllowed({0, 20, true}) && !layerAllowed({1, -1, true}) && !layerAllowed({2, 0, true})
              && layerAllowed({5, 0, true}) && layerAllowed({5, -128, true}) && !layerAllowed({5, 128, true}),
          "listing and store guards reject out-of-range cave bands; custom dimensions keep caves (L-445)");
    auto opened = stableLayer(63, 64, false);
    check(layerFolder(caveLayer(0, opened)) == "overworld/y48" && layerFolder(caveLayer(0, 64)) == "overworld/y64",
          "a boundary step opens the band the recorder keeps");
}
void view() {
    WorldView v{100, -50, defaultWorldScale, 400, 200};
    check(std::abs(v.screenX(100) - 200) < 1e-9 && std::abs(v.worldZ(100) + 50) < 1e-9, "the center is mid-screen");
    double wx = v.worldX(300), wz = v.worldZ(40);
    v.zoomAt(300, 40, 2);
    check(v.zoom == defaultWorldScale + 2 && std::abs(v.worldX(300) - wx) < 1e-9 && std::abs(v.worldZ(40) - wz) < 1e-9,
          "zooming keeps the point under the cursor");
    v.zoomAt(0, 0, 99);
    check(v.zoom == static_cast<int>(worldScales.size()) - 1, "zoom stops at the closest step");
    check(worldScales[defaultWorldScale] == 2 && worldScales[alwaysFarthestScale] == 1 / 8., "steps keep their meaning");
    WorldView pan{0, 0, 16, 100, 100}; // One unit per block.
    pan.pan(10, -4);
    check(std::abs(pan.centerX + 10) < 1e-9 && std::abs(pan.centerZ - 4) < 1e-9, "dragging moves the map with the cursor");

    check(lodFor(2, 2) == 0 && lodFor(1 / 8., 2) == 2 && lodFor(1 / 8., 1) == 3 && lodFor(1 / 64., 1) == 6
              && lodFor(worldScales[0], 1) == maxLod,
          "the image level follows screen pixels per block, out to the farthest step");

    // L-187: zooming out stops where the explored map fits.
    check(farthestScaleFor(512, 512, 400, 200) == alwaysFarthestScale, "a small map still zooms out to 1/8");
    int far = farthestScaleFor(20000, 6000, 400, 200);
    check(20000 * worldScales[far] <= 400 && 6000 * worldScales[far] <= 200
              && (20000 * worldScales[far + 1] > 400 || 6000 * worldScales[far + 1] > 200),
          "a wide explored map gets the closest step that fits it");
    check(farthestScaleFor(1e9, 1e9, 400, 200) == 0, "beyond the last step, the last step");
    WorldView out{0, 0, alwaysFarthestScale, 400, 200};
    out.zoomAt(200, 100, -1);
    check(out.zoom == alwaysFarthestScale, "without a wide map, zoom stops at 1/8");
    out.farthest = far;
    out.zoomAt(200, 100, -99);
    check(out.zoom == far, "with one, zoom goes out to its step");
    out.farthest = alwaysFarthestScale;
    out.zoomAt(200, 100, -1);
    check(out.zoom == far, "a view already farther is not pushed in");
    out.zoomAt(200, 100, 1);
    check(out.zoom == far + 1, "and can still zoom in");

    ExploredIndex index;
    check(index.empty() && !index.bounds() && !index.has({0, 0, 0}), "nothing explored");
    check(index.add({-3, 2}) && !index.add({-3, 2}) && index.add({5, -1}), "regions are added once");
    auto b = index.bounds();
    check(b && b->x0 == -768 && b->z0 == -256 && b->x1 == 1536 && b->z1 == 768, "bounds cover the regions in blocks");
    check(index.has({0, -3, 2}) && index.has({1, -2, 1}) && index.has({maxLod, -1, 0}) && !index.has({0, -2, 2})
              && !index.has({1, 0, 0}),
          "coarse tiles know whether a region is under them");
    check(parentTile({0, -1, 3}) == TileKey{1, -1, 1}, "a tile's parent covers it");
    check(ancestorAt({0, -1, 3}, 2) == TileKey{2, -1, 0} && ancestorAt({3, 1, 1}, 1) == TileKey{3, 1, 1},
          "a tile's ancestor at a coarser level covers it");
    {
        std::vector<TileKey> gpu{{0, 0, 0}, {1, 1, 0}, {0, -1, 0}, {2, 0, 0}, {0, 5, 0}, {1, 0, 1}};
        auto standIns = finerStandIns(2, {{2, 0, 0}, {2, -1, 0}}, gpu);
        check(standIns == std::vector<size_t>{1, 5, 0, 2}, "finer images under missing tiles stand in, coarser first");
        check(finerStandIns(0, {{0, 0, 0}}, gpu).empty(), "an image of the level itself is no stand-in");
    }
    WorldView wide{0, 0, defaultWorldScale, 1000, 600}; // 2 units per block: 500 x 300 blocks.
    auto tiles = visibleTiles(wide, 0);
    check(tiles.size() == 4 && tiles.front().x * 256 <= 0 && tiles.front().x * 256 + 256 >= 0, "the tiles on screen, center first");
    check(snapToPixel(10.3, 2) == 10.5 && snapToPixel(10.3, 0) == 10.3, "edges land on screen pixels");
    check(scaleBarBlocks(2, 30) == 20 && scaleBarBlocks(1 / 8., 30) == 500, "the scale bar takes a round length");
}
void seedLinks() {
    check(seedMapPlatform(1, 26, 51) == "bedrock_26_50" && seedMapPlatform(1, 26, 50) == "bedrock_26_50",
          "the game's 1.26.5x is ChunkBase's 26.50 map");
    check(seedMapPlatform(1, 26, 45) == "bedrock_26_30" && seedMapPlatform(1, 26, 23) == "bedrock_26_0",
          "a version takes the map that covers it");
    check(seedMapPlatform(1, 21, 132) == "bedrock_1_21_120" && seedMapPlatform(1, 21, 114) == "bedrock_1_21_110"
              && seedMapPlatform(1, 21, 50) == "bedrock_1_21_50" && seedMapPlatform(1, 21, 40) == "bedrock_1_21",
          "1.21 releases map by patch");
    check(seedMapPlatform(1, 26, 90) == "bedrock_26_50" && seedMapPlatform(1, 30, 0) == "bedrock_26_50",
          "a newer game takes the newest map, never a Java one");
    check(seedMapPlatform(1, 12, 0) == "bedrock_1_14", "an older game takes the oldest map");
    check(seedText(0xFFFFFFFFFFFFFFFFull) == "-1" && seedText(42) == "42", "seeds read as signed numbers");
    check(seedMapUrl(42, "bedrock_26_50", 1, -100, 250, 0.5)
              == "https://www.chunkbase.com/apps/seed-map#seed=42&platform=bedrock_26_50&dimension=nether&x=-100&z=250&zoom=0.5",
          "the link names seed, map, dimension, place and zoom");
    check(seedMapZoom(1) == 1 && seedMapZoom(.25) == .5 && seedMapZoom(1 / 8.) == .25 && seedMapZoom(8) == 1.75,
          "the zoom matches ChunkBase's measured scale");
    check(seedMapZoom(64) == 1.75 && seedMapZoom(1 / 64.) == 0 && seedMapZoom(0) == 1, "the zoom stays in range");
    // L-460: WKD's World Explorer.
    check(wkdVersion(1, 26, 60) == "26.60" && wkdVersion(1, 26, 61) == "26.60" && wkdVersion(1, 26, 0) == "26.0",
          "WKD takes its newest version not newer than the game");
    check(wkdVersion(1, 21, 132) == "1.21.132" && wkdVersion(1, 21, 10) == "1.21" && wkdVersion(1, 30, 0) == "26.66"
              && wkdVersion(1, 12, 0) == "1.20",
          "1.21 by patch; newer and older games take the ends of the table");
    check(wkdDimension(0) == 0 && wkdDimension(1) == -1 && wkdDimension(2) == 1, "WKD numbers the Nether -1, the End 1");
    check(wkdZoom(2) == 2 && wkdZoom(.25) == .25 && wkdZoom(64) == 32 && wkdZoom(0) == 1 && wkdZoom(1 / 3.) == .333,
          "WKD's zoom is pixels per block, kept in range");
    check(wkdUrl(42, "26.60", 1, -100, 250, 0.5)
              == "https://wkd.gg/minecraft/world-explorer/?seed=42&edition=bedrock&version=26.60&dimension=-1&x=-100&z=250&zoom=0.5&px=-100&pz=250",
          "the WKD link names seed, edition, version, dimension, place, zoom and the selected point");
}
void worldMapMenus() {
    using I = MenuItem;
    auto items = [](std::vector<MenuEntry> const& entries) {
        std::vector<I> out;
        for (auto const& e : entries) out.push_back(e.item);
        return out;
    };
    auto lines = [](std::vector<MenuEntry> const& entries) {
        std::vector<bool> out;
        for (auto const& e : entries) out.push_back(e.lineBefore);
        return out;
    };
    auto full = groundMenu(true, true);
    check(items(full) == std::vector<I>{I::AddWaypoint, I::Teleport, I::CopyCoordinates, I::CopySeed, I::OpenSeedMap},
          "ground: the here actions, the copies, then the outside seed map");
    check(lines(full) == std::vector<bool>{false, false, false, false, true}, "a line only before the outside seed map");
    check(items(groundMenu(false, false)) == std::vector<I>{I::AddWaypoint, I::CopyCoordinates}
              && lines(groundMenu(false, false)) == std::vector<bool>{false, false},
          "without teleport and seed items the ground menu has no line");
    auto waypoint = waypointMenu(true);
    check(items(waypoint) == std::vector<I>{I::Rename, I::ToggleVisible, I::Teleport, I::CopyCoordinates, I::OpenScreen, I::Delete}
              && lines(waypoint) == std::vector<bool>{false, false, false, false, false, true},
          "waypoint: Rename first, Delete last, after a line");
    check(items(waypointMenu(false)) == std::vector<I>{I::Rename, I::ToggleVisible, I::CopyCoordinates, I::OpenScreen, I::Delete},
          "a waypoint without teleport keeps Delete last");
    auto placement = areaMenu(true, true);
    check(items(placement) == std::vector<I>{I::UseMoveTarget, I::Rename, I::ToggleVisible, I::Teleport, I::CopyCoordinates, I::OpenScreen, I::Delete}
              && lines(placement) == std::vector<bool>{false, false, false, false, false, false, true},
          "a placement: its move-target action, renamed, shown, travelled to, copied, opened, Delete last");
    check(items(areaMenu(true, false)) == std::vector<I>{I::Rename, I::ToggleVisible, I::Teleport, I::CopyCoordinates, I::OpenScreen, I::Delete},
          "a shape has no schematic move-target action");
    check(items(areaMenu(false, false)) == std::vector<I>{I::Rename, I::ToggleVisible, I::CopyCoordinates, I::OpenScreen, I::Delete},
          "an area without teleport keeps its copied center and Delete last");
    check(areaCenter(10, 11) == 10 && areaCenter(10, 12) == 10 && areaCenter(-12, -11) == -12 && areaCenter(-12, -10) == -12,
          "a footprint's middle block, the lower one of an even width, negative coordinates included");
    check(coordinatesText(-875, 63, 1374, true) == "-875 63 1374" && coordinatesText(-875, 0, 1374, false) == "-875 ~ 1374",
          "copied coordinates are ready for /tp, ~ for an unknown height");
}
void radarFaces() {
    // An 8x4 texture: a 2x3 front at (1,0) in red tones and a 2x1 "nose"
    // front at (4,0) in green; the rest clear.
    std::vector<std::uint8_t> image(8 * 4 * 4, 0);
    auto paint = [&](int x, int y, std::uint8_t r, std::uint8_t g) {
        auto* p = &image[static_cast<size_t>((y * 8 + x) * 4)];
        p[0] = r; p[1] = g; p[2] = 0; p[3] = 255;
    };
    for (int y = 0; y < 3; ++y) for (int x = 1; x < 3; ++x) paint(x, y, static_cast<std::uint8_t>(x * 100), 0);
    paint(4, 0, 0, 200); paint(5, 0, 0, 250);
    // The head spans x 0-2, y 0-3 (y up), at depth 0; the nose 1 nearer, low.
    auto face = composeFace(image.data(), 8, 4, 1, {{0, 0, 2, 3, 0, 1, 0, 2, 3}, {0, 0, 2, 1, -1, 4, 0, 2, 1}});
    check(face && face->width == 2 && face->height == 3, "the front view spans every box");
    check(channel(face->pixels[0], 0) == 100 && channel(face->pixels[1], 0) == 200, "the head's texels keep their places");
    check(channel(face->pixels[4], 1) == 200 && channel(face->pixels[5], 1) == 250, "a nearer box covers the head where it sits");
    auto behind = composeFace(image.data(), 8, 4, 1, {{0, 0, 2, 1, 5, 4, 0, 2, 1}, {0, 0, 2, 3, 0, 1, 0, 2, 3}});
    check(behind && channel(behind->pixels[4], 0) == 100, "a box behind the face is covered by it");
    auto wide = composeFace(image.data(), 8, 4, 1, {{0, 0, 2, 3, 0, 1, 0, 2, 3}, {2, 2, 3, 3, 0, 4, 0, 1, 1}});
    check(wide && wide->width == 3 && channel(wide->pixels[2], 1) == 200 && !(wide->pixels[5] >> 24),
          "a box beside the head widens the face; seen from the front +x lies right; gaps stay clear");
    check(!composeFace(image.data(), 8, 4, 1, {{0, 0, 1, 1, 0, 7, 3, 1, 1}}), "a see-through front has no face");
    image[static_cast<size_t>((3 * 8 + 6) * 4 + 3)] = 40; // A mask alpha, as sheep and cats have.
    auto masked = composeFace(image.data(), 8, 4, 1, {{0, 0, 1, 1, 0, 6, 3, 1, 1}});
    check(masked && channel(masked->pixels[0], 3) == 255, "partial alpha in an entity texture is drawn opaque");
    check(!composeFace(image.data(), 8, 4, 1, {}) && !composeFace(nullptr, 8, 4, 1, {{0, 0, 1, 1, 0, 1, 0, 1, 1}}),
          "no boxes or no image, no face");
    std::vector<std::uint8_t> fine(64 * 64 * 4, 255);
    auto hd = composeFace(fine.data(), 64, 64, 4, {{0, 0, 8, 10, 0, 0, 0, 8, 10}});
    check(hd && hd->width == 8 && hd->height == 10, "a high-resolution face shrinks by a whole factor to fit 16");
    auto thin = reduceFace(std::vector<std::uint32_t>(16, packColor(10, 20, 30)), 16, 1, 4);
    check(thin && thin->width == 4 && thin->height == 1 && thin->pixels == std::vector<std::uint32_t>(4, packColor(10, 20, 30)),
          "a face thinner than its shrink step is read within its picture and keeps its pixels");
    check(baseTexture("minecraft:villager_v2") == "textures/entity/villager2/villager" && baseTexture("minecraft:zombie").empty(),
          "only renderers whose default skin is an overlay use another texture");
    check(!faceLayer("hat") && !faceLayer("helmet") && faceLayer("nose") && faceLayer("head"), "worn layers are left out");
    std::vector<std::uint32_t> atlas;
    writeFace(atlas, 15, *face);
    auto cell = faceAtlasCell(15);
    auto at = [&](int x, int y) { return atlas[static_cast<size_t>(cell.y + y) * faceAtlasSide + cell.x + x]; };
    check(cell.x == faceCellGap + (15 % faceAtlasCells) * faceCellPitch && cell.y == faceCellGap + (15 / faceAtlasCells) * faceCellPitch
              && at(1, 1) == face->pixels[0], "faces sit in their own atlas cells inside an outline");
    {
        // The atlas as the screen samples it: the texel under each pixel's center.
        auto texelAt = [](PixelQuad const& q, int px, int py) {
            return std::pair{static_cast<int>(std::floor(q.u + (px + .5 - q.x) * q.uSpan / q.w)),
                             static_cast<int>(std::floor(q.v + (py + .5 - q.y) * q.vSpan / q.h))};
        };
        bool whole = true, shape = true, refused = !alignedImage(5, 0, 1, 10, 10, 40, 40, 6, faceCellGap)
            && !alignedImage(0, 0, 1, 10, 10, 40, 40, 0, faceCellGap);
        for (int step : {1, 2, 3, 4, 5})
            for (int left = 1500; left < 1500 + step; ++left)
                for (int texel : {1, 2, 3}) {
                    int top = 7 + left % step, cols = 10, rows = 12;
                    auto image = alignedImage(left, top, texel, cols, rows, 40, 60, step, faceCellGap);
                    if (!image) { shape = shape && (step - 1 + texel - 1) / texel > faceCellGap; continue; }
                    whole = whole && image->x % step == 0 && image->y % step == 0 && image->w % step == 0 && image->h % step == 0
                        && image->x <= left && image->x + image->w >= left + cols * texel;
                    for (int py = image->y; py < image->y + image->h; ++py)
                        for (int px = image->x; px < image->x + image->w; ++px) {
                            auto [u, v] = texelAt(*image, px, py);
                            bool inside = px >= left && px < left + cols * texel && py >= top && py < top + rows * texel;
                            int wantU = 40 + static_cast<int>(std::floor(double(px - left) / texel));
                            int wantV = 60 + static_cast<int>(std::floor(double(py - top) / texel));
                            shape = shape && u == wantU && v == wantV && (inside || u < 40 || u >= 40 + cols || v < 60 || v >= 60 + rows)
                                && u >= 40 - faceCellGap && u < 40 + cols + faceCellGap;
                        }
                }
        check(whole, "a face's rectangle is widened to whole GUI units");
        check(shape, "a widened face shows its own texels where they were and clear ones around");
        check(refused, "a rectangle that cannot be widened over clear texels is left as it is");
        // The written atlas: around an outlined face only clear texels are reached.
        auto wide = reduceFace(std::vector<std::uint32_t>(16 * 16, packColor(40, 50, 60)), 16, 16, 1, wholeFaceSide);
        std::vector<std::uint32_t> real;
        writeFace(real, 30, *wide), writeFace(real, 31, *wide), writeFace(real, 30 + faceAtlasCells, *wide);
        writeFace(real, 29, *wide), writeFace(real, 30 - faceAtlasCells, *wide);
        bool around = true;
        auto reach = [&](AtlasCell at, int cols, int rows) {
            for (int step : {2, 3, 4})
                for (int left = 600; left < 600 + step; ++left)
                    for (int texel : {1, 2, 3, 4}) {
                        auto q = alignedImage(left, left + 1, texel, cols, rows, at.x, at.y, step, faceCellGap);
                        if (!q) continue;
                        for (int py = q->y; py < q->y + q->h; ++py)
                            for (int px = q->x; px < q->x + q->w; ++px) {
                                auto [u, v] = texelAt(*q, px, py);
                                bool inside = u >= at.x && u < at.x + cols && v >= at.y && v < at.y + rows;
                                around = around && (inside || !real[static_cast<size_t>(v) * faceAtlasSide + u]);
                            }
                    }
        };
        auto outlined = faceAtlasCell(30);
        reach(outlined, outlinedWidth(*wide), outlinedHeight(*wide));
        check(around, "a widened face reaches only clear texels");
        auto last = faceAtlasCell(faceAtlasCapacity - 1);
        check(last.x + faceCellSide + faceCellGap <= faceAtlasSide && last.y + faceCellSide + faceCellGap <= faceAtlasSide,
              "the last face's cell is inside the atlas with clear texels after it");
    }
    check(at(0, 0) == faceOutline && at(3, 4) == faceOutline && outlinedWidth(*face) == 4, "a one-texel black outline surrounds the face");
    check(faceTexelPixels(8, 24) == 3 && faceTexelPixels(11, 24) == 3 && faceTexelPixels(8, 2) == 1 && faceTexelPixels(0, 24) == 1,
          "texels take whole screen pixels, the same for taller faces, at least one");
    check(faceTexelPixels(4, 24) == 3 && faceTexelPixels(2, 24) == 3 && faceTexelPixels(16, 24) == 3,
          "every mob's texels are the same size, so outlines match and sizes follow the models (L-330)");
    using Runs = std::vector<std::pair<std::size_t, std::size_t>>;
    check(opacityRuns({}).empty() && opacityRuns({1.f, 1.f, 1.f}) == Runs{{0, 3}},
          "faces of one opacity are one draw");
    check(opacityRuns({1.f, .4f, .4f, 1.f, .7f}) == Runs{{0, 1}, {1, 3}, {3, 4}, {4, 5}},
          "a change of opacity starts a new draw and the faces keep their order");
}
void radarMarks() {
    check(markPixels(1080, 100) == 16 && markPixels(1440, 100) == 21 && markPixels(2160, 100) == 32 && markPixels(1080, 50) == 8
              && markPixels(1080, 200) == 32 && markPixels(0, 100) == 16,
          "a mark is 16 px on a 1080 px screen and follows the screen's height and the size setting");
    check(markPixels(200, 50) == markMinPixels && markPixels(8000, 200) == markMaxPixels, "a mark's size stays within its bounds");
    auto const red = packColor(200, 0, 0), blue = packColor(0, 0, 200), ring = packColor(1, 2, 3, 230);
    // A 4x2 picture inside a clear margin: left half red, right half blue.
    Face picture{6, 4, std::vector<std::uint32_t>(24, 0)};
    for (int y = 1; y < 3; ++y)
        for (int x = 1; x < 5; ++x) picture.pixels[static_cast<size_t>(y * 6 + x)] = x < 3 ? red : blue;
    auto same = bakeMark(picture, 4, ring);
    check(same.width == 6 && same.height == 4 && same.pixels[1 * 6 + 1] == red && same.pixels[2 * 6 + 4] == blue,
          "a mark is what shows of its picture, at the longer side asked for");
    check(same.pixels[0] == ring && same.pixels[5] == ring && same.pixels[3 * 6] == ring && same.pixels[1 * 6] == ring,
          "the ring is one pixel around the mark, corners too");
    auto twice = bakeMark(picture, 8, ring);
    check(twice.width == 10 && twice.height == 6 && twice.pixels[1 * 10 + 1] == red && twice.pixels[4 * 10 + 4] == red
              && twice.pixels[1 * 10 + 5] == blue,
          "a whole multiple keeps every texel sharp");
    auto half = bakeMark(picture, 2, ring);
    check(half.width == 4 && half.height == 3 && half.pixels[1 * 4 + 1] == red && half.pixels[1 * 4 + 2] == blue,
          "a smaller mark averages the texels each pixel covers");
    auto mixed = bakeMark(picture, 3, ring);
    check(mixed.width == 5 && channel(mixed.pixels[1 * 5 + 2], 0) == 100 && channel(mixed.pixels[1 * 5 + 2], 2) == 100
              && mixed.pixels[1 * 5 + 1] == red,
          "a pixel across two texels is their mean by area");
    // A lone texel in a 2x2 block: under half of the pixel, so not drawn.
    Face sparse{4, 2, std::vector<std::uint32_t>(8, 0)};
    sparse.pixels[0] = red, sparse.pixels[2] = sparse.pixels[3] = sparse.pixels[6] = sparse.pixels[7] = blue;
    auto thin = bakeMark(sparse, 2, ring);
    check(thin.width == 4 && thin.pixels[1 * 4 + 1] == ring && thin.pixels[1 * 4 + 2] == blue,
          "a pixel covered less than half is left to the ring");
    check(bakeMark(Face{2, 2, std::vector<std::uint32_t>(4, 0)}, 8, ring).pixels.empty() && bakeMark(picture, 0, ring).pixels.empty(),
          "nothing shown is no mark");
    Face reduced{1, 1, {red}};
    keepSource(reduced, picture.pixels, 6, 4);
    check(sourceOf(reduced).width == 6 && sourceOf(Face{1, 1, {red}}).width == 1, "a mark comes from the finest picture a face has");
    std::vector<std::uint32_t> large(static_cast<size_t>(256) * 128, red);
    Face small{8, 4, std::vector<std::uint32_t>(32, red)};
    keepSource(small, large, 256, 128);
    check(small.fullWidth == 64 && small.fullHeight == 32 && small.full.size() == 64u * 32, "a fine picture is kept at 64 a side at most");
    auto whole = reduceFace(std::vector<std::uint32_t>(32 * 32, red), 32, 32, 2, wholeFaceSide);
    check(whole && whole->width == 16 && whole->fullWidth == 32, "a reduced face keeps the picture it came from");
    auto dot = bakeDot(12, blue, ring);
    check(dot.width == 11 && dot.height == 11 && dot.pixels[5 * 11 + 5] == blue && dot.pixels[5 * 11] == ring && !dot.pixels[0],
          "a dot is a ringed disc three quarters of a face across");
    auto sized = [](int w, int h, int pixels) { return markLongest(Face{w, h, {}}, pixels); };
    check(sized(8, 8, 12) == 12 && sized(8, 6, 16) == 16 && sized(10, 9, 12) == 15 && sized(8, 8, 24) == 24 && sized(8, 8, 6) == 6,
          "an eight-texel face is the mark size and the others keep their size beside it");
    check(sized(5, 5, 12) == 10 && sized(4, 3, 12) == 10 && sized(14, 8, 16) == 21 && sized(16, 16, 12) == 16 && sized(5, 5, 24) == 20,
          "small faces are not lost and large ones do not bury the rest");
    check(sized(15, 6, 16) == 25 && sized(17, 5, 16) == 32 && sized(6, 12, 16) == 21 && sized(10, 2, 16) == 32 && sized(8, 5, 16) == 16,
          "a face far from square is thick enough to read, within twice the mark size");
    auto a = markAtlas(12);
    check(a.cell == 26 && a.pitch == 34 && a.perRow == 29 && a.capacity == 29 * 29 && markAtlas(64).capacity >= 49 && markAtlas(markMaxPixels).capacity >= 25,
          "the marks' atlas holds many at the usual size and enough at the largest");
    std::vector<std::uint32_t> atlas;
    check(writeMark(atlas, a, a.perRow + 1, same) && !writeMark(atlas, a, a.capacity, same) && !writeMark(atlas, a, 0, bakeMark(picture, 30, ring)),
          "a mark is written only where it fits");
    auto at = markCell(a, a.perRow + 1);
    bool apart = at.x == markCellGap + a.pitch && at.y == markCellGap + a.pitch;
    for (int y = -markCellGap; y < a.cell + markCellGap && apart; ++y)
        for (int x = -markCellGap; x < a.cell + markCellGap; ++x) {
            bool inside = x >= 0 && y >= 0 && x < same.width && y < same.height;
            auto c = atlas[static_cast<size_t>(at.y + y) * markAtlasSide + at.x + x];
            if (c != (inside ? same.pixels[static_cast<size_t>(y) * same.width + x] : 0u)) apart = false;
        }
    check(apart, "a mark sits in its cell's corner with clear texels on every side");
    for (int step = 1; step <= markCellGap + 1; ++step)
        for (int shift = 0; shift < step; ++shift) {
            auto q = markQuad(100.5 + shift, 50 + shift, 14, 13, 200, 300, step);
            bool ok = q.x % step == 0 && q.y % step == 0 && q.w % step == 0 && q.h % step == 0 && q.uSpan == q.w && q.vSpan == q.h
                && q.u == 200 - ((101 + shift - 7) - q.x) && q.x <= 101 + shift - 7 && q.x + q.w >= 101 + shift + 7
                && 200 - q.u <= markCellGap && q.u + q.uSpan - 214 <= markCellGap;
            if (!ok) { check(false, "a mark's rectangle is on whole GUI units, one texel a pixel, within the clear gap"); return; }
        }
    auto loose = markQuad(10, 10, 14, 14, 0, 0, 0);
    check(loose.x == 3 && loose.w == 14 && loose.uSpan == 14, "without whole pixels per unit a mark goes as it is");
}
void modelFaces() {
    using namespace lamium::map;
    // An 8x8 image: red at (0..1, 0..1), green at (2..3, 0..1), blue at (4..5, 0..1), white at (6, 0), black (7, 0).
    std::vector<std::uint8_t> image(8 * 8 * 4, 0);
    auto paint = [&](int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        auto* p = &image[static_cast<size_t>((y * 8 + x) * 4)];
        p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
    };
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x) paint(x, y, 255, 0, 0), paint(x + 2, y, 0, 255, 0), paint(x + 4, y, 0, 0, 255);
    paint(6, 0, 255, 255, 255); paint(7, 0, 1, 1, 1);
    auto box = [](FaceSide side, FaceRect rect) {
        ModelBox b{{0, 0, 0}, {2, 2, 2}, false, {}, {}};
        b.faces[side] = rect;
        return b;
    };
    FaceRect const red{0, 0, 2, 2, true}, green{2, 0, 2, 2, true}, blue{4, 0, 2, 2, true};
    auto front = projectFace(image.data(), 8, 8, 1, {box(sideNorth, green)});
    check(front && front->width == 2 && front->height == 2 && channel(front->pixels[0], 1) == 255, "a box's front is seen from the front");
    check(!projectFace(image.data(), 8, 8, 1, {box(sideSouth, green)}), "a face turned away is not drawn");
    auto pitched = box(sideUp, red);
    pitched.faces[sideNorth] = green;
    pitched.turns = {{{1, 1, 1}, {std::numbers::pi / 2, 0, 0}}};
    auto down = projectFace(image.data(), 8, 8, 1, {pitched});
    check(down && channel(down->pixels[0], 0) == 255 && channel(down->pixels[0], 1) == 0,
          "a part pitched down by +90° shows its top from the front (hoglin, goat)");
    check(turned({0, 0, -1}, {{0, 0, 0}, {.8726646, 0, 0}}).y < 0, "a positive pitch lowers what is in front");
    auto side = projectFace(image.data(), 8, 8, 1, {box(sideEast, blue)}, {90});
    check(side && channel(side->pixels[0], 2) == 255, "seen from the side, the east face shows (fish, parrots)");
    {
        // A head with one ear on its +x side, the mob's left: seen from the front it is on the viewer's right.
        ModelBox ear{{2, 0, 0}, {3, 2, 2}, false, {}, {}};
        ear.faces[sideNorth] = FaceRect{4, 0, 1, 2, true};
        auto eared = projectFace(image.data(), 8, 8, 1, {box(sideNorth, green), ear});
        check(eared && eared->width == 3 && channel(eared->pixels[2], 2) == 255 && channel(eared->pixels[0], 1) == 255,
              "a box on the mob's left is on the viewer's right (a zombified piglin's ear)");
        // The front's texture is not mirrored: its left texel stays on the left.
        auto halves = projectFace(image.data(), 8, 8, 1, {box(sideNorth, FaceRect{1, 0, 2, 2, true})});
        check(halves && channel(halves->pixels[0], 0) == 255 && channel(halves->pixels[1], 1) == 255, "a face's texture reads left to right");
    }
    // A white then black row read left to right; mirrored, right to left.
    ModelBox row{{0, 0, 0}, {2, 1, 1}, false, {}, {}};
    row.faces[sideNorth] = {6, 0, 2, 1, true};
    auto plain = projectFace(image.data(), 8, 8, 1, {row});
    row.mirrored = true;
    auto mirrored = projectFace(image.data(), 8, 8, 1, {row});
    check(plain && mirrored && channel(plain->pixels[0], 0) == 255 && channel(mirrored->pixels[0], 0) == 1,
          "a mirrored box reads its face right to left");
    ModelBox tall{{0, 0, 0}, {2, 10, 1}, false, {}, {}};
    tall.faces[sideNorth] = {0, 0, 2, 2, true};
    auto neck = projectFace(image.data(), 8, 8, 1, {tall}, {0, 0, 4});
    auto whole = projectFace(image.data(), 8, 8, 1, {tall});
    check(neck && whole && neck->height == 4 && whole->height == 10, "a long neck is cut to the shot's rows from the top");
    // A wide box seen from its side: the shot keeps the columns at the front, on the right.
    ModelBox longHead{{0, 0, 0}, {1, 2, 6}, false, {}, {}};
    longHead.faces[sideEast] = {0, 0, 6, 2, true};
    auto snout = projectFace(image.data(), 8, 8, 1, {longHead}, {90, 0, 0, 2});
    check(snout && snout->width == 2 && channel(snout->pixels[0], 2) == 255, "a side view keeps its front columns, on the right (camel)");
    // A box on half units between whole ones covers the same pixels on both sides (a frog's body).
    ModelBox base{{-5, 0, 0}, {5, 1, 1}, false, {}, {}}, body{{-3.5, 1, 0}, {3.5, 2, 1}, false, {}, {}};
    base.faces[sideNorth] = body.faces[sideNorth] = {0, 0, 1, 1, true};
    auto even = projectFace(image.data(), 8, 8, 1, {base, body});
    check(even && even->width == 10 && !(even->pixels[0] >> 24) && (even->pixels[1] >> 24) && (even->pixels[8] >> 24) && !(even->pixels[9] >> 24),
          "an edge on a half unit falls the same way on the left and the right");
    // An eye set inside the head is drawn over its front.
    ModelBox head = box(sideNorth, green), eye{{.5, .5, 1}, {1.5, 1.5, 1.5}, false, {}, {}, true};
    eye.faces[sideNorth] = {0, 0, 1, 1, true};
    auto eyed = projectFace(image.data(), 8, 8, 1, {head, eye});
    check(eyed && channel(eyed->pixels[0], 0) == 255 && channel(eyed->pixels[0], 1) == 0, "a part on top shows through the head");
    eye.onTop = false;
    auto hidden = projectFace(image.data(), 8, 8, 1, {head, eye});
    check(hidden && channel(hidden->pixels[0], 1) == 255, "without it the head hides it");
    // Halving takes each texel's mean: a 16-wide face of alternating red and blue is purple, not red.
    std::vector<std::uint32_t> stripes(16 * 2);
    for (int i = 0; i < 32; ++i) stripes[static_cast<size_t>(i)] = i % 2 ? packColor(0, 0, 200) : packColor(200, 0, 0);
    auto halved = reduceFace(stripes, 16, 2, 1);
    check(halved && halved->width == 8 && channel(halved->pixels[0], 0) == 100 && channel(halved->pixels[0], 2) == 100,
          "a face wider than 15 is halved by averaging, so thin features stay");
    std::vector<std::uint32_t> const large(16 * 16, packColor(40, 50, 60));
    auto whole16 = reduceFace(large, 16, 16, 1, wholeFaceSide), half16 = reduceFace(large, 16, 16, 1);
    check(whole16 && whole16->width == 16 && whole16->height == 16 && half16 && half16->width == 8,
          "a face 16 a side stays whole for a kind drawn whole, and is halved for the others");
    std::vector<std::uint32_t> cells;
    writeFace(cells, 0, *whole16);
    check(cells[static_cast<size_t>(faceCellGap + 17) * faceAtlasSide + faceCellGap + 17] == faceOutline
              && !cells[static_cast<size_t>(faceCellGap) * faceAtlasSide + faceCellGap + faceCellSide]
              && !cells[static_cast<size_t>(faceCellGap + faceCellSide) * faceAtlasSide + faceCellGap]
              && !cells[static_cast<size_t>(faceCellGap - 1) * faceAtlasSide + faceCellGap]
              && faceCellGap + faceAtlasCells * faceCellPitch <= faceAtlasSide,
          "a whole face and its outline stay inside their atlas cell");
    // A head on half units upward with a snout three wide on its six (a wolf's). White head, black snout.
    std::vector<std::uint8_t> fur(16 * 8 * 4, 255);
    for (int y = 0; y < 8; ++y)
        for (int x = 8; x < 16; ++x) fur[static_cast<size_t>((y * 16 + x) * 4)] = fur[static_cast<size_t>((y * 16 + x) * 4 + 1)] = fur[static_cast<size_t>((y * 16 + x) * 4 + 2)] = 0;
    ModelBox skull{{-3, 7.5, 0}, {3, 13.5, 4}, false, {}, {}}, muzzle{{-1.5, 7.5, -3}, {1.5, 10.5, 0}, false, {}, {}};
    skull.faces[sideNorth] = {0, 0, 6, 6, true};
    muzzle.faces[sideNorth] = {8, 0, 3, 3, true};
    auto black = [](Face const& f, int row) {
        int n = 0;
        for (int x = 0; x < f.width; ++x) n += f.pixels[static_cast<size_t>(row * f.width + x)] == packColor(0, 0, 0);
        return n;
    };
    auto spread = projectFace(fur.data(), 16, 8, 1, {skull, muzzle});
    auto aligned = projectFace(fur.data(), 16, 8, 1, {skull, muzzle}, {0, 0, 0, 0, true});
    auto oneSided = projectFace(fur.data(), 16, 8, 1, {skull, muzzle}, {0, 0, 0, 0, true, true});
    check(spread && spread->width == 6 && spread->height == 7, "on the whole-unit grid a head on half units takes a row more");
    check(aligned && aligned->width == 6 && aligned->height == 6 && black(*aligned, 2) == 0 && black(*aligned, 3) == 4 && black(*aligned, 5) == 4,
          "aligned to its largest face it keeps its six rows; a snout three wide still covers four columns");
    check(oneSided && oneSided->height == 6 && black(*oneSided, 3) == 3 && black(*oneSided, 5) == 3,
          "one-sided, a pixel centred on an edge is taken once: the snout is three wide (a wolf's one-texel nose)");
    check(oneSided && oneSided->width == 6 && oneSided->pixels[3 * 6 + 4] == packColor(0, 0, 0) && oneSided->pixels[3 * 6 + 1] != packColor(0, 0, 0),
          "one-sided, the snout's spare column is on the right, the way horses face (2026-11-27)");
    auto fine = projectFace(fur.data(), 16, 8, 1, {skull, muzzle}, {0, 0, 0, 0, false, false, maxFaceSide, false, false, 2});
    check(fine && fine->width == 12 && fine->height == 12 && black(*fine, 5) == 0 && black(*fine, 6) == 6 && black(*fine, 11) == 6
              && fine->pixels[6 * 12 + 3] == packColor(0, 0, 0) && fine->pixels[6 * 12 + 8] == packColor(0, 0, 0)
              && fine->pixels[6 * 12 + 2] != packColor(0, 0, 0) && fine->pixels[6 * 12 + 9] != packColor(0, 0, 0),
          "at two pixels a texel the snout is in the middle of the head, and the picture is not reduced");
    check(faceRecipe("minecraft:wolf").fine == 2 && faceRecipe("minecraft:cat").fine == 1, "a wolf's mark is baked from the finer picture");
    // A sheep's head under its tinted wool: the wool grown around the face, opaque texels tinted, a nearly
    // clear one (an eye) not.
    std::vector<std::uint8_t> fleece(16 * 8 * 4, 255);
    fleece[3] = 3; // the head's top-left texel is an eye
    ModelBox sheepHead{{-3, 16, -14}, {3, 22, -6}}, wool{{-3.6, 15.4, -12.6}, {3.6, 22.6, -5.4}};
    sheepHead.faces[sideNorth] = {0, 0, 6, 6, true};
    wool.faces[sideNorth] = {8, 0, 6, 6, true};
    std::uint32_t const woolRed = packColor(176, 46, 38);
    sheepHead.tint = wool.tint = woolRed;
    auto sheep = projectFace(fleece.data(), 16, 8, 1, {sheepHead, wool});
    check(sheep && sheep->width == 8 && sheep->height == 8 && sheep->pixels[0] == woolRed && channel(sheep->pixels[1 * 8 + 1], 1) > 250 && channel(sheep->pixels[1 * 8 + 1], 2) > 250
              && sheep->pixels[1 * 8 + 2] == woolRed,
          "a sheep's wool shows one texel around its face in its color, the fleece tinted, its eye not");
    check(woolTint(0) == packColor(249, 255, 254) && woolTint(14) == woolRed && woolTint(16) == 0 && woolTint(-1) == 0
              && faceRecipe("minecraft:sheep").grow > .5 && faceRecipe("minecraft:sheep").grownFrom == 1
              && faceRecipe("minecraft:sheep", true).grow == 0 && faceRecipe("minecraft:sheep", true).cubes == 1,
          "a sheep's wool tint by its color index; a sheared sheep without its wool box");
    auto wolf = faceRecipe("minecraft:wolf"), warden = faceRecipe("minecraft:warden"), nautilus = faceRecipe("minecraft:zombie_nautilus");
    check(wolf.aligned && wolf.oneSided && faceRecipe("minecraft:cat").aligned && !faceRecipe("minecraft:cat").oneSided
              && faceRecipe("minecraft:polar_bear").aligned && !faceRecipe("minecraft:pig").aligned && !faceRecipe("minecraft:fox").aligned,
          "only the kinds looked at take the aligned grid (L-411)");
    check(warden.side == wholeFaceSide && !drawnPart(warden, "left_tendril") && faceRecipe("minecraft:elder_guardian").side == wholeFaceSide
              && faceRecipe("minecraft:guardian").side == maxFaceSide && faceRecipe("minecraft:guardian", false, true).side == wholeFaceSide,
          "a warden without its tendrils and an elder guardian, by either renderer, are drawn whole; a guardian halved");
    check(faceRecipe("minecraft:camel").rows == 8 && faceRecipe("minecraft:camel_husk").columns == 10 && faceRecipe("minecraft:goat").yaw == 0 && faceRecipe("minecraft:goat").pitch == 20
              && faceRecipe("minecraft:armadillo").yaw == 0 && faceRecipe("minecraft:salmon").picked && faceRecipe("minecraft:squid").picked
              && faceRecipe("minecraft:glow_squid").picked && !faceRecipe("minecraft:bee").picked
              && nautilus.parts == std::vector<std::string_view>{"nautilus"} && nautilus.yaw == 90 && nautilus.children
              && faceRecipe("minecraft:creaking").cubes == 2 && faceRecipe("minecraft:pig").cubes == 0,
          "a camel's head without its neck, a goat tipped 20° and an armadillo from the front, salmon and squids picked, a nautilus whole from its side, a creaking's trunk without its branches");
    std::vector<std::uint32_t> pair(4 * 2, packColor(250, 250, 250));
    pair[1] = pair[5] = packColor(0, 0, 0);
    auto meanOf = reduceFace(pair, 4, 2, 1, 2), pickOf = reduceFace(pair, 4, 2, 1, 2, true);
    check(meanOf && pickOf && pickOf->width == 2 && pickOf->pixels[0] == packColor(0, 0, 0) && channel(meanOf->pixels[0], 0) == 125,
          "halving by picking keeps a dark texel dark where the mean greys it");
    // Three columns halved: the last is dropped; centred, a clear column pairs with the first and all three stay.
    ModelBox bar{{0, 0, 0}, {3, 2, 1}, false, {}, {}};
    bar.faces[sideNorth] = {0, 0, 3, 2, true};
    FaceShot plainHalf, centred;
    plainHalf.side = centred.side = 2, plainHalf.picked = centred.picked = centred.centered = true;
    auto dropped = projectFace(fur.data(), 16, 8, 1, {bar}, plainHalf), even3 = projectFace(fur.data(), 16, 8, 1, {bar}, centred);
    check(dropped && dropped->width == 1 && even3 && even3->width == 2 && (even3->pixels[0] >> 24) && (even3->pixels[1] >> 24),
          "an odd width halved about its middle keeps both of its sides");
    auto ghast = faceRecipe("minecraft:ghast"), phantom = faceRecipe("minecraft:phantom"), sulfur = faceRecipe("minecraft:sulfur_cube");
    check(ghast.scale == 16.0 / 72 && ghast.side == wholeFaceSide && !ghast.children && faceRecipe("minecraft:happy_ghast").cubes == 1
              && faceRecipe("minecraft:happy_ghast").scale == .25,
          "a ghast's stretched box is seen at its texture's size");
    check(phantom.parts == std::vector<std::string_view>{"body"} && !drawnPart(phantom, "wingtip0") && !drawnPart(phantom, "tail")
              && drawnPart(phantom, "wing0") && phantom.side == widestFaceSide && faceCellSide == widestFaceSide + 2
              && faceAtlasCapacity >= 512,
          "a phantom shows the roots of its wings, and the atlas has cells for it");
    check(baseTexture("minecraft:bogged") == "textures/entity/skeleton/bogged_clothes" && !drawnPart(faceRecipe("minecraft:bogged"), "mushrooms")
              && baseTexture("minecraft:sulfur_cube") == "textures/entity/sulfur_cube/sulfur_cube_outer" && sulfur.cubes == 1 && !sulfur.picked,
          "a bogged and a sulfur cube take their faces from the layer drawn over their skin");
    check(faceRecipe("minecraft:dolphin").yaw == 60 && faceRecipe("minecraft:sniffer").yaw == 30 && faceRecipe("minecraft:sniffer").picked
              && faceRecipe("minecraft:panda").centered && faceRecipe("minecraft:guardian").picked && !faceRecipe("minecraft:strider").picked,
          "the second round's picks; striders stay as they were (squids are picked since 2026-11-27)");
    check(faceRecipe("minecraft:squid").parts == std::vector<std::string_view>{"body"} && !faceRecipe("minecraft:squid").children,
          "a squid's face is its body alone");
    check(faceRecipe("minecraft:parrot").yaw == 90 && faceRecipe("minecraft:cod").yaw == 90 && faceRecipe("minecraft:turtle").yaw == 90
              && faceRecipe("minecraft:horse").yaw == 30
              && faceRecipe("minecraft:pig").yaw == 0 && faceRecipe("minecraft:llama").rows == 10,
          "kinds with eyes on their sides are seen from the side, long necks cut");
    check(faceRecipe("minecraft:armor_stand").parts.empty() && !faceRecipe("minecraft:snow_golem").image.empty()
              && !drawnPart(faceRecipe("minecraft:guardian"), "spikepart3") && drawnOnTop(faceRecipe("minecraft:guardian"), "eye"),
          "an armor stand stays a dot, a snow golem shows its pumpkin, a guardian its eye without spikes");
    check(variantTexture("minecraft:horse", 3) == "textures/entity/horse2/horse_brown" && variantTexture("minecraft:horse", 7).empty()
              && variantTexture("minecraft:horse", -1).empty() && variantTexture("minecraft:pig", 0).empty(),
          "a horse's coat follows its variant; out of range or a kind without, the default skin");
    check(variantTexture("minecraft:rabbit", 2) == "textures/entity/rabbit/rabbit_black"
              && variantTexture("minecraft:mooshroom", 1) == "textures/entity/cow/brown_mooshroom_v2",
          "a rabbit and a mooshroom take the skins of the models in use (the render controllers of 1.26.10)");
    check(lookTexture("minecraft:guardian", -1, true) == "textures/entity/guardian_elder" && lookTexture("minecraft:guardian", -1, false).empty()
              && lookTexture("minecraft:shulker", 16, false) == "textures/entity/shulker/shulker_undyed",
          "an elder guardian takes the elder skin, a shulker its color");
    check(faceRecipe("minecraft:snow_golem", true).image.empty() && faceRecipe("minecraft:snow_golem", true).parts == std::vector<std::string_view>{"head"},
          "a sheared snow golem shows the head under its pumpkin");
    auto horse = faceRecipe("minecraft:horse"), pig = faceRecipe("minecraft:pig");
    check(!drawnPart(horse, "muleearl") && drawnPart(horse, "earl") && !drawnPart(faceRecipe("minecraft:donkey"), "earl"),
          "a horse leaves out the mule's ears, a donkey the horse's");
    check(!drawnPart(pig, "bridle") && !drawnPart(pig, "bitl") && !drawnPart(pig, "reinsl") && drawnPart(pig, "head") && drawnPart(pig, "rabbit"),
          "tack is left out");
    check(baseTexture("minecraft:skeleton_horse") == "textures/entity/horse2/horse_skeleton"
              && baseTexture("minecraft:fox") == "textures/entity/fox/fox",
          "kinds whose default skin is an overlay or a baby's use their own texture");
}
void playerHeads() {
    auto skin = [](int width, int height) { return std::vector<std::uint8_t>(static_cast<size_t>(width) * height * 4, 0); };
    auto paint = [](std::vector<std::uint8_t>& image, int width, int x, int y, std::uint8_t r, std::uint8_t a) {
        auto* p = &image[static_cast<size_t>((y * width + x) * 4)];
        p[0] = r; p[3] = a;
    };
    auto classic = skin(64, 64);
    for (int y = 8; y < 16; ++y) for (int x = 8; x < 16; ++x) paint(classic, 64, x, y, 10, 255);
    paint(classic, 64, 9, 8, 20, 0);    // A clear texel in the base layer is still drawn.
    paint(classic, 64, 42, 10, 99, 255); // The outer layer, 2 right and 2 down.
    paint(classic, 64, 43, 10, 77, 60);  // Partial alpha in the outer layer covers too.
    auto head = playerHead(classic.data(), 64, 64);
    check(head && head->width == 8 && head->height == 8, "a classic skin gives an 8x8 head");
    check(channel(head->pixels[0], 0) == 10 && channel(head->pixels[1], 0) == 20 && channel(head->pixels[1], 3) == 255,
          "the base layer is drawn whole");
    check(channel(head->pixels[2 * 8 + 2], 0) == 99 && channel(head->pixels[2 * 8 + 3], 0) == 77,
          "the outer layer covers the base where it has any alpha");
    auto legacy = skin(64, 32);
    paint(legacy, 64, 8, 8, 5, 255);
    check(playerHead(legacy.data(), 64, 32).has_value(), "a legacy 64x32 skin has a head");
    auto fine = skin(256, 256);
    paint(fine, 256, 32, 32, 50, 255);
    auto hd = playerHead(fine.data(), 256, 256);
    check(hd && hd->width == 8 && channel(hd->pixels[0], 0) == 50, "a 256-pixel skin shrinks its 32-texel head to the classic 8");
    check(!playerHead(skin(64, 64).data(), 64, 64), "a clear head is no head");
    check(!playerHead(classic.data(), 48, 64) && !playerHead(classic.data(), 64, 48) && !playerHead(nullptr, 64, 64),
          "other layouts have no head");
}
void skinGeometry() {
    // The current format, box UV: the head's front sits at uv + depth.
    auto head = skinHead(R"({"format_version":"1.12.0","minecraft:geometry":[{"description":{"identifier":"geometry.other",
        "texture_width":64,"texture_height":64},"bones":[{"name":"body","cubes":[{"origin":[0,0,0],"size":[1,1,1],"uv":[0,0]}]}]},
        {"description":{"identifier":"geometry.persona_x","texture_width":256,"texture_height":256},"bones":[
        {"name":"root"},{"name":"head","parent":"root","cubes":[{"origin":[-4,24,-4],"size":[8,8,8],"uv":[100,40]}]},
        {"name":"hat","parent":"head","cubes":[{"origin":[-4,24,-4],"size":[8,8,8],"uv":[140,40],"inflate":0.5}]},
        {"name":"helmet","parent":"head","cubes":[{"origin":[-4,24,-4],"size":[8,8,8],"uv":[0,0]}]}]}]})",
                         {"geometry.persona_x", ""});
    check(head && head->boxes.size() == 2 && head->textureWidth == 256, "the named geometry's head and hat, armor left out");
    check(head->boxes[0].u == 108 && head->boxes[0].v == 48 && head->boxes[0].w == 8 && head->boxes[1].u == 148,
          "box UV puts the front at uv plus the depth");
    check(head->boxes[1].z < head->boxes[0].z, "the outer layer is nearer than the face");
    // The legacy format, per-face UV, a geometry key with its parent.
    auto legacy = skinHead(R"({"geometry.custom:geometry.humanoid":{"texturewidth":128,"bones":[{"name":"Head",
        "cubes":[{"origin":[-4,24,-4],"size":[8,8,8],"uv":{"north":{"uv":[16,16],"uv_size":[16,16]}}}]}]}})",
                           {"geometry.custom", ""});
    check(legacy && legacy->boxes.size() == 1 && legacy->boxes[0].u == 16 && legacy->boxes[0].w == 16
              && legacy->textureWidth == 128,
          "legacy geometry and per-face UV are read");
    check(skinHead(R"("{\"geometry.a\":{\"bones\":[{\"name\":\"head\",\"cubes\":[{\"origin\":[0,0,0],\"size\":[8,8,8],\"uv\":[0,0]}]}]}}")", {})
              .has_value(),
          "geometry kept as text in a string is read");
    check(!skinHead("null", {}) && !skinHead("{", {}) && !skinHead(R"({"minecraft:geometry":[{"bones":[{"name":"body"}]}]})", {}),
          "no geometry or no head, no head boxes");
    auto patch = patchGeometry(R"({"geometry":{"animated_face":"geometry.face_x","default":"geometry.persona_x"}})");
    check(patch.geometry == "geometry.persona_x" && patch.animatedFace == "geometry.face_x" && patchGeometry("").geometry.empty(),
          "the resource patch names the geometry and the animated face");
    // A character-creator skin: no head in the default geometry; in the
    // animated face geometry a mesh head and a half-unit larger hat, only
    // their fronts (normal 0,0,-1) taken, v counted from the bottom.
    auto mesh = [](double r, double v0, double v1) {
        return std::format(R"({{"normalized_uvs":true,"normals":[[0,1,0],[0,0,-1]],
            "positions":[[-{0},24,-{0}],[{0},24,-{0}],[{0},{1},-{0}],[-{0},{1},-{0}]],
            "uvs":[[0.25,{2}],[0.5,{2}],[0.5,{3}],[0.25,{3}]],
            "polys":[[[0,0,0],[1,0,1],[2,0,2]],[[0,1,0],[1,1,1],[2,1,2],[3,1,3]]]}})", r, 24 + 2 * r, v0, v1);
    };
    auto persona = skinHead(std::format(R"({{"minecraft:geometry":[
        {{"description":{{"identifier":"geometry.persona_x","texture_width":256,"texture_height":256}},
          "bones":[{{"name":"head","parent":"body"}},{{"name":"body","poly_mesh":{0}}}]}},
        {{"description":{{"identifier":"geometry.face_x","texture_width":32,"texture_height":64}},
          "bones":[{{"name":"head","poly_mesh":{0}}},{{"name":"hat","parent":"head","poly_mesh":{1}}}]}}]}})",
        mesh(4, .75, .875), mesh(4.5, .5, .625)), patch);
    check(persona && persona->animatedFace && persona->boxes.size() == 2 && persona->textureWidth == 32,
          "a character-creator head comes from the animated face geometry");
    auto const& face0 = persona->boxes[0];
    check(face0.u == 8 && face0.v == 8 && face0.w == 8 && face0.h == 8 && face0.x0 == -4 && face0.y1 == 32,
          "the mesh front's UVs, v from the bottom, in texture units");
    check(persona->boxes[1].v == 24 && persona->boxes[1].x0 == -4 && persona->boxes[1].y1 == 32
              && persona->boxes[1].z < face0.z,
          "the larger hat is laid over the face at its size, nearer");
    // Together with the face composer: a persona-like layout.
    std::vector<std::uint8_t> image(256 * 256 * 4, 0);
    for (int y = 48; y < 56; ++y) for (int x = 108; x < 116; ++x) image[static_cast<size_t>((y * 256 + x) * 4) + 3] = 255;
    image[static_cast<size_t>((48 * 256 + 148) * 4)] = 200;
    image[static_cast<size_t>((48 * 256 + 148) * 4) + 3] = 255;
    auto face = composeFace(image.data(), 256, 256, 256 / head->textureWidth, head->boxes);
    check(face && face->width == 8 && face->height == 8 && channel(face->pixels[0], 0) == 200 && (face->pixels[63] >> 24),
          "the face comes from the geometry's place, the outer layer over it");
}
void sideList();
void layout() {
    using namespace world_layout;
    std::vector<Hit> hits{hit({0, 0, 20, 20}, Target::Panel), hit({5, 5, 4, 4}, Target::Row, 3, waypointKey(7))};
    auto const* at = hitAt(hits, 6, 6);
    check(at && at->target == Target::Row && at->item == 3 && at->mark == waypointKey(7),
          "a later hit takes the cursor over a wider earlier one");
    check(hitAt(hits, 4, 6)->target == Target::Panel && !hitAt(hits, 20, 6) && !hitAt(hits, 6, 20),
          "hit rectangles include their left and top edges, not their right and bottom ones");

    Rect popup = popupPanel({20, 2, 30, 11}, 200, 100, 0, 13, 12, 50, 20, false);
    check(popup.x == 20 && popup.y == 14 && popup.w == 50 && popup.h == 20, "a popup opens under its button below the top bar");
    check(popupPanel({190, 2, 30, 11}, 200, 100, 0, 13, 12, 50, 20, false).x == 147,
          "a popup keeps its right edge before the screen edge");
    check(popupPanel({20, 2, 30, 11}, 200, 100, 40, 13, 12, 50, 20, false).x == 20
              && popupPanel({190, 2, 30, 11}, 200, 100, 40, 13, 12, 50, 20, false).x == 107,
          "the side panel shortens the room a popup may use");
    check(popupPanel({20, 60, 30, 11}, 200, 100, 0, 13, 12, 50, 20, true).y == 68,
          "the terrain panel keeps its bottom out of the bottom bar");
    Rect row = panelRow({10, 20, 100, 50}, 14, 14, 2, 2, 1);
    check(row.x == 12 && row.y == 62 && row.w == 96 && row.h == 13, "a popup row is counted from the panel's top");

    check(sidePanel(400, 14, 90).x == 276 && sidePanel(500, 14, 90).w == 150 && sidePanel(700, 14, 90).w == 160,
          "the side panel is thirty percent of the screen within its bounds");
    Rect sw = switchHit(50, 20, 11, 18);
    check(sw.x == 49 && sw.y == 20 && sw.w == 20 && sw.h == 11, "a row switch reaches one unit beyond its drawing");
    Rect recording = recordingHit(100, 80, 30, 14);
    check(recording.x == 98 && recording.y == 81 && recording.w == 34 && recording.h == 13,
          "the recording switch's hit reaches around its text and switch");
    auto link = settingsLink(200, 80, 30, 13);
    Rect before = recordingHit(link.ruleX - 5 - 40, 80, 40, 13);
    check(link.textX + 30 == 200 && link.ruleX < link.textX && before.x + before.w <= link.hit.x && link.hit.y == 81 && link.hit.h == 12,
          "the settings link ends where it was given room and its press is clear of the recording switch's (L-487)");
    auto stepper = stepperHits(60, 30, 76, 14, 13);
    check(stepper.down.x == 60 && stepper.up.x == 122 && stepper.field.x == 74 && stepper.field.w == 48,
          "a stepper's end cells leave the value field between them");

    auto cave = cavePanel({10, 20, 212, 96}, true, false, false, true, 18, 9, 14, 76, 13);
    check(cave.titleY == 24 && cave.caveRowY == 34 && cave.broadRowY == 52 && cave.dividerY == 70 && cave.heightRowY == 74 && cave.matchY == 92,
          "the terrain panel's rows keep their fixed spacing");
    check(cave.caveToggle && cave.caveToggle->x == 69 && cave.caveToggle->y == 38
              && cave.broadToggle && cave.broadToggle->y == 56 && cave.height.down.x == 69 && cave.height.up.x == 131
              && cave.matchHeight && cave.matchHeight->w == 202,
          "the terrain panel's switch, stepper and match button land in their rows");
    auto fixed = cavePanel({10, 20, 212, 96}, true, true, true, false, 18, 9, 14, 76, 13);
    check(!fixed.caveToggle && fixed.height.field.w == 0 && !fixed.matchHeight,
          "the Nether has no cave switch, an edited field takes no hit, and an unavailable match takes none");

    Rect below = areaPlate(20, 30, 20, 80, 20, 200, 100, 0, 14, 12);
    Rect inside = areaPlate(20, 30, 40, 80, 20, 200, 100, 0, 14, 12);
    Rect clamped = areaPlate(150, 30, 20, 80, 20, 200, 100, 0, 14, 12);
    check(below.x == 20 && below.y == 53 && inside.x == 22 && inside.y == 48 && clamped.x == 118,
          "an area plate sits below its area, inside it when needed, and on screen");
    auto menu = contextMenu(20.4f, 30.6f, 60, 30, 200, 100, 12, 1, {false, true, false});
    check(menu.frame.x == 20 && menu.frame.y == 31 && menu.frame.w == 60 && menu.frame.h == 30,
          "a menu snaps to whole pixels after fitting the screen");
    check(menu.rows.size() == 3 && menu.rows[0].y == 41 && menu.rows[1].y == 53 && menu.rows[2].y == 64,
          "a menu row leaves room for its separating line");
    Rect kindRow = menuRow({100, 20, 40, 38}, 12, 2);
    check(kindRow.x == 100 && kindRow.y == 45 && kindRow.w == 40 && kindRow.h == 12, "a layer menu row is counted inside its frame");
    sideList();

    check(topBarShape(230, 20, 60, 0, 30, 40, 50, 30) == 2 && topBarShape(210, 20, 60, 0, 30, 40, 50, 30) == 1
              && topBarShape(200, 20, 60, 0, 30, 40, 50, 30) == 0 && topBarShape(160, 20, 60, 0, 30, 40, 50, 30) == -1,
          "the top bar chooses named switches, symbols, a second row, or no fit by width");
    auto namedForm = topBarForm(230, 20, 60, 30, 40, 50, 30);
    auto iconForm = topBarForm(210, 20, 60, 30, 40, 50, 30);
    auto secondRow = topBarForm(200, 20, 60, 30, 40, 50, 30);
    check(!namedForm.compact && namedForm.oneRow && namedForm.switchesW == 50
              && iconForm.compact && iconForm.oneRow && iconForm.switchesW == 30
              && !secondRow.compact && !secondRow.oneRow && secondRow.switchesW == 50,
          "the switches' form follows the widest shape that fits");
    TopBarInput input;
    input.screenW = 400;
    input.brandW = 20;
    input.tabWidths = {20, 25, 30};
    input.more = true;
    input.moreWidth = 15;
    input.moreGap = 2;
    input.terrain = true;
    input.terrainWidth = 40;
    input.closeW = 13;
    input.centerW = 30;
    input.waypointsW = 35;
    input.switchWidths = {20, 25, 20};
    input.infoW = 30;
    input.switchesW = 96;
    input.compact = false;
    input.oneRow = true;
    input.buttonH = 11;
    input.rowH = 14;
    auto bar = topBar(input);
    check(bar.top == 14 && bar.tabs.size() == 3 && bar.tabs[0].x == 24 && bar.tabs[2].x == 69
              && bar.more && bar.more->x == 101 && bar.terrain && bar.terrain->x == 124,
          "the top bar's left controls follow their measured widths");
    check(bar.close.x == 383 && bar.waypoints.x == 345 && bar.center.x == 312
              && bar.switches[0].x == 208 && bar.switches[1].x == 227 && bar.switches[2].x == 251 && bar.info.x == 274,
          "the top bar's right controls and switches keep their fixed spacing");
    input.oneRow = false;
    auto twoRows = topBar(input);
    check(twoRows.top == 28 && twoRows.switches[0].x == 4 && twoRows.switches[0].y == 16,
          "a narrow top bar puts its switches on a second row");
}
// L-489: the side panel's list of all three kinds, its fixed height and its pinned heading.
void sideList() {
    using namespace world_layout;
    Rect frame{100, 20, 60, kindMenuHeight(12)};
    check(kindMenuRow(frame, 12, 0).y == 21 && kindMenuRow(frame, 12, 1).y == 33 && kindMenuRow(frame, 12, 3).y == 57
              && kindMenuRow(frame, 12, 3).y + 12 <= frame.y + frame.h && kindMenuOrder[0] == allKinds && kindMenuOrder[1] == 0,
          "the layer menu has All on top as a fourth mode, then the three layers inside its frame");

    using L = ListLine;
    auto all = listLines({2, 0, 1}, allKinds, {false, false, false});
    check((all == std::vector<L>{{true, 0, -1}, {false, 0, 0}, {false, 0, 1}, {true, 2, -1}, {false, 2, 0}}),
          "All: each kind with rows under its heading, in kind order; a kind with none has no heading");
    check((listLines({2, 0, 1}, allKinds, {true, false, false}) == std::vector<L>{{true, 0, -1}, {true, 2, -1}, {false, 2, 0}}),
          "a folded kind keeps its heading alone");
    check((listLines({2, 3, 1}, 1, {true, true, true}) == std::vector<L>{{false, 1, 0}, {false, 1, 1}, {false, 1, 2}}),
          "one kind lists its rows without a heading, folded or not");
    check(listLines({0, 0, 0}, allKinds, {}).empty(), "All with nothing has no lines");
    int const shared = sideGroup(2, true), mine = sideGroup(2, false);
    std::array<int, listGroups> sides{1, 0, 3};
    sides[static_cast<size_t>(shared)] = 1;
    sides[static_cast<size_t>(mine)] = 2;
    check((listLines(sides, allKinds, {}, true) == std::vector<L>{{true, 0, -1}, {false, 0, 0}, {true, 2, -1}, {false, 2, 0}, {false, 2, 1}, {false, 2, 2}}),
          "All has one heading for a kind, shared or one's own");
    check((listLines(sides, 2, {}, true) == std::vector<L>{{true, shared, -1}, {false, shared, 0}, {true, mine, -1}, {false, mine, 0}, {false, mine, 1}}),
          "a shared kind alone has its two sides under headings");
    std::array<bool, listGroups> folded{true, true, true};
    folded[static_cast<size_t>(shared)] = true;
    check((listLines(sides, 2, folded, true) == std::vector<L>{{true, shared, -1}, {true, mine, -1}, {false, mine, 0}, {false, mine, 1}}),
          "with folds of their own");
    check((listLines({}, 0, {}, true) == std::vector<L>{{true, sideGroup(0, true), -1}, {true, sideGroup(0, false), -1}}), "and they stand without rows");
    bool apart = true;
    for (int kind = 0; kind < 3; ++kind)
        apart = apart && groupKind(kind) == kind && !isSide(kind) && groupKind(sideGroup(kind, true)) == kind && groupKind(sideGroup(kind, false)) == kind
            && sharedSide(sideGroup(kind, true)) && !sharedSide(sideGroup(kind, false)) && !sharedSide(kind) && sideGroup(kind, false) < listGroups;
    check(apart, "each side knows its kind");

    // A shared round shape's glow: whole bands, nothing twice.
    for (auto [w, h] : {std::pair{7, 7}, {8, 6}, {30, 17}, {3, 40}}) {
        std::map<std::pair<int, int>, int> hit;
        for (int ring = 1; ring <= 4; ++ring)
            for (auto const& rect : ellipseBand(0, 0, w, h, ring))
                for (int x = rect.x; x < rect.x + rect.w; ++x) ++hit[{x, rect.y}];
        bool once = true, closed = true;
        for (auto const& [at, count] : hit) once = once && count == 1;
        // Every row is covered without a gap from the outermost band to the ellipse.
        auto const outer = ellipseInsets(w + 8, h + 8), inner = ellipseInsets(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = outer[static_cast<size_t>(y + 4)] - 4; x < inner[static_cast<size_t>(y)]; ++x)
                closed = closed && hit.contains({x, y}) && hit.contains({w - 1 - x, y});
        check(once && closed, "bands around an ellipse lie side by side");
    }

    // 11-unit lines and a 3-unit gap before every heading but the top one.
    auto top = listWindow(all, 0, 44, 11, 3);
    check(top.pinned < 0 && (top.lines == std::vector<int>{0, 1, 2}) && top.tops[2] == 22,
          "a heading at the top has no gap; the next one with its gap does not fit in four lines");
    check(listWindow(all, 0, 55, 11, 3).lines.size() == 4 && listWindow(all, 0, 55, 11, 3).tops[3] == 36,
          "the second heading starts three units lower than a row would");
    auto scrolled = listWindow(all, 2, 44, 11, 3);
    check(scrolled.pinned == 0 && scrolled.first == 2 && scrolled.tops.front() == 11 && (scrolled.lines == std::vector<int>{2, 3}),
          "scrolled into the waypoints, their heading stays pinned and the rows start under it");
    check(wheelStep(top) == 3 && wheelStep(scrolled) == 2 && wheelStep(listWindow({}, 0, 44, 11, 3)) == 1,
          "a wheel notch scrolls three lines, or the two rows drawn under a pinned heading");
    auto end = listWindow(all, 99, 44, 11, 3);
    check(end.first == end.lastFirst && end.lastFirst == 3 && end.pinned < 0 && (end.lines == std::vector<int>{3, 4}),
          "scrolled to the end, the list stops where its last lines fill the room");
    auto rows = listLines({20, 0, 0}, 0, {});
    auto plain = listWindow(rows, 30, 55, 11, 3);
    check(plain.pinned < 0 && plain.lastFirst == 15 && plain.first == 15 && plain.lines.size() == 5,
          "one kind's rows scroll as before, with no heading to pin");

    // L-491: the first selected line scrolls into view, and only when it is not drawn.
    check(revealLine(all, 2, 0, 44, 11, 3) == 0, "a line already drawn leaves the list where it is");
    check(revealLine(all, 4, 0, 44, 11, 3) == 3, "a line below is drawn at the bottom");
    check(revealLine(all, 1, 3, 44, 11, 3) == 0, "a line above comes to the top with its heading");
    check(revealLine(rows, 12, 0, 55, 11, 3) == 8 && revealLine(rows, 3, 10, 55, 11, 3) == 3,
          "one kind's rows: the smallest scroll down, or the row at the top going up");
    check(revealLine(rows, 99, 4, 55, 11, 3) == 4, "no line to show leaves the list where it is");

    // The list's height does not depend on what is selected.
    float const room = listRoom(30, 330, waypointDetailsHeight(false), 11);
    check(room == 143 && std::fmod(room, 11.f) == 0 && 30 + room + 6 + waypointDetailsHeight(false) <= 330,
          "the list leaves the tallest details their room below it, in whole rows");
    check(listRoom(30, 330, waypointDetailsHeight(true), 11) == 132, "Open and Delete on two rows take one row from the list");
    check(listRoom(30, 120, waypointDetailsHeight(false), 11) == 33, "a short panel keeps three rows");

    // The narrowest panel (124): a heading's count stays whole and inside.
    Rect const narrow = sidePanel(300, 14, 200);
    float const inner = narrow.w - 8, x = narrow.x + 4;
    auto fits = heading(x, inner, 46, 11);
    check(narrow.w == 124 && fits.titleW == 46 && fits.countX == x + 10 + 46 + 4 && fits.countX + 11 <= x + inner
              && fits.chevronX == x + 1,
          "at 124 a heading's chevron, name and count fit inside");
    auto cut = heading(x, inner, 140, 16);
    check(cut.titleW < 140 && cut.countX + 16 <= x + inner + .01f && cut.titleX == x + 10,
          "a long name gives way so the count stays whole");
}
}
void worldMapTests() {
    layout();
    radarFaces();
    radarMarks();
    modelFaces();
    playerHeads();
    skinGeometry();
    seedLinks();
    worldMapMenus();
    regions();
    mapMarks();
    images();
    view();
    {
        // L-296: a round shape's outline in whole GUI units.
        auto rects = ellipseOutline(10, 20, 50, 40);
        int top = 99, bottom = 0, left = 99, right = 0;
        bool inside = true;
        for (auto const& r : rects) {
            inside = inside && r.x >= 10 && r.y >= 20 && r.x + r.w <= 50 && r.y + r.h <= 40 && r.w > 0 && r.h > 0;
            top = std::min(top, r.y), bottom = std::max(bottom, r.y + r.h), left = std::min(left, r.x), right = std::max(right, r.x + r.w);
        }
        check(inside && top == 20 && bottom == 40 && left == 10 && right == 50, "the outline fills its box edge to edge and stays inside");
        check(rects.size() <= 2 * 96 && ellipseOutline(0, 0, 4000, 4000).size() <= 2 * 96, "a big ellipse stays within its rectangle budget");
        check(ellipseOutline(5, 5, 6, 6).size() == 1, "a tiny one is one rectangle");
        // A 7-unit icon is the classic pixel circle, the same both ways round.
        std::array<std::string, 7> grid;
        grid.fill(std::string(7, '.'));
        for (auto const& r : ellipseOutline(0, 0, 7, 7))
            for (int y = r.y; y < r.y + r.h; ++y)
                for (int x = r.x; x < r.x + r.w; ++x) grid[static_cast<size_t>(y)][static_cast<size_t>(x)] = '#';
        check((grid == std::array<std::string, 7>{"..###..", ".#...#.", "#.....#", "#.....#", "#.....#", ".#...#.", "..###.."}),
              "a small circle is drawn evenly, row by row");
        bool symmetric = true;
        for (int size : {5, 8, 11, 24, 61}) {
            std::vector<std::string> g(static_cast<size_t>(size), std::string(static_cast<size_t>(size), '.'));
            for (auto const& r : ellipseOutline(0, 0, size, size))
                for (int y = r.y; y < r.y + r.h; ++y)
                    for (int x = r.x; x < r.x + r.w; ++x) g[static_cast<size_t>(y)][static_cast<size_t>(x)] = '#';
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                    symmetric = symmetric && g[static_cast<size_t>(y)][static_cast<size_t>(x)] == g[static_cast<size_t>(x)][static_cast<size_t>(y)]
                        && g[static_cast<size_t>(y)][static_cast<size_t>(x)] == g[static_cast<size_t>(y)][static_cast<size_t>(size - 1 - x)];
        }
        check(symmetric, "a circle is the same mirrored and turned, at any small size");
        check(radarDotShown(true, 1. / 256) && radarDotShown(false, 1) && radarDotShown(false, 2) && !radarDotShown(false, .75),
              "the world map's radar shows players at any zoom, mobs from 1 unit per block in");
    }
}
