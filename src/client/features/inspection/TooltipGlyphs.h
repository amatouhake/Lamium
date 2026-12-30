#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace lamium::inspection::tooltip {
// Food values inside the vanilla item tooltip (BACKLOG L-92). The tooltip
// text ends with a line of blank U+E0FF (":nbsp:") glyphs that reserves the
// room; the game draws the whole tooltip text in one font call, and Lamium
// paints the hunger-bar icons there. The food glyph U+E100 faces the other
// way from the hunger icons, so it cannot be painted over. Pure: the
// placeholder line and where it sits in that text.
inline constexpr std::string_view glyph = "\xEE\x83\xBF"; // U+E0FF
// Line height in GUI units, measured on 2026-10-02.
inline constexpr float lineHeight = 10;

// The blank glyph is 4 units wide (measured 2026-10-02); icons sit 8 apart
// and are 9 wide, so n icons need 8n + 1 units of room.
inline constexpr int placeholderWidth = 4;
inline constexpr int placeholders(int icons) {
    return icons <= 0 ? 0 : (8 * icons + 1 + placeholderWidth - 1) / placeholderWidth;
}
inline std::string glyphLine(int count) {
    std::string line;
    if (count <= 0) return line;
    line = "\n";
    for (int i = 0; i < count; ++i) line += glyph;
    return line;
}
// The glyphs start their own line, so they sit at the left edge of it.
struct GlyphRun {
    int line = 0; // Line index from the top of the text
    int count = 0;
};
// Formatting codes ("§" and one character) draw nothing, and the game adds some after a hover text's last line
// (2026-12-09: the grid's last row came back 6 bytes longer); a row is read without those at either end.
inline constexpr std::string_view section = "\xC2\xA7";
inline std::string_view withoutCodes(std::string_view row) {
    while (row.size() >= 3 && row.starts_with(section)) row.remove_prefix(3);
    while (row.size() >= 3 && row.substr(row.size() - 3, 2) == section) row.remove_suffix(3);
    return row;
}
// How many glyphs a row is made of, 0 for a row with anything else.
inline int glyphCount(std::string_view row) {
    row = withoutCodes(row);
    if (row.empty() || row.size() % glyph.size() != 0) return 0;
    for (size_t i = 0; i < row.size(); i += glyph.size())
        if (row.substr(i, glyph.size()) != glyph) return 0;
    return static_cast<int>(row.size() / glyph.size());
}
// The last line made of glyphs alone, below the first: only Lamium's own
// line counts, never a glyph a name or lore happens to contain. Lamium's
// other lines may follow it.
inline std::optional<GlyphRun> findGlyphRun(std::string_view text) {
    std::optional<GlyphRun> found;
    int line = 0;
    for (size_t start = 0; start <= text.size(); ++line) {
        auto const stop = std::min(text.find('\n', start), text.size());
        if (int const count = line > 0 ? glyphCount(text.substr(start, stop - start)) : 0) found = GlyphRun{line, count};
        start = stop + 1;
    }
    return found;
}

