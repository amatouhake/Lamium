#include "server/WorldFolder.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/storage/LevelStorage.h"
namespace lamium::server {
std::filesystem::path lamiumFolder(Level& level) {
    std::string const& name = level.getLevelStorage().getFullPath().value; // UTF-8
    std::filesystem::path const folder{std::u8string(name.begin(), name.end())};
    std::error_code ignored;
    return !folder.empty() && std::filesystem::is_directory(folder, ignored) ? folder / "lamium" : std::filesystem::path{};
}
}
