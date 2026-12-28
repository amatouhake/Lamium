#pragma once
#include "common/Messages.h"
#include <algorithm>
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
// Who may not see them may not change them either.
struct WaypointOptions {
    Access see = Access::everyone;
    Access change = Access::everyone; // Add, change and delete, also another player's
    Access forget = Access::operators; // Delete for good what was deleted: the one thing nobody can take back
    bool operator==(WaypointOptions const&) const = default;
};
struct Options {
    int version = 2;
    ContainerOptions containers;
    PerformanceOptions performance;
    WaypointOptions waypoints;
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
    options.containers.see = options.performance.see = options.waypoints.see = options.waypoints.change = options.waypoints.forget = Access::off;
    return options;
}
inline bool seesWaypoints(Options const& options, bool isOperator) { return allows(options.waypoints.see, isOperator); }
inline bool changesWaypoints(Options const& options, bool isOperator) {
    return seesWaypoints(options, isOperator) && allows(options.waypoints.change, isOperator);
}
inline bool forgetsWaypoints(Options const& options, bool isOperator) {
    return changesWaypoints(options, isOperator) && allows(options.waypoints.forget, isOperator);
}
// What the hello tells this player: what they may use, and what only operators may.
inline std::uint32_t features(Options const& options, bool isOperator) {
    auto const offer = [&](Access access, std::uint32_t feature) {
        if (allows(access, isOperator)) return feature;
        return access == Access::operators ? common::operatorsOnly(feature) : 0u;
    };
    return offer(options.containers.see, common::containerContentsFeature)
        | offer(options.performance.see, common::serverPerformanceFeature)
        | offer(options.waypoints.see, common::sharedWaypointsFeature)
        | offer(std::min(options.waypoints.see, options.waypoints.change), common::changeWaypointsFeature)
        | offer(std::min({options.waypoints.see, options.waypoints.change, options.waypoints.forget}), common::forgetWaypointsFeature);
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
inline std::string waypointsSeeLine(Options const& options) {
    return std::format("waypoints see: {} (off, operators, everyone)", accessName(options.waypoints.see));
}
inline std::string waypointsChangeLine(Options const& options) {
    return std::format("waypoints change: {} (off, operators, everyone)", accessName(options.waypoints.change));
}
inline std::string waypointsForgetLine(Options const& options) {
    return std::format("waypoints forget: {} (off, operators, everyone)", accessName(options.waypoints.forget));
}
inline std::string requestsLine(Options const& options) {
    return std::format("requests: {:g} a second for each player ({:g} to {:g})", options.requestsPerSecond, requestRange.low, requestRange.high);
}
inline std::string listed(Options const& options) {
    return seeLine(options) + "\n" + reachLine(options) + "\n" + performanceLine(options) + "\n"
        + waypointsSeeLine(options) + "\n" + waypointsChangeLine(options) + "\n" + waypointsForgetLine(options) + "\n"
        + requestsLine(options);
}
}
