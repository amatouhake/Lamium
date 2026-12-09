// Focused checks for the pure layout math used by the preview overlay.
// Built with `xmake build LamiumTests`, run with `xmake run LamiumTests`.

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

} // namespace

int runPreviewLayoutTests() {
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

