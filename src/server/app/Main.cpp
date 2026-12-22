// The entry of the DLL for dedicated servers; the client's DLL has its own
// (src/client/app/Runtime.cpp) and never compiles this folder.
#include "server/Options.h"
#include "server/ServerSide.h"
#include "ll/api/Config.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"

namespace lamium::server {
class Main {
    ll::mod::NativeMod& mod = *ll::mod::NativeMod::current();
    Options options;
public:
    static Main& instance() { static Main value; return value; }
    ll::mod::NativeMod& getSelf() const { return mod; }
    ll::mod::NativeMod& self() const { return mod; }
    bool load() {
        auto const path = mod.getConfigDir() / "config.json";
        try {
            // Writes the file when it is missing, and adds keys it lacks.
            Options read;
            ll::config::loadConfig(read, path);
            options = normalized(read);
        } catch (std::exception const& error) {
            // The file is left as it is, for its owner to mend.
            mod.getLogger().error("config.json could not be read, defaults are used: {}", error.what());
            options = {};
        }
        return true;
    }
    bool enable() {
        start(options);
        mod.getLogger().info("Lamium Server enabled: container contents {}, reach {} blocks, {} requests a second per player",
                             options.containerContents ? "on" : "off", options.containerReach, options.requestsPerSecond);
        return true;
    }
    bool disable() { stop(); return true; }
};
}
LL_REGISTER_MOD(lamium::server::Main, lamium::server::Main::instance());
