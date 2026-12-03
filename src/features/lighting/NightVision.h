#pragma once
#include <atomic>
class BaseLightData;
namespace lamium {
class NightVision {
    std::atomic<bool> running{false};
    std::atomic<bool> requested{false};
    std::atomic<bool> even{true};
    std::atomic<bool> report{false};
    mutable std::atomic<float> loggedGamma{-1.f};
public:
    static NightVision& instance();
    bool start();
    void stop();
    void configure(bool enabled, bool evenBrightness, bool reportEffect) {
        requested = enabled; even = evenBrightness; report = reportEffect;
    }
    bool enabled() const { return running && requested; }
    // Other mods that ask the player for the effect are told it is there.
    bool reports() const { return enabled() && report; }
    void apply(BaseLightData* data) const;
};
}
