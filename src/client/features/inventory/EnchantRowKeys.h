#pragma once
#include <algorithm>

// The enchantment order planner's keys (L-417), as on the settings table:
// Up/Down choose a row, Left/Right are its - and + (an off row's places turn
// it on, L-419), Space turns it on or off, Enter types its level (or, on a
// row without one, turns it on or off).
namespace lamium::ui::enchant_keys {
enum class RowKey { None, Up, Down, Minus, Plus, Toggle, Type };
constexpr RowKey rowKey(int key, bool levelStepper, bool on) {
    switch (key) {
    case 0x26: return RowKey::Up;
    case 0x28: return RowKey::Down;
    case 0x25: return levelStepper ? RowKey::Minus : on ? RowKey::None : RowKey::Toggle;
    case 0x27: return levelStepper ? RowKey::Plus : on ? RowKey::None : RowKey::Toggle;
    case 0x20: return RowKey::Toggle;
    case 0x0d: return levelStepper ? RowKey::Type : RowKey::Toggle;
    default: return RowKey::None;
    }
}
// The chosen row after a move; the first row when none was chosen, -1 when
// there are none.
constexpr int moveRow(int selected, int delta, int count) {
    if (count <= 0) return -1;
    return selected < 0 ? 0 : std::clamp(selected + delta, 0, count - 1);
}
}
