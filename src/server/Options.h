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
enum class LamiumAccess { off, operators, everyone };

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
inline constexpr Range reachRange{1, common::farthestContainerReach}, requestRange{1, 20};

// What whoever runs the world decides. A client hosting its own world uses
// the defaults; a dedicated server reads them from its config file.
// Plain aggregates: the file's keys are these names.
struct ContainerOptions {
    Access see = Access::everyone;
    double reach = common::containerReach; // Blocks from the player's body
    bool operator==(ContainerOptions const&) const = default;
};
struct Options {
    int version = 2;
    ContainerOptions containers;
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
    options.containers.see = Access::off;
    return options;
}
// What the hello tells this player: what they may use, and what only operators may.
inline std::uint32_t features(Options const& options, bool isOperator) {
    auto const offer = [&](Access access, std::uint32_t feature) {
        if (allows(access, isOperator)) return feature;
        return access == Access::operators ? common::operatorsOnly(feature) : 0u;
    };
    return offer(options.containers.see, common::containerContentsFeature);
}
// Every setting with its value, as the command lists them.
inline std::string listed(Options const& options) {
    return std::format("containers see: {} (off, operators, everyone)\n"
                       "containers reach: {:g} blocks ({:g} to {:g})\n"
                       "requests: {:g} a second for each player ({:g} to {:g})",
                       accessName(options.containers.see), options.containers.reach, reachRange.low, reachRange.high,
                       options.requestsPerSecond, requestRange.low, requestRange.high);
}
}
