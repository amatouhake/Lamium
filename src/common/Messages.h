#pragma once
#include "common/Wire.h"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lamium::common {
// What Lamium's client and its server side say to each other. The server
// side only reads the world; what it is asked to keep is Lamium's own.
inline constexpr std::uint16_t protocolNumber = 1;
inline constexpr std::uint32_t containerContentsFeature = 1u << 0;
inline constexpr std::uint32_t serverPerformanceFeature = 1u << 1;
inline constexpr std::uint32_t sharedWaypointsFeature = 1u << 2;   // May see them
inline constexpr std::uint32_t changeWaypointsFeature = 1u << 3;   // May add, change and delete them
inline constexpr std::uint32_t forgetWaypointsFeature = 1u << 4;   // May delete them for good
// The same three for shapes.
inline constexpr std::uint32_t sharedShapesFeature = 1u << 5, changeShapesFeature = 1u << 6, forgetShapesFeature = 1u << 7;
// And for schematic placements, their files with them.
inline constexpr std::uint32_t sharedSchematicsFeature = 1u << 8, changeSchematicsFeature = 1u << 9, forgetSchematicsFeature = 1u << 10;
// The recorded map: see it, and share one's own.
inline constexpr std::uint32_t sharedMapFeature = 1u << 11, changeMapFeature = 1u << 12;
inline constexpr std::uint32_t playerPingsFeature = 1u << 13; // Every player's ping
// The upper half of a hello's features: served here, but only to operators, and this player is none.
constexpr std::uint32_t operatorsOnly(std::uint32_t feature) { return feature << 16; }
// How far from the player's body a container may be read, in blocks, unless
// the server's owner says otherwise.
inline constexpr float containerReach = 8;
inline constexpr float farthestContainerReach = 64; // The most the owner may set
inline constexpr std::size_t maxSlots = 54, maxName = 256, maxCustomName = 128;
inline constexpr std::size_t maxMessage = 32 * 1024;

struct Hello {
    std::uint16_t protocol = protocolNumber;
    std::uint32_t features = 0;
    bool operator==(Hello const&) const = default;
};
inline std::string encode(Hello const& hello) {
    WireWriter out;
    out.number(hello.protocol);
    out.number(hello.features);
    return out.take();
}
inline std::optional<Hello> decodeHello(std::string_view bytes) {
    WireReader in(bytes);
    Hello hello;
    hello.protocol = in.number<std::uint16_t>();
    hello.features = in.number<std::uint32_t>();
    if (!in.finished()) return std::nullopt;
    return hello;
}

struct BlockAt {
    int dimension = 0, x = 0, y = 0, z = 0;
    bool operator==(BlockAt const&) const = default;
};
struct ContainerRequest {
    std::uint32_t id = 0;
    BlockAt block;
    bool operator==(ContainerRequest const&) const = default;
};
inline std::string encode(ContainerRequest const& request) {
    WireWriter out;
    out.number(request.id);
    for (int value : {request.block.dimension, request.block.x, request.block.y, request.block.z}) out.number(value);
    return out.take();
}
inline std::optional<ContainerRequest> decodeContainerRequest(std::string_view bytes) {
    WireReader in(bytes);
    ContainerRequest request;
    request.id = in.number<std::uint32_t>();
    request.block.dimension = in.number<int>();
    request.block.x = in.number<int>();
    request.block.y = in.number<int>();
    request.block.z = in.number<int>();
    if (!in.finished()) return std::nullopt;
    return request;
}

