#include "common/SharedWaypoints.h"
#include "features/map/Waypoints.h"
#include "features/sharing/SharedList.h"
#include "server/SharedBook.h"
#include <algorithm>
#include <chrono>
#include <string>
void check(bool, char const*);
namespace {
using namespace lamium;
using namespace std::chrono_literals;
using Act = common::SharedAct;
using Outcome = common::SharedOutcome;
using State = common::SharedState;
using Request = common::SharedRequest<common::SharedWaypoint>;
using Reply = common::SharedReply<common::SharedWaypoint>;
using Op = common::SharedOp<common::SharedWaypoint>;
using List = sharing::SharedList<common::SharedWaypoint>;
constexpr std::uint64_t id(std::uint64_t n) { return common::sharedIdBit | n; }
common::SharedWaypoint at(std::string name, int x = 0) { return {std::move(name), 3, x, 64, -7, 1, false}; }

void wire() {
    Request const request{9, id(4), {{Act::Add, id(1), at("\xE6\x8B\xA0\xE7\x82\xB9", -30000000)}, {Act::Delete, id(2), {}}, {Act::Forget, id(3), {}}}};
    auto const bytes = common::encode(request);
    check(common::decodeSharedRequest<common::SharedWaypoint>(bytes) == request, "a waypoint request survives the wire");
    check(!common::decodeSharedRequest<common::SharedWaypoint>(bytes + "x"), "one with bytes left over is refused");
    bool refused = true;
    for (std::size_t n = 0; n < bytes.size(); ++n) refused = refused && !common::decodeSharedRequest<common::SharedWaypoint>(std::string_view(bytes).substr(0, n));
    check(refused, "a cut one is refused");
    auto with = [](Op op) { return common::decodeSharedRequest<common::SharedWaypoint>(common::encode(Request{1, 0, {std::move(op)}})); };
    check(!with({Act::Add, 5, at("a")}) && !with({Act::Delete, 5, {}}), "a session's own id is no shared one");
    check(!with({Act::Add, id(1), at("")}) && !with({Act::Add, id(1), at("a\nb")}) && !with({Act::Add, id(1), at("\xE6\x8B")}),
          "a name that is empty, has a line break or is cut inside a character is refused");
    check(!with({Act::Add, id(1), at("far", 30000001)}), "so is a place outside the world");
    check(!common::decodeSharedRequest<common::SharedWaypoint>(common::encode(Request{0, 0, {}})), "0 is what the server says unasked, not a request");

    Reply const reply{9, true, {Outcome::Done, Outcome::Gone, Outcome::Full},
        {{id(1), State::Here, at("a"), "Alex", 0}, {id(2), State::Deleted, at("b"), "Sam", 86400}, {id(3), State::Gone}}};
    check(common::decodeSharedReply<common::SharedWaypoint>(common::encode(reply)) == reply, "a reply survives the wire");
    Reply full;
    common::SharedWaypoint longest = at(std::string(common::maxWaypointName, 'n'));
    for (std::size_t i = 0; i < common::entriesPerMessage<common::SharedWaypoint>; ++i)
        full.entries.push_back({id(i), State::Here, longest, std::string(common::maxPlayerName, 'p'), 0});
    full.outcomes.assign(common::maxSharedOps, Outcome::Done);
    auto const fullBytes = common::encode(full);
    check(fullBytes.size() <= common::maxMessage && common::decodeSharedReply<common::SharedWaypoint>(fullBytes) == full, "the longest entries fit one message");
    check(common::plainPart("ab\ncd", 3) == "abc" && common::plainPart("\xE6\x8B\xA0\xE7\x82\xB9", 5) == "\xE6\x8B\xA0"
              && common::plainPart("a\xE6\x8B", 9) == "a", "a name keeps whole characters and no line break");
}

void book() {
    server::WaypointBook book;
    constexpr std::int64_t day = common::secondsADay;
    std::int64_t const now = 1000 * day;
    check(book.apply({Act::Add, id(1), at("Base")}, "Alex", now).changed, "one is added");
    auto const again = book.apply({Act::Add, id(1), at("Base")}, "Alex", now);
    check(again.outcome == Outcome::Done && !again.changed && book.here() == 1, "the same request again adds nothing");
    check(book.apply({Act::Edit, id(1), at("Home")}, "Sam", now).changed && book.entry(id(1), now).by == "Sam"
              && book.entry(id(1), now).thing.name == "Home", "an edit names who made it");
    check(book.apply({Act::Edit, id(9), at("x")}, "Sam", now).outcome == Outcome::Gone, "one that is not there cannot be edited");
    check(book.apply({Act::Delete, id(1), {}}, "Kim", now).changed && book.here() == 0
              && book.entry(id(1), now + 60).state == State::Deleted && book.entry(id(1), now + 60).deletedAgo == 60
              && book.entry(id(1), now).by == "Kim", "a deleted one is kept with who and when");
    check(book.apply({Act::Edit, id(1), at("x")}, "Sam", now).outcome == Outcome::Gone, "and is not edited");
    check(book.apply({Act::Restore, id(1), {}}, "Sam", now).changed && book.entry(id(1), now).state == State::Here, "it is put back");
    check(book.apply({Act::Forget, id(1), {}}, "Sam", now).outcome != Outcome::Done || book.entry(id(1), now).state == State::Here,
          "one that is there is not forgotten without being deleted");
    book.apply({Act::Delete, id(1), {}}, "Kim", now);
    check(server::WaypointBook::decode(book.encode()) == book, "the file keeps everything");
    check(book.prune(now + 29 * day).empty() && book.prune(now + 31 * day) == std::vector<std::uint64_t>{id(1)} && book.entry(id(1), now).state == State::Gone,
          "after 30 days a deleted one is gone");
    book.apply({Act::Add, id(2), at("b")}, "Kim", now);
    book.apply({Act::Delete, id(2), {}}, "Kim", now);
    check(book.apply({Act::Forget, id(2), {}}, "Kim", now).changed && book.entry(id(2), now).state == State::Gone, "deleted for good");
    auto brief = at("Meet here");
    brief.temporary = true;
    book.apply({Act::Add, id(3), brief}, "Kim", now);
    book.apply({Act::Edit, id(3), [&] { auto w = brief; w.x = 5; return w; }()}, "Sam", now + day / 2);
    check(server::WaypointBook::decode(book.encode()) == book, "the file keeps a temporary one's time");
    check(book.prune(now + day - 1).empty() && book.prune(now + day) == std::vector<std::uint64_t>{id(3)}
              && book.entry(id(3), now + day).state == State::Gone, "a temporary one goes a day after it was shared, also when it was moved");
    book.apply({Act::Add, id(4), at("Stays")}, "Kim", now);
    book.apply({Act::Edit, id(4), brief}, "Kim", now + 3 * day);
    check(book.prune(now + 3 * day + 5).empty(), "one made temporary later has its day from then");
    book.apply({Act::Delete, id(4), {}}, "Kim", now + 3 * day);
    check(book.prune(now + 5 * day).empty(), "a deleted one is kept its 30 days");
    book.apply({Act::Restore, id(4), {}}, "Kim", now + 5 * day);
    check(book.prune(now + 5 * day + 5).empty() && book.prune(now + 6 * day).size() == 1, "put back it has a day again");
    bool threw = false;
    try { server::WaypointBook::decode("{\"version\": 1, "); } catch (std::exception const&) { threw = true; }
    check(threw, "a broken file is not read as an empty list");

    server::WaypointBook full;
    for (std::size_t i = 0; i < common::SharedWaypoint::most; ++i) full.apply({Act::Add, id(i), at("w")}, "Kim", now);
    check(full.apply({Act::Add, id(5000), at("w")}, "Kim", now).outcome == Outcome::Full, "a full list takes no more");
    std::uint64_t after = 0;
    std::size_t listed = 0, pages = 0;
    for (bool more = true; more && pages < 100; ++pages) {
        auto const part = full.page(after, now, more);
        listed += part.size();
        if (!part.empty()) after = part.back().id;
    }
    check(listed == common::SharedWaypoint::most && pages > 1, "the list is told in parts, each entry once");
}

// The client's list against a book that answers.
struct Pair {
    List list;
    server::WaypointBook book;
    std::chrono::steady_clock::time_point now{1h};
    std::int64_t clock = 1000000;
    Reply answer(Request const& request) {
        Reply reply;
        reply.request = request.id;
        if (request.ops.empty()) reply.entries = book.page(request.after, clock, reply.more);
        for (auto const& op : request.ops) {
            reply.outcomes.push_back(book.apply(op, "Kim", clock).outcome);
            reply.entries.push_back(book.entry(op.id, clock));
        }
        return reply;
    }
    void settle() {
        for (int i = 0; i < 200; ++i, now += 100ms)
            if (auto request = list.next(now)) list.accept(answer(*request), now);
    }
    List::Item const* find(std::vector<List::Item> const& items, std::uint64_t which) {
        auto const found = std::ranges::find(items, which, &List::Item::id);
        return found == items.end() ? nullptr : &*found;
    }
};
void list() {
    using End = sharing::SharedEnd;
    {
        Pair p;
        for (std::uint64_t i = 1; i <= 400; ++i) p.book.apply({Act::Add, id(i), at("w")}, "Alex", p.clock);
        p.settle();
        check(p.list.complete() && p.list.items(p.now).size() == 400, "the whole list arrives in parts");

        p.list.queue({Act::Edit, id(1), at("one")});
        p.list.queue({Act::Edit, id(1), at("two")});
        auto items = p.list.items(p.now);
        check(p.find(items, id(1))->thing.name == "two", "an edit shows before the answer");
        auto request = p.list.next(p.now);
        check(request && request->ops.size() == 1 && request->ops[0].thing.name == "two", "only the latest text is sent");
        check(p.list.busyWith(id(1)) && !p.list.busyWith(id(2)), "what is on its way is known");
        auto repeated = p.list.next(p.now + 1300ms);
        check(repeated == request, "an unanswered request goes again as it was");
        auto refusal = p.answer({request->id, 0, {}});
        refusal.outcomes = {Outcome::NotAllowed};
        refusal.entries = {p.book.entry(id(1), p.clock)};
        p.list.accept(refusal, p.now);
        items = p.list.items(p.now);
        auto ended = p.list.takeEnded();
        check(p.find(items, id(1))->thing.name == "w" && ended.size() == 1 && ended[0].end == End::NotAllowed && p.list.takeEnded().empty(),
              "a refused edit goes back and is told once");
        p.list.accept(refusal, p.now);
        check(p.list.takeEnded().empty(), "an answer counts once");
    }
    {
        Pair p;
        p.book.apply({Act::Add, id(1), at("w")}, "Alex", p.clock);
        p.settle();
        p.list.queue({Act::Add, id(7), at("mine")});
        check(!p.find(p.list.items(p.now), id(7)), "a new one waits for the server: it still stands among one's own");
        p.settle();
        check(p.find(p.list.items(p.now), id(7)) && p.list.takeEnded().front().end == End::Done, "and is there once the server has it");
        p.list.queue({Act::Delete, id(1), {}});
        check(p.find(p.list.items(p.now), id(1))->deleted, "a deletion shows at once");
        p.list.queue({Act::Restore, id(1), {}});
        p.settle();
        check(!p.find(p.list.items(p.now), id(1))->deleted, "changes end in the order they were made");
        // What another player does arrives unasked.
        p.list.accept({0, false, {}, {{id(1), State::Deleted, at("w"), "Sam", 2 * common::secondsADay + 5}}}, p.now);
        auto const items = p.list.items(p.now);
        check(p.find(items, id(1))->by == "Sam" && sharing::daysSince(p.find(items, id(1))->deletedAt, p.now) == 2, "with who and how long ago");
        p.list.accept({0, false, {}, {{id(1), State::Gone}}}, p.now);
        check(!p.find(p.list.items(p.now), id(1)), "one deleted for good is gone");
    }
    {
        Pair p;
        p.settle();
        p.list.queue({Act::Add, id(3), at("lost")});
        int sent = 0;
        for (int i = 0; i < 100; ++i, p.now += 100ms) sent += p.list.next(p.now).has_value();
        auto const ended = p.list.takeEnded();
        check(sent == List::tries && ended.size() == 1 && ended[0].end == End::NoAnswer, "a silent server is given up on, and it is told");
        p.list.queue({Act::Edit, id(3), at("x")});
        p.list.reset();
        check(!p.list.complete() && p.list.items(p.now).empty() && !p.list.busyWith(id(3)), "leaving the world forgets everything");
    }
    {
        // Seeing is turned off while two are on their way: the server took one, the other was never sent.
        Pair p;
        p.settle();
        p.list.queue({Act::Add, id(5), at("taken")});
        p.now += 1s;
        auto const request = p.list.next(p.now);
        if (request) p.answer(*request);
        p.list.queue({Act::Add, id(6), at("waiting")});
        p.list.restart();
        check(!p.list.busyWith(id(5)) && p.list.takeEnded().empty(), "nobody knows yet what became of them");
        p.list.restart();
        p.settle();
        auto const ended = p.list.takeEnded();
        auto const endOf = [&](std::uint64_t which) {
            auto const found = std::ranges::find_if(ended, [&](auto const& one) { return one.op.id == which; });
            return found == ended.end() ? std::nullopt : std::optional(found->end);
        };
        check(ended.size() == 2 && endOf(id(5)) == End::Done && endOf(id(6)) == End::NoAnswer, "the list says it once it is shown again");
        p.list.restart();
        p.settle();
        check(p.list.takeEnded().empty(), "and only once");
    }
    {
        // The same with a schematic: its file goes first, and only then the list is asked.
        Pair p;
        p.settle();
        sharing::Moves moves;
        moves.begin(1, id(5));
        moves.begin(2, id(6));
        moves.ask(1);
        p.list.queue({Act::Add, id(5), at("taken")});
        p.now += 1s;
        auto const request = p.list.next(p.now);
        if (request) p.answer(*request);
        p.list.restart();
        moves.dropUnasked();
        check(moves.underWay(1) && !moves.underWay(2), "one whose file was still on its way can be shared anew, the other waits for the list");
        p.list.restart();
        p.settle();
        for (auto const& [op, end] : p.list.takeEnded()) moves.end(op.id, end == End::Done);
        check(!moves.underWay(1) && moves.to(1) == id(5), "so one the server took leaves the player's own");
        moves.begin(1, id(7));
        moves.dropUnasked();
        check(!moves.underWay(1), "having been asked for once does not count for the next time");
    }
}

void together() {
    using namespace map;
    WaypointSet set;
    set.waypoints = {{"mine", 0, 5, 64, 0, 0}, waypointFrom(at("near", 1), id(1), "Sam"), waypointFrom(at("far", 50), id(2), "Alex")};
    set.waypoints[0].id = 1;
    set.split = true;
    check(isShared(set.waypoints[1]) && !isShared(set.waypoints[0]) && set.waypoints[1].by == "Sam", "the id tells a shared one");
    set.sharedShown = false;
    check(!sideShown(set, set.waypoints[1]) && sideShown(set, set.waypoints[0]), "a side's switch hides that side alone");
    set.split = false;
    set.mineShown = false;
    check(sideShown(set, set.waypoints[0]), "without the headings nothing stays hidden");
    set.split = set.mineShown = set.sharedShown = true;

    auto after = set;
    after.waypoints[0].name = "renamed";
    auto own = splitChange(set, after);
    check(own.ops.empty() && own.own.waypoints.size() == 1 && own.own.waypoints[0].name == "renamed" && !own.own.split,
          "a change to one's own is one's own to save");
    after = set;
    after.waypoints[1].x = 9;
    after.waypoints[2].visible = false;
    auto shared = splitChange(set, after);
    check(shared.ops.size() == 1 && shared.ops[0].act == Act::Edit && shared.ops[0].id == id(1) && shared.ops[0].thing.x == 9
              && shared.own.hiddenShared == std::vector<std::uint64_t>{id(2)}, "a shared one's change goes to the server, its Show stays here");
    after = set;
    after.waypoints.erase(after.waypoints.begin() + 1);
    auto deleted = splitChange(set, after);
    check(deleted.ops.size() == 1 && deleted.ops[0].act == Act::Delete && deleted.own.waypoints.size() == 1, "taken out of the list it is deleted");
    Waypoint odd{"a\n", 40, 40000000, 0, 0, 0};
    check(common::sound(sharedForm(odd)) && sharedForm({"\n"}).name == "?", "any waypoint can be sent");

    after = set;
    after.waypoints[1].temporary = true;
    check(splitChange(set, after).ops.size() == 1 && splitChange(set, after).ops[0].thing.temporary
              && waypointFrom(sharedForm(after.waypoints[1]), id(1), "Sam").temporary, "a shared one may be temporary");
    {
        // Arriving hides a shared one for this player and removes one's own.
        WaypointSet live = after;
        live.waypoints[0].temporary = true;
        ArrivalWatch watch;
        std::vector<Op> asked;
        auto step = [&](double x) {
            return arrivalStep(watch, live, x < 500 ? 1 : 0, x < 500 ? x : x - 1000, 64, -7, 6, [&](WaypointSet const& candidate) {
                auto split = splitChange(live, candidate);
                asked.insert(asked.end(), split.ops.begin(), split.ops.end());
                live = candidate;
                return true;
            });
        };
        step(100);
        check(step(1) == std::vector<Reached>{{"near", true}} && live.waypoints.size() == 3 && !live.waypoints[1].visible && asked.empty(),
              "a shared temporary one is hidden on arrival, and the server is asked nothing");
        step(100);
        check(step(1).empty(), "a hidden one is not reached again");
        live.waypoints[1].visible = true;
        step(100);
        check(step(1).size() == 1, "shown again it is");
        live.waypoints[0].z = -7;
        step(1200);
        check(step(1005) == std::vector<Reached>{{"mine", false}} && live.waypoints.size() == 2, "one's own is removed");
    }

    using Kind = WaypointLine::Kind;
    using Side = WaypointSide;
    std::vector<size_t> const order{1, 0, 2};
    auto lines = waypointLines(set, order, 2, {false, false, true});
    check((lines == std::vector<WaypointLine>{{Kind::Heading, Side::Shared, 0, 2}, {Kind::Thing, Side::Shared, 1}, {Kind::Thing, Side::Shared, 2},
              {Kind::Heading, Side::Mine, 0, 1}, {Kind::Thing, Side::Mine, 0}, {Kind::Heading, Side::Deleted, 0, 2}}),
          "each side nearest first under its heading; what was deleted is folded with its count");
    check(waypointLines(set, order, 0, {true, true, false}).size() == 3 && waypointLines({.split = true}, {}, 0, {}).size() == 3,
          "the headings stand with nothing under them");
    set.split = false;
    check(waypointLines(set, {0}, 0, {true, true, true}).size() == 1, "where nothing is shared the list is as it was");

    constexpr int n = 40;
    std::vector<std::uint32_t> plain(n * n, 0xFF000000u), marked = plain;
    drawSharedHalo(marked, n, 20, 20, 12, waypointColors[5]);
    auto const blue = [&](int x) { return channel(marked[static_cast<size_t>(20 * n + x)], 2); };
    check(blue(26) > blue(28) && blue(28) > blue(30) && blue(30) > 0 && marked[20 * n + 34] == plain[0] && marked[5 * n + 5] == plain[0],
          "the halo is strongest beside the mark, weaker outwards and ends");
    auto crossed = plain;
    drawSharedHalo(crossed, n, 20, 20, 11, waypointColors[5], true);
    check(crossed[27 * n + 28] != plain[0] && crossed[20 * n + 32] == plain[0], "a cross's follows the cross");
    for (auto shape : {HaloShape::diamond(7), smallCross}) {
        // What the rows add up to at each unit is that ring's opacity.
        float total[21][21]{};
        for (auto const& row : haloRows(shape))
            for (int x = row.x; x < row.x + row.width; ++x) {
                auto& at = total[row.y + 10][x + 10];
                at += (1 - at) * row.opacity;
            }
        bool right = true;
        for (int y = -10; y <= 10; ++y)
            for (int x = -10; x <= 10; ++x) {
                int const beyond = shape.beyond(x, y);
                float const wanted = beyond > 3 ? 0.f : sharedFade[static_cast<size_t>(std::max(beyond, 1) - 1)];
                right = right && std::abs(total[y + 10][x + 10] - wanted) < .001f;
            }
        check(right, "three rings around a small mark, each with its own opacity");
    }
}
}
void sharedWaypointTests() {
    wire();
    book();
    list();
    together();
}
