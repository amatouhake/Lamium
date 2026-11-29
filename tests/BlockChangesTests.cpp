#include "features/schematic/BlockChanges.h"
void check(bool, char const*);
void blockChangesTests() {
    using namespace lamium::schematic::changes;
    using namespace std::chrono_literals;
    check(sectionOf(0) == 0 && sectionOf(7) == 0 && sectionOf(8) == 1 && sectionOf(-1) == -1 && sectionOf(-8) == -1 && sectionOf(-9) == -2,
          "sections are eight blocks wide on both sides of zero");
    check(sectionsAt(3) == std::pair{0, 0} && sectionsAt(0) == std::pair{-1, 0} && sectionsAt(7) == std::pair{0, 1}
              && sectionsAt(8) == std::pair{0, 1} && sectionsAt(-1) == std::pair{-1, 0} && sectionsAt(-8) == std::pair{-2, -1},
          "a changed cell reaches its section and, at an edge, the one across it");
    Area chunk{16, -64, 32, 31, 319, 47};
    check(reaches(chunk, 2, 0, 4) && reaches(chunk, 3, -8, 5) && reaches(chunk, 1, 3, 4) && reaches(chunk, 4, 3, 6),
          "a chunk's area reaches its sections and the ones a cell away");
    check(!reaches(chunk, 0, 0, 4) && !reaches(chunk, 5, 0, 4) && !reaches(chunk, 2, 0, 2) && !reaches(chunk, 2, 0, 7)
              && !reaches(chunk, 2, 41, 4) && !reaches(chunk, 2, -10, 4),
          "and no section farther off, on any axis");
    Area one{8, 8, 8, 8, 8, 8};
    check(reaches(one, 1, 1, 1) && reaches(one, 0, 0, 0) && !reaches(one, 2, 1, 1), "an area of one cell reaches as a cell does");
    check(refreshAfter(true, false, true) == 250ms && refreshAfter(false, false, true) == 2000ms && refreshAfter(true, true, true) == 2000ms
              && refreshAfter(false, true, true) == 10000ms,
          "relied on, the listener lets sections be hashed far less often; else as before");
    check(refreshAfter(true, true, false) == 250ms && refreshAfter(false, true, false) == 1000ms
              && refreshAfter(false, false, false) == 1000ms,
          "a section missing chunks or blocks is hashed at a steady pace, relied on or not");
    Trust trust;
    auto const t = std::chrono::steady_clock::time_point{} + 100s;
    check(trust.told(true, t) && !trust.told(false, t), "the listener is relied on only while it listens");
    trust.hurry(t, 60s);
    trust.hurry(t, 2s);
    check(!trust.told(true, t + 59s) && trust.told(true, t + 60s), "a reason to hurry holds for its time, the longest one");
    Inbox inbox;
    inbox.cell({1, 2, 3, true});
    inbox.area(chunk);
    auto taken = inbox.take();
    check(taken.cells.size() == 1 && taken.cells[0].z == 3 && taken.cells[0].air && taken.areas.size() == 1 && !taken.flooded
              && inbox.take().cells.empty(),
          "what was told is taken once");
    for (std::size_t i = 0; i <= Inbox::maxCells; ++i) inbox.cell({0, 0, 0, false});
    taken = inbox.take();
    check(taken.cells.size() == Inbox::maxCells && taken.flooded && !inbox.take().flooded, "past its bound the inbox says it flooded");
}
