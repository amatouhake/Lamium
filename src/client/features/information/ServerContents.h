#pragma once
#include "common/Messages.h"
#include <string>
#include <vector>
namespace lamium::information::serverContents {
// What a container holds, as Lamium's server side reads it (docs/SERVER.md).
// Without the server_companion build option, or on a server without it,
// nothing is sent and the state says so.
enum class State { NoServer, Waiting, Contents, LootNotMade, Unavailable };
struct Filled {
    int slot = 0, count = 0;
    std::string icon; // Binary NBT, for schematic::items::iconStack
};
struct View {
    State state = State::NoServer;
    int slots = 0;
    std::vector<Filled> items; // In slot order
};
void start();
void stop();
// Once a frame of play: introduces the client to the server side.
void frame();
// What this container holds; asks when needed. Call each frame it is looked into.
View look(common::BlockAt const& block);
// Whether the last answer says these two are the halves of one large chest.
bool oneChest(common::BlockAt const& a, common::BlockAt const& b);
}
