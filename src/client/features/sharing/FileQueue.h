#pragma once
#include "common/Transfer.h"
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace lamium::sharing {
// The files on their way to and from the server side, one after another, what
// the player shares first (docs/SHARED-SCHEMATICS.md). Pure; FileLink.cpp sends.
class FileQueue {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::uint32_t partsAtOnce = 4;
    static constexpr auto spacing = std::chrono::milliseconds(15); // The server takes 80 parts a second.
    enum class End { Done, Refused, Full, Lost };
    struct Ended { common::FileAsk ask; std::string name; End end; std::string bytes; }; // Bytes: of one received

    void reset() {
        waiting.clear();
        current.reset();
        ended.clear();
    }
    void put(std::string name, std::string bytes) {
        if (!has(common::FileAsk::Put, name)) waiting.push_front({common::FileAsk::Put, std::move(name), static_cast<std::uint32_t>(bytes.size()), std::move(bytes)});
    }
    void get(std::string name, std::uint32_t size) {
        if (!has(common::FileAsk::Get, name)) waiting.push_back({common::FileAsk::Get, std::move(name), size, {}});
    }
    bool has(common::FileAsk ask, std::string const& name) const {
        auto const is = [&](Job const& job) { return job.ask == ask && job.name == name; };
        return (current && is(current->job)) || std::ranges::any_of(waiting, is);
    }
    // How much of it has come or gone, 0 to 1; 0 while it waits.
    float progress(std::string const& name) const {
        return current && current->job.name == name ? static_cast<float>(current->parts.progress()) / static_cast<float>(current->job.size) : 0.f;
    }
    // Forgets what is no longer wanted.
    template <class Wanted>
    void keepGets(Wanted wanted) {
        auto const drop = [&](Job const& job) { return job.ask == common::FileAsk::Get && !wanted(job.name); };
        std::erase_if(waiting, drop);
        if (current && drop(current->job)) current.reset();
    }
    std::optional<common::FileRequest> next(Clock::time_point now) {
        if (now - sentAt < spacing) return std::nullopt;
        if (!current) {
            if (waiting.empty()) return std::nullopt;
            auto job = std::move(waiting.front());
            waiting.pop_front();
            auto const size = job.size;
            current.emplace(Running{std::move(job), common::PartWindow(size, partsAtOnce, now), {}});
        }
        auto& [job, parts, assembly] = *current;
        auto const offset = parts.next(now);
        if (!offset) {
            if (parts.failed()) finish(End::Lost);
            return std::nullopt;
        }
        sentAt = now;
        bool const putting = job.ask == common::FileAsk::Put;
        return common::FileRequest{job.ask, job.name, putting ? job.size : 0, *offset,
                                   putting ? job.bytes.substr(*offset, common::filePart) : std::string{}};
    }
    void accept(common::FileReply const& reply, Clock::time_point now) {
        if (!current || reply.ask != current->job.ask || reply.name != current->job.name) return;
        auto& [job, parts, assembly] = *current;
        switch (reply.status) {
        case common::FileStatus::Refused: return finish(End::Refused);
        case common::FileStatus::Full: return finish(End::Full);
        case common::FileStatus::Whole: return finish(End::Done);
        case common::FileStatus::More: return parts.reached(reply.offset, now);
        case common::FileStatus::Part:
            if (reply.total != job.size) return finish(End::Refused);
            assembly.accept(reply.total, reply.offset, reply.bytes);
            parts.reached(assembly.size(), now);
            if (assembly.complete()) finish(End::Done);
            return;
        }
    }
    std::vector<Ended> takeEnded() { return std::exchange(ended, {}); }
private:
    struct Job { common::FileAsk ask; std::string name; std::uint32_t size; std::string bytes; };
    struct Running { Job job; common::PartWindow parts; common::FileAssembly assembly; };
    std::deque<Job> waiting;
    std::optional<Running> current;
    std::vector<Ended> ended;
    Clock::time_point sentAt{};

    void finish(End end) {
        auto done = std::move(*current);
        current.reset();
        ended.push_back({done.job.ask, std::move(done.job.name), end, end == End::Done ? done.assembly.take() : std::string{}});
    }
};
}
