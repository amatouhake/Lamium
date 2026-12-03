#pragma once
#include <cmath>

namespace lamium {
// The height of the view's start. `byOffset` is the position less the pose's
// offset, `reported` what Actor::getEyePos() says. The game's ray starts at
// the first; the second reads up to 0.1 above it from world entry until the
// pose first changes or the player dies (L-446). A pose whose offset was not
// seen in game (anything but standing and sneaking) could differ by more:
// then the reported height stays, as before.
inline float eyeHeightOf(float byOffset, float reported) {
    return std::isfinite(byOffset) && std::abs(byOffset - reported) <= .12f ? byOffset : reported;
}
}
