#pragma once
#include "app/EyeHeight.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/entity/components/VanillaOffsetComponent.h"
#include "mc/world/actor/Actor.h"

namespace lamium {
// Where the local player's view starts, for every feature: the start of the
// game's own pick ray, by tick values. Actor::getEyePos() lies 0.1 further on
// x and z (traces 2026-12-03), so nothing else calls it on the player
// (scripts/Check-GameReads.ps1).
inline Vec3 playerEye(Actor const& player) {
    Vec3 const& position = player.getPosition();
    float const reported = player.getEyePos().y;
    float height = reported;
    if (auto offset = player.getEntityContext().tryGetComponent<VanillaOffsetComponent>())
        height = eyeHeightOf(position.y - offset->mCurrentOffset->y, reported);
    return Vec3{position.x, height, position.z};
}
}
