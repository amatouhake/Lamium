#include "features/schematic/SharedSchematicFiles.h"
#include "app/Runtime.h"
#include "common/AtomicFile.h"
#include "common/ContentName.h"
#include "common/SharedSchematics.h"
#include "features/schematic/StructureInflate.h"
#include "ll/api/utils/CompressUtils.h"
#include <algorithm>
#include <fstream>
#include <vector>

namespace lamium::schematic::shared_files {
namespace {
namespace zip = ll::utils::compress_utils;
constexpr std::size_t unpackedMost = 256ull * 1024 * 1024; // A player's own file may be as large.
// Of a file's tags while it is read. The largest layers take a quarter of it; the rest is for what blocks and entities hold.
constexpr std::size_t memoryMost = 512ull * 1024 * 1024;
constexpr std::uintmax_t folderMost = 512ull * 1024 * 1024;
std::filesystem::path folder() { return Runtime::instance().self().getModDir() / "shared-schematics"; }
std::filesystem::path pathOf(std::string const& name) { return folder() / (common::hexName(name) + ".lamiumschem"); }
std::optional<std::string> whole(std::filesystem::path const& path, std::uintmax_t most) {
    std::error_code code;
    auto const size = std::filesystem::file_size(path, code);
    if (code || size > most) return std::nullopt;
    std::string bytes(static_cast<std::size_t>(size), '\0');
    std::ifstream in(path, std::ios::binary);
    if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return std::nullopt;
    return bytes;
}
std::shared_ptr<Structure const> parsed(std::string const& bytes) {
    return std::make_shared<Structure const>(
        parseStructure({reinterpret_cast<std::uint8_t const*>(bytes.data()), bytes.size()}, &inflateStructureBody, memoryMost));
}
std::optional<std::string> unpacked(std::string const& packed) {
    auto bytes = zip::decompress(packed, zip::CompressFormat::Zlib, unpackedMost);
    return bytes ? std::optional(std::move(*bytes)) : std::nullopt;
}
Result readPacked(std::string const& packed) {
    Result out;
    auto const bytes = unpacked(packed);
    if (!bytes) {
        out.error = "could not unpack the file";
        return out;
    }
    try {
        out.structure = parsed(*bytes);
        out.memory = memoryOf(*out.structure);
    } catch (std::exception const& problem) { out.error = problem.what(); }
    return out;
}
std::optional<std::string> checked(std::string const& name) {
    auto packed = whole(pathOf(name), common::maxFile);
    if (packed && common::contentName(*packed) == name) return packed;
    return std::nullopt;
}
// The oldest go when the folder has grown too large; one still shared is received again.
void trim(std::filesystem::path const& spared) {
    struct File { std::filesystem::path path; std::uintmax_t size; std::filesystem::file_time_type at; };
    std::vector<File> files;
    std::uintmax_t all = 0;
    std::error_code code;
    for (std::filesystem::directory_iterator it(folder(), code), end; !code && it != end; it.increment(code)) {
        if (it->path().extension() != ".lamiumschem") continue;
        std::error_code one;
        File file{it->path(), it->file_size(one), it->last_write_time(one)};
        if (one) continue;
        all += file.size;
        files.push_back(std::move(file));
    }
    if (all <= folderMost) return;
    std::ranges::sort(files, {}, &File::at);
    for (auto const& file : files) {
        if (all <= folderMost) return;
        if (file.path == spared) continue;
        if (std::filesystem::remove(file.path, code)) all -= file.size;
    }
}
void store(std::string const& name, std::string const& packed) {
    writeFileReplacing(pathOf(name), packed, "a shared schematic");
    trim(pathOf(name));
}
}
Result read(std::string const& name) {
    auto const packed = checked(name);
    if (packed) return readPacked(*packed);
    Result out;
    out.absent = true;
    return out;
}
Result keep(std::string const& name, std::string const& packed) {
    if (common::contentName(packed) != name) {
        Result out;
        out.error = "the file did not arrive whole";
        return out;
    }
    // Without it on disk it is received again next time.
    try { store(name, packed); } catch (std::exception const&) {}
    return readPacked(packed);
}
Packed pack(std::filesystem::path const& file) {
    Packed out;
    auto const bytes = whole(file, unpackedMost);
    if (!bytes) {
        out.error = "could not read the file";
        return out;
    }
    try {
        out.structure = parsed(*bytes);
        out.memory = memoryOf(*out.structure);
    }
    catch (std::exception const& problem) {
        out.error = problem.what();
        return out;
    }
    auto packed = zip::compress(*bytes, zip::CompressFormat::Zlib, zip::CompressLevel::Default);
    if (!packed || packed->empty()) out.error = "could not pack the file";
    else if (packed->size() > common::maxFile) out.tooLarge = true;
    else if (auto name = common::contentName(*packed)) {
        try { store(*name, *packed); } catch (std::exception const&) {}
        out.name = std::move(*name);
        out.bytes = std::move(*packed);
    } else out.error = "could not name the file";
    return out;
}
std::string copyOut(std::string const& name, std::string const& fileName, std::filesystem::path const& to) {
    auto const packed = checked(name);
    auto const bytes = packed ? unpacked(*packed) : std::nullopt;
    if (!bytes) return {};
    for (int copy = 1; copy < 1000; ++copy) {
        auto const relative = (copy == 1 ? fileName : fileName + " (" + std::to_string(copy) + ")") + ".mcstructure";
        auto const path = to / std::filesystem::u8path(relative);
        std::error_code code;
        if (std::filesystem::exists(path, code)) {
            if (std::filesystem::file_size(path, code) == bytes->size() && whole(path, unpackedMost) == bytes) return relative; // The very file
            continue;
        }
        try { writeFileReplacing(path, *bytes, "a schematic"); } catch (std::exception const&) { return {}; }
        return relative;
    }
    return {};
}
}
