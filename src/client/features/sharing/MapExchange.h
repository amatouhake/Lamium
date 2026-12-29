#pragma once
#include "common/SharedMap.h"
#include <chrono>
#include <deque>
#include <map>

namespace lamium::sharing {
// This client's side of the shared map's messages (docs/SHARED-MAP.md): sends
// the player's own chunks, keeps what others shared where the client wants it,
// and repeats what is not answered. Pure; SharedMapSession.cpp sends.
class MapExchange {
public:
    using Clock = std::chrono::steady_clock;
    using At = common::MapRegionAt;
    struct Now {
        Clock::time_point steady;
        std::uint64_t unixMilliseconds = 0;
    };
    // The server takes 40 a second and drops the rest without a word.
    static constexpr auto spacing = std::chrono::milliseconds(35);
    // One's own go slower, about 220 KB a second at most: many send from home.
    static constexpr auto putSpacing = std::chrono::milliseconds(125);
    static constexpr auto patience = std::chrono::seconds(5), busyWait = std::chrono::seconds(1), fullWait = std::chrono::seconds(60);
    static constexpr std::size_t mostOnTheirWay = 4, mostPuts = 2, mostKept = 64 * 1024 * 1024;

    struct OwnChunk {
        std::uint8_t index = 0;
        std::uint64_t recorded = 0; // Unix milliseconds of this computer; 0: not known
        std::uint16_t revision = 0;
        std::string bytes;
    };
    struct Kept {
        std::string bytes, by;
        std::uint16_t revision = 0;
        std::uint32_t age = common::unknownAge; // When it came
        Clock::time_point came;
    };
    struct Region {
        std::uint64_t latest = 0, have = 0; // The server's last change, and up to where it is here
        std::map<std::uint8_t, Kept> chunks;
        std::size_t bytes = 0;
        std::uint64_t used = 0; // The last `want` that named it
    };

    explicit MapExchange(std::size_t most = mostKept) : most(most) {}
    void reset() { *this = MapExchange(most); }
    // ---- What others shared ----
    // Lists what is there from now on. Nothing is asked before.
    void watch() { watching = true; }
    bool listed() const { return complete; }
    std::map<At, Region> const& regions() const { return known; }
    // The regions to have, the most wanted first; replaces the last ones.
    void want(std::vector<At> regions) {
        wanted = std::move(regions);
        idle = false;
        ++uses;
        for (auto const& at : wanted) if (auto found = known.find(at); found != known.end()) found->second.used = uses;
    }
    // Regions listed or changed here since the last call.
    std::vector<At> takeChanged() { return std::exchange(changed, {}); }
    // ---- One's own ----
    // `since`: they stand for what was recorded from then on (Unix milliseconds).
    void put(At const& at, std::vector<OwnChunk> chunks, std::uint64_t since) {
        std::size_t size = 0;
        Batch batch{at, {}, since};
        for (auto& chunk : chunks) {
            auto const add = common::mapChunkHead + chunk.bytes.size();
            if (!batch.chunks.empty() && size + add > common::mapBody) {
                puts.push_back(std::exchange(batch, Batch{at, {}, since}));
                size = 0;
            }
            size += add;
            batch.chunks.push_back(std::move(chunk));
        }
        if (!batch.chunks.empty()) puts.push_back(std::move(batch));
    }
    std::size_t waitingPuts() const { return puts.size(); } // Those on their way too
    // The earliest `since` of what the server has not taken yet.
    std::optional<std::uint64_t> oldestPut() const {
        std::optional<std::uint64_t> out;
        for (auto const& batch : puts) out = std::min(out.value_or(batch.since), batch.since);
        return out;
    }
    // What is not on its way yet is not sent, and what is lost on it not again.
    void dropWaiting() {
        std::erase_if(puts, [](Batch const& batch) { return !batch.request; });
        for (auto& batch : puts) batch.dropped = true;
    }
    bool full(Clock::time_point now) const { return now < noPutsBefore && fullPuts; }
    // Everything this player shared goes; what still waits to be sent is not. `tookBack` says once when it is done.
    // `ask`: the wish's own number, the same however often it is asked.
    void takeBack(std::uint64_t ask) {
        dropWaiting();
        takeBackAsk = ask;
        takingBack = true;
        askBackAt = {};
    }
    bool isTakingBack() const { return takingBack; }
    bool takeTookBack() { return std::exchange(tookBack, false); }

