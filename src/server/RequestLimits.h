#pragma once
#include "common/Messages.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace lamium::server {
// From the player's body, a line from the feet up two blocks, to the nearest
// point of the block. The client's own idea of its position is never asked.
inline bool withinReach(double x, double feetY, double z, common::BlockAt const& block, double reach) {
    if (!std::isfinite(x) || !std::isfinite(feetY) || !std::isfinite(z)) return false;
    auto gap = [](double from, double to, double low) { return std::max({low - to, from - (low + 1), 0.0}); };
    double const dx = gap(x, x, block.x), dy = gap(feetY, feetY + 2, block.y), dz = gap(z, z, block.z);
    return dx * dx + dy * dy + dz * dz <= reach * reach;
}
// The parts of a file have a budget of their own, about 2 MB a second at most.
inline constexpr double filePartBurst = 24, filePartsPerSecond = 80;
// The shared map's messages as well, about 1 MB a second at most: beside play, a whole map takes minutes.
inline constexpr double mapBurst = 24, mapMessagesPerSecond = 40;
// Each player may ask `burst` times at once and then so many a second.
class RequestRate {
    using Clock = std::chrono::steady_clock;
    struct Budget { double left; Clock::time_point at; };
    std::unordered_map<std::int64_t, Budget> players;
    double burst;
public:
    explicit RequestRate(double burst = 8) : burst(burst) {}
    static constexpr std::size_t mostPlayers = 512;
    bool allow(std::int64_t player, Clock::time_point now, double perSecond) {
        // Entries of players long gone hold nothing worth keeping.
        if (players.size() >= mostPlayers && !players.contains(player))
            std::erase_if(players, [&](auto const& entry) { return now - entry.second.at > std::chrono::seconds(10); });
        auto& budget = players.try_emplace(player, Budget{burst, now}).first->second;
        double const passed = std::chrono::duration<double>(now - budget.at).count();
        budget.left = std::min(burst, budget.left + std::max(passed, 0.0) * perSecond);
        budget.at = now;
        if (budget.left < 1) return false;
        budget.left -= 1;
        return true;
    }
    void clear() { players.clear(); }
};
}
