#pragma once
#include "common/Messages.h"
#include <chrono>
#include <optional>
#include <utility>

namespace lamium::information {
// When the container view asks the server side for the aimed container's contents and
// which answer it may show. Pure; ServerContents.cpp sends and receives.
class ContentsQuery {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr std::chrono::milliseconds refresh{1000}, between{250}, patience{1500}, keep{3000};
    // The request to send now, if any. Call while a container is aimed at.
    std::optional<common::ContainerRequest> ask(common::BlockAt const& block, Time now) {
        if (!aimed || *aimed != block) {
            // The other half of the chest already answered for: the same contents, so nothing starts anew.
            bool const same = answer && answersFor(block);
            aimed = block;
            if (!same) {
                pending.reset();
                answer.reset();
            }
        }
        if (sent && now - *sent < between) return std::nullopt;
        if (pending && now - *sent < patience) return std::nullopt;
        if (!pending && answer && now - answered < refresh) return std::nullopt;
        sent = now;
        pending = ++lastId;
        askedFor = block;
        return common::ContainerRequest{lastId, block};
    }
    // Only the answer to the last request counts: an older one is about
    // another block, another world or an earlier moment.
    bool accept(common::ContainerReply reply, Time now) {
        if (!pending || reply.id != *pending) return false;
        pending.reset();
        answer = std::move(reply);
        answered = now;
        answerFor = askedFor;
        return true;
    }
    common::ContainerReply const* shown(common::BlockAt const& block, Time now) const {
        return answer && answersFor(block) && now - answered < keep ? &*answer : nullptr;
    }
    // Whether the answer at hand is about both: the halves of one large chest.
    bool oneChest(common::BlockAt const& a, common::BlockAt const& b, Time now) const {
        return a != b && shown(a, now) && shown(b, now);
    }
    // The ids go on, so an answer from the world left is never taken.
    void reset() {
        aimed.reset();
        pending.reset();
        answer.reset();
        sent.reset();
    }
private:
    bool answersFor(common::BlockAt const& block) const {
        return block == answerFor || (answer->half != common::OtherHalf::None && block == common::halfAt(answerFor, answer->half));
    }
    std::optional<common::BlockAt> aimed;
    std::optional<std::uint32_t> pending;
    std::optional<common::ContainerReply> answer;
    std::optional<Time> sent;
    common::BlockAt askedFor, answerFor;
    Time answered{};
    std::uint32_t lastId = 0;
};
}