    // The next message to send, if any. `mayPut`: this player may share here now.
    std::optional<common::MapRequest> next(Now now, bool mayPut) {
        std::erase_if(sent, [&](auto const& one) {
            if (now.steady - one.second.at <= patience) return false;
            notTaken(one.first);
            return true;
        });
        if (sent.size() >= mostOnTheirWay || now.steady - lastSent < spacing) return {};
        if (takingBack && !asked(common::MapAsk::TakeBack) && now.steady >= askBackAt
            && std::ranges::none_of(puts, [](Batch const& batch) { return batch.request != 0; }))
            return send({0, common::MapAsk::TakeBack, {}, takeBackAsk, {}}, now);
        if (watching && !complete && !asked(common::MapAsk::List)) return send({0, common::MapAsk::List, {}, cursor, {}}, now);
        bool const putDue = mayPut && !takingBack && now.steady >= noPutsBefore && now.steady - lastPut >= putSpacing;
        if (putDue && std::ranges::count_if(puts, [](Batch const& batch) { return batch.request != 0; }) < static_cast<std::ptrdiff_t>(mostPuts))
            if (auto due = std::ranges::find(puts, 0u, &Batch::request); due != puts.end()) {
                common::MapRequest request{0, common::MapAsk::Put, due->at, 0, {}};
                for (auto const& chunk : due->chunks) {
                    auto const age = now.unixMilliseconds > chunk.recorded ? (now.unixMilliseconds - chunk.recorded) / 1000 : 0;
                    request.chunks.push_back({chunk.index, chunk.recorded ? static_cast<std::uint32_t>(std::min<std::uint64_t>(age, common::unknownAge - 1))
                                                                          : common::unknownAge, chunk.revision, chunk.bytes});
                }
                lastPut = now.steady;
                due->request = nextId; // As `send` names it
                return send(std::move(request), now);
            }
        if (idle) return {};
        makeRoom();
        bool waits = false;
        for (auto const& at : wanted) {
            auto const found = known.find(at);
            if (found == known.end() || found->second.latest <= found->second.have) continue;
            // Full with what is wanted more: a region not begun stays out.
            if (!found->second.have && kept >= most) continue;
            waits = true;
            if (std::ranges::any_of(sent, [&](auto const& one) { return one.second.ask == common::MapAsk::Get && one.second.where == at; })) continue;
            return send({0, common::MapAsk::Get, at, found->second.have, {}}, now);
        }
        idle = !waits;
        return {};
    }
    void accept(common::MapReply const& reply, Now now) {
        if (reply.id == 0) { // News. What lies before it is still asked for.
            if (watching && reply.ask == common::MapAsk::List) heard(reply.regions);
            return;
        }
        auto const found = sent.find(reply.id);
        if (found == sent.end() || found->second.ask != reply.ask || (reply.ask == common::MapAsk::Get && found->second.where != reply.region)) return;
        auto const request = found->second;
        sent.erase(found);
        switch (reply.ask) {
        case common::MapAsk::List:
            if (reply.status != common::MapStatus::Done) return;
            heard(reply.regions);
            if (!reply.regions.empty()) cursor = reply.regions.back().latest;
            complete = !reply.more;
            return;
        case common::MapAsk::Get:
            // Let go of meanwhile: what came after `after` is not all of it.
            if (reply.status == common::MapStatus::Done && known[reply.region].have == request.after) received(reply, now.steady);
            else idle = false;
            return;
        case common::MapAsk::Put: {
            auto const batch = std::ranges::find(puts, reply.id, &Batch::request);
            if (batch == puts.end()) return;
            fullPuts = reply.status == common::MapStatus::Full;
            if (reply.status == common::MapStatus::Done) puts.erase(batch);
            else {
                notTaken(reply.id);
                noPutsBefore = now.steady + (fullPuts || reply.status == common::MapStatus::Refused ? Clock::duration(fullWait) : Clock::duration(busyWait));
            }
            return;
        }
        case common::MapAsk::TakeBack:
            if (request.after != takeBackAsk) return; // An older wish's
            if (reply.status == common::MapStatus::Done) {
                takingBack = false;
                tookBack = true;
            } else askBackAt = now.steady + busyWait;
            return;
        default: return;
        }
    }
private:
    struct Batch {
        At at;
        std::vector<OwnChunk> chunks;
        std::uint64_t since = 0;
        std::uint32_t request = 0; // On its way under this id
        bool dropped = false;      // Not sent again: taken back meanwhile
    };
    struct Sent {
        common::MapAsk ask;
        At where;
        std::uint64_t after;
        Clock::time_point at;
    };
    std::size_t most;
    std::map<At, Region> known;
    std::vector<At> wanted, changed;
    std::deque<Batch> puts;
    std::map<std::uint32_t, Sent> sent;
    std::uint32_t nextId = 1;
    std::uint64_t cursor = 0, uses = 0, takeBackAsk = 0;
    std::size_t kept = 0;
    bool idle = false; // Nothing wanted is missing, as of the last look: they can be thousands.
    bool watching = false, complete = false, takingBack = false, tookBack = false, fullPuts = false;
    Clock::time_point lastSent{}, lastPut{}, noPutsBefore{}, askBackAt{};

