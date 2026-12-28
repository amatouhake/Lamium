#include "features/sharing/FileLink.h"
#include "app/TraceLog.h"
#include "common/Packets.h"
#include <atomic>
#include <mutex>

namespace lamium::sharing::files {
namespace {
std::atomic<bool> running{false};
std::mutex lock; // Guards the queue: replies arrive outside the frame.
FileQueue queue;
TraceBudget problems;

class FileHandler : public ll::network::PacketHandlerBase<FileHandler, common::SchematicFileReplyPacket> {
public:
    void handlePacket(NetworkIdentifier const&, NetEventCallback&, ll::network::PacketSide,
                      common::SchematicFileReplyPacket const& packet) const {
        if (!running) return;
        try {
            auto const reply = common::decodeFileReply(packet.bytes);
            if (!reply) return traceLog(problems, 20, "A shared file: a malformed reply was dropped");
            std::scoped_lock guard(lock);
            queue.accept(*reply, FileQueue::Clock::now());
        } catch (...) {}
    }
};
}
void start() { running = true; }
void stop() {
    running = false;
    leave();
}
void leave() {
    std::scoped_lock guard(lock);
    queue.reset();
}
void frame() {
    if (!running) return;
    try {
        std::optional<common::FileRequest> request;
        {
            std::scoped_lock guard(lock);
            request = queue.next(FileQueue::Clock::now());
        }
        // Sent without the lock: in single player the answer may come at once.
        if (request) common::SchematicFileRequestPacket{common::encode(*request)}.sendToServer();
    } catch (...) { traceLog(problems, 20, "A shared file: a part could not be sent"); }
}
void put(std::string name, std::string bytes) {
    std::scoped_lock guard(lock);
    queue.put(std::move(name), std::move(bytes));
}
void get(std::string name, std::uint32_t size) {
    std::scoped_lock guard(lock);
    queue.get(std::move(name), size);
}
void keepGets(std::vector<std::string> const& wanted) {
    std::scoped_lock guard(lock);
    queue.keepGets([&](std::string const& name) { return std::ranges::find(wanted, name) != wanted.end(); });
}
float progress(std::string const& name) {
    std::scoped_lock guard(lock);
    return queue.progress(name);
}
std::vector<FileQueue::Ended> takeEnded() {
    std::scoped_lock guard(lock);
    return queue.takeEnded();
}
}
