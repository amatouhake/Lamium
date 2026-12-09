#include "features/map/MapImageExport.h"
#include "features/map/MapStore.h"
#include "app/Runtime.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include <atomic>
#include <chrono>
#include <ctime>
#include <format>
#include <fstream>
#include <mutex>
#include <thread>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace lamium::map::image_export {
namespace {
struct Job {
    area_image::Area area;
    std::string fileName;
};
std::mutex mutex;
std::optional<Job> job; // Composing, then writing.
bool writing = false;
std::optional<Result> result;
std::thread writer;
std::atomic<bool> cancelled{false};
std::optional<int> lastDimension;
ll::event::ListenerPtr exitListener;

void log(std::string const& text) {
    try { Runtime::instance().self().getLogger().info("Map image: {}", text); } catch (...) {}
}
// The writer may be encoding: stb takes the image in one call, so this waits
// for it (seconds at the size limit); the file is then not written.
void joinWriter() {
    cancelled = true;
    if (writer.joinable()) writer.join();
    cancelled = false;
}
void drop() {
    store::dropArea();
    joinWriter();
    std::lock_guard lock(mutex);
    if (job) log("dropped " + job->fileName);
    job.reset();
    writing = false;
}
void finish(std::optional<Result> outcome) {
    std::lock_guard lock(mutex);
    if (outcome) result = std::move(outcome);
    job.reset();
    writing = false;
}
void write(std::vector<std::uint32_t> pixels, int width, int height, std::string name) {
    std::optional<Result> outcome = Result{Result::Kind::Failed};
    try {
        auto root = folder();
        std::error_code error;
        std::filesystem::create_directories(root, error);
        name = area_image::uniqueName(name, [&](std::string const& n) { return std::filesystem::exists(root / std::filesystem::u8path(n), error); });
        auto path = root / std::filesystem::u8path(name);
        struct Output {
            std::filesystem::path path;
            std::ofstream file;
            bool written = false;
        } output{path};
        // stb hands the whole PNG over at the end; a drop meanwhile writes nothing.
        int encoded = stbi_write_png_to_func([](void* context, void* data, int size) {
            auto& out = *static_cast<Output*>(context);
            if (cancelled) return;
            out.file.open(out.path, std::ios::binary | std::ios::trunc);
            out.file.write(static_cast<char const*>(data), size);
            out.file.close();
            out.written = !out.file.fail();
        }, &output, width, height, 4, pixels.data(), width * 4);
        pixels = {};
        if (cancelled) outcome.reset();
        else if (!encoded) outcome = Result{Result::Kind::NoMemory};
        else if (output.written) {
            outcome = Result{Result::Kind::Saved, name};
            log(std::format("saved {} ({} x {})", path.string(), width, height));
        } else {
            std::filesystem::remove(path, error);
            log("could not write " + path.string());
        }
    } catch (std::bad_alloc const&) {
        outcome = Result{Result::Kind::NoMemory};
    } catch (std::exception const& error) {
        log(std::string("could not save: ") + error.what());
    }
    finish(std::move(outcome));
}
}

void start() {
    exitListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) {
        drop();
        lastDimension.reset();
    });
    if (!exitListener) throw std::runtime_error("Could not subscribe map image world changes");
}
void stop() {
    if (exitListener) {
        ll::event::EventBus::getInstance().removeListener(exitListener);
        exitListener.reset();
    }
    drop();
    lastDimension.reset();
    std::lock_guard lock(mutex);
    result.reset();
}
bool begin(MapLayer layer, std::optional<int> focus, area_image::Area area, int dimension, std::string const& world) {
    {
        std::lock_guard lock(mutex);
        if (job || !area_image::fits(area)) return false;
    }
    if (writer.joinable()) writer.join(); // A writer that ended: nothing is left to wait for.
    auto time = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &time);
    if (!store::composeArea(layer, focus, area)) return false;
    std::lock_guard lock(mutex);
    job = Job{area, area_image::fileName(world, dimension, area, local)};
    result.reset();
    return true;
}
bool busy() {
    std::lock_guard lock(mutex);
    return job.has_value();
}
void frame(int playerDimension) {
    if (lastDimension && *lastDimension != playerDimension && busy()) drop();
    lastDimension = playerDimension;
    std::unique_lock lock(mutex);
    if (!job || writing) return;
    lock.unlock();
    auto composed = store::takeComposedArea();
    lock.lock();
    if (!job) return;
    if (!composed) {
        // The store dropped it (the world changed or its map was cleared).
        if (!store::areaProgress()) job.reset();
        return;
    }
    if (composed->pixels.empty()) {
        result = Result{Result::Kind::NoMemory};
        job.reset();
    } else if (!composed->recorded) {
        result = Result{Result::Kind::Empty};
        job.reset();
    } else {
        writing = true;
        auto name = job->fileName;
        lock.unlock();
        if (writer.joinable()) writer.join();
        writer = std::thread(write, std::move(composed->pixels), composed->area.width(), composed->area.height(), std::move(name));
    }
}
std::optional<Progress> progress() {
    {
        std::lock_guard lock(mutex);
        if (!job) return std::nullopt;
        if (writing) return Progress{0, 0, true};
    }
    auto composing = store::areaProgress();
    return Progress{composing ? composing->done : 0, composing ? composing->total : 0, false};
}
std::optional<Result> takeResult() {
    std::lock_guard lock(mutex);
    return std::exchange(result, std::nullopt);
}
std::filesystem::path folder() { return Runtime::instance().self().getModDir() / "map-images"; }
bool openFolder() {
    std::error_code error;
    auto root = folder();
    std::filesystem::create_directories(root, error);
    auto opened = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", root.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (opened <= 32) log("could not open " + root.string());
    return opened > 32;
}
}
