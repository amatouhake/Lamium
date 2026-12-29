#pragma once
#include "common/SharedMap.h"
#include <functional>
class Level;
class Player;
namespace lamium::server::map {
// The world's shared map (SharedMap.h), in `lamium/shared/map` in its folder,
// with a thread that lists and writes the files. Offered once they are listed.
void start();
void stop(); // Saves what is not saved yet.
void newWorld();
// Once per world, on the server's thread.
void load(Level& level);
bool ready();
// Once a second: tells those who asked for the list which regions changed.
void tick(Level& level, std::function<bool(Player&)> const& maySee);
// Answers one request of a player who may see the map.
void answer(Player& player, common::MapRequest const& request, bool mayChange);
}
