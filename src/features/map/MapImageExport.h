#pragma once
#include "features/map/MapAreaImage.h"
#include "features/map/MapRegion.h"
#include <filesystem>
#include <optional>
#include <string>

// Saving an area of the world map as a PNG (BACKLOG L-462): the map store
// composes it on its worker, a writer thread here encodes and writes it to
// mods/Lamium/map-images/. Dropped on world exit and when the player changes
// dimension; the writer is joined then and on mod stop. Client thread only.
namespace lamium::map::image_export {
// With the World map store's start and stop: world exit drops what is being saved.
void start();
void stop();
// Starts saving `area` of the layer shown (its cave focus, if any). False
// when one is being saved, the area is too large, or no world is joined.
bool begin(MapLayer layer, std::optional<int> focus, area_image::Area area, int dimension, std::string const& world);
bool busy();
// Each frame with the player's dimension: a change drops what is being
// saved; a composed image goes to the writer.
void frame(int playerDimension);
struct Progress {
    int done = 0, total = 0; // Regions composed.
    bool writing = false;    // Encoding and writing the file.
};
std::optional<Progress> progress();
struct Result {
    enum class Kind { Saved, Empty, NoMemory, Failed } kind = Kind::Failed;
    std::string fileName; // Saved
};
// The last save's outcome, once.
std::optional<Result> takeResult();
std::filesystem::path folder();
bool openFolder();
}
