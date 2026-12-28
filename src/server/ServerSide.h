#pragma once
#include "server/Options.h"
class Level;
namespace lamium::server {
// Lamium's server side: answers what a client cannot know by itself, by
// reading only. It runs wherever the world is simulated: inside the client's
// DLL for single player and a hosted world, and in the DLL for dedicated
// servers (server/xmake.lua). It includes nothing from src/client.
// Offers nothing until Management.h has read the world's settings.
// `pausable`: a client's own world, which its player can pause.
void start(bool pausable);
void stop();
// The rest is for Management.h, on the server's thread only.
void newWorld(); // No player is there yet: offers nothing and forgets the last world's.
Options const& options();
void change(Options const& options);
// Tells each client that said hello when what it may use has changed: a
// setting, or the player became an operator or stopped being one.
void tellChanges(Level& level);
}
