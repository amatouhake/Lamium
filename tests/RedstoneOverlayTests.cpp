#include "overlay/RedstoneOverlay.h"
#include "settings/SettingsStore.h"
#include <algorithm>
#include <stdexcept>
void check(bool, char const*);
void redstoneOverlayTests() {
    using namespace lamium::overlay;
    auto markers = sampleRedstoneBox({-2, 63, -1}, {-1, 64, 0}, [](Cell cell) -> std::optional<int> {
        if (cell.x == -2 && cell.y == 64) return 0;
        if (cell.x == -1 && cell.z == 0) return 15;
        if (cell.y == 63 && cell.z == -1) return 16; // not a dust power
        return {};
    });
    check(markers.size() == 4, "dust cells are kept, cells without dust and impossible powers are not");
    for (auto const& marker : markers) check(marker.power <= 15, "a marker carries a power from 0 to 15");
    check(std::find(markers.begin(), markers.end(), RedstoneMarker{{-2, 64, -1}, 0}) != markers.end(),
          "unpowered dust is a marker with power 0");
    bool rejected = false;
    try { sampleRedstoneBox({0, 0, 0}, {200, 0, 0}, [](Cell) -> std::optional<int> { throw std::runtime_error("must not run"); }); }
    catch (std::invalid_argument const&) { rejected = true; }
    check(rejected, "a box wider than a chunk column is refused before sampling");
    for (unsigned power = 0; power <= 15; ++power) {
        std::vector<Quad> quads;
        appendRedstoneQuads(quads, {{-1, -64, -16}, power}, Facing::East);
        check(!quads.empty(), "every power has a digit");
        for (auto const& quad : quads)
            for (auto p : quad.corners)
                check(p.x > -1 && p.x < 0 && p.z > -16 && p.z < -15 && p.y - -64 > 1.0 / 16 && p.y < -63.9,
                      "dust digits stay in their cell, above a sixteenth of a block (the dust)");
        std::vector<Line> lines;
        appendRedstoneLines(lines, {{0, 0, 0}, power}, Facing::North);
        check(!lines.empty() && lines.front().from.y > redstoneDigitLift, "line digits sit above the filled ones");
    }
    {
        auto zero = redstoneTint(0, .8f), one = redstoneTint(1, .8f);
        check(zero.a == one.a && zero.a > 0, "zero is drawn at full ink, not hidden or fainter");
        check(zero.r < one.r && zero.r == zero.g && zero.g == zero.b, "zero is a grey, darker than the powered digits' white");
    }

    using lamium::decodeSettings;
    auto const plain = decodeSettings("{}");
    check(!plain.overlays.redstone && plain.overlays.redstoneRange == 16, "the redstone overlay starts off at 16 blocks");
    auto const kept = decodeSettings(R"({"overlays":{"redstone":true,"redstoneRange":40}})");
    check(kept.overlays.redstone && kept.overlays.redstoneRange == 40, "the redstone overlay's switch and range load");
    check(decodeSettings(R"({"overlays":{"redstoneRange":400}})").overlays.redstoneRange == 64,
          "a saved range is held to 64");
}
