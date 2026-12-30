#pragma once
#include "common/Messages.h"
#include <optional>
#include <vector>
namespace lamium::information::serverPerformance {
// How fast the server ticks, as Lamium's server side says (docs/SERVER.md).
enum class State { Unavailable, Waiting, Values, NoAnswer };
struct View {
    State state = State::Unavailable;
    common::PerformanceReply values;
};
void start();
void stop();
// Asks when needed. Call each frame a line shows it.
View read();
// The ping of each player the server side told of, by the player's id; empty
// without it. Asks when needed, too.
std::vector<common::PlayerPing> pings();
}
