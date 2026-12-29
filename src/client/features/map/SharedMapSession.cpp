#include "features/map/SharedMapSession.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "common/AtomicFile.h"
#include "common/Packets.h"
#include "features/information/ServerLink.h"
#include "features/map/MapStore.h"
#include "features/map/SharedChunk.h"
#include "features/map/SharePlan.h"
#include "features/map/WaypointSession.h"
#include "features/sharing/MapExchange.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <atomic>
#include <condition_variable>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

namespace lamium::map::sharedMap {
namespace {
using information::Support;
using sharing::MapExchange;
using Clock = std::chrono::steady_clock;
constexpr std::size_t batchesReady = 4; // Packed ahead of what is sent
constexpr auto saveEvery = std::chrono::seconds(60);

std::atomic<bool> running{false};
ll::event::ListenerPtr exitListener;
TraceBudget problems;
std::thread worker; // Client thread only
std::mutex mutex;   // All below: replies arrive outside the frame, and the worker packs.
std::condition_variable wake;
bool ending = false;
std::optional<SharePlan::Work> packing; // By the worker, now
MapExchange exchange;
SharePlan plan;
ShareState state;
unsigned world = 0;
std::optional<unsigned> epoch; // The store's, once it follows this world
unsigned generation = 0; // Work begun before it changed is dropped.
std::optional<std::filesystem::path> file;
bool active = false;   // The server side offers the map, as of the last frame.
bool relist = false;   // The whole record has to be looked through for what is due.
bool sending = false;  // The player's record goes there, as of the last frame.
bool unsaved = false;
std::uint64_t lastFrame = 0; // Unix milliseconds: chunks taken in this one were recorded since
Clock::time_point savedAt{};

std::uint64_t unixNow() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}
MapExchange::Now now() { return {Clock::now(), unixNow()}; }

std::vector<MapExchange::OwnChunk> pack(SharePlan::Work const& work, ShareState const& due, RegionData const& data, SharedChunkCodec& codec) {
    std::vector<MapExchange::OwnChunk> out;
    auto const region = keyOf(work.region);
    std::array<Column, 256> columns{};
    for (int i = 0; i < 256; ++i) {
        auto const& stamp = data.chunks[static_cast<size_t>(i)];
        if (work.old ? !due.due(stamp.time) : !work.chunks[static_cast<size_t>(i)]) continue;
        if (!copyChunk(data, {region.x * regionSide + i % 16, region.z * regionSide + i / 16}, columns)) continue;
        if (auto bytes = codec.pack(columns)) out.push_back({static_cast<std::uint8_t>(i), stamp.time, stamp.revision, std::move(*bytes)});
    }
    return out;
}
void run() noexcept {
    try {
        RegionCodec files;
        SharedChunkCodec chunks;
        std::unique_lock lock(mutex);
        while (!ending) {
            auto work = active && !state.takeBack && exchange.waitingPuts() < batchesReady ? plan.next(Clock::now()) : std::nullopt;
            if (!work) {
                wake.wait_for(lock, std::chrono::milliseconds(100));
                continue;
            }
            packing = work;
            auto const started = generation;
            auto const due = state;
            auto const here = world;
            lock.unlock();
            std::vector<MapExchange::OwnChunk> packed;
            bool later = false;
            try {
                auto const region = store::snapshot(here, layerOf(work->region), keyOf(work->region), files,
                                                    work->old ? std::max(due.from, due.sent) : 0);
                later = region.later;
                if (region.data) packed = pack(*work, due, *region.data, chunks);
            } catch (std::exception const& error) {
                later = true; // Not lost: tried again.
                traceLog(problems, 20, "Sharing the map: a region could not be read: {}", error.what());
            }
            lock.lock();
            packing.reset();
            if (started != generation) continue;
            if (later) {
                plan.again(*work, Clock::now());
                wake.wait_for(lock, std::chrono::milliseconds(100));
            } else exchange.put(work->region, std::move(packed), work->since);
        }
    } catch (...) { traceLog(problems, 20, "Sharing the map: its thread ended"); }
}
void endWorker() {
    {
        std::scoped_lock guard(mutex);
        ending = true;
    }
    wake.notify_all();
    if (worker.joinable()) worker.join();
    std::scoped_lock guard(mutex);
    ending = false;
    packing.reset();
}
// Caller holds the lock, here and below.
void save() {
    if (!unsaved || !file) return;
    savedAt = Clock::now();
    try {
        writeFileReplacing(*file, encode(state), "what is shared of the map");
        unsaved = false;
    } catch (std::exception const& error) { traceLog(problems, 20, "Sharing the map: what is shared could not be saved: {}", error.what()); }
}
void dropWork() {
    ++generation;
    plan.clear();
    exchange.reset();
    relist = state.sharing;
}
void forget() {
    save();
    state = {};
    dropWork();
    file.reset();
    world = 0;
    active = unsaved = sending = false;
    lastFrame = 0;
}
void leave() {
    endWorker();
    std::scoped_lock guard(mutex);
    forget();
}
// Follows the joined world; false between worlds.
bool follow() {
    auto const place = waypoints::place();
    if (!place.active) {
        if (world) forget();
        return false;
    }
    if (place.world != world) {
        forget();
        world = place.world;
        epoch.reset();
        if (place.mapFolder) {
            std::ifstream in(*place.mapFolder / shareStateFile, std::ios::binary);
            if (in) state = decodeShareState(std::string{std::istreambuf_iterator<char>(in), {}});
        }
        relist = state.sharing;
    }
    // None while a server's saved data is merged: nothing may be written there then.
    file = place.mapFolder ? std::optional(*place.mapFolder / shareStateFile) : std::nullopt;
    if (!store::follows(world)) return true;
    // The own map was cleared, or other data merged into it: old chunks may be new here.
    if (auto const current = store::epoch(); !epoch) epoch = current;
    else if (current != *epoch) {
        epoch = current;
        state.sent = 0;
        ++generation;
        plan.clear();
        relist = state.sharing;
    }
    return true;
}
class MapHandler : public ll::network::PacketHandlerBase<MapHandler, common::MapReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::MapReplyPacket const& packet) const {
        if (!running) return;
        try {
            auto const reply = common::decodeMapReply(packet.bytes);
            if (!reply) return traceLog(problems, 20, "The shared map: a malformed reply was dropped");
            std::scoped_lock guard(mutex);
            if (active) exchange.accept(*reply, now());
        } catch (...) {}
    }
};
}
void start() {
    if (!exitListener)
        exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) { leave(); });
    running = true;
}
void stop() {
    running = false;
    if (exitListener) ll::event::EventBus::getInstance().removeListener(exitListener);
    exitListener.reset();
    leave();
    store::trackRecorded(false);
}
void frame() {
    if (!running) return;
    try {
        bool const works = information::serverLink::support(common::sharedMapFeature, true) == Support::Works;
        bool const may = works && information::serverLink::support(common::changeMapFeature, true) == Support::Works;
        std::optional<common::MapRequest> request;
        bool needsWorker = false;
        {
            std::scoped_lock guard(mutex);
            if (!follow()) return;
            if (works != active) {
                // What was on its way is looked for again in the record.
                dropWork();
                active = works;
                if (active && state.takeBack) exchange.takeBack();
            }
            auto const at = now(); // Before the chunks are taken: what comes later is newer.
            bool const begins = active && may && state.sharing && !sending;
            sending = active && may && state.sharing;
            // What was recorded while nobody took it is in the record.
            if (begins) relist = true;
            store::trackRecorded(sending);
            if (sending) {
                for (auto const& [layer, chunk] : store::takeRecorded(world))
                    plan.recorded(sharedAt(layer, regionOfChunk(chunk)), static_cast<std::uint8_t>(chunkIndex(chunk)), at.steady, lastFrame);
                if (relist)
                    if (auto const saved = store::savedRegions(world)) {
                        std::vector<common::MapRegionAt> regions;
                        for (auto const& [layer, key] : *saved) regions.push_back(sharedAt(layer, key));
                        plan.record(std::move(regions));
                        relist = false;
                    }
                // The old record is through: what was recorded before the oldest chunk still on its way is there.
                if (!relist && plan.oldLeft() == 0 && !(packing && packing->old)) {
                    auto sent = at.unixMilliseconds;
                    for (auto const& oldest : {plan.oldest(), exchange.oldestPut(), packing ? std::optional(packing->since) : std::nullopt})
                        if (oldest) sent = std::min(sent, *oldest);
                    if (sent > state.sent) {
                        state.sent = sent;
                        unsaved = true;
                    }
                    if (at.steady - savedAt >= saveEvery) save();
                }
            }
            lastFrame = at.unixMilliseconds;
            if (exchange.takeTookBack()) {
                state.takeBack = false;
                state.sent = 0;
                relist = state.sharing;
                unsaved = true;
                save();
            }
            if (active) request = exchange.next(at, may);
            needsWorker = active && !plan.empty();
        }
        if (needsWorker && !worker.joinable()) worker = std::thread(run);
        // Sent without the lock: in single player the answer may come at once.
        if (request) common::MapRequestPacket{common::encode(*request)}.sendToServer();
    } catch (...) { traceLog(problems, 20, "The shared map: a request could not be sent"); }
}
Status status() {
    Status out;
    out.seeing = information::serverLink::support(common::sharedMapFeature, running);
    out.changing = out.seeing == Support::Works ? information::serverLink::support(common::changeMapFeature, running) : out.seeing;
    std::scoped_lock guard(mutex);
    out.sharing = state.sharing;
    out.takingBack = state.takeBack;
    out.full = exchange.full(Clock::now());
    out.regionsLeft = plan.oldLeft();
    return out;
}
void share(bool before) {
    std::scoped_lock guard(mutex);
    if (!world) return;
    state.turnOn(before, unixNow());
    relist = true;
    unsaved = true;
    save();
}
void stopSharing(bool remove) {
    std::scoped_lock guard(mutex);
    if (!world) return;
    state.turnOff(remove);
    // What waits is not sent any more; what is on its way arrives, or goes with the rest.
    ++generation;
    plan.clear();
    relist = false;
    exchange.dropWaiting();
    if (remove && active) exchange.takeBack();
    unsaved = true;
    save();
}
void shareArea(MapLayer layer, area_image::Area area) {
    if (!layerAllowed(layer) || !area_image::fits(area)) return;
    std::scoped_lock guard(mutex);
    if (!active) return;
    for (auto const& [region, chunks] : chunksOf(layer, area.x0, area.z0, area.x1 - 1, area.z1 - 1)) plan.chosen(region, chunks, Clock::now(), unixNow());
}
void want(MapLayer layer, std::vector<RegionKey> const& regions) {
    std::vector<common::MapRegionAt> wanted;
    for (auto const& key : regions) wanted.push_back(sharedAt(layer, key));
    std::scoped_lock guard(mutex);
    if (!active) return;
    exchange.watch();
    exchange.want(std::move(wanted));
}
}
