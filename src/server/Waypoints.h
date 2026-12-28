#pragma once
#include "common/SharedWaypoints.h"
#include <functional>
class Level;
class Player;
namespace lamium::server::waypoints {
// The world's shared waypoints: kept in `lamium/shared/waypoints.json` in its
// folder, told to every client that asked for the list.
void start();
void stop(); // Saves what is not saved yet.
void newWorld();
// Once per world, on the server's thread. False: nothing is offered here.
bool load(Level& level);
bool ready();
// Whether a player may still see them.
using Sees = std::function<bool(Player&)>;
// Once a second: takes out what is over and tells it, and saves edits, which
// come many at a time while a name is typed.
void tick(Level& level, Sees const& maySee);
struct Rights { bool change = false, forget = false; }; // forget: delete for good
// Answers one request of a player who may see them.
void answer(Player& player, common::WaypointRequest const& request, Rights rights, Sees const& maySee);
}
