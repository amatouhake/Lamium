#include "common/ContentName.h"
#include "common/Transfer.h"
#include <string>

void check(bool condition, char const* message);
namespace {
using namespace lamium::common;
using Clock = std::chrono::steady_clock;
std::string sample(std::size_t size) {
    std::string bytes(size, '\0');
    std::uint32_t seed = 7;
    for (auto& byte : bytes) byte = static_cast<char>((seed = seed * 1664525u + 1013904223u) >> 24);
    return bytes;
}
void wire() {
    std::string const name(maxFileName, 'n');
    FileRequest put{FileAsk::Put, name, 100000, 24576, sample(filePart)};
    auto const bytes = encode(put);
    check(bytes.size() <= maxMessage && decodeFileRequest(bytes) == put, "a full part fits a message and arrives as sent");
    FileRequest get{FileAsk::Get, name, 0, 24576, {}};
    check(decodeFileRequest(encode(get)) == get, "a request for a part arrives as sent");
    check(!decodeFileRequest(std::string_view(bytes).substr(0, bytes.size() - 1)) && !decodeFileRequest(bytes + "x"), "a short or long message is refused");
    put.total = maxFile + 1;
    check(!decodeFileRequest(encode(put)), "a file over the limit is refused at its first part");
    put.total = 24576 + 10;
    check(!decodeFileRequest(encode(put)), "a part past the file's end is refused");
    get.name = "short";
    check(!decodeFileRequest(encode(get)), "a name of another length is refused");
    FileReply part{FileAsk::Get, FileStatus::Part, name, 30, 10, sample(20)}, more{FileAsk::Put, FileStatus::More, name, 30, 10, {}};
    check(decodeFileReply(encode(part)) == part && decodeFileReply(encode(more)) == more, "replies arrive as sent");
    part.ask = FileAsk::Put;
    check(!decodeFileReply(encode(part)), "a part never answers a put");
}
// Every `lose`th message is dropped, 0 for none; true when the file came whole.
bool carry(std::string const& file, std::uint32_t window, int lose, std::uint32_t& mostWaiting) {
    Clock::time_point now{};
    PartWindow parts(static_cast<std::uint32_t>(file.size()), window, now);
    FileAssembly assembly;
    int sent = 0;
    for (int step = 0; step < 5000 && !parts.done() && !parts.failed(); ++step) {
        std::vector<std::uint32_t> flight;
        while (auto offset = parts.next(now)) flight.push_back(*offset);
        mostWaiting = std::max(mostWaiting, static_cast<std::uint32_t>(flight.size()));
        for (auto offset : flight) {
            if (lose && ++sent % lose == 0) continue;
            assembly.accept(static_cast<std::uint32_t>(file.size()), offset, std::string_view(file).substr(offset, filePart));
            parts.reached(assembly.size(), now);
        }
        now += std::chrono::milliseconds(500);
    }
    return parts.done() && assembly.complete() && assembly.take() == file;
}
void parts() {
    std::uint32_t waiting = 0;
    for (std::size_t size : {std::size_t{1}, filePart - 1, filePart, filePart + 1, filePart * 9 + 5})
        for (std::uint32_t window : {1u, 4u}) check(carry(sample(size), window, 0, waiting), "a file of any size comes whole");
    check(waiting == 4, "no more parts are on their way than the window");
    check(carry(sample(filePart * 20), 4, 7, waiting), "lost parts are sent again from where the file stands");
    Clock::time_point now{};
    PartWindow silent(filePart * 3, 2, now);
    int asked = 0;
    for (int i = 0; i < 100; ++i, now += std::chrono::seconds(1)) while (silent.next(now)) ++asked;
    check(silent.failed() && asked == 2 * PartWindow::mostTries, "an end that never answers is given up");
    FileAssembly assembly;
    check(!assembly.accept(100, 50, "x") && assembly.accept(100, 0, "x") && !assembly.accept(90, 1, "x") && assembly.size() == 1,
          "a part out of its place or of another size is not taken");
}
void names() {
    auto const name = contentName("abc");
    check(name && name->size() == maxFileName && static_cast<unsigned char>((*name)[0]) == 0xba && static_cast<unsigned char>((*name)[31]) == 0xad,
          "a file is named by its SHA-256");
    check(contentName("abd") != name && contentName("").has_value(), "another content is another name");
}
}
void transferTests() {
    wire();
    parts();
    names();
}
