#include "ui/HudElement.h"
void check(bool, char const*);
void hudElementTests() {
    using namespace lamium::ui;
    check(defaultHudElement(HudElementId::Info).anchor == Anchor::TopLeft
          && defaultHudElement(HudElementId::Info).dx == hudInset && defaultHudElement(HudElementId::Info).dy == hudInset
          && defaultHudElement(HudElementId::Target).anchor == Anchor::TopCenter
          && defaultHudElement(HudElementId::Target).background == ElementBackground::Card
          && !defaultHudElement(HudElementId::Target).shadow
          && defaultHudElement(HudElementId::Status).anchor == Anchor::MiddleRight
          && defaultHudElement(HudElementId::Status).dy == -20
          && defaultHudElement(HudElementId::Toast).anchor == Anchor::BottomCenter
          && defaultHudElement(HudElementId::Toast).dy == -72
          && defaultHudElement(HudElementId::Toast).background == ElementBackground::Card,
          "element defaults match the demo");
    HudElement plain;
    auto at = [&](Anchor anchor) {
        HudElement element;
        element.anchor = anchor;
        return placeElement(800, 600, 100, 50, element);
    };
    check(at(Anchor::TopLeft).x == 0 && at(Anchor::TopLeft).y == 0, "top-left sits flush without an offset");
    check(at(Anchor::TopCenter).x == 350 && at(Anchor::TopCenter).y == 0, "top-center origin");
    check(at(Anchor::MiddleRight).x == 700 && at(Anchor::MiddleRight).y == 275, "middle-right origin");
    check(at(Anchor::BottomRight).x == 700 && at(Anchor::BottomRight).y == 550, "bottom-right sits flush");
    for (auto anchor : {Anchor::TopLeft, Anchor::TopCenter, Anchor::TopRight, Anchor::MiddleLeft, Anchor::Center,
                        Anchor::MiddleRight, Anchor::BottomLeft, Anchor::BottomCenter, Anchor::BottomRight}) {
        HudElement small, large;
        small.anchor = large.anchor = anchor;
        auto a = placeElement(800, 600, 100, 50, small);
        auto b = placeElement(800, 600, 200, 110, large);
        auto factors = anchorFactors(anchor);
        check(a.x + factors.x * 100 == b.x + factors.x * 200
              && a.y + factors.y * 50 == b.y + factors.y * 110,
              "the anchor point stays put when the element grows");
    }
    HudElement pushed;
    pushed.dx = 10000;
    pushed.dy = -10000;
    auto clamped = placeElement(800, 600, 100, 50, pushed);
    check(clamped.x == 700 && clamped.y == 8 - 50, "an inward offset clamps to the screen; one out past the held edge keeps 8 units on it (L-384)");
    HudElement right;
    right.anchor = Anchor::BottomRight;
    right.dx = 70;
    right.dy = -30;
    auto out = placeElement(800, 600, 100, 50, right);
    check(out.x == 770 && out.y == 520, "past the right edge it stays out; an inward offset stays in");
    right.dx = 500;
    check(placeElement(800, 600, 100, 50, right).x == 800 - 8, "however far out, 8 units stay on the screen");
    check(keepOnScreen(-200, 100, 800) == -92 && keepOnScreen(900, 100, 800) == 792 && keepOnScreen(10, 100, 800) == 10
              && keepOnScreen(-10, 4, 800) == 0,
          "past either edge all but 8 units may leave; an element smaller than that stays whole");
    HudElement centered;
    centered.anchor = Anchor::Center;
    centered.dx = -10000;
    check(placeElement(800, 600, 100, 50, centered).x == 0, "a centered element stays on the screen");
    check(placeElement(800, 600, 900, 700, plain).x == 0
          && placeElement(800, 600, 900, 700, plain).y == 0, "oversized elements pin to the origin");
    check(placeElement(0, 600, 100, 50, plain).x == 0 && placeElement(800, 600, -1, 50, plain).x == 0,
          "invalid geometry falls back to the origin");

    auto low = placeAt(plain, 10, 500, 100, 50, 800, 600);
    check(low.anchor == Anchor::BottomLeft, "a drop in the lower left third anchors bottom-left");
    auto back = placeElement(800, 600, 100, 50, low);
    check(back.x == 10 && back.y == 500, "a drop stays exactly where it was dropped");
    auto grown = placeElement(800, 600, 100, 80, low);
    check(grown.y + 80 == 550, "a bottom-anchored element grows upward");
    auto rounded = placeAt(plain, 356.6f, 275.4f, 100, 50, 800, 600);
    check(rounded.anchor == Anchor::Center && rounded.dx == 7 && rounded.dy == 0, "drop offsets round to whole units");
    check(anchorFor(0, 0, 10, 10, 800, 600) == Anchor::TopLeft
          && anchorFor(789, 589, 10, 10, 800, 600) == Anchor::BottomRight
          && anchorFor(395, 295, 10, 10, 800, 600) == Anchor::Center, "small drops anchor to the nearest edge or the center");
    check(anchorFor(8, 8, 120, 260, 800, 450) == Anchor::TopLeft,
          "a tall element near the top anchors to the top even with its center in the middle third");
    check(anchorFor(8, 100, 120, 250, 800, 450) == Anchor::MiddleLeft,
          "an element with similar gaps above and below is vertically centered");
    check(anchorFor(300, 8, 200, 40, 800, 450) == Anchor::TopCenter, "a horizontally centered element stays centered");

    auto corner = snapTo(plain, Anchor::BottomRight);
    auto snapped = placeElement(800, 600, 100, 50, corner);
    check(snapped.x == 700 - hudInset && snapped.y == 550 - hudInset, "snap-to keeps the inset from both edges");
    auto middle = snapTo(plain, Anchor::TopCenter);
    check(middle.dx == 0 && middle.dy == hudInset, "centered snap positions keep no horizontal offset");

    check(magnet(1, 100, 800).position == 0 && magnet(1, 100, 800).line == 0.f, "near the edge snaps flush");
    check(magnet(5, 100, 800).position == hudInset && magnet(5, 100, 800).line == hudInset,
          "near the inset snaps to the inset");
    check(magnet(697, 100, 800).position == 700 - hudInset, "the far inset snaps too");
    check(magnet(351, 100, 800).position == 350 && magnet(351, 100, 800).line == 400.f, "the center line snaps");
    check(!magnet(200, 100, 800).line && magnet(200, 100, 800).position == 200, "free space does not snap");
    check(scaledExtent(100, 100) == 100 && scaledExtent(100, 10) == 25 && scaledExtent(100, 800) == 400,
          "scale clamps to its bounds");
    check(stepHudScale(100, 1) == 105 && stepHudScale(100, -1) == 95, "a scale step is five percent");
    check(stepHudScale(123, 1) == 125 && stepHudScale(123, -1) == 120, "a typed scale steps to the next multiple");
    check(stepHudScale(400, 1) == 400 && stepHudScale(25, -1) == 25 && hudScaleMin == 25 && hudScaleMax == 400,
          "scale steps stop at the bounds, 25-400 % (L-384)");
    check(hudConditional(HudElementId::Target) && hudConditional(HudElementId::PlayerList)
          && !hudConditional(HudElementId::Info) && !hudConditional(HudElementId::Chat),
          "only elements that appear by situation are shown as frames");
    // The container view keeps its gap to the crosshair at any size and screen until it is moved (L-501).
    {
        auto beside = defaultHudElement(HudElementId::Container);
        for (auto [w, h] : {std::pair{480.f, 270.f}, {640.f, 360.f}})
            for (float scale : {1.f, 1.25f}) {
                auto at = placeElement(w, h, 176 * scale, 136 * scale, beside);
                check(at.x == w / 2 + 12 && at.y == (h - 136 * scale) / 2, "it stays right of the crosshair");
            }
        auto wide = placeElement(480, 270, 264, 204, beside);
        check(wide.x == 480 - 264, "one too wide for its place stays on the screen");
        auto dropped = placeAt(beside, 4, 60, 176, 136, 480, 270);
        check(dropped.anchor == Anchor::MiddleLeft && placeElement(480, 270, 176, 136, dropped).x == 4,
              "a drop holds it by the nearest edge, as any element");
        check(snapTo(beside, Anchor::TopLeft).anchor == Anchor::TopLeft, "a snap leaves the crosshair");
    }
}
