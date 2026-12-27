#include "server/TickTrace.h"
#ifdef LAMIUM_TICK_TRACE
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/server/ServerInstance.h"
#include "mc/server/ServerPerformanceData.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/Tick.h"
#include <algorithm>
#include <chrono>
#include <thread>

namespace lamium::server::tickTrace {
namespace {
// Every 5 s on the server's thread, side by side: ticks counted three ways,
// the game's own tick times, and ours around Level::$tick. From 30 s into a
// world every tick is held up by 20 ms, from 50 s by 80 ms, and from 70 s no
// more: a time that covers the level's work has to follow that.
using Clock = std::chrono::steady_clock;
using Ms = std::chrono::duration<double, std::milli>;
Level const* world = nullptr; // Compared only
Clock::time_point entered, since, lastEvent;
unsigned events = 0, calls = 0, lines = 0;
std::uint64_t firstTick = 0;
double spent = 0, longest = 0, held = 0, gap = 0;
ll::event::ListenerPtr listener;

auto& logger() { return ll::mod::NativeMod::current()->getLogger(); }
double ms(std::chrono::nanoseconds value) { return Ms(value).count(); }
void restart(Clock::time_point now, std::uint64_t tick) {
    since = now;
    firstTick = tick;
    events = calls = 0;
    spent = longest = held = gap = 0;
}
void report(Clock::time_point now, std::uint64_t tick, int load) {
    double const seconds = std::chrono::duration<double>(now - since).count();
    if (++lines > 400) return;
    logger().info("L-505 ticks: {:.0f} s in, held {} ms ({:.1f} measured); {:.2f} s: {} events, {} Level::tick, game tick +{}; "
                  "TPS {:.2f}, longest gap {:.1f} ms; Level::tick {:.2f} ms, max {:.2f}",
                  std::chrono::duration<double>(now - entered).count(), load, events ? held / events : 0, seconds, events, calls,
                  tick - firstTick, events / seconds, gap, calls ? spent / calls : 0, longest);
    auto server = ll::service::getServerInstance();
    auto const* data = server ? server->mServerPerformanceData.get() : nullptr;
    if (!data) return logger().info("L-505 game: no performance data (server instance {})", server ? "yes" : "no");
    auto rolling = [](char const* name, RollingAverageTracker const& tracker) {
        std::chrono::nanoseconds most{0}, sum{0};
        for (auto const& sample : tracker.mSampleBuffer) { most = std::max(most, *sample); sum += *sample; }
        logger().info("L-505 game {}: average {:.3f} ms, of its samples {:.3f}, max {:.3f}, index {}", name,
                      ms(*tracker.mSampleAverage), ms(sum) / 20, ms(most), tracker.mSampleBufferIdx);
    };
    rolling("level tick", *data->mServerLevelTickTime);
    rolling("script tick", *data->mServerScriptTickTime);
    // Their unit is not known: raw.
    auto second = [](char const* name, AverageTracker const& tracker) {
        logger().info("L-505 game {}: average {:.6f}, max {:.6f}, total {:.6f}, {} samples", name, tracker.mAverageOverLastSecond,
                      tracker.mMaximumOverLastSecond, tracker.mTotalOverLastSecond, tracker.mNumberOfSamplesInLastSecond);
    };
    second("main loop", *data->mServerMainLoopTime);
    second("update", *data->mServerUpdateTime);
    second("game tick", *data->mServerGameTickTime);
    second("network", *data->mServerNetworkHandlingTime);
}
void onTick(Level& level) noexcept {
    try {
        auto const now = Clock::now();
        std::uint64_t const tick = level.getCurrentServerTick().tickID;
        if (world != &level) {
            world = &level;
            entered = lastEvent = now;
            restart(now, tick);
        }
        double const age = std::chrono::duration<double>(now - entered).count();
        int const load = age < 30 ? 0 : age < 50 ? 20 : age < 70 ? 80 : 0;
        gap = std::max(gap, Ms(now - lastEvent).count());
        lastEvent = now;
        if (now - since >= std::chrono::seconds(5)) {
            report(now, tick, load);
            restart(now, tick);
        }
        ++events;
        if (load) {
            std::this_thread::sleep_for(std::chrono::milliseconds(load));
            held += Ms(Clock::now() - now).count();
        }
    } catch (std::exception const& error) {
        if (++lines <= 400) logger().warn("L-505 trace failed: {}", error.what());
    } catch (...) {}
}
}
LL_TYPE_INSTANCE_HOOK(TickTraceLevelTick, HookPriority::Highest, Level, &Level::$tick, void) {
    if (isClientSide()) return origin();
    auto const began = Clock::now();
    origin();
    double const took = Ms(Clock::now() - began).count();
    ++calls;
    spent += took;
    longest = std::max(longest, took);
}
void start() {
    if (listener) return;
    TickTraceLevelTick::hook();
    listener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>(
        [](ll::event::ServerLevelTickEvent& event) { onTick(event.level()); });
    logger().warn("L-505 tick diagnostics enabled: the world is slowed on purpose from 30 to 70 s after entering it");
}
void stop() {
    if (!listener) return;
    ll::event::EventBus::getInstance().removeListener(listener);
    listener.reset();
    TickTraceLevelTick::unhook();
    world = nullptr;
}
}
#else
namespace lamium::server::tickTrace { void start() {} void stop() {} }
#endif
