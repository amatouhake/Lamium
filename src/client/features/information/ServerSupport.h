#pragma once
#include <string_view>
namespace lamium::information {
// Whether a feature that needs Lamium's server side works where the player is,
// for the settings screen (docs/SERVER.md). Pure; ServerContents.cpp has the facts.
enum class Support { Outside, Asking, Works, NoServer, Off, OtherVersion };
struct SupportFacts {
    bool inWorld = false;
    bool reachable = false;   // The other end takes Lamium's hello
    bool answered = false, gaveUp = false; // It said hello back, or never did after every try
    bool offered = false;     // Its hello names the feature
    bool sameVersion = false; // It takes the feature's messages as this client writes them
};
constexpr Support supportOf(SupportFacts const& facts) {
    if (!facts.inWorld) return Support::Outside;
    if (!facts.reachable) return Support::NoServer;
    if (!facts.answered) return facts.gaveUp ? Support::NoServer : Support::Asking;
    if (!facts.offered) return Support::Off;
    return facts.sameVersion ? Support::Works : Support::OtherVersion;
}
// Why it does not work here; empty where it does or where nothing is known yet.
constexpr std::string_view unusableReason(Support support) {
    switch (support) {
    case Support::NoServer: return "lookInside.noServer";
    case Support::Off: return "serverSide.off";
    case Support::OtherVersion: return "serverSide.otherVersion";
    default: return {};
    }
}
}
