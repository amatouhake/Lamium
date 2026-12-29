#pragma once
#include "common/SharedMap.h"
#include "features/map/MapRegion.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <bitset>
#include <chrono>
#include <deque>
#include <map>
#include <optional>
#include <vector>

// Which of the player's own chunks go to the shared map, and when
// (docs/SHARED-MAP.md "What a client sends"). Pure.
namespace lamium::map {
inline common::MapRegionAt sharedAt(MapLayer layer, RegionKey key) {
    return {layer.dimension, layer.cave ? static_cast<std::int16_t>(layer.band) : common::MapRegionAt::noBand, key.x, key.z};
}
inline MapLayer layerOf(common::MapRegionAt const& at) {
    return at.band == common::MapRegionAt::noBand ? surfaceLayer(at.dimension) : MapLayer{at.dimension, at.band, true};
}
inline RegionKey keyOf(common::MapRegionAt const& at) { return {at.x, at.z}; }

// Kept for each world. Times are Unix milliseconds of this computer, as the chunks' are.
struct ShareState {
    bool sharing = false;
    bool takeBack = false;  // Asked for, and the server has not said yet that it is done
    std::uint64_t takeBackAsk = 0; // The number that wish goes under
    std::uint64_t from = 0; // Chunks recorded before are not shared
    std::uint64_t sent = 0; // The server has everything recorded before
    bool operator==(ShareState const&) const = default;
    // `before`: also what was recorded until now.
    void turnOn(bool before, std::uint64_t now) {
        sharing = true;
        from = before ? 0 : now;
        sent = 0;
    }
    void turnOff(bool remove, std::uint64_t ask) {
        sharing = false;
        if (!remove) return;
        takeBack = true;
        takeBackAsk = ask;
    }
    // Whether an old record still has to go. Not known when: only with everything, the first time.
    // `current`: recorded the way this build does. That may be newer than its time, which stays while the
    // colors do, so it goes once more; the server keeps what it has when nothing is new.
    bool due(std::uint64_t recorded, bool current = false) const {
        return (recorded ? recorded >= from : from == 0) && (current || (recorded ? recorded >= sent : sent == 0));
    }
};
inline constexpr std::string_view shareStateFile = "sharing.json"; // In the world's map folder
inline std::string encode(ShareState const& state) {
    return nlohmann::ordered_json{{"version", 1}, {"sharing", state.sharing}, {"takeBack", state.takeBack}, {"takeBackAsk", state.takeBackAsk},
                                  {"from", state.from}, {"sent", state.sent}}.dump(4);
}
// Not sharing when it cannot be read: nobody shares without having chosen it.
inline ShareState decodeShareState(std::string_view text) {
    try {
        auto const data = nlohmann::json::parse(text);
        ShareState state;
        state.sharing = data.at("sharing").get<bool>();
        state.takeBack = data.value("takeBack", false);
        state.takeBackAsk = data.value("takeBackAsk", std::uint64_t(0));
        state.from = data.at("from").get<std::uint64_t>();
        state.sent = data.value("sent", std::uint64_t(0));
        return state;
    } catch (...) { return {}; }
}

using ChunkMask = std::bitset<256>;
class SharePlan {
public:
    using Clock = std::chrono::steady_clock;
    // A chunk is often recorded a few times while the world around it loads.
    static constexpr auto rest = std::chrono::seconds(5);
    struct Work {
        common::MapRegionAt region;
        ChunkMask chunks;        // These, whenever they were recorded
        std::uint64_t since = 0; // Unix milliseconds: they were recorded from then on
        bool old = false;        // Or all that are due (ShareState::due)
    };
    void clear() { *this = {}; }
    void recorded(common::MapRegionAt const& at, std::uint8_t index, Clock::time_point now, std::uint64_t since) {
        marks.try_emplace(at, Mark{{}, now + rest, since}).first->second.chunks.set(index);
    }
    // Chosen by the player: goes at once.
    void chosen(common::MapRegionAt const& at, ChunkMask const& chunks, Clock::time_point now, std::uint64_t since) {
        if (chunks.none()) return;
        auto& mark = marks.try_emplace(at, Mark{{}, now, since}).first->second;
        mark.chunks |= chunks;
        mark.due = std::min(mark.due, now);
    }
    // The surface before the caves: it is what a map shows first, and a large record takes minutes.
    void record(std::vector<common::MapRegionAt> regions) {
        std::ranges::stable_partition(regions, [](auto const& at) { return at.band == common::MapRegionAt::noBand; });
        old.assign(regions.begin(), regions.end());
    }
    std::optional<Work> next(Clock::time_point now) {
        auto due = marks.end();
        for (auto it = marks.begin(); it != marks.end(); ++it)
            if (it->second.due <= now && (due == marks.end() || it->second.due < due->second.due)) due = it;
        if (due != marks.end()) {
            Work work{due->first, due->second.chunks, due->second.since, false};
            marks.erase(due);
            return work;
        }
        if (old.empty()) return {};
        Work work{old.front(), {}, 0, true};
        old.pop_front();
        return work;
    }
    // Could not be read yet: a little later.
    void again(Work const& work, Clock::time_point now) {
        if (work.old) return old.push_back(work.region);
        auto& mark = marks.try_emplace(work.region, Mark{{}, now + rest, work.since}).first->second;
        mark.chunks |= work.chunks;
        mark.since = std::min(mark.since, work.since);
    }
    // The earliest `since` of the marks.
    std::optional<std::uint64_t> oldest() const {
        std::optional<std::uint64_t> out;
        for (auto const& [at, mark] : marks) out = std::min(out.value_or(mark.since), mark.since);
        return out;
    }
    bool empty() const { return marks.empty() && old.empty(); }
    std::size_t oldLeft() const { return old.size(); }
private:
    struct Mark { ChunkMask chunks; Clock::time_point due; std::uint64_t since; };
    std::map<common::MapRegionAt, Mark> marks;
    std::deque<common::MapRegionAt> old;
};
// The chunks an area of blocks (its ends included) touches, by region.
inline std::map<common::MapRegionAt, ChunkMask> chunksOf(MapLayer layer, int x0, int z0, int x1, int z1) {
    std::map<common::MapRegionAt, ChunkMask> out;
    for (int z = floorDiv(std::min(z0, z1), 16); z <= floorDiv(std::max(z0, z1), 16); ++z)
        for (int x = floorDiv(std::min(x0, x1), 16); x <= floorDiv(std::max(x0, x1), 16); ++x)
            out[sharedAt(layer, regionOfChunk({x, z}))].set(chunkIndex({x, z}));
    return out;
}
}
