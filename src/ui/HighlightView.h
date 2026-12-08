#pragma once
#include "ui/SettingsTable.h"
#include "ui/TextEdit.h"
#include <glm/vec2.hpp>
class MinecraftUIRenderContext;
// Block highlight's list (BACKLOG L-320 step 2) and Entity highlight's
// (L-449): the listed types and a search over every block or entity type.
// Replaces the settings rows while open, like the game-language list. Client
// thread, under the screen's lock.
namespace lamium::ui::highlight_view {
enum class Kind { Blocks, Entities };
// Which list the next begin() opens; kept until changed.
void choose(Kind);
// False (with a footer message) outside a world.
bool begin();
bool opened();
void reset();
// Focus left the window: end a drag, disarm, keep the page open.
void calm();
// The search field. The text keyboard stays claimed while open; Esc only
// ends typing, and typing, an editing key or a click resumes it (L-417).
TextEdit& field();
void focusField();
void edited();
void type(std::string const& text);
// False when the click is outside the view (sidebar, header, footer).
bool click(float x, float y, bool right);
void key(int key);
void wheel(int amount);
void release();
void renderContent(MinecraftUIRenderContext&, SettingsTable const&, glm::vec2 pointer);
}
