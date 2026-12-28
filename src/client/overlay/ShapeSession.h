#pragma once
#include "overlay/ShapeCollection.h"
#include "overlay/ShapeStore.h"
#include "overlay/SharedShapes.h"
#include <optional>
#include <string_view>

namespace lamium::overlay::shapes {
// UI-facing value snapshots never expose render geometry or game pointers.
// The player's own and, where Lamium's server side offers them, the shared ones
// (isShared, docs/SHARED-SHAPES.md). Changing a shared one asks the server and
// shows meanwhile; whether it shows stays with the player.
struct Summary {
    ShapeId id;
    ShapeDefinition definition;
    std::string by{};      // Of a shared one: who changed it last
    bool tooLarge = false; // Of a shared one: past the lines this client draws
};
std::vector<Summary> list();
std::optional<ShapeDefinition> find(ShapeId);
ShapeId add(ShapeDefinition);
void edit(ShapeId, ShapeDefinition);
void setVisible(ShapeId, bool);
void rename(ShapeId, std::string);
void remove(ShapeId);
void clear();
// ---- Shared shapes ----
// Whether shapes are shared here, so lists have both headings, and which side the player shows.
struct Sides {
    bool split = false, sharedShown = true, mineShown = true;
    bool shown(ShapeId id) const { return !split || (isShared(id) ? sharedShown : mineShown); }
};
Sides sides();
// Once a frame, also under a screen: applies what the server confirmed.
void sharedFrame();
// Why this player can share nothing here, as a translation key; empty when they can or nothing is known yet.
std::string_view cannotShare();
bool canShare();
// Moves one of the player's own to the server. It leaves their own once the server
// has it; movedTo() then names it. False for one that follows or is past the limits.
bool share(ShapeId);
std::optional<ShapeId> movedTo(ShapeId);
ShapeId copyToMine(ShapeId); // Throws as add() does.
struct DeletedShape {
    ShapeId id;
    ShapeDefinition definition;
    std::string by; // Who deleted it
    int daysAgo = 0;
};
std::vector<DeletedShape> recentlyDeleted(); // The latest first
void restore(ShapeId);
std::string_view cannotDeleteForGood();
bool canDeleteForGood();
void deleteForGood(ShapeId);
// Why the last change was refused, as a translation key, once.
std::optional<std::string_view> takeSharedProblem();
// Several shapes in one save (L-190); ids that are gone are skipped.
void setVisible(std::vector<ShapeId> const&, bool);
void remove(std::vector<ShapeId> const&);
// The shapes of a dimension seen from above (the maps, L-139), each box
// computed when its shape changes and kept until then; a shared one that is
// not drawn yet, or too large to be, has a rough one.
struct Footprint {
    ShapeId id;
    std::string name;
    ShapeColor color;
    bool visible;
    ShapeFootprint area;
    bool round = false; // roundFromAbove
    bool sideShown = true; // Off: its side is switched off (Sides)
    std::string by{};
};
std::vector<Footprint> footprints(int dimension);
// Where the player's feet last were in a dimension this session (L-311).
std::optional<Cell> lastFeet(int dimension);
// Previews a definition that is not yet part of the collection; nullopt ends it.
void setDraft(std::optional<ShapeDefinition>);
enum class Storage { Session, Saved, LoadFailed };
Storage storage();
}
