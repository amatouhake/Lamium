#pragma once
#include <filesystem>

namespace lamium::server::management {
// The settings' file and the /lamium command, wherever the world is
// simulated. A dedicated server names its own file, which is written at the
// start; a world a client hosts keeps its settings in its own folder, once
// one is changed, so they stay with the world.
void start(std::filesystem::path file = {});
void stop();
}
