#pragma once
#include "common/Messages.h"
#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lamium::information {
// When the card asks the server side for the aimed container's contents and
// which answer it may show. Pure; ServerContents.cpp sends and receives.
class ContentsQuery {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr std::chrono::milliseconds refresh{1000}, between{250}, patience{1500}, keep{3000};
    // The request to send now, if any. Call while a container is aimed at.
    std::optional<common::ContainerRequest> ask(common::BlockAt const& block, Time now) {
        if (!aimed || *aimed != block) {
            aimed = block;
            pending.reset();
            answer.reset();
        }
        if (sent && now - *sent < between) return std::nullopt;
        if (pending && now - *sent < patience) return std::nullopt;
        if (!pending && answer && now - answered < refresh) return std::nullopt;
        sent = now;
        pending = ++lastId;
        return common::ContainerRequest{lastId, block};
    }
    // Only the answer to the last request counts: an older one is about
    // another block, another world or an earlier moment.
    bool accept(common::ContainerReply reply, Time now) {
        if (!pending || reply.id != *pending) return false;
        pending.reset();
        answer = std::move(reply);
        answered = now;
        return true;
    }
    common::ContainerReply const* shown(common::BlockAt const& block, Time now) const {
        return aimed && *aimed == block && answer && now - answered < keep ? &*answer : nullptr;
    }
    // The ids go on, so an answer from the world left is never taken.
    void reset() {
        aimed.reset();
        pending.reset();
        answer.reset();
        sent.reset();
    }
private:
    std::optional<common::BlockAt> aimed;
    std::optional<std::uint32_t> pending;
    std::optional<common::ContainerReply> answer;
    std::optional<Time> sent;
    Time answered{};
    std::uint32_t lastId = 0;
};
struct ContentsTotal {
    common::ContainerItem item; // Its count is unused; `count` is the sum.
    int count = 0;
};
// Equal items as one line, the most first; ties keep the slot order.
inline std::vector<ContentsTotal> contentsTotals(std::vector<common::ContainerItem> const& items) {
    std::vector<ContentsTotal> totals;
    for (auto const& item : items) {
        auto same = std::find_if(totals.begin(), totals.end(), [&](auto const& total) {
            return total.item.name == item.name && total.item.aux == item.aux && total.item.customName == item.customName;
        });
        if (same == totals.end()) same = totals.insert(totals.end(), {item, 0});
        same->count += item.count;
    }
    std::stable_sort(totals.begin(), totals.end(), [](auto const& a, auto const& b) { return a.count > b.count; });
    return totals;
}
}
