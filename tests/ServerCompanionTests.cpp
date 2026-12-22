#include "common/Messages.h"
#include "features/information/ContentsQuery.h"
#include "server/Options.h"
#include "server/RequestLimits.h"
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
            {{"minecraft:diamond", 0, 64, ""}, {"minecraft:potion", -1, 1, "\xE8\x96\xAC"}}};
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
        common::ContainerReply full{1, common::ContainerStatus::Contents, common::maxSlots, {}};
        for (std::size_t i = 0; i < common::maxSlots; ++i)
            full.items.push_back({std::string(400, 'a'), 0, 1, std::string(127, 'b') + "\xE8\x96\xAC"});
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
        check(server::normalized(options) == options && server::features(options) == common::containerContentsFeature,
              "the defaults stand and serve containers");
        options.containerReach = 1e9;
        options.requestsPerSecond = -1;
        options.containerContents = false;
        auto fixed = server::normalized(options);
        check(fixed.containerReach == 64 && fixed.requestsPerSecond == 1, "a config out of range is moved into it");
        check(server::features(fixed) == 0, "a feature switched off is not offered");
        options.containerReach = std::numeric_limits<double>::quiet_NaN();
        check(server::normalized(options).containerReach == common::containerReach, "no number is the default");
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
        auto totals = information::contentsTotals({{"dirt", 0, 10, ""}, {"stone", 0, 64, ""}, {"dirt", 0, 60, ""},
                                                  {"dirt", 1, 1, ""}, {"stone", 0, 1, "Named"}});
        check(totals.size() == 4 && totals[0].item.name == "dirt" && totals[0].count == 70 && totals[1].count == 64
                  && totals[2].item.aux == 1 && totals[3].item.customName == "Named",
              "equal items add up, the most first");
    }
}
