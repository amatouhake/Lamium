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
    check(roomGlyphs(4, 40) == 40 && roomGlyphs(4, 99) == 41 && roomGlyphs(4, 39) == 39 && roomGlyphs(4, 38) == 0
              && roomGlyphs(0, 40) == 0,
          "rows as wide as the game lets them be, while the grid still fits in the tooltip's padding");
    std::string wrapped = "Box";
    for (int row = 0; row < gridRows; ++row) wrapped += glyphLine(38) + glyphLine(3);
    check(wrappedGlyphRows(wrapped) == 38 && !findGridBlock(wrapped) && wrappedGlyphRows("Box" + gridLines(40)) == 0
              && wrappedGlyphRows("Bread" + glyphLine(3)) == 0,
          "a block the game wrapped gives the widest row it kept");
    std::string const grid = gridLines(41);
    auto block = findGridBlock("Shulker Box\n§7lore" + grid + "\n§8minecraft:shulker_box");
    check(block && block->line == 2 && block->count == 41, "the grid's block starts under the game's lines");
    check(!findGridBlock("Bread" + glyphLine(3)), "a food line is not a grid");
    check(!findGridBlock("Box" + glyphLine(41) + glyphLine(41) + glyphLine(40) + gridLines(0)), "rows of other widths are not a grid");
    check(withoutGridBlock("Shulker Box" + grid + "\n§8minecraft:shulker_box") == "Shulker Box\n§8minecraft:shulker_box"
              && withoutGridBlock("Box" + grid) == "Box" && withoutGridBlock("Bread\nx") == "Bread\nx",
          "a tooltip Lamium writes itself leaves the grid's room out");
    check(describeLines("Box\n\xC2\xA7" "7a " + std::string(glyph) + glyphLine(2)) == "3b Box | 8b \\xc2\\xa77a * | g2"
              && describeLines("a\nb\nc", 2) == "1b a | 1b b",
          "the log's view of a text's lines");
}
