#pragma once
#include <algorithm>
#include <cmath>

// Smooth camera (BACKLOG L-435). Pure: the mouse's turn is gathered and handed
// to the view over the following frames, so the view follows late and
// smoothly instead of jumping. Flight smoothness eases FreeCamera's velocity
// (DetachedCameraMotion); Zoom's own Zoom smoothness eases Zoom (ZoomState)
// and the turn while zoomed, on a gentler curve than turning
// (turnTimeConstant). Frame-rate independent: the
// share handed out depends on the time since the last frame, not on the
// frame count.
namespace lamium::camera::smooth {
// Percent rows move in steps of 5; 1 % was finer than needed (maintainer, 2026-12-08).
inline constexpr int smoothnessStep = 5;
// Every smoothness row runs 0-100 %, 0 easing nothing; turn smoothness sits in
// the middle by default (maintainer, 2026-12-08).
inline constexpr int minSmoothness = 0, maxSmoothness = 100, defaultSmoothness = 50;
// Zoom's own row is off by default, a single slider with no switch; 100 % suits
// Zoom while recording (maintainer, 2026-12-08).
inline constexpr int defaultZoomSmoothness = 0, defaultRecordingZoomSmoothness = 100;
// Flight smoothness in percent; 0 moves at once.
inline constexpr int minFlight = 0, maxFlight = 100, defaultFlight = 50;
// Degrees per second; 0: no limit.
inline constexpr int minSpeed = 0, maxSpeed = 360, speedStep = 15, defaultSpeed = 0;
// A frame later than this follows a stall (a menu, a loading screen): the turn
// still gathered is dropped, not handed out at once.
inline constexpr double gap = .25;
// With a cap, at most this long of turning at the cap stays gathered; the rest
// is dropped, so the view stops about a second after the mouse (maintainer, 2026-12-08).
inline constexpr double queueSeconds = 1.0;
// Zoom's time constant for a smoothness in percent: 0 none, 5 % follows within
// a frame or two, 100 % is about .36 s (both Zoom rows were judged on it).
inline double timeConstant(int smoothness) {
    if (smoothness <= minSmoothness) return 0;
    double t = std::clamp(smoothness, minSmoothness, maxSmoothness) / 100.0;
    return .01 + t * t * .35;
}
// Turning reaches further: 50 % about .16 s (the maintainer's liked 65 % of
// the Zoom curve), 100 % about .6 s, nearly two seconds to catch up.
inline double turnTimeConstant(int smoothness) {
    if (smoothness <= minSmoothness) return 0;
    double t = std::clamp(smoothness, minSmoothness, maxSmoothness) / 100.0;
    return .01 + t * t * .6;
}
// A time constant in seconds, kept apart from percent so the two never mix.
struct Lag { double seconds; };
inline int snapSmoothness(int value) { return (value + smoothnessStep / 2) / smoothnessStep * smoothnessStep; }
inline int normalizeSmoothness(int value) { return snapSmoothness(std::clamp(value, minSmoothness, maxSmoothness)); }
// Flight needs a longer lag than turning: keys turn the direction by 90
// degrees at once, and .36 s still felt jerky (maintainer, 2026-12-08).
// 0 % none, 5 % about .06 s, 100 % about 3 s.
inline double flightTimeConstant(int smoothness) {
    if (smoothness <= minFlight) return 0;
    double t = std::min(smoothness, maxFlight) / 100.0;
    return .05 + t * t * 2.95;
}
inline int normalizeFlight(int value) { return snapSmoothness(std::clamp(value, minFlight, maxFlight)); }
inline int normalizeSpeed(int value) {
    value = std::clamp(value, minSpeed, maxSpeed);
    return (value + speedStep / 2) / speedStep * speedStep;
}
// Max turn speed's row shows no limit (saved 0) one step past the top, so it
// runs from slow to unlimited; shownSpeed and savedSpeed map between the two.
inline int shownSpeed(int saved) { return saved <= minSpeed ? maxSpeed + speedStep : normalizeSpeed(saved); }
inline int savedSpeed(int shown) {
    if (shown > maxSpeed || shown <= minSpeed) return minSpeed;
    return normalizeSpeed(std::max(shown, speedStep));
}
struct Turn { double x = 0, y = 0; };
class Smoother {
public:
    // Adds the turn read this frame and returns what the view turns by now.
    // `seconds` is the time since the previous frame; `limit` the most it may
    // turn per second (0: no limit). A turn over the limit stays gathered and
    // follows in later frames, up to queueSeconds of it. `scale` (Zoom's
    // sensitivity now) applies to the turn as it is read and to the limit; the
    // result is divided by it again for the caller, which multiplies by the same
    // value, so a gathered turn keeps the magnification it was made at.
    Turn step(Turn input, double seconds, Lag lag, double limit, double scale = 1) {
        if (!std::isfinite(input.x) || !std::isfinite(input.y)) input = {};
        if (!std::isfinite(scale) || !(scale > 0)) scale = 1;
        input.x *= scale;
        input.y *= scale;
        limit *= scale;
        if (!std::isfinite(seconds) || seconds > gap) { pending = {}; seconds = gap; }
        pending.x += input.x;
        pending.y += input.y;
        if (!(seconds > 0)) return {};
        double share = lag.seconds > 0 ? 1 - std::exp(-seconds / lag.seconds) : 1.0;
        Turn out{pending.x * share, pending.y * share};
        if (limit > 0 && std::isfinite(limit)) {
            double length = std::hypot(out.x, out.y), most = limit * seconds;
            if (length > most) { out.x *= most / length; out.y *= most / length; }
        }
        pending.x -= out.x;
        pending.y -= out.y;
        if (limit > 0 && std::isfinite(limit)) {
            double length = std::hypot(pending.x, pending.y), most = limit * queueSeconds;
            if (length > most) { pending.x *= most / length; pending.y *= most / length; }
        }
        // What is left below a hundredth of a degree is dropped so the view settles.
        if (input.x == 0 && input.y == 0 && std::abs(pending.x) < .01 && std::abs(pending.y) < .01) pending = {};
        return {out.x / scale, out.y / scale};
    }
    void reset() { pending = {}; }
    Turn left() const { return pending; }
    bool idle() const { return pending.x == 0 && pending.y == 0; }
private:
    Turn pending;
};
}