    bool asked(common::MapAsk ask) const {
        return std::ranges::any_of(sent, [&](auto const& one) { return one.second.ask == ask; });
    }
    void notTaken(std::uint32_t id) {
        auto const batch = std::ranges::find(puts, id, &Batch::request);
        if (batch == puts.end()) return;
        if (batch->dropped) puts.erase(batch);
        else batch->request = 0;
    }
    common::MapRequest send(common::MapRequest request, Now now) {
        request.id = nextId;
        if (++nextId == 0) nextId = 1;
        sent[request.id] = {request.ask, request.region, request.after, now.steady};
        lastSent = now.steady;
        return request;
    }
    void heard(std::vector<common::MapRegionNews> const& news) {
        for (auto const& one : news) {
            auto& region = known[one.region];
            if (one.latest <= region.latest) continue;
            if (!region.latest) region.used = uses;
            region.latest = one.latest;
            idle = false;
            changed.push_back(one.region);
        }
    }
    void received(common::MapReply const& reply, Clock::time_point now) {
        auto& region = known[reply.region];
        region.latest = std::max(region.latest, reply.latest);
        for (auto const& chunk : reply.chunks) {
            if (auto const old = region.chunks.find(chunk.index); old != region.chunks.end()) {
                region.bytes -= old->second.bytes.size();
                kept -= old->second.bytes.size();
                region.chunks.erase(old);
            }
            if (chunk.bytes.empty()) continue; // Taken back
            region.chunks[chunk.index] = {chunk.bytes, reply.names[chunk.by], chunk.revision, chunk.age, now};
            region.bytes += chunk.bytes.size();
            kept += chunk.bytes.size();
        }
        // Without a word of its last change the server has nothing there any more: not asked again.
        region.have = reply.more ? reply.chunks.back().change : reply.latest ? reply.latest : region.latest;
        if (!reply.chunks.empty()) changed.push_back(reply.region);
        idle = false;
        makeRoom();
    }
    // Lets go of what was wanted longest ago; asked for again when it is wanted. Not a change: what
    // was drawn from it still stands.
    void makeRoom() {
        while (kept >= most) {
            auto oldest = known.end();
            for (auto it = known.begin(); it != known.end(); ++it)
                if (it->second.bytes && it->second.used < uses && (oldest == known.end() || it->second.used < oldest->second.used)) oldest = it;
            if (oldest == known.end()) return; // All wanted now
            kept -= std::exchange(oldest->second.bytes, 0);
            oldest->second.chunks.clear();
            oldest->second.have = 0;
        }
    }
};
}
