#include "features/camera/SmoothTurn.h"
#include "features/camera/DetachedCameraMotion.h"
#include "features/camera/ZoomState.h"
#include <cmath>
void check(bool, char const*);
namespace {
using namespace lamium::camera::smooth;
// Feeds `total` degrees of yaw spread over the first `moving` seconds at `rate`
// frames per second, then runs to `seconds`; returns the yaw handed out.
double run(double rate, double total, double moving, double seconds, int smoothness, double limit = 0) {
    Smoother smoother;
    double frame = 1 / rate, out = 0;
    int frames = static_cast<int>(std::lround(seconds * rate)), movingFrames = static_cast<int>(std::lround(moving * rate));
    for (int i = 0; i < frames; ++i) {
        Turn in{0, i < movingFrames ? total / movingFrames : 0};
        out += smoother.step(in, frame, Lag{turnTimeConstant(smoothness)}, limit).y;
    }
    return out;
}
}
void smoothTurnTests() {
    {
        Smoother smoother;
        auto out = smoother.step({}, 1 / 500.0, Lag{turnTimeConstant(defaultSmoothness)}, 0);
        check(out.x == 0 && out.y == 0 && smoother.idle(), "no turn in hands out exactly none (no drift while idle)");
    }
    check(std::abs(run(144, 90, .1, 3, defaultSmoothness) - 90) < .02, "the view catches up with the whole turn");
    check(std::abs(run(60, 90, .1, .3, 60) - run(500, 90, .1, .3, 60)) < 1,
          "the same turn is handed out at the same pace at 60 and 500 frames per second");
    check(run(144, 90, .05, .1, 100) < 60, "a high smoothness follows late");
    check(run(144, 90, .05, .1, 1) > 85, "the lowest smoothness follows almost at once");
    {
        Smoother smoother;
        double frame = 1 / 100.0, most = 0;
        smoother.step({30, 40}, frame, Lag{turnTimeConstant(1)}, 0);
        smoother.reset();
        for (int i = 0; i < 100; ++i) {
            auto out = smoother.step({i == 0 ? 30.0 : 0, i == 0 ? 40.0 : 0}, frame, Lag{turnTimeConstant(1)}, 90);
            most = std::max(most, std::hypot(out.x, out.y));
        }
        check(most <= 90 * frame + 1e-9, "a frame never turns faster than the limit");
        check(smoother.idle() || std::hypot(smoother.left().x, smoother.left().y) < 1, "a turn over the limit follows in later frames");
    }
    {
        Smoother smoother;
        smoother.step({10, 10}, 1 / 500.0, Lag{turnTimeConstant(100)}, 0);
        smoother.reset();
        check(smoother.idle(), "reset drops the gathered turn");
        smoother.step({10, 10}, 1 / 500.0, Lag{turnTimeConstant(100)}, 0);
        auto out = smoother.step({}, 1.0, Lag{turnTimeConstant(100)}, 0);
        check(out.x == 0 && out.y == 0 && smoother.idle(), "a frame after a stall drops the gathered turn instead of jumping");
        out = smoother.step({0, 5}, 1.0, Lag{turnTimeConstant(1)}, 0);
        check(out.y > 4.9, "the first turn after a stall still turns");
    }
    {
        Smoother smoother;
        smoother.step({0, 5}, 0, Lag{turnTimeConstant(defaultSmoothness)}, 0);
        check(std::abs(smoother.left().y - 5) < 1e-9, "a turn read with no time passed is kept for the next frame");
        smoother.step({0, NAN}, 1 / 60.0, Lag{turnTimeConstant(defaultSmoothness)}, 0);
        check(std::isfinite(smoother.left().y), "a broken read is ignored");
    }
    check(normalizeSpeed(-5) == 0 && normalizeSpeed(37) == 30 && normalizeSpeed(38) == 45 && normalizeSpeed(1440) == 360
              && maxSpeed == 360 && speedStep == 15,
          "the speed limit snaps to 15 degree steps up to 360");
    check(shownSpeed(0) == 375 && shownSpeed(15) == 15 && shownSpeed(360) == 360 && savedSpeed(375) == 0 && savedSpeed(0) == 0
              && savedSpeed(15) == 15 && savedSpeed(360) == 360 && savedSpeed(7) == 15,
          "Max turn speed shows no limit one step past 360 and saves it as 0");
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
              && flightTimeConstant(defaultFlight) > timeConstant(maxSmoothness),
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
        Turn out = s.step({10, -4}, .016, Lag{turnTimeConstant(0)}, 0);
        check(out.x == 10 && out.y == -4 && s.idle(), "turn smoothness 0 hands the whole turn over in the same frame");
        out = s.step({90, 0}, .1, Lag{0}, 300);
        check(std::abs(out.x - 30) < 1e-9 && std::abs(s.left().x - 60) < 1e-9, "the speed cap still holds at 0 %");
    }
    {
        // A flick read at 10x keeps that sensitivity while Zoom eases back to 1x.
        Smoother s;
        double total = s.step({90, 0}, .016, Lag{.6}, 0, .1).x * .1;
        for (int i = 0; i < 400; ++i) total += s.step({}, .016, Lag{.6}, 0, 1).x;
        check(std::abs(total - 9) < .05 && s.idle(), "a gathered turn is scaled when read, not when handed out");
        Smoother capped;
        double zoomed = capped.step({0, 50}, .1, Lag{0}, 100, .1).y * .1;
        check(std::abs(zoomed - 1) < 1e-9, "the cap scales with Zoom's sensitivity as before");
    }
    {
        // With a cap at most a second of turning stays gathered.
        Smoother s;
        double total = s.step({180, 0}, .016, Lag{0}, 15).x;
        for (int i = 0; i < 70; ++i) total += s.step({}, .016, Lag{0}, 15).x;
        check(s.idle() && total > 15 && total < 15.5, "a flick over the cap stops about a second after the mouse");
    }
    check(std::abs(turnTimeConstant(defaultSmoothness) - .16) < .001 && std::abs(turnTimeConstant(maxSmoothness) - .61) < .001
              && std::abs(timeConstant(maxSmoothness) - .36) < .001,
          "turning reaches .6 s with .16 s in the middle; Zoom keeps its curve");
    check(normalizeSmoothness(37) == 35 && normalizeSmoothness(38) == 40 && normalizeFlight(2) == 0 && normalizeFlight(3) == 5,
          "smoothness rows snap to steps of 5");
    check(defaultZoomSmoothness == 0 && defaultRecordingZoomSmoothness == 100 && normalizeSmoothness(defaultSmoothness) == defaultSmoothness
              && normalizeFlight(defaultFlight) == defaultFlight,
          "the defaults sit on the steps; Zoom's own row starts off");
}
