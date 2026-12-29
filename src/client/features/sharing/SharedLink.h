#pragma once
#include "common/SharedSchematics.h"
#include "common/SharedShapes.h"
#include "common/SharedWaypoints.h"
#include "features/information/ServerSupport.h"
#include "features/sharing/SharedList.h"
#include <atomic>
#include <mutex>
#include <string_view>
namespace lamium::sharing {
// Keeps a SharedList in step with Lamium's server side. WaypointSession.h,
// ShapeSession.h and SchematicSession.h put it together with the player's own; the rest of the client asks there.
template <class Thing>
class SharedLink {
public:
    using List = SharedList<Thing>;
    SharedLink(std::uint32_t see, std::uint32_t change, std::uint32_t forget, std::chrono::milliseconds rest = {})
        : see(see), change(change), forgetForGood(forget), list(rest) {}
    void start() { running = true; }
    void stop() {
        running = false;
        leave();
    }
    void leave();
    // Once a frame, also under a screen: asks, sends and repeats.
    void frame();
    void receive(std::string_view bytes); // A reply's
    // Whether the server's can be seen, and changed, by this player.
    information::Support seeing() const;
    information::Support changing() const;
    information::Support forgetting() const; // Deleting for good
    bool complete() const;
    std::uint64_t revision() const;
    std::vector<typename List::Item> items() const;
    bool queue(common::SharedOp<Thing> op); // False: not taken, the server does not show the list
    std::vector<typename List::Ended> takeEnded();
private:
    std::uint32_t see, change, forgetForGood;
    std::atomic<bool> running{false};
    mutable std::mutex lock; // Guards the list: replies arrive outside the frame.
    List list;
    bool active = false; // The server side offers them, as of the last frame.
};
extern SharedLink<common::SharedWaypoint> waypoints;
extern SharedLink<common::SharedShape> shapes;
extern SharedLink<common::SharedSchematic> schematics;
void start();
void stop();
// An id for a new one, larger than those made before.
std::uint64_t newId();
}