// A shulker box's contents inside the tooltip (L-463): rows of the same
// glyphs as wide and as tall as its 9 x 3 grid of 18-unit cells, which the
// painter draws over them. A food line is one row, so the two never mix.
inline constexpr float gridWidth = 9 * 18, gridHeight = 3 * 18;
inline constexpr int gridRows = static_cast<int>((gridHeight + lineHeight - 1) / lineHeight);
// Glyphs per row for a glyph `width` units wide (measured from the font,
// 4 by default); none for a width that cannot be right.
inline constexpr int gridGlyphs(float width) {
    if (!(width >= 1 && width <= 16)) return 0;
    int const whole = static_cast<int>(gridWidth / width);
    return whole * width < gridWidth ? whole + 1 : whole;
}
// A text's lines for the log when no grid block is found in it: a glyph row as "g<count>" (and the bytes of codes
// around it), any other line as its byte length, its start and its last bytes, with the glyph as '*' and other
// bytes outside ASCII escaped.
inline std::string describeLines(std::string_view text, int maxLines = 40) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    int line = 0;
    for (size_t start = 0; start <= text.size() && line < maxLines; ++line) {
        auto const stop = std::min(text.find('\n', start), text.size());
        auto const row = text.substr(start, stop - start);
        if (line > 0) out += " | ";
        if (int const count = glyphCount(row)) {
            out += "g" + std::to_string(count);
            if (size_t const codes = row.size() - withoutCodes(row).size()) out += "+" + std::to_string(codes) + "b";
        } else {
            auto show = [&](size_t from, size_t limit) {
                std::string shown;
                for (size_t i = from; i < row.size() && shown.size() < limit;) {
                    if (row.substr(i, glyph.size()) == glyph) shown += '*', i += glyph.size();
                    else {
                        auto const c = static_cast<unsigned char>(row[i++]);
                        if (c >= 0x20 && c < 0x7f) shown += static_cast<char>(c);
                        else shown += std::string("\\x") + hex[c >> 4] + hex[c & 15];
                    }
                }
                return shown;
            };
            out += std::to_string(row.size()) + "b " + show(0, 24);
            if (row.size() > 24) out += " ... " + show(row.size() - 6, 24);
        }
        start = stop + 1;
    }
    return out;
}
inline std::string gridLines(int glyphs) {
    std::string lines;
    if (glyphs <= 0) return lines;
    for (int row = 0; row < gridRows; ++row) lines += glyphLine(glyphs);
    return lines;
}
// The tooltip's box with lines added to its text (L-516), from the box the game made for its own: wide enough for
// the widest added line with the game's room on each side, never narrower than the game's. The game's own lines are
// not measured again: it gives Japanese text less width than Lamium does. A box that would now pass the screen's
// right or lower edge is moved back by dx, dy (never past the left or upper one).
inline constexpr float sideRoom = 5; // vanilla_frame::tooltipTextLeft
struct Resized { float w = 0, h = 0, dx = 0, dy = 0; };
inline Resized resized(float x, float y, float w, float h, float addedTextW, int addedLines, float screenW, float screenH) {
    Resized out{std::max(w, std::ceil(addedTextW) + 2 * sideRoom), h + lineHeight * static_cast<float>(addedLines)};
    auto back = [](float at, float size, float screen) { return std::max(std::min(0.f, screen - (at + size)), std::min(0.f, -at)); };
    out.dx = back(x, out.w, screenW), out.dy = back(y, out.h, screenH);
    return out;
}
// The first `gridRows` lines in a row below the first made of glyphs alone,
// as many in each.
inline std::optional<GlyphRun> findGridBlock(std::string_view text) {
    int line = 0, runStart = 0, runCount = 0, runLength = 0;
    for (size_t start = 0; start <= text.size(); ++line) {
        auto const stop = std::min(text.find('\n', start), text.size());
        int const count = line > 0 ? glyphCount(text.substr(start, stop - start)) : 0;
        if (count && count == runCount) ++runLength;
        else runStart = line, runCount = count, runLength = count ? 1 : 0;
        if (runLength == gridRows) return GlyphRun{runStart, runCount};
        start = stop + 1;
    }
    return std::nullopt;
}
// The text without that block, for a tooltip Lamium writes itself.
inline std::string withoutGridBlock(std::string_view text) {
    auto const block = findGridBlock(text);
    if (!block) return std::string(text);
    std::string out;
    int line = 0;
    for (size_t start = 0; start <= text.size(); ++line) {
        auto const stop = std::min(text.find('\n', start), text.size());
        if (line < block->line || line >= block->line + gridRows) {
            if (line > 0) out += '\n'; // the block is never the first line
            out += text.substr(start, stop - start);
        }
        start = stop + 1;
    }
    return out;
}
}
