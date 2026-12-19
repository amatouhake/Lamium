#pragma once
#include "features/map/MapMarks.h"
#include "features/map/MapRegion.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Saving an area of the world map as an image (BACKLOG L-462): Shift + left
// drag chooses the area, the image is one pixel per block of the terrain
// shown, composed from the map's regions. Pure; MapStore.cpp composes and
// MapImageExport.cpp writes the PNG.
namespace lamium::map::area_image {
// World blocks [x0, x1) by [z0, z1).
struct Area {
    int x0 = 0, z0 = 0, x1 = 0, z1 = 0;
    int width() const { return x1 - x0; }
    int height() const { return z1 - z0; }
    std::int64_t pixels() const { return std::int64_t(width()) * height(); }
    bool contains(double x, double z) const { return x >= x0 && x < x1 && z >= z0 && z < z1; }
    bool operator==(Area const&) const = default;
};
// The blocks under both ends of a drag (world positions, either order), both included.
inline Area fromDrag(double ax, double az, double bx, double bz) {
    auto block = [](double v) { return static_cast<int>(std::floor(std::clamp(v, -3.0e7, 3.0e7))); };
    return {block(std::min(ax, bx)), block(std::min(az, bz)), block(std::max(ax, bx)) + 1, block(std::max(az, bz)) + 1};
}
// The whole image is held to write the PNG (4 bytes a pixel, 256 MiB here; maintainer 2026-12-08).
inline constexpr int limitSide = 8192;
inline constexpr std::int64_t maxPixels = std::int64_t(limitSide) * limitSide;
inline bool fits(Area a) { return a.width() > 0 && a.height() > 0 && a.pixels() <= maxPixels; }

// One region's part of the image: the block square [fromX, fromX + width) by
// [fromZ, fromZ + height) inside the region, drawn at (toX, toZ) of the image.
struct Piece {
    RegionKey region;
    int fromX = 0, fromZ = 0, toX = 0, toZ = 0, width = 0, height = 0;
    bool operator==(Piece const&) const = default;
};
// Every region the area touches, row by row from the north-west.
inline std::vector<Piece> plan(Area a) {
    std::vector<Piece> pieces;
    if (a.width() <= 0 || a.height() <= 0) return pieces;
    auto first = regionOfBlock(a.x0, a.z0), last = regionOfBlock(a.x1 - 1, a.z1 - 1);
    for (int rz = first.z; rz <= last.z; ++rz)
        for (int rx = first.x; rx <= last.x; ++rx) {
            int bx0 = std::max(a.x0, rx * regionBlocks), bx1 = std::min(a.x1, (rx + 1) * regionBlocks);
            int bz0 = std::max(a.z0, rz * regionBlocks), bz1 = std::min(a.z1, (rz + 1) * regionBlocks);
            pieces.push_back({{rx, rz}, bx0 - rx * regionBlocks, bz0 - rz * regionBlocks, bx0 - a.x0, bz0 - a.z0,
                              bx1 - bx0, bz1 - bz0});
        }
    return pieces;
}
// A region's pixels (shadeRegion: one per block) into its piece of the image.
// True when any pixel drawn was recorded.
inline bool blit(std::vector<std::uint32_t>& image, int imageWidth, std::vector<std::uint32_t> const& shaded, Piece const& p) {
    if (shaded.size() != static_cast<size_t>(regionColumns) || imageWidth <= 0) return false;
    bool recorded = false;
    for (int z = 0; z < p.height; ++z) {
        auto from = shaded.begin() + (p.fromZ + z) * regionBlocks + p.fromX;
        auto to = static_cast<size_t>(p.toZ + z) * static_cast<size_t>(imageWidth) + static_cast<size_t>(p.toX);
        if (to + static_cast<size_t>(p.width) > image.size()) return recorded;
        std::copy(from, from + p.width, image.begin() + static_cast<std::ptrdiff_t>(to));
        recorded = recorded || std::any_of(from, from + p.width, [](std::uint32_t c) { return c >> 24; });
    }
    return recorded;
}

// `<dimension>_<x>_<z>_<date-time>.png`, the area's north-west corner.
inline std::string dimensionWord(int dimension) {
    switch (dimension) {
    case 0: return "overworld";
    case 1: return "nether";
    case 2: return "end";
    default: return std::format("dimension{}", dimension);
    }
}
// The world's name as the start of a Windows file name: formatting codes
// dropped, what a file name cannot hold replaced with "_", no edge spaces or
// trailing dots, at most worldBytes bytes of whole characters. Empty when
// nothing is left.
inline constexpr size_t worldBytes = 40;
inline std::string worldWord(std::string_view name) {
    std::string out;
    for (size_t i = 0; i < name.size(); ++i) {
        auto c = static_cast<unsigned char>(name[i]);
        if (name.substr(i, 2) == "\xC2\xA7") { // a formatting code: the section sign and the character after it
            i += 2;
            while (i + 1 < name.size() && (static_cast<unsigned char>(name[i + 1]) & 0xC0) == 0x80) ++i;
            continue;
        }
        bool const bad = c < 0x20 || c == 0x7F || std::string_view("<>:\"/\\|?*").find(static_cast<char>(c)) != std::string_view::npos;
        out += bad ? '_' : static_cast<char>(c);
    }
    if (out.size() > worldBytes) {
        size_t cut = worldBytes;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
        out.resize(cut);
    }
    auto first = out.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    out.erase(0, first);
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    if (out.find_first_not_of('_') == std::string::npos) return {};
    return out;
}
inline std::string fileName(std::string_view world, int dimension, Area a, std::tm const& local) {
    auto const lead = worldWord(world);
    return std::format("{}{}_{}_{}_{:04}{:02}{:02}-{:02}{:02}{:02}.png", lead.empty() ? "" : lead + "_", dimensionWord(dimension), a.x0, a.z0,
                       local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
}
// A name no file has yet: "_2", "_3"... before the extension.
template <class Exists>
std::string uniqueName(std::string const& name, Exists exists) {
    if (!exists(name)) return name;
    auto dot = name.rfind('.');
    auto stem = name.substr(0, dot), extension = dot == std::string::npos ? std::string() : name.substr(dot);
    for (int n = 2; n < 1000; ++n)
        if (auto next = std::format("{}_{}{}", stem, n, extension); !exists(next)) return next;
    return name;
}

// A mark where the world map draws it, in world blocks: a point (its place
// twice) or a footprint.
struct WorldMark {
    MarkKey key;
    double x0 = 0, z0 = 0, x1 = 0, z1 = 0;
};
// The marks the area takes into the side list's selection (L-190): a point
// inside it, a footprint it overlaps, of every kind the caller included. The
// list stays when it can show them all: All always, one kind when they are
// all of it (L-491). Otherwise it shows their kind, or All when they are
// mixed. An empty area keeps the list it had (L-489).
struct Taken {
    int listKind = 0;
    std::vector<MarkKey> keys;
};
inline Taken marksInside(std::span<WorldMark const> marks, Area a, int listed) {
    auto inside = [&](WorldMark const& m) {
        if (pointLayer(m.key.layer)) return a.contains(m.x0, m.z0);
        return m.x0 < a.x1 && m.z0 < a.z1 && m.x1 > a.x0 && m.z1 > a.z0;
    };
    Taken taken{clampShownList(listed), {}};
    for (auto const& m : marks)
        if (inside(m) && std::find(taken.keys.begin(), taken.keys.end(), m.key) == taken.keys.end())
            taken.keys.push_back(m.key);
    if (taken.keys.empty()) return taken;
    int const first = listKind(taken.keys.front().layer);
    bool const one = std::ranges::all_of(taken.keys, [&](MarkKey key) { return listKind(key.layer) == first; });
    if (taken.listKind == allKinds || (one && taken.listKind == first)) return taken;
    taken.listKind = one ? first : allKinds;
    return taken;
}
}
