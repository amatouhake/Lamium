#include "features/information/ServerContents.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "features/information/ContentsQuery.h"
#include "features/recipes/ItemKey.h"
#include "features/schematic/SchematicItems.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <atomic>
#include <mutex>
#include <unordered_map>

namespace lamium::information::serverContents {
namespace {
using Clock = std::chrono::steady_clock;
constexpr int helloTries = 5;
std::atomic<bool> running{false};
std::mutex lock; // Guards all below: replies arrive outside the frame.
ContentsQuery query;
std::optional<common::Hello> server;
int hellos = 0;
Clock::time_point lastHello{};
std::unordered_map<std::string, std::string> icons;
ll::event::ListenerPtr exitListener;
TraceBudget problems;

void forget() {
    std::scoped_lock guard(lock);
    query.reset();
    server.reset();
    hellos = 0;
    icons.clear();
}
// The item as binary NBT, which its picture is drawn from.
std::string const& itemData(common::ContainerItem const& item) {
    auto [found, fresh] = icons.try_emplace(recipes::itemKey(item.name, item.aux));
    if (fresh) {
        found->second = schematic::items::iconOfKey(found->first);
        if (!schematic::items::iconStack(found->second))
            traceLog(problems, 20, "Server contents: no picture for {}", found->first);
    }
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
Support support(bool inWorld) {
    if (!running) return Support::Outside;
    try {
        SupportFacts facts{inWorld, common::HelloToServer::canSendToServer()};
        facts.sameVersion = common::ContainerRequestPacket::canSendToServer();
        std::scoped_lock guard(lock);
        facts.answered = server.has_value();
        facts.gaveUp = hellos >= helloTries && Clock::now() - lastHello > std::chrono::seconds(2);
        facts.offered = server && (server->features & common::containerContentsFeature);
        facts.operatorsOnly = server && (server->features & common::operatorsOnly(common::containerContentsFeature));
        return supportOf(facts);
    } catch (...) { return Support::Outside; }
}
View look(common::BlockAt const& block) {
    View view;
    if (!running) return view;
    try {
        if (!common::HelloToServer::canSendToServer()) return view;
        std::optional<common::ContainerRequest> request;
        std::optional<common::ContainerReply> reply;
        {
            std::scoped_lock guard(lock);
            if (!server) {
                if (hellos < helloTries) view.state = State::Waiting;
                return view;
            }
            // Its owner has switched the feature off.
            view.state = State::Unavailable;
            if (!(server->features & common::containerContentsFeature) || !common::ContainerRequestPacket::canSendToServer())
                return view;
            view.state = State::Waiting;
            auto const now = Clock::now();
            request = query.ask(block, now);
            if (auto const* shown = query.shown(block, now)) reply = *shown;
        }
        // Sent without the lock: in single player the answer may come at once.
        if (request) common::ContainerRequestPacket{common::encode(*request)}.sendToServer();
        if (!reply) return view;
        view.slots = reply->slots;
        if (reply->status != common::ContainerStatus::Contents) {
            view.state = reply->status == common::ContainerStatus::LootNotMade ? State::LootNotMade : State::Unavailable;
            return view;
        }
        std::scoped_lock guard(lock);
        for (auto const& item : reply->items) view.items.push_back({item.slot, item.count, itemData(item)});
        view.state = State::Contents;
    } catch (...) { traceLog(problems, 20, "Server contents: the contents could not be read"); }
    return view;
}
bool oneChest(common::BlockAt const& a, common::BlockAt const& b) {
    std::scoped_lock guard(lock);
    return running && query.oneChest(a, b, Clock::now());
}
}
