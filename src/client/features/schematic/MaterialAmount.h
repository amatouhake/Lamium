#pragma once
#include "ui/ItemAmount.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The Materials tab's amounts (L-93 screen review, 2026-10-08). Pure.
namespace lamium::schematic {
// Amounts as a player stores them, shared with the calculator (ui/ItemAmount.h).
using Amount = ui::ItemAmount;
using ui::amountOf;
using ui::chestSlots;
}
