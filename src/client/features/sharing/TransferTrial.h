#pragma once
#include <optional>
#include <string>

namespace lamium::sharing::trial {
void frame(); // file_transfer_trial builds only (L-506)
std::optional<std::string> takeMessage();
}
