#pragma once
#include <string>
#include <string_view>
#include "input/Binding.h"
class IClientInstance;
namespace lamium {
inline bool gameplayScreen(std::string_view name) { return name.starts_with("hud_screen"); }
// The title screen and the other menus before a world (OreUI pages): the
// settings open there too (L-175). Loading screens are neither.
inline bool outsideWorldMenu(std::string_view name, bool hasPlayer) {
    return !hasPlayer && (name == "start_screen" || name.starts_with("ui://"));
}
// held: the chord stays down and its release will follow (not a wheel notch, nor a chord that fires as it is
// let go because it leads a longer one).
void executeAction(IClientInstance& client, input::Action action, bool held = false);
void releaseAction(input::Action action);
// A settings row's own key (L-472), by its option's id: one step of the row, as a press on its control.
void pressRowKey(IClientInstance& client, std::string_view option);
std::string actionBindingName(IClientInstance& client, input::Action action);
std::string bindingChordName(IClientInstance& client, input::Chord const& chord);
// A keyboard key as the key column names it: the game's name, Windows' where the game has none.
std::string keyName(IClientInstance& client, int code);
// Session features (Zoom, Freelook, FreeCamera, Permanent Sneak)
// have no saved switch: their settings switch shows and flips whether
// they are wanted (BACKLOG L-47).
inline bool isSessionFeature(std::string_view feature) {
    return feature == "zoom" || feature == "freelook" || feature == "freecamera"
        || feature == "permanentSneak";
}
bool sessionState(std::string_view feature);
void toggleSession(IClientInstance& client, std::string_view feature);
}
