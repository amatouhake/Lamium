#include "features/interaction/RestrictionRegion.h"
#include "features/interaction/MiningSession.h"
#include "features/interaction/RegionMark.h"
#include "overlay/CellSurface.h"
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
        Cell along = anchor, across = anchor, up = anchor;
        (axis == Axis::X ? along.x : along.z) += 100;
        (axis == Axis::X ? across.z : across.x) += 100;
        up.y += 100;
        check(line.contains(along) && !line.contains(across) && !line.contains(up),
              "a line runs along the view without end");
        check(!wall.contains(along) && wall.contains(across) && wall.contains(up), "a wall stands across the view");
        check(line.effectiveAxis() == axis && wall.effectiveAxis() == axis, "line and wall report the view's axis");
    }
    RestrictionRegion tunnel{RestrictionMode::Line,{0,64,0},Axis::X,1};
    check(tunnel.contains({50,64,0}) && tunnel.contains({-50,65,0}) && !tunnel.contains({0,66,0}) && !tunnel.contains({0,63,0})
          && !tunnel.contains({0,64,1}), "a line of two rows is a walking tunnel");
    RestrictionRegion layer{RestrictionMode::Layer,anchor,Axis::Z};
    check(layer.effectiveAxis() == Axis::Y, "layer reports Y rather than the view's axis");
    check(layer.contains({500,64,-500}) && !layer.contains({-17,65,31}) && !layer.contains({-17,63,31}),
          "a one-row layer fixes world Y independently of the view");

    RestrictionRegion rows{RestrictionMode::Layer,{3,64,3},Axis::X,1};
    check(rows.contains({900,64,-900}) && rows.contains({0,65,0}) && !rows.contains({0,66,0})
          && !rows.contains({0,63,0}), "a layer of two rows is the first block's row and the row above it");
    RestrictionRegion below{RestrictionMode::Layer,{3,64,3},Axis::X,-2};
    check(below.contains({0,62,0}) && below.contains({0,64,0}) && !below.contains({0,65,0}) && !below.contains({0,61,0}),
          "a negative height reaches down from the first block's row");
    RestrictionRegion trench{RestrictionMode::Line,{0,64,0},Axis::Z,-1};
    check(trench.contains({0,63,40}) && !trench.contains({0,65,40}) && !trench.contains({1,63,40}), "a line can reach down too");
    check(viewSign(0) == 1 && viewSign(90) == -1 && viewSign(180) == -1 && viewSign(270) == 1 && viewSign(-90) == 1,
          "the view's direction along its axis");
    RestrictionRegion thick{RestrictionMode::Wall,{0,64,0},Axis::Z,2,-1}; // looking north, toward -Z
    check(thick.contains({9,80,0}) && thick.contains({9,80,-2}) && !thick.contains({9,80,-3}) && !thick.contains({9,80,1}),
          "a wall thickens away from the player");
    thick.height = -1;
    check(thick.contains({0,64,1}) && !thick.contains({0,64,-1}), "a negative height thickens a wall toward the player");
    RestrictionRegion top{RestrictionMode::Layer,{0,std::numeric_limits<int>::max()-1,0},Axis::Y,15};
    check(top.contains({0,std::numeric_limits<int>::max(),0}), "layer rows near the height limit do not overflow");

    check(legacyRestrictionMode("column")->shape == RestrictionMode::Line
          && legacyRestrictionMode("heightBand")->shape == RestrictionMode::Layer && legacyRestrictionMode("heightBand")->heightBand
          && legacyRestrictionMode("layer")->shape == RestrictionMode::Layer && !legacyRestrictionMode("layer")->heightBand
          && legacyRestrictionMode("plane")->shape == RestrictionMode::Layer && !legacyRestrictionMode("mystery"),
          "old breaking modes load as the current shapes");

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
        auto hit = placementTarget(floor, eye, down, 5.7, free, solid);
        check(hit && hit->cell.y == 64 && hit->cell.x == 1 && hit->cell.z == 0,
              "without the game's target, the free cell in the region nearest the aimed point is the target");
        check(hit && solid(hit->neighbor) && hit->neighbor.x + faceOffsets[hit->face][0] == hit->cell.x
              && hit->neighbor.y + faceOffsets[hit->face][1] == hit->cell.y && hit->neighbor.z + faceOffsets[hit->face][2] == hit->cell.z,
              "the clicked neighbor's face leads to the target");
        check(hit && hit->click[0] >= 0 && hit->click[0] <= 1 && hit->click[1] >= 0 && hit->click[1] <= 1,
              "the click lies on the neighbor's face");
        auto near = placementTarget(floor, eye, down, 1.5, free, solid);
        check(near && near->cell.x == 2, "a nearer aimed point (or reach) keeps the target before it");
        check(!placementTarget(floor, eye, std::array<double,3>{1, -.05, 0}, 5.7, free, solid),
              "nothing in reach with a block to click places nothing");
        check(!placementTarget(floor, eye, down, .5, free, solid), "a target beyond the limit is not used");
        PlacementTarget aimed{{1,64,0},{1,63,0},1,{.4f,1.f,.6f}};
        check(placementTarget(floor, eye, down, 5.7, free, solid, aimed) == aimed,
              "the game's own target is used when it lies in the region");
        PlacementTarget outside{{1,65,0},{1,64,0},1,{.5f,1.f,.5f}};
        auto fallback = placementTarget(floor, eye, down, 5.7, free, solid, outside);
        check(fallback && fallback->cell.y == 64, "a game target outside the region falls back to the region along the view");
        auto noTop = [](Cell cell, Cell neighbor, unsigned char) { return neighbor.y != cell.y - 1; };
        auto side = placementTarget(floor, eye, down, 5.7, free, solid, std::nullopt, noTop);
        check(side && side->neighbor.y == side->cell.y,
              "a support whose click would land elsewhere (a slab merging below) is not used");
        RestrictionRegion above{RestrictionMode::Layer,{0,66,0},Axis::X};
        check(!placementTarget(above, eye, down, 5.7, free, solid), "cells outside the region are never chosen");
        RestrictionRegion sides = floor;
        sides.face = 5; // east faces only
        auto kept = placementTarget(sides, eye, down, 5.7, free, solid);
        check(kept && kept->face == 5 && kept->cell.x == 1 && kept->neighbor.x == 0,
              "with the face kept, only faces pointing that way are clicked");
        check(placementTarget(sides, eye, down, 5.7, free, solid, aimed) != aimed,
              "the game's target on another face is not used while the face is kept");
        sides.face = 0;
        check(!placementTarget(sides, eye, down, 5.7, free, solid), "no face pointing the kept way places nothing");
        check(!placementTarget(floor, eye, std::array<double,3>{0, 0, 0}, 5.7, free, solid)
              && !placementTarget(floor, std::array<double,3>{std::numeric_limits<double>::quiet_NaN(), 0, 0}, down, 5.7, free, solid),
              "an unreadable view places nothing");
    }

    check(facesOpacity(0) == 0 && facesOpacity(.075f) == .5f && facesOpacity(.15f) == 1 && facesOpacity(.7f) == 1
          && facesOpacity(1.2f) == 0 && facesOpacity(5) == 0, "the faces fade in from the press, for 1.2 seconds");
    check(facesOpacity(.96f) == .5f && facesOpacity(1.19f) > 0 && facesOpacity(1.19f) < facesOpacity(.8f),
          "the faces fade over the last half second in steps");
    check(facesOpacity(.1f, .05f) > 0 && facesOpacity(.1f, .05f) < 1, "a short press shows the faces faintly");
    check(facesOpacity(.5f, 0) == 1 && facesOpacity(.625f, .125f) == .5f && facesOpacity(.8f, .3f) == 0,
          "a release fades the faces over a quarter second");
    check(facesOpacity(std::numeric_limits<float>::quiet_NaN()) == 0, "an unreadable time hides the faces");
    {
        FacesTimer timer;
        RestrictionRegion region{RestrictionMode::Layer,{0,64,0},Axis::Z};
        check(!timer.at(region, 1, 10.0), "no faces at the very press");
        auto shown = timer.at(region, 1, 10.2);
        check(shown && shown->first == region && shown->second == 1, "the region's faces show while held");
        auto fading = timer.at(std::nullopt, 1, 10.3);
        check(fading && fading->second == 1 && timer.at(std::nullopt, 1, 10.4) && !timer.at(std::nullopt, 1, 10.6)
              && !timer.at(std::nullopt, 1, 10.7), "after a release the faces fade out, then stay hidden");
        check(!timer.at(region, 2, 20.0) && timer.at(region, 2, 20.05) && timer.at(std::nullopt, 2, 20.1)
              && !timer.at(std::nullopt, 2, 20.5), "a short press shows its faces for a moment");
        (void)timer.at(region, 3, 30.0);
        (void)timer.at(region, 3, 30.5);
        (void)timer.at(std::nullopt, 3, 30.6);
        auto again = region;
        again.anchor = {9,64,-9};
        auto carried = timer.at(again, 4, 30.7);
        check(carried && carried->second > .4f && carried->first == again && timer.at(again, 4, 30.9)->second == 1
              && timer.at(again, 4, 31.7), "a new press over the same cells carries the faces on");
        again.anchor.y = 70;
        check(!timer.at(again, 5, 31.7), "a press over other cells fades its faces in anew");
    }
    {
        RestrictionRegion a{RestrictionMode::Line,{0,64,0},Axis::X}, b = a;
        b.anchor.x = 9;
        check(a.sameCells(b), "a line is the same wherever along it the press anchored");
        b.anchor.z = 1;
        check(!a.sameCells(b), "a line beside it is another");
        RestrictionRegion c{RestrictionMode::Wall,{5,64,0},Axis::X,0,1}, d{RestrictionMode::Wall,{5,80,7},Axis::X,0,-1};
        check(c.sameCells(d) && !c.sameCells(a), "a wall is the same from either side at no depth");
        c.height = d.height = 1;
        check(!c.sameCells(d), "a deeper wall depends on the side it was started from");
    }

    {
        RestrictionRegion layer{RestrictionMode::Layer,{0,64,0},Axis::Z,1};
        check(layer.nearest({40,70,-9}) == Cell{40,65,-9} && layer.nearest({40,64,-9}) == Cell{40,64,-9},
              "the mark goes to the aim, moved into the layer's rows");
        RestrictionRegion line{RestrictionMode::Line,{0,64,0},Axis::X};
        check(line.nearest({30,60,5}) == Cell{30,64,0}, "a line's mark keeps its row and its fixed side");
        RestrictionRegion wall{RestrictionMode::Wall,{0,64,0},Axis::Z,2,1};
        check(wall.nearest({7,90,9}) == Cell{7,90,2} && wall.nearest({7,90,-4}) == Cell{7,90,0}, "a wall's mark stays in its depth");
        check(markCenter(layer, std::nullopt, Cell{9,70,9}) == Cell{9,65,9} && markCenter(layer, std::nullopt, std::nullopt) == Cell{0,64,0},
              "the faces start around the aim, or the anchor with no aim");
        check(markCenter(layer, Cell{5,64,5}, Cell{7,64,3}) == Cell{5,64,5}, "a small move of the aim leaves the faces in place");
        check(markCenter(layer, Cell{5,64,5}, Cell{9,64,5}) == Cell{7,64,5}, "past the slack the faces follow only as far as needed");
        check(markCenter(layer, Cell{5,64,5}, std::nullopt) == Cell{5,64,5}, "with nothing aimed at the faces stay");
        check(markCenter(line, Cell{5,64,0}, Cell{40,70,9}) == Cell{38,64,0}, "the followed center stays in the region");
    }
    {
        Cell clicked{0,64,0}, onFace{0,65,0};
        auto plain = landing(clicked, onFace, false, Takes::No, Takes::No, true);
        check(plain.into == onFace && !plain.orInto, "a plain click goes on the face");
        check(landing(clicked, onFace, true, Takes::No, Takes::No, true).into == clicked, "a block built over takes the click's place");
        check(landing(clicked, onFace, false, Takes::Yes, Takes::No, true).into == clicked
              && !landing(clicked, onFace, false, Takes::Yes, Takes::No, true).orInto, "a slab through its open face merges");
        auto maybe = landing(clicked, onFace, false, Takes::Maybe, Takes::No, true);
        check(maybe.into == clicked && maybe.orInto == onFace,
              "an egg cluster may take the egg or, when full, send it on the face");
        check(!landing(clicked, onFace, false, Takes::Maybe, Takes::No, false).orInto, "a full cluster under a solid block places nothing more");
        check(landing(clicked, onFace, false, Takes::No, Takes::Yes, false).into == onFace, "a slab of the kind on the face takes the click");
        check(!landing(clicked, onFace, false, Takes::No, Takes::No, false).into, "a click with nowhere to go places nothing");
        check(!landing(clicked, onFace, false, Takes::Yes, Takes::No, true, false).into
              && !landing(clicked, onFace, false, Takes::No, Takes::Yes, false, false).into
              && landing(clicked, onFace, false, Takes::No, Takes::No, true, false).into == onFace,
              "with merging off a held slab only fills free cells");
        auto onlyClicked = [&](Cell c) { return c == clicked; };
        check(!maybe.allows(onlyClicked) && plain.allows([&](Cell c) { return c == onFace; }) && !Landing{}.allows(onlyClicked),
              "a click counts only when every cell it may go into is allowed");
    }
    check(upperHalf(1, .9f) == false && upperHalf(0, .1f) && upperHalf(3, .75f) && !upperHalf(3, .5f) && !upperHalf(5, .25f),
          "a top face places low, a bottom face high, a side by the height it was hit");
    check(givesHalf(1, false) && !givesHalf(1, true) && givesHalf(0, true) && !givesHalf(0, false) && givesHalf(3, true) && givesHalf(5, false),
          "a top face gives only the lower half, a bottom face only the upper, a side both");
    {
        PlacementTarget sideClick{{1,64,0},{0,64,0},5,{1.f,.5f,.5f}}, topClick{{0,65,0},{0,64,0},1,{.5f,1.f,.5f}};
        check(atHalf(sideClick, true).click[1] == .75f && atHalf(sideClick, false).click[1] == .25f
              && atHalf(topClick, true) == topClick, "a side click keeps the first block's half; a top click is left");
    }
    check(heightWords(RestrictionMode::Layer, 2).words == "restrictionHeight" && heightWords(RestrictionMode::Layer, 2).number == 2
          && heightWords(RestrictionMode::Line, -3).words == "restrictionHeight.down" && heightWords(RestrictionMode::Line, -3).number == 3
          && heightWords(RestrictionMode::Layer, 0).words == "restrictionHeight.zero"
          && heightWords(RestrictionMode::Wall, 1).label == "restrictionDepth" && heightWords(RestrictionMode::Wall, -1).words == "restrictionDepth.near"
          && heightWords(RestrictionMode::Wall, 0).words == "restrictionDepth.zero",
          "a height reads by direction, a wall's as its depth");
    {
        // Seen from above, south-west of the cell.
        lamium::overlay::Point const eye{-3.5, 67, 4.5};
        Cell const at{0,64,0};
        auto spans = [](MarkStrip const& s, auto axis) {
            double low = s.corners[0].*axis, high = low;
            for (auto const& p : s.corners) low = std::min(low, p.*axis), high = std::max(high, p.*axis);
            return std::pair{low, high};
        };
        using P = lamium::overlay::Point;
        auto all = [](Cell) { return true; };
        auto every = [&](std::vector<MarkStrip> const& mark, auto axis, double plane) {
            return !mark.empty() && std::ranges::all_of(mark, [&](auto const& s) { return spans(s, axis) == std::pair{plane, plane}; });
        };
        RestrictionRegion layer{RestrictionMode::Layer,at,Axis::Z};
        auto mark = regionMark(layer, at, eye, .13f, all);
        check(every(mark, &P::y, 65), "a layer seen from above has its top alone");
        check(every(regionMark(layer, at, {.5, 60, .5}, .13f, all), &P::y, 64), "from below its underside");
        float middle = 0, most = 0, reach = 0;
        for (auto const& s : mark) for (size_t i = 0; i < 4; ++i) {
            most = std::max(most, s.alpha[i]);
            if (s.corners[i].x == 0 && s.corners[i].z == 0) middle = s.alpha[i];
            if (s.alpha[i] > 0) reach = std::max(reach, static_cast<float>(std::abs(s.corners[i].x - .5)));
        }
        check(middle == .13f && most == .13f && reach > 4 && reach < 5.5f, "whole near the center, gone before the last cells");
        check(mark.size() < 121, "cells faded out are not drawn or read");
        auto without = regionMark(layer, at, eye, .13f, [&](Cell cell) { return cell != at && cell != Cell{1,64,0}; });
        check(without.size() + 2 == mark.size(), "what is built is left out");
        layer.height = 1;
        auto high = regionMark(layer, at, eye, .13f, [](Cell cell) { return cell.y == 65; });
        check(high.size() == mark.size() + 24, "a place filled in its lower row only is still open, and the height is framed");
        double top = 0, bottom = 100, side = 0;
        for (size_t i = high.size() - 24; i < high.size(); ++i) {
            top = std::max(top, spans(high[i], &P::y).second), bottom = std::min(bottom, spans(high[i], &P::y).first);
            side = std::max(side, spans(high[i], &P::x).second);
        }
        check(top == 66 && bottom == 64 && side == 1, "the frame is the first block's own rows");
        layer.height = 12;
        auto tall = regionMark(layer, at, {0, 90, 0}, .13f, all);
        check(tall.front().corners[0].y == 77 && tall.size() == high.size(), "a high region's surface is as strong as a low one's");
        RestrictionRegion line{RestrictionMode::Line,at,Axis::X,1}, wall{RestrictionMode::Wall,at,Axis::X};
        check(every(regionMark(wall, at, eye, .13f, all), &P::x, 0), "a wall has its near side alone");
        mark = regionMark(line, at, eye, .13f, all);
        mark.resize(mark.size() - 24);
        bool near = true;
        for (auto const& s : mark) near = near && (spans(s, &P::y) == std::pair{66., 66.} || spans(s, &P::z) == std::pair{1., 1.});
        check(near, "a line from above beside it, its top and the side toward the eye");
        mark = regionMark(line, at, {3, 65.6, .5}, .13f, all);
        mark.resize(mark.size() - 24);
        bool floor = false, ceiling = false, one = false, other = false;
        for (auto const& s : mark) {
            floor |= spans(s, &P::y) == std::pair{64., 64.}, ceiling |= spans(s, &P::y) == std::pair{66., 66.};
            one |= spans(s, &P::z) == std::pair{0., 0.}, other |= spans(s, &P::z) == std::pair{1., 1.};
        }
        check(floor && ceiling && one && other, "inside a tunnel every side shows");
    }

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
    press.reset();
    press.follow(true, 2);
    check(!press.region(), "a changed shape or height ends the region while the button is held");
    anchored.anchor = {4,72,4};
    check(press.allows({4,72,4}, true, 2, make) && press.region() == anchored && press.anchors() == 3,
          "the next block of the same press anchors again");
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
