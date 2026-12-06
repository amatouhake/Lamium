#pragma once
#include "features/map/Dimensions.h"
#include <string>
#include <vector>

class IClientInstance;

namespace lamium::map::dimensions {
// Each frame: remembers the add-on dimension the player is in (its
// identifier and height range) beside the joined world's map (L-445).
void frame(IClientInstance&);
// The joined world's remembered add-on dimensions, in id order.
std::vector<Info> known();
// One dimension's remembered info, or the defaults when not seen.
Info info(int id);
// What to call a dimension: the game's names for 0-2 (the world map's
// shorter words with `mapWords`), an add-on one by its identifier's words,
// else by number.
std::string label(int id, bool mapWords = false);
}
