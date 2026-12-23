#include "server/Management.h"
#include "server/Options.h"
#include "server/ServerSide.h"
#include "ll/api/Config.h"
#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/server/ServerStartedEvent.h"
#include "ll/api/event/server/ServerStoppingEvent.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/service/Bedrock.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/server/commands/CommandOutput.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/storage/LevelStorage.h"
#include <atomic>

namespace lamium::server::management {
// Outside the unnamed namespace: the loader reads their members' names.
struct SeeParams { LamiumAccess who; };
struct NumberParams { float number; };
namespace {
std::filesystem::path ownFile; // Empty: in the world's folder. Set before the listeners.
std::atomic<bool> running{false}, ready{false}; // Ready: this world's settings are read, its command is there.
// The server's thread only.
std::filesystem::path file;
bool readable = true; // Off: the file is never written over what its owner has to mend.
int tick = 0;
ll::event::ListenerPtr started, stopping, ticks;

auto& logger() { return ll::mod::NativeMod::current()->getLogger(); }

void read(Level& level) {
    file = ownFile;
    readable = true;
    Options found;
    try {
        if (file.empty()) {
            auto const folder = std::filesystem::u8path(level.getLevelStorage().getFullPath().value);
            if (!folder.empty() && std::filesystem::is_directory(folder)) file = folder / "lamium" / "server.json";
            if (file.empty() || !std::filesystem::exists(file)) return change(found);
        }
        // Writes a missing file; false says that keys are to be added.
        bool const whole = ll::config::loadConfig(found, file);
        found = normalized(found);
        if (!whole) ll::config::saveConfig(found, file);
        change(found);
    } catch (std::exception const& error) {
        readable = false;
        change(closed());
        logger().error("{} could not be read, so no player is offered anything until it is mended: {}",
                       file.filename().string(), error.what());
    }
}
// Puts the changed settings in force, tells the players and saves them.
void apply(Options const& changed, CommandOutput& output, std::string const& said) {
    change(changed);
    if (auto level = ll::service::getLevel()) tellChanges(*level);
    logger().info("{}", said);
    bool saved = false;
    if (readable && !file.empty()) {
        try { saved = ll::config::saveConfig(options(), file); } catch (...) {}
    }
    if (saved) return output.success("{}", said);
    output.success("{}, until the server stops: {}", said,
                   readable ? "the settings could not be saved" : "their file could not be read and is left as it is");
}
// The overloads outlive a stop of Lamium in the same world.
bool stopped(CommandOutput& output) {
    if (running) return false;
    output.error("Lamium's server side is off");
    return true;
}
void registerCommand() {
    // Operators and the console; no cheats needed.
    auto& command = ll::command::CommandRegistrar::getServerInstance().getOrCreateCommand(
        "lamium", "Shows and changes what Lamium's server side offers", CommandPermissionLevel::GameDirectors);
    command.overload().execute([](CommandOrigin const&, CommandOutput& output) {
        if (!stopped(output)) output.success("{}", listed(options()));
    });
    command.overload<SeeParams>().text("containers").text("see").required("who").execute(
        [](CommandOrigin const&, CommandOutput& output, SeeParams const& params) {
            if (stopped(output)) return;
            auto changed = options();
            changed.containers.see = params.who;
            apply(changed, output, std::format("containers see: {}", accessName(params.who)));
        });
    command.overload<NumberParams>().text("containers").text("reach").required("number").execute(
        [](CommandOrigin const&, CommandOutput& output, NumberParams const& params) {
            if (stopped(output)) return;
            if (!reachRange.holds(params.number))
                return output.error("The reach is {:g} to {:g} blocks", reachRange.low, reachRange.high);
            auto changed = options();
            changed.containers.reach = params.number;
            apply(changed, output, std::format("containers reach: {:g} blocks", params.number));
        });
    command.overload<NumberParams>().text("requests").required("number").execute(
        [](CommandOrigin const&, CommandOutput& output, NumberParams const& params) {
            if (stopped(output)) return;
            if (!requestRange.holds(params.number))
                return output.error("The requests are {:g} to {:g} a second", requestRange.low, requestRange.high);
            auto changed = options();
            changed.requestsPerSecond = params.number;
            apply(changed, output, std::format("requests: {:g} a second for each player", params.number));
        });
}
// Once per world, on its server's thread.
void prepare(Level& level) noexcept {
    if (!running || ready.exchange(true)) return;
    try {
        read(level);
        logger().info("Lamium's server side is ready\n{}", listed(options()));
        registerCommand();
    } catch (std::exception const& error) {
        try { logger().error("The server side's settings could not be prepared: {}", error.what()); } catch (...) {}
    } catch (...) {}
}
}
void start(std::filesystem::path own) {
    if (running.exchange(true)) return;
    ownFile = std::move(own);
    ready = false;
    auto& bus = ll::event::EventBus::getInstance();
    started = bus.emplaceListener<ll::event::ServerStartedEvent>([](auto&) {
        ready = false;
        if (auto level = ll::service::getLevel()) prepare(*level);
    });
    // The next world starts from its own settings, never from this one's.
    stopping = bus.emplaceListener<ll::event::ServerStoppingEvent>([](auto&) { ready = false; change({}); });
    // Also where a server runs already when Lamium is enabled. Who is an
    // operator changes in more than one way, so it is compared, once a second.
    ticks = bus.emplaceListener<ll::event::ServerLevelTickEvent>([](ll::event::ServerLevelTickEvent& event) {
        prepare(event.level());
        if (++tick % 20 == 0) tellChanges(event.level());
    });
}
void stop() {
    running = false;
    auto& bus = ll::event::EventBus::getInstance();
    for (auto* listener : {&started, &stopping, &ticks}) {
        if (*listener) bus.removeListener(*listener);
        listener->reset();
    }
}
}
