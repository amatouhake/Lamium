#include "features/camera/SmoothTurn.h"
#include "features/camera/DetachedCameraMotion.h"
#include "features/camera/ZoomState.h"
#include <cmath>
void check(bool, char const*);
namespace {
using namespace lamium::camera::smooth;
// Feeds `total` degrees of yaw spread over the first `moving` seconds at `rate`
// frames per second, then runs to `seconds`; returns the yaw handed out.
double run(double rate, double total, double moving, double seconds, int smoothness) {
    Smoother smoother;
    double frame = 1 / rate, out = 0;
    int frames = static_cast<int>(std::lround(seconds * rate)), movingFrames = static_cast<int>(std::lround(moving * rate));
    for (int i = 0; i < frames; ++i) {
        Turn in{0, i < movingFrames ? total / movingFrames : 0};
        out += smoother.step(in, frame, Lag{turnTimeConstant(smoothness)}).y;
    }
    return out;
}
}
void smoothTurnTests() {
    {
        Smoother smoother;
        auto out = smoother.step({}, 1 / 500.0, Lag{turnTimeConstant(defaultSmoothness)});
        check(out.x == 0 && out.y == 0 && smoother.idle(), "no turn in hands out exactly none (no drift while idle)");
    }
    check(std::abs(run(144, 90, .1, 3, defaultSmoothness) - 90) < .02, "the view catches up with the whole turn");
    check(std::abs(run(60, 90, .1, .3, 60) - run(500, 90, .1, .3, 60)) < 1,
          "the same turn is handed out at the same pace at 60 and 500 frames per second");
    check(run(144, 90, .05, .1, 100) < 60, "a high smoothness follows late");
    check(run(144, 90, .05, .1, 1) > 85, "the lowest smoothness follows almost at once");
    {
        Smoother smoother;
        smoother.step({10, 10}, 1 / 500.0, Lag{turnTimeConstant(100)});
        smoother.reset();
        check(smoother.idle(), "reset drops the gathered turn");
        smoother.step({10, 10}, 1 / 500.0, Lag{turnTimeConstant(100)});
        auto out = smoother.step({}, 1.0, Lag{turnTimeConstant(100)});
        check(out.x == 0 && out.y == 0 && smoother.idle(), "a frame after a stall drops the gathered turn instead of jumping");
        out = smoother.step({0, 5}, 1.0, Lag{turnTimeConstant(1)});
        check(out.y > 4.9, "the first turn after a stall still turns");
    }
    {
        Smoother smoother;
        smoother.step({0, 5}, 0, Lag{turnTimeConstant(defaultSmoothness)});
        check(std::abs(smoother.left().y - 5) < 1e-9, "a turn read with no time passed is kept for the next frame");
        smoother.step({0, NAN}, 1 / 60.0, Lag{turnTimeConstant(defaultSmoothness)});
        check(std::isfinite(smoother.left().y), "a broken read is ignored");
    }
    {
        // FreeCamera's velocity eases toward the keys while Smooth camera is on.
        using V = lamium::DetachedCameraMotion::Vector;
        V const right{1, 0, 0}, up{0, 1, 0}, forward{0, 0, 1};
        auto flown = [&](double smoothing, int frames, bool keys) {
            lamium::DetachedCameraMotion motion;
            motion.begin(1);
            for (int i = 0; i < frames; ++i) motion.advance(1, keys ? V{0, 0, 1} : V{}, right, up, forward, 20, 1 / 60.0, false, smoothing);
            return (*motion.snapshot())[2];
        };
        check(std::abs(flown(0, 60, true) - 20) < 1e-6, "without smoothing FreeCamera flies at full speed at once");
        check(flightTimeConstant(0) == 0 && std::abs(flightTimeConstant(100) - 3) < 1e-9
              && flightTimeConstant(defaultFlight) > turnTimeConstant(maxSmoothness),
              "flight smoothness reaches about 3 s, its default past turning's longest");
        check(normalizeFlight(-3) == 0 && normalizeFlight(400) == maxFlight, "flight smoothness stays in range");
        check(std::abs(flown(flightTimeConstant(0), 60, true) - 20) < 1e-6, "flight smoothness 0 moves at once");
        double tau = flightTimeConstant(defaultFlight);
        check(flown(tau, 6, true) < 20 * 6 / 60.0 * .7, "smoothed FreeCamera starts slower");
        check(flown(tau, 600, true) > 20 * 10 - 20 * tau * 1.1 && flown(tau, 600, true) < 20 * 10 - 20 * tau * .9,
              "smoothed FreeCamera reaches full speed after its lag");
        lamium::DetachedCameraMotion motion;
        motion.begin(1);
        for (int i = 0; i < 120; ++i) motion.advance(1, V{0, 0, 1}, right, up, forward, 20, 1 / 60.0, false, tau);
        double before = (*motion.snapshot())[2];
        motion.advance(1, V{}, right, up, forward, 20, 1 / 60.0, false, tau);
        check((*motion.snapshot())[2] > before, "smoothed FreeCamera glides on after the keys are let go");
        motion.halt();
        before = (*motion.snapshot())[2];
        motion.advance(1, V{}, right, up, forward, 20, 1 / 60.0, false, tau);
        check((*motion.snapshot())[2] == before, "a halt stops FreeCamera at once");
    }
    {
        // Zoom eases in on the press and back out after the release while Smooth camera is on.
        lamium::ZoomState zoom;
        zoom.configure(4);
        zoom.press();
        check(zoom.level() == 4, "without smoothing Zoom switches on at once");
        zoom.release();
        check(!zoom.showing() && zoom.fov(70) == 70, "without smoothing Zoom switches off at once");
        zoom.smooth(timeConstant(defaultSmoothness));
        zoom.press();
        check(zoom.level() == 1, "smoothed Zoom starts from 1x");
        double t = 0;
        zoom.advance(t);
        for (int i = 0; i < 3; ++i) zoom.advance(t += 1 / 60.0);
        check(zoom.level() > 1 && zoom.level() < 4, "smoothed Zoom eases in");
        for (int i = 0; i < 300; ++i) zoom.advance(t += 1 / 60.0);
        check(zoom.level() == 4, "smoothed Zoom reaches its level");
        zoom.release();
        check(!zoom.held() && zoom.showing() && zoom.fov(70) < 70, "smoothed Zoom still shows right after the release");
        for (int i = 0; i < 3; ++i) zoom.advance(t += 1 / 60.0);
        check(zoom.level() > 1 && zoom.level() < 4, "smoothed Zoom eases out");
        for (int i = 0; i < 300; ++i) zoom.advance(t += 1 / 60.0);
        check(!zoom.showing() && zoom.fov(70) == 70, "smoothed Zoom ends at 1x");
        zoom.press(false);
        check(zoom.level() == 4, "Zoom coming back after a menu or focus loss reopens at once, smoothing or not");
        zoom.releaseNow();
        // A new notch mid-ease does not jump the zoom's speed (a plain ease more than doubles it).
        zoom.smooth(.36);
        zoom.press();
        for (int i = 0; i < 300; ++i) zoom.advance(t += 1 / 60.0);
        zoom.wheel(1);
        float before = 0, previous = zoom.level();
        for (int i = 0; i < 10; ++i) {
            zoom.advance(t += 1 / 60.0);
            before = std::log(zoom.level() / previous);
            previous = zoom.level();
        }
        zoom.wheel(1);
        zoom.advance(t += 1 / 60.0);
        float after = std::log(zoom.level() / previous);
        check(before > 0 && after > before && after < before * 1.3f, "smoothed Zoom carries its speed over between notches");
        zoom.releaseNow();
        zoom.smooth(timeConstant(defaultSmoothness));
        zoom.press();
        for (int i = 0; i < 3; ++i) zoom.advance(t += 1 / 60.0);
        zoom.releaseNow();
        check(!zoom.showing() && zoom.fov(70) == 70, "a menu or focus loss ends smoothed Zoom at once");
    }
    check(normalizeSmoothness(-5) == 0 && minSmoothness == 0 && normalizeSmoothness(500) == maxSmoothness, "smoothness stays in range");
    check(timeConstant(0) == 0 && turnTimeConstant(0) == 0 && normalizeSmoothness(2) == 0 && normalizeSmoothness(3) == 5,
          "0 % eases nothing on every smoothness row");
    {
        Smoother s;
        Turn out = s.step({10, -4}, .016, Lag{turnTimeConstant(0)});
        check(out.x == 10 && out.y == -4 && s.idle(), "turn smoothness 0 hands the whole turn over in the same frame");
    }
    {
        // A flick read at 10x keeps that sensitivity while Zoom eases back to 1x.
        Smoother s;
        double total = s.step({90, 0}, .016, Lag{.6}, .1).x * .1;
        for (int i = 0; i < 400; ++i) total += s.step({}, .016, Lag{.6}, 1).x;
        check(std::abs(total - 9) < .05 && s.idle(), "a gathered turn is scaled when read, not when handed out");
    }
    {
        // Zoom's progress: up on an eased press, 1 while in, down after a release.
        lamium::ZoomState zoom;
        zoom.configure(8);
        check(zoom.progress() == 0, "no Zoom, no progress");
        zoom.press();
        check(zoom.progress() == 1, "unsmoothed Zoom is fully in at once");
        zoom.releaseNow();
        zoom.smooth(timeConstant(100));
        zoom.press();
        double t = 0, mid = 0;
        zoom.advance(t);
        for (int i = 0; i < 30; ++i) zoom.advance(t += 1 / 60.0);
        mid = zoom.progress();
        for (int i = 0; i < 900; ++i) zoom.advance(t += 1 / 60.0);
        check(mid > 0 && mid < 1 && zoom.progress() == 1, "an eased press rises to 1");
        zoom.release();
        check(zoom.progress() == 1, "a release starts from fully in");
        check(std::abs(blendLag(.16, 1.4, 0).seconds - .16) < 1e-12 && std::abs(blendLag(.16, 1.4, 1).seconds - 1.4) < 1e-12
                  && std::abs(blendLag(.16, 1.4, .5).seconds - .78) < 1e-12,
              "the turn lag blends from the turn's at 1x to Zoom's at its level");
        // A steady turn while Zoom closes at 100 %: no sudden speed-up where it reaches 1x.
        Smoother s;
        double previous = 0, jump = 1;
        for (int i = 0; i < 900; ++i) {
            bool zoomed = zoom.showing();
            Lag lag = zoomed ? blendLag(turnTimeConstant(50), timeConstant(100), zoom.progress()) : Lag{turnTimeConstant(50)};
            double out = s.step({0, 1}, 1 / 60.0, lag).y;
            if (i > 60 && previous > 0) jump = std::max(jump, out / previous);
            previous = out;
            zoom.advance(t += 1 / 60.0);
        }
        check(!zoom.showing() && jump < 1.1, "the turn does not speed up suddenly where Zoom's release reaches 1x");
    }
    check(std::abs(turnTimeConstant(defaultSmoothness) - .16) < .001 && std::abs(turnTimeConstant(maxSmoothness) - .61) < .001
              && std::abs(timeConstant(50) - .36) < .001 && std::abs(timeConstant(25) - .0975) < .001
              && std::abs(timeConstant(maxSmoothness) - 1.41) < .001,
          "turning reaches .6 s with .16 s in the middle; Zoom has .1 s at 25 %, .36 s at 50 % and 1.4 s at 100 %");
    check(normalizeSmoothness(37) == 35 && normalizeSmoothness(38) == 40 && normalizeFlight(2) == 0 && normalizeFlight(3) == 5,
          "smoothness rows snap to steps of 5");
    check(defaultZoomSmoothness == 0 && defaultRecordingZoomSmoothness == 50 && normalizeSmoothness(defaultSmoothness) == defaultSmoothness
              && normalizeFlight(defaultFlight) == defaultFlight,
          "the defaults sit on the steps; Zoom's own row starts off");
}
