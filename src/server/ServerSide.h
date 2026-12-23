#pragma once
#include "server/Options.h"
class Level;
namespace lamium::server {
// Lamium's server side: answers what a client cannot know by itself, by
// reading only. It runs wherever the world is simulated: inside the client's
// DLL for single player and a hosted world, and in the DLL for dedicated
// servers (server/xmake.lua). It includes nothing from src/client.
void start(Options const& options = {});
void stop();
// Management.h reads and changes them, on the server's thread only.
Options const& options();
void change(Options const& options);
// Tells each client that said hello when what it may use has changed: a
// setting, or the player became an operator or stopped being one.
void tellChanges(Level& level);
}
