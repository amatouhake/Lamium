// The entry of the DLL for dedicated servers; the client's DLL has its own
// (src/client/app/Runtime.cpp) and never compiles this folder.
#include "server/Management.h"
#include "server/Options.h"
#include "server/ServerSide.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"

namespace lamium::server {
class Main {
    ll::mod::NativeMod& mod = *ll::mod::NativeMod::current();
public:
    static Main& instance() { static Main value; return value; }
    ll::mod::NativeMod& getSelf() const { return mod; }
    ll::mod::NativeMod& self() const { return mod; }
    bool load() { return true; }
    bool enable() {
        start(closed()); // Until the config file is read, on the first tick.
        management::start(mod.getConfigDir() / "config.json");
        return true;
    }
    bool disable() {
        management::stop();
        stop();
        return true;
    }
};
}
LL_REGISTER_MOD(lamium::server::Main, lamium::server::Main::instance());
