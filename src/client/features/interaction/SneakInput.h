#pragma once
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/input/ClientMoveInputHandler.h"
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/input/MoveInputState.h"

namespace lamium::interaction {
// Whether the move input sneaks. In flight the actor flag stays off while the
// sneak key is held (with jump, hovering), yet the game places against a
// repeater as for a sneaking player (maintainer 2026-12-28, L-503).
inline bool sneakHeld() noexcept {
    try {
        auto client = ll::service::getClientInstance();
        auto const* found = client ? ClientMoveInputHandler::getMoveInput(*client) : nullptr;
        return found
            && (found->mFlagValues->test(static_cast<size_t>(MoveInputComponent::Flag::Sneaking))
                || found->mInputState->mFlagValues->test(static_cast<size_t>(MoveInputState::Flag::SneakDown)));
    } catch (...) { return false; }
}
// The local move input's sneak flags read as `sneak` for the length of one
// use call. The client's own use follows these, not the actor flag: with the
// flag alone a door still opened on the client (L-410, 2026-11-27). Written
// and put back inside the call, between the ticks that read them for movement.
class SneakInput {
    MoveInputComponent* input = nullptr;
    bool sneaking = false, down = false;

public:
    SneakInput(bool apply, bool sneak) noexcept {
        try {
            auto client = ll::service::getClientInstance();
            if (!apply || !client) return;
            auto* found = ClientMoveInputHandler::getMoveInput(*client);
            if (!found) return;
            sneaking = found->mFlagValues->test(static_cast<size_t>(MoveInputComponent::Flag::Sneaking));
            down = found->mInputState->mFlagValues->test(static_cast<size_t>(MoveInputState::Flag::SneakDown));
            found->mFlagValues->set(static_cast<size_t>(MoveInputComponent::Flag::Sneaking), sneak);
            found->mInputState->mFlagValues->set(static_cast<size_t>(MoveInputState::Flag::SneakDown), sneak);
            input = found;
        } catch (...) {}
    }
    ~SneakInput() {
        if (!input) return;
        input->mFlagValues->set(static_cast<size_t>(MoveInputComponent::Flag::Sneaking), sneaking);
        input->mInputState->mFlagValues->set(static_cast<size_t>(MoveInputState::Flag::SneakDown), down);
    }
    SneakInput(SneakInput const&) = delete;
    SneakInput& operator=(SneakInput const&) = delete;
};
}
