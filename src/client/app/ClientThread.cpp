#include "app/ClientThread.h"
#include "ll/api/thread/ClientThreadExecutor.h"
#include <atomic>
#include <thread>

namespace lamium {
namespace {
std::atomic<std::thread::id> clientThread{};
}
void captureClientThread() {
    ll::thread::ClientThreadExecutor::getDefault().execute([] { clientThread.store(std::this_thread::get_id()); });
}
bool onClientThread() noexcept { return std::this_thread::get_id() == clientThread.load(); }
}
