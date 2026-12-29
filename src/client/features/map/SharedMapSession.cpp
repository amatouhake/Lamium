#include "features/map/SharedMapSession.h"
#include "app/Runtime.h"
#include "app/TraceLog.h"
#include "common/AtomicFile.h"
#include "common/Packets.h"
#include "features/information/ServerLink.h"
#include "features/map/MapColors.h"
#include "features/map/MapStore.h"
#include "features/map/SharedChunk.h"
#include "features/map/SharePlan.h"
#include "features/map/SharedView.h"
#include "features/map/WaypointSession.h"
#include "features/sharing/MapExchange.h"
#include "features/sharing/SharedLink.h"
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
constexpr auto lookEvery = std::chrono::milliseconds(250); // At what the views show
constexpr auto viewKept = std::chrono::seconds(1);         // Without a new call it is closed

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
unsigned world = 0, joins = 0;
std::optional<unsigned> epoch; // The store's, once it follows this world
unsigned generation = 0; // Work begun before it changed is dropped.
std::optional<std::filesystem::path> file;
bool active = false;   // The server side offers the map, as of the last frame.
bool relist = false;   // The whole record has to be looked through for what is due.
bool sending = false;  // The player's record goes there, as of the last frame.
bool unsaved = false;
std::uint64_t lastFrame = 0; // Unix milliseconds: chunks taken in this one were recorded since
Clock::time_point savedAt{};
bool shown = true;     // "Shared map", as of the last frame
bool retell = false;   // The store has to hear of every region, not only of those that change.
struct View { MapLayer layer; area_image::Area blocks; Clock::time_point at; };
std::array<std::optional<View>, 3> views; // By Viewer
Clock::time_point lookedAt{};
std::map<std::pair<int, int>, ExploredIndex::Bounds> reaches;
std::unique_ptr<SharedChunkCodec> reader; // For the client's thread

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
        if (work.old ? !due.due(stamp.time, stamp.revision >= columnRevision) : !work.chunks[static_cast<size_t>(i)]) continue;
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
    reaches.clear();
    retell = true;
}
void forget() {
    save();
    state = {};
    dropWork();
    file.reset();
    world = 0;
    active = unsaved = sending = false;
    lastFrame = 0;
    views = {};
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
        // Other data merged into this world's: what the player chose stands, and while the map's folder is
        // away nothing can be read. Its chunks bring their own times, older than `sent`.
        bool const merged = world && place.joins == joins;
        if (merged && file.has_value() != place.mapFolder.has_value()) {
            state.sent = 0;
            unsaved = true;
        }
        auto const chosen = state;
        forget();
        world = place.world;
        joins = place.joins;
        epoch.reset();
        if (merged) {
            state = chosen;
            unsaved = state != ShareState{};
        } else if (place.mapFolder) {
            std::ifstream in(*place.mapFolder / shareStateFile, std::ios::binary);
            if (in) state = decodeShareState(std::string{std::istreambuf_iterator<char>(in), {}});
        }
        relist = state.sharing;
    }
    // None while a server's saved data is merged: nothing may be written there then.
    file = place.mapFolder ? std::optional(*place.mapFolder / shareStateFile) : std::nullopt;
    if (!store::follows(world)) return true;
    // The own map was cleared, or other data merged into it: old chunks may be new here.
    if (auto const current = store::epoch(); !epoch) {
        epoch = current;
        retell = true;
    } else if (current != *epoch) {
        epoch = current;
        state.sent = 0;
        unsaved = unsaved || state != ShareState{};
        retell = true;
        ++generation;
        plan.clear();
        relist = state.sharing;
    }
    return true;
}
// Asks for what the views show and tells the store what came.
void look(Clock::time_point at) {
    bool const wanted = Runtime::instance().snapshot()->map.sharedMap;
    if (shown != wanted) {
        shown = wanted;
        retell = true;
        lookedAt = {};
    }
    if (active && at - lookedAt >= lookEvery) {
        lookedAt = at;
        std::vector<common::MapRegionAt> regions;
        for (auto& view : views) {
            if (view && at - view->at > viewKept) view.reset();
            if (!view || !shown) continue;
            exchange.watch();
            for (auto const& one : sharedIn(exchange.regions(), view->layer, view->blocks)) regions.push_back(one);
        }
        exchange.want(std::move(regions));
        reaches = sharedReach(exchange.regions());
    }
    auto const changed = exchange.takeChanged();
    if (!store::follows(world)) {
        retell = true;
        return;
    }
    std::vector<store::SharedChange> changes;
    auto const tell = [&](common::MapRegionAt const& region, MapExchange::Region const& is) {
        changes.push_back({layerOf(region), keyOf(region), !is.chunks.empty()});
    };
    if (retell && shown) {
        for (auto const& [region, is] : exchange.regions()) if (!is.chunks.empty()) tell(region, is);
    } else if (shown) {
        for (auto const& region : changed)
            if (auto const found = exchange.regions().find(region); found != exchange.regions().end()) tell(region, found->second);
    }
    if (retell || !changes.empty()) store::sharedChanged(world, changes, retell);
    retell = false;
}
MapExchange::Region const* regionOf(MapLayer layer, RegionKey key) {
    if (!shown || !active) return nullptr;
    auto const found = exchange.regions().find(sharedAt(layer, key));
    return found == exchange.regions().end() || found->second.chunks.empty() ? nullptr : &found->second;
}
std::optional<std::array<Column, 256>> read(std::string_view bytes) {
    if (!reader) reader = std::make_unique<SharedChunkCodec>();
    return reader->unpack(bytes);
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
                if (active && state.takeBack) exchange.takeBack(state.takeBackAsk);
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
            look(at.steady);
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
    state.turnOff(remove, sharing::newId());
    // What waits is not sent any more; what is on its way arrives, or goes with the rest.
    ++generation;
    plan.clear();
    relist = false;
    exchange.dropWaiting();
    if (remove && active) exchange.takeBack(state.takeBackAsk);
    unsaved = true;
    save();
}
void shareArea(MapLayer layer, area_image::Area area) {
    if (!layerAllowed(layer) || !area_image::fits(area)) return;
    std::scoped_lock guard(mutex);
    if (!active) return;
    for (auto const& [region, chunks] : chunksOf(layer, area.x0, area.z0, area.x1 - 1, area.z1 - 1)) plan.chosen(region, chunks, Clock::now(), unixNow());
}
void show(Viewer viewer, MapLayer layer, area_image::Area blocks) {
    std::scoped_lock guard(mutex);
    auto& view = views[static_cast<size_t>(viewer)];
    if (!view || view->layer != layer) lookedAt = {}; // Another layer does not wait for the next look.
    view = View{layer, blocks, Clock::now()};
}
std::optional<ExploredIndex::Bounds> reach(MapLayer layer) {
    std::scoped_lock guard(mutex);
    if (!shown || !active) return std::nullopt;
    auto const at = sharedAt(layer, {});
    auto const found = reaches.find({at.dimension, at.band});
    return found == reaches.end() ? std::nullopt : std::optional(found->second);
}
std::vector<int> customDimensions() {
    std::scoped_lock guard(mutex);
    std::vector<int> out;
    if (!shown || !active) return out;
    for (auto const& [layer, bounds] : reaches)
        if (layer.first >= 3 && (out.empty() || out.back() != layer.first)) out.push_back(layer.first);
    return out;
}
bool chunk(MapLayer layer, ChunkKey key, std::array<Column, 256>& out) {
    std::scoped_lock guard(mutex);
    auto const* region = regionOf(layer, regionOfChunk(key));
    if (!region) return false;
    auto const found = region->chunks.find(static_cast<std::uint8_t>(chunkIndex(key)));
    if (found == region->chunks.end()) return false;
    auto const columns = read(found->second.bytes);
    if (columns) out = *columns;
    return columns.has_value();
}
std::optional<Land> land(MapLayer layer, int x, int z) {
    std::scoped_lock guard(mutex);
    auto const* region = regionOf(layer, regionOfBlock(x, z));
    if (!region) return std::nullopt;
    auto const found = region->chunks.find(static_cast<std::uint8_t>(chunkIndex({floorDiv(x, 16), floorDiv(z, 16)})));
    if (found == region->chunks.end()) return std::nullopt;
    auto const columns = read(found->second.bytes);
    if (!columns) return std::nullopt;
    auto const& column = (*columns)[static_cast<size_t>(columnIndex(x, z))];
    if (!(column.color >> 24)) return std::nullopt;
    Land out{column, found->second.by, std::nullopt};
    if (found->second.age != common::unknownAge) {
        auto const since = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - found->second.came).count();
        out.daysAgo = static_cast<int>((std::int64_t(found->second.age) + since) / (24 * 60 * 60));
    }
    return out;
}
bool fillUnder(unsigned at, MapLayer layer, RegionKey key, SharedChunkCodec& codec, RegionData& own) {
    std::vector<std::pair<std::uint8_t, std::string>> chunks; // Unpacked without the lock
    {
        std::scoped_lock guard(mutex);
        auto const* region = at == world ? regionOf(layer, key) : nullptr;
        if (!region) return false;
        for (auto const& [index, kept] : region->chunks) chunks.emplace_back(index, kept.bytes);
    }
    bool any = false;
    for (auto const& [index, bytes] : chunks)
        if (auto const columns = codec.unpack(bytes))
            any = map::fillUnder(own, {key.x * regionSide + index % 16, key.z * regionSide + index / 16}, *columns) || any;
    return any;
}
}
