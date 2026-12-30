#pragma once
#include "common/SharedMap.h"
#include "common/SharedSchematics.h"
#include "common/SharedShapes.h"
#include "common/SharedWaypoints.h"
#include "ll/api/network/packet/Packet.h"
#include "mc/deps/core/utility/BinaryStream.h"
#include "mc/deps/core/utility/ReadOnlyBinaryStream.h"

namespace lamium::common {
// One message as one bounded string; Messages.h decides what is inside.
// Optional: a server or client without Lamium must not lose the connection.
// A changed message raises its packet's version, so a peer on the old one
// sees another packet instead of misreading it.
template <class Self, ll::network::PacketSide Handled>
class MessagePacket : public ll::network::PacketBase<Self> {
public:
    static constexpr uint PacketVersion{1};
    static constexpr ll::network::PacketSide Side{Handled};
    static constexpr bool Optional{true};
    std::string bytes;
    MessagePacket() = default;
    explicit MessagePacket(std::string message) : bytes(std::move(message)) {}
    void write(BinaryStream& stream) const override { stream.writeString(bytes, nullptr, nullptr); }
    Bedrock::Result<void> read(ReadOnlyBinaryStream& stream) override {
        auto value = stream.getString(maxMessage);
        if (!value) return nonstd::make_unexpected(value.error());
        bytes = std::move(*value);
        return {};
    }
};
struct HelloToServer : MessagePacket<HelloToServer, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:hello_to_server"};
    using MessagePacket::MessagePacket;
};
struct HelloToClient : MessagePacket<HelloToClient, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:hello_to_client"};
    using MessagePacket::MessagePacket;
};
// The two container packets share a version: a client then sees at once that the
// other end writes them differently, instead of asking and never being answered.
// 2: each item says its slot; 3: a large chest's other half.
inline constexpr uint containerVersion{3};
struct ContainerRequestPacket : MessagePacket<ContainerRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:container_request"};
    static constexpr uint PacketVersion{containerVersion};
    using MessagePacket::MessagePacket;
};
struct ContainerReplyPacket : MessagePacket<ContainerReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:container_reply"};
    static constexpr uint PacketVersion{containerVersion};
    using MessagePacket::MessagePacket;
};
struct PerformanceRequestPacket : MessagePacket<PerformanceRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:performance_request"};
    using MessagePacket::MessagePacket;
};
struct PerformanceReplyPacket : MessagePacket<PerformanceReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:performance_reply"};
    using MessagePacket::MessagePacket;
};
struct PingsRequestPacket : MessagePacket<PingsRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:pings_request"};
    using MessagePacket::MessagePacket;
};
struct PingsReplyPacket : MessagePacket<PingsReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:pings_reply"};
    using MessagePacket::MessagePacket;
};
struct WaypointRequestPacket : MessagePacket<WaypointRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:waypoint_request"};
    using MessagePacket::MessagePacket;
};
struct WaypointReplyPacket : MessagePacket<WaypointReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:waypoint_reply"};
    using MessagePacket::MessagePacket;
};
struct ShapeRequestPacket : MessagePacket<ShapeRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:shape_request"};
    using MessagePacket::MessagePacket;
};
struct ShapeReplyPacket : MessagePacket<ShapeReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:shape_reply"};
    using MessagePacket::MessagePacket;
};
struct SchematicRequestPacket : MessagePacket<SchematicRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:schematic_request"};
    using MessagePacket::MessagePacket;
};
struct SchematicReplyPacket : MessagePacket<SchematicReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:schematic_reply"};
    using MessagePacket::MessagePacket;
};
// A schematic's file, in parts (Transfer.h).
struct SchematicFileRequestPacket : MessagePacket<SchematicFileRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:schematic_file_request"};
    using MessagePacket::MessagePacket;
};
struct SchematicFileReplyPacket : MessagePacket<SchematicFileReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:schematic_file_reply"};
    using MessagePacket::MessagePacket;
};
// The recorded map, by regions (SharedMap.h).
struct MapRequestPacket : MessagePacket<MapRequestPacket, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:map_request"};
    using MessagePacket::MessagePacket;
};
struct MapReplyPacket : MessagePacket<MapReplyPacket, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:map_reply"};
    using MessagePacket::MessagePacket;
};
// The packets a kind of shared thing travels in.
template <class Thing>
struct SharedPackets;
template <>
struct SharedPackets<SharedWaypoint> {
    using Request = WaypointRequestPacket;
    using Reply = WaypointReplyPacket;
};
template <>
struct SharedPackets<SharedShape> {
    using Request = ShapeRequestPacket;
    using Reply = ShapeReplyPacket;
};
template <>
struct SharedPackets<SharedSchematic> {
    using Request = SchematicRequestPacket;
    using Reply = SchematicReplyPacket;
};
}
