#include "features/inventory/game/DesyncProbe.h"
#ifdef LAMIUM_DESYNC_PROBE
#include "app/Runtime.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/network/ClientNetworkHandler.h"
#include "mc/client/network/LegacyClientNetworkHandler.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/network/LoopbackPacketSender.h"
#include "mc/network/MinecraftPacketIds.h"
#include "mc/network/packet/InventoryContentPacket.h"
#include "mc/network/packet/InventorySlotPacket.h"
#include "mc/network/packet/InventoryTransactionPacket.h"
#include "mc/network/packet/ItemStackResponseContainerInfo.h"
#include "mc/network/packet/ItemStackResponseInfo.h"
#include "mc/network/packet/ItemStackResponseSlotInfo.h"
#include "mc/network/packet/ItemStackResponsePacket.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/inventory/network/ItemStackNetManagerClient.h"
#include "mc/world/inventory/transaction/ComplexInventoryTransaction.h"
#include "mc/world/inventory/transaction/InventoryTransaction.h"
#include "mc/world/inventory/transaction/InventoryTransactionManager.h"
#include "mc/world/item/ItemStack.h"
#include <Windows.h>
#pragma comment(lib, "user32.lib") // GetAsyncKeyState, probe builds only
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

// What L-299 needs before any recovery feature (advisor review 2026-12-02): whether a client-only slot
// change can be made on purpose (the L-265 condition: a swap inside the game's item use sends nothing),
// which client actions make the server send its inventory back, and whether "client slot differs from
// what the server last set" stands out from ordinary play (placing and eating change counts the server
// never echoes). The server's view of a slot is taken as the client's slot right after a server packet.
namespace lamium::inventory::game::desyncProbe {
namespace {
using Clock = std::chrono::steady_clock;
constexpr int slots = 36;
std::atomic<std::thread::id> clientThread{};
// Round 2: F9 arms a swap of the two hotbar slots right of the selected one, so the hand stays in step.
bool armed = false, keyWasDown = false, armedAside = false, asideKeyWasDown = false;
// The game's item use in the air still goes after a consumed press; with the hand out of step the server
// resends the inventory at once (round 1, 2026-12-02, as on 2026-11-28). The assist withheld it then.
bool dropAirUse = false;
std::atomic<int> lines{0};

void log(std::string const& text) noexcept {
    if (lines.fetch_add(1) >= 3000) return;
    try { Runtime::instance().self().getLogger().info("Desync probe: {}", text); } catch (...) {}
}
bool onClient() { return std::this_thread::get_id() == clientThread.load(); }
LocalPlayer* localPlayer() {
    auto client = ll::service::getClientInstance();
    return client ? client->getLocalPlayer() : nullptr;
}
struct Seen {
    std::string name;
    int aux = 0, count = 0;
    bool operator==(Seen const&) const = default;
};
Seen seen(ItemStack const& stack) {
    if (stack.isNull()) return {};
    return {stack.getTypeName(), stack.getAuxValue(), static_cast<int>(stack.mCount)};
}
std::string text(Seen const& s) { return s.name.empty() ? std::string("empty") : std::format("{}@{} x{}", s.name, s.aux, s.count); }

// The server's last word on each slot, and a difference's start.
std::array<std::optional<Seen>, slots> server;
std::array<std::optional<Clock::time_point>, slots> differsSince;
std::array<bool, slots> reported{};
std::string lastPacket = "none";
Clock::time_point lastPacketAt{};

void takeServerView(LocalPlayer& player, char const* what) {
    for (int i = 0; i < slots; ++i) {
        if (reported[i]) log(std::format("slot {} difference cleared by {}", i, what));
        server[i] = seen(player.getInventory().getItem(i));
        differsSince[i].reset();
        reported[i] = false;
    }
    lastPacket = what;
    lastPacketAt = Clock::now();
}
bool nothingPending(LocalPlayer& player) {
    if (player.mTransactionManager.get().mCurrentTransaction.get()) return false;
    auto* base = player.mItemStackNetManager.get();
    return !base || !base->mIsClientSide || !static_cast<ItemStackNetManagerClient*>(base)->mRequest;
}
int lastSelected = -1, lastDimension = -1;

void tick() {
    try {
        clientThread = std::this_thread::get_id();
        auto* player = localPlayer();
        if (!player) return;
        // The keys are read system-wide: only while the game's window is in front.
        DWORD foregroundProcess = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
        bool const focused = foregroundProcess == GetCurrentProcessId();
        bool const down = focused && (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
        if (down && !keyWasDown) {
            armed = !armed;
            log(armed ? "armed: the next item use in the air swaps the selected hotbar slot with the next one on the client only"
                      : "disarmed");
        }
        keyWasDown = down;
        bool const asideDown = focused && (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
        if (asideDown && !asideKeyWasDown) {
            armedAside = !armedAside;
            log(armedAside ? "armed aside: the next item use in the air swaps the two hotbar slots right of the selected one on the client only"
                           : "disarmed aside");
        }
        asideKeyWasDown = asideDown;
        int const selected = player->mInventory->mSelected;
        if (selected != lastSelected) {
            if (lastSelected >= 0) log(std::format("hotbar selection {} -> {}", lastSelected, selected));
            lastSelected = selected;
        }
        int const dimension = static_cast<int>(player->getDimensionId());
        if (dimension != lastDimension) {
            if (lastDimension >= 0) log(std::format("dimension {} -> {}", lastDimension, dimension));
            lastDimension = dimension;
        }
        if (!nothingPending(*player)) return;
        auto const now = Clock::now();
        for (int i = 0; i < slots; ++i) {
            if (!server[i]) continue;
            Seen const client = seen(player->getInventory().getItem(i));
            if (client == *server[i]) {
                if (reported[i]) log(std::format("slot {} agrees again: {} (last server packet: {})", i, text(client), lastPacket));
                differsSince[i].reset();
                reported[i] = false;
                continue;
            }
            if (!differsSince[i]) differsSince[i] = now;
            if (!reported[i] && now - *differsSince[i] > std::chrono::seconds(2)) {
                reported[i] = true;
                bool const identity = client.name != server[i]->name || client.aux != server[i]->aux;
                log(std::format("slot {} {} differs for 2 s: client {} / server last set {} ({} s after {})", i, identity ? "identity" : "count",
                                text(client), text(*server[i]),
                                std::chrono::duration_cast<std::chrono::seconds>(now - lastPacketAt).count(), lastPacket));
            }
        }
    } catch (...) {}
}

LL_TYPE_INSTANCE_HOOK(ProbeUseItem, ll::memory::HookPriority::Highest, GameMode, &GameMode::$useItem, bool, ItemStack& item, HandSlot hand) {
    try {
        auto* player = localPlayer();
        if (onClient() && player && &mPlayer == player) {
            log(std::format("item use ({} hand) holding {}", hand == HandSlot::Mainhand ? "main" : "off", text(seen(item))));
            if ((armed || armedAside) && hand == HandSlot::Mainhand) {
                bool const aside = armedAside;
                armed = armedAside = false;
                auto& inventory = player->getInventory();
                int const selected = player->mInventory->mSelected;
                int const a = aside ? (selected + 1) % 9 : selected, b = (a + 1) % 9;
                ItemStack const first = inventory.getItem(a), second = inventory.getItem(b);
                // As `movePair` did for the assist on 2026-11-28: the setters inside a legacy request scope.
                auto* base = player->mItemStackNetManager.get();
                std::optional<decltype(base->_tryBeginClientLegacyTransactionRequest())> scope;
                if (base && base->mIsClientSide) scope.emplace(base->_tryBeginClientLegacyTransactionRequest());
                inventory.$setItem(a, second);
                inventory.$setItem(b, first);
                bool const pending = player->mTransactionManager.get().mCurrentTransaction.get() != nullptr;
                dropAirUse = true;
                log(std::format("swapped slots {} and {} inside the item use: now {} / {}; transaction pending {}; press consumed", a, b,
                                text(seen(inventory.getItem(a))), text(seen(inventory.getItem(b))), pending));
                return false;
            }
        }
    } catch (...) {}
    return origin(item, hand);
}

void sentAs(char const* path, Packet& packet) noexcept {
    try {
        if (!onClient()) return;
        auto const id = packet.getId();
        if (id == MinecraftPacketIds::ItemStackRequest) { log(std::format("{}: item stack request", path)); return; }
        if (id != MinecraftPacketIds::InventoryTransaction) return;
        auto* complex = static_cast<InventoryTransactionPacket&>(packet).mTransaction.get();
        log(std::format("{}: inventory transaction type {}", path, complex ? static_cast<int>(complex->mType) : -1));
    } catch (...) {}
}
LL_TYPE_INSTANCE_HOOK(ProbeSend, ll::memory::HookPriority::Low, LoopbackPacketSender, &LoopbackPacketSender::$send, void, Packet& packet) {
    sentAs("send", packet);
    try {
        if (dropAirUse && onClient() && packet.getId() == MinecraftPacketIds::InventoryTransaction) {
            auto* complex = static_cast<InventoryTransactionPacket&>(packet).mTransaction.get();
            if (complex && complex->mType == ComplexInventoryTransaction::Type::ItemUseTransaction) {
                dropAirUse = false;
                log("the item use after the swap not sent");
                return;
            }
        }
    } catch (...) {}
    origin(packet);
}
LL_TYPE_INSTANCE_HOOK(ProbeToServer, ll::memory::HookPriority::Low, LoopbackPacketSender, &LoopbackPacketSender::$sendToServer, void,
                      Packet& packet) {
    sentAs("sendToServer", packet);
    origin(packet);
}
LL_TYPE_INSTANCE_HOOK(ProbeContent, ll::memory::HookPriority::Low, LegacyClientNetworkHandler, &LegacyClientNetworkHandler::$handle, void,
                      NetworkIdentifier const& source, InventoryContentPacket const& packet) {
    origin(source, packet);
    try {
        auto* player = localPlayer();
        if (!player) return;
        int const container = static_cast<int>(packet.mInventoryId);
        log(std::format("content from server: container {}", container));
        if (container == 0) takeServerView(*player, "inventory content");
    } catch (...) {}
}
LL_TYPE_INSTANCE_HOOK(ProbeSlot, ll::memory::HookPriority::Low, LegacyClientNetworkHandler, &LegacyClientNetworkHandler::$handle, void,
                      NetworkIdentifier const& source, InventorySlotPacket const& packet) {
    origin(source, packet);
    try {
        auto* player = localPlayer();
        if (!player) return;
        int const container = static_cast<int>(packet.mInventoryId), slot = static_cast<int>(packet.mSlot);
        Seen const now = slot >= 0 && slot < slots ? seen(player->getInventory().getItem(slot)) : Seen{};
        log(std::format("slot from server: container {} slot {} -> {}", container, slot, text(now)));
        if (container == 0 && slot >= 0 && slot < slots) {
            server[slot] = now;
            differsSince[slot].reset();
            reported[slot] = false;
            lastPacket = "inventory slot";
            lastPacketAt = Clock::now();
        }
    } catch (...) {}
}
LL_TYPE_INSTANCE_HOOK(ProbeResponse, ll::memory::HookPriority::Low, ClientNetworkHandler, &ClientNetworkHandler::$handle, void,
                      NetworkIdentifier const& source, ItemStackResponsePacket const& packet) {
    origin(source, packet);
    try {
        auto* player = localPlayer();
        if (!player) return;
        std::string results;
        bool allOk = true;
        for (auto const& r : *packet.mResponses) {
            results += std::format("{} ", static_cast<int>(r.mResult));
            allOk = allOk && static_cast<int>(r.mResult) == 0;
        }
        log(std::format("stack responses from server: results {}", results));
        // An accepted response leaves the client as the server has it.
        if (allOk) takeServerView(*player, "accepted stack response");
    } catch (...) {}
}
ll::event::ListenerPtr tickListener;
// Each hook on its own, so a failed start takes back the ones that went in.
std::array<bool, 6> hooked{};
}
void stop();
void start() {
    tickListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>([](auto&) { tick(); });
    hooked = {ProbeUseItem::hook(true) == 0, ProbeSend::hook(true) == 0, ProbeToServer::hook(true) == 0, ProbeContent::hook(true) == 0,
              ProbeSlot::hook(true) == 0, ProbeResponse::hook(true) == 0};
    if (!tickListener || std::find(hooked.begin(), hooked.end(), false) != hooked.end()) {
        stop();
        throw std::runtime_error("Could not install the desync probe");
    }
    log("enabled: F8 arms a client-only swap of the held hotbar slot, F9 of the two slots right of it, for the next item use in the air");
}
void stop() {
    if (tickListener) ll::event::EventBus::getInstance().removeListener(tickListener);
    tickListener = nullptr;
    if (hooked[0]) ProbeUseItem::unhook(true);
    if (hooked[1]) ProbeSend::unhook(true);
    if (hooked[2]) ProbeToServer::unhook(true);
    if (hooked[3]) ProbeContent::unhook(true);
    if (hooked[4]) ProbeSlot::unhook(true);
    if (hooked[5]) ProbeResponse::unhook(true);
    hooked = {};
    armed = armedAside = dropAirUse = false;
    keyWasDown = asideKeyWasDown = false;
    server.fill(std::nullopt);
    differsSince.fill(std::nullopt);
    reported.fill(false);
    lastPacket = "none";
    lastPacketAt = {};
    lastSelected = lastDimension = -1;
}
}
#else
namespace lamium::inventory::game::desyncProbe { void start() {} void stop() {} }
#endif
