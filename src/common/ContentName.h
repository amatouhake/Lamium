#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace lamium::common {
// The SHA-256 of a file's bytes, 32 bytes: what a shared file is called, so the
// same one is kept and sent once and a changed one never passes for it.
std::optional<std::string> contentName(std::string_view bytes);
}
