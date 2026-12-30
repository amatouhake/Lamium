#include "server/Management.h"
#include "server/Options.h"
#include "server/ServerSide.h"
#include "server/SharedKeeper.h"
#include "server/SharedMapKeeper.h"
#include "server/WorldFolder.h"
#include "common/AtomicFile.h"
#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/server/ServerStartedEvent.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/reflection/Deserialization.h"
#include "ll/api/reflection/Serialization.h"
#include "ll/api/service/Bedrock.h"
#include "mc/server/commands/CommandOutput.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/level/Level.h"
#include <nlohmann/json.hpp>
#include <atomic>
#include <fstream>
#include <iterator>
#include <stdexcept>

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
ll::event::ListenerPtr started, ticks;

auto& logger() { return ll::mod::NativeMod::current()->getLogger(); }

using Json = nlohmann::ordered_json;
std::string textOf(Options const& options) { return ll::reflection::serialize<Json>(options).value().dump(4); }
void save(Options const& options) { writeFileReplacing(file, textOf(options), "the server side's settings"); }
// Throws on anything but a whole file: an empty or locked one must never pass for the defaults.
Options load() {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("the file could not be opened");
    std::string const text{std::istreambuf_iterator<char>(in), {}};
    if (in.bad()) throw std::runtime_error("the file could not be read to its end");
    if (text.empty()) throw std::runtime_error("the file is empty");
    // A key the file lacks has its default.
    auto data = ll::reflection::serialize<Json>(Options{}).value();
    data.merge_patch(Json::parse(text, nullptr, true, true));
    Options found;
    ll::reflection::deserialize(found, data).value();
    return normalized(found);
}
void read(Level& level) {
    file = ownFile;
    readable = true;
    try {
        if (file.empty()) {
            if (auto const folder = lamiumFolder(level); !folder.empty()) file = folder / "server.json";
            else logger().warn("The world's folder was not found: the server side's settings start at their defaults");
        }
        if (!file.empty() && std::filesystem::exists(file)) return change(load());
        change({});
        if (ownFile.empty()) return;
    } catch (std::exception const& error) {
        readable = false;
        change(closed());
        return logger().error("{} could not be read, so no player is offered anything until it is mended: {}",
                              file.filename().string(), error.what());
    }
    try { save(options()); } catch (std::exception const& error) {
        logger().warn("{} could not be written: {}", file.filename().string(), error.what());
    }
}
// Puts the changed settings in force, tells the players and saves them.
void apply(Options const& changed, CommandOutput& output, std::string const& said) {
    change(changed);
    if (auto level = ll::service::getLevel()) tellChanges(*level);
    logger().info("{}", said);
    bool saved = false;
    if (readable && !file.empty()) {
        try {
            save(options());
            saved = true;
        } catch (std::exception const& error) { logger().warn("The settings could not be saved: {}", error.what()); }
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
    // A setting without a value shows the one it has.
    command.overload().text("containers").text("see").execute([](CommandOrigin const&, CommandOutput& output) {
        if (!stopped(output)) output.success("{}", seeLine(options()));
    });
    command.overload().text("containers").text("reach").execute([](CommandOrigin const&, CommandOutput& output) {
        if (!stopped(output)) output.success("{}", reachLine(options()));
    });
    command.overload().text("performance").text("see").execute([](CommandOrigin const&, CommandOutput& output) {
        if (!stopped(output)) output.success("{}", performanceLine(options()));
    });
    command.overload().text("ping").text("see").execute([](CommandOrigin const&, CommandOutput& output) {
        if (!stopped(output)) output.success("{}", pingLine(options()));
    });
    for (auto const& setting : sharedSettings) {
        command.overload().text(setting.kind).text(setting.right).execute([&setting](CommandOrigin const&, CommandOutput& output) {
            if (!stopped(output)) output.success("{}", sharedLine(setting, options()));
        });
        command.overload<SeeParams>().text(setting.kind).text(setting.right).required("who").execute(
            [&setting](CommandOrigin const&, CommandOutput& output, SeeParams const& params) {
                if (stopped(output)) return;
                auto changed = options();
                setting.access(changed) = params.who;
                apply(changed, output, std::format("{} {}: {}", setting.kind, setting.right, accessName(params.who)));
            });
    }
    command.overload().text("requests").execute([](CommandOrigin const&, CommandOutput& output) {
        if (!stopped(output)) output.success("{}", requestsLine(options()));
    });
    command.overload<SeeParams>().text("containers").text("see").required("who").execute(
        [](CommandOrigin const&, CommandOutput& output, SeeParams const& params) {
            if (stopped(output)) return;
            auto changed = options();
            changed.containers.see = params.who;
            apply(changed, output, std::format("containers see: {}", accessName(params.who)));
        });
    command.overload<SeeParams>().text("performance").text("see").required("who").execute(
        [](CommandOrigin const&, CommandOutput& output, SeeParams const& params) {
            if (stopped(output)) return;
            auto changed = options();
            changed.performance.see = params.who;
            apply(changed, output, std::format("performance see: {}", accessName(params.who)));
        });
    command.overload<SeeParams>().text("ping").text("see").required("who").execute(
        [](CommandOrigin const&, CommandOutput& output, SeeParams const& params) {
            if (stopped(output)) return;
            auto changed = options();
            changed.ping.see = params.who;
            apply(changed, output, std::format("ping see: {}", accessName(params.who)));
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
        shared::load(level);
        map::load(level);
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
    // The next world starts from its own settings, never from the last one's.
    started = bus.emplaceListener<ll::event::ServerStartedEvent>([](auto&) {
        newWorld();
        ready = false;
        if (auto level = ll::service::getLevel()) prepare(*level);
    });
    // Also where a server runs already when Lamium is enabled. Who is an
    // operator changes in more than one way, so it is compared, once a second.
    ticks = bus.emplaceListener<ll::event::ServerLevelTickEvent>([](ll::event::ServerLevelTickEvent& event) {
        prepare(event.level());
        if (++tick % 20 != 0) return;
        tellChanges(event.level());
        shared::tick<common::SharedWaypoint>(event.level(), [](Player& other) { return sees(options().waypoints, other.isOperator()); });
        shared::tick<common::SharedShape>(event.level(), [](Player& other) { return sees(options().shapes, other.isOperator()); });
        shared::tick<common::SharedSchematic>(event.level(), [](Player& other) { return sees(options().schematics, other.isOperator()); });
        map::tick(event.level(), [](Player& other) { return sees(options().map, other.isOperator()); });
        if (tick % 600 == 0) shared::sweepFiles();
    });
}
void stop() {
    running = false;
    auto& bus = ll::event::EventBus::getInstance();
    for (auto* listener : {&started, &ticks}) {
        if (*listener) bus.removeListener(*listener);
        listener->reset();
    }
}
}
