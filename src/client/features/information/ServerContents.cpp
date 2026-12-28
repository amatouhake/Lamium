#include "features/information/ServerContents.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include "features/information/ContentsQuery.h"
#include "features/information/ServerLink.h"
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
std::atomic<bool> running{false};
std::mutex lock; // Guards all below: replies arrive outside the frame.
ContentsQuery query;
std::unordered_map<std::string, std::string> icons;
ll::event::ListenerPtr exitListener;
TraceBudget problems;

void forget() {
    std::scoped_lock guard(lock);
    query.reset();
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
View look(common::BlockAt const& block) {
    View view;
    if (!running) return view;
    try {
        switch (serverLink::support(common::containerContentsFeature, true)) {
        case Support::Outside: case Support::NoServer: return view;
        case Support::Asking: view.state = State::Waiting; return view;
        // Its owner has switched the feature off, or it has another version.
        case Support::Off: case Support::OperatorsOnly: case Support::OtherVersion: view.state = State::Unavailable; return view;
        case Support::Works: view.state = State::Waiting; break;
        }
        std::optional<common::ContainerRequest> request;
        std::optional<common::ContainerReply> reply;
        {
            std::scoped_lock guard(lock);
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
