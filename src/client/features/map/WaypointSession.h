#pragma once
#include "features/map/Waypoints.h"
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
class IClientInstance;
namespace lamium::map::waypoints {
// The current world's waypoints (BACKLOG L-60 step 5). Loaded when a world
// is joined: a local world keeps them in its own Lamium folder, a server per
// address and port in Lamium's config folder; anything else keeps them for
// the session only. Reads return copies.
void start();
void stop();
// The player's own and, where Lamium's server side offers them, the server's
// shared ones (isShared), the player's own changes to those in them already.
WaypointSet current();
// Persists first and publishes only on success; the new waypoint's session
// id, or 0 when saving failed. `rememberKind`: the add prompt keeps its
// normal/temporary choice for next time.
std::uint64_t add(Waypoint waypoint, bool rememberKind = false);
// Applies a change to a copy, saves it and publishes it. False when the
// change declined (returned false) or saving failed. Waypoints it adds get
// session ids.
// A shared one's change goes to the server and shows meanwhile; what the
// server refuses comes back with takeSharedProblem().
bool change(std::function<bool(WaypointSet&)> const& mutation);
// ---- Shared waypoints (docs/SERVER.md) ----
// Once a frame, also under a screen: applies what the server confirmed.
void sharedFrame();
// Why this player can share nothing here, as a translation key; empty when they can or nothing is known yet.
std::string_view cannotShare();
bool canShare();
// Moves one of the player's own to the server. It leaves their own once the
// server has it; movedTo() then names it.
bool share(std::uint64_t id);
std::optional<std::uint64_t> movedTo(std::uint64_t id);
// The new own waypoint's id, 0 when saving failed.
std::uint64_t copyToMine(std::uint64_t sharedId);
struct DeletedWaypoint {
    Waypoint waypoint; // `by`: who deleted it
    int daysAgo = 0;
};
std::vector<DeletedWaypoint> recentlyDeleted(); // The latest first
void restore(std::uint64_t id);
// Why this player can delete nothing for good, as a translation key; empty when they can or nothing is known yet.
std::string_view cannotDeleteForGood();
bool canDeleteForGood();
void deleteForGood(std::uint64_t id);
// Why the last change was refused, as a translation key, once.
std::optional<std::string_view> takeSharedProblem();
// Called every frame from the world render: notices the local player's
// death and remembers where. Saved later from frame(), never here.
void watchDeath(IClientInstance&);
// Called every play frame on the client thread: saves a pending death point.
// A death becomes a waypoint named `name`, temporary or normal (L-328); a
// death point from an older file is turned into one the same way.
void frame(bool recordDeath, bool temporary, std::string const& name);
// Called every play frame with the player's body (not FreeCamera's view):
// removes the temporary waypoints reached (L-261), hides the shared ones
// (L-502) and returns them.
std::vector<Reached> arrive(int dimension, double x, double y, double z, double distance);
// The joined world, for the world map's saved regions: `world` changes with
// every join; `mapFolder` is the world's Lamium folder "map" (local) or a
// per-server folder in the config, none when kept for the session only.
struct Place {
    unsigned world = 0;
    bool active = false;
    std::optional<std::filesystem::path> mapFolder;
    // Schematic placements (L-93) live beside the waypoints, same rules.
    std::optional<std::filesystem::path> schematicFile;
    // The death-time inventory layout (L-109), same rules.
    std::optional<std::filesystem::path> deathLayoutFile;
    // The shapes (L-356), same rules.
    std::optional<std::filesystem::path> shapeFile;
    // The hand-filled wanted items of the recipes (L-359), same rules.
    std::optional<std::filesystem::path> wantedFile;
    // The stores and ender chest counted for the plan, same rules; for a server its own file, never
    // one shared by every server.
    std::optional<std::filesystem::path> placesFile;
    unsigned joins = 0; // Unlike `world` it stays when other data is merged into this world's.
};
Place place();
}
