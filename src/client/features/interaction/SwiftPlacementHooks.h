#pragma once
namespace lamium::interaction::swiftPlacement {
// Installs the hooks that shorten the held placement delay and see a press
// go into a block of its kind (SwiftPlacement.h).
void start();
void stop();
// The switch is on and the capability available; safe off the client thread.
bool wanted();
}
