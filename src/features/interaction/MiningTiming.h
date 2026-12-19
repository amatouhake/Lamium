#pragma once
#include <algorithm>
#include <optional>

namespace lamium::interaction::mining {
// L-493 research: how long each block takes to break, from the first start on
// it, with the starts, stops and attack presses that happened meanwhile, so
// holding and clicking at several rhythms can be compared from the log. Only
// the mining_timing_trace build reports it (MiningSession.cpp). Times are
// milliseconds of a steady clock; `press` is the attack button's press
// counter (periodic::attackButton).
struct BlockKey {
    int x = 0, y = 0, z = 0;
    bool operator==(BlockKey const&) const = default;
};
struct Attempt {
    BlockKey pos;
    bool broken = false;              // False: given up (the aim moved on, or a long pause).
    long long elapsedMs = 0;          // First start to the break, or to the last call seen.
    int starts = 0;                   // 1 when held through; each click adds one.
    int stops = 0;                    // Each release (or other stop) in between.
    int continues = 0;                // About one a tick.
    int kept = 0, reset = 0;          // Later starts that kept or lost the progress made before them.
    unsigned presses = 0;             // Attack presses after the first start.
    float progress = 0;               // Last progress seen (0..1).
    std::optional<long long> gapMs;   // From the previous break to this first start.
};
struct TimingEvent {
    std::optional<Attempt> left;      // The previous block, given up.
    std::optional<Attempt> broke;     // This call's block, broken by this call.
    bool began = false;               // A new attempt began on this call's block.
};
class MiningTiming {
public:
    // After a stop, a start on the same block this soon still belongs to the
    // attempt (clicking); later it is a new try.
    static constexpr long long pauseMs = 1500;

    // A start call. `before` and `after` are vanilla's progress around it;
    // `destroyed` is the call's answer (instant-break blocks).
    TimingEvent start(BlockKey pos, long long now, unsigned press, float before, float after, bool destroyed) {
        TimingEvent event = enter(pos, now, press);
        ++current->starts;
        float made = std::max(before, sinceStop.value_or(0.f));
        if (current->starts > 1 && made > 0.f) (after + 1e-6f >= made ? current->kept : current->reset)++;
        sinceStop.reset();
        seen(now, press, after);
        if (destroyed) event.broke = finish(true);
        return event;
    }
    // A vanilla continue call and its answer.
    TimingEvent next(BlockKey pos, long long now, unsigned press, float progress, bool destroyed) {
        TimingEvent event = enter(pos, now, press);
        ++current->continues;
        seen(now, press, progress);
        if (destroyed) event.broke = finish(true);
        return event;
    }
    // A stop call, with the progress just before it. The attempt stays open:
    // the next start on the same block continues it.
    void stop(long long now, float progress) {
        if (!current) return;
        ++current->stops;
        sinceStop = progress;
        last = now;
        current->progress = progress;
    }
    // World or dimension change, or feature stop: the open attempt, given up.
    std::optional<Attempt> end() {
        if (!current) return std::nullopt;
        return finish(false);
    }
    // Whether a call on `pos` now would begin a new attempt, so the caller
    // can read the block before vanilla may break it.
    bool begins(BlockKey pos, long long now) const {
        return !current || current->pos != pos || (sinceStop && now - last > pauseMs);
    }
    void clear() { current.reset(); sinceStop.reset(); lastBreak.reset(); }
    bool active() const { return current.has_value(); }

private:
    std::optional<Attempt> current;
    std::optional<float> sinceStop;
    long long first = 0, last = 0;
    unsigned firstPress = 0, lastPress = 0;
    std::optional<long long> lastBreak;

    // Presses are counted to the attempt's last call, like its time, so a
    // click that starts the next block is not counted on this one.
    void seen(long long now, unsigned press, float progress) {
        last = now;
        lastPress = press;
        current->progress = progress;
    }
    TimingEvent enter(BlockKey pos, long long now, unsigned press) {
        TimingEvent event;
        if (!begins(pos, now)) return event;
        if (current) event.left = finish(false);
        current.emplace();
        current->pos = pos;
        if (lastBreak) current->gapMs = now - *lastBreak;
        first = last = now;
        firstPress = lastPress = press;
        event.began = true;
        return event;
    }
    Attempt finish(bool broken) {
        Attempt done = *current;
        current.reset();
        sinceStop.reset();
        done.broken = broken;
        done.elapsedMs = last - first;
        done.presses = lastPress - firstPress;
        if (broken) lastBreak = last;
        return done;
    }
};
}
