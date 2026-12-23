#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace lamium::common {
// The bytes of Lamium's own packets, without game types so both ends are
// tested together. Little-endian; a string is its length, then its bytes.
class WireWriter {
    std::string out;
public:
    template <class T>
    void number(T value) {
        auto bits = static_cast<std::uint64_t>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) out.push_back(static_cast<char>(bits >> (8 * i)));
    }
    // Cut to `most` bytes, never inside a UTF-8 character.
    void text(std::string_view value, std::size_t most) {
        if (value.size() > most) {
            while (most > 0 && (static_cast<unsigned char>(value[most]) & 0xC0) == 0x80) --most;
            value = value.substr(0, most);
        }
        number(static_cast<std::uint16_t>(value.size()));
        out.append(value);
    }
    std::string take() { return std::move(out); }
};
// Never trusts the sender: one short or oversized field and every later read
// fails, so a decoder checks once at its end.
class WireReader {
    std::string_view in;
    bool good = true;
public:
    explicit WireReader(std::string_view bytes) : in(bytes) {}
    template <class T>
    T number() {
        if (!good || in.size() < sizeof(T)) { good = false; return {}; }
        std::uint64_t bits = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i)
            bits |= static_cast<std::uint64_t>(static_cast<unsigned char>(in[i])) << (8 * i);
        in.remove_prefix(sizeof(T));
        return static_cast<T>(bits);
    }
    std::string text(std::size_t most) {
        std::size_t const size = number<std::uint16_t>();
        if (!good || size > most || in.size() < size) { good = false; return {}; }
        std::string value(in.substr(0, size));
        in.remove_prefix(size);
        return value;
    }
    bool ok() const { return good; }
    bool finished() const { return good && in.empty(); }
};
}
