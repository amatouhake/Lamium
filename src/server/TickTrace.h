#pragma once
namespace lamium::server::tickTrace {
// L-505, `tick_trace` builds only: whether the game's own tick times can be read.
void start();
void stop();
}
