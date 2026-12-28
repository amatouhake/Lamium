#pragma once
#include <string_view>
namespace lamium::information {
// Whether a feature that needs Lamium's server side works where the player is,
// for the settings screen (docs/SERVER.md). Pure; ServerLink.cpp has the facts.
enum class Support { Outside, Asking, Works, NoServer, Off, OperatorsOnly, OtherVersion };
struct SupportFacts {
    bool inWorld = false;
    bool reachable = false;   // The other end takes Lamium's hello
    bool answered = false, gaveUp = false; // It said hello back, or never did after every try
    bool offered = false;     // Its hello names the feature
    bool operatorsOnly = false; // Or says that only operators may
    bool sameVersion = false; // It takes the feature's messages as this client writes them
};
constexpr Support supportOf(SupportFacts const& facts) {
    if (!facts.inWorld) return Support::Outside;
    if (!facts.reachable) return Support::NoServer;
    if (!facts.answered) return facts.gaveUp ? Support::NoServer : Support::Asking;
    // First: one that does not know the feature yet does not offer it either.
    if (!facts.sameVersion) return Support::OtherVersion;
    if (facts.offered) return Support::Works;
    return facts.operatorsOnly ? Support::OperatorsOnly : Support::Off;
}
// Why it does not work here; empty where it does or where nothing is known yet.
constexpr std::string_view unusableReason(Support support) {
    switch (support) {
    case Support::NoServer: return "lookInside.noServer";
    case Support::Off: return "serverSide.off";
    case Support::OperatorsOnly: return "serverSide.operators";
    case Support::OtherVersion: return "serverSide.otherVersion";
    default: return {};
    }
}
}
