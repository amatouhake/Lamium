#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <tuple>

namespace lamium::map {
// A link to an external seed map (BACKLOG L-82): ChunkBase's seed map opened
// at a place for this world's seed and game version. Pure.

// Bedrock versions as ChunkBase names its maps, newest first: each map
// covers versions from its own up to the next one. Versions are compared as
// (a, b, c): "26.50" is {26, 50, 0}, "1.21.120" is {1, 21, 120}.
struct SeedMapVersion {
    std::array<int, 3> from;
    std::string_view id;
};
inline constexpr auto seedMapVersions = std::to_array<SeedMapVersion>({
    {{26, 50, 0}, "bedrock_26_50"},
    {{26, 30, 0}, "bedrock_26_30"},
    {{26, 0, 0}, "bedrock_26_0"},
    {{1, 21, 120}, "bedrock_1_21_120"},
    {{1, 21, 110}, "bedrock_1_21_110"},
    {{1, 21, 90}, "bedrock_1_21_90"},
    {{1, 21, 60}, "bedrock_1_21_60"},
    {{1, 21, 50}, "bedrock_1_21_50"},
    {{1, 21, 0}, "bedrock_1_21"},
    {{1, 20, 60}, "bedrock_1_20_60"},
    {{1, 20, 0}, "bedrock_1_20"},
    {{1, 19, 0}, "bedrock_1_19"},
    {{1, 18, 0}, "bedrock_1_18"},
    {{1, 17, 0}, "bedrock_1_17"},
    {{1, 16, 0}, "bedrock_1_16"},
    {{1, 14, 0}, "bedrock_1_14"},
});
// The game reports 26.x releases as 1.26.x; ChunkBase calls them 26.x.
inline std::array<int, 3> seedMapVersionOf(int major, int minor, int patch) {
    if (major == 1 && minor >= 26) return {minor, patch, 0};
    return {major, minor, patch};
}
// The map for a version: the newest one not newer than it. A version newer
// than every known map takes the newest (an unknown id would silently open
// a Java map); an older one the oldest.
inline std::string_view seedMapPlatform(int major, int minor, int patch) {
    auto version = seedMapVersionOf(major, minor, patch);
    for (auto const& entry : seedMapVersions)
        if (std::tie(entry.from[0], entry.from[1], entry.from[2]) <= std::tie(version[0], version[1], version[2]))
            return entry.id;
    return seedMapVersions.back().id;
}
inline std::string_view seedMapDimension(int dimension) {
    return dimension == 1 ? "nether" : dimension == 2 ? "end" : "overworld";
}
// Bedrock shows seeds as signed 64-bit numbers.
inline std::string seedText(std::uint64_t seed) { return std::to_string(static_cast<std::int64_t>(seed)); }
// ChunkBase's zoom for a scale in screen pixels per block. Measured in a
// browser 2026-10-01: log2(pixels per block) = 4 * zoom - 4 (zoom 1 is one
// pixel per block, 0.5 a quarter), and it stops at 1.75 (8 pixels).
inline double seedMapZoom(double pixelsPerBlock) {
    if (!(pixelsPerBlock > 0) || !std::isfinite(pixelsPerBlock)) return 1;
    double zoom = (std::log2(pixelsPerBlock) + 4) / 4;
    return std::round(std::clamp(zoom, 0.0, 1.75) * 1000) / 1000;
}
inline std::string seedMapUrl(std::uint64_t seed, std::string_view platform, int dimension, int x, int z,
                              double zoom = 1) {
    return std::format("https://www.chunkbase.com/apps/seed-map#seed={}&platform={}&dimension={}&x={}&z={}&zoom={}",
                       seedText(seed), platform, seedMapDimension(dimension), x, z, zoom);
}

// WKD's World Explorer (L-460), the other choice. It reads plain query
// parameters (undocumented; read from its script 2026-12-07), so seed and
// place reach its server, unlike ChunkBase's fragment. Its Bedrock versions
// by id, newest first; an id it does not know opens its latest silently.
inline constexpr auto wkdVersions = std::to_array<SeedMapVersion>({
    {{26, 66, 0}, "26.66"}, {{26, 63, 0}, "26.63"}, {{26, 62, 0}, "26.62"}, {{26, 60, 0}, "26.60"},
    {{26, 52, 0}, "26.52"}, {{26, 51, 0}, "26.51"}, {{26, 50, 0}, "26.50"}, {{26, 45, 0}, "26.45"},
    {{26, 40, 0}, "26.40"}, {{26, 30, 0}, "26.30"}, {{26, 23, 0}, "26.23"}, {{26, 20, 0}, "26.20"},
    {{26, 0, 0}, "26.0"}, {{1, 21, 132}, "1.21.132"}, {{1, 21, 120}, "1.21.120"}, {{1, 21, 114}, "1.21.114"},
    {{1, 21, 111}, "1.21.111"}, {{1, 21, 101}, "1.21.101"}, {{1, 21, 90}, "1.21.90"}, {{1, 21, 84}, "1.21.84"},
    {{1, 21, 80}, "1.21.80"}, {{1, 21, 73}, "1.21.73"}, {{1, 21, 70}, "1.21.70"}, {{1, 21, 60}, "1.21.60"},
    {{1, 21, 50}, "1.21.50"}, {{1, 21, 40}, "1.21.40"}, {{1, 21, 20}, "1.21.20"}, {{1, 21, 0}, "1.21"},
    {{1, 20, 0}, "1.20"},
});
// The same rule as ChunkBase's maps: the newest not newer than the game.
inline std::string_view wkdVersion(int major, int minor, int patch) {
    auto version = seedMapVersionOf(major, minor, patch);
    for (auto const& entry : wkdVersions)
        if (std::tie(entry.from[0], entry.from[1], entry.from[2]) <= std::tie(version[0], version[1], version[2]))
            return entry.id;
    return wkdVersions.back().id;
}
// WKD numbers the Nether -1 and the End 1.
inline int wkdDimension(int dimension) { return dimension == 1 ? -1 : dimension == 2 ? 1 : 0; }
// Its zoom is screen pixels per block; it keeps the view within its own limits.
inline double wkdZoom(double pixelsPerBlock) {
    if (!(pixelsPerBlock > 0) || !std::isfinite(pixelsPerBlock)) return 1;
    return std::round(std::clamp(pixelsPerBlock, .001, 32.0) * 1000) / 1000;
}
// The place is also sent as the selected point, so the site marks it.
inline std::string wkdUrl(std::uint64_t seed, std::string_view version, int dimension, int x, int z, double zoom = 1) {
    return std::format("https://wkd.gg/minecraft/world-explorer/?seed={}&edition=bedrock&version={}&dimension={}"
                       "&x={}&z={}&zoom={}&px={}&pz={}",
                       seedText(seed), version, wkdDimension(dimension), x, z, zoom, x, z);
}
}
