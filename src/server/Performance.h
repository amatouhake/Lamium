#pragma once
#include "common/Messages.h"
#include <optional>
class Level;
namespace lamium::server::performance {
// How fast the world ticks (docs/SERVER.md "TPS and MSPT").
void start(bool pausable);
void stop();
void newWorld(); // The server's thread only, as read()
// Nothing until the world has ticked for a second.
std::optional<common::PerformanceReply> read(common::PerformanceRequest const& request);
// Every player's ping, as their connections measure it.
common::PingsReply pings(Level& level, common::PingsRequest const& request);
}
