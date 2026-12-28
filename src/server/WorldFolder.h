#pragma once
#include <filesystem>
class Level;
namespace lamium::server {
// Where Lamium keeps what belongs to this world, `lamium` in the world's own
// folder; empty when that is not found. Not made here.
std::filesystem::path lamiumFolder(Level& level);
}
