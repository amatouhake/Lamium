#pragma once
#include "features/interaction/RestrictionRegion.h"
#include <optional>
#include <utility>
class Player;
namespace lamium::interaction::placement {
// L-15 placement restriction: the first block a use press places anchors the
// region; while use is held, vanilla's held placement is aimed at the first
// free cell along the view inside it (RestrictionRegion.h). The pace stays
// the game's call (and Swift placement's), so this owns no timer.
void start();
void stop();
void reset();
// The region of the press in progress, if any.
std::optional<RestrictionRegion> region();
// Where the held press places next inside its region, if anywhere; the client
// thread.
std::optional<overlay::Cell> next(Player& player);
// The region while its faces show after the press anchored it, with their
// opacity.
std::optional<std::pair<RestrictionRegion, float>> faces();
}
