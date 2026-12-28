#pragma once
#include "common/Shared.h"
#include "common/Transfer.h"

namespace lamium::common {
// Schematic placements kept on the server for everyone there
// (docs/SHARED-SCHEMATICS.md): where a file stands, not the file, which goes
// by itself in parts under the name of its content.
inline constexpr std::size_t maxSchematicName = 64, maxSchematicFileName = 128;
inline constexpr int schematicHeightLimit = 4096, schematicSizeLimit = 65536;
struct SharedSchematic {
    static constexpr std::size_t most = 64, mostDeleted = 100;
    static constexpr std::size_t mostBytes = 2 + maxSchematicName + 2 + maxFileName + 2 + maxSchematicFileName + 4 + 4 + 12 + 1 + 1 + 12;
    std::string name;
    std::string file;       // The packed file's content name
    std::string fileName;   // What the player who shared it called it, without the ending
    std::uint32_t bytes = 0; // Packed
    int dimension = 0, x = 0, y = 0, z = 0;
    std::uint8_t rotation = 0, mirror = 0; // Quarter turns; none, X, Z
    int sizeX = 1, sizeY = 1, sizeZ = 1;   // Unturned, for the maps before the file is here
    bool operator==(SharedSchematic const&) const = default;
};
// Whether a text may name a file on any player's Windows: "Copy to mine" writes one.
inline bool plainFileName(std::string_view text) {
    if (text.empty() || text.size() > maxSchematicFileName || !plainText(text) || text.find_first_of("<>:\"/\\|?*") != std::string_view::npos
        || text.front() == '.' || text.front() == ' ' || text.back() == '.' || text.back() == ' ') return false;
    std::string stem(text.substr(0, text.find('.')));
    for (auto& c : stem) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    while (stem.ends_with(' ')) stem.pop_back();
    bool const numbered = stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT"));
    return !numbered && stem != "CON" && stem != "PRN" && stem != "AUX" && stem != "NUL";
}
inline std::string fittedFileName(std::string_view text) {
    std::string out;
    for (char c : plainPart(text, maxSchematicFileName)) out += std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos ? '_' : c;
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    return plainFileName(out) ? out : "schematic";
}
// A content name as text, for files and documents.
inline std::string hexName(std::string_view name) {
    std::string out;
    for (char c : name) {
        auto const byte = static_cast<unsigned char>(c);
        out += "0123456789abcdef"[byte >> 4];
        out += "0123456789abcdef"[byte & 15];
    }
    return out;
}
inline std::optional<std::string> nameFromHex(std::string_view hex) {
    if (hex.size() != 2 * maxFileName) return std::nullopt;
    auto const digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    std::string out;
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        int const high = digit(hex[i]), low = digit(hex[i + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        out += static_cast<char>(high * 16 + low);
    }
    return out;
}
inline bool sound(SharedSchematic const& s) {
    auto const size = [](int value) { return value >= 1 && value <= schematicSizeLimit; };
    return !s.name.empty() && s.name.size() <= maxSchematicName && plainText(s.name) && s.name.find_first_not_of(' ') != std::string::npos
        && s.file.size() == maxFileName && plainFileName(s.fileName) && s.bytes > 0 && s.bytes <= maxFile && s.dimension >= 0
        && std::abs(static_cast<long long>(s.x)) <= sharedCoordinateLimit && std::abs(static_cast<long long>(s.z)) <= sharedCoordinateLimit
        && std::abs(static_cast<long long>(s.y)) <= schematicHeightLimit && s.rotation <= 3 && s.mirror <= 2
        && size(s.sizeX) && size(s.sizeY) && size(s.sizeZ);
}
inline void putThing(WireWriter& out, SharedSchematic const& s) {
    out.text(s.name, maxSchematicName);
    out.text(s.file, maxFileName);
    out.text(s.fileName, maxSchematicFileName);
    out.number(s.bytes);
    for (int value : {s.dimension, s.x, s.y, s.z}) out.number(value);
    out.number(s.rotation);
    out.number(s.mirror);
    for (int value : {s.sizeX, s.sizeY, s.sizeZ}) out.number(value);
}
inline SharedSchematic takeThing(WireReader& in, Kind<SharedSchematic>) {
    SharedSchematic s;
    s.name = in.text(maxSchematicName);
    s.file = in.text(maxFileName);
    s.fileName = in.text(maxSchematicFileName);
    s.bytes = in.number<std::uint32_t>();
    for (int* value : {&s.dimension, &s.x, &s.y, &s.z}) *value = in.number<int>();
    s.rotation = in.number<std::uint8_t>();
    s.mirror = in.number<std::uint8_t>();
    for (int* value : {&s.sizeX, &s.sizeY, &s.sizeZ}) *value = in.number<int>();
    return s;
}
inline bool isTemporary(SharedSchematic const&) { return false; }
// A change moves or renames it; what it stands for stays.
inline void keepFixed(SharedSchematic& changed, SharedSchematic const& before) {
    changed.file = before.file;
    changed.fileName = before.fileName;
    changed.bytes = before.bytes;
    changed.sizeX = before.sizeX;
    changed.sizeY = before.sizeY;
    changed.sizeZ = before.sizeZ;
}
}
