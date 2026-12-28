#pragma once
#include "common/Messages.h"

namespace lamium::common {
// Waypoints kept on the server for everyone there (docs/SHARED-WAYPOINTS.md).
// The client names a new one, with a random id, so a request
// repeated after a lost answer never adds it twice.
inline constexpr std::size_t maxSharedWaypoints = 1000, maxDeletedWaypoints = 1000;
inline constexpr std::size_t maxWaypointName = 128, maxPlayerName = 64;
inline constexpr std::size_t maxWaypointOps = 64;
inline constexpr std::uint8_t waypointColorCount = 12;
inline constexpr int waypointCoordinateLimit = 30000000;
inline constexpr std::uint32_t daysDeletedKept = 30, secondsADay = 24 * 60 * 60;
inline constexpr std::uint32_t temporaryKept = secondsADay; // Then a shared temporary one goes for everyone (L-502).
// Set in every shared id and in no session id, so both kinds stand in one list.
inline constexpr std::uint64_t sharedIdBit = 1ull << 63;
constexpr bool isSharedId(std::uint64_t id) { return (id & sharedIdBit) != 0; }

// The bytes of the character at the front that may be saved as JSON and drawn
// in one line: whole UTF-8, no control character. 0 when it is none.
inline std::size_t plainCharacter(std::string_view text) {
    if (text.empty()) return 0;
    auto const lead = static_cast<unsigned char>(text[0]);
    if (lead < 0x20 || lead == 0x7F) return 0;
    if (lead < 0x80) return 1;
    std::size_t const length = lead >= 0xC2 && lead < 0xE0 ? 2 : lead >= 0xE0 && lead < 0xF0 ? 3 : lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
    if (length == 0 || length > text.size()) return 0;
    for (std::size_t k = 1; k < length; ++k)
        if ((static_cast<unsigned char>(text[k]) & 0xC0) != 0x80) return 0;
    auto const second = static_cast<unsigned char>(text[1]);
    // Overlong forms, surrogates and what lies past the last character.
    bool const wrong = (lead == 0xE0 && second < 0xA0) || (lead == 0xED && second >= 0xA0) || (lead == 0xF0 && second < 0x90)
        || (lead == 0xF4 && second >= 0x90);
    return wrong ? 0 : length;
}
inline bool plainText(std::string_view text) {
    while (!text.empty()) {
        auto const length = plainCharacter(text);
        if (length == 0) return false;
        text.remove_prefix(length);
    }
    return true;
}
// What is left of a text without the rest, in at most `most` bytes.
inline std::string plainPart(std::string_view text, std::size_t most) {
    std::string out;
    while (!text.empty()) {
        auto const length = plainCharacter(text);
        if (out.size() + length > most) break;
        out.append(text.substr(0, length));
        text.remove_prefix(std::max<std::size_t>(length, 1));
    }
    return out;
}
struct SharedWaypoint {
    std::string name;
    std::uint8_t color = 0;
    int x = 0, y = 0, z = 0, dimension = 0;
    bool death = false;
    bool temporary = false; // Hidden for each player who arrives, gone for everyone after a day
    bool operator==(SharedWaypoint const&) const = default;
};
inline bool sound(SharedWaypoint const& w) {
    auto const within = [](int value) { return value >= -waypointCoordinateLimit && value <= waypointCoordinateLimit; };
    return !w.name.empty() && w.name.size() <= maxWaypointName && plainText(w.name) && w.color < waypointColorCount
        && within(w.x) && within(w.y) && within(w.z) && w.dimension >= 0;
}
namespace detail {
inline void put(WireWriter& out, SharedWaypoint const& w) {
    out.text(w.name, maxWaypointName);
    out.number(w.color);
    for (int value : {w.x, w.y, w.z, w.dimension}) out.number(value);
    out.number(static_cast<std::uint8_t>(w.death));
    out.number(static_cast<std::uint8_t>(w.temporary));
}
inline SharedWaypoint takeWaypoint(WireReader& in) {
    SharedWaypoint w;
    w.name = in.text(maxWaypointName);
    w.color = in.number<std::uint8_t>();
    for (int* value : {&w.x, &w.y, &w.z, &w.dimension}) *value = in.number<int>();
    w.death = in.number<std::uint8_t>() != 0;
    w.temporary = in.number<std::uint8_t>() != 0;
    return w;
}
}

enum class WaypointAct : std::uint8_t { Add, Edit, Delete, Restore, Forget, Count }; // Forget: deleted for good
struct WaypointOp {
    WaypointAct act = WaypointAct::Add;
    std::uint64_t id = 0;
    SharedWaypoint waypoint; // Add and Edit only
    bool operator==(WaypointOp const&) const = default;
};
constexpr bool carriesWaypoint(WaypointAct act) { return act == WaypointAct::Add || act == WaypointAct::Edit; }
// Without changes it asks for the list, the entries whose id is past `after`.
struct WaypointRequest {
    std::uint32_t id = 0; // Never 0
    std::uint64_t after = 0;
    std::vector<WaypointOp> ops;
    bool operator==(WaypointRequest const&) const = default;
};
inline std::string encode(WaypointRequest const& request) {
    WireWriter out;
    out.number(request.id);
    out.number(request.after);
    auto const count = std::min(request.ops.size(), maxWaypointOps);
    out.number(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        out.number(static_cast<std::uint8_t>(request.ops[i].act));
        out.number(request.ops[i].id);
        if (carriesWaypoint(request.ops[i].act)) detail::put(out, request.ops[i].waypoint);
    }
    return out.take();
}
inline std::optional<WaypointRequest> decodeWaypointRequest(std::string_view bytes) {
    WireReader in(bytes);
    WaypointRequest request;
    request.id = in.number<std::uint32_t>();
    request.after = in.number<std::uint64_t>();
    std::size_t const count = in.number<std::uint8_t>();
    if (!in.ok() || request.id == 0 || count > maxWaypointOps) return std::nullopt;
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        WaypointOp op;
        auto const act = in.number<std::uint8_t>();
        op.id = in.number<std::uint64_t>();
        if (act >= static_cast<std::uint8_t>(WaypointAct::Count) || !isSharedId(op.id)) return std::nullopt;
        op.act = static_cast<WaypointAct>(act);
        if (carriesWaypoint(op.act)) {
            op.waypoint = detail::takeWaypoint(in);
            if (!sound(op.waypoint)) return std::nullopt;
        }
        request.ops.push_back(std::move(op));
    }
    if (!in.finished()) return std::nullopt;
    return request;
}

