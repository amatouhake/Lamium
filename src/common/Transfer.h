#pragma once
#include "common/Messages.h"
#include <chrono>

namespace lamium::common {
// A file too large for one message goes in parts, in order. It is named by its
// content (ContentName.h), so whoever receives it can tell that it is whole.
// The client leads both ways: it puts parts, or gets them one by one, so the
// server side keeps nothing for a player who is receiving.
inline constexpr std::size_t filePart = 24 * 1024, maxFileName = 32;
inline constexpr std::uint32_t maxFile = 4 * 1024 * 1024; // Packed

enum class FileAsk : std::uint8_t { Put, Get };
struct FileRequest {
    FileAsk ask = FileAsk::Get;
    std::string name;
    std::uint32_t total = 0, offset = 0; // Total: Put only
    std::string bytes;                   // Put only
    bool operator==(FileRequest const&) const = default;
};
// Put: `offset` is how much has arrived. Get: `bytes` stand at `offset`.
enum class FileStatus : std::uint8_t { More, Whole, Part, Refused, Full }; // Full: no room for another file
struct FileReply {
    FileAsk ask = FileAsk::Get;
    FileStatus status = FileStatus::Refused;
    std::string name;
    std::uint32_t total = 0, offset = 0;
    std::string bytes;
    bool operator==(FileReply const&) const = default;
};
inline bool validPart(std::uint32_t total, std::uint32_t offset, std::size_t size) {
    return total > 0 && total <= maxFile && size > 0 && size <= filePart && offset < total && size <= total - offset;
}
inline std::string encode(FileRequest const& request) {
    WireWriter out;
    out.number(static_cast<std::uint8_t>(request.ask));
    out.text(request.name, maxFileName);
    out.number(request.total);
    out.number(request.offset);
    out.text(request.bytes, filePart);
    return out.take();
}
inline std::optional<FileRequest> decodeFileRequest(std::string_view bytes) {
    WireReader in(bytes);
    FileRequest request;
    auto const ask = in.number<std::uint8_t>();
    request.ask = static_cast<FileAsk>(ask);
    request.name = in.text(maxFileName);
    request.total = in.number<std::uint32_t>();
    request.offset = in.number<std::uint32_t>();
    request.bytes = in.text(filePart);
    if (!in.finished() || ask > static_cast<std::uint8_t>(FileAsk::Get) || request.name.size() != maxFileName) return {};
    if (request.ask == FileAsk::Put ? !validPart(request.total, request.offset, request.bytes.size()) : !request.bytes.empty()) return {};
    return request;
}
inline std::string encode(FileReply const& reply) {
    WireWriter out;
    out.number(static_cast<std::uint8_t>(reply.ask));
    out.number(static_cast<std::uint8_t>(reply.status));
    out.text(reply.name, maxFileName);
    out.number(reply.total);
    out.number(reply.offset);
    out.text(reply.bytes, filePart);
    return out.take();
}
inline std::optional<FileReply> decodeFileReply(std::string_view bytes) {
    WireReader in(bytes);
    FileReply reply;
    auto const ask = in.number<std::uint8_t>(), status = in.number<std::uint8_t>();
    reply.ask = static_cast<FileAsk>(ask);
    reply.status = static_cast<FileStatus>(status);
    reply.name = in.text(maxFileName);
    reply.total = in.number<std::uint32_t>();
    reply.offset = in.number<std::uint32_t>();
    reply.bytes = in.text(filePart);
    if (!in.finished() || ask > static_cast<std::uint8_t>(FileAsk::Get) || status > static_cast<std::uint8_t>(FileStatus::Full)
        || reply.name.size() != maxFileName) return {};
    bool const part = reply.status == FileStatus::Part;
    if (part ? reply.ask != FileAsk::Get || !validPart(reply.total, reply.offset, reply.bytes.size()) : !reply.bytes.empty()) return {};
    return reply;
}
// Puts the parts together. Only the next one is taken: packets come in order,
// so another means one was dropped, and the sender goes back to `size()`.
class FileAssembly {
    std::string bytes;
    std::uint32_t total = 0;
public:
    bool accept(std::uint32_t whole, std::uint32_t offset, std::string_view part) {
        if (!validPart(whole, offset, part.size()) || (total && whole != total) || offset != bytes.size()) return false;
        total = whole;
        bytes += part; // Grows with what came, never by what was announced.
        return true;
    }
    std::uint32_t size() const { return static_cast<std::uint32_t>(bytes.size()); }
    std::uint32_t whole() const { return total; }
    bool complete() const { return total && bytes.size() == total; }
    std::string take() {
        total = 0;
        return std::exchange(bytes, {});
    }
};
// Which part to put or get next: at most `window` on their way, and back to
// the last one that arrived when nothing has come for a while.
class PartWindow {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::seconds patience{3};
    static constexpr int mostTries = 5;
private:
    std::uint32_t total, window, arrived = 0, asked = 0;
    int tries = 0;
    Clock::time_point heard;
public:
    PartWindow(std::uint32_t size, std::uint32_t parts, Clock::time_point now) : total(size), window(parts), heard(now) {}
    std::optional<std::uint32_t> next(Clock::time_point now) {
        if (done() || failed()) return {};
        if (asked > arrived && now - heard > patience) {
            asked = arrived;
            heard = now;
            if (++tries >= mostTries) return {};
        }
        if (asked >= total || asked - arrived >= window * filePart) return {};
        if (asked == arrived) heard = now;
        auto const offset = asked;
        asked += static_cast<std::uint32_t>(std::min<std::size_t>(filePart, total - asked));
        return offset;
    }
    void reached(std::uint32_t offset, Clock::time_point now) {
        if (offset <= arrived || offset > total) return;
        arrived = offset;
        asked = std::max(asked, arrived);
        heard = now;
        tries = 0;
    }
    std::uint32_t progress() const { return arrived; }
    bool done() const { return arrived >= total; }
    bool failed() const { return tries >= mostTries; }
};
}
