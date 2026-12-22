#include "features/information/ServerContents.h"
#ifdef LAMIUM_SERVER_COMPANION
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "features/information/ContentsQuery.h"
#include "features/schematic/Nbt.h"
#include "ui/Localization.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/world/item/ItemStack.h"
#include <atomic>
#include <format>
#include <mutex>
#include <unordered_map>
#endif

namespace lamium::information::serverContents {
#ifdef LAMIUM_SERVER_COMPANION
namespace {
using Clock = std::chrono::steady_clock;
constexpr int helloTries = 5;
constexpr std::size_t mostRows = 8; // Kinds of item before "more"
std::atomic<bool> running{false};
std::mutex lock; // Guards all below: replies arrive outside the frame.
ContentsQuery query;
std::optional<common::Hello> server;
int hellos = 0;
Clock::time_point lastHello{};
std::unordered_map<std::string, std::string> names;
ll::event::ListenerPtr exitListener;
TraceBudget problems;

void forget() {
    std::scoped_lock guard(lock);
    query.reset();
    server.reset();
    hellos = 0;
    names.clear();
}
// The item as the player reads it, in the client's language.
std::string itemName(common::ContainerItem const& item) {
    if (!item.customName.empty()) return item.customName;
    auto [found, fresh] = names.try_emplace(std::format("{} {}", item.name, item.aux), item.name);
    if (!fresh) return found->second;
    try {
        schematic::nbt::Root root;
        root.compound.set("Name", {item.name});
        root.compound.set("Count", {std::uint8_t{1}});
        root.compound.set("Damage", {item.aux});
        if (auto tag = CompoundTag::fromBinaryNbt(schematic::nbt::write(root))) {
            auto stack = ItemStack::fromTag(*tag);
            if (!stack.isNull())
                if (auto name = stack.getName(); !name.empty()) found->second = std::move(name);
        }
    } catch (...) {}
    return found->second;
}
class HelloHandler : public ll::network::PacketHandlerBase<HelloHandler, common::HelloToClient> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::HelloToClient const& packet) const {
        if (!running) return;
        try {
            auto hello = common::decodeHello(packet.bytes);
            if (!hello) return traceLog(problems, 20, "Server contents: a malformed hello was dropped");
            std::scoped_lock guard(lock);
            if (!server)
                Runtime::instance().self().getLogger().info("Lamium server side answered: protocol {}, features {:#x}",
                                                            hello->protocol, hello->features);
            server = *hello;
        } catch (...) {}
    }
};
class ReplyHandler : public ll::network::PacketHandlerBase<ReplyHandler, common::ContainerReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::ContainerReplyPacket const& packet) const {
        if (!running) return;
        try {
            auto reply = common::decodeContainerReply(packet.bytes);
            if (!reply) return traceLog(problems, 20, "Server contents: a malformed reply was dropped");
            std::scoped_lock guard(lock);
            query.accept(std::move(*reply), Clock::now());
        } catch (...) {}
    }
};
}
void start() {
    if (!exitListener)
        exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>(
            [](auto&) { forget(); });
    running = true;
}
void stop() {
    running = false;
    if (exitListener) ll::event::EventBus::getInstance().removeListener(exitListener);
    exitListener.reset();
    forget();
}
void frame() {
    if (!running) return;
    try {
        {
            std::scoped_lock guard(lock);
            auto const now = Clock::now();
            if (server || hellos >= helloTries || (hellos > 0 && now - lastHello < std::chrono::seconds(2))) return;
            if (!common::HelloToServer::canSendToServer()) return;
            ++hellos;
            lastHello = now;
        }
        // Sent without the lock: in single player the answer may come at once.
        common::HelloToServer{common::encode(common::Hello{})}.sendToServer();
    } catch (...) { traceLog(problems, 20, "Server contents: the hello could not be sent"); }
}
void appendRows(std::vector<TargetInfo::DetailRow>& rows, int dimension, int x, int y, int z) {
    if (!running) return;
    try {
        common::BlockAt const block{dimension, x, y, z};
        std::optional<common::ContainerRequest> request;
        std::optional<common::ContainerReply> reply;
        {
            std::scoped_lock guard(lock);
            if (!server || !(server->features & common::containerContentsFeature)
                || !common::ContainerRequestPacket::canSendToServer())
                return;
            auto const now = Clock::now();
            request = query.ask(block, now);
            if (auto const* shown = query.shown(block, now)) reply = *shown;
        }
        if (request) common::ContainerRequestPacket{common::encode(*request)}.sendToServer();
        if (!reply) return;
        auto add = [&](std::string label, std::string value, bool valueIsKey, bool labelIsKey) {
            TargetInfo::DetailRow row{std::move(label), std::move(value), valueIsKey, {}, DetailKind::BlockEntity};
            row.labelIsKey = labelIsKey;
            rows.push_back(std::move(row));
        };
        if (reply->status != common::ContainerStatus::Contents) {
            add("target.contents", reply->status == common::ContainerStatus::LootNotMade ? "target.contentsLoot" : "unavailable",
                true, true);
            return;
        }
        add("target.contents", std::format("{} / {}", reply->items.size(), reply->slots), false, true);
        auto const totals = contentsTotals(reply->items);
        std::scoped_lock guard(lock);
        for (std::size_t i = 0; i < totals.size() && i < mostRows; ++i)
            add(itemName(totals[i].item), std::to_string(totals[i].count), false, false);
        if (totals.size() > mostRows) add("target.contentsMore", std::to_string(totals.size() - mostRows), false, true);
    } catch (...) { traceLog(problems, 20, "Server contents: the rows could not be read"); }
}
#else
void start() {}
void stop() {}
void frame() {}
void appendRows(std::vector<TargetInfo::DetailRow>&, int, int, int, int) {}
#endif
}
