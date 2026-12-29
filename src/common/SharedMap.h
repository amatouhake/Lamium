#pragma once
#include "common/Shared.h"
#include <compare>
#include <limits>

namespace lamium::common {
// The recorded map everyone on the server shares (docs/SHARED-MAP.md), by the
// unit the client saves: 256x256 blocks of one layer, 16x16 chunks. A chunk's
// bytes are the clients' own; the server side keeps them as they came. A chunk
// that was put or taken back has a new, higher `change`, so a client asks only
// for what is newer than what it has.
inline constexpr std::size_t maxMapChunk = 8 * 1024, mapBody = 28 * 1024, mapChunks = 256, mapRegionsPerMessage = 1000;
inline constexpr std::uint32_t unknownAge = std::numeric_limits<std::uint32_t>::max();
inline constexpr std::size_t mapChunkHead = 18; // What one takes in a message beside its bytes, at most; `mapBody` counts both.

struct MapRegionAt {
    static constexpr std::int16_t noBand = std::numeric_limits<std::int16_t>::min();
    std::int32_t dimension = 0;
    std::int16_t band = noBand; // A cave layer's floor(y / 16); noBand: the surface
    std::int32_t x = 0, z = 0;  // In regions
    auto operator<=>(MapRegionAt const&) const = default;
};
inline bool sound(MapRegionAt const& at) {
    constexpr int most = sharedCoordinateLimit / 256 + 1;
    return at.dimension >= 0 && (at.band == MapRegionAt::noBand || (at.band >= -128 && at.band < 128))
        && at.x >= -most && at.x <= most && at.z >= -most && at.z <= most;
}
inline void putRegion(WireWriter& out, MapRegionAt const& at) {
    out.number(at.dimension);
    out.number(at.band);
    out.number(at.x);
    out.number(at.z);
}
inline MapRegionAt takeRegion(WireReader& in) {
    MapRegionAt at;
    at.dimension = in.number<std::int32_t>();
    at.band = in.number<std::int16_t>();
    at.x = in.number<std::int32_t>();
    at.z = in.number<std::int32_t>();
    return at;
}

// Put: chunks of one region. List: the regions changed after `after`, and from
// then on news of others. Get: a region's chunks changed after `after`.
// TakeBack: everything this player shared goes; asked again until it is done, always with the number the
// player's client gave it, so that asking once more is not taken for a new wish.
enum class MapAsk : std::uint8_t { Put, List, Get, TakeBack, Count };
struct MapChunk {
    std::uint8_t index = 0;         // z * 16 + x
    std::uint32_t age = unknownAge; // Seconds since it was recorded: no player's clock is trusted
    std::uint16_t revision = 0;     // The recording Lamium's column revision
    std::string bytes;
    bool operator==(MapChunk const&) const = default;
};
struct MapRequest {
    std::uint32_t id = 0; // Never 0
    MapAsk ask = MapAsk::List;
    MapRegionAt region;           // Put and Get
    std::uint64_t after = 0;      // List and Get; a TakeBack's number
    std::vector<MapChunk> chunks; // Put: by index, at least one
    bool operator==(MapRequest const&) const = default;
};
inline std::string encode(MapRequest const& request) {
    WireWriter out;
    out.number(request.id);
    out.number(static_cast<std::uint8_t>(request.ask));
    if (request.ask == MapAsk::Put || request.ask == MapAsk::Get) putRegion(out, request.region);
    if (request.ask != MapAsk::Put) out.number(request.after);
    if (request.ask == MapAsk::Put) {
        out.number(static_cast<std::uint16_t>(request.chunks.size()));
        for (auto const& chunk : request.chunks) {
            out.number(chunk.index);
            out.number(chunk.age);
            out.number(chunk.revision);
            out.text(chunk.bytes, maxMapChunk);
        }
    }
    return out.take();
}
inline std::optional<MapRequest> decodeMapRequest(std::string_view bytes) {
    WireReader in(bytes);
    MapRequest request;
    request.id = in.number<std::uint32_t>();
    auto const ask = in.number<std::uint8_t>();
    if (!in.ok() || request.id == 0 || ask >= static_cast<std::uint8_t>(MapAsk::Count)) return std::nullopt;
    request.ask = static_cast<MapAsk>(ask);
    if (request.ask == MapAsk::Put || request.ask == MapAsk::Get) request.region = takeRegion(in);
    if (request.ask != MapAsk::Put) request.after = in.number<std::uint64_t>();
    if (!in.ok() || !sound(request.region)) return std::nullopt;
    if (request.ask == MapAsk::Put) {
        std::size_t const count = in.number<std::uint16_t>();
        if (count == 0 || count > mapChunks) return std::nullopt;
        for (std::size_t i = 0; i < count && in.ok(); ++i) {
            MapChunk chunk;
            chunk.index = in.number<std::uint8_t>();
            chunk.age = in.number<std::uint32_t>();
            chunk.revision = in.number<std::uint16_t>();
            chunk.bytes = in.text(maxMapChunk);
            // In order, so none is there twice.
            if (chunk.bytes.empty() || (!request.chunks.empty() && chunk.index <= request.chunks.back().index)) return std::nullopt;
            request.chunks.push_back(std::move(chunk));
        }
    }
    if (!in.finished()) return std::nullopt;
    return request;
}

// Done: all of it. Working: a TakeBack still under way. Busy: ask again a little
// later. Full: the server keeps no more. Refused: not allowed.
enum class MapStatus : std::uint8_t { Done, Working, Busy, Full, Refused, Count };
struct MapRegionNews {
    MapRegionAt region;
    std::uint64_t latest = 0; // Its last change
    bool operator==(MapRegionNews const&) const = default;
};
struct SharedChunk {
    std::uint8_t index = 0;
    std::uint64_t change = 0;
    std::uint32_t age = unknownAge;
    std::uint16_t revision = 0;
    std::uint8_t by = 0; // In `names`
    std::string bytes;   // Empty: it was taken back
    bool operator==(SharedChunk const&) const = default;
};
struct MapReply {
    std::uint32_t id = 0; // 0: news, as a List's answer
    MapAsk ask = MapAsk::List;
    MapStatus status = MapStatus::Done;
    bool more = false;                  // List and Get: ask on after the last one here
    std::vector<MapRegionNews> regions; // List: by change
    MapRegionAt region;                 // Put and Get
    std::uint64_t latest = 0;           // Get: the region's; 0 when nothing is shared there
    std::vector<std::string> names;     // Get
    std::vector<SharedChunk> chunks;    // Get: by change
    bool operator==(MapReply const&) const = default;
};
inline std::string encode(MapReply const& reply) {
    WireWriter out;
    out.number(reply.id);
    out.number(static_cast<std::uint8_t>(reply.ask));
    out.number(static_cast<std::uint8_t>(reply.status));
    out.number(static_cast<std::uint8_t>(reply.more));
    if (reply.ask == MapAsk::List) {
        out.number(static_cast<std::uint16_t>(reply.regions.size()));
        for (auto const& news : reply.regions) {
            putRegion(out, news.region);
            out.number(news.latest);
        }
    }
    if (reply.ask == MapAsk::Put || reply.ask == MapAsk::Get) putRegion(out, reply.region);
    if (reply.ask == MapAsk::Get) {
        out.number(reply.latest);
        out.number(static_cast<std::uint8_t>(reply.names.size()));
        for (auto const& name : reply.names) out.text(name, maxPlayerName);
        out.number(static_cast<std::uint16_t>(reply.chunks.size()));
        for (auto const& chunk : reply.chunks) {
            out.number(chunk.index);
            out.number(chunk.change);
            out.number(chunk.age);
            out.number(chunk.revision);
            out.number(chunk.by);
            out.text(chunk.bytes, maxMapChunk);
        }
    }
    return out.take();
}
inline std::optional<MapReply> decodeMapReply(std::string_view bytes) {
    WireReader in(bytes);
    MapReply reply;
    reply.id = in.number<std::uint32_t>();
    auto const ask = in.number<std::uint8_t>(), status = in.number<std::uint8_t>(), more = in.number<std::uint8_t>();
    if (!in.ok() || ask >= static_cast<std::uint8_t>(MapAsk::Count) || status >= static_cast<std::uint8_t>(MapStatus::Count) || more > 1)
        return std::nullopt;
    reply.ask = static_cast<MapAsk>(ask);
    reply.status = static_cast<MapStatus>(status);
    reply.more = more != 0;
    if (reply.ask == MapAsk::List) {
        std::size_t const count = in.number<std::uint16_t>();
        if (count > mapRegionsPerMessage) return std::nullopt;
        for (std::size_t i = 0; i < count && in.ok(); ++i) {
            MapRegionNews news{takeRegion(in), 0};
            news.latest = in.number<std::uint64_t>();
            if (!sound(news.region) || news.latest <= (reply.regions.empty() ? 0 : reply.regions.back().latest)) return std::nullopt;
            reply.regions.push_back(news);
        }
    }
    if (reply.ask == MapAsk::Put || reply.ask == MapAsk::Get) reply.region = takeRegion(in);
    if (!in.ok() || !sound(reply.region)) return std::nullopt;
    if (reply.ask == MapAsk::Get) {
        reply.latest = in.number<std::uint64_t>();
        std::size_t const names = in.number<std::uint8_t>();
        for (std::size_t i = 0; i < names && in.ok(); ++i) {
            reply.names.push_back(in.text(maxPlayerName));
            if (!plainText(reply.names.back())) return std::nullopt;
        }
        std::size_t const count = in.number<std::uint16_t>();
        if (count > mapChunks) return std::nullopt;
        for (std::size_t i = 0; i < count && in.ok(); ++i) {
            SharedChunk chunk;
            chunk.index = in.number<std::uint8_t>();
            chunk.change = in.number<std::uint64_t>();
            chunk.age = in.number<std::uint32_t>();
            chunk.revision = in.number<std::uint16_t>();
            chunk.by = in.number<std::uint8_t>();
            chunk.bytes = in.text(maxMapChunk);
            if (!chunk.bytes.empty() && chunk.by >= names) return std::nullopt;
            if (chunk.change <= (reply.chunks.empty() ? 0 : reply.chunks.back().change) || chunk.change > reply.latest) return std::nullopt;
            reply.chunks.push_back(std::move(chunk));
        }
    }
    // Asking on goes from the last one here, so there must be one.
    if (reply.more && reply.regions.empty() && reply.chunks.empty()) return std::nullopt;
    if (!in.finished()) return std::nullopt;
    return reply;
}
}