enum class ContainerStatus : std::uint8_t {
    Contents,
    LootNotMade, // Its loot is decided when it is first opened; reading must not decide it.
    Unavailable, // Out of reach, another dimension, not loaded or no container it reads.
    Count
};
struct ContainerItem {
    std::uint8_t slot = 0;
    std::string name; // Item identifier
    std::int16_t aux = 0;
    std::uint8_t count = 0;
    std::string customName;
    bool operator==(ContainerItem const&) const = default;
};
// Where a large chest's other half lies, seen from the block asked about.
enum class OtherHalf : std::uint8_t { None, East, West, South, North, Count };
inline OtherHalf otherHalf(int dx, int dy, int dz) {
    if (dy != 0) return OtherHalf::None;
    if (dz == 0 && (dx == 1 || dx == -1)) return dx == 1 ? OtherHalf::East : OtherHalf::West;
    if (dx == 0 && (dz == 1 || dz == -1)) return dz == 1 ? OtherHalf::South : OtherHalf::North;
    return OtherHalf::None;
}
inline BlockAt halfAt(BlockAt block, OtherHalf half) {
    block.x += half == OtherHalf::East ? 1 : half == OtherHalf::West ? -1 : 0;
    block.z += half == OtherHalf::South ? 1 : half == OtherHalf::North ? -1 : 0;
    return block;
}
struct ContainerReply {
    std::uint32_t id = 0;
    ContainerStatus status = ContainerStatus::Unavailable;
    std::uint8_t slots = 0;           // How many the container has
    std::vector<ContainerItem> items; // The filled ones, in slot order
    OtherHalf half = OtherHalf::None;
    bool operator==(ContainerReply const&) const = default;
};
inline std::string encode(ContainerReply const& reply) {
    WireWriter out;
    out.number(reply.id);
    out.number(static_cast<std::uint8_t>(reply.status));
    out.number(reply.slots);
    auto const count = std::min(reply.items.size(), maxSlots);
    out.number(static_cast<std::uint8_t>(count));
    out.number(static_cast<std::uint8_t>(reply.half));
    for (std::size_t i = 0; i < count; ++i) {
        auto const& item = reply.items[i];
        out.number(item.slot);
        out.text(item.name, maxName);
        out.number(item.aux);
        out.number(item.count);
        out.text(item.customName, maxCustomName);
    }
    return out.take();
}
inline std::optional<ContainerReply> decodeContainerReply(std::string_view bytes) {
    WireReader in(bytes);
    ContainerReply reply;
    reply.id = in.number<std::uint32_t>();
    auto const status = in.number<std::uint8_t>();
    reply.slots = in.number<std::uint8_t>();
    std::size_t const count = in.number<std::uint8_t>();
    auto const half = in.number<std::uint8_t>();
    if (!in.ok() || status >= static_cast<std::uint8_t>(ContainerStatus::Count) || reply.slots > maxSlots
        || count > reply.slots || half >= static_cast<std::uint8_t>(OtherHalf::Count))
        return std::nullopt;
    reply.status = static_cast<ContainerStatus>(status);
    reply.half = static_cast<OtherHalf>(half);
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        ContainerItem item;
        item.slot = in.number<std::uint8_t>();
        item.name = in.text(maxName);
        item.aux = in.number<std::int16_t>();
        item.count = in.number<std::uint8_t>();
        item.customName = in.text(maxCustomName);
        // An identifier alone: the client's item keys may carry item data after it, which the game would parse.
        if (item.name.find('{') != std::string::npos) return std::nullopt;
        // In slot order, so no slot is named twice and none lies outside the container.
        if (item.slot >= reply.slots || (!reply.items.empty() && item.slot <= reply.items.back().slot)) return std::nullopt;
        reply.items.push_back(std::move(item));
    }
    if (!in.finished()) return std::nullopt;
    return reply;
}

struct PerformanceRequest {
    std::uint32_t id = 0;
    bool operator==(PerformanceRequest const&) const = default;
};
inline std::string encode(PerformanceRequest const& request) {
    WireWriter out;
    out.number(request.id);
    return out.take();
}
inline std::optional<PerformanceRequest> decodePerformanceRequest(std::string_view bytes) {
    WireReader in(bytes);
    PerformanceRequest const request{in.number<std::uint32_t>()};
    if (!in.finished()) return std::nullopt;
    return request;
}
// In hundredths, so no float crosses the wire: 1998 is 19.98.
// Asks for every player's ping (L-521).
struct PingsRequest {
    std::uint32_t id = 0;
    bool operator==(PingsRequest const&) const = default;
};
inline std::string encode(PingsRequest const& request) {
    WireWriter out;
    out.number(request.id);
    return out.take();
}
inline std::optional<PingsRequest> decodePingsRequest(std::string_view bytes) {
    WireReader in(bytes);
    PingsRequest const request{in.number<std::uint32_t>()};
    if (!in.finished()) return std::nullopt;
    return request;
}
struct PlayerPing {
    std::int64_t player = 0; // The id the game's own player list has
    std::uint16_t milliseconds = 0;
    bool operator==(PlayerPing const&) const = default;
};
inline constexpr std::size_t maxPings = 1000;
struct PingsReply {
    std::uint32_t id = 0;
    std::vector<PlayerPing> pings; // Without those whose ping is not measured
    bool operator==(PingsReply const&) const = default;
};
inline std::string encode(PingsReply const& reply) {
    WireWriter out;
    out.number(reply.id);
    auto const count = std::min(reply.pings.size(), maxPings);
    out.number(static_cast<std::uint16_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        out.number(reply.pings[i].player);
        out.number(reply.pings[i].milliseconds);
    }
    return out.take();
}
inline std::optional<PingsReply> decodePingsReply(std::string_view bytes) {
    WireReader in(bytes);
    PingsReply reply;
    reply.id = in.number<std::uint32_t>();
    std::size_t const count = in.number<std::uint16_t>();
    if (!in.ok() || count > maxPings) return std::nullopt;
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        PlayerPing ping;
        ping.player = in.number<std::int64_t>();
        ping.milliseconds = in.number<std::uint16_t>();
        reply.pings.push_back(ping);
    }
    if (!in.finished()) return std::nullopt;
    return reply;
}
struct PerformanceReply {
    std::uint32_t id = 0;
    std::uint32_t ticksPerSecond = 0;
    std::uint32_t average = 0, longest = 0; // One tick, in milliseconds
    bool operator==(PerformanceReply const&) const = default;
};
inline std::uint32_t hundredths(double value) {
    return value > 0 ? static_cast<std::uint32_t>(std::min(value * 100 + .5, 4e9)) : 0; // Not a number: 0
}
inline std::string encode(PerformanceReply const& reply) {
    WireWriter out;
    for (auto value : {reply.id, reply.ticksPerSecond, reply.average, reply.longest}) out.number(value);
    return out.take();
}
inline std::optional<PerformanceReply> decodePerformanceReply(std::string_view bytes) {
    WireReader in(bytes);
    PerformanceReply reply;
    for (auto* value : {&reply.id, &reply.ticksPerSecond, &reply.average, &reply.longest}) *value = in.number<std::uint32_t>();
    if (!in.finished()) return std::nullopt;
    return reply;
}
}
