#pragma once
#include "common/SharedSchematics.h"
#include "common/SharedShapes.h"
#include "common/SharedWaypoints.h"
#include <functional>
class Level;
class Player;
namespace lamium::server::shared {
// What the world's players share: each kind kept in a file of its own in
// `lamium/shared` in the world's folder, told to every client that asked for it.
void start();
void stop(); // Saves what is not saved yet.
void newWorld();
// Once per world, on the server's thread. A kind whose file cannot be read is not offered here.
void load(Level& level);
template <class Thing>
bool ready();
// Whether a player may still see a kind.
using Sees = std::function<bool(Player&)>;
// Once a second: takes out what is over and tells it, and saves edits, which
// come many at a time while a name is typed.
template <class Thing>
void tick(Level& level, Sees const& maySee);
struct Rights { bool change = false, forget = false; }; // forget: delete for good
// Answers one request of a player who may see the kind.
template <class Thing>
void answer(Player& player, common::SharedRequest<Thing> const& request, Rights rights, Sees const& maySee);
// The files the schematics stand for, in `lamium/shared/schematics`: a part put or asked for.
common::FileReply file(Player& player, common::FileRequest const& request);
void sweepFiles(); // Deletes those no placement stands for any more, deleted ones included.
}
