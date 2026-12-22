#pragma once
#include "server/Options.h"
namespace lamium::server {
// Lamium's server side: answers what a client cannot know by itself, by
// reading only. It runs wherever the world is simulated: inside the client's
// DLL for single player and a hosted world (server_companion build option),
// and in the DLL for dedicated servers (server/xmake.lua). It includes
// nothing from src/client.
void start(Options const& options = {});
void stop();
}
