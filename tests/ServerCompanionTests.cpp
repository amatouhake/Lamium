#include "common/Messages.h"
#include "features/information/ChestGap.h"
#include "features/information/ContainerWindow.h"
#include "features/information/ContentsQuery.h"
#include "features/information/PerformanceQuery.h"
#include "features/information/ServerSupport.h"
#include "server/Options.h"
#include "server/RequestLimits.h"
#include "server/TickMeter.h"
#include <cmath>
#include <limits>
void check(bool, char const*);
void serverCompanionTests() {
    using namespace lamium;
    using namespace std::chrono_literals;
    {
        common::Hello hello{7, 0x80000001u};
        check(common::decodeHello(common::encode(hello)) == hello, "a hello survives the wire");
        common::ContainerRequest request{0xFFFFFFFFu, {-3, -30000000, -64, 29999999}};
        auto bytes = common::encode(request);
        check(common::decodeContainerRequest(bytes) == request, "a request keeps negative positions");
        check(!common::decodeContainerRequest(bytes + "x"), "a request with bytes left over is refused");
        for (std::size_t n = 0; n < bytes.size(); ++n)
            check(!common::decodeContainerRequest(std::string_view(bytes).substr(0, n)), "a cut request is refused");
    }
    {
        common::ContainerReply reply{5, common::ContainerStatus::Contents, 27,
            {{0, "minecraft:diamond", 0, 64, ""}, {26, "minecraft:potion", -1, 1, "\xE8\x96\xAC"}}, common::OtherHalf::North};
        auto bytes = common::encode(reply);
        check(common::decodeContainerReply(bytes) == reply, "a reply survives the wire");
        for (std::size_t n = 0; n < bytes.size(); ++n)
            check(!common::decodeContainerReply(std::string_view(bytes).substr(0, n)), "a cut reply is refused");
        auto wrong = bytes;
        wrong[4] = 9;
        check(!common::decodeContainerReply(wrong), "an unknown status is refused");
        wrong = bytes;
        wrong[5] = 1;
        check(!common::decodeContainerReply(wrong), "more items than slots are refused");
        wrong[5] = 55;
        check(!common::decodeContainerReply(wrong), "more slots than a large chest are refused");
        wrong = bytes;
        wrong[7] = 5;
        check(!common::decodeContainerReply(wrong), "an unknown side is refused");
        for (auto [first, second] : {std::pair{0, 27}, {3, 3}, {4, 3}}) {
            auto misplaced = reply;
            misplaced.items[0].slot = static_cast<std::uint8_t>(first);
            misplaced.items[1].slot = static_cast<std::uint8_t>(second);
            check(!common::decodeContainerReply(common::encode(misplaced)), "a slot outside, twice or out of order is refused");
        }
        auto carrying = reply;
        carrying.items[0].name = "minecraft:banner{Type:1}";
        check(!common::decodeContainerReply(common::encode(carrying)), "a name that carries item data is refused");
        common::ContainerReply full{1, common::ContainerStatus::Contents, common::maxSlots, {}};
        for (std::size_t i = 0; i < common::maxSlots; ++i)
            full.items.push_back({static_cast<std::uint8_t>(i), std::string(400, 'a'), 0, 1, std::string(127, 'b') + "\xE8\x96\xAC"});
        bytes = common::encode(full);
        auto cut = common::decodeContainerReply(bytes);
        check(bytes.size() <= common::maxMessage && cut && cut->items.size() == common::maxSlots,
              "the largest reply fits one message");
        check(cut->items[0].name.size() == common::maxName && cut->items[0].customName == std::string(127, 'b'),
              "a long name is cut, never inside a character");
    }
    {
        common::BlockAt block{0, 10, 64, 10};
        check(server::withinReach(10.5, 64, 2.5, block, 8), "a container in reach is read");
        check(!server::withinReach(10.5, 64, 1.5, block, 8), "one past the reach is not");
        check(server::withinReach(10.5, 54, 10.5, block, 8), "the reach counts from the head for one above");
        check(!server::withinReach(std::numeric_limits<double>::quiet_NaN(), 64, 10, block, 8), "no position, no read");
    }
    {
        server::RequestRate rate;
        std::chrono::steady_clock::time_point now{1h};
        int allowed = 0;
        for (int i = 0; i < 100; ++i) allowed += rate.allow(1, now, 5);
        check(allowed == 8, "a burst is bounded");
        check(rate.allow(2, now, 5), "one player's burst does not hold another's");
        check(rate.allow(1, now + 250ms, 5) && !rate.allow(1, now + 250ms, 5), "the budget returns with time");
    }
    {
        server::Options options;
        check(server::normalized(options) == options && server::features(options, false) == (common::containerContentsFeature | common::serverPerformanceFeature | common::playerPingsFeature
                      | common::sharedWaypointsFeature | common::changeWaypointsFeature | common::operatorsOnly(common::forgetWaypointsFeature)
                      | common::sharedShapesFeature | common::changeShapesFeature | common::operatorsOnly(common::forgetShapesFeature)
                      | common::sharedSchematicsFeature | common::changeSchematicsFeature | common::operatorsOnly(common::forgetSchematicsFeature)
                      | common::sharedMapFeature | common::changeMapFeature)
                  && (server::features(options, true) & common::forgetWaypointsFeature),
              "the defaults serve everything to everyone, deleting for good only to operators");
        options.containers.reach = 1e9;
        options.requestsPerSecond = -1;
        options.containers.see = options.performance.see = options.ping.see = options.waypoints.see = options.shapes.see
            = options.schematics.see = options.map.see = server::Access::off;
        auto fixed = server::normalized(options);
        check(fixed.containers.reach == 64 && fixed.requestsPerSecond == 4, "a config out of range is moved into it");
        check(server::features(fixed, false) == 0 && server::features(fixed, true) == 0,
              "a feature switched off is offered to nobody, operators included");
        fixed.containers.see = server::Access::operators;
        check(server::features(fixed, true) == common::containerContentsFeature
                  && server::features(fixed, false) == common::operatorsOnly(common::containerContentsFeature),
              "one for operators is offered to them, and the others are told why not");
        options.containers.reach = std::numeric_limits<double>::quiet_NaN();
        check(server::normalized(options).containers.reach == common::containerReach, "no number is the default");
        fixed.performance.see = server::Access::operators;
        fixed.containers.see = server::Access::everyone;
        check(server::features(fixed, false) == (common::containerContentsFeature | common::operatorsOnly(common::serverPerformanceFeature)),
              "each feature has its own answer");
        fixed.containers.see = fixed.performance.see = server::Access::off;
        fixed.waypoints.see = server::Access::everyone;
        fixed.waypoints.change = server::Access::operators;
        check(server::features(fixed, false) == (common::sharedWaypointsFeature | common::operatorsOnly(common::changeWaypointsFeature | common::forgetWaypointsFeature)),
              "waypoints may be seen by everyone and changed by operators");
        fixed.shapes.see = server::Access::operators;
        check(server::features(fixed, true) & common::changeShapesFeature && server::sees(fixed.waypoints, false) && !server::sees(fixed.shapes, false),
              "shapes have their own answer");
        fixed.shapes.see = server::Access::off;
        fixed.waypoints.forget = server::Access::everyone;
        check(!server::forgets(fixed.waypoints, false) && server::forgets(fixed.waypoints, true), "who may not change them deletes none for good");
        fixed.map = {server::Access::everyone, server::Access::operators};
        check((server::features(fixed, false) & (common::sharedMapFeature | common::changeMapFeature)) == common::sharedMapFeature
                  && server::changes(fixed.map, true) && !server::changes(fixed.map, false),
              "a map may be seen by everyone and shared by operators");
        check(server::features(server::closed(), true) == 0, "nothing is offered while the config cannot be read");
        check(!server::allows(server::closed().containers.see, true), "a config that cannot be read answers nobody");
        check(server::reachRange.holds(64) && !server::reachRange.holds(64.5) && !server::reachRange.holds(options.containers.reach),
              "a range refuses what is outside it and what is no number");
        auto const list = server::listed(server::closed());
        check(list.starts_with("containers see: off ") && list.find("containers reach: 8 blocks") != std::string::npos,
              "the command lists each setting with its value");
        std::string shared;
        for (auto const& setting : server::sharedSettings) shared += server::sharedLine(setting, server::closed()) + "\n";
        check(shared.starts_with("waypoints see: off ") && shared.find("\nshapes forget: off ") != std::string::npos, "each shared kind has its three settings");
        check(list == server::seeLine(server::closed()) + "\n" + server::reachLine(server::closed()) + "\n"
                          + server::performanceLine(server::closed()) + "\n" + server::pingLine(server::closed()) + "\n" + shared + server::requestsLine(server::closed())
                  && server::requestsLine(options).starts_with("requests: "),
              "a setting asked for alone reads as in the list");
    }
    {
        information::ContentsQuery query;
        std::chrono::steady_clock::time_point now{1h};
        common::BlockAt a{0, 1, 2, 3}, b{0, 1, 2, 4};
        auto first = query.ask(a, now);
        check(first && first->block == a && !query.ask(a, now + 300ms), "one request at a time");
        check(!query.shown(a, now), "nothing shows before an answer");
        auto second = query.ask(b, now + 300ms);
        check(second && !query.accept({first->id}, now + 310ms), "the answer for the block looked away from is dropped");
        check(query.accept({second->id}, now + 320ms) && query.shown(b, now + 320ms) && !query.shown(a, now + 320ms),
              "the answer shows for its own block");
        check(!query.accept({second->id}, now + 330ms), "an answer counts once");
        check(!query.ask(b, now + 1000ms) && query.ask(b, now + 1400ms), "the contents are asked for again each second");
        check(query.shown(b, now + 3000ms) && !query.shown(b, now + 3400ms), "an old answer does not stay");
        check(!query.ask(b, now + 2000ms) && query.ask(b, now + 3000ms), "a lost answer is asked for again");
        auto last = query.ask(a, now + 4000ms);
        query.reset();
        check(last && !query.accept({last->id}, now + 4010ms), "an answer after leaving the world is dropped");
        auto next = query.ask(a, now + 4020ms);
        check(next && next->id != last->id, "a new world does not reuse an id");
    }
    {
        // A large chest's halves are two blocks with the same contents: crossing between them keeps the window.
        common::BlockAt const a{0, 1, 2, 3};
        for (auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            auto const half = common::otherHalf(dx, 0, dz);
            check(half != common::OtherHalf::None && common::halfAt(a, half) == common::BlockAt{0, 1 + dx, 2, 3 + dz},
                  "the other half is found from its side");
        }
        check(common::otherHalf(0, 1, 0) == common::OtherHalf::None && common::otherHalf(1, 0, 1) == common::OtherHalf::None
                  && common::otherHalf(2, 0, 0) == common::OtherHalf::None, "only a neighbour is a half");
        std::chrono::steady_clock::time_point const now{1h};
        common::ContainerReply reply{0, common::ContainerStatus::Contents, 54, {}, common::OtherHalf::South};
        auto const b = common::halfAt(a, reply.half);
        information::ContentsQuery query;
        reply.id = query.ask(a, now)->id;
        check(query.accept(reply, now + 50ms) && !query.ask(b, now + 100ms) && query.shown(b, now + 100ms),
              "the other half shows at once, with nothing to ask");
        check(query.oneChest(a, b, now + 100ms) && query.oneChest(b, a, now + 100ms) && !query.oneChest(a, a, now + 100ms)
                  && !query.oneChest(a, {0, 1, 2, 2}, now + 100ms) && !query.oneChest(a, b, now + 4000ms),
              "one chest are only the two the answer names");
        check(!query.ask(a, now + 150ms) && query.shown(a, now + 150ms), "and so does coming back");
        auto again = query.ask(a, now + 1100ms);
        check(again && !query.ask(b, now + 1120ms) && query.shown(b, now + 1120ms), "crossing while asking keeps the window");
        reply.id = again->id;
        check(query.accept(reply, now + 1150ms) && query.shown(b, now + 1160ms), "and takes that answer");
        auto other = query.ask(b, now + 2200ms);
        check(other && other->block == b, "the next question is about the half aimed at");
        reply.id = other->id;
        reply.half = common::OtherHalf::North;
        check(query.accept(reply, now + 2250ms) && query.shown(a, now + 2300ms), "whichever half answered, both show");
        common::BlockAt const third{0, 1, 2, 5};
        query.ask(third, now + 2600ms);
        check(!query.shown(third, now + 2600ms) && !query.shown(a, now + 2600ms), "another container starts anew");
    }
    {
        // Chests at x 0 and 1: a ray may pass between them at x = 1.
        auto const chests = [](schematic::Point const& p) { return p.y == 64 && p.z == 0 && (p.x == 0 || p.x == 1); };
        auto const through = [&](double x, double y, double z, double dx, double dy, double dz, double limit, auto const& is) {
            double const length = std::sqrt(dx * dx + dy * dy + dz * dz);
            return information::chestGap(x, y, z, dx / length, dy / length, dz / length, limit, is);
        };
        auto gap = through(1.01, 64.4, -2.5, 0, 0, 1, 20, chests);
        check(gap && gap->cell.x == 1 && gap->half == common::OtherHalf::West, "a ray straight between the halves");
        gap = through(.99, 65.6, -1.5, 0, -1, 1, 20, chests);
        check(gap && gap->cell.x == 0 && gap->half == common::OtherHalf::East, "and one from above, from the other side");
        check(!through(1.01, 64.4, -2.5, 0, 0, 1, 2, chests), "a block before them hides them");
        check(!through(.02, 64.4, -2.5, 0, 0, 1, 20, chests) && !through(1.01, 64.95, -2.5, 0, 0, 1, 20, chests)
                  && !through(1.01, 64.4, -2.5, 0, 0, -1, 20, chests), "past the outer side, over them or away is no gap");
        check(!through(1.01, 64.4, -2.5, 0, 0, 1, 20, [](schematic::Point const& p) { return p == schematic::Point{1, 64, 0}; }),
              "one chest has no gap");
        check(through(.5, 64.4, -2.5, 0, 0, 1, 20, [](schematic::Point const& p) { return p.x == 0 && p.y == 64 && (p.z == 0 || p.z == 1); }).has_value(),
              "chests one behind the other along the ray count too");
    }
    {
        using information::Support;
        using information::supportOf;
        auto const says = [](Support support) { return !information::unusableReason(support).empty(); };
        check(supportOf({}) == Support::Outside && !says(Support::Outside), "outside a world nothing is said to be missing");
        check(supportOf({true, true}) == Support::Asking && !says(Support::Asking), "nor while the server side is asked");
        check(supportOf({true}) == Support::NoServer && supportOf({true, true, false, true}) == Support::NoServer
                  && says(Support::NoServer), "a server without it, or one that never answers");
        check(supportOf({true, true, true, false, false, false, true}) == Support::Off && says(Support::Off), "one that switched it off");
        check(supportOf({true, true, true, false, false, true, true}) == Support::OperatorsOnly && says(Support::OperatorsOnly),
              "one that keeps it for operators");
        check(supportOf({true, true, true, false, true, false, false}) == Support::OtherVersion && says(Support::OtherVersion),
              "one that writes the messages differently");
        check(supportOf({true, true, true, false, false, false, false}) == Support::OtherVersion,
              "an older one that does not know the feature is another version, not one that switched it off");
        check(supportOf({true, true, true, true, true, false, true}) == Support::Works && !says(Support::Works), "and one that answers");
    }
    {
        common::PerformanceRequest const request{0xFFFFFFFFu};
        common::PerformanceReply const reply{7, common::hundredths(19.98), common::hundredths(12.345), common::hundredths(31)};
        check(reply.ticksPerSecond == 1998 && reply.average == 1235 && reply.longest == 3100, "times cross in hundredths");
        check(common::hundredths(-1) == 0 && common::hundredths(std::numeric_limits<double>::quiet_NaN()) == 0
                  && common::hundredths(1e30) == 4000000000u, "a value that cannot be is bounded");
        check(common::decodePerformanceRequest(common::encode(request)) == request
                  && common::decodePerformanceReply(common::encode(reply)) == reply, "both survive the wire");
        auto const bytes = common::encode(reply);
        for (std::size_t n = 0; n < bytes.size(); ++n)
            check(!common::decodePerformanceReply(std::string_view(bytes).substr(0, n)), "a cut one is refused");
        check(!common::decodePerformanceReply(bytes + "x") && !common::decodePerformanceRequest(""), "and one of another length");
    }
    {
        common::PingsReply const reply{9, {{-4294967295, 24}, {7, 0}, {8, 65535}}};
        auto const bytes = common::encode(reply);
        check(common::decodePingsReply(bytes) == reply && common::decodePingsRequest(common::encode(common::PingsRequest{3})) == common::PingsRequest{3},
              "pings survive the wire, a negative id too");
        for (std::size_t n = 0; n < bytes.size(); ++n)
            check(!common::decodePingsReply(std::string_view(bytes).substr(0, n)), "cut pings are refused");
        check(!common::decodePingsReply(bytes + "x"), "and longer ones");
        common::PingsReply const many{1, std::vector<common::PlayerPing>(common::maxPings + 5)};
        auto const whole = common::encode(many);
        check(whole.size() <= common::maxMessage && common::decodePingsReply(whole)->pings.size() == common::maxPings, "a crowd is cut to one message");
        server::Options options;
        options.ping.see = server::Access::operators;
        check(!(server::features(options, false) & common::playerPingsFeature)
                  && (server::features(options, false) & common::operatorsOnly(common::playerPingsFeature))
                  && (server::features(options, true) & common::playerPingsFeature), "pings have a permission of their own");
    }
    {
        auto const near = [](std::optional<double> value, double expected) { return value && std::abs(*value - expected) < .05; };
        std::chrono::steady_clock::time_point now{1h};
        server::TickMeter meter;
        auto const run = [&](int ticks, std::chrono::milliseconds each, bool pausable) {
            for (int i = 0; i < ticks; ++i) meter.tick(now += each, pausable);
        };
        run(20, 50ms, true);
        check(!meter.perSecond(), "less than a second of ticks says nothing");
        run(100, 50ms, true);
        check(near(meter.perSecond(), 20), "full speed is 20");
        now += 24s;
        run(1, 50ms, true);
        check(near(meter.perSecond(), 20), "a pause is no lag");
        run(60, 93ms, true);
        check(near(meter.perSecond(), 1000. / 93), "a slow world is");
        run(150, 40ms, true);
        check(near(meter.perSecond(), 25), "catching up is not capped");
        meter.clear();
        check(!meter.perSecond(), "a new world starts anew");
        run(120, 50ms, false);
        now += 5s;
        run(1, 50ms, false);
        check(meter.perSecond() && *meter.perSecond() < 1, "a server that cannot be paused was stuck");
        run(100, 50ms, false);
        check(near(meter.perSecond(), 20), "and that passes out of the window");
    }
    {
        using Query = information::PerformanceQuery;
        using State = Query::State;
        std::chrono::steady_clock::time_point const now{1h};
        Query query;
        auto first = query.ask(now);
        check(first && !query.ask(now + 100ms) && query.state(now + 100ms) == State::Waiting, "one question, and nothing to show yet");
        check(!query.accept({first->id + 1}, now + 110ms) && query.accept({first->id, 2000}, now + 120ms)
                  && query.state(now + 120ms) == State::Values && query.values()->ticksPerSecond == 2000, "its answer shows");
        check(!query.ask(now + 900ms), "asked once a second");
        auto second = query.ask(now + 1000ms);
        check(second && !query.ask(now + 2400ms) && query.ask(now + 2500ms), "a lost answer is asked for again");
        check(query.state(now + 3000ms) == State::Values && query.state(now + 3120ms) == State::NoAnswer,
              "the last value does not stay after three seconds");
        auto later = query.ask(now + 3200ms);
        check(!later && query.state(now + 3200ms) == State::NoAnswer, "still no answer while it is asked");
        later = query.ask(now + 4000ms);
        check(later && query.accept({later->id, 1000}, now + 4050ms) && query.state(now + 4050ms) == State::Values, "until one comes");
        check(query.ask(now + 60s) && query.state(now + 60s) == State::Waiting, "back on the screen, no old value and no complaint");
        query.reset();
        check(!query.accept({later->id + 1}, now + 60s), "an answer from the world left is dropped");
    }
    {
        namespace window = information::containerWindow;
        check(window::rows(27) == 3 && window::rows(54) == 6 && window::rows(10) == 2, "nine slots a row");
        check(window::height(0) == window::height(9), "one line of text takes a row's room");
        auto const last = window::slotAt(53);
        check(last.x + window::slotSize + window::side == window::width
                  && last.y + window::slotSize + window::bottom == window::height(54),
              "the last slot ends at the window's margins");
    }
}
