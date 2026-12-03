#pragma once
#include <cmath>
#include <cstdint>

// Whether a virtual slot of the frame builder is the one that carries the
// player's vision, decided by what arrives in it (L-444). The slot is found
// from the headers; these checks stand between that and passing the game a
// changed description, because another overload in that slot would hand over
// something else under the same alternative number.
namespace lamium::lighting {
struct VisionValues {
    std::uint8_t enabled = 0; // The first byte as it is: a bool reads 0 or 1.
    float scale = 0, fog = 0, sky = 0, darkness = 0;
};
// A scale the game writes is 0 or an ordinary number; the halves of an
// address read as floats are tiny, huge or not numbers.
inline bool visionScale(float value) {
    return value == 0 || (std::isfinite(value) && value >= 1e-6f && value <= 16);
}
inline bool visionShaped(VisionValues const& v) {
    return v.enabled <= 1 && visionScale(v.scale) && visionScale(v.fog) && visionScale(v.sky)
        && visionScale(v.darkness);
}

// The night vision effect's id in the game's effect table.
inline constexpr unsigned nightVisionEffect = 16;
// Whether a question for an effect by id gets Lamium's answer: only night
// vision, only when the player has none, so a real effect is never hidden.
inline bool answersForEffect(bool hasReal, unsigned id, bool reports) {
    return reports && !hasReal && id == nightVisionEffect;
}

// Counted per frame on the render thread. The vision arrives once a frame
// (twice leaves room for a second view); chunk and particle overloads bring
// tens to thousands, so a wrong slot never gets through the count. A sight
// that does not fit is passed on as it is. Before the slot is trusted it
// starts the count again; afterwards the count stays, so a value or a frame
// nobody measured (a tiny or negative scale, frames this count never sees
// end) does not take night vision away for the next sixty.
struct VisionTrust {
    static constexpr int needed = 60, perFrame = 2;
    int frames = 0, inFrame = 0;
    // One description in the slot; true when this one may be changed.
    bool note(bool shaped) {
        if (!shaped || ++inFrame > perFrame) { if (!trusted()) frames = 0; return false; }
        return trusted();
    }
    void frame() {
        if (inFrame > 0 && inFrame <= perFrame && frames < needed) ++frames;
        inFrame = 0;
    }
    bool trusted() const { return frames >= needed; }
};
}
