#pragma once
// The settings table of the settings screen (BACKLOG L-134): the sidebar or
// tabs, search, the rows of features, options and key bindings (Hotkeys
// included), key capture and the footer, and the frame the undocked tool
// views draw in. Its state lives in SettingsTableView.cpp; the screen's core
// forwards input and asks it to draw.
#include "input/Binding.h"
#include "ui/SettingsTable.h"
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <string_view>
class IClientInstance;
class MinecraftUIRenderContext;
#include "ui/TextEdit.h"
namespace lamium::ui::table_view {
// The screen opens again: search, typing and capture end; rows are rebuilt
// keeping the selection.
void open();
// The screen is gone.
void reset();
// Another category is chosen: a search, which spans every category, ends.
void endSearch();
// The category changed: from the top, rows rebuilt.
void enterCategory();
void rebuild(bool keepSelection);

bool searchFocused();
// A point on the header's Close / Back button, as last drawn.
bool onHeaderButton(float x, float y);
// Ctrl+F: the search field takes the typing, its text selected.
void focusSearch();
// Ctrl+K on Hotkeys: Find by key, as its button (L-417).
void findByKey();
// Text from the native keyboard for the search field.
void typeSearch(std::string const& text);
// The search text while it is being typed (null otherwise, also while a key
// is the query) and the mark that it changed (L-172).
TextEdit* searchField();
void searchEdited();
void unfocusSearch();

// A number typed into an option row (screen::number()).
bool editingNumber();
void applyNumber();
void endEditing();
// Flips or steps an option and saves.
void adjustOption(std::string_view id, int direction);

// Key capture for a binding.
bool capturing();
void captureInput(input::Token token, bool down);
void cancelCapture();
// A captured binding is saved with the next frame, outside input events.
void applyBinding();
// Whether (x, y) is on a binding editor button (on the edited row) or Find by
// key's Cancel (footer).
bool onCaptureButton(float x, float y);

void click(float x, float y, bool right);
void key(int key);
void wheel(int step, float x, float y);
// The left button let go: a slider drag ends.
void release();
// The armed reset ends when the screen closes.
void disarm();
glm::vec2 caret();
void render(MinecraftUIRenderContext& context, IClientInstance& client, glm::vec2 size, glm::vec2 pointer);

// The table as last laid out, for the views drawn inside it.
SettingsTable const& layout();
void copyVersion();
// Where a range warning was raised (L-81).
int selectedRow();
// A feature's row, expanded: expand before its category is chosen, select
// after, so the row is there and in view.
void expand(std::string_view featureId);
void selectFeature(std::string_view featureId);
void selectOption(std::string_view optionId);
// Selects the row carrying an action's key, and with `capture` starts its
// capture (L-423); `also` is a row kept in view with it (a stepper's other
// key). False when the shown rows have none.
bool selectAction(input::Action action, bool capture, std::optional<input::Action> also = std::nullopt);
}
