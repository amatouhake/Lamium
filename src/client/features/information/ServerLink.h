#pragma once
#include "features/information/ServerSupport.h"
#include <cstdint>
namespace lamium::information::serverLink {
// Introduces the client to Lamium's server side and keeps what it offers here.
void start();
void stop();
// Once a frame of play.
void frame();
// Whether this feature (common::...Feature) works in the world the player is in.
Support support(std::uint32_t feature, bool inWorld);
}
