#pragma once
#include <filesystem>

namespace lamium::server {
// Names a folder so that Windows takes paths of any length under it: a world's
// folder is deep already (180 characters under LeviLauncher).
inline std::filesystem::path longPath(std::filesystem::path const& path) {
    auto const whole = std::filesystem::absolute(path).lexically_normal().make_preferred().native();
    return whole.starts_with(L"\\\\") ? whole : L"\\\\?\\" + whole;
}
}
