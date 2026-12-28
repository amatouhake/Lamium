#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>

namespace lamium::server {
// Ticks a second over the last five seconds: one tick starts up to a timer
// step (15.6 ms) early or late, which over 20 ticks would show as a flicker.
// Not capped, so a server that catches up shows more than 20. Pure.
class TickMeter {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr std::chrono::milliseconds window{5000}, least{1000}, pause{500}, step{50};
    // `pausable`: a world its player can pause, which then does not tick. The
    // server cannot tell a pause from a stall as long, so there neither counts.
    void tick(Time now, bool pausable) {
        if (last && pausable && now - *last >= pause) skipped += now - *last - step;
        last = now;
        ticks.push_back(now - skipped);
        while (ticks.size() > 2 && ticks.back() - ticks[1] >= window) ticks.pop_front();
    }
    std::optional<double> perSecond() const {
        if (ticks.size() < 2 || ticks.back() - ticks.front() < least) return std::nullopt;
        return static_cast<double>(ticks.size() - 1) / std::chrono::duration<double>(ticks.back() - ticks.front()).count();
    }
    void clear() { *this = {}; }
private:
    std::deque<Time> ticks;
    std::optional<Time> last;
    std::chrono::steady_clock::duration skipped{};
};
}
