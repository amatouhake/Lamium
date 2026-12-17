#include "overlay/LightBeam.h"
#include <cmath>
void check(bool, char const*);
void lightBeamTests() {
    using namespace lamium::overlay;
    check(beam::widthAt(5, .002) == beam::width, "a near column is one block wide");
    check(std::abs(beam::widthAt(1000, .002) - 4) < 1e-9, "a far column is never thinner than two pixels");
    check(beam::widthAt(100, 0) == beam::width && beam::widthAt(NAN, .002) == beam::width,
          "an unknown pixel size or distance keeps the block width");

    beam::Column column{10.5, -3.5, 64, 1, .5f, 0, 1, 40};
    Point eye{10.5, 70, 20};
    auto quads = beam::columnQuads(column, 320, eye, 1);
    check(quads.size() == 9, "two bright edges and a faint middle, each fading in, solid and fading out");
    double lowest = 1e9, highest = -1e9, minX = 1e9, maxX = -1e9;
    for (auto const& quad : quads) {
        for (auto p : quad.corners) {
            lowest = std::min(lowest, p.y), highest = std::max(highest, p.y);
            minX = std::min(minX, p.x), maxX = std::max(maxX, p.x);
            check(std::abs(p.z - column.z) < 1e-9, "seen along z, the strip lies across x, square to the eye");
        }
    }
    check(lowest == 64 && highest == 320, "the column runs from the waypoint's Y to the build limit");
    check(std::abs(minX - 10) < 1e-9 && std::abs(maxX - 11) < 1e-9, "it is centered on the block, as wide as asked");
    int bottomFading = 0, topFading = 0, solid = 0;
    for (auto const& quad : quads) {
        if (quad.alpha[0] == 0 && quad.alpha[1] == 0) {
            ++bottomFading;
            check(quad.corners[0].y == 64 && quad.corners[2].y == 64 + beam::bottomFadeBlocks,
                  "the bottom part fades in from nothing");
        } else if (quad.alpha[2] == 0 && quad.alpha[3] == 0) {
            ++topFading;
            check(quad.corners[0].y == 320 - beam::fadeBlocks && quad.corners[2].y == 320, "the top part fades out to nothing");
        } else {
            ++solid;
            check(quad.alpha[0] == quad.alpha[2], "the middle is even");
            check(quad.corners[0].y == 64 + beam::bottomFadeBlocks && quad.corners[2].y == 320 - beam::fadeBlocks,
                  "the middle joins the fades");
        }
        float const full = quad.alpha[0] == 0 ? quad.alpha[2] : quad.alpha[0];
        check(full == beam::faceAlpha || full == beam::edgeAlpha, "faces and edges have their own strength");
    }
    check(bottomFading == 3 && topFading == 3 && solid == 3, "each strip fades in, stays even and fades out");
    check(quads[1].alpha[0] == beam::edgeAlpha && quads[4].alpha[0] == beam::faceAlpha && quads[7].alpha[0] == beam::edgeAlpha,
          "the edges are brighter than the middle");

    beam::Column quiet = column;
    quiet.strength = beam::quietShare;
    check(beam::columnQuads(quiet, 320, eye, 1)[4].alpha[0] == beam::faceAlpha * beam::quietShare,
          "temporary waypoints are fainter");
    auto shortColumn = beam::columnQuads({0.5, 0.5, 300, 1, 1, 1, 1, 0}, 320, {0, 310, 10}, 1);
    check(shortColumn.size() == 9 && shortColumn[0].corners[2].y == 308 && shortColumn[1].corners[2].y == 310,
          "a short column's fades share its height");
    check(beam::columnQuads({0.5, 0.5, 320, 1, 1, 1, 1, 0}, 320, eye, 1).empty()
              && beam::columnQuads({0.5, 0.5, 400, 1, 1, 1, 1, 0}, 320, eye, 1).empty(),
          "nothing at or above the build limit");
    check(beam::columnQuads({NAN, 0, 64, 1, 1, 1, 1, 0}, 320, eye, 1).empty()
              && beam::columnQuads(column, 320, {NAN, 0, 0}, 1).empty() && beam::columnQuads(column, 320, eye, 0).empty(),
          "nothing for an unknown place, eye or width");
    auto above = beam::columnQuads({0.5, 0.5, 64, 1, 1, 1, 1, 0}, 320, {0.5, 100, 0.5}, 1);
    check(above.size() == 9 && finite(above[0].corners[0]), "a column straight below the eye is still drawn");

    std::vector<beam::Column> many;
    for (int i = 0; i < 200; ++i) many.push_back({0, 0, 0, 1, 1, 1, 1, double(200 - i)});
    beam::keepNearest(many);
    check(many.size() == beam::maxBeams && many.front().distance == 1 && many.back().distance == double(beam::maxBeams),
          "only the nearest columns are drawn, nearest first");
}
