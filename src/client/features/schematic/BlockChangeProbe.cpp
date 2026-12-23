#include "features/schematic/BlockChangeProbe.h"
#ifdef LAMIUM_BLOCK_CHANGE_PROBE
#include "app/Runtime.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/BlockSourceListener.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/dimension/Dimension.h"
#include <atomic>
#include <chrono>
#include <format>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace lamium::schematic::blockprobe {
namespace {
void log(std::string const& text) {
    try { Runtime::instance().self().getLogger().info("Block change probe: {}", text); } catch (...) {}
}
std::atomic<bool> listening{false};
std::thread::id frameThread;
std::mutex sampleMutex;
std::vector<std::string> samples; // the first few of a report
constexpr size_t sampleLimit = 12;
template <class Text>
void sample(Text&& text) noexcept {
    try {
        std::lock_guard lock(sampleMutex);
        if (samples.size() < sampleLimit) samples.push_back(text());
    } catch (...) {}
}

// One listener a block source: the player's own, and the dimension's.
struct Listener final : BlockSourceListener {
    char const* name;
    std::atomic<BlockSource*> attached{nullptr};
    std::atomic<std::uint64_t> blocks{0}, areas{0}, blockEntities{0}, brightness{0}, events{0}, entities{0}, created{0}, destroyed{0},
        offThread{0};
    explicit Listener(char const* name) : name(name) {}

    // Counts the call and says which thread it came on.
    char const* thread() {
        if (std::this_thread::get_id() == frameThread) return "frame thread";
        ++offThread;
        return "another thread";
    }
    void onSourceCreated(BlockSource&) override { ++created; }
    void onSourceDestroyed(BlockSource& source) override {
        ++destroyed;
        BlockSource* was = &source;
        attached.compare_exchange_strong(was, nullptr);
    }
    void onAreaChanged(BlockSource&, BlockPos const& min, BlockPos const& max) override {
        if (!listening) return;
        ++areas;
        auto const on = thread();
        sample([&] { return std::format("{}: area {} {} {} to {} {} {}, {}", name, min.x, min.y, min.z, max.x, max.y, max.z, on); });
    }
    void onBlockChanged(BlockSource&, BlockPos const& pos, uint layer, Block const& block, Block const& oldBlock, int updateFlags,
                        ActorBlockSyncMessage const*, BlockChangedEventTarget eventTarget, Actor* source) override {
        if (!listening) return;
        ++blocks;
        auto const on = thread();
        sample([&] {
            return std::format("{}: block {} {} {} layer {}: {} -> {}, flags {}, target {}, {}{}", name, pos.x, pos.y, pos.z, layer,
                               oldBlock.getTypeName(), block.getTypeName(), updateFlags, static_cast<int>(eventTarget),
                               source ? "by an actor, " : "", on);
        });
    }
    void onBrightnessChanged(BlockSource&, BlockPos const&) override {
        if (!listening) return;
        ++brightness;
        thread();
    }
    void onBlockEntityChanged(BlockSource&, BlockActor& entity) override {
        if (!listening) return;
        ++blockEntities;
        auto const on = thread();
        sample([&] {
            auto const& pos = entity.getPosition();
            return std::format("{}: block entity {} {} {}, {}", name, pos.x, pos.y, pos.z, on);
        });
    }
    void onEntityChanged(BlockSource&, Actor&) override {
        if (!listening) return;
        ++entities;
        thread();
    }
    void onBlockEvent(BlockSource&, int x, int y, int z, int b0, int b1) override {
        if (!listening) return;
        ++events;
        auto const on = thread();
        sample([&] { return std::format("{}: block event {} {} {}: {} {}, {}", name, x, y, z, b0, b1, on); });
    }
    void attach(BlockSource& source) {
        if (attached.load() == &source) return;
        attached = &source;
        try {
            source.addListener(*this);
            log(std::format("listening on the {} block source", name));
        } catch (...) {
            log(std::format("the {} block source took no listener", name));
        }
    }
    // The counts since the last report, if any.
    void report() {
        auto const b = blocks.exchange(0), a = areas.exchange(0), e = blockEntities.exchange(0), l = brightness.exchange(0),
                   v = events.exchange(0), n = entities.exchange(0), c = created.exchange(0), d = destroyed.exchange(0),
                   o = offThread.exchange(0);
        if (!(b || a || e || l || v || n || c || d)) return;
        log(std::format("{} source in 5 s: blocks {}, areas {}, block entities {}, brightness {}, block events {}, entities {}, "
                        "sources created {} destroyed {}; {} of them on another thread",
                        name, b, a, e, l, v, n, c, d, o));
    }
};
Listener playerListener{"player's"}, dimensionListener{"dimension's"};
std::chrono::steady_clock::time_point reported{};
} // namespace

void frame(BlockSource& region) {
    frameThread = std::this_thread::get_id();
    listening = true;
    playerListener.attach(region);
    try {
        BlockSource& main = region.getDimension().getBlockSourceFromMainChunkSource();
        if (&main == &region) {
            static bool told = false;
            if (!std::exchange(told, true)) log("the dimension's block source is the player's");
        } else dimensionListener.attach(main);
    } catch (...) {}
    auto const now = std::chrono::steady_clock::now();
    if (now - reported < std::chrono::seconds(5)) return;
    reported = now;
    std::vector<std::string> lines;
    {
        std::lock_guard lock(sampleMutex);
        lines.swap(samples);
    }
    playerListener.report();
    dimensionListener.report();
    for (auto const& line : lines) log("  " + line);
}
void stop() { listening = false; }
} // namespace lamium::schematic::blockprobe
#endif
