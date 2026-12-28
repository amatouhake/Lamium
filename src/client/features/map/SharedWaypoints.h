#pragma once
#include "features/information/ServerSupport.h"
#include "features/map/SharedList.h"
namespace lamium::map::shared {
// Keeps SharedList in step with Lamium's server side. WaypointSession.h puts
// it together with the player's own waypoints; the rest of the client asks there.
void start();
void stop();
// Once a frame, also under a screen: asks, sends and repeats.
void frame();
// Whether the server's waypoints can be seen, and changed, by this player.
information::Support seeing();
information::Support changing();
information::Support forgetting(); // Deleting for good
bool complete();
std::uint64_t revision();
std::vector<SharedList::Item> items();
void queue(common::WaypointOp op);
bool busyWith(std::uint64_t id);
std::vector<SharedList::Ended> takeEnded();
// A random id for a new one.
std::uint64_t newId();
}