enum class WaypointOutcome : std::uint8_t { Done, NotAllowed, Gone, Full, Count };
enum class WaypointState : std::uint8_t { Here, Deleted, Gone, Count };
struct WaypointEntry {
    std::uint64_t id = 0;
    WaypointState state = WaypointState::Here;
    SharedWaypoint waypoint; // Not sent for one that is gone, nor are the two below
    std::string by;          // Who changed it last; of a deleted one, who deleted it
    std::uint32_t deletedAgo = 0; // Seconds, so the two clocks need not agree
    bool operator==(WaypointEntry const&) const = default;
};
// An answer to a request, or with `request` 0 what someone changed just now.
struct WaypointReply {
    std::uint32_t request = 0;
    bool more = false; // A part of the list: ask again after its last entry
    std::vector<WaypointOutcome> outcomes; // One for each change asked for
    std::vector<WaypointEntry> entries;
    bool operator==(WaypointReply const&) const = default;
};
// What one entry takes at most, for filling a message without overrunning it.
inline constexpr std::size_t maxEntryBytes = 8 + 1 + (2 + maxWaypointName + 1 + 16 + 2) + (2 + maxPlayerName) + 4;
inline constexpr std::size_t waypointEntriesPerMessage = (maxMessage - 128) / maxEntryBytes;
inline std::string encode(WaypointReply const& reply) {
    WireWriter out;
    out.number(reply.request);
    out.number(static_cast<std::uint8_t>(reply.more));
    auto const outcomes = std::min(reply.outcomes.size(), maxWaypointOps);
    out.number(static_cast<std::uint8_t>(outcomes));
    for (std::size_t i = 0; i < outcomes; ++i) out.number(static_cast<std::uint8_t>(reply.outcomes[i]));
    auto const count = std::min(reply.entries.size(), waypointEntriesPerMessage);
    out.number(static_cast<std::uint16_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        auto const& entry = reply.entries[i];
        out.number(entry.id);
        out.number(static_cast<std::uint8_t>(entry.state));
        if (entry.state == WaypointState::Gone) continue;
        detail::put(out, entry.waypoint);
        out.text(entry.by, maxPlayerName);
        out.number(entry.deletedAgo);
    }
    return out.take();
}
inline std::optional<WaypointReply> decodeWaypointReply(std::string_view bytes) {
    WireReader in(bytes);
    WaypointReply reply;
    reply.request = in.number<std::uint32_t>();
    reply.more = in.number<std::uint8_t>() != 0;
    std::size_t const outcomes = in.number<std::uint8_t>();
    if (!in.ok() || outcomes > maxWaypointOps) return std::nullopt;
    for (std::size_t i = 0; i < outcomes; ++i) {
        auto const outcome = in.number<std::uint8_t>();
        if (outcome >= static_cast<std::uint8_t>(WaypointOutcome::Count)) return std::nullopt;
        reply.outcomes.push_back(static_cast<WaypointOutcome>(outcome));
    }
    std::size_t const count = in.number<std::uint16_t>();
    if (!in.ok() || count > waypointEntriesPerMessage) return std::nullopt;
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        WaypointEntry entry;
        entry.id = in.number<std::uint64_t>();
        auto const state = in.number<std::uint8_t>();
        if (state >= static_cast<std::uint8_t>(WaypointState::Count) || !isSharedId(entry.id)) return std::nullopt;
        entry.state = static_cast<WaypointState>(state);
        if (entry.state != WaypointState::Gone) {
            entry.waypoint = detail::takeWaypoint(in);
            entry.by = in.text(maxPlayerName);
            entry.deletedAgo = in.number<std::uint32_t>();
            if (!sound(entry.waypoint) || !plainText(entry.by)) return std::nullopt;
        }
        reply.entries.push_back(std::move(entry));
    }
    if (!in.finished()) return std::nullopt;
    return reply;
}
}
