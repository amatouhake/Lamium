#pragma once
#include "mc/deps/core/math/Vec3.h"
#include "mc/world/actor/Actor.h"

namespace lamium {
// Where the local player's view starts, for every feature: the game's own
// pick ray starts at the position's x and z, while Actor::getEyePos() lies
// 0.1 further on both (L-446, traces 2026-12-03: standing, sneaking, riding).
// The height is getEyePos()'s, which follows the pose; it reads 0.1 high from
// world entry until the pose first changes, left as it is. Nothing else calls
// getEyePos() on the player (scripts/Check-GameReads.ps1).
inline Vec3 playerEye(Actor const& player) {
    Vec3 const& position = player.getPosition();
    return Vec3{position.x, player.getEyePos().y, position.z};
}
}
