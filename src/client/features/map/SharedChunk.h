#pragma once
#include "common/SharedMap.h"
#include "features/map/MapRegionFormat.h"
#include "features/schematic/Nbt.h"

// One chunk of the map as players send it to each other (docs/SHARED-MAP.md
// "A chunk's bytes"). Pure. What is unpacked came from another player: it is
// bounded before anything is allocated, and a block's description is let
// through only in the shape the game's own have, since the game reads it later.
namespace lamium::map {
inline constexpr std::uint8_t sharedChunkFormat = 1;
inline constexpr size_t maxSharedChunkRaw = 64 * 1024, maxSharedState = 1024;
// States only other players know take their own share of the table, which
// lasts as long as the game: they never crowd out one's own.
inline constexpr size_t maxForeignStates = 8192;

// As the game describes a block state: name, states with plain values, version.
inline bool soundState(std::string_view bytes) {
    using namespace schematic::nbt;
    if (bytes.empty() || bytes.size() > maxSharedState) return false;
    try {
        auto const root = read({reinterpret_cast<std::uint8_t const*>(bytes.data()), bytes.size()}, 64 * 1024);
        bool name = false, states = false;
        for (auto const& [key, tag] : root.compound.entries) {
            if (key == "name" && !name) {
                auto const* text = tag.as<std::string>();
                name = text && !text->empty() && common::plainText(*text);
                if (!name) return false;
            } else if (key == "states" && !states) {
                auto const* values = tag.as<Compound>();
                if (!values) return false;
                for (auto const& [state, value] : values->entries)
                    if (value.type() != Type::Byte && value.type() != Type::Int && value.type() != Type::String) return false;
                states = true;
            } else if (key != "version" || tag.type() != Type::Int) return false;
        }
        return name && states && write(root) == bytes;
    } catch (...) { return false; }
}

class SharedChunkCodec {
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> compressor{ZSTD_createCCtx(), ZSTD_freeCCtx};
    std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> decompressor{ZSTD_createDCtx(), ZSTD_freeDCtx};
    std::optional<std::string> packed(std::array<Column, 256> const& columns, bool withBlocks);
public:
    // Nothing when no column is recorded. One too large with its blocks goes with its colors alone.
    std::optional<std::string> pack(std::array<Column, 256> const& columns) {
        if (std::ranges::none_of(columns, [](Column const& c) { return c.color >> 24; })) return std::nullopt;
        auto bytes = packed(columns, true);
        return bytes ? bytes : packed(columns, false);
    }
    std::optional<std::array<Column, 256>> unpack(std::string_view bytes);
};
inline std::optional<std::string> SharedChunkCodec::packed(std::array<Column, 256> const& columns, bool withBlocks) {
    using regionFormat::put;
    // An entry for each color and what it came from, as in a region's file.
    std::vector<Column> palette;
    std::string indices;
    for (auto column : columns) {
        if (!(column.color >> 24)) column = {};
        if (!withBlocks) {
            column.block = 0;
            column.tint = {};
        }
        auto const at = std::ranges::find_if(palette, [&](Column const& p) {
            return p.color == column.color && p.block == column.block && p.tint == column.tint;
        });
        put(indices, static_cast<std::uint64_t>(at - palette.begin()), 1);
        if (at == palette.end()) palette.push_back(column);
    }
    std::vector<std::uint16_t> blocks;
    for (auto const& entry : palette)
        if (entry.block && std::ranges::find(blocks, entry.block) == blocks.end()) blocks.push_back(entry.block);
    std::string raw;
    put(raw, palette.size() - 1, 1);
    put(raw, blocks.size(), 2);
    for (auto const block : blocks) {
        auto const state = blockStates().state(block);
        if (state.size() > maxSharedState) return std::nullopt;
        put(raw, state.size(), 2);
        raw += state;
    }
    auto const plane = [&](auto value) { for (auto const& entry : palette) put(raw, static_cast<std::uint64_t>(value(entry)), 1); };
    auto const number = [&](Column const& e) {
        return e.block ? static_cast<int>(std::ranges::find(blocks, e.block) - blocks.begin()) + 1 : 0;
    };
    plane([](Column const& e) { return e.color >> 24 ? 1 : 0; });
    for (int channel = 0; channel < 3; ++channel) plane([&](Column const& e) { return (e.color >> (8 * channel)) & 255; });
    plane([&](Column const& e) { return number(e) & 255; });
    plane([&](Column const& e) { return number(e) >> 8; });
    plane([](Column const& e) { return e.tint.r; });
    plane([](Column const& e) { return e.tint.g; });
    plane([](Column const& e) { return e.tint.b; });
    raw += indices;
    std::string low, high;
    for (size_t i = 0; i < 256; ++i) {
        auto const at = [&](size_t j) { return columns[j].color >> 24 ? static_cast<std::uint16_t>(columns[j].height) : std::uint16_t(0); };
        auto const before = i % 16 ? at(i - 1) : i >= 16 ? at(i - 16) : std::uint16_t(0);
        auto const delta = static_cast<std::uint16_t>(at(i) - before);
        auto const zigzag = static_cast<std::uint16_t>((delta << 1) ^ (delta & 0x8000 ? 0xFFFF : 0));
        put(low, zigzag & 255, 1);
        put(high, zigzag >> 8, 1);
    }
    raw += low + high;
    if (raw.size() > maxSharedChunkRaw) return std::nullopt;
    if (!compressor) throw std::bad_alloc();
    std::string out(1 + ZSTD_compressBound(raw.size()), '\0');
    out[0] = static_cast<char>(sharedChunkFormat);
    auto const n = ZSTD_compressCCtx(compressor.get(), out.data() + 1, out.size() - 1, raw.data(), raw.size(), 9);
    if (ZSTD_isError(n)) throw std::runtime_error(ZSTD_getErrorName(n));
    if (1 + n > common::maxMapChunk) return std::nullopt;
    out.resize(1 + n);
    return out;
}
inline std::optional<std::array<Column, 256>> SharedChunkCodec::unpack(std::string_view bytes) {
    using regionFormat::get;
    if (bytes.size() < 2 || static_cast<std::uint8_t>(bytes[0]) != sharedChunkFormat) return std::nullopt;
    bytes.remove_prefix(1);
    auto const size = ZSTD_getFrameContentSize(bytes.data(), bytes.size());
    if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN || size > maxSharedChunkRaw) return std::nullopt;
    if (ZSTD_findFrameCompressedSize(bytes.data(), bytes.size()) != bytes.size()) return std::nullopt;
    if (!decompressor) throw std::bad_alloc();
    std::string raw(static_cast<size_t>(size), '\0');
    if (ZSTD_decompressDCtx(decompressor.get(), raw.data(), raw.size(), bytes.data(), bytes.size()) != raw.size() || raw.size() < 3) return std::nullopt;
    size_t const p = static_cast<std::uint8_t>(raw[0]) + size_t(1);
    size_t const count = static_cast<size_t>(get(raw, 1, 2));
    if (count > p) return std::nullopt;
    std::vector<std::string_view> states;
    size_t at = 3;
    for (size_t i = 0; i < count; ++i) {
        if (raw.size() - at < 2) return std::nullopt;
        auto const length = static_cast<size_t>(get(raw, at, 2));
        at += 2;
        if (raw.size() - at < length) return std::nullopt;
        states.push_back(std::string_view(raw).substr(at, length));
        at += length;
    }
    if (raw.size() - at != 9 * p + 3 * 256) return std::nullopt;
    auto const byte = [&](size_t i) { return static_cast<std::uint8_t>(raw[at + i]); };
    std::vector<Column> palette(p);
    std::vector<std::uint16_t> ids(count, 0);
    std::vector<bool> asked(count, false);
    for (size_t i = 0; i < p; ++i) {
        if (byte(i) > 1) return std::nullopt;
        if (!byte(i)) continue;
        auto& entry = palette[i];
        entry.color = packColor(byte(p + i), byte(2 * p + i), byte(3 * p + i));
        size_t const block = byte(4 * p + i) | size_t(byte(5 * p + i)) << 8;
        if (block > count) return std::nullopt;
        if (!block) continue;
        if (!asked[block - 1]) {
            asked[block - 1] = true;
            // One that is not sound leaves the color it came with.
            auto const state = states[block - 1];
            ids[block - 1] = blockStates().find(state);
            if (!ids[block - 1] && soundState(state)) ids[block - 1] = blockStates().internForeign(state, maxForeignStates);
        }
        if (!ids[block - 1]) continue;
        entry.block = ids[block - 1];
        entry.tint = {byte(6 * p + i), byte(7 * p + i), byte(8 * p + i)};
    }
    at += 9 * p;
    std::array<Column, 256> columns{};
    std::array<std::uint16_t, 256> heights{};
    bool any = false;
    for (size_t i = 0; i < 256; ++i) {
        if (byte(i) >= p) return std::nullopt;
        columns[i] = palette[byte(i)];
        auto const v = static_cast<std::uint16_t>(byte(256 + i) | byte(512 + i) << 8);
        auto const delta = static_cast<std::uint16_t>((v >> 1) ^ (v & 1 ? 0xFFFF : 0));
        heights[i] = static_cast<std::uint16_t>((i % 16 ? heights[i - 1] : i >= 16 ? heights[i - 16] : 0) + delta);
        if (!(columns[i].color >> 24)) continue;
        columns[i].height = std::bit_cast<std::int16_t>(heights[i]);
        any = true;
    }
    return any ? std::optional(columns) : std::nullopt;
}
}
