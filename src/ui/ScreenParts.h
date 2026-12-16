#pragma once
// What the settings screen's core (SettingsScreen.cpp) offers the views it
// shows (BACKLOG L-134): the footer message, the one number being typed,
// navigation and closing, and where the player stands. Each view owns its
// own state in its own file (ShapesView, WaypointsView, ...) and reaches the
// rest of the screen only through these. Everything runs on the client
// thread under the screen's lock.
#include "input/Binding.h"
#include "ui/NumberInput.h"
#include "ui/ScrollBar.h"
#include "ui/SettingsTable.h"
#include "ui/ShapesLayout.h"
#include "ui/Widgets.h"
#include <functional>
#include <optional>
#include <string>
#include <string_view>
class IClientInstance;
namespace lamium::ui::screen {
// The client while the screen is open, else null.
IClientInstance* client();

// The footer message every view shows instead of its description: a failed
// save, a refused value. Empty when there is none.
std::string const& message();
void setMessage(std::string text); // a problem: drawn in warning color
// A passing result (copied, cleared, switched): drawn in text color where
// setMessage's would be (DESIGN "Screens": notices inside a screen).
void setInfo(std::string text);
Rgb messageColor();
void clearMessage();
// A range warning goes again once the user moves to another tab, row or
// field (L-81).
void warnRange(std::string text);

// The one number being typed, into whichever stepper is editing.
NumberInput& number();
// The typed number changed: the core asks the editing view to apply it.
void numberTyped();
// The number shows the stored value again: nothing to apply.
void numberReset();
// Applies and ends any typing (a number or a name) in every view.
void finishEditing();
// Esc while typing: drop the edit, keep the stored value (DESIGN "Controls").
void cancelEditing();
// A key while a view's field is being typed into (TextEdit.h editKey): edits
// `field`, or ends the edit; true when the text changed.
bool textKey(TextEdit& field, int key);
// The same for the one number: its change is noted for the editing view.
void numberKey(int key);

bool heldCtrl();
bool heldShift();
bool heldAlt();
// The keys and buttons held now (a binding being captured starts from them).
input::Chord const& heldKeys();
void close();
// Esc on a tool page opened by its key or from the anvil: closes the screen and
// returns true; false when the page was reached from the settings.
bool leaveDirectTool();
void endDirectTool(); // The page's Back button: on to the settings table.
bool directToolOpen(); // A tool page opened by its key: Esc closes the screen.
// Esc and the header button of a tool view (Shapes, Waypoints, Schematics):
// back to the world map it was opened from with the map's view kept, else the
// screen closes (L-486). viewCloseKey() is the button's label.
void leaveView();
bool viewFromMap();
bool viewFromEditor(); // the settings opened from an element of the HUD layout editor (L-487)
std::string_view viewCloseKey();
// General > Saved data, from a tool page's notice (L-343).
void showSavedData();
// The navigation item shown (SettingsNavigation.h nav::), and choosing one.
int currentNav();
void selectNav(int index);
// The calculator panel over the settings; Esc returns (L-220).
void openCalculator();
// Runs a tool from its Open button in the settings table (L-231).
void openTool(input::Action action);
// Tab / Shift+Tab: the next or previous navigation item.
void nextNav(bool back);
// A click on the sidebar or the version in an undocked view; true if it
// was one of them.
bool navClick(float x, float y);
// Every scroll bar's drag (DESIGN "Scrollbars"). Holding a bar moves its
// position to the pointer now and, until the button is released, the screen
// hands `set` the position the pointer asks for each frame. One bar is held
// at a time; `set` must stay valid until release (it writes the view's own
// scroll state). `owner` names that state for scrollHeld.
void holdScrollbar(ScrollBar const& bar, float y, std::function<void(float)> set, void const* owner = nullptr);
// Holds the bar when the press is on it (its own hit zone).
bool pressScrollbar(ScrollBar const& bar, float x, float y, std::function<void(float)> set, void const* owner = nullptr);
// The same for a list layout's list (its onScrollbar zone), whose first row
// is `first`.
bool pressScrollbar(ShapesLayout const& layout, int& first, float x, float y);
// The held bar is the one whose state is `owner` (its thumb stays lit).
bool scrollHeld(void const* owner);
// Flips a boolean option by id ("overlays.shapes").
void toggleOption(std::string_view id);
// Shows a feature's row, expanded, in its settings category.
void showFeatureKeys(std::string_view featureId);
// The settings table as last laid out (undocked views fit inside it).
SettingsTable const& table();
// The factor the settings screens are drawn at (ui::DrawScale); their layout
// and input use unscaled units. Native drawing (3D previews) multiplies by it.
float scale();

// Where the local player stands (block, dimension), if anywhere.
struct Place { int x, y, z, dimension; };
std::optional<Place> standingPlace();
int playerDimension();
std::string dimensionName(int dimension);
// Whether waypoint distances leave height out (the Waypoints setting, L-350).
bool waypointsHorizontal();
// Blocks from the player to the waypoint at (x, y, z), measured as that setting says.
int distanceTo(int x, int y, int z);
// Blocks from the player to the column (x, z), height left out: areas have none.
int horizontalDistanceTo(int x, int z);
}
