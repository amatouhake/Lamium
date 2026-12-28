#pragma once
#include "features/schematic/Structure.h"
#include <filesystem>
#include <memory>
#include <string>

// The files of shared schematics on this computer (docs/SHARED-SCHEMATICS.md):
// packed, named by their content, in a folder of their own so the Files tab
// does not list them. They come from other players: checked against their
// name, unpacked and read within limits. All of this reads and writes the disk, so it
// runs off the frame, one call at a time (SchematicSession.cpp).
namespace lamium::schematic::shared_files {
struct Result {
    bool absent = false; // Not here yet, to be asked of the server
    std::shared_ptr<Structure const> structure;
    std::size_t memory = 0; // What the structure keeps
    std::string error;
};
Result read(std::string const& name);
// Keeps what was received, then reads it.
Result keep(std::string const& name, std::string const& packed);
struct Packed {
    std::string name, bytes;
    std::shared_ptr<Structure const> structure;
    std::size_t memory = 0;
    std::string error;
    bool tooLarge = false;
};
// Packs one of the player's own files for sharing and keeps it here too.
Packed pack(std::filesystem::path const& file);
// Writes a shared one into the schematics folder as `fileName`, or beside
// another file of that name; the path relative to it, empty when that failed.
std::string copyOut(std::string const& name, std::string const& fileName, std::filesystem::path const& folder);
}
