#include "server/ServerSide.h"
#ifdef LAMIUM_SERVER_COMPANION
#include "common/Packets.h"
#include "server/ContainerReader.h"
#include "server/RequestLimits.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/network/ServerNetworkHandler.h"
#include "mc/server/ServerPlayer.h"
#include "mc/legacy/ActorUniqueID.h"
#include <atomic>
#endif

namespace lamium::server {
#ifdef LAMIUM_SERVER_COMPANION
namespace {
std::atomic<bool> running{false};
Options active; // Written by start() before `running`, read after it.
// Asked for by stop(), done on the server thread, which owns `rate`.
std::atomic<bool> forget{false};
RequestRate rate;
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
void serve(NetworkIdentifier const& source, SubClientId subId, Answer answer) noexcept {
    if (!running) return;
    try {
        if (forget.exchange(false)) rate.clear();
        auto* player = sender(source, subId);
        if (!player) return logProblem("a request came from no known player");
        if (!rate.allow(player->getOrCreateUniqueID().rawID, std::chrono::steady_clock::now(), active.requestsPerSecond)) return;
        answer(*player);
    } catch (std::exception const& error) { logProblem(error.what()); }
    catch (...) { logProblem("a request failed"); }
}
class HelloHandler : public ll::network::PacketHandlerBase<HelloHandler, common::HelloToServer> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::HelloToServer const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            auto hello = common::decodeHello(packet.bytes);
            if (!hello) return logProblem("a malformed hello was dropped");
            ll::mod::NativeMod::current()->getLogger().info("Server side: a client says hello, protocol {}", hello->protocol);
            common::HelloToClient answer{common::encode(common::Hello{common::protocolNumber, features(active)})};
            if (answer.canSendTo(player)) answer.sendTo(player);
        });
    }
};
class ContainerHandler : public ll::network::PacketHandlerBase<ContainerHandler, common::ContainerRequestPacket> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::ContainerRequestPacket const& packet) const {
        serve(source, packet.mSenderSubId, [&](ServerPlayer& player) {
            if (!active.containerContents) return;
            auto request = common::decodeContainerRequest(packet.bytes);
            if (!request) return logProblem("a malformed container request was dropped");
            common::ContainerReplyPacket answer{common::encode(readContainer(player, *request, active.containerReach))};
            if (answer.canSendTo(player)) answer.sendTo(player);
        });
    }
};
}
void start(Options const& options) {
    if (running) return;
    active = normalized(options);
    running = true;
}
void stop() { running = false; forget = true; }
#else
void start(Options const&) {}
void stop() {}
#endif
}
