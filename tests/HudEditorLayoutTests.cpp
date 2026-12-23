#include "ui/HudEditorLayout.h"
void check(bool, char const*);
void hudEditorLayoutTests() {
    using namespace lamium::ui;
    using namespace lamium::ui::hud_editor;
    auto corner = anchorPoint(Anchor::BottomRight, 640, 360);
    check(corner.x == 640 && corner.y == 360, "anchor points sit on the screen edge");
    auto center = anchorPoint(Anchor::Center, 640, 360);
    check(center.x == 320 && center.y == 180, "the center anchor is the screen center");
    Box box{100, 50, 40, 20};
    auto point = elementPoint(Anchor::BottomRight, box);
    check(point.x == 140 && point.y == 70, "the guide ends at the element's matching corner");
    auto dots = dashes({0, 0}, {0, 20}, 4);
    check(dots.size() == 6 && dots.back().y == 20, "dashed guides reach both ends");
    check(dashes({0, 0}, {0, 0}).size() == 1, "a zero-length guide is one dot");

    auto dragged = dragBox(5, 5, 10, 10, 40, 20, 640, 360);
    check(dragged.box.x == 0 && dragged.box.y == 0 && dragged.lineX == 0.f, "dragging clamps and snaps flush");
    dragged = dragBox(300, 200, 10, 5, 40, 20, 640, 360);
    check(dragged.box.x == 290 && dragged.box.y == 195 && !dragged.lineX && !dragged.lineY,
          "the grab point follows the pointer in free space");
    dragged = dragBox(15, 100, 10, 5, 40, 20, 640, 360);
    check(dragged.box.x == hudInset && dragged.lineX == hudInset, "drags snap to the inset");
    dragged = dragBox(15, 100, 10, 5, 40, 20, 640, 360, true);
    check(dragged.box.x == 5 && !dragged.lineX && !dragged.lineY, "with Alt nothing snaps (L-384)");
    dragged = dragBox(-100, 400, 10, 5, 40, 20, 640, 360, true);
    check(dragged.box.x == 8 - 40 && dragged.box.y == 360 - 8, "with Alt an element goes past the edge but for 8 units");
    dragged = dragBox(12, 110, 10, 10, 40, 20, 640, 360);
    check(dragged.box.x == 0 && !dragMoved(12, 110, 12, 110, dragged.box, 2, 100)
          && !dragMoved(12.5f, 110, 12, 110, dragged.box, 2, 100),
          "a click near a snap line does not become a drag");
    check(dragMoved(13, 110, 12, 110, dragged.box, 2, 100), "a pointer move past the deadzone starts the drag");

    Boxes boxes;
    boxes[static_cast<size_t>(HudElementId::Status)] = Box{0, 0, 100, 100};
    boxes[static_cast<size_t>(HudElementId::Info)] = Box{50, 50, 100, 100};
    check(topmost(boxes, 60, 60) == HudElementId::Info, "the element drawn last wins the hit");
    check(topmost(boxes, 10, 10) == HudElementId::Status, "uncovered elements stay hittable");
    check(!topmost(boxes, 300, 300), "empty space hits nothing");

    auto under = toolbarSpot(Box{10, 10, 80, 40}, 120, 14, 640, 360);
    check(under.below && under.x == 10 && under.y == 10 + 40 + toolbarGap, "the toolbar sits under the element");
    auto over = toolbarSpot(Box{10, 330, 80, 28}, 120, 14, 640, 360);
    check(!over.below && over.y == 330 - toolbarGap - 14, "no room below puts the toolbar above");
    auto edge = toolbarSpot(Box{600, 10, 40, 20}, 120, 14, 640, 360);
    check(edge.x == 640 - 120 - 2, "the toolbar stays on screen at the right edge");
    auto pop = popoverSpot(under, 14, 90, 60, 640, 360);
    check(pop.y == under.y + 14 + 2 && pop.h == 60, "popovers open below a toolbar that is below");
    auto popUp = popoverSpot(over, 14, 90, 60, 640, 360);
    check(popUp.y == over.y - 2 - 60 && popUp.h == 60, "popovers open above a toolbar that is above");
    Spot low{10, 300, true};
    auto flipped = popoverSpot(low, 14, 90, 120, 640, 360);
    check(flipped.y + flipped.h <= low.y && flipped.h == 120, "a popover that does not fit below opens above");
    Spot middle{10, 170, true};
    auto squeezed = popoverSpot(middle, 14, 90, 400, 640, 360);
    check(squeezed.y >= middle.y + 14 && squeezed.y + squeezed.h <= 360 && squeezed.h < 400,
          "a tall popover shrinks instead of covering the toolbar");
    check(Box{0, 0, 10, 10}.overlaps(Box{5, 5, 10, 10}) && !Box{0, 0, 10, 10}.overlaps(Box{10, 0, 5, 5}),
          "box overlap excludes touching edges");
    // The lines list's scroll bar (L-221): 24 rows, 10 shown, a 120-unit track.
    auto thumb = scrollThumb(100, 120, 24, 10, 0);
    check(thumb.top == 100 && std::abs(thumb.h - 50) < .01f, "the thumb is as tall as the shown share of the list");
    auto last = scrollThumb(100, 120, 24, 10, 14);
    check(std::abs(last.top + last.h - 220) < .01f, "at the last page the thumb reaches the track's end");

    // L-321: covered elements, scale handles and the idle panel.
    Boxes stacked;
    stacked[static_cast<size_t>(HudElementId::Target)] = Box{100, 0, 80, 30};
    stacked[static_cast<size_t>(HudElementId::PlayerList)] = Box{110, 0, 60, 60};
    stacked[static_cast<size_t>(HudElementId::Info)] = Box{0, 0, 50, 40};
    auto hits = stackAt(stacked, 120, 10);
    check(hits.size() == 2 && hits[0] == HudElementId::PlayerList && hits[1] == HudElementId::Target,
          "the stack under the pointer lists the topmost element first");
    check(nextBelow(hits, HudElementId::PlayerList) == HudElementId::Target
          && nextBelow(hits, HudElementId::Target) == HudElementId::PlayerList,
          "a second click reaches the element below and wraps back to the top");
    check(nextBelow(hits, HudElementId::Info) == HudElementId::PlayerList && !nextBelow({}, HudElementId::Info),
          "an element not under the pointer starts from the top");

    Box scaled{10, 10, 100, 40};
    auto cornerHandles = scaleHandles(Anchor::TopLeft, scaled, 640, 360);
    check(cornerHandles.size() == 1 && cornerHandles[0].corner.x == 110 && cornerHandles[0].corner.y == 50,
          "a corner anchor gets one handle, on the opposite corner");
    check(scaleHandles(Anchor::TopCenter, scaled, 640, 360).size() == 2
          && scaleHandles(Anchor::Center, scaled, 640, 360).size() == 4,
          "an edge anchor gets two handles and the center four");
    auto besideHandles = scaleHandles(Anchor::BesideCrosshair, scaled, 640, 360);
    check(besideHandles.size() == 2 && besideHandles[0].corner.x == scaled.x + scaled.w
              && elementPoint(Anchor::BesideCrosshair, scaled).x == scaled.x,
          "beside the crosshair it grows away from it, by its two right corners");
    auto atEdge = scaleHandles(Anchor::TopLeft, Box{600, 330, 40, 30}, 640, 360);
    check(atEdge.size() == 1 && atEdge[0].box.x == 640 - handleSize && atEdge[0].box.y == 360 - handleSize,
          "a handle at the screen edge stays on the screen");
    check(grabs(cornerHandles[0], 106, 46) && !grabs(cornerHandles[0], 100, 40), "a handle is grabbed a little outside its square");
    Point anchorAt{10, 10}, handleAt{110, 50};
    check(dragScale(100, anchorAt, handleAt, {160, 50}) == 150, "dragging a handle away from the anchor enlarges");
    check(dragScale(100, anchorAt, handleAt, {62, 30}) == 50, "dragging toward the anchor shrinks, in steps");
    check(dragScale(100, anchorAt, handleAt, {1000, 50}) == hudScaleMax && dragScale(100, anchorAt, handleAt, {10, 10}) == 100,
          "a handle drag stays within the scale bounds and ignores a pointer on the anchor");
    check(dragScale(100, anchorAt, handleAt, {113, 51}) == 105, "the axis that moved more decides, rounded to the step");

    auto idle = idlePanel(100, 40, 640, 360);
    check(idle.x == 270 && idle.y == 128 && idle.w == 100, "the idle panel is centered above the crosshair");
    check(idlePanel(100, 40, 80, 30).x == 0 && idlePanel(100, 40, 80, 30).y == 0, "a tiny screen keeps the panel on it");
    Box tagged{100, 40, 200, 30};
    auto tag = nameTag(tagged, 40, 640, 360);
    check(tag.x == 99 && tag.y == 27 && tag.w == 40 && tag.h == nameTagHeight, "a name tag hangs above the left corner");
    check(nameTag(Box{100, 4, 60, 30}, 40, 640, 360).y == 36, "at the top of the screen the tag goes below");
    {
        // L-357: a box of 40 fixed units plus 0.6 per scale percent, anchored top left, dragged by its bottom right.
        auto boxAt = [](float scale) { float side = 40 + .6f * scale; return Box{0, 0, side, side}; };
        float scale = 100;
        Point anchor{0, 0}, handle{100, 100}, pointer{160, 160}; // the corner of the box at 200 %
        for (int frame = 0; frame < 40; ++frame) scale = followScale(scale, anchor, boxAt(scale), handle, pointer);
        check(scale == 200, "followed frame by frame, the handle's corner settles under the pointer");
        float still = followScale(scale, anchor, boxAt(scale), handle, {161, 161});
        check(still == scale, "a pointer a little past the corner does not move the scale");
    }
    {
        // L-342: the selected tag's name stays at the element's corner, the switch takes the far end.
        Box element{100, 100, 60, 30};
        auto left = splitTag(Box{99, 87, 62, 11}, element, 40);
        check(left.name.x == 99 && left.name.w == 40 && left.toggle.x == 139 && left.toggle.w == 22,
              "a tag from the left corner: name first, then the switch");
        auto right = splitTag(Box{99, 87, 62, 11}, Box{120, 100, 40, 30}, 40);
        check(right.name.x == 121 && right.toggle.x == 99 && right.toggle.w == 22,
              "a tag from the right corner: the switch first, the name at the corner");
    }
    auto second = nameTag(tagged, 40, 640, 360, {tag});
    check(second.x == 99 && second.y == 72, "a taken place sends the next tag below the box");
    auto third = nameTag(tagged, 40, 640, 360, {tag, second});
    check(third.x == 261 && third.y == 27, "then to the right corner");
    check(nameTag(Box{0, 100, 20, 10}, 40, 640, 360).x == 0, "a tag at the left edge stays on the screen");
    check(nameTag(Box{0, 100, 200, 30}, 40, 640, 360).x == 0, "an element flush with the left edge keeps its tag on the left");
    auto crowded = nameTag(tagged, 40, 640, 360, {tag, second, third, Box{261, 72, 40, 11}});
    check(crowded.x == 100 && crowded.y == 40, "with every place outside taken the tag goes inside the top edge, not on a tag (L-334)");
    auto full = nameTag(tagged, 40, 640, 360, {tag, second, third, Box{261, 72, 40, 11}, crowded, Box{100, 59, 40, 11}});
    check(full.x == 99 && full.y == 84, "with the inside taken too the tag stacks below the one already there");
    auto rightTag = nameTag(tagged, 40, 640, 360, {}, true);
    check(rightTag.x == 261 && rightTag.y == 27, "an element anchored on the right hangs its tag from the right corner");
    auto dashed = dashedFrame(Box{0, 0, 10, 5});
    check(dashed.size() == 6 && dashed[0].horizontal && dashed[0].length == 3 && !dashed[4].horizontal,
          "a dashed frame runs along all four edges");
    check(dashedFrame(Box{0, 0, 0, 5}).empty(), "an empty box has no frame");
}
