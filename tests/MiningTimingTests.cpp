#include "features/interaction/MiningTiming.h"
void check(bool, char const*);
void miningTimingTests() {
    using namespace lamium::interaction::mining;
    BlockKey const stone{1, 64, 2}, dirt{1, 64, 3};
    {
        MiningTiming timing;
        auto event = timing.start(stone, 1000, 7, 0.f, 0.05f, false);
        check(event.began && !event.left && !event.broke, "a first start begins an attempt");
        for (long long t = 1050; t < 1750; t += 50) check(!timing.next(stone, t, 7, 0.5f, false).broke, "holding reports nothing");
        auto done = timing.next(stone, 1750, 7, 1.f, true).broke;
        check(done && done->broken && done->elapsedMs == 750, "a held break is timed from the first start");
        check(done->starts == 1 && done->stops == 0 && done->presses == 0 && done->continues == 15,
            "a held break has one start and no presses");
        check(!done->gapMs, "the first break has no gap before it");
        check(!timing.active(), "a break ends the attempt");
    }
    {
        MiningTiming timing;
        timing.start(stone, 0, 0, 0.f, 0.f, false);
        timing.next(stone, 50, 0, 0.3f, false);
        timing.stop(60, 0.3f);
        check(timing.active(), "a release keeps the attempt open");
        timing.start(stone, 100, 1, 0.f, 0.35f, false);
        timing.next(stone, 150, 1, 0.4f, false);
        timing.stop(160, 0.4f);
        timing.start(stone, 200, 2, 0.f, 0.f, false);
        auto done = timing.next(stone, 600, 2, 1.f, true).broke;
        check(done && done->starts == 3 && done->stops == 2 && done->presses == 2,
            "each click on the same block counts a start, a stop and a press");
        check(done->kept == 1 && done->reset == 1, "a click that loses the progress made before its release is told apart");
        check(done->elapsedMs == 600, "clicks are timed as one attempt");
        auto next = timing.start(dirt, 900, 3, 0.f, 0.f, false);
        check(next.began && !next.left, "a start after a break begins the next attempt alone");
        auto dirtDone = timing.next(dirt, 1200, 3, 1.f, true).broke;
        check(dirtDone && dirtDone->gapMs == 300, "the gap runs from the previous break to the next first start");
    }
    {
        MiningTiming timing;
        timing.start(stone, 0, 0, 0.f, 0.f, false);
        timing.next(stone, 400, 0, 0.6f, false);
        auto moved = timing.start(dirt, 450, 1, 0.f, 1.f, true);
        check(moved.left && !moved.left->broken && moved.left->elapsedMs == 400 && moved.left->progress == 0.6f,
            "moving the aim gives the old block up with its progress, timed to its last call");
        check(moved.left->presses == 0, "the click that starts the next block is not counted on the old one");
        check(moved.broke && moved.broke->elapsedMs == 0 && moved.broke->starts == 1, "an instant break in the start is timed as zero");
        check(!moved.broke->gapMs, "a given-up block sets no gap");
    }
    {
        MiningTiming timing;
        check(!timing.end(), "ending without an attempt reports nothing");
        check(timing.begins(stone, 0), "with no attempt any call begins one");
        timing.stop(0, 0.f);
        check(!timing.active(), "a stop without an attempt begins none");
        timing.start(stone, 0, 0, 0.f, 0.f, false);
        timing.next(stone, 50, 0, 0.2f, false);
        check(!timing.begins(stone, 60) && timing.begins(dirt, 60), "only another block begins a new attempt while mining");
        timing.stop(80, 0.2f);
        check(!timing.begins(stone, 80 + MiningTiming::pauseMs) && timing.begins(stone, 80 + MiningTiming::pauseMs + 1),
            "after a stop the same block begins anew only after the pause");
        auto later = timing.start(stone, 80 + MiningTiming::pauseMs + 1, 1, 0.f, 0.f, false);
        check(later.began && later.left && later.left->elapsedMs == 80 && later.left->stops == 1 && later.left->presses == 0,
            "a start long after a stop is a new try on the same block, its click counted there");
        auto ended = timing.end();
        check(ended && !ended->broken && ended->starts == 1, "ending gives the open attempt up");
        timing.start(stone, 5000, 1, 0.f, 0.f, false);
        timing.clear();
        check(!timing.active() && !timing.end(), "clearing forgets the attempt");
    }
}
