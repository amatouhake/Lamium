#pragma once
#include <optional>
#include <string_view>

// L-293: a use on an interactive block behaves as if sneaking. The server
// decides with the sneak state of the auth inputs it received before the use
// (VALIDATION-LOG 2026-11-01), so a use that needs another state is held back
// until an auth input carrying that state has been sent, then let through.
namespace lamium::interaction::sneakPlacement {
// Ticks an override outlives the last use that needed it, so repeated
// placements along interactive blocks do not crouch and stand every tick.
inline constexpr int holdTicks = 3;
// Ticks a held use may wait for the server to see the state before the
// feature gives up and lets vanilla act for a while.
inline constexpr int waitTicks = 10, bypassTicks = 20;
// A use that was held back and not retried by vanilla (the button was let
// go) is replayed once the state has been sent for this many ticks.
inline constexpr int replayTicks = 2;

struct Pulse {
    std::optional<bool> wanted; // The sneak state the server must see.
    bool user = false;          // The player's own sneak when the override began.
    bool replay = false;        // A held-back use waits for a replay.
    bool used = false;          // A use went out under the override.
    int idle = 0, waited = 0, matched = 0, bypass = 0;
};
// A press held back is still owed to the game while the button stays down: its press call starts the held build's
// pace and direction. Let through by the held call alone, two blocks went in at once (L-512, 2026-12-30).
struct OwedPress {
    bool owed = false;
    void pressed(bool held) { owed = held; }
    // Whether the held call now makes the press in its own stead.
    bool due(bool held) { return owed && !held && !(owed = false); }
};
enum class Gate { Pass, Hold };

// The state a use on a block needs, or nothing when vanilla's own is right.
// An empty hand interacts even while sneaking, so it never needs one.
// Whether the held item places something where it is used: a block item,
// a planter (seeds, string), an actor placer (spawn eggs), or one of the
// placing items the game marks as neither (doors, signs, beds, redstone,
// filled buckets; paintings, armor stands, boats, minecarts and end
// crystals have item classes of their own). A tool or food in hand opens
// the block as a hand would (maintainer 2026-11-30: a pickaxe could not
// switch a repeater).
inline bool placesSomething(std::string_view item, bool blockItem, bool planter, bool actorPlacer) {
    if (blockItem || planter || actorPlacer) return true;
    if (item.ends_with("_door") || item.ends_with("_sign") || item.ends_with("_bed") || item == "minecraft:redstone") return true;
    if (item == "minecraft:painting" || item == "minecraft:armor_stand" || item == "minecraft:end_crystal" || item.ends_with("_boat")
        || item.ends_with("minecart"))
        return true;
    return item.ends_with("_bucket") && item != "minecraft:milk_bucket";
}
inline std::optional<bool> wantedSneak(bool enabled, bool invert, bool userSneak, bool interactive, bool nothingToPlace) {
    if (!enabled || !interactive || nothingToPlace) return {};
    return !(invert && userSneak);
}
// Called for each use on a block. `localSneak` is the client's sneak flag,
// `serverSneak` the state of the last auth input sent.
inline Gate gate(Pulse& p, bool enabled, bool invert, bool localSneak, bool interactive, bool nothingToPlace,
    bool serverSneak) {
    if (p.bypass > 0) return Gate::Pass;
    bool user = p.wanted ? p.user : localSneak;
    auto wanted = wantedSneak(enabled, invert, user, interactive, nothingToPlace);
    if (!wanted) return Gate::Pass;
    if (p.wanted) p.idle = 0;
    if (*wanted == serverSneak && (!p.wanted || *p.wanted == *wanted)) {
        p.replay = false;
        p.used = p.wanted.has_value();
        return Gate::Pass;
    }
    if (p.wanted != wanted) {
        p = Pulse{.wanted = wanted, .user = user};
    }
    p.replay = true;
    return Gate::Hold;
}
// The send-only method: the server already read the state before the use it
// let through, so the next auth input goes back to the player's own state.
// Every extra tick is a tick of sneak speed in the server's movement.
inline bool releaseBeforeAuth(Pulse& p) {
    if (!p.wanted || !p.used || p.replay) return false;
    p = {};
    return true;
}
enum class Step { None, Release, Replay, GiveUp };
// Called once per sent auth input, after the override was applied to it.
inline Step afterAuth(Pulse& p, bool serverSneak) {
    if (p.bypass > 0) { --p.bypass; return Step::None; }
    if (!p.wanted) return Step::None;
    if (serverSneak != *p.wanted) {
        p.matched = 0;
        if (++p.waited > waitTicks) {
            p = Pulse{.bypass = bypassTicks};
            return Step::GiveUp;
        }
        return Step::None;
    }
    ++p.matched;
    if (p.replay && p.matched >= replayTicks) {
        p.replay = false;
        p.idle = 0;
        return Step::Replay;
    }
    if (!p.replay && ++p.idle > holdTicks) {
        p = {};
        return Step::Release;
    }
    return Step::None;
}
}
