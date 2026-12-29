#include "features/map/SharePlan.h"
#include "features/map/SharedChunk.h"
#include "features/map/SharedView.h"
#include "features/map/WorldMapLayout.h"
#include "features/sharing/MapExchange.h"
#include "server/SharedMap.h"
#include <string>
void check(bool, char const*);
namespace {
using namespace lamium;
using namespace std::chrono_literals;
using map::blockStates;
using map::Column;
using map::SharePlan;
using map::ShareState;
using sharing::MapExchange;
using common::MapRegionAt;
using Columns = std::array<Column, 256>;

std::string state(std::string const& name, std::string const& more = {}) {
    auto const text = [](std::string const& s) { return std::string{static_cast<char>(s.size()), '\0'} + s; };
    return std::string("\x0a\0\0", 3) + '\x08' + text("name") + text(name) + '\x0a' + text("states") + more + '\0' + '\x03' + text("version") + "\x21\x3c\x15\x01" + '\0';
}
Columns ground(std::uint16_t block) {
    Columns columns{};
    for (size_t i = 0; i < 256; ++i) {
        columns[i] = {map::packColor(static_cast<int>(i), 160, 60), static_cast<std::int16_t>(i % 7 ? 70 : -60), block,
                      block ? map::Tint{200, 210, 90} : map::Tint{}};
        if (i % 50 == 0) columns[i] = {}; // Not recorded
    }
    return columns;
}
void chunks() {
    map::SharedChunkCodec codec;
    auto const grass = blockStates().intern(state("minecraft:shared_grass"));
    auto const columns = ground(grass);
    auto const bytes = codec.pack(columns);
    check(bytes && bytes->size() <= common::maxMapChunk && codec.unpack(*bytes) == columns, "a chunk packed alone comes back with its blocks, tints and heights");
    check(!codec.pack(Columns{}), "a chunk with nothing recorded is not packed");
    auto high = ground(0);
    high[3].height = 32767;
    high[4].height = -32768;
    check(codec.unpack(*codec.pack(high)) == high, "any height comes back");
    bool sound = true;
    for (size_t i = 0; i < bytes->size(); ++i) {
        codec.unpack(std::string_view(*bytes).substr(0, i));
        for (int bit = 0; bit < 8; ++bit) {
            auto bad = *bytes;
            bad[i] = static_cast<char>(bad[i] ^ (1 << bit));
            if (auto const got = codec.unpack(bad))
                for (auto const& c : *got) sound = sound && (c.color == 0 || c.color >> 24 == 255);
        }
    }
    check(sound && !codec.unpack("") && !codec.unpack(std::string("\x02", 1) + bytes->substr(1)), "cut, damaged or of a later format it does no harm");
    std::string bomb(1 + ZSTD_compressBound(1 << 24), '\0');
    std::string const zeros(1 << 24, '\0');
    bomb[0] = 1;
    bomb.resize(1 + ZSTD_compress(bomb.data() + 1, bomb.size() - 1, zeros.data(), zeros.size(), 3));
    check(bomb.size() < common::maxMapChunk && !codec.unpack(bomb), "one that would grow large is not unpacked");
}
void states() {
    check(map::soundState(state("minecraft:dirt")) && map::soundState(state("a:b", std::string("\x01\x01\0x\x01", 5))), "the game's descriptions of blocks are let through");
    check(!map::soundState("") && !map::soundState("grass") && !map::soundState(state("")) && !map::soundState(state("minecraft:dirt") + "x")
              && !map::soundState(state("a:b", std::string("\x0a\x01\0x\0", 5))) && !map::soundState(state("a:b", std::string("\x09\x01\0x\x01\0\0\0\0", 9))),
          "nothing else is: the game would read it");
    map::BlockStates table;
    table.intern("own");
    check(table.internForeign("one", 1) && !table.internForeign("two", 1) && table.internForeign("own", 1) && table.intern("two"),
          "others' states have a share of their own");
    // Unknown to this client and not sound: the color it came with stays.
    map::SharedChunkCodec codec;
    auto odd = ground(blockStates().intern("no nbt at all"));
    auto const got = codec.unpack(*codec.pack(odd));
    check(got && *got == odd, "one's own table is not asked to prove its states");
}
void plans() {
    ShareState s;
    s.turnOn(true, 1000);
    check(s.due(5) && s.due(0), "with the old record everything goes");
    s.sent = 900;
    check(!s.due(5) && !s.due(0) && s.due(900), "then what came since");
    s.turnOn(false, 1000);
    check(!s.due(999) && !s.due(0) && s.due(1000), "without it only what is recorded from now on");
    check(!s.due(999, true) && s.due(1000, true), "never what was recorded before, however it was recorded");
    s.turnOn(true, 1000);
    s.sent = 900;
    check(s.due(5, true) && s.due(0, true), "one recorded anew in the same colors keeps its time and goes once more");
    s.turnOff(false, 6);
    check(!s.takeBack, "what is shared may stay");
    s.turnOff(true, 7);
    check(!s.sharing && s.takeBack && s.takeBackAsk == 7 && map::decodeShareState(map::encode(s)) == s, "what is chosen is kept");
    check(map::decodeShareState("") == ShareState{} && map::decodeShareState("{\"sharing\": 1}") == ShareState{}, "a damaged file shares nothing");
    SharePlan plan;
    SharePlan::Clock::time_point now{1h};
    MapRegionAt const a{0, MapRegionAt::noBand, 0, 0}, b{0, -4, 1, -1};
    plan.record({b});
    plan.recorded(a, 3, now, 50);
    plan.recorded(a, 9, now + 3s, 60);
    auto const first = plan.next(now);
    check(first && first->old && first->region == b && !plan.next(now + 4s) && plan.oldest() == 50, "a chunk just recorded rests while the old record goes");
    auto const second = plan.next(now + 5s);
    check(second && !second->old && second->chunks.count() == 2 && second->since == 50 && plan.empty(), "then a region's go together");
    SharePlan layers;
    layers.record({b, {0, 3, 0, 0}, a});
    check(layers.next(now)->region == a && layers.next(now)->region == b, "the surface of the old record goes before its caves");
    plan.again(*second, now);
    plan.chosen(a, map::ChunkMask{}.set(1), now, 70);
    auto const chosen = plan.next(now);
    check(chosen && chosen->chunks.count() == 3 && chosen->since == 50, "a chosen one goes at once");
    auto const area = map::chunksOf(map::caveLayer(1, 40), -1, 0, 16, 15);
    check(area.size() == 2 && area.at({1, 2, -1, 0}).count() == 1 && area.at({1, 2, 0, 0}).count() == 2, "an area takes every chunk it touches");
    check(map::layerOf(b) == map::MapLayer{0, -4, true} && map::layerOf(a) == map::surfaceLayer(0), "a region says its layer");
}
// Two clients and the server side, with every `lose`th answer lost.
struct Server {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "lamium-map-exchange-test";
    server::SharedMap map;
    MapExchange::Now now{MapExchange::Clock::time_point{1h}, 1'800'000'000'000};
    int asked = 0, lose = 0;
    std::uint64_t told = 0;
    explicit Server(std::uint64_t most = server::SharedMap::mostBytes) : map(most) {
        std::filesystem::remove_all(folder);
        map.open(folder);
    }
    ~Server() {
        map.close();
        std::filesystem::remove_all(folder);
    }
    server::SharedMap::Time time() const { return {static_cast<std::int64_t>(now.unixMilliseconds), now.steady}; }
    void run(std::vector<std::pair<char const*, MapExchange*>> const& clients, std::chrono::milliseconds length) {
        for (auto passed = 0ms; passed < length; passed += 10ms) {
            now.steady += 10ms;
            now.unixMilliseconds += 10;
            for (auto const& [name, client] : clients)
                if (auto const request = client->next(now, true)) {
                    auto const read = common::decodeMapRequest(common::encode(*request));
                    if (++asked; lose && asked % lose == 0) continue;
                    if (read) client->accept(*common::decodeMapReply(common::encode(map.answer({name, name}, *read, true, time()))), now);
                }
            if (passed % 1000ms == 0ms) {
                auto news = map.news(told);
                news.more = false;
                if (!news.regions.empty()) {
                    told = news.regions.back().latest;
                    for (auto const& [name, client] : clients) client->accept(news, now);
                }
            }
            map.work(time());
        }
    }
};
std::vector<MapExchange::OwnChunk> own(int count, std::uint64_t recorded, std::size_t size = 300) {
    std::vector<MapExchange::OwnChunk> out;
    for (int i = 0; i < count; ++i) out.push_back({static_cast<std::uint8_t>(i), recorded, 5, std::string(size, static_cast<char>('a' + i % 26))});
    return out;
}
void together() {
    MapRegionAt const a{0, MapRegionAt::noBand, 0, 0}, b{1, 2, 3, -4};
    for (int const lose : {0, 4}) {
        Server server;
        server.lose = lose;
        MapExchange alex, sam;
        check(!alex.next(server.now, true), "nothing is asked before it is wanted");
        alex.put(a, own(256, server.now.unixMilliseconds - 60'000), 7);
        alex.put(b, own(3, 0), 9);
        check(alex.waitingPuts() > 3 && alex.oldestPut() == 7, "a region goes in messages that fit");
        sam.watch();
        sam.want({a});
        server.run({{"Alex", &alex}, {"Sam", &sam}}, lose ? 120s : 6s);
        check(alex.waitingPuts() == 0 && !alex.oldestPut(), "all of one's own arrives, also with answers lost");
        auto const& got = sam.regions();
        check(sam.listed() && got.size() == 2 && got.at(a).chunks.size() == 256 && got.at(b).chunks.empty(), "others hear of every region and have those they want");
        check(got.at(a).chunks.at(7).by == "Alex" && got.at(a).chunks.at(7).bytes == own(8, 0).back().bytes && got.at(a).chunks.at(7).age >= 60
                  && got.at(a).chunks.at(7).age < 200,
              "with whose they are and how old");
        sam.want({b});
        server.run({{"Sam", &sam}}, lose ? 30s : 1s);
        check(sam.regions().at(b).chunks.at(0).age == common::unknownAge, "one of unknown age stays that");
        sam.takeChanged();
        auto newer = own(1, server.now.unixMilliseconds);
        newer[0].bytes = "new";
        sam.want({a});
        alex.put(a, newer, 1);
        server.run({{"Alex", &alex}, {"Sam", &sam}}, lose ? 60s : 3s);
        check(sam.regions().at(a).chunks.at(0).bytes == "new" && !sam.takeChanged().empty(), "a change shows without being asked for");
        alex.put(a, own(256, server.now.unixMilliseconds + 1000), 1);
        alex.takeBack(5);
        server.run({{"Alex", &alex}, {"Sam", &sam}}, lose ? 120s : 5s);
        check(alex.takeTookBack() && !alex.takeTookBack() && !alex.isTakingBack() && alex.waitingPuts() == 0 && sam.regions().at(a).chunks.empty(),
              "what is taken back goes from everyone, and what waited is not sent");
    }
}
void limits() {
    MapRegionAt const a{0, MapRegionAt::noBand, 0, 0}, b{0, MapRegionAt::noBand, 1, 0};
    {
        Server server(server::SharedMap::leastFile);
        MapExchange alex;
        alex.put(a, own(1, 5), 1);
        alex.put(b, own(1, 5), 1);
        server.run({{"Alex", &alex}}, 10s);
        check(alex.waitingPuts() == 1 && alex.full(server.now.steady) && server.asked == 2, "a full server is not asked again at once, and nothing is lost");
        server.run({{"Alex", &alex}}, 60s);
        check(server.asked == 3, "but later");
    }
    Server server;
    MapExchange alex, sam(5000);
    alex.put(a, own(10, 5), 1);
    alex.put(b, own(10, 5), 1);
    sam.watch();
    sam.want({a});
    server.run({{"Alex", &alex}, {"Sam", &sam}}, 3s);
    sam.want({b});
    server.run({{"Sam", &sam}}, 3s);
    check(sam.regions().at(b).chunks.size() == 10 && sam.regions().at(a).chunks.empty(), "past its memory the client lets go of what it no longer wants");
    sam.want({a});
    server.run({{"Sam", &sam}}, 3s);
    check(sam.regions().at(a).chunks.size() == 10, "and gets it again");
    // More wanted than fits: what came stays, the rest is not asked for again and again.
    MapExchange small(2000);
    small.watch();
    small.want({a, b});
    server.run({{"Small", &small}}, 3s);
    auto const before = server.asked;
    small.want({a, b});
    server.run({{"Small", &small}}, 3s);
    check(small.regions().at(a).chunks.size() == 10 && small.regions().at(b).chunks.empty() && server.asked == before, "full with what is wanted more, it asks no further");
    small.want({b});
    server.run({{"Small", &small}}, 3s);
    check(small.regions().at(b).chunks.size() == 10, "until that is not wanted any more");
    MapExchange quiet;
    quiet.put(a, own(1, 5), 1);
    check(!quiet.next(server.now, false) && quiet.next(server.now, true), "who may not share sends nothing");
    quiet.takeBack(5);
    server.run({{"Quiet", &quiet}}, 10s);
    check(quiet.takeTookBack() && quiet.waitingPuts() == 0, "one lost on its way is not sent again after taking back");
}
// What the network does to answers, by hand.
void late() {
    MapRegionAt const a{0, MapRegionAt::noBand, 0, 0}, b{0, MapRegionAt::noBand, 1, 0};
    Server server;
    MapExchange alex, sam(5000);
    alex.put(a, own(10, 5), 1);
    alex.put(b, own(10, 5), 1);
    sam.watch();
    sam.want({a});
    server.run({{"Alex", &alex}, {"Sam", &sam}}, 3s);
    auto newer = own(1, server.now.unixMilliseconds);
    newer[0].bytes = "new";
    alex.put(a, newer, 1);
    server.run({{"Alex", &alex}}, 1s);
    auto news = server.map.news(0);
    news.more = false;
    sam.accept(news, server.now);
    auto const pass = [&] { server.now.steady += 50ms; };
    auto const answer = [&](common::MapRequest const& request) { return server.map.answer({"Sam", "Sam"}, request, true, server.time()); };
    pass();
    auto const change = sam.next(server.now, true);
    check(change && change->region == a && change->after != 0, "only what is new is asked for");
    if (!change) return;
    auto const held = answer(*change);
    sam.want({b});
    pass();
    if (auto const other = sam.next(server.now, true)) sam.accept(answer(*other), server.now);
    check(sam.regions().at(a).chunks.empty(), "meanwhile the region is let go of");
    sam.accept(held, server.now);
    check(sam.regions().at(a).chunks.empty() && sam.regions().at(a).have == 0, "then its news alone are not taken for all of it");
    sam.want({a});
    server.run({{"Sam", &sam}}, 3s);
    check(sam.regions().at(a).chunks.size() == 10, "and it comes whole again");

    MapExchange refused;
    refused.put(a, own(1, 5), 1);
    if (auto const request = refused.next(server.now, true))
        refused.accept(server.map.answer({"R", "R"}, *request, false, server.time()), server.now);
    check(refused.waitingPuts() == 1 && !refused.full(server.now.steady), "refused is not full");

    MapExchange twice;
    twice.takeBack(1);
    auto const first = twice.next(server.now, true);
    twice.takeBack(2);
    if (first) twice.accept({first->id, common::MapAsk::TakeBack, common::MapStatus::Done, false, {}, {}, 0, {}, {}}, server.now);
    pass();
    auto const second = twice.next(server.now, true);
    check(first && first->after == 1 && twice.isTakingBack() && second && second->after == 2, "an older wish's end is not the newer one's");
}
void views() {
    map::RegionData own;
    own.set(static_cast<size_t>(map::regionIndex(16, 16)), {map::packColor(1, 2, 3), 80});
    auto const shared = ground(0);
    check(map::fillUnder(own, {1, 1}, shared) && own.at(static_cast<size_t>(map::regionIndex(16, 16))).height == 80
              && own.at(static_cast<size_t>(map::regionIndex(17, 16))) == shared[1] && !(own.colors[static_cast<size_t>(map::regionIndex(0, 0))] >> 24),
          "others' land shows only where one's own record has nothing");
    check(!map::fillUnder(own, {1, 1}, shared), "and says when none of it does");
    map::SharedRegions all;
    std::int16_t const surface = MapRegionAt::noBand;
    for (int x = -3; x <= 3; ++x) for (int z = -3; z <= 3; ++z) all[{0, surface, x, z}] = {};
    all[{0, 2, 0, 0}] = {};
    all[{5, surface, 9, 9}] = {};
    auto const in = map::sharedIn(all, map::surfaceLayer(0), {-256, -10, 300, 200});
    check(in.size() == 6 && in.front() == MapRegionAt{0, surface, 0, 0} && std::ranges::all_of(in, [](auto const& at) { return at.x >= -1 && at.x <= 1 && at.z >= -1 && at.z <= 0; }),
          "a view asks for the regions it touches, from its middle out");
    check(map::sharedIn(all, map::caveLayer(0, 40), {0, 0, 10, 10}).size() == 1 && map::sharedIn(all, map::surfaceLayer(1), {0, 0, 10, 10}).empty()
              && map::sharedIn(all, map::surfaceLayer(0), {5, 5, 5, 5}).empty(),
          "of its own layer");
    auto const reach = map::sharedReach(all);
    check(reach.size() == 3 && reach.at({0, surface}).x0 == -768 && reach.at({0, surface}).z1 == 1024, "a layer reaches as far as anyone shared it");
    auto const both = map::together(map::ExploredIndex::Bounds{0, 0, 256, 2000}, reach.at({0, surface}));
    check(both && both->x0 == -768 && both->z1 == 2000 && !map::together({}, {}), "with one's own");
}
void boxes() {
    namespace layout = map::world_layout;
    auto const ask = layout::askBox(3, 420, 200, {170, 120}, 150.f, {40, 40});
    check(ask.box.x + ask.box.w == 420 && ask.box.y + ask.box.h == 200 && ask.check && ask.buttons.size() == 2
              && ask.buttons[0].y == ask.buttons[1].y && ask.buttons[0].y >= ask.check->y + ask.check->h
              && ask.buttons[0].y + ask.buttons[0].h + layout::askPad == 200,
          "the box stands on the bottom bar with its buttons in a row");
    auto const narrow = layout::askBox(3, 200, 200, {170, 120}, {}, {90, 90, 60});
    check(narrow.box.x >= 3 && narrow.box.x + narrow.box.w <= 200 && narrow.buttons[1].y > narrow.buttons[0].y && narrow.buttons[2].y + narrow.buttons[2].h + layout::askPad == 200,
          "on a narrow screen they stand under each other");
    auto const row = layout::areaRow(100, {60, 50}, 300, 4, 15, 11);
    check(row.height == 15 && row.buttons[1].x + row.buttons[1].w + 2 == row.width && row.buttons[0].x >= 104, "an area's buttons stand after its size");
    auto const two = layout::areaRow(100, {60, 50}, 200, 4, 15, 11);
    check(two.width <= 200 && two.buttons[0].y >= 15 && two.buttons[0].y + 11 <= two.height, "or under it where they do not fit");
}
}
void mapExchangeTests() {
    chunks();
    states();
    plans();
    together();
    limits();
    late();
    views();
    boxes();
}
