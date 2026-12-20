#pragma once
namespace lamium::interaction::swiftPlacement {
// Installs the GameMode continueBuildBlock hook that shortens the held
// placement delay (SwiftPlacement.h).
void start();
void stop();
// The switch is on and the capability available; safe off the client thread.
bool wanted();
}
