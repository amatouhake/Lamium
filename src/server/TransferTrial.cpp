#ifdef LAMIUM_FILE_TRANSFER_TRIAL
#include "common/ContentName.h"
#include "common/TransferTrial.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/network/ServerNetworkHandler.h"
#include "mc/server/ServerPlayer.h"
#include "mc/legacy/ActorUniqueID.h"
#include <map>

// Keeps the last file put, in memory only, and hands it back in parts.
namespace lamium::server {
namespace {
using Clock = std::chrono::steady_clock;
struct Incoming { std::string name; common::FileAssembly assembly; };
std::map<std::int64_t, Incoming> incoming;
std::string keptName, kept;
double spent = 0, longest = 0;
int served = 0;

common::FileReply answer(std::int64_t player, common::FileRequest const& request) {
    using enum common::FileStatus;
    common::FileReply reply{request.ask, Refused, request.name, 0, 0, {}};
    if (request.ask == common::FileAsk::Get) {
        if (request.name != keptName || request.offset >= kept.size()) return reply;
        reply.status = Part;
        reply.total = static_cast<std::uint32_t>(kept.size());
        reply.offset = request.offset;
        reply.bytes = kept.substr(request.offset, common::filePart);
        return reply;
    }
    if (incoming.size() >= 8 && !incoming.contains(player)) incoming.clear();
    auto& mine = incoming[player];
    if (mine.name != request.name || request.offset == 0) mine = {request.name, {}};
    mine.assembly.accept(request.total, request.offset, request.bytes);
    reply.status = More;
    reply.total = request.total;
    reply.offset = mine.assembly.size();
    if (!mine.assembly.complete()) return reply;
    auto bytes = mine.assembly.take();
    incoming.erase(player);
    if (common::contentName(bytes) != request.name) { reply.status = Refused; return reply; }
    keptName = request.name;
    kept = std::move(bytes);
    reply.status = Whole;
    return reply;
}
class TrialHandler : public ll::network::PacketHandlerBase<TrialHandler, common::FileTrialRequest> {
public:
    void handlePacket(NetworkIdentifier const& source, NetEventCallback&, ll::network::PacketSide,
                      common::FileTrialRequest const& packet) const {
        try {
            auto const start = Clock::now();
            auto handler = ll::service::getServerNetworkHandler();
            auto* player = handler ? handler->_getServerPlayer(source, packet.mSenderSubId) : nullptr;
            auto request = common::decodeFileRequest(packet.bytes);
            if (!player || !request) return ll::mod::NativeMod::current()->getLogger().warn("File trial: a request was dropped ({} bytes)", packet.bytes.size());
            auto const reply = answer(player->getOrCreateUniqueID().rawID, *request);
            common::FileTrialReply{common::encode(reply)}.sendTo(*player);
            double const took = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            spent += took;
            longest = std::max(longest, took);
            ++served;
            bool const last = reply.status == common::FileStatus::Whole
                || (reply.status == common::FileStatus::Part && reply.offset + reply.bytes.size() == reply.total);
            if (!last) return;
            ll::mod::NativeMod::current()->getLogger().info("File trial, server: {} KB {}, {} messages, {:.2f} ms in all, longest {:.2f} ms",
                reply.total / 1024, request->ask == common::FileAsk::Put ? "put" : "got", served, spent, longest);
            spent = longest = 0;
            served = 0;
        } catch (...) {}
    }
};
}
}
#endif
