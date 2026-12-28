#ifdef LAMIUM_FILE_TRANSFER_TRIAL
#include "features/sharing/TransferTrial.h"
#include "app/Runtime.h"
#include "common/ContentName.h"
#include "common/TransferTrial.h"
#include "features/information/ServerLink.h"
#include "ll/api/utils/CompressUtils.h"
#include <algorithm>
#include <fstream>
#include <future>
#include <mutex>
#include <vector>

// Some seconds after entering a world with Lamium's server side: puts files of
// several sizes there and gets them back, and logs time, delay and frames.
namespace lamium::sharing::trial {
namespace {
using Clock = std::chrono::steady_clock;
namespace zip = ll::utils::compress_utils;
constexpr std::size_t unpackedMost = 256 * 1024 * 1024;
struct File { std::string what, name, bytes, original; };
struct Run { std::size_t file; std::uint32_t window; };
double since(Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); }
template <class... Args>
void say(fmt::format_string<Args...> format, Args&&... args) {
    Runtime::instance().self().getLogger().info("File trial: {}", fmt::format(format, std::forward<Args>(args)...));
}
// Off the frame: the largest schematic packed, and noise, which does not pack.
std::vector<File> prepare(std::filesystem::path const& folder) {
    std::vector<File> files;
    std::filesystem::path largest;
    std::uintmax_t most = 0;
    std::error_code code;
    for (auto const& entry : std::filesystem::recursive_directory_iterator(folder, code))
        if (entry.is_regular_file(code) && entry.file_size(code) > most && entry.file_size(code) <= unpackedMost) {
            most = entry.file_size(code);
            largest = entry.path();
        }
    if (most) {
        std::ifstream in(largest, std::ios::binary);
        std::string original(static_cast<std::size_t>(most), '\0');
        in.read(original.data(), static_cast<std::streamsize>(original.size()));
        for (auto level : {zip::CompressLevel::Fastest, zip::CompressLevel::Default, zip::CompressLevel::Best}) {
            auto start = Clock::now();
            auto packed = zip::compress(original, zip::CompressFormat::Zlib, level);
            if (!packed) continue;
            double const packing = since(start);
            start = Clock::now();
            auto name = common::contentName(*packed);
            double const naming = since(start);
            say("packed {:.1f} MB to {:.1f} KB at level {} in {:.0f} ms, named in {:.2f} ms", static_cast<double>(most) / (1024 * 1024),
                static_cast<double>(packed->size()) / 1024, static_cast<int>(level), packing, naming);
            if (level == zip::CompressLevel::Default && name && packed->size() <= common::maxFile)
                files.push_back({"schematic", *name, std::move(*packed), original});
        }
    }
    std::uint64_t seed = static_cast<std::uint64_t>(Clock::now().time_since_epoch().count()) | 1;
    for (std::size_t size : {std::size_t{1024 * 1024}, std::size_t{common::maxFile}}) {
        std::string noise(size, '\0');
        for (auto& byte : noise) {
            seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
            byte = static_cast<char>(seed >> 32);
        }
        if (auto name = common::contentName(noise)) files.push_back({"noise", *name, std::move(noise), {}});
    }
    return files;
}
std::mutex lock; // Guards `replies`: they arrive outside the frame.
std::vector<common::FileReply> replies;
class ReplyHandler : public ll::network::PacketHandlerBase<ReplyHandler, common::FileTrialReply> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide, common::FileTrialReply const& packet) const {
        try {
            auto reply = common::decodeFileReply(packet.bytes);
            std::scoped_lock guard(lock);
            if (reply && replies.size() < 256) replies.push_back(std::move(*reply));
        } catch (...) {}
    }
};
struct Watch {
    std::vector<double> frames, delays;
    static double at(std::vector<double> values, double part) {
        if (values.empty()) return 0;
        std::sort(values.begin(), values.end());
        return values[static_cast<std::size_t>(part * static_cast<double>(values.size() - 1))];
    }
    std::string text() const {
        return fmt::format("frame median {:.1f} / 99 % {:.1f} / longest {:.1f} ms; answer median {:.0f} / longest {:.0f} ms ({} asked)",
            at(frames, 0.5), at(frames, 0.99), at(frames, 1), at(delays, 0.5), at(delays, 1), delays.size());
    }
};
enum class Stage { Waiting, Preparing, Quiet, Putting, Getting, Done };
Stage stage = Stage::Waiting;
std::future<std::vector<File>> preparing;
std::vector<File> files;
std::vector<Run> runs;
std::size_t run = 0;
std::optional<common::PartWindow> parts;
common::FileAssembly assembly;
Watch watch;
Clock::time_point entered{}, began{}, lastFrame{}, lastProbe{};
bool probing = false;
std::optional<std::string> message;
std::string const nobody(common::maxFileName, '\0'); // No file has it: how long any answer takes

