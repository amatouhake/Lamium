#include "features/camera/SmoothTurn.h"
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
        out += smoother.step(in, frame, smoothness, limit).y;
    }
    return out;
}
}
void smoothTurnTests() {
    {
        Smoother smoother;
        auto out = smoother.step({}, 1 / 500.0, defaultSmoothness, 0);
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
        smoother.step({30, 40}, frame, 1, 0);
        smoother.reset();
        for (int i = 0; i < 100; ++i) {
            auto out = smoother.step({i == 0 ? 30.0 : 0, i == 0 ? 40.0 : 0}, frame, 1, 90);
            most = std::max(most, std::hypot(out.x, out.y));
        }
        check(most <= 90 * frame + 1e-9, "a frame never turns faster than the limit");
        check(smoother.idle() || std::hypot(smoother.left().x, smoother.left().y) < 1, "a turn over the limit follows in later frames");
    }
    {
        Smoother smoother;
        smoother.step({10, 10}, 1 / 500.0, 100, 0);
        smoother.reset();
        check(smoother.idle(), "reset drops the gathered turn");
        smoother.step({10, 10}, 1 / 500.0, 100, 0);
        auto out = smoother.step({}, 1.0, 100, 0);
        check(out.x == 0 && out.y == 0 && smoother.idle(), "a frame after a stall drops the gathered turn instead of jumping");
        out = smoother.step({0, 5}, 1.0, 1, 0);
        check(out.y > 4.9, "the first turn after a stall still turns");
    }
    {
        Smoother smoother;
        smoother.step({0, 5}, 0, defaultSmoothness, 0);
        check(std::abs(smoother.left().y - 5) < 1e-9, "a turn read with no time passed is kept for the next frame");
        smoother.step({0, NAN}, 1 / 60.0, defaultSmoothness, 0);
        check(std::isfinite(smoother.left().y), "a broken read is ignored");
    }
    check(normalizeSpeed(-5) == 0 && normalizeSpeed(44) == 30 && normalizeSpeed(46) == 60 && normalizeSpeed(5000) == maxSpeed,
          "the speed limit snaps to its step within range");
    check(normalizeSmoothness(0) == minSmoothness && normalizeSmoothness(500) == maxSmoothness, "smoothness stays in range");
}
