// The entry of the DLL for dedicated servers; the client's DLL has its own
// (src/client/app/Runtime.cpp) and never compiles this folder.
#include "server/Options.h"
#include "server/ServerSide.h"
#include "ll/api/Config.h"
#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/service/Bedrock.h"
#include "mc/server/commands/CommandOutput.h"
#include "mc/world/level/Level.h"

namespace lamium::server {
class Main {
    ll::mod::NativeMod& mod = *ll::mod::NativeMod::current();
    Options read;
    bool readable = true; // Off: config.json is never written over what its owner has to mend.
    ll::event::ListenerPtr ticks;
    int tick = 0;

    std::filesystem::path path() const { return mod.getConfigDir() / "config.json"; }
    // Puts the changed settings in force, tells the players and saves them.
    void apply(Options const& changed, CommandOutput& output, std::string const& said) {
        change(changed);
        if (auto level = ll::service::getLevel()) tellChanges(*level);
        mod.getLogger().info("{}", said);
        bool saved = false;
        if (readable) {
            try { saved = ll::config::saveConfig(options(), path()); } catch (...) {}
        }
        if (saved) return output.success("{}", said);
        output.success("{}, until the server stops: {}", said,
                       readable ? "config.json could not be written" : "config.json could not be read and is left as it is");
    }
    struct SeeParams { LamiumAccess who; };
    struct NumberParams { float number; };
    void registerCommand() {
        // Operators and the console.
        auto& command = ll::command::CommandRegistrar::getServerInstance().getOrCreateCommand(
            "lamium", "Shows and changes what Lamium Server offers", CommandPermissionLevel::GameDirectors);
        command.overload().execute([](CommandOrigin const&, CommandOutput& output) { output.success("{}", listed(options())); });
        command.overload<SeeParams>().text("containers").text("see").required("who").execute(
            [this](CommandOrigin const&, CommandOutput& output, SeeParams const& params) {
                auto changed = options();
                changed.containers.see = params.who;
                apply(changed, output, std::format("containers see: {}", accessName(params.who)));
            });
        command.overload<NumberParams>().text("containers").text("reach").required("number").execute(
            [this](CommandOrigin const&, CommandOutput& output, NumberParams const& params) {
                if (!reachRange.holds(params.number))
                    return output.error("The reach is {:g} to {:g} blocks", reachRange.low, reachRange.high);
                auto changed = options();
                changed.containers.reach = params.number;
                apply(changed, output, std::format("containers reach: {:g} blocks", params.number));
            });
        command.overload<NumberParams>().text("requests").required("number").execute(
            [this](CommandOrigin const&, CommandOutput& output, NumberParams const& params) {
                if (!requestRange.holds(params.number))
                    return output.error("The requests are {:g} to {:g} a second", requestRange.low, requestRange.high);
                auto changed = options();
                changed.requestsPerSecond = params.number;
                apply(changed, output, std::format("requests: {:g} a second for each player", params.number));
            });
    }
public:
    static Main& instance() { static Main value; return value; }
    ll::mod::NativeMod& getSelf() const { return mod; }
    ll::mod::NativeMod& self() const { return mod; }
    bool load() {
        try {
            // Writes the file when it is missing; false says that keys are to be added.
            Options found;
            bool const whole = ll::config::loadConfig(found, path());
            read = normalized(found);
            if (!whole) ll::config::saveConfig(read, path());
        } catch (std::exception const& error) {
            readable = false;
            read = closed();
            mod.getLogger().error("config.json could not be read, so no player is offered anything until it is mended: {}", error.what());
        }
        return true;
    }
    bool enable() {
        start(read);
        registerCommand();
        // Who is an operator changes in more than one way, so it is compared, once a second.
        ticks = ll::event::EventBus::getInstance().emplaceListener<ll::event::ServerLevelTickEvent>([this](auto&) {
            if (++tick % 20) return;
            if (auto level = ll::service::getLevel()) tellChanges(*level);
        });
        mod.getLogger().info("Lamium Server enabled\n{}", listed(options()));
        return true;
    }
    bool disable() {
        if (ticks) ll::event::EventBus::getInstance().removeListener(ticks);
        ticks.reset();
        read = options();
        stop();
        return true;
    }
};
}
LL_REGISTER_MOD(lamium::server::Main, lamium::server::Main::instance());
