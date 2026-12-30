#pragma once
#include "common/Messages.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

// Who may do the one thing a setting names. The same three everywhere, so a
// value never means something else for another feature (L-500). In the config
// file and in the command by these names; the type's name is the command's.
enum class LamiumAccess { off, operators, everyone }; // From the fewest to the most

namespace lamium::server {
using Access = LamiumAccess;
constexpr std::string_view accessName(Access access) {
    return access == Access::off ? "off" : access == Access::operators ? "operators" : "everyone";
}
constexpr bool allows(Access access, bool isOperator) {
    return access == Access::everyone || (access == Access::operators && isOperator);
}
struct Range {
    double low, high;
    constexpr bool holds(double value) const { return value >= low && value <= high; } // Not a number: no
};
inline constexpr Range reachRange{1, common::farthestContainerReach}, requestRange{4, 20}; // A client that looks around asks four times a second.

// What whoever runs the world decides (Management.h reads and changes it).
// Plain aggregates: the file's keys are these names.
struct ContainerOptions {
    Access see = Access::everyone;
    double reach = common::containerReach; // Blocks from the player's body
    bool operator==(ContainerOptions const&) const = default;
};
struct PerformanceOptions {
    Access see = Access::everyone;
    bool operator==(PerformanceOptions const&) const = default;
};
struct PingOptions {
    Access see = Access::everyone; // Every player's
    bool operator==(PingOptions const&) const = default;
};
// Of a kind players share. Who may not see them may not change them either.
struct SharedOptions {
    Access see = Access::everyone;
    Access change = Access::everyone; // Add, change and delete, also another player's
    Access forget = Access::operators; // Delete for good what was deleted: the one thing nobody can take back
    bool operator==(SharedOptions const&) const = default;
};
// The recorded map: nothing to delete for good, since walking there records it again.
struct MapOptions {
    Access see = Access::everyone;
    Access change = Access::everyone; // Share one's own; what one shared can be taken back without it.
    bool operator==(MapOptions const&) const = default;
};
struct Options {
    int version = 2;
    ContainerOptions containers;
    PerformanceOptions performance;
    PingOptions ping;
    SharedOptions waypoints, shapes, schematics;
    MapOptions map;
    double requestsPerSecond = 5; // Per player
    bool operator==(Options const&) const = default;
};
// A value out of range is moved into it, one that is no number is the default.
inline Options normalized(Options options) {
    auto within = [](double value, Range range, double otherwise) {
        return std::isfinite(value) ? std::clamp(value, range.low, range.high) : otherwise;
    };
    Options const defaults;
    options.version = defaults.version;
    options.containers.reach = within(options.containers.reach, reachRange, defaults.containers.reach);
    options.requestsPerSecond = within(options.requestsPerSecond, requestRange, defaults.requestsPerSecond);
    return options;
}
// For a config file that cannot be read: its owner may have meant to keep
// something from the players, so nobody is answered until it is mended.
inline Options closed() {
    Options options;
    options.containers.see = options.performance.see = options.ping.see = Access::off;
    options.waypoints = options.shapes = options.schematics = {Access::off, Access::off, Access::off};
    options.map = {Access::off, Access::off};
    return options;
}
inline bool sees(SharedOptions const& kind, bool isOperator) { return allows(kind.see, isOperator); }
inline bool changes(SharedOptions const& kind, bool isOperator) { return sees(kind, isOperator) && allows(kind.change, isOperator); }
inline bool sees(MapOptions const& map, bool isOperator) { return allows(map.see, isOperator); }
inline bool changes(MapOptions const& map, bool isOperator) { return sees(map, isOperator) && allows(map.change, isOperator); }
inline bool forgets(SharedOptions const& kind, bool isOperator) { return changes(kind, isOperator) && allows(kind.forget, isOperator); }
// What the hello tells this player: what they may use, and what only operators may.
inline std::uint32_t features(Options const& options, bool isOperator) {
    auto const offer = [&](Access access, std::uint32_t feature) {
        if (allows(access, isOperator)) return feature;
        return access == Access::operators ? common::operatorsOnly(feature) : 0u;
    };
    auto const offerShared = [&](SharedOptions const& kind, std::uint32_t see, std::uint32_t change, std::uint32_t forget) {
        return offer(kind.see, see) | offer(std::min(kind.see, kind.change), change) | offer(std::min({kind.see, kind.change, kind.forget}), forget);
    };
    return offer(options.containers.see, common::containerContentsFeature)
        | offer(options.performance.see, common::serverPerformanceFeature)
        | offer(options.ping.see, common::playerPingsFeature)
        | offerShared(options.waypoints, common::sharedWaypointsFeature, common::changeWaypointsFeature, common::forgetWaypointsFeature)
        | offerShared(options.shapes, common::sharedShapesFeature, common::changeShapesFeature, common::forgetShapesFeature)
        | offerShared(options.schematics, common::sharedSchematicsFeature, common::changeSchematicsFeature, common::forgetSchematicsFeature)
        | offer(options.map.see, common::sharedMapFeature)
        | offer(std::min(options.map.see, options.map.change), common::changeMapFeature);
}
// A setting with its value and what it may be, as the command shows it.
inline std::string seeLine(Options const& options) {
    return std::format("containers see: {} (off, operators, everyone)", accessName(options.containers.see));
}
inline std::string reachLine(Options const& options) {
    return std::format("containers reach: {:g} blocks ({:g} to {:g})", options.containers.reach, reachRange.low, reachRange.high);
}
inline std::string performanceLine(Options const& options) {
    return std::format("performance see: {} (off, operators, everyone)", accessName(options.performance.see));
}
inline std::string pingLine(Options const& options) {
    return std::format("ping see: {} (off, operators, everyone)", accessName(options.ping.see));
}
// The settings of the kinds players share: `waypoints see` and so on.
struct SharedSetting {
    std::string_view kind, right;
    Access& (*access)(Options&);
};
inline constexpr auto sharedSettings = std::to_array<SharedSetting>({
    {"waypoints", "see", [](Options& o) -> Access& { return o.waypoints.see; }},
    {"waypoints", "change", [](Options& o) -> Access& { return o.waypoints.change; }},
    {"waypoints", "forget", [](Options& o) -> Access& { return o.waypoints.forget; }},
    {"shapes", "see", [](Options& o) -> Access& { return o.shapes.see; }},
    {"shapes", "change", [](Options& o) -> Access& { return o.shapes.change; }},
    {"shapes", "forget", [](Options& o) -> Access& { return o.shapes.forget; }},
    {"schematics", "see", [](Options& o) -> Access& { return o.schematics.see; }},
    {"schematics", "change", [](Options& o) -> Access& { return o.schematics.change; }},
    {"schematics", "forget", [](Options& o) -> Access& { return o.schematics.forget; }},
    {"map", "see", [](Options& o) -> Access& { return o.map.see; }},
    {"map", "change", [](Options& o) -> Access& { return o.map.change; }},
});
inline std::string sharedLine(SharedSetting const& setting, Options options) {
    return std::format("{} {}: {} (off, operators, everyone)", setting.kind, setting.right, accessName(setting.access(options)));
}
inline std::string requestsLine(Options const& options) {
    return std::format("requests: {:g} a second for each player ({:g} to {:g})", options.requestsPerSecond, requestRange.low, requestRange.high);
}
inline std::string listed(Options const& options) {
    auto out = seeLine(options) + "\n" + reachLine(options) + "\n" + performanceLine(options) + "\n" + pingLine(options) + "\n";
    for (auto const& setting : sharedSettings) out += sharedLine(setting, options) + "\n";
    return out + requestsLine(options);
}
}
