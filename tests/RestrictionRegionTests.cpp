#include "features/interaction/RestrictionRegion.h"
#include "features/interaction/MiningSession.h"
void check(bool,char const*);
void restrictionRegionTests() {
    using namespace lamium::interaction;
    using lamium::overlay::Cell;
    using lamium::overlay::Face;
    Cell anchor{-17,64,31};
    for (auto axis : {Axis::X,Axis::Y,Axis::Z}) {
        RestrictionRegion plane{RestrictionMode::Plane,anchor,axis}, line{RestrictionMode::Line,anchor,axis};
        check(plane.contains(anchor) && line.contains(anchor), "anchor is in every restriction");
        auto planeCells = plane.preview(2), lineCells = line.preview(2);
        check(planeCells.size() == 25 && lineCells.size() == 5, "plane and line preview dimensions");
        for (auto cell : planeCells) check(plane.contains(cell), "overlay never advertises disallowed plane cells");
        for (auto cell : lineCells) check(line.contains(cell), "overlay never advertises disallowed line cells");
        Cell along = anchor;
        if (axis == Axis::X) along.x += 100;
        else if (axis == Axis::Y) along.y += 100;
        else along.z += 100;
        check(!plane.contains(along) && line.contains(along), "line follows face normal and is not preview-radius limited");
    }
    RestrictionRegion layer{RestrictionMode::Layer,anchor,Axis::Z};
    check(layer.effectiveAxis() == Axis::Y, "layer reports the effective axis rather than the captured face");
    check(layer.contains({500,64,-500}) && !layer.contains({-17,65,31}) && !layer.contains({-17,63,31}),
          "a one-row layer fixes world Y independently of face");
    check(normalAxis(Face::West) == normalAxis(Face::East) && normalAxis(Face::Up) == Axis::Y
        && normalAxis(Face::North) == Axis::Z, "opposing faces select the same restriction axis");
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
          && legacyRestrictionMode("plane")->shape == RestrictionMode::Plane && !legacyRestrictionMode("mystery"),
          "old breaking modes load as the three shapes");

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
