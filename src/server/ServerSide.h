#pragma once
namespace lamium::server {
// Lamium's server side: answers what a client cannot know by itself, by
// reading only. It runs wherever the world is simulated: today inside the
// client's DLL for single player and a hosted world (server_companion build
// option), later in a DLL for dedicated servers. It includes nothing from
// src/client.
void start();
void stop();
}
