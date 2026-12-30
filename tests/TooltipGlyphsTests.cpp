#include "features/inspection/TooltipGlyphs.h"
#include <string>
void check(bool, char const*);
void tooltipGlyphsTests() {
    using namespace lamium::inspection::tooltip;
    check(glyphLine(0).empty() && glyphLine(3) == "\n" + std::string(glyph) + std::string(glyph) + std::string(glyph),
          "the glyph line starts its own line");
    auto run = findGlyphRun("Bread" + glyphLine(3));
    check(run && run->line == 1 && run->count == 3, "the glyph line follows the name");
    auto longer = findGlyphRun("Golden Carrot\n§7Durability: 1 / 2\nlore" + glyphLine(7));
    check(longer && longer->line == 3 && longer->count == 7, "lines above the glyphs are counted");
    check(!findGlyphRun("Bread"), "no glyph line, nothing to paint");
    check(!findGlyphRun("Named " + std::string(glyph)), "a glyph inside the name is not Lamium's line");
    auto above = findGlyphRun("Bread\nlore" + glyphLine(2) + "\nminecraft:bread\nTags: a");
    check(above && above->line == 2 && above->count == 2, "Lamium's other lines may follow the glyph line");
    check(!findGlyphRun("Bread\nlore " + std::string(glyph) + "\nmore"), "a line with anything but glyphs is not ours");
    check(!findGlyphRun(std::string(glyph)), "a lone glyph without a line break is not ours");
    check(placeholders(0) == 0 && placeholders(1) == 3 && placeholders(3) == 7 && placeholders(7) == 15,
          "enough 4-unit blanks for icons 8 apart and 9 wide");
    check(gridRows == 6 && gridGlyphs(4) == 41 && gridGlyphs(6) == 27 && gridGlyphs(0) == 0,
          "the grid's room: 6 lines of 10, 162 units of 4-unit glyphs");
    std::string const code = std::string(section) + "r";
    check(glyphCount(code + code + std::string(glyph) + code) == 1 && glyphCount(code) == 0 && glyphCount(code + "x") == 0,
          "formatting codes around a glyph row draw nothing");
    auto coded = findGridBlock("Box\n" + code + "lore" + gridLines(41) + code + code + "\n" + code + "minecraft:shulker_box");
    check(coded && coded->line == 2 && coded->count == 41,
          "the codes the game adds after the hover text's last row leave the block whole (seen 2026-12-09)");
    std::string const grid = gridLines(41);
    auto block = findGridBlock("Shulker Box\n§7lore" + grid + "\n§8minecraft:shulker_box");
    check(block && block->line == 2 && block->count == 41, "the grid's block starts under the game's lines");
    check(!findGridBlock("Bread" + glyphLine(3)), "a food line is not a grid");
    check(!findGridBlock("Box" + glyphLine(41) + glyphLine(41) + glyphLine(40) + gridLines(0)), "rows of other widths are not a grid");
    auto const room = resized(100, 50, 59, 18, 79.5f, 2, 400, 300);
    check(room.w == 90 && room.h == 38 && room.dx == 0 && room.dy == 0, "a longer added line widens the box around it, in place");
    check(resized(100, 50, 90, 18, 50, 1, 400, 300).w == 90, "a shorter added line leaves the box as wide as the game's");
    auto const edge = resized(340, 280, 59, 18, 80, 2, 400, 300);
    check(edge.dx == -30 && edge.dy == -18, "a box grown past the screen's edges is moved back onto it");
    auto const wide = resized(10, 5, 59, 18, 500, 40, 400, 300);
    check(wide.dx == -10 && wide.dy == -5, "a box larger than the screen starts at its edge");
    check(withoutGridBlock("Shulker Box" + grid + "\n§8minecraft:shulker_box") == "Shulker Box\n§8minecraft:shulker_box"
              && withoutGridBlock("Box" + grid) == "Box" && withoutGridBlock("Bread\nx") == "Bread\nx",
          "a tooltip Lamium writes itself leaves the grid's room out");
    check(describeLines("Box\n\xC2\xA7" "7a " + std::string(glyph) + glyphLine(2)) == "3b Box | 8b \\xc2\\xa77a * | g2"
              && describeLines("a\nb\nc", 2) == "1b a | 1b b" && describeLines("x" + glyphLine(1) + code) == "1b x | g1+3b",
          "the log's view of a text's lines");
}
