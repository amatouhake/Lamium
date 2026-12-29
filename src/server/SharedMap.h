#pragma once
#include "common/SharedMap.h"
#include <array>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace lamium::server {
// One region of the shared map: its chunks as they came, never unpacked here,
// each with who shared it. Pure; its file is `encode()`.
struct MapRegion {
    struct Author {
        std::string id, name; // A player keeps the id when the name changes.
        bool operator==(Author const&) const = default;
    };
    struct Chunk {
        std::uint64_t change = 0;  // 0: never shared
        std::int64_t recorded = 0; // Unix seconds of this server's clock; 0: not known
        std::uint16_t revision = 0, author = 0;
        std::string bytes;         // Empty with a change: taken back
        bool here() const { return !bytes.empty(); }
        bool operator==(Chunk const&) const = default;
    };
    std::vector<Author> authors;
    std::array<Chunk, common::mapChunks> chunks;
    std::uint64_t latest = 0;
    bool operator==(MapRegion const&) const = default;

    bool anyHere() const;
    std::string encode() const;
    static std::optional<MapRegion> decode(std::string_view bytes);
    // From a file's first `headBytes`: its latest change, or nothing when it is no region.
    static constexpr std::size_t headBytes = 14;
    struct Head { std::uint64_t latest; bool anyHere; };
    static std::optional<Head> head(std::string_view bytes);
};
// The shared map of one world, in one folder, a file for each region. Requests
// are answered on the server's thread; `work` writes the files on another.
// Safe from any thread. No game types; SharedMapKeeper.cpp owns the world's.
class SharedMap {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::uint64_t mostBytes = 256ull * 1024 * 1024; // All files together
    static constexpr std::uint64_t leastFile = 4096;                 // What the smallest takes on a disk
    static constexpr std::size_t mostInMemory = 64, mostUnsaved = 128, manyUnsaved = 32;
    // An explorer's chunks come many times a second: a region is written once for a while of them.
    static constexpr auto restBeforeSave = std::chrono::seconds(5), waitAfterFailure = std::chrono::seconds(10);
    struct Time {
        std::int64_t unixMilliseconds = 0;
        Clock::time_point steady;
    };

    explicit SharedMap(std::uint64_t most = mostBytes) : most(most) {}
    // Lists the files; throws when it cannot. Slow with many: not for the server's thread.
    void open(std::filesystem::path const& folder);
    void close(); // Forgets what is not saved: `saveAll` first.
    bool ready();
    // Answers a player who may see the map. Throws when a file cannot be read.
    common::MapReply answer(MapRegion::Author const& player, common::MapRequest const& request, bool mayPut, Time now);
    // The regions changed after `after`, one message's worth.
    common::MapReply news(std::uint64_t after);
    std::uint64_t latest();
    // One piece of work: a region written, or freed of what a player took back.
    // False when nothing is due. Throws when a file cannot be read or written.
    bool work(Time now);
    void saveAll(Time now); // Tries each; throws when one could not be written.
    std::uint64_t bytes();
    std::size_t regions();
    int takeDamaged(); // How many files were put aside since the last call
private:
    using At = common::MapRegionAt;
    struct Known { std::uint64_t latest = 0, bytes = 0; };
    struct Loaded {
        MapRegion region;
        std::uint64_t used = 0;
        unsigned version = 0, saved = 0;
        Clock::time_point changedAt; // Since it is unsaved
        bool unsaved() const { return version != saved; }
    };
    struct TakingBack {
        std::uint64_t upTo = 0; // What the player shares later stays.
        std::vector<At> left;
        std::map<At, unsigned> unwritten; // Freed, with the version whose file no longer has it
        std::vector<std::uint64_t> asks;  // The numbers it was asked under
    };
    std::uint64_t const most;
    std::mutex writing; // Taken before `lock`: one file is written at a time, without holding up answers.
    std::mutex lock;
    std::filesystem::path folder;
    bool opened = false;
    std::map<At, Known> known;
    std::map<std::uint64_t, At> byChange;
    std::map<At, Loaded> loaded;
    std::map<std::string, TakingBack> takingBack; // By the player's id
    std::map<std::string, std::vector<std::uint64_t>> tookBack; // The last numbers that are done, by the player's id
    std::string freedFor;                         // The players' requests take turns.
    std::uint64_t total = 0, lastChange = 0, uses = 0;
    Clock::time_point noSaveBefore{}, noFreeBefore{};
    int damaged = 0;

    std::filesystem::path pathOf(At const& at) const;
    Loaded& load(At const& at);
    void forgetSome();
    std::size_t unsaved() const;
    std::uint64_t nextChange(Time now);
    void changed(At const& at, Loaded& one, Time now);
    common::MapStatus put(MapRegion::Author const& player, common::MapRequest const& request, Time now);
    void get(common::MapRequest const& request, common::MapReply& reply, Time now);
    common::MapStatus takeBack(std::string const& player, std::uint64_t ask);
    void finishTakingBack();
    void list(std::uint64_t after, common::MapReply& reply) const;
    bool freeOne(Time now);
    bool saveOne(Time now, bool any);
};
}
