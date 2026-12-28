#pragma once
#include "common/Transfer.h"
#include <filesystem>
#include <list>
#include <map>
#include <mutex>
#include <set>

namespace lamium::server {
// The files the shared schematics stand for, packed as the clients sent them
// and named by their content, in one folder. Never unpacked here. No game
// types; SharedKeeper.cpp owns the one of the world. Safe from any thread.
class SharedFiles {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::uint64_t mostBytes = 256ull * 1024 * 1024; // All together
    static constexpr std::size_t mostComing = 16, mostRead = 4;
    static constexpr auto idle = std::chrono::seconds(30);
    // How long a file nothing stands for is kept: its placement comes right after it.
    static constexpr auto spared = std::chrono::minutes(10);

    void open(std::filesystem::path folder, Clock::time_point now); // Throws when it cannot be listed
    void close();
    // The size, or 0 when there is none.
    std::uint32_t sizeOf(std::string const& name);
    // Answers one request; `player` keeps those who send at the same time apart.
    common::FileReply answer(std::int64_t player, common::FileRequest const& request, Clock::time_point now);
    // Forgets what came halfway and deletes files not in `used`; returns how many it deleted.
    int sweep(std::set<std::string> const& used, Clock::time_point now);
private:
    struct Kept { std::uint32_t bytes = 0; Clock::time_point since; };
    struct Coming { std::string name; common::FileAssembly parts; Clock::time_point at; };
    std::mutex lock;
    std::filesystem::path folder;
    bool opened = false;
    std::map<std::string, Kept> kept; // By the first half of the name, as on disk
    std::map<std::int64_t, Coming> coming;
    std::list<std::pair<std::string, std::string>> read; // The latest first: a receiver asks for part after part

    common::FileReply put(std::int64_t player, common::FileRequest const& request, Clock::time_point now);
    common::FileReply get(common::FileRequest const& request);
    std::filesystem::path pathOf(std::string const& name) const;
};
}