void begin(Stage next, Clock::time_point now) {
    stage = next;
    began = now;
    watch = {};
    probing = false;
    parts.reset();
    assembly = {};
    if (next == Stage::Putting || next == Stage::Getting)
        parts.emplace(static_cast<std::uint32_t>(files[runs[run].file].bytes.size()), runs[run].window, now);
}
void send(common::FileRequest const& request) { common::FileTrialRequest{common::encode(request)}.sendToServer(); }
void finish(bool good, Clock::time_point now) {
    auto const& file = files[runs[run].file];
    bool const put = stage == Stage::Putting;
    double const took = since(began);
    std::string check = good ? "whole" : "FAILED";
    if (!put && good) {
        auto const start = Clock::now();
        auto bytes = assembly.take();
        good = common::contentName(bytes) == file.name;
        if (good && !file.original.empty()) {
            auto unpacked = zip::decompress(bytes, zip::CompressFormat::Zlib, unpackedMost);
            good = unpacked && *unpacked == file.original;
        }
        check = fmt::format("{}, checked{} in {:.0f} ms", good ? "same bytes" : "DIFFERENT", file.original.empty() ? "" : " and unpacked", since(start));
    }
    say("{} {:.0f} KB {}, {} at a time: {:.0f} ms, {}; {}", file.what, static_cast<double>(file.bytes.size()) / 1024, put ? "put" : "got",
        runs[run].window, took, check, watch.text());
    if (put && good) return begin(Stage::Getting, now);
    if (++run < runs.size()) return begin(Stage::Putting, now);
    stage = Stage::Done;
    files.clear();
    say("done");
    message = "File trial: done";
}
}
void frame() {
    try {
        auto const now = Clock::now();
        bool const works = information::serverLink::support(common::sharedWaypointsFeature, true) == information::Support::Works
            && common::FileTrialRequest::canSendToServer();
        if (!works) {
            if (stage != Stage::Waiting && stage != Stage::Preparing) say("left the world at run {} of {}", run + 1, runs.size());
            if (stage != Stage::Preparing) stage = Stage::Waiting;
            entered = {};
            std::scoped_lock guard(lock);
            replies.clear();
            return;
        }
        if (entered == Clock::time_point{}) entered = now;
        if (stage == Stage::Waiting && now - entered > std::chrono::seconds(20)) {
            stage = Stage::Preparing;
            preparing = std::async(std::launch::async, prepare, Runtime::instance().self().getModDir() / "schematics");
        }
        if (stage == Stage::Preparing) {
            if (preparing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            files = preparing.get();
            runs.clear();
            for (std::size_t i = 0; i < files.size(); ++i)
                for (std::uint32_t window : {1u, 4u, 16u}) runs.push_back({i, window});
            run = 0;
            lastFrame = now;
            message = "File trial: started";
            return begin(Stage::Quiet, now);
        }
        if (stage == Stage::Waiting || stage == Stage::Done) return;
        watch.frames.push_back(std::chrono::duration<double, std::milli>(now - lastFrame).count());
        lastFrame = now;
        std::vector<common::FileReply> came;
        {
            std::scoped_lock guard(lock);
            came.swap(replies);
        }
        bool refused = false;
        for (auto const& reply : came) {
            if (reply.name == nobody) {
                if (probing) watch.delays.push_back(std::chrono::duration<double, std::milli>(now - lastProbe).count());
                probing = false;
                continue;
            }
            if (!parts || reply.name != files[runs[run].file].name || (reply.ask == common::FileAsk::Put) != (stage == Stage::Putting)) continue;
            if (reply.status == common::FileStatus::Refused) refused = true;
            else if (reply.status == common::FileStatus::Part) {
                assembly.accept(reply.total, reply.offset, reply.bytes);
                parts->reached(assembly.size(), now);
            } else parts->reached(reply.offset, now);
        }
        if (!probing && now - lastProbe > std::chrono::milliseconds(100)) {
            probing = true;
            lastProbe = now;
            send({common::FileAsk::Get, nobody, 0, 0, {}});
        }
        if (stage == Stage::Quiet) {
            if (now - began < std::chrono::seconds(8)) return;
            say("quiet: {}", watch.text());
            return files.empty() ? static_cast<void>(stage = Stage::Done) : begin(Stage::Putting, now);
        }
        if (parts->done() || parts->failed() || refused) return finish(parts->done() && !refused, now);
        auto const& file = files[runs[run].file];
        while (auto offset = parts->next(now)) {
            bool const put = stage == Stage::Putting;
            send({put ? common::FileAsk::Put : common::FileAsk::Get, file.name, put ? static_cast<std::uint32_t>(file.bytes.size()) : 0, *offset,
                  put ? file.bytes.substr(*offset, common::filePart) : std::string{}});
        }
    } catch (std::exception const& error) {
        stage = Stage::Done;
        try { say("stopped: {}", error.what()); } catch (...) {}
    } catch (...) { stage = Stage::Done; }
}
std::optional<std::string> takeMessage() { return std::exchange(message, {}); }
}
#endif
