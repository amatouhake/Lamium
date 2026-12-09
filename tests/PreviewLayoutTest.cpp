// Focused checks for the pure layout math used by the preview overlay.
// Built with `xmake build LamiumTests`, run with `xmake run LamiumTests`.

#include "features/inspection/render/BundleBox.h"
#include "features/inspection/render/PreviewLayout.h"

#include <cmath>
#include <cstdio>

using lamium::inspection::render::PreviewLayout;
using lamium::inspection::render::Rect;
using lamium::inspection::render::onPixel;

namespace {

int gFailures = 0;

bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

void check(bool ok, char const* what, int line) {
    if (!ok) {
        ++gFailures;
        std::printf("FAIL (line %d): %s\n", line, what);
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)
#define CHECK_RECT(rect, ex0, ey0, ex1, ey1)                                                                           \
    check(                                                                                                             \
        near((rect).x0, (ex0)) && near((rect).y0, (ey0)) && near((rect).x1, (ex1)) && near((rect).y1, (ey1)),          \
        #rect " == {" #ex0 ", " #ey0 ", " #ex1 ", " #ey1 "}",                                                          \
        __LINE__                                                                                                       \
    )

void testFrameSize() {
    CHECK(near(PreviewLayout::frameWidth(9), 9 * 18.0f + 8.0f));
    CHECK(near(PreviewLayout::frameHeight(3), 3 * 18.0f + 8.0f));
}

void testAnchorsAboveRightWhenThereIsRoom() {
    auto const layout = PreviewLayout::anchored(9, 3, 100.0f, 200.0f, 400.0f, 300.0f);
    // 8 units right of the pointer, and 8 units above it (bottom edge at 192).
    CHECK_RECT(layout.frame, 108.0f, 130.0f, 278.0f, 192.0f);
}

void testFallsBelowWhenNoRoomAbove() {
    auto const layout = PreviewLayout::anchored(9, 3, 100.0f, 30.0f, 400.0f, 300.0f);
    CHECK_RECT(layout.frame, 108.0f, 38.0f, 278.0f, 100.0f);
}

void testFlipsToLeftOfPointerNearRightEdge() {
    auto const layout = PreviewLayout::anchored(9, 3, 390.0f, 200.0f, 400.0f, 300.0f);
    // Right edge of the frame sits 8 units left of the pointer; pointer stays outside.
    CHECK(near(layout.frame.x1, 382.0f));
    CHECK(near(layout.frame.x0, 212.0f));
}

void testStaysRightWhenItJustFits() {
    auto const layout = PreviewLayout::anchored(9, 3, 222.0f, 200.0f, 400.0f, 300.0f);
    CHECK_RECT(layout.frame, 230.0f, 130.0f, 400.0f, 192.0f);
}

void testClampsOnlyWhenNeitherSideFits() {
    // Screen too narrow for the frame on either side of the pointer.
    auto const layout = PreviewLayout::anchored(9, 3, 50.0f, 200.0f, 100.0f, 300.0f);
    CHECK(near(layout.frame.x0, 0.0f));
    CHECK(near(layout.frame.x1, 170.0f));
}

void testFlipsLeftWhenPointerIsAtTheVeryRightEdge() {
    auto const layout = PreviewLayout::anchored(9, 3, 640.0f, 100.0f, 640.0f, 337.0f);
    CHECK(near(layout.frame.x1, 632.0f));
    CHECK(layout.frame.x0 >= 0.0f);
}

void testClampsToBottomEdge() {
    // No room above, and placing below would overflow: pin to the bottom.
    auto const layout = PreviewLayout::anchored(9, 3, 100.0f, 50.0f, 400.0f, 100.0f);
    CHECK(near(layout.frame.y1, 100.0f));
    CHECK(near(layout.frame.y0, 38.0f));
}

void testCellsFollowRowMajorSlotOrder() {
    auto const  layout = PreviewLayout::anchored(9, 3, 0.0f, 300.0f, 1000.0f, 1000.0f);
    float const x0     = layout.frame.x0 + PreviewLayout::kPadding;
    float const y0     = layout.frame.y0 + PreviewLayout::kPadding;

    CHECK_RECT(layout.cell(0), x0, y0, x0 + 18.0f, y0 + 18.0f);
    CHECK_RECT(layout.cell(10), x0 + 18.0f, y0 + 18.0f, x0 + 36.0f, y0 + 36.0f); // row 1, column 1
    CHECK_RECT(layout.cell(26), x0 + 8 * 18.0f, y0 + 2 * 18.0f, x0 + 9 * 18.0f, y0 + 3 * 18.0f);

    // The grid exactly fills the frame minus padding.
    CHECK(near(layout.cell(26).x1 + PreviewLayout::kPadding, layout.frame.x1));
    CHECK(near(layout.cell(26).y1 + PreviewLayout::kPadding, layout.frame.y1));
}

void testIconIsCentredInCell() {
    auto const layout = PreviewLayout::anchored(9, 3, 0.0f, 300.0f, 1000.0f, 1000.0f);
    Rect const cell   = layout.cell(5);
    Rect const icon   = layout.icon(5);
    CHECK(near(icon.width(), 16.0f));
    CHECK(near(icon.height(), 16.0f));
    CHECK(near(icon.x0 - cell.x0, 1.0f));
    CHECK(near(icon.y0 - cell.y0, 1.0f));
    CHECK(near(cell.x1 - icon.x1, 1.0f));
    CHECK(near(cell.y1 - icon.y1, 1.0f));
}

void testMovesClearOfHoverText() {
    // Frame 108..278 x 130..192 (pointer 100, 200); hover text reaches up to y 189.
    auto const layout = PreviewLayout::anchored(9, 3, 100.0f, 200.0f, 400.0f, 300.0f);
    auto const moved  = layout.clearOf(Rect{104.0f, 189.0f, 200.0f, 215.0f}, 2.0f, 300.0f);
    CHECK_RECT(moved.frame, 108.0f, 125.0f, 278.0f, 187.0f);
    // Not overlapping: unchanged.
    auto const apart = layout.clearOf(Rect{104.0f, 195.0f, 200.0f, 215.0f}, 2.0f, 300.0f);
    CHECK(apart.frame == layout.frame);
    // Beside it horizontally: unchanged.
    auto const beside = layout.clearOf(Rect{280.0f, 150.0f, 350.0f, 215.0f}, 2.0f, 300.0f);
    CHECK(beside.frame == layout.frame);
    // No room above: below the hover text.
    auto const low = PreviewLayout::anchored(9, 3, 100.0f, 80.0f, 400.0f, 300.0f);
    auto const under = low.clearOf(Rect{104.0f, 60.0f, 200.0f, 95.0f}, 2.0f, 300.0f);
    CHECK_RECT(under.frame, 108.0f, 97.0f, 278.0f, 159.0f);
    // Attached: right above a box drawn below the pointer.
    auto const attached = layout.clearOf(Rect{104.0f, 211.0f, 200.0f, 270.0f}, 2.0f, 300.0f, true);
    CHECK_RECT(attached.frame, 108.0f, 147.0f, 278.0f, 209.0f);
}

void testSnapsToWholeUnits() {
    auto const layout = PreviewLayout::anchored(9, 3, 330.6667f, 240.0f, 640.0f, 360.0f).snapped();
    CHECK_RECT(layout.frame, 339.0f, 170.0f, 509.0f, 232.0f);
}

void testOnPixel() {
    CHECK(onPixel(100.4f, 3.0) == static_cast<float>(301.0 / 3.0));
    CHECK(onPixel(100.4f, 2.0) == 100.5f);
    CHECK(onPixel(100.4f, 1.0) == 100.0f);
    CHECK(onPixel(100.6f, 0.0) == 101.0f);
}

// The game's panel as logged: 13 stacks in 3 rows of 4, 8 shown, "+5" last; the chosen index went 3 to 10.
void testBundleBox() {
    namespace box = lamium::inspection::render::bundle_box;
    CHECK(box::chosenStack(3, 3, 4, 8, 5) == 0 && box::chosenStack(10, 3, 4, 8, 5) == 7 && !box::chosenStack(11, 3, 4, 8, 5)
          && !box::chosenStack(2, 3, 4, 8, 5));
    CHECK(box::chosenStack(1, 3, 4, 10, 9) == 0 && box::chosenStack(10, 3, 4, 10, 9) == 9);
    CHECK(box::chosenStack(0, 3, 4, 12, 0) == 0 && box::chosenStack(11, 3, 4, 12, 0) == 11 && !box::chosenStack(1, 0, 4, 0, 0));
    CHECK(box::chosenStack(3, 1, 4, 1, 0) == 0 && box::chosenStack(0, 1, 4, 1, 0) == 0 && !box::chosenStack(1, 1, 4, 1, 0));
    CHECK((box::shapeFor(0) == box::Shape{4, 0}) && (box::shapeFor(3) == box::Shape{4, 1}) && (box::shapeFor(13) == box::Shape{4, 4})
          && (box::shapeFor(19) == box::Shape{5, 4}) && (box::shapeFor(64) == box::Shape{8, 8}));
    // 12 stacks: the panel's 90x103 at the pointer + (10, 10), cells 20 apart from (6, 19), the bar at (7, 84).
    auto const twelve = box::place(12, std::nullopt, 404.f, 240.f, 640.f, 360.f);
    CHECK_RECT(twelve.frame, 414.f, 250.f, 504.f, 353.f);
    CHECK_RECT(twelve.cellOf(0), 420.f, 269.f, 438.f, 287.f);
    CHECK_RECT(twelve.cellOf(11), 480.f, 309.f, 498.f, 327.f);
    CHECK_RECT(twelve.bar(), 421.f, 334.f, 497.f, 346.f);
    CHECK_RECT(twelve.nameLine(), 419.f, 255.f, 496.f, 268.f);
    CHECK(!twelve.nameBox);
    // Fewer stacks than cells: filled from the top left, the empty cells last (the game's panel has them first).
    auto const two = box::place(2, 117.f, 404.f, 240.f, 640.f, 360.f);
    CHECK_RECT(two.cellOf(0), 420.f, 269.f, 438.f, 287.f);
    CHECK_RECT(two.cellOf(1), 440.f, 269.f, 458.f, 287.f);
    auto const nineteen = box::place(19, std::nullopt, 0.f, 0.f, 640.f, 360.f);
    CHECK_RECT(nineteen.cellOf(5), 16.f, 49.f, 34.f, 67.f);
    CHECK_RECT(nineteen.cellOf(18), 76.f, 89.f, 94.f, 107.f);
    CHECK_RECT(*two.nameBox, 396.f, 229.f, 521.f, 250.f);
    // An empty bundle: no rows, the bar right under the name line (90x43).
    auto const empty = box::place(0, std::nullopt, 10.f, 10.f, 640.f, 360.f);
    CHECK_RECT(empty.frame, 20.f, 20.f, 110.f, 63.f);
    CHECK_RECT(empty.bar(), 27.f, 44.f, 103.f, 56.f);
    // At the right and bottom edges it goes to the pointer's left and above it.
    auto const corner = box::place(12, std::nullopt, 600.f, 340.f, 640.f, 360.f);
    CHECK_RECT(corner.frame, 500.f, 227.f, 590.f, 330.f);
    // The name box keeps on the screen: near the top the box goes down, near the left the name box shifts.
    auto const top = box::place(2, 117.f, 0.f, 0.f, 640.f, 360.f);
    CHECK(near(top.frame.y0, 21.f) && near(top.nameBox->x0, 0.f) && near(top.nameBox->y0, 0.f));
    CHECK(near(box::fullness(0), 0.f) && near(box::fullness(16), .25f) && near(box::fullness(64), 1.f) && near(box::fullness(80), 1.f));
}

} // namespace

int runPreviewLayoutTests() {
    testBundleBox();
    testOnPixel();
    testSnapsToWholeUnits();
    testMovesClearOfHoverText();
    testFrameSize();
    testAnchorsAboveRightWhenThereIsRoom();
    testFallsBelowWhenNoRoomAbove();
    testFlipsToLeftOfPointerNearRightEdge();
    testStaysRightWhenItJustFits();
    testClampsOnlyWhenNeitherSideFits();
    testFlipsLeftWhenPointerIsAtTheVeryRightEdge();
    testClampsToBottomEdge();
    testCellsFollowRowMajorSlotOrder();
    testIconIsCentredInCell();
    if (gFailures == 0) {
        std::printf("PreviewLayout tests: all passed\n");
    } else {
        std::printf("PreviewLayout tests: %d failure(s)\n", gFailures);
    }
    return gFailures;
}

