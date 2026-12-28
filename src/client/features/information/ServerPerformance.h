#pragma once
#include "common/Messages.h"
#include <optional>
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
}
