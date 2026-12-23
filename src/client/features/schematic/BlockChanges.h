#pragma once
// What the game tells of block changes (L-426): the cells and areas a
// listener on the player's block source was told of, kept until the ghost
// pass takes them, and which ghost sections they reach. With them the
// hashing of every section's blocks runs far less often: it stays as the
// net for what the listener is not told, and takes over again for a while
// whenever it finds a change the listener missed.
#include <algorithm>
#include <chrono>
#include <mutex>
#include <utility>
#include <vector>

class BlockSource;
namespace lamium::schematic::changes {
inline constexpr int sectionEdge = 8; // GhostMesh.h sectionSize
struct Cell {
    int x, y, z;
    bool air; // the block there now is air: its ghost may come back at once
};
struct Area {
    int lowX, lowY, lowZ, highX, highY, highZ; // inclusive
};
inline int sectionOf(int v) { return v >= 0 ? v / sectionEdge : -((sectionEdge - 1 - v) / sectionEdge); }
// The sections along one axis whose mesh a change at `v` may alter: a
// section's mesh and signature cover its cells and one cell around.
inline std::pair<int, int> sectionsAt(int v) { return {sectionOf(v - 1), sectionOf(v + 1)}; }
// Whether an area reaches a section's cells or the one cell around them.
inline bool reaches(Area const& area, int sx, int sy, int sz) {
    auto meets = [](int low, int high, int s) { return low <= s * sectionEdge + sectionEdge && high >= s * sectionEdge - 1; };
    return meets(area.lowX, area.highX, sx) && meets(area.lowY, area.highY, sy) && meets(area.lowZ, area.highZ, sz);
}
// How long a built section stands before its blocks are hashed again:
// quickly near the camera, where blocks are placed; far less often while
// the listener is relied on for it. Terrain arriving is not told of (a
// world entered, 2026-11-30): a section missing chunks or blocks is hashed
// at a steady pace until they are there, and built when the hash differs.
inline std::chrono::milliseconds refreshAfter(bool near, bool relied, bool complete) {
    using std::chrono::milliseconds;
    if (!complete) return near ? milliseconds{250} : milliseconds{1000};
    return relied ? (near ? milliseconds{2000} : milliseconds{10000}) : (near ? milliseconds{250} : milliseconds{2000});
}
// A section just built for the first time, or whole for the first time, is
// not left to the listener for this long: blocks still arriving around it
// change its hash untold.
inline constexpr std::chrono::seconds settleTime{20};
// A section missing chunks or blocks is built again this often whatever its
// hash says, as the net for what the hash does not cover.
inline constexpr std::chrono::seconds incompleteRetry{10};
// Whether the listener is relied on now: listening on the present source,
// and no reason to hash at the old pace (it just began, the placements or
// the check's block entity verdicts changed, it missed a change, it flooded).
struct Trust {
    std::chrono::steady_clock::time_point hurryUntil{};
    void hurry(std::chrono::steady_clock::time_point now, std::chrono::nanoseconds time) {
        hurryUntil = std::max(hurryUntil, now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(time));
    }
    bool told(bool listening, std::chrono::steady_clock::time_point now) const { return listening && now >= hurryUntil; }
};
// The changes told of since they were last taken. Bounded: past the bound
// they are dropped and the take says so, for the hashing to take over.
class Inbox {
public:
    static constexpr std::size_t maxCells = 4096, maxAreas = 256;
    struct Taken {
        std::vector<Cell> cells;
        std::vector<Area> areas;
        bool flooded = false;
    };
    void cell(Cell const& c) {
        std::lock_guard lock(mutex);
        if (held.cells.size() < maxCells) held.cells.push_back(c);
        else held.flooded = true;
    }
    void area(Area const& a) {
        std::lock_guard lock(mutex);
        if (held.areas.size() < maxAreas) held.areas.push_back(a);
        else held.flooded = true;
    }
    Taken take() {
        std::lock_guard lock(mutex);
        return std::exchange(held, {});
    }

private:
    std::mutex mutex;
    Taken held;
};

// The game side (BlockChanges.cpp). Each ghost frame with the player's
// block source: listens on it once.
void listen(BlockSource& region);
// Whether it listens on the source given last.
bool listening();
// The world closed: its source is gone, the next one is listened on anew.
void forget();
// Schematics are switched off in the settings: nothing is kept until the
// next listen(), which hashes at the old pace for a moment.
void rest();
// The feature stopped: nothing is kept, and the listener is taken off
// `live` (the player's block source now, or null) when that is the one it
// is on. Any other source is left alone: it is not known to live.
void quiet(BlockSource* live);
Inbox::Taken take();
// Hash at the old pace for a while.
void hurry(std::chrono::nanoseconds time);
bool told();
} // namespace lamium::schematic::changes
