#include "common/ContentName.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

namespace lamium::common {
std::optional<std::string> contentName(std::string_view bytes) {
    std::string name(32, '\0');
    auto const status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),
                                   static_cast<ULONG>(bytes.size()), reinterpret_cast<PUCHAR>(name.data()), static_cast<ULONG>(name.size()));
    if (status < 0) return {};
    return name;
}
}
