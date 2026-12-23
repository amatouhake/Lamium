#pragma once
#include "common/Messages.h"
#include <algorithm>
#include <cmath>

namespace lamium::server {
// What whoever runs the world decides. A client hosting its own world uses
// the defaults; a dedicated server reads them from its config file.
// A plain aggregate: the file's keys are these names.
struct Options {
    int version = 1;
    bool containerContents = true;
    double containerReach = common::containerReach; // Blocks from the player's body
    double requestsPerSecond = 5;                   // Per player
    bool operator==(Options const&) const = default;
};
// A value out of range is moved into it, one that is no number is the default.
inline Options normalized(Options options) {
    auto within = [](double value, double low, double high, double otherwise) {
        return std::isfinite(value) ? std::clamp(value, low, high) : otherwise;
    };
    Options const defaults;
    options.version = defaults.version;
    options.containerReach = within(options.containerReach, 1, common::farthestContainerReach, defaults.containerReach);
    options.requestsPerSecond = within(options.requestsPerSecond, 1, 20, defaults.requestsPerSecond);
    return options;
}
inline std::uint32_t features(Options const& options) {
    return options.containerContents ? common::containerContentsFeature : 0;
}
}
