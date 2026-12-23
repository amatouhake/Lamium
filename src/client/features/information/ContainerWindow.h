#pragma once
#include "common/Messages.h"
namespace lamium::information::containerWindow {
// A looked-into container's window in units of its own scale
// (docs/demos/container-look.html): the game's chest window without the
// player's inventory. Its title, then nine slots a row, or one line of text
// in place of a row.
inline constexpr int perRow = 9;
inline constexpr float slotSize = 18, width = 176, side = 7, top = 20, bottom = 8, titleX = 8, titleY = 6;
inline constexpr int largeChest = static_cast<int>(common::maxSlots);
inline constexpr int rows(int slots) { return slots > 0 ? (slots + perRow - 1) / perRow : 1; }
inline constexpr float height(int slots) { return top + static_cast<float>(rows(slots)) * slotSize + bottom; }
struct Point { float x = 0, y = 0; };
inline constexpr Point slotAt(int slot) {
    return {side + static_cast<float>(slot % perRow) * slotSize, top + static_cast<float>(slot / perRow) * slotSize};
}
}
