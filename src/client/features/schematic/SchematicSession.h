#pragma once
#include "features/schematic/SharedPlacements.h"
#include "features/schematic/Structure.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Schematic files and the current world's placements (BACKLOG L-93). Files
// live in mods/Lamium/schematics; placements follow the world like
// waypoints. Thread-safe: the screen changes placements, the world render
// reads snapshots.
namespace lamium::schematic::session {
void start();
void stop();
std::filesystem::path folder();

struct FileEntry {
    std::string relative; // forward slashes, inside the folder
    std::uintmax_t bytes = 0;
};
// Scans the folder (bounded); creates it when missing.
std::vector<FileEntry> files();
// Opens the folder in the system's file browser; false when that failed.
bool openFolder();
// Files larger than this ask before they are loaded: parsing and drawing
// them can stall the game. 16 MB since 2026-11-29: 7.5 MB files (about
// 140 thousand blocks) loaded without trouble and the question slowed
// browsing; large loads are logged with their time to set it again.
inline constexpr std::uintmax_t confirmFileBytes = 16ull * 1024 * 1024;
// The Files tab's list reads unloaded files for its size and block columns,
// one a frame, only up to this size: opening the tab must not read large
// files one after another.
inline constexpr std::uintmax_t listLoadBytes = 2ull * 1024 * 1024;
// Loaded once per file and modification time; null with `error` set on failure.
std::shared_ptr<Structure const> structure(std::string const& relative, std::string* error = nullptr);
// Only what is already loaded; never reads the disk.
std::shared_ptr<Structure const> loaded(std::string const& relative);
// Cached failures only; these queries never load a file.
std::string loadError(std::string const& relative);
struct Unreadable {
    std::uint64_t id = 0;
    std::string name, file, error;
};
std::vector<Unreadable> unreadable();

// The player's own placements and, where Lamium's server side offers them,
// the shared ones after them (isShared). A change of a shared one asks the
// server and shows meanwhile; how the player sees it is saved with their own.
PlacementSet current();
// Changes when the joined world changes (or the session stops), so view
// state such as the move target can be dropped without polling placements.
std::uint64_t generation();
// Applies a change to a copy, saves it and publishes it. False when the
// change declined (returned false) or saving failed.
bool change(std::function<bool(PlacementSet&)> const& mutation);
// Adds a placement of `relative` with its lower north-west corner at `feet`
// and selects it. False when the file cannot be loaded or saving failed.
bool place(std::string const& relative, Point feet, int dimension, std::string* error = nullptr);

// What the world render draws: placements with their loaded structures.
struct Shown {
    SavedPlacement placement; // Not visible either while its side of the list is switched off
    std::shared_ptr<Structure const> structure;
    bool switchedOn = true, sideShown = true; // The two reasons apart, for the maps' lists
};
struct Snapshot {
    std::uint64_t revision = 0; // changes with every placement change and world join
    int selected = -1;
    std::vector<Shown> placements;
};
Snapshot snapshot();

// ---- Shared placements (docs/SHARED-SCHEMATICS.md) ----
// Whether placements are shared here, so lists have both headings, and which side the player shows.
struct Sides {
    bool split = false, sharedShown = true, mineShown = true;
    bool shown(SavedPlacement const& p) const { return !split || (isShared(p) ? sharedShown : mineShown); }
    bool operator==(Sides const&) const = default;
};
Sides sides();
// Once a frame, also under a screen: applies what the server confirmed and carries the files.
void sharedFrame();
// Why this player can share nothing here, as a translation key; empty when they can or nothing is known yet.
std::string_view cannotShare();
bool canShare();
// Moves one of the player's own to the server, its file first. It leaves their
// own once the server has it; movedTo() then names it.
void share(std::uint64_t id);
bool sharing(std::uint64_t id); // On its way
std::optional<std::uint64_t> movedTo(std::uint64_t id);
// How much of a shared file has come, 0 to 100, while it is on its way; `id`'s own file while it is being shared.
std::optional<int> receiving(std::string const& file);
std::optional<int> sending(std::uint64_t id);
// Its place, turn and mirror stay as they are: a shared one's until the player
// unlocks it, from entering the world on.
bool locked(SavedPlacement const&);
void setLocked(std::uint64_t id, bool on);
// An own placement at the same place, its file in the schematics folder; done
// a moment later, takeCopied() then names it once.
void copyToMine(std::uint64_t id);
std::optional<std::uint64_t> takeCopied();
struct DeletedPlacement {
    std::uint64_t id = 0;
    SavedPlacement placement;
    std::string by; // Who deleted it
    int daysAgo = 0;
};
std::vector<DeletedPlacement> recentlyDeleted(); // The latest first
void restore(std::uint64_t id);
std::string_view cannotDeleteForGood();
bool canDeleteForGood();
void deleteForGood(std::uint64_t id);
// Why the last change was refused, as a translation key, once.
std::optional<std::string_view> takeSharedProblem();
}
