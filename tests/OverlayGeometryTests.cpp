#include "overlay/Geometry.h"
#include "overlay/ChunkBorders.h"
#include "overlay/Hitboxes.h"
#include "overlay/Depth.h"
#include "overlay/CellSurface.h"
void check(bool, char const*);
void overlayGeometryTests() {
    {
        using namespace lamium::overlay;
        auto one = cellSurface({{2, 3, 4}});
        check(one.faces.size() == 6 && one.lines.size() == 12, "one cell's surface is six faces and twelve edges");
        auto two = cellSurface({{0, 0, 0}, {1, 0, 0}});
        check(two.faces.size() == 10 && two.lines.size() == 20, "touching cells drop the faces between them but keep the grid seam");
        auto corners = faceCorners(one.faces, false);
        bool onPlanes = true;
        for (auto p : corners) onPlanes = onPlanes && p.x >= 2 && p.x <= 3 && p.y >= 3 && p.y <= 4 && p.z >= 4 && p.z <= 5;
        check(corners.size() == 24 && onPlanes, "faces lie on the cell's own planes, never inset or pushed out");
        auto both = faceCorners(one.faces, true);
        check(both.size() == 48 && both[4] == both[3] && both[7] == both[0], "a culling material gets each face again reversed");
        // A corner mark shows only the sides the eye sees.
        Cell mark{2, 3, 4};
        int above = facesSeen(mark, {2.5, 9, 4.5}), corner = facesSeen(mark, {0, 9, 0}), inside = facesSeen(mark, {2.5, 3.5, 4.5});
        check(above == 8 && corner == (1 | 8 | 16) && inside == 63, "the eye sees the sides it lies past, all of them from inside");
        auto top = seenCellSurface(mark, above), three = seenCellSurface(mark, corner);
        check(top.faces.size() == 1 && top.lines.size() == 4 && three.faces.size() == 3 && three.lines.size() == 9
                  && seenCellSurface(mark, 63).lines.size() == 12,
              "the seen sides keep their own edges, each once");
        auto box = boxOutline({0, 0, 0}, {4, 1, 2});
        check(box.size() == 12 && box.front().from == Point{0, 0, 0}, "an area's outline is its box's twelve edges");
        bool reaches = false;
        for (auto const& line : box) reaches = reaches || (line.to == Point{5, 2, 3});
        check(reaches, "the box outline reaches past the high cell");
        check(surfaceOrigin(one.faces, one.lines) == Cell{2, 3, 4} && surfaceOrigin({}, box) == Cell{0, 0, 0},
              "meshes are built relative to the first face, else the first line");
        check(outlineAlpha(true, false) < 1 && outlineAlpha(false, false) == 1 && outlineAlpha(true, true) == 1,
              "outlines are faint only over faces that show");
    }
    using namespace lamium::overlay;
    auto offset = hitboxRenderOffset({4,2,-1}, {4.25,2.5,-1.75});
    auto min = moveHitboxPoint({3,1,-2}, offset);
    auto max = moveHitboxPoint({5,3,0}, offset);
    check(min == Point{3.25,1.5,-2.75} && max == Point{5.25,3.5,-.75}
          && moveHitboxPoint({4,2.5,-1}, offset) == Point{4.25,3,-1.75},
          "bounds and eye share the actor's render displacement");
    check(hitboxRenderOffset({0,0,0}, {std::numeric_limits<double>::quiet_NaN(),0,0}) == Point{},
          "invalid interpolation falls back to simulation coordinates");
    OffsetInterpolator movingEye;
    check(movingEye.sample(10, {0,1,0}, .5) == Point{0,1,0}, "first eye sample uses the observed pose");
    check(movingEye.sample(11, {2,1,0}, .25) == Point{.5,1,0}
          && movingEye.sample(11, {2,1,0}, .75) == Point{1.5,1,0},
          "eye motion interpolates between tick poses");
    check(movingEye.sample(11, {3,1,0}, .5) == Point{3,1,0}
          && movingEye.sample(11, {3,1,0}, .9) == Point{3,1,0},
          "eye motion updated within one tick follows the fresh pose");
    check(movingEye.sample(13, {0,2,0}, .1) == Point{0,2,0},
          "skipped ticks do not interpolate through missing eye poses");
    {
        // A tail box that swings 2 sideways in a tick while the dragon flies 4 forward (L-30).
        PartInterpolator tail;
        auto first = tail.sample(20, {10,5,0}, {12,7,2}, {14,5,0}, {14,5,0}, .5);
        check(first.min == Point{10,5,0} && first.max == Point{12,7,2}, "a part first seen is drawn where the game has it");
        auto start = tail.sample(21, {14,5,2}, {16,7,4}, {18,5,0}, {14,5,0}, 0);
        auto half = tail.sample(21, {14,5,2}, {16,7,4}, {18,5,0}, {16,5,0}, .5);
        auto end = tail.sample(21, {14,5,2}, {16,7,4}, {18,5,0}, {18,5,0}, 1);
        check(start.min == first.min && half.min == Point{12,5,1} && end.min == Point{14,5,2},
              "a part's own swing is spread over the tick with the actor's movement");
        check(half.max == Point{14,7,3}, "a part keeps its size while it moves");
    }
    check(hitboxInRange({-1,-1,-1},{1,1,1},{0,0,0},0), "camera inside hitbox is within range");
    check(hitboxInRange({-10,0,0},{-2,2,2},{0,1,1},2), "hitbox distance uses nearest face, not center");
    check(!hitboxInRange({-10,0,0},{-2,2,2},{0,1,1},1.9), "outside hitbox display distance is culled");
    check(!hitboxInRange({0,0,0},{0,1,1},{0,0,0},64), "degenerate hitboxes are skipped");
    check(!hitboxInRange({1,1,1},{-1,-1,-1},{0,0,0},64), "inverted hitboxes are skipped");
    check(!hitboxInRange({0,0,0},{1,1,1},{std::numeric_limits<double>::quiet_NaN(),0,0},64),
          "invalid camera cannot create hitbox vertices");
    auto eye = eyeBox({1,2,3});
    check(eye.size() == 12, "eye marker is a box");
    for (auto const& edge : eye)
        check(edge.from.x >= .8 && edge.from.x <= 1.2 && edge.to.x >= .8 && edge.to.x <= 1.2
              && edge.from.y >= 1.8 && edge.from.y <= 2.2 && edge.to.y >= 1.8 && edge.to.y <= 2.2
              && edge.from.z >= 2.8 && edge.from.z <= 3.2 && edge.to.z >= 2.8 && edge.to.z <= 3.2,
              "eye marker spans the eye position on every axis");
    auto look = lookLine({0,0,0}, 0, 0, -1);
    check(look.from == Point{0,0,0} && look.to == Point{0,0,-2}, "look line reaches 2 blocks ahead");
    auto diagonal = lookLine({1,1,1}, 1, 0, 0);
    check(diagonal.to.x - diagonal.from.x > 1.99 && diagonal.to.x - diagonal.from.x < 2.01
          && diagonal.to.y == 1 && diagonal.to.z == 1, "look line follows the view direction");
    auto degenerate = lookLine({1,2,3}, 0, 0, 0);
    check(degenerate.from == degenerate.to, "missing view direction draws nothing extended");
    check(gridSurfaceLines({}).empty(), "empty block surface has no lines");
    check(gridSurfaceLines({{0,0,0}}).size() == 12, "single block surface draws each edge once");
    check(gridSurfaceLines({{0,0,0},{1,0,0}}).size() == 20,
          "adjacent blocks preserve surface grid seams without duplicate edges");
    std::set<Cell> cube;
    for (int x=0;x<2;++x) for (int y=0;y<2;++y) for (int z=0;z<2;++z) cube.insert({x,y,z});
    auto surface = gridSurfaceLines(cube);
    check(surface.size() == 48, "solid cube draws exterior grid edges only");
    for (auto edge : surface) {
        auto a=edge.from, b=edge.to;
        check((a.x==b.x && (a.x==0 || a.x==2)) || (a.y==b.y && (a.y==0 || a.y==2))
              || (a.z==b.z && (a.z==0 || a.z==2)), "no grid line is buried inside a solid shape");
        check(std::abs(a.x-b.x)+std::abs(a.y-b.y)+std::abs(a.z-b.z) == 1,
              "block surface lines preserve unit grid positions");
    }
    bool limited = false;
    try { (void)gridSurfaceLines(cube, 47); } catch (std::length_error const&) { limited = true; }
    check(limited, "surface budget rejects instead of returning a partial shape");
    ChunkBorderCache cache;
    auto const& reused = cache.get({-.1,64,-16}, -64,320);
    check(&cache.get({-15.9,200,-.1}, -64,320).yellow == &reused.yellow,
          "movement inside one chunk reuses geometry storage");
    auto sameLines = [](std::vector<Line> const& actual, std::vector<Line> const& expected) {
        if (actual.size() != expected.size()) return false;
        for (size_t i = 0; i < expected.size(); ++i)
            if (actual[i].from != expected[i].from || actual[i].to != expected[i].to) return false;
        return true;
    };
    for (auto position : {Point{0,64,0}, Point{-16.1,64,-16.1}, Point{16,64,16}}) {
        auto const& actual = cache.get(position, -64,320);
        auto expected = chunkBorderGroups(position, -64,320);
        check(sameLines(actual.yellow, expected.yellow) && sameLines(actual.blue, expected.blue)
              && sameLines(actual.red, expected.red),
              "crossing chunk edges refreshes grouped geometry");
    }
    auto const& small = cache.get({1,64,1}, 0,16);
    check(small.yellow.size() == 40 && small.blue.size() == 8 && small.red.size() == 12
          && small.purple.size() == 4 && small.teal.size() == 16,
          "yellow grid, blue sections, red neighbors, purple corners and teal middles group separately");
    auto hasLine = [](std::vector<Line> const& lines, Point from, Point to) {
        for (auto const& line : lines)
            if (line.from == from && line.to == to) return true;
        return false;
    };
    check(hasLine(small.yellow, {0,0,2}, {0,16,2}) && hasLine(small.yellow, {0,2,0}, {16,2,0}),
          "yellow grid runs every 2 blocks, vertical and horizontal");
    check(hasLine(small.purple, {0,0,0}, {0,16,0}), "current chunk corners are purple");
    check(hasLine(small.blue, {0,0,0}, {16,0,0}), "section lines stay blue");
    check(hasLine(small.teal, {0,0,4}, {0,16,4}) && hasLine(small.teal, {0,8,0}, {16,8,0}),
          "alternating verticals and middle horizontals are dark cyan");
    check(hasLine(small.red, {-16,0,-16}, {-16,16,-16}), "neighbor chunk corners are red");
    check(!hasLine(small.yellow, {0,0,0}, {0,16,0}) && !hasLine(small.yellow, {0,0,4}, {0,16,4}),
          "corners and teal verticals are not yellow");
    auto const& shorter = cache.get({16,64,16}, 0,128);
    check(shorter.blue.size() == 9 * 4 && shorter.teal.size() == 12 + 8 * 4,
          "dimension height changes regenerate section lines");
    auto const* reusedLines = shorter.yellow.data();
    bool invalidCacheInput = false;
    try { (void)cache.get({16,std::numeric_limits<double>::quiet_NaN(),16}, 0,128); }
    catch (std::invalid_argument const&) { invalidCacheInput = true; }
    check(invalidCacheInput, "cache hit still validates position");
    check(cache.get({16,64,16}, 0,128).yellow.data() == reusedLines,
          "invalid request preserves last valid geometry");
    auto chunk = chunkBorderGroups({-.1,64,-16}, -64, 320);
    auto inBounds = [&](std::vector<Line> const& lines, double lo, double hi) {
        for (auto line : lines) for (auto p : {line.from, line.to})
            if (p.x < lo || p.x > hi || p.z < lo || p.z > hi || p.y < -64 || p.y > 320) return false;
        return true;
    };
    check(inBounds(chunk.yellow, -16, 0) && inBounds(chunk.blue, -16, 0) && inBounds(chunk.red, -32, 16)
          && inBounds(chunk.purple, -16, 0) && inBounds(chunk.teal, -16, 0),
          "negative chunks use floor division and supplied dimension height");
    check(snapped({-.1,-1,1.9}) == Point{-.5,-.5,1.5}, "block center snap floors negative coordinates");
    check(snapped({-.1,-1,1.9}, Snap::BlockCorner) == Point{-1,-1,1}, "corner snap uses lower grid corner");
    check(snapped({-.1,-1,1.9}, Snap::Off) == Point{-.1,-1,1.9}, "off retains arbitrary center");
    auto box = wireBox({-1,2,3}, {4,5,6});
    for (auto edge : box) {
        int varying = (edge.from.x != edge.to.x) + (edge.from.y != edge.to.y) + (edge.from.z != edge.to.z);
        check(varying == 1, "wire box edges follow one axis");
    }
    ShapeSpec sphere{Shape::Sphere, {0,0,0}, Snap::BlockCenter, 1, 1};
    auto cells = rasterize(sphere);
    check(cells.size() == 7 && cells.contains({0,0,0}) && cells.contains({-1,0,0}), "unit sphere uses block-center distance");
    check(boundaryFaces(cells).size() == 30, "shared faces are removed");
    check(boundaryCells(cells).size() == 6, "interior block omitted from shell");
    sphere.center = {-10,4,7};
    auto shifted = rasterize(sphere);
    for (auto cell : cells) check(shifted.contains({cell.x-10,cell.y+4,cell.z+7}), "integer translation preserves shape");
    ShapeSpec disk{Shape::Circle, {0,0,0}, Snap::BlockCenter, 1, 1};
    cells = rasterize(disk);
    check(cells.size() == 5 && boundaryCells(cells, true).size() == 4, "circle ring excludes disk interior");
    disk.shape = Shape::Cylinder; disk.height = 3;
    check(rasterize(disk).size() == 15, "cylinder spans requested grid layers");
    auto grid = gridPlane({-2,5,-3}, 5, 5, 2);
    check(grid.size() == 21 && !grid.contains({-1,5,-2}), "grid lines preserve open cells and negative origin");
    check(gridPlane({-2,5,-3}, 5, 5).size() == 25, "unit spacing forms a filled plane");
    check(gridPlane({0,0,0}, 2, 3, 1, Plane::XY).contains({1,2,0}), "XY plane maps grid axes");
    check(gridPlane({0,0,0}, 2, 3, 1, Plane::YZ).contains({0,1,2}), "YZ plane maps grid axes");
    for (size_t i=0; i<neighbours.size(); ++i) {
        auto corners = faceVertices({{0,0,0}, static_cast<Face>(i)});
        auto a = Point{corners[1].x-corners[0].x,corners[1].y-corners[0].y,corners[1].z-corners[0].z};
        auto b = Point{corners[2].x-corners[0].x,corners[2].y-corners[0].y,corners[2].z-corners[0].z};
        Point normal{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
        check(normal == Point{double(neighbours[i].x),double(neighbours[i].y),double(neighbours[i].z)}, "face winding points outward");
    }
    sphere.radius = 100;
    bool rejected = false;
    try { (void)rasterize(sphere, 1000); } catch (std::length_error const&) { rejected = true; }
    check(rejected, "oversized shape rejected before enumeration");
    sphere.radius = std::numeric_limits<double>::quiet_NaN();
    rejected = false;
    try { (void)rasterize(sphere); } catch (std::invalid_argument const&) { rejected = true; }
    check(rejected, "NaN shape rejected");
    rejected = false;
    try { (void)boundaryFaces({{std::numeric_limits<int>::max(),0,0}}); } catch (std::out_of_range const&) { rejected = true; }
    check(rejected, "boundary neighbour arithmetic cannot overflow");
    // L-110 depth rules: a face on a block's own plane, pulled toward the
    // eye, stays nearer than that block face from any angle and distance; an
    // inset into the block does not at a grazing angle.
    {
        using namespace lamium::overlay::depth;
        bool pullHolds = true;
        for (double d : {1.5, 3.0, 8.0, 40.0, 160.0})
            for (double angle : {0.0, 45.0, 75.0, 85.0, 88.0}) {
                double r = angle * 3.14159265358979 / 180;
                Point eye{0, d * std::cos(r), d * std::sin(r)}, onPlane{0, 0, 0};
                pullHolds = pullHolds && distance(eye, pulled(onPlane, eye, facePull)) < distance(eye, onPlane);
            }
        check(pullHolds, "a pulled face stays in front of its coplanar block face");
        double r = 80 * 3.14159265358979 / 180;
        Point eye{0, 3 * std::cos(r), 3 * std::sin(r)}, inset{0, -.005, 0};
        // Compare along the same view ray: the inset point's ray meets the
        // terrain plane farther out, so measure by depth past the plane.
        double t = eye.y / (eye.y - inset.y);
        Point hit{eye.x + (inset.x - eye.x) * t, 0, eye.z + (inset.z - eye.z) * t};
        check(distance(eye, pulled(inset, eye, facePull)) > distance(eye, hit),
              "an inset face falls behind its block face at a grazing angle");
        auto quad = faceVertices({{3, 64, -2}, Face::Up});
        bool flat = true;
        for (auto const& p : quad) flat = flat && p.y == 65;
        check(flat, "face vertices lie on the cell's own plane");
        check(ghostPull > facePull && facePull > digitPull && digitPull > linePull,
              "layers drawn later are pulled nearer");
    }
}
