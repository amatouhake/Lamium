#include "server/ServerSide.h"
#include "common/Packets.h"
#include "server/ContainerReader.h"
#include "server/Performance.h"
#include "server/RequestLimits.h"
#include "server/SharedKeeper.h"
#include "server/SharedMapKeeper.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/network/ServerNetworkHandler.h"
#include "mc/server/ServerPlayer.h"
#include "mc/legacy/ActorUniqueID.h"
#include "mc/world/level/Level.h"
#include <atomic>
#include <unordered_map>

namespace lamium::server {
namespace {
std::atomic<bool> running{false};
Options active; // Written by start() before `running`, then only on the server thread.
// What each client was last told it may use, by the player's id.
std::unordered_map<std::int64_t, std::uint32_t> told;
// Asked for by stop(), done on the server thread, which owns the rates and `told`.
std::atomic<bool> forget{false};
RequestRate rate, fileRate{filePartBurst}, mapRate{mapBurst};
enum class Budget { Requests, FileParts, Map };
bool within(Budget budget, std::int64_t player) {
    auto const now = std::chrono::steady_clock::now();
    switch (budget) {
    case Budget::FileParts: return fileRate.allow(player, now, filePartsPerSecond);
    case Budget::Map: return mapRate.allow(player, now, mapMessagesPerSecond);
    default: return rate.allow(player, now, active.requestsPerSecond);
    }
}
void clearRates() {
    for (auto* one : {&rate, &fileRate, &mapRate}) one->clear();
}
std::atomic<int> problemsLogged{0};
void logProblem(char const* what) noexcept {
    if (problemsLogged.fetch_add(1) >= 20) return;
    try { ll::mod::NativeMod::current()->getLogger().warn("Server side: {}", what); } catch (...) {}
}
// The packet names no player: the connection it came on does.
ServerPlayer* sender(NetworkIdentifier const& source, SubClientId subId) {
    auto handler = ll::service::getServerNetworkHandler();
    return handler ? handler->_getServerPlayer(source, subId) : nullptr;
}
// Every request passes here: running, a known player, within its rate.
template <class Answer>
void serve(NetworkIdentifier const& source, SubClientId subId, Answer answer, Budget budget = Budget::Requests) noexcept {
    if (!running) return;
    try {
        if (forget.exchange(false)) {
            clearRates();
            told.clear();
        }
        auto* player = sender(source, subId);
        if (!player) return logProblem("a request came from no known player");
        if (!within(budget, player->getOrCreateUniqueID().rawID)) return;
        answer(*player);
    } catch (std::exception const& error) { logProblem(error.what()); }
    catch (...) { logProblem("a request failed"); }
}
std::uint32_t offeredTo(Player& player) {
    auto const all = features(active, player.isOperator());
    std::uint32_t missing = 0; // Kinds whose file could not be read
    if (!shared::ready<common::SharedWaypoint>()) missing |= common::sharedWaypointsFeature | common::changeWaypointsFeature | common::forgetWaypointsFeature;
    if (!shared::ready<common::SharedShape>()) missing |= common::sharedShapesFeature | common::changeShapesFeature | common::forgetShapesFeature;
    if (!shared::ready<common::SharedSchematic>())
        missing |= common::sharedSchematicsFeature | common::changeSchematicsFeature | common::forgetSchematicsFeature;
    if (!map::ready()) missing |= common::sharedMapFeature | common::changeMapFeature;
    return all & ~(missing | common::operatorsOnly(missing));
}
void sayHello(Player& player, std::uint32_t offered) {
    common::HelloToClient answer{common::encode(common::Hello{common::protocolNumber, offered})};
    if (answer.canSendTo(player)) answer.sendTo(player);
    told[player.getOrCreateUniqueID().rawID] = offered;
}
class HelloHandler : public ll::network::PacketHandlerBase<HelloHandler, common::HelloToServer> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::HelloToServer const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            auto hello = common::decodeHello(packet.bytes);
            if (!hello) return logProblem("a malformed hello was dropped");
            // Once for each visit: a client may repeat it as fast as it may ask.
            if (!told.contains(player.getOrCreateUniqueID().rawID))
                ll::mod::NativeMod::current()->getLogger().info("Server side: a client says hello, protocol {}", hello->protocol);
            sayHello(player, offeredTo(player));
        });
    }
};
class ContainerHandler : public ll::network::PacketHandlerBase<ContainerHandler, common::ContainerRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::ContainerRequestPacket const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            if (!allows(active.containers.see, player.isOperator())) return;
            auto request = common::decodeContainerRequest(packet.bytes);
            if (!request) return logProblem("a malformed container request was dropped");
            common::ContainerReplyPacket answer{common::encode(readContainer(player, *request, active.containers.reach))};
            if (answer.canSendTo(player)) answer.sendTo(player);
        });
    }
};
class PerformanceHandler : public ll::network::PacketHandlerBase<PerformanceHandler, common::PerformanceRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::PerformanceRequestPacket const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            if (!allows(active.performance.see, player.isOperator())) return;
            auto request = common::decodePerformanceRequest(packet.bytes);
            if (!request) return logProblem("a malformed performance request was dropped");
            auto reply = performance::read(*request);
            if (!reply) return;
            common::PerformanceReplyPacket answer{common::encode(*reply)};
            if (answer.canSendTo(player)) answer.sendTo(player);
        });
    }
};
class PingsHandler : public ll::network::PacketHandlerBase<PingsHandler, common::PingsRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::PingsRequestPacket const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            if (!allows(active.ping.see, player.isOperator())) return;
            auto request = common::decodePingsRequest(packet.bytes);
            if (!request) return logProblem("a malformed ping request was dropped");
            common::PingsReplyPacket answer{common::encode(performance::pings(player.getLevel(), *request))};
            if (answer.canSendTo(player)) answer.sendTo(player);
        });
    }
};
template <class Thing>
void serveShared(NetworkIdentifier const& source, SubClientId subId, std::string const& bytes, SharedOptions Options::*kind) {
    serve(source, subId, [&](ServerPlayer& player) {
        bool const isOperator = player.isOperator();
        if (!sees(active.*kind, isOperator)) return;
        auto request = common::decodeSharedRequest<Thing>(bytes);
        if (!request) return logProblem("a malformed request about what is shared was dropped");
        shared::answer<Thing>(player, *request, {changes(active.*kind, isOperator), forgets(active.*kind, isOperator)},
                              [kind](Player& other) { return sees(active.*kind, other.isOperator()); });
    });
}
class WaypointHandler : public ll::network::PacketHandlerBase<WaypointHandler, common::WaypointRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::WaypointRequestPacket const& packet) const {
        serveShared<common::SharedWaypoint>(source, packet.mSenderSubId, packet.bytes, &Options::waypoints);
    }
};
class ShapeHandler : public ll::network::PacketHandlerBase<ShapeHandler, common::ShapeRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::ShapeRequestPacket const& packet) const {
        serveShared<common::SharedShape>(source, packet.mSenderSubId, packet.bytes, &Options::shapes);
    }
};
class SchematicHandler : public ll::network::PacketHandlerBase<SchematicHandler, common::SchematicRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::SchematicRequestPacket const& packet) const {
        serveShared<common::SharedSchematic>(source, packet.mSenderSubId, packet.bytes, &Options::schematics);
    }
};
class SchematicFileHandler : public ll::network::PacketHandlerBase<SchematicFileHandler, common::SchematicFileRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::SchematicFileRequestPacket const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            bool const isOperator = player.isOperator();
            if (!sees(active.schematics, isOperator)) return;
            auto const request = common::decodeFileRequest(packet.bytes);
            if (!request) return logProblem("a malformed part of a file was dropped");
            bool const may = request->ask == common::FileAsk::Get || changes(active.schematics, isOperator);
            common::SchematicFileReplyPacket answer{common::encode(may ? shared::file(player, *request)
                : common::FileReply{request->ask, common::FileStatus::Refused, request->name, 0, 0, {}})};
            if (answer.canSendTo(player)) answer.sendTo(player);
        }, Budget::FileParts);
    }
};
class MapHandler : public ll::network::PacketHandlerBase<MapHandler, common::MapRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::MapRequestPacket const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            bool const isOperator = player.isOperator();
            if (!sees(active.map, isOperator)) return;
            auto const request = common::decodeMapRequest(packet.bytes);
            if (!request) return logProblem("a malformed request about the shared map was dropped");
            map::answer(player, *request, changes(active.map, isOperator));
        }, Budget::Map);
    }
};
}
void start(bool pausable) {
    if (running) return;
    active = closed();
    running = true;
    performance::start(pausable);
    shared::start();
    map::start();
}
void stop() {
    running = false;
    forget = true;
    performance::stop();
    shared::stop();
    map::stop();
}
void newWorld() {
    active = closed();
    performance::newWorld();
    shared::newWorld();
    map::newWorld();
    clearRates();
    told.clear();
}
Options const& options() { return active; }
void change(Options const& options) { active = normalized(options); }
void tellChanges(Level& level) {
    if (!running || told.empty()) return;
    try {
        std::unordered_map<std::int64_t, std::uint32_t> here;
        level.forEachPlayer([&](Player& player) {
            auto const known = told.find(player.getOrCreateUniqueID().rawID);
            if (known == told.end()) return true;
            auto const offered = offeredTo(player);
            if (offered != known->second) sayHello(player, offered);
            here.emplace(known->first, offered);
            return true;
        });
        told = std::move(here); // Players who left are forgotten.
    } catch (std::exception const& error) { logProblem(error.what()); }
    catch (...) { logProblem("a change could not be told"); }
}
}
