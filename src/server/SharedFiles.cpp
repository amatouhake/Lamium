#include "server/SharedFiles.h"
#include "common/AtomicFile.h"
#include "common/ContentName.h"
#include "common/SharedSchematics.h"
#include <fstream>
#include <stdexcept>

namespace lamium::server {
namespace {
constexpr std::string_view ending = ".lamiumschem";
// Half of the name, 128 bits, tells files apart as well. A world's folder is
// deep (180 characters under LeviLauncher), and with the whole name in it
// Windows' 260 were reached, where other programs could not copy it either.
constexpr std::size_t keyBytes = common::maxFileName / 2;
std::string keyOf(std::string const& name) { return name.substr(0, keyBytes); }
// Names a folder so that Windows takes paths of any length under it.
std::filesystem::path longPath(std::filesystem::path const& path) {
    auto const whole = std::filesystem::absolute(path).lexically_normal().make_preferred().native();
    return whole.starts_with(L"\\\\") ? whole : L"\\\\?\\" + whole;
}
}
std::filesystem::path SharedFiles::pathOf(std::string const& name) const { return folder / (common::hexName(keyOf(name)) + std::string(ending)); }
void SharedFiles::open(std::filesystem::path at, Clock::time_point now) {
    std::scoped_lock guard(lock);
    folder = longPath(at);
    kept.clear();
    coming.clear();
    read.clear();
    if (std::filesystem::exists(folder))
        for (auto const& entry : std::filesystem::directory_iterator(folder)) {
            auto const stem = entry.path().stem().string();
            auto const name = entry.path().extension() == ending && stem.size() == 2 * keyBytes
                ? common::nameFromHex(stem + stem) : std::nullopt;
            if (!name || !entry.is_regular_file()) continue; // Not one of these: left alone
            auto const size = entry.file_size();
            if (size > 0 && size <= common::maxFile) kept[keyOf(*name)] = {static_cast<std::uint32_t>(size), now};
        }
    opened = true;
}
void SharedFiles::close() {
    std::scoped_lock guard(lock);
    opened = false;
    kept.clear();
    coming.clear();
    read.clear();
}
std::uint32_t SharedFiles::sizeOf(std::string const& name) {
    std::scoped_lock guard(lock);
    auto const found = kept.find(keyOf(name));
    return found == kept.end() ? 0 : found->second.bytes;
}
common::FileReply SharedFiles::answer(std::int64_t player, common::FileRequest const& request, Clock::time_point now) {
    std::scoped_lock guard(lock);
    if (!opened) return {request.ask, common::FileStatus::Refused, request.name, 0, 0, {}};
    return request.ask == common::FileAsk::Put ? put(player, request, now) : get(request);
}
common::FileReply SharedFiles::put(std::int64_t player, common::FileRequest const& request, Clock::time_point now) {
    using enum common::FileStatus;
    common::FileReply reply{request.ask, Whole, request.name, request.total, request.total, {}};
    if (auto const here = kept.find(keyOf(request.name)); here != kept.end()) {
        here->second.since = now; // Shared again: its placement is on the way.
        coming.erase(player);
        return reply;
    }
    auto const refuse = [&](common::FileStatus why) {
        coming.erase(player);
        reply.status = why;
        reply.offset = 0;
        return reply;
    };
    std::uint64_t all = request.total;
    for (auto const& [name, file] : kept) all += file.bytes;
    for (auto const& [who, one] : coming) if (who != player) all += one.parts.whole();
    if (all > mostBytes) return refuse(Full);
    auto mine = coming.find(player);
    if (mine == coming.end()) {
        if (coming.size() >= mostComing) return refuse(Refused);
        mine = coming.emplace(player, Coming{request.name, {}, now}).first;
    } else if (mine->second.name != request.name) mine->second = {request.name, {}, now};
    // One started over goes on where it stopped: under the same name the bytes are the same.
    auto& parts = mine->second.parts;
    parts.accept(request.total, request.offset, request.bytes);
    mine->second.at = now;
    if (!parts.complete()) {
        reply.status = More;
        reply.offset = parts.size();
        return reply;
    }
    auto const bytes = parts.take();
    if (common::contentName(bytes) != request.name) return refuse(Refused);
    try { writeFileReplacing(pathOf(request.name), bytes, "a shared schematic"); }
    catch (...) {
        refuse(Refused);
        throw;
    }
    coming.erase(player);
    kept[keyOf(request.name)] = {request.total, now};
    return reply;
}
common::FileReply SharedFiles::get(common::FileRequest const& request) {
    common::FileReply reply{request.ask, common::FileStatus::Refused, request.name, 0, 0, {}};
    auto const here = kept.find(keyOf(request.name));
    if (here == kept.end() || request.offset >= here->second.bytes) return reply;
    auto at = std::ranges::find(read, request.name, &std::pair<std::string, std::string>::first);
    if (at == read.end()) {
        std::string bytes(here->second.bytes, '\0');
        std::ifstream in(pathOf(request.name), std::ios::binary);
        if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
            kept.erase(here); // Taken away meanwhile: a client that has it may put it again.
            return reply;
        }
        read.emplace_front(request.name, std::move(bytes));
        if (read.size() > mostRead) read.pop_back();
    } else read.splice(read.begin(), read, at);
    auto const& bytes = read.front().second;
    reply.status = common::FileStatus::Part;
    reply.total = static_cast<std::uint32_t>(bytes.size());
    reply.offset = request.offset;
    reply.bytes = bytes.substr(request.offset, common::filePart);
    return reply;
}
int SharedFiles::sweep(std::set<std::string> const& used, Clock::time_point now) {
    std::scoped_lock guard(lock);
    if (!opened) return 0;
    std::erase_if(coming, [&](auto const& one) { return now - one.second.at > idle; });
    std::set<std::string> keys;
    for (auto const& name : used) keys.insert(keyOf(name));
    int gone = 0;
    for (auto it = kept.begin(); it != kept.end();) {
        if (keys.contains(it->first) || now - it->second.since < spared) { ++it; continue; }
        std::error_code failed;
        std::filesystem::remove(pathOf(it->first), failed);
        if (failed) { ++it; continue; }
        read.remove_if([&](auto const& one) { return keyOf(one.first) == it->first; });
        it = kept.erase(it);
        ++gone;
    }
    return gone;
}
}
