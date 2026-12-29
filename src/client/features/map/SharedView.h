#pragma once
#include "features/map/MapAreaImage.h"
#include "features/map/SharePlan.h"
#include "features/map/WorldMapView.h"
#include "features/sharing/MapExchange.h"
#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <vector>

// What others shared, as the maps show it (docs/SHARED-MAP.md "What shows"). Pure.
namespace lamium::map {
// Puts a shared chunk under one's own record. True when any of it shows.
inline bool fillUnder(RegionData& own, ChunkKey chunk, std::array<Column, 256> const& shared) {
    bool any = false;
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) {
            auto const& column = shared[static_cast<size_t>(z * 16 + x)];
            auto const i = static_cast<size_t>(regionIndex(chunk.x * 16 + x, chunk.z * 16 + z));
            if (!(column.color >> 24) || own.colors[i] >> 24) continue;
            own.set(i, column);
            any = true;
        }
    return any;
}
using SharedRegions = std::map<common::MapRegionAt, sharing::MapExchange::Region>;
// The layer's regions an area of blocks touches, the nearest to its middle first.
inline std::vector<common::MapRegionAt> sharedIn(SharedRegions const& all, MapLayer layer, area_image::Area area) {
    if (area.width() <= 0 || area.height() <= 0) return {};
    auto const from = regionOfBlock(area.x0, area.z0), to = regionOfBlock(area.x1 - 1, area.z1 - 1);
    std::vector<common::MapRegionAt> out;
    auto const first = sharedAt(layer, {from.x, std::numeric_limits<int>::min()});
    for (auto it = all.lower_bound(first); it != all.end() && it->first.dimension == first.dimension && it->first.band == first.band && it->first.x <= to.x; ++it)
        if (it->first.z >= from.z && it->first.z <= to.z) out.push_back(it->first);
    auto const far = [&](common::MapRegionAt const& at) {
        double const dx = (at.x + .5) * regionBlocks - (double(area.x0) + area.x1) / 2, dz = (at.z + .5) * regionBlocks - (double(area.z0) + area.z1) / 2;
        return dx * dx + dz * dz;
    };
    std::stable_sort(out.begin(), out.end(), [&](auto const& a, auto const& b) { return far(a) < far(b); });
    return out;
}
// How far each layer reaches, also where nothing of it came yet: the map can be zoomed out to it.
inline std::map<std::pair<int, int>, ExploredIndex::Bounds> sharedReach(SharedRegions const& all) {
    std::map<std::pair<int, int>, ExploredIndex::Bounds> out;
    for (auto const& [at, region] : all) {
        ExploredIndex::Bounds const here{at.x * regionBlocks, at.z * regionBlocks, (at.x + 1) * regionBlocks, (at.z + 1) * regionBlocks};
        auto& b = out.try_emplace({at.dimension, at.band}, here).first->second;
        b = {std::min(b.x0, here.x0), std::min(b.z0, here.z0), std::max(b.x1, here.x1), std::max(b.z1, here.z1)};
    }
    return out;
}
inline std::optional<ExploredIndex::Bounds> together(std::optional<ExploredIndex::Bounds> const& a, std::optional<ExploredIndex::Bounds> const& b) {
    if (!a || !b) return a ? a : b;
    return ExploredIndex::Bounds{std::min(a->x0, b->x0), std::min(a->z0, b->z0), std::max(a->x1, b->x1), std::max(a->z1, b->z1)};
}
}
