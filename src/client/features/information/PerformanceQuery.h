#pragma once
#include "common/Messages.h"
#include <algorithm>
#include <chrono>
#include <optional>

namespace lamium::information {
// When the client asks what the server measures and what it may show of the
// answer. Pure; ServerPerformance.cpp sends and receives.
template <class Request, class Reply>
class ServerQuery {
public:
    using Time = std::chrono::steady_clock::time_point;
    static constexpr std::chrono::milliseconds refresh{1000}, patience{1500}, keep{3000}, away{2000};
    enum class State { Waiting, Values, NoAnswer };
    // The request to send now, if any. Call each frame a line shows it.
    std::optional<Request> ask(Time now) {
        // Not on the screen for a while: nobody asked, so nobody failed to answer.
        if (!wanted || now - *wanted > away) {
            forget();
            since = now;
        }
        wanted = now;
        if (sent && now - *sent < (pending ? patience : refresh)) return std::nullopt;
        sent = now;
        pending = ++lastId;
        return Request{lastId};
    }
    bool accept(Reply const& reply, Time now) {
        if (!pending || reply.id != *pending) return false;
        pending.reset();
        answer = reply;
        since = now;
        return true;
    }
    State state(Time now) const {
        if (now - since >= keep) return State::NoAnswer;
        return answer ? State::Values : State::Waiting;
    }
    std::optional<Reply> const& values() const { return answer; }
    // The ids go on, so an answer from the world left is never taken.
    void reset() {
        forget();
        wanted.reset();
    }
private:
    void forget() {
        pending.reset();
        answer.reset();
        sent.reset();
    }
    std::optional<Time> wanted, sent;
    std::optional<std::uint32_t> pending;
    std::optional<Reply> answer;
    Time since{}; // The last answer, or the first question
    std::uint32_t lastId = 0;
};
using PerformanceQuery = ServerQuery<common::PerformanceRequest, common::PerformanceReply>;
using PingsQuery = ServerQuery<common::PingsRequest, common::PingsReply>;
}
