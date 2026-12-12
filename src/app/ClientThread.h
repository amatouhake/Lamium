#pragma once

namespace lamium {
// In a local world the integrated server calls many of the same game
// functions on its own thread for its copy of the player (L-406). A hook that
// acts for the client checks onClientThread() and leaves the server's calls
// to vanilla. Runtime::enable() takes the id through the client thread
// executor; until that task has run, no thread counts as the client's.
void captureClientThread();
bool onClientThread() noexcept;
}
