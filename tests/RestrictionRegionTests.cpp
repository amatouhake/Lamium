#include "features/interaction/RestrictionRegion.h"
#include "features/interaction/MiningSession.h"
void check(bool,char const*);
void restrictionRegionTests() {
    using namespace lamium::interaction;
    using lamium::overlay::Cell;
    using lamium::overlay::Face;
    Cell anchor{-17,64,31};
    check(viewAxis(0) == Axis::Z && viewAxis(180) == Axis::Z && viewAxis(90) == Axis::X && viewAxis(-90) == Axis::X
          && viewAxis(44) == Axis::Z && viewAxis(46) == Axis::X && viewAxis(-135.5f) == Axis::Z && viewAxis(720) == Axis::Z,
          "the view's horizontal axis snaps to the nearest of X and Z");
    check(viewAxis(std::numeric_limits<float>::quiet_NaN()) == Axis::Z, "an unreadable yaw gives a usable axis");
    for (auto axis : {Axis::X,Axis::Z}) {
        RestrictionRegion line{RestrictionMode::Line,anchor,axis}, wall{RestrictionMode::Wall,anchor,axis};
        check(line.contains(anchor) && wall.contains(anchor), "anchor is in every restriction");
        auto lineCells = line.preview(2), wallCells = wall.preview(2);
        check(lineCells.size() == 5 && wallCells.size() == 25, "line and wall preview dimensions");
        for (auto cell : lineCells) check(line.contains(cell), "overlay never advertises disallowed line cells");
        for (auto cell : wallCells) check(wall.contains(cell), "overlay never advertises disallowed wall cells");
        Cell along = anchor, across = anchor, up = anchor;
        (axis == Axis::X ? along.x : along.z) += 100;
        (axis == Axis::X ? across.z : across.x) += 100;
        up.y += 100;
        check(line.contains(along) && !line.contains(across) && !line.contains(up),
              "a line runs along the view and is not preview-radius limited");
        check(!wall.contains(along) && wall.contains(across) && wall.contains(up), "a wall stands across the view");
        check(line.effectiveAxis() == axis && wall.effectiveAxis() == axis, "line and wall report the view's axis");
    }
    RestrictionRegion tunnel{RestrictionMode::Line,{0,64,0},Axis::X,2};
    check(tunnel.contains({50,64,0}) && tunnel.contains({-50,65,0}) && !tunnel.contains({0,66,0}) && !tunnel.contains({0,63,0})
          && !tunnel.contains({0,64,1}), "a line of two rows is a walking tunnel");
    RestrictionRegion layer{RestrictionMode::Layer,anchor,Axis::Z};
    check(layer.effectiveAxis() == Axis::Y, "layer reports Y rather than the view's axis");
    check(layer.contains({500,64,-500}) && !layer.contains({-17,65,31}) && !layer.contains({-17,63,31}),
          "a one-row layer fixes world Y independently of the view");
    check(layer.preview(0) == std::set<Cell>{anchor}, "zero-radius preview is the anchor");
    bool rejected = false;
    try { (void)layer.preview(17); } catch (std::invalid_argument const&) { rejected = true; }
    check(rejected, "preview rejects excessive work rather than silently truncating");
    RestrictionRegion edge{RestrictionMode::Layer,{std::numeric_limits<int>::max()-1,0,0},Axis::Y};
    check(edge.preview(1).size() == 6, "preview avoids integer overflow and retains face headroom");

    RestrictionRegion rows{RestrictionMode::Layer,{3,64,3},Axis::X,2};
    check(rows.contains({900,64,-900}) && rows.contains({0,65,0}) && !rows.contains({0,66,0})
          && !rows.contains({0,63,0}), "a layer of two rows is the first block's row and the row above it");
    rows.rows = 3;
    check(rows.preview(1).size() == 18, "a layer's preview stays inside its rows");
    RestrictionRegion top{RestrictionMode::Layer,{0,std::numeric_limits<int>::max()-1,0},Axis::Y,16};
    check(top.contains({0,std::numeric_limits<int>::max(),0}), "layer rows near the height limit do not overflow");

    check(legacyRestrictionMode("column")->shape == RestrictionMode::Line
          && legacyRestrictionMode("heightBand")->shape == RestrictionMode::Layer && legacyRestrictionMode("heightBand")->heightBand
          && legacyRestrictionMode("layer")->shape == RestrictionMode::Layer && !legacyRestrictionMode("layer")->heightBand
          && legacyRestrictionMode("plane")->shape == RestrictionMode::Wall && !legacyRestrictionMode("mystery"),
          "old breaking modes load as the three shapes");

    {
        auto south = lookDirection(0, 0), west = lookDirection(0, 90), down = lookDirection(90, 0);
        check(std::abs(south[2] - 1) < 1e-9 && std::abs(west[0] + 1) < 1e-9 && std::abs(down[1] + 1) < 1e-9,
              "yaw 0 looks south, 90 west, and pitch 90 straight down");
    }
    {
        // A floor at y=64: blocks at x<=0, the player at x=3 looking down toward -X.
        RestrictionRegion floor{RestrictionMode::Layer,{0,64,0},Axis::X};
        auto solid = [](Cell c) { return c.y < 64 || (c.y == 64 && c.x <= 0 && c.z == 0); };
        auto free = [&](Cell c) { return !solid(c) && !(c.x == 3 && c.z == 0 && (c.y == 64 || c.y == 65)); };
        std::array<double,3> eye{3.5, 65.62, 0.5}, down{-1, -.6, 0};
        auto hit = placementTarget(floor, eye, down, 5.7, free, solid, solid);
        check(hit && hit->cell.y == 64 && hit->cell.x == 2 && hit->cell.z == 0, "the first free cell on the view in the region is the target");
        check(hit && solid(hit->neighbor) && hit->neighbor.x + faceOffsets[hit->face][0] == hit->cell.x
              && hit->neighbor.y + faceOffsets[hit->face][1] == hit->cell.y && hit->neighbor.z + faceOffsets[hit->face][2] == hit->cell.z,
              "the clicked neighbor's face leads to the target");
        check(hit && hit->click[0] >= 0 && hit->click[0] <= 1 && hit->click[1] >= 0 && hit->click[1] <= 1,
              "the click lies on the neighbor's face");
        check(!placementTarget(floor, eye, std::array<double,3>{1, -.05, 0}, 5.7, free, solid, solid),
              "nothing in reach with a block to click places nothing");
        check(!placementTarget(floor, eye, down, 1.0, free, solid, solid), "a target beyond reach is not used");
        auto wall = [](Cell c) { return c.x == 2; };
        auto blockedSolid = [&](Cell c) { return solid(c) || wall(c); };
        auto blockedFree = [&](Cell c) { return free(c) && !wall(c); };
        check(!placementTarget(floor, eye, down, 5.7, blockedFree, blockedSolid, blockedSolid), "the view stops at the first solid block");
        auto chest = [](Cell c) { return c.x == 2 && c.y == 64 && c.z == 0; };
        auto chestFree = [&](Cell c) { return free(c) && !chest(c); };
        auto chestBlocks = [&](Cell c) { return solid(c) || chest(c); };
        check(!placementTarget(floor, eye, down, 5.7, chestFree, chestBlocks, solid),
              "an interactive block stops the view though it is no block to click");
        RestrictionRegion above{RestrictionMode::Layer,{0,66,0},Axis::X};
        check(!placementTarget(above, eye, down, 5.7, free, solid, solid), "cells outside the region are never chosen");
        check(!placementTarget(floor, eye, std::array<double,3>{0, 0, 0}, 5.7, free, solid, solid)
              && !placementTarget(floor, std::array<double,3>{std::numeric_limits<double>::quiet_NaN(), 0, 0}, down, 5.7, free, solid, solid),
              "an unreadable view places nothing");
    }

    check(facesOpacity(0) == 1 && facesOpacity(1.4f) == 1 && facesOpacity(2) == 0 && facesOpacity(5) == 0,
          "the faces show for two seconds after the anchor");
    check(facesOpacity(1.75f) == .5f && facesOpacity(1.99f) > 0 && facesOpacity(1.99f) < facesOpacity(1.6f),
          "the faces fade over the last half second in steps");
    check(facesOpacity(std::numeric_limits<float>::quiet_NaN()) == 0, "an unreadable time hides the faces");

    ShapeKey key;
    key.press();
    check(key.release() == 1, "a release steps the shape once");
    key.press();
    check(key.wheel() && key.release() == 0, "after the wheel a release does not step");
    check(!key.wheel() && key.release() == 0, "the wheel is the hotbar's without the key, and an extra release steps nothing");
    key.press();
    key.clear();
    check(!key.wheel() && key.release() == 0, "a cleared key neither takes the wheel nor steps");

    PressAnchor press;
    RestrictionRegion anchored{RestrictionMode::Layer,{10,70,10},Axis::Y};
    auto make = [&] { return anchored; };
    check(press.allows({10,70,10}, true, 1, make) && press.region() == anchored && press.anchors() == 1,
          "the first block of a press anchors");
    check(press.allows({40,70,-3}, true, 1, make) && !press.allows({10,71,10}, true, 1, make) && press.anchors() == 1,
          "later blocks in the same press must be in the region and do not anchor again");
    anchored.anchor = {10,71,10};
    check(press.allows({10,71,10}, true, 2, make) && press.region() == anchored && press.anchors() == 2, "a new press anchors afresh");
    press.follow(false, 2);
    check(!press.region(), "a release ends the region");
    check(press.allows({0,0,0}, false, 2, make) && !press.region(), "a call without a held press does not anchor");

    using namespace lamium::interaction::mining;
    Session session;
    check(session.next(Gate::Proceed, true) == Step::Vanilla, "proceed runs vanilla");
    check(session.next(Gate::Pause, false) == Step::Keep && !session.pending(), "a pause without progress only waits");
    check(session.next(Gate::Pause, true) == Step::StopAndKeep && session.pending(), "a pause aborts cracking");
    check(session.next(Gate::Pause, false) == Step::Keep && session.pending(), "the restart stays owed while paused");
    check(session.next(Gate::Proceed, false) == Step::Start && !session.pending(), "the next allowed call restarts once");
    check(session.next(Gate::Proceed, false) == Step::Vanilla, "after the restart vanilla continues");
    check(session.next(Gate::End, true) == Step::End, "an end refuses the call");
    check(session.next(Gate::Restart, false) == Step::Start, "a fetched tool restarts");
    session.next(Gate::Pause, true);
    session.started();
    check(session.next(Gate::Proceed, true) == Step::Vanilla, "a vanilla start settles an owed restart");
    session.startPaused();
    check(session.next(Gate::Pause, false) == Step::Keep && session.pending(), "a paused start keeps waiting on a refused block");
    check(session.next(Gate::Proceed, false) == Step::Start, "after a paused start the next allowed continue starts afresh");
    session.startPaused();
    session.started();
    check(!session.pending(), "an allowed start after a paused one settles the restart");
}
