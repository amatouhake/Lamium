#include "features/inventory/EnchantOrderGame.h"
#include "features/recipes/ItemList.h"
#include "features/research/ItemScreenProbe.h"
#include "ui/PausedNotice.h"
#include "features/camera/FreeCameraHide.h"
#include "ui/SettingsScreen.h"
#include "settings/Options.h"
#include "ui/SettingsRows.h"
#include "ui/SettingsNavigation.h"
#include "ui/SettingsTable.h"
#include "ui/ShapeEditor.h"
#include "ui/ShapesLayout.h"
#include "ui/ShapesView.h"
#include "features/map/WaypointsView.h"
#include "features/schematic/SchematicsView.h"
#include "ui/ToolViews.h"
#include "ui/ScreenMode.h"
#include "ui/SettingsTableView.h"
#include "ui/HighlightView.h"
#include "ui/EnchantView.h"
#include "ui/LanguageView.h"
#include "ui/SavedDataView.h"
#include "ui/ScreenParts.h"
#include "ui/ScrollDrag.h"
#include "ui/ListViewWidgets.h"
#include "ui/RowPages.h"
#include "ui/WaypointPromptLayout.h"
#include "features/map/SavedData.h"
#include "ui/SavePromptLayout.h"
#include "ui/RadialLayout.h"
#include "ui/Animations.h"
#include "ui/Toast.h"
#include "features/map/WaypointSession.h"
#include "features/map/DimensionSession.h"
#include "app/SessionIds.h"
#include "features/schematic/SchematicSession.h"
#include "features/schematic/Preview.h"
#include "features/schematic/GhostRenderer.h"
#include "features/schematic/SchematicFiles.h"
#include "features/schematic/MaterialAmount.h"
#include "app/Desktop.h"
#include "features/information/SchematicTarget.h"
#include "features/schematic/SchematicItems.h"
#include "features/schematic/Selection.h"
#include "features/schematic/SchematicActions.h"
#include "features/schematic/MenuModel.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/ListTag.h"
#include "mc/deps/nbt/Tag.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/item/ItemStack.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/actor/ItemRenderer.h"
#include "features/map/MapStore.h"
#include "features/map/SharedMapSession.h"
#include "features/map/WorldMap.h"
#include "ui/SearchQuery.h"
#include "ui/CalculatorView.h"
#include "ui/NumberInput.h"
#include "ui/Widgets.h"
#include "overlay/ShapeSession.h"
#include "ui/Localization.h"
#include "app/FrameStages.h"
#include "app/Runtime.h"
#include "app/PlayFrame.h"
#include "app/Desktop.h"
#include "app/Versions.h"
#include "input/CustomInput.h"
#include "features/camera/CameraSessions.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/information/InfoHud.h"
#include "features/information/SaturationHud.h"
#include "features/information/InfoLines.h"
#include "ui/HudEditor.h"
#include <chrono>
#include "mc/client/gui/controls/VisualTree.h"
#include "input/Actions.h"
#include "input/BindingCapture.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/input/KeyboardManager.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/deps/core/math/Vec2.h"
#include "mc/client/gui/screens/SceneFactory.h"
#include "mc/client/gui/screens/UIScene.h"
#include "mc/client/gui/screens/interfaces/ISceneStack.h"
#include "mc/deps/input/MouseAction.h"
#include "mc/world/phys/HitResult.h"
#include <array>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace lamium::ui {
namespace {
using Zone = SettingsTable::Zone;
using Column = SettingsTable::Column;
std::recursive_mutex mutex;
IClientInstance* client = nullptr;
std::shared_ptr<AbstractScene> scene;
std::shared_ptr<AbstractScene> retired; // Popped scene, released next frame.
bool seen = false;
std::chrono::steady_clock::time_point openedAt;
bool closing = false;
std::string error;
bool errorWarns = true;

// Navigation items (SettingsNavigation.h).
constexpr int navCount = nav::count, hotkeysNav = nav::hotkeys, shapesNav = nav::shapes, waypointsNav = nav::waypoints,
    schematicsNav = nav::schematics, worldMapNav = nav::worldMap, hudNav = nav::hud;
// Leaving the HUD layout editor returns to editorReturn.
int editorReturn = 0;
// The settings shown were opened from an element in the editor (L-487):
// leaving them goes back to it there, and the editor keeps what it had.
struct EditorLink { std::optional<HudElementId> element; int page = 0; bool direct = false; };
std::optional<EditorLink> editorLink;
// A tool page (HUD layout and the pages that replace the rows, RowPages.h) opened
// by its key or from the anvil, not from the settings: Esc there returns to
// the game or the anvil, as the calculator and the world map do (L-338).
// Going anywhere else in the settings ends it.
bool directTool = false;
// The screen closes from a page: nothing more is drawn while the scene pops,
// not the table behind the page.
bool pageClosing = false;
bool pendingRelease = false;
scroll_drag::PressOrder pressOrder; // of pendingClick and pendingRelease
SettingsNavigation navigation;
float displayedInverseScale = 0;
// The title screen's "Lamium <version>" entry, as drawn last (L-175).
struct TitleEntry { float x = 0, y = 0, w = 0, h = 0, inverseScale = 0; bool shown = false; };
TitleEntry titleEntry;
ScreenView const* titleView = nullptr;
std::chrono::steady_clock::time_point titleViewSeen;
// Where the pointer was at the last frame, in GUI units. Wheel events carry
// no position, so the pane under the pointer is found from this.
glm::vec2 lastPointer{-1, -1};
// Scroll bar drags are the shared ones (ScrollDrag.h); the screen follows
// and releases them with its own pointer and button.
void followScrollbar(float y) { scroll_drag::follow(y); }
// GUI coordinates; resolved against the layout drawn in the next frame.
struct Click { float x, y; bool right; bool middle = false; }; // middle: only queued over the schematic menu
std::optional<Click> pendingClick;
std::vector<int> pendingKeys;
bool pendingSearch = false; // Ctrl+F, applied with the next frame.
bool pendingKeyFind = false; // Ctrl+K on Hotkeys (L-417), likewise.
bool pendingClose = false;  // The Settings key: every screen closes (L-188, L-486).
NumberInput numberInput;
bool numberDirty = false;

using ShapeZone = ShapesLayout::Zone; // the list-and-detail layout's zones (Schematics view)
bool numericEditing() {
    return table_view::editingNumber() || tool_views::editingNumber() || hud_editor::editingNumber();
}
// Waypoint add prompt (L-60 step 5): replaces the whole panel while open.
struct WaypointPrompt { map::Waypoint draft; SearchQuery name; bool share = false; }; // Off every time (L-502)
std::optional<WaypointPrompt> prompt;
// Schematic save prompt (L-93): replaces the whole panel while open, like the
// waypoint prompt. The steppers move the selected area's corners.
struct SavePrompt {
    schematic::Area area;
    int dimension = 0;
    SearchQuery name;
    bool entities = false;
    bool overwrite = false; // armed after "exists"; the next Save replaces the file
    std::string problem;
    int editCorner = -1, editAxis = -1; // a corner value being typed
    NumberInput value;
};
std::optional<SavePrompt> savePrompt;
// What the keyboard types into: a corner value while one is open, else the name.
TextEdit& saveField(SavePrompt& p) { return p.editAxis >= 0 ? static_cast<TextEdit&>(p.value) : p.name; }
int& cornerValue(SavePrompt& p, int corner, int axis) {
    auto& c = corner == 0 ? p.area.a : p.area.b;
    return axis == 0 ? c.x : axis == 1 ? c.y : c.z;
}
// Enter, Tab or a click elsewhere keeps the typed value; Esc drops it.
void endCornerEdit(SavePrompt& p, bool keep) {
    if (p.editAxis < 0) return;
    if (keep)
        if (auto typed = p.value.committedPrecise(-30000000, 30000000, true)) {
            cornerValue(p, p.editCorner, p.editAxis) = static_cast<int>(*typed);
            schematic::selection::setArea(p.area, p.dimension);
            p.problem.clear();
        }
    p.editCorner = p.editAxis = -1;
}
// The schematic menu (L-93): a ring of categories, then of their items, over
// the world. Replaces the whole panel while open, like the prompts.
struct SchematicMenu {
    int category = -1, hover = -1;
    std::chrono::steady_clock::time_point shown = std::chrono::steady_clock::now(); // when this level appeared
    void show(int level) { category = level; hover = -1; shown = std::chrono::steady_clock::now(); }
};
std::optional<SchematicMenu> schematicMenu;
int schematicMenuClosedAt = -1; // the level shown when it last closed
// World map (L-60): replaces the whole panel; the add prompt opened from it
// returns to it.
bool worldMapOpen = false, promptOnMap = false, pendingMapClose = false;
// The calculator panel (L-171): replaces everything else while open. Opened
// from its settings row, Esc returns there; from its key, Esc closes.
bool calculatorOpen = false, calculatorFromSettings = false;
void enterCalculator(bool fromSettings);
// The text field the keyboard edits now and what tells its owner it changed
// (L-172), in the order text events are routed.
struct FocusedText { TextEdit* field = nullptr; void (*changed)() = nullptr; };
FocusedText focusedText() {
    if (highlight_view::opened()) return {&highlight_view::field(), highlight_view::edited};
    if (language_view::opened()) return {};
    if (saved_data_view::opened()) return {};
    if (table_view::capturing()) return {};
    if (calculatorOpen) return {&calculator_view::field(), calculator_view::edited};
    if (prompt) return {&prompt->name, [] {}};
    if (savePrompt) return {&saveField(*savePrompt), [] { if (savePrompt->editAxis < 0) savePrompt->overwrite = false; }};
    if (worldMapOpen)
        if (auto* field = map::world::nameField()) return {field, [] {}};
    if (auto* field = waypoints_view::nameField()) return {field, waypoints_view::nameEdited};
    if (auto* field = shapes_view::nameField()) return {field, shapes_view::nameEdited};
    if (numericEditing()) return {&numberInput, [] { numberDirty = true; }};
    if (auto* field = table_view::searchField()) return {field, table_view::searchEdited};
    return {};
}
// Caret keys, Delete and Ctrl+V/C act on the focused field (L-172).
bool textEditKey(int key, bool ctrl) {
    return key == 0x25 || key == 0x27 || key == 0x24 || key == 0x23 || key == 0x2e || (ctrl && (key == 0x56 || key == 0x43));
}
bool editText(TextEdit& field, int key, bool ctrl) {
    switch (key) {
    case 0x25: field.left(ctrl); return false;
    case 0x27: field.right(ctrl); return false;
    case 0x24: field.home(); return false;
    case 0x23: field.end(); return false;
    case 0x2e: return field.erase();
    case 0x56: return field.paste(clipboardText());
    case 0x43: copyText(field.value()); return false;
    default: return false;
    }
}
bool mapFromSettings = false;  // Closing the map returns to the settings.
int mapReturn = 0;             // The settings page the map was opened on, shown again when it closes.
bool viewFromMap = false;      // Leaving the tool view shown returns to the map (L-486).
void enterWorldMap(bool fromSettings, bool resume);
struct Wheel { float x, y; int direction; };
std::vector<Wheel> pendingWheels;

bool textHook = false;
bool textKeyboardOwned = false;
bool textKeyboardNumber = false;
input::Chord uiHeld;

tool_views::View const* toolView() { return tool_views::at(navigation.current); }
bool hudEditorView() { return navigation.current == hudNav; }
void selectNav(int index, bool temporary = false) {
    directTool = false;
    // Choosing a category ends a search, which otherwise spans every category.
    table_view::endSearch();
    if (navigation.current == shapesNav && index != shapesNav) shapes_view::leave();
    index = std::clamp(index, 0, navCount - 1);
    if (nav::needsWorld(index) && !(client && client->getLocalPlayer())) { error = translated("worldOnly"); return; }
    viewFromMap = false;
    editorLink.reset();
    if (index == worldMapNav) { enterWorldMap(true, false); return; }
    if (index == hudNav && navigation.current != hudNav) {
        editorReturn = navigation.current;
        hud_editor::reset();
        pendingRelease = false;
    }
    if (index == schematicsNav && navigation.current != schematicsNav) schematics_view::refresh(true);
    navigation.select(index, temporary);
    table_view::enterCategory();
}
// A feature's row, expanded, in its category; temporary: the page the settings open on next stays as it was.
void showFeature(std::string_view featureId, bool temporary) {
    int category = 0;
    for (size_t i = 0; i < sections.size(); ++i) if (sections[i] == featureSection(featureId)) category = static_cast<int>(i) + 1;
    table_view::expand(featureId);
    selectNav(category, temporary);
    table_view::selectFeature(featureId);
}
void openElementSettings() {
    auto const element = hud_editor::selection();
    if (!element) {
        EditorLink const link{std::nullopt, editorReturn, directTool};
        hud_editor::reset();
        showFeature("gameHud", link.direct);
        editorLink = link;
        return;
    }
    // The scale is the one option every element has, under its feature.
    auto const* option = settings::find("hud." + std::string(hudElementKey(*element)) + ".scale");
    if (!option) return;
    EditorLink const link{element, editorReturn, directTool};
    hud_editor::reset();
    showFeature(option->feature, link.direct);
    if (auto row = hud_editor::settingsOption(*element); !row.empty()) table_view::selectOption(row);
    editorLink = link;
}
bool heldCtrl() {
    for (int key : {0x11, 0xa2, 0xa3})
        if (std::find(uiHeld.begin(), uiHeld.end(), input::Token{input::Device::Key, key}) != uiHeld.end()) return true;
    return false;
}
bool heldShift() {
    for (int key : {0x10, 0xa0, 0xa1})
        if (std::find(uiHeld.begin(), uiHeld.end(), input::Token{input::Device::Key, key}) != uiHeld.end()) return true;
    return false;
}
bool heldAlt() {
    for (int key : {0x12, 0xa4, 0xa5})
        if (std::find(uiHeld.begin(), uiHeld.end(), input::Token{input::Device::Key, key}) != uiHeld.end()) return true;
    return false;
}
void observeHeld(input::Token token, bool down) {
    if (token.device == input::Device::Wheel) return;
    if (!down) std::erase(uiHeld, token);
    else if (std::find(uiHeld.begin(), uiHeld.end(), token) == uiHeld.end()) uiHeld.push_back(token);
}
// The key that opened a screen may still be down when the screen starts
// listening. Mark its inputs held so their repeats are not taken for fresh
// presses and close the screen again (L-188, L-229). Mouse tokens map to the
// Windows button codes used by keyDown().
void seedHeld(input::Chord const& chord) {
    for (auto token : chord) {
        int key = token.device == input::Device::Key ? token.code
            : token.device == input::Device::Mouse && token.code >= 1 && token.code <= 5
                ? (token.code <= 2 ? token.code : token.code + 1) : 0;
        if (keyDown(key) && std::find(uiHeld.begin(), uiHeld.end(), token) == uiHeld.end()) uiHeld.push_back(token);
    }
}
// The key that opened a view may still be down; seed its chord so a repeat
// cannot act in the screen it just opened (L-242, same rule as L-229).
void seedOpener(input::Action action) {
    seedHeld(input::effectiveChord(Runtime::instance().preferences().bindings, action));
}
std::array<ll::event::ListenerPtr, 5> listeners;
bool backgroundHook = false;
bool renderHook = false;
bool exitHook = false;
bool entranceHook = false;
thread_local ScreenView* settingsRenderView = nullptr;

// The stack the scene factory pushes to (getCurrentSceneStack left the SDK in 26.60).
Bedrock::NotNullNonOwnerPtr<ISceneStack> sceneStack(IClientInstance& current) {
    return current.getSceneFactory().mUseClientInstanceStack ? current.getClientSceneStack() : current.getMainSceneStack();
}
bool ownsTop() {
    return client && scene && sceneStack(*client)->getTopScene() == scene.get();
}
void releaseTextKeyboard() {
    if (!textKeyboardOwned) return;
    textKeyboardOwned = false;
    if (client) {
        auto& keyboard = client->getKeyboardManager();
        keyboard.disableKeyboard();
        keyboard.releaseKeyboardOwnership();
    }
}
// The settings family (table, language list, Shapes, Waypoints, Schematics)
// lays out in its own units and draws shrunk on a GUI too small for it. The
// world map, calculator, prompts, radial menu and HUD editor keep GUI units.
float screenScale = 1;
bool scaledView() {
    return !calculatorOpen && !worldMapOpen && !prompt && !savePrompt && !schematicMenu && !hudEditorView();
}
float layoutScale() { return scaledView() ? screenScale : 1; }
void syncTextKeyboard(float x, float y) {
    x *= layoutScale(); y *= layoutScale();
    bool wanted = !closing && !table_view::capturing() && (calculatorOpen || highlight_view::opened() || table_view::searchFocused() || numericEditing() || shapes_view::editingName() || waypoints_view::editingName() || prompt
        || savePrompt
        || (worldMapOpen && map::world::editingName()));
    bool number = numericEditing();
    if (textKeyboardOwned && (!wanted || number != textKeyboardNumber)) releaseTextKeyboard();
    if (!wanted || textKeyboardOwned || !client) return;
    auto& keyboard = client->getKeyboardManager();
    if (!keyboard.tryClaimKeyboardOwnership()) return;
    // Drawing a caret alone does not enable the platform's UTF-8/IME path.
    // Lamium owns text and selection; this keyboard supplies insertion events.
    // Seeding its independent edit buffer with our current value leaves stale
    // suffixes when Lamium handles select-all/backspace without native editing.
    bool enabled = keyboard.tryEnableKeyboard({}, number ? 24 : 128, true, false, false, Vec2{x, y}, 20.0f);
    if (!enabled) {
        keyboard.releaseKeyboardOwnership();
        return;
    }
    textKeyboardOwned = true;
    textKeyboardNumber = number;
}
LL_TYPE_INSTANCE_HOOK(SettingsSceneRender, ll::memory::HookPriority::Normal, UIScene,
    &UIScene::$render, void, ScreenContext& context, FrameRenderObject const& object) {
    // Bedrock scene objects do not carry C++ RTTI. Identify the scene through
    // the actual UIScene call, and scope the view to this render invocation.
    // Restoring the previous value also handles nested rendering and exceptions.
    struct RestoreView {
        ScreenView* previous;
        ~RestoreView() { settingsRenderView = previous; }
    } restore{settingsRenderView};
    {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        settingsRenderView = scene.get() == this ? mScreenView.get() : nullptr;
    }
    origin(context, object);
}
LL_TYPE_INSTANCE_HOOK(SettingsWorldBackground, ll::memory::HookPriority::Normal, UIScene,
    &UIScene::$renderGameBehind, bool) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene.get() == this) return true;
    return origin();
}
void clear();
LL_TYPE_INSTANCE_HOOK(SettingsSceneExit, ll::memory::HookPriority::Normal, UIScene,
    &UIScene::$onScreenExit, void, bool isPopping, bool transitions, std::shared_ptr<AbstractScene> next) {
    bool owned;
    {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        owned = scene.get() == this;
    }
    // The native dialog is only our focus owner; its visual exit animation is
    // not rendered. Let it finish exiting without waiting for that animation.
    origin(isPopping, owned ? false : transitions, std::move(next));
    // Popped by anything (Esc, a dimension change, a disconnect): forget it,
    // even if it never rendered, so hotkeys do not stay blocked.
    if (owned && isPopping) {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        // Keep our reference until the next frame: the stack may still be
        // using this scene after the callback returns.
        if (scene.get() == this) { retired = scene; clear(); }
    }
}
LL_TYPE_INSTANCE_HOOK(SettingsSceneEntrance, ll::memory::HookPriority::Normal, UIScene,
    &UIScene::$onScreenEntrance, void, bool revisiting, bool transitions) {
    bool owned;
    {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        owned = scene.get() == this;
    }
    origin(revisiting, owned ? false : transitions);
}
// The first native text events carrying control characters, for checking
// how an IME rewrites its composition (bounded).
void logControlText(std::string const& text) {
    static int logged = 0;
    if (logged >= 12 || std::none_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 32; })) return;
    ++logged;
    std::string shown;
    for (unsigned char c : text) shown += c < 32 ? std::format("\\x{:02x}", c) : std::string(1, static_cast<char>(c));
    try { Runtime::instance().self().getLogger().info("Text input with control characters: {}", shown); } catch (...) {}
}
LL_TYPE_INSTANCE_HOOK(SettingsSearchText, ll::memory::HookPriority::Normal, UIScene,
    &UIScene::$handleTextChar, void, std::string const& text, FocusImpact impact) {
    if (researchTrace::itemScreen::type(text)) return; // L-359 probe: a field under a game screen
    if (recipes::itemList::type(text)) return; // the item list's search field, under a game screen
    if (inventory::enchantOrder::game::anvilTyping()) return; // a level typed beside the anvil: its digits come as keys
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene.get() == this && ownsTop()) {
        // Coalesce native text events before persisting the whole workspace.
        // Never flush the world sidecar from inside a text callback.
        logControlText(text);
        if (calculatorOpen) { calculator_view::type(text); return; }
        if (highlight_view::opened()) { highlight_view::type(text); return; }
        if (prompt) { prompt->name.type(text); return; }
        if (savePrompt) { if (saveField(*savePrompt).type(text) && savePrompt->editAxis < 0) savePrompt->overwrite = false; return; }
        if (worldMapOpen && map::world::editingName()) { map::world::typeText(text); return; }
        if (waypoints_view::editingName()) { waypoints_view::type(text); return; }
        if (shapes_view::editingName()) { shapes_view::type(text); return; }
        if (numericEditing()) { if (numberInput.append(text)) numberDirty = true; return; }
        table_view::typeSearch(text);
        return;
    }
    origin(text, impact);
}
void clear() {
    row_pages::resetAll();
    releaseTextKeyboard();
    numberDirty = false; uiHeld.clear(); client = nullptr;
    table_view::reset();
    scene.reset(); seen = false; closing = false; pageClosing = false; pendingClick.reset(); pendingKeys.clear(); pendingSearch = false;
    pendingKeyFind = false;
    holdToasts(false);
    pendingClose = false; pendingRelease = false; pressOrder.clear();
    // The button may go up where the screen no longer sees it.
    scroll_drag::release();
    // A draft is never kept once the screen is gone.
    shapes_view::reset();
    prompt.reset();
    savePrompt.reset();
    if (schematicMenu) schematicMenuClosedAt = schematicMenu->category;
    schematicMenu.reset();
    if (worldMapOpen) map::world::close();
    worldMapOpen = false; promptOnMap = false; pendingWheels.clear();
    calculatorOpen = false;
    mapFromSettings = false;
    viewFromMap = false;
    editorLink.reset();
    directTool = false;
    waypoints_view::reset();
    schematics_view::reset();
}
// L-81: an out-of-range warning belongs to where it was raised. It goes once
// the user moves to another tab, row, shape or shape field; other messages
// that replaced it stay.
struct WarningPlace {
    int nav, row, shapeField;
    std::optional<overlay::ShapeId> shape;
    bool operator==(WarningPlace const&) const = default;
};
std::optional<std::pair<WarningPlace, std::string>> rangeWarning;
WarningPlace warningPlace() { return {navigation.current, table_view::selectedRow(), shapes_view::fieldSelected(), shapes_view::selected()}; }
void warnRange(std::string text) {
    error = std::move(text);
    rangeWarning = {warningPlace(), error};
}
void dropMovedWarning() {
    if (!rangeWarning) return;
    if (error != rangeWarning->second) rangeWarning.reset();
    else if (warningPlace() != rangeWarning->first) { error.clear(); rangeWarning.reset(); }
}
void applyNumber() {
    if (!numericEditing() || !numberDirty) return;
    numberDirty = false;
    if (hud_editor::editingNumber()) { hud_editor::applyNumber(); return; }
    if (auto const* view = tool_views::editingNumber()) { view->applyNumber(); return; }
    table_view::applyNumber();
}
void finishNumber() {
    // Keeping the edit: a value past either end becomes that end (it was not applied while typed).
    if (numericEditing()) { numberInput.clampOut = true; numberDirty = true; applyNumber(); numberInput.clampOut = false; }
    else applyNumber();
    shapes_view::applyName();
    waypoints_view::applyName();
    releaseTextKeyboard();
    numberDirty = false;
    table_view::endEditing();
    tool_views::endEditing();
    hud_editor::endEditing();
}
void close() {
    row_pages::resetAll();
    releaseTextKeyboard();
    table_view::disarm();
    if (ownsTop()) {
        if (!closing) sceneStack(*client)->schedulePopScreen(1);
        closing = true;
    } else clear();
}

// ---- Where the player stands ----
int playerDimension() {
    auto* player = client ? client->getLocalPlayer() : nullptr;
    return player ? static_cast<int>(player->getDimensionId()) : 0;
}
using screen::Place;
std::optional<Place> standingPlace() {
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return std::nullopt;
    auto feet = player->getFeetPos();
    if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z)) return std::nullopt;
    return Place{static_cast<int>(std::floor(feet.x)), static_cast<int>(std::floor(feet.y)),
                 static_cast<int>(std::floor(feet.z)), playerDimension()};
}
std::string dimensionName(int dimension) { return map::dimensions::label(dimension); }
bool waypointsHorizontal() { return Runtime::instance().snapshot()->map.waypointMeasure == 1; }
int distanceTo(int x, int y, int z) {
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return 0;
    auto feet = player->getFeetPos();
    map::Waypoint at; at.x = x; at.y = y; at.z = z;
    return static_cast<int>(std::lround(map::waypointDistance(at, feet.x, feet.y, feet.z, waypointsHorizontal())));
}
int horizontalDistanceTo(int x, int z) {
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return 0;
    auto feet = player->getFeetPos();
    return static_cast<int>(std::lround(std::hypot(x + .5 - feet.x, z + .5 - feet.z)));
}

// ---- Waypoint add prompt ----
// From the world map the prompt returns to it; otherwise the screen closes.
void endPrompt() {
    if (!promptOnMap) { close(); return; }
    prompt.reset();
    promptOnMap = false;
    releaseTextKeyboard();
}
void commitPrompt() {
    if (!prompt) return;
    auto waypoint = prompt->draft;
    auto const& typed = prompt->name.value();
    if (typed.find_first_not_of(' ') != std::string::npos) waypoint.name = typed;
    // Added as one's own first, which it stays when the server does not take it.
    bool const share = prompt->share && map::waypoints::canShare();
    auto const id = map::waypoints::add(waypoint, true);
    bool const saved = id != 0;
    if (saved && share) map::waypoints::share(id);
    auto said = saved ? translated("waypoint.added", waypoint.name) : translated("waypoint.saveError");
    if (promptOnMap) map::world::notice(std::move(said));
    else showMessageToast(std::move(said));
    endPrompt();
}
void handlePromptKey(int key) {
    if (!prompt) return;
    switch (key) {
    case 0x0d: commitPrompt(); break;
    case 0x1b: endPrompt(); break;
    case 0x09: {
        int step = heldShift() ? -1 : 1;
        int count = static_cast<int>(map::waypointColors.size());
        prompt->draft.color = (map::clampColor(prompt->draft.color) + step + count) % count;
        break;
    }
    }
}
bool promptShares() { return prompt && prompt->share && map::waypoints::canShare(); }
void handlePromptClick(float x, float y, glm::vec2 size) {
    if (!prompt) return;
    auto hit = WaypointPromptLayout::at(size.x, size.y).hit(x, y);
    using Part = WaypointPromptLayout::Part;
    if (hit.part == Part::Swatch) prompt->draft.color = hit.swatch;
    else if (hit.part == Part::Temporary) prompt->draft.temporary = !prompt->draft.temporary;
    else if (hit.part == Part::Share) prompt->share = !prompt->share && map::waypoints::canShare();
    else if (hit.part == Part::Add) commitPrompt();
    else if (hit.part == Part::Cancel) endPrompt();
}
void renderPrompt(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) {
    auto l = WaypointPromptLayout::at(size.x, size.y);
    using L = WaypointPromptLayout;
    panel(context, l.left, l.top, L::width, L::height, opacity::screen);
    frame(context, l.left, l.top, L::width, L::height, palette::white, .14f);
    float x = l.left + L::pad;
    label(context, x, l.titleY(), l.inner(), translated("waypoint.add"));
    auto const& d = prompt->draft;
    label(context, x, l.whereY(), l.inner(), std::format("{}, {}, {}  {}", d.x, d.y, d.z, dimensionName(d.dimension)), palette::dim);
    drawTextField(context, x, l.fieldY(), l.inner(), L::fieldHeight, true, &prompt->name, {});
    for (int i = 0; i < L::swatches; ++i) {
        auto c = map::waypointColors[static_cast<size_t>(i)];
        float sx = l.swatchX(i), sy = l.swatchY();
        if (i == map::clampColor(d.color)) frame(context, sx - 2, sy - 2, L::swatch + 4, L::swatch + 4, palette::white);
        fill(context, sx, sy, L::swatch, L::swatch, Rgb{map::channel(c, 0) / 255.f, map::channel(c, 1) / 255.f, map::channel(c, 2) / 255.f});
        frame(context, sx, sy, L::swatch, L::swatch, palette::shade, .6f);
    }
    auto hover = l.hit(pointer.x, pointer.y).part;
    label(context, x, l.temporaryY() + boxTextInset(), l.inner() - L::switchWidth - 4, translated("waypoint.temporary"),
        hover == L::Part::Temporary ? palette::text : palette::dim);
    toggleSwitch(context, l.switchX(), l.temporaryY() + (L::rowHeight - switchHeight) / 2, d.temporary);
    bool const canShare = map::waypoints::canShare();
    label(context, x, l.shareY() + boxTextInset(), l.inner() - L::switchWidth - 4, translated("waypoint.share"),
        !canShare ? palette::faint : hover == L::Part::Share ? palette::text : palette::dim);
    toggleSwitch(context, l.switchX(), l.shareY() + (L::rowHeight - switchHeight) / 2, promptShares(), 1, canShare);
    auto button = [&](float bx, std::string text, bool primary, bool over) {
        drawButton(context, bx, l.buttonY(), L::buttonWidth, L::buttonHeight, std::move(text), over,
            primary ? ButtonKind::Primary : ButtonKind::Plain);
    };
    button(l.addX(), translated("waypoint.addButton"), true, hover == WaypointPromptLayout::Part::Add);
    button(l.cancelX(), translated("waypoint.cancelButton"), false, hover == WaypointPromptLayout::Part::Cancel);
    auto const refused = map::waypoints::cannotShare();
    label(context, x, l.hintY(), l.inner(), translated(refused.empty() ? "waypoint.hint" : refused), palette::faint);
    context.flushText(0, std::nullopt);
}
// ---- Schematic menu ----
// The ring is sized from the widest name and the widest center line of
// every level, measured when drawn, so it keeps its size and place while
// moving between levels. Small, everything is drawn at this scale.
constexpr float menuSmallScale = .8f;
RadialLayout::Sizes menuSizes{96, 26, 130, 64};
RadialLayout menuLayout(glm::vec2 size) {
    int count = schematicMenu && schematicMenu->category >= 0
        ? static_cast<int>(schematic::menu::categories[static_cast<size_t>(schematicMenu->category)].items.size())
        : static_cast<int>(schematic::menu::categories.size());
    return RadialLayout::at(size.x, size.y, count, menuSizes, Runtime::instance().preferences().schematic.menuSmall);
}
bool isKeyOf(input::Action action, int key) {
    auto chord = input::effectiveChord(Runtime::instance().preferences().bindings, action);
    return chord.size() == 1 && chord[0].device == input::Device::Key && chord[0].code == key;
}
// Leaves the menu for a view of the same screen (a tab, the save prompt, keys).
void leaveMenu() {
    if (schematicMenu) schematicMenuClosedAt = schematicMenu->category;
    schematicMenu.reset();
}
void openSchematicTab(schematics_view::Tab tab) {
    leaveMenu();
    selectNav(schematicsNav, true);
    schematics_view::refresh(true);
    schematics_view::show(tab);
}
void runMenuItem(schematic::menu::Item const& item, int amount) {
    namespace menu = schematic::menu;
    using C = menu::Command;
    if (!client) return;
    if (!Runtime::instance().preferences().schematic.enabled && !menu::worksWhileOff(item)) {
        showMessageToast(translated("schematic.offMenu"));
        return;
    }
    if (item.stepper()) { schematic::actions::step(*client, std::get<menu::Stepper>(item.what), amount ? amount : 1); return; }
    if (amount) return; // The wheel only changes steppers.
    auto command = std::get<menu::Command>(item.what);
    menu::Target target{};
    if (menu::choosesTarget(command, target)) {
        schematic::actions::setTarget(*client, target);
        schematicMenu->show(menu::moveCategory);
        return;
    }
    // As the item's key would: a toast says the new state, seen once the menu closes (L-339).
    auto toggle = [](char const* id, char const* name) {
        table_view::adjustOption(id, 1);
        auto const& now = Runtime::instance().preferences().schematic;
        bool on = id == std::string_view("schematic.hud") ? now.hud : id == std::string_view("schematic.mistakeMarks") ? now.mistakeMarks
            : now.enabled;
        showMessageToast(translated(name) + ": " + translated(on ? "on" : "off"));
    };
    switch (command) {
    case C::ToggleHud: toggle("schematic.hud", "schematic.menu.toggleHud"); return;
    case C::ToggleMarks: toggle("schematic.mistakeMarks", "schematic.menu.toggleMarks"); return;
    case C::ToggleFeature: toggle("schematic.enabled", "schematic.menu.toggleFeature"); return;
    case C::SaveArea: {
        auto state = schematic::selection::current();
        auto area = state.area();
        if (!area) { showMessageToast(translated("schematic.toast.noArea")); return; }
        leaveMenu();
        savePrompt = SavePrompt{*area, state.dimension, {}, false, false, {}};
        savePrompt->name.append("schematic");
        savePrompt->name.selectAll();
        return;
    }
    case C::PlaceFile: openSchematicTab(schematics_view::Tab::Files); return;
    case C::PlacedList: openSchematicTab(schematics_view::Tab::Placements); return;
    case C::CheckTab: openSchematicTab(schematics_view::Tab::Verify); return;
    case C::MaterialsTab: openSchematicTab(schematics_view::Tab::Materials); return;
    case C::KeySettings: leaveMenu(); screen::showFeatureKeys("schematic"); return;
    case C::NearestMistake:
        // Its marker is in the world: close so it can be followed.
        schematic::actions::run(*client, command);
        close();
        return;
    default: schematic::actions::run(*client, command); return;
    }
}
// Middle click on an item (L-423): its key row in the key settings, with the
// capture started when unbound. Left as the Key settings item leaves, so Esc
// goes to the world.
// Binding works with Schematics off too, so this skips runMenuItem's gate.
void showItemKey(int hit) {
    namespace menu = schematic::menu;
    if (schematicMenu->category < 0 || hit < 0) return;
    auto items = menu::categories[static_cast<size_t>(schematicMenu->category)].items;
    if (hit >= static_cast<int>(items.size())) return;
    auto const preferences = Runtime::instance().preferences();
    auto const& item = items[static_cast<size_t>(hit)];
    auto target = menu::keyToSet(item, [&](input::Action a) { return !input::effectiveChord(preferences.bindings, a).empty(); });
    if (target.action == menu::noKey) return;
    // A stepper's other key shows too (its row is just below in the menu's order).
    auto other = target.action == item.key ? item.keyBack : item.key;
    leaveMenu();
    screen::showFeatureKeys(keyFeature(target.action));
    table_view::selectAction(target.action, target.capture,
        other == menu::noKey ? std::nullopt : std::optional<input::Action>{other});
}
// `hit` is the item under the click itself: the pointer may have moved since.
void handleMenuClick(bool right, bool middle, int hit) {
    if (!schematicMenu) return;
    if (middle) { showItemKey(hit); return; }
    if (right) {
        if (schematicMenu->category >= 0) schematicMenu->show(-1);
        else close();
        return;
    }
    int hover = hit;
    if (hover < 0) return;
    if (schematicMenu->category < 0) { schematicMenu->show(hover); return; }
    auto items = schematic::menu::categories[static_cast<size_t>(schematicMenu->category)].items;
    if (hover < static_cast<int>(items.size())) runMenuItem(items[static_cast<size_t>(hover)], 0);
}
void handleMenuWheel(int direction) {
    if (!schematicMenu || schematicMenu->category < 0 || schematicMenu->hover < 0) return;
    auto items = schematic::menu::categories[static_cast<size_t>(schematicMenu->category)].items;
    if (schematicMenu->hover < static_cast<int>(items.size())) runMenuItem(items[static_cast<size_t>(schematicMenu->hover)], direction);
}
void handleMenuKey(int key) {
    if (key == 0x1b || isKeyOf(input::Action::SchematicMenu, key)) close();
}
// What an item shows under its name: a stepper's value or a switch's state.
std::string menuValue(schematic::menu::Item const& item) {
    namespace menu = schematic::menu;
    if (item.stepper()) return schematic::actions::value(std::get<menu::Stepper>(item.what));
    auto const preferences = Runtime::instance().preferences();
    auto set = schematic::session::current();
    auto const* p = set.selected >= 0 && set.selected < static_cast<int>(set.placements.size())
        ? &set.placements[static_cast<size_t>(set.selected)] : nullptr;
    switch (std::get<menu::Command>(item.what)) {
    case menu::Command::ToggleHud: return translated(preferences.schematic.hud ? "on" : "off");
    case menu::Command::ToggleMarks: return translated(preferences.schematic.mistakeMarks ? "on" : "off");
    case menu::Command::ToggleFeature: return translated(preferences.schematic.enabled ? "on" : "off");
    case menu::Command::ToggleShown: return p ? translated(p->visible ? "on" : "off") : std::string{};
    case menu::Command::ToggleEntities: return p ? translated(p->entities ? "on" : "off") : std::string{};
    case menu::Command::ToggleExtras: return p ? translated(p->countExtras ? "schematic.extras.show" : "schematic.extras.ignore") : std::string{};
    default: return {};
    }
}
// Drawn with the same parts as Lamium's screens: panel items with the
// selection's green frame, standard labels, a center panel with a rule
// under its title.
void renderSchematicMenu(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) {
    namespace menu = schematic::menu;
    auto const preferences = Runtime::instance().preferences();
    static constexpr std::array<float, 3> dims{0.f, .12f, .35f};
    float dim = dims[static_cast<size_t>(std::clamp(preferences.schematic.menuBackground, 0, 2))];
    if (dim > 0) fill(context, 0, 0, size.x, size.y, palette::shade, dim);
    float s = preferences.schematic.menuSmall ? menuSmallScale : 1.f;
    auto width = [&](std::string const& text) { return textWidthScaled(context, text, s); };
    static constexpr std::array<char const*, 5> targets{"schematic.target.placement", "schematic.target.corner1",
        "schematic.target.corner2", "schematic.target.area", "schematic.target.none"};
    static constexpr std::array<char const*, 7> hints{"schematic.menu.hintList", "schematic.menu.hintClose", "schematic.menu.hintStep",
        "schematic.menu.hintStepClick", "schematic.menu.hintRun", "schematic.menu.hintKeys", "schematic.menu.hintBack"};
    // Sizes for every level at once, so nothing moves between levels.
    float widest = 72 * s, centerWide = 100 * s;
    for (auto const& category : menu::categories) {
        widest = std::max(widest, width(translated(category.label)) + 16 * s);
        centerWide = std::max(centerWide, width(translated(category.label)) + 16 * s);
        for (auto const& item : category.items) widest = std::max(widest, width(translated(item.label)) + 16 * s);
    }
    // The keys for an item (L-238): bound ones only, forward / back. Drawn
    // under the item (L-423), not in the center, so a long chord cannot widen it.
    // One part per bound key; Unbound alone when none is, nothing for an item without a key.
    auto keyLine = [&](menu::Item const& item) {
        std::vector<std::string> parts;
        for (auto action : {item.key, item.keyBack}) {
            if (action == menu::noKey || !client) continue;
            auto chord = input::effectiveChord(preferences.bindings, action);
            if (!chord.empty()) parts.push_back(bindingChordName(*client, chord));
        }
        if (parts.empty() && item.key != menu::noKey) parts.push_back(translated("unbound")); // Under the item it needs no "Keys:".
        return parts;
    };
    for (auto const* key : hints) centerWide = std::max(centerWide, width(translated(key)) + 16 * s);
    for (auto const* key : targets) centerWide = std::max(centerWide, width(translated("schematic.menu.target", translated(key))) + 16 * s);
    float line = 11 * s, title = 16 * s;
    // Five lines: Move's target, a stepper's two hints, the middle click, back.
    menuSizes = {widest, RadialLayout::itemHeight(s), centerWide, title + 3 * s + 5 * line + 3 * s};
    auto l = menuLayout(size);
    int hover = l.hit(pointer.x, pointer.y);
    bool list = schematicMenu->category < 0;
    // Lamium's Animations setting decides whether the ring spreads out.
    float opened = client && !animationsOn(*client) ? 1.f
        : RadialLayout::spread(std::chrono::duration<float>(std::chrono::steady_clock::now() - schematicMenu->shown).count());
    auto const& category = list ? menu::categories[0] : menu::categories[static_cast<size_t>(schematicMenu->category)];
    menu::Item const* hovered = nullptr;
    float hoveredBottom = 0;
    float textInset = boxTextInset() * s;
    for (int i = 0; i < l.count; ++i) {
        std::string name, value;
        if (list) name = translated(menu::categories[static_cast<size_t>(i)].label);
        else {
            auto const& item = category.items[static_cast<size_t>(i)];
            name = translated(item.label);
            value = menuValue(item);
            if (i == hover) hovered = &item;
        }
        float h = value.empty() ? 16 * s : menuSizes.itemHeight;
        float x = std::round(l.itemX(i, opened) - widest / 2), y = std::round(l.itemY(i, opened) - h / 2);
        if (i == hover) hoveredBottom = y + h;
        panel(context, x, y, widest, h, opacity::screen * opened);
        frame(context, x, y, widest, h, palette::white, .14f * opened);
        rowBackground(context, x, y, widest, h, i == hover && opened >= 1, false);
        // Text once the plates are mostly in: it cannot fade with them.
        if (opened < .4f) continue;
        labelScaled(context, x + 4, y + 3 * s + textInset, widest - 8, name, s, palette::text, Align::Center);
        if (!value.empty()) labelScaled(context, x + 4, y + 14 * s + textInset, widest - 8, value, s, palette::dim, Align::Center);
    }
    // The center: where the menu is, what Move moves, and what each button does.
    std::vector<std::pair<std::string, Rgb>> lines;
    if (!list && schematicMenu->category == menu::moveCategory) {
        static constexpr std::array<Rgb, 5> colors{palette::accent, palette::cornerOne, palette::cornerTwo, palette::white,
            palette::faint};
        auto t = static_cast<size_t>(schematic::actions::target());
        lines.push_back({translated("schematic.menu.target", translated(targets[t])), colors[t]});
    }
    auto hint = [&](char const* key) { lines.push_back({translated(key), palette::faint}); };
    if (list) { hint("schematic.menu.hintList"); hint("schematic.menu.hintClose"); }
    else {
        if (hovered && hovered->stepper()) { hint("schematic.menu.hintStep"); hint("schematic.menu.hintStepClick"); }
        else if (hovered) hint("schematic.menu.hintRun");
        if (hovered && hovered->key != menu::noKey) hint("schematic.menu.hintKeys"); // L-423
        hint("schematic.menu.hintBack");
    }
    float cw = menuSizes.centerWidth, ch = menuSizes.centerHeight;
    float cx = std::round(l.cx - cw / 2), cy = std::round(l.cy - ch / 2);
    panel(context, cx, cy, cw, ch, opacity::screen);
    frame(context, cx, cy, cw, ch, palette::white, .14f);
    labelScaled(context, cx + 4, cy + 4 * s + textInset, cw - 8, translated(list ? "schematic.menu.title" : category.label), s,
        palette::text, Align::Center);
    fill(context, cx + 1, cy + title, cw - 2, 1, palette::white, .14f);
    float y = cy + title + 3 * s;
    for (auto const& [text, color] : lines) {
        labelScaled(context, cx + 4, y + textInset, cw - 8, text, s, color, Align::Center);
        y += line;
    }
    float below = std::round(l.cy + l.ry + menuSizes.itemHeight / 2 + 4), above = std::round(l.cy - l.ry - menuSizes.itemHeight / 2 - 4);
    auto note = [&](std::string const& text, Rgb color, bool card, bool top) {
        std::vector<std::string> parts;
        for (size_t start = 0;;) {
            auto end = text.find('\n', start);
            parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        float tw = 0;
        for (auto const& part : parts) tw = std::max(tw, width(part) + 10);
        tw = std::min(tw, size.x - 8);
        float th = line * static_cast<float>(parts.size()) + 2;
        float tx = std::round(std::clamp(l.cx - tw / 2, 4.f, size.x - tw - 4));
        float ty = top ? above - th : below;
        if (!top && ty + th > size.y) ty = above - th;
        if (card) panel(context, tx, ty, tw, th, opacity::screen);
        for (size_t i = 0; i < parts.size(); ++i)
            labelScaled(context, tx + 5, ty + 1 + textInset + line * static_cast<float>(i), tw - 10, parts[i], s, color, Align::Center);
    };
    // Under the hovered item, on a card so it reads over a bright world: its
    // keys, or Unbound (L-423). Once the ring has settled, like the hover.
    // A card too wide to keep off the center panel (a long chord on both of a
    // stepper's keys) puts each key on its own line.
    if (auto parts = hovered && opened >= 1 ? keyLine(*hovered) : std::vector<std::string>{}; !parts.empty()) {
        std::vector<std::string> lines{parts.size() > 1 ? parts[0] + " / " + parts[1] : parts[0]};
        float ty = hoveredBottom + 3 * s;
        auto fit = [&](std::vector<std::string> const& shown, float& tw, float& th) {
            tw = 0;
            for (auto const& text : shown) tw = std::max(tw, width(text));
            tw = std::min(tw + 10, size.x - 8);
            th = line * static_cast<float>(shown.size()) + 2;
            return l.cardX(hover, tw, ty, th, menuSizes, size.x);
        };
        float tw = 0, th = 0, tx = fit(lines, tw, th);
        if (parts.size() > 1 && (l.cardReachesCenter(tx, tw, ty, th, menuSizes) || width(lines[0]) + 10 > size.x - 8)) {
            lines = parts;
            tx = fit(lines, tw, th);
        }
        panel(context, tx, ty, tw, th, opacity::screen);
        for (size_t i = 0; i < lines.size(); ++i) {
#ifdef LAMIUM_LABEL_TRACE
            labelTraceMarks = true;
#endif
            labelScaled(context, tx + 5, ty + 1 + textInset + line * static_cast<float>(i), tw - 10, lines[i], s, palette::text,
                Align::Center);
#ifdef LAMIUM_LABEL_TRACE
            labelTraceMarks = false;
#endif
        }
        below = std::max(below, ty + th + 3); // The bottom item's card pushes the toast down.
    }
    // The game's toasts are not drawn over this screen: what an item just
    // did (or why it did nothing, such as no area yet) shows under the ring.
    if (auto toast = currentToggleToast(toastNow()))
        note(toast->plain ? toast->text : toast->text + ": " + translated(toast->on ? "on" : "off"),
            toast->warning ? palette::warning : palette::text, true, false);
    // Above the ring: a quiet pointer to the adjust key while it is unbound.
    if (hovered && hovered->stepper() && schematic::menu::repeatable(std::get<menu::Stepper>(hovered->what))
        && input::effectiveChord(preferences.bindings, input::Action::AdjustSchematic).empty())
        note(translated("schematic.menu.hintAdjust"), palette::dim, false, true);
    context.flushText(0, std::nullopt);
}
// ---- Schematic save prompt ----
void commitSave() {
    if (!savePrompt) return;
    auto& p = *savePrompt;
    // While a save runs, the button stops it.
    if (schematic::ghosts::saveStatus()) { schematic::ghosts::stopSaving(); return; }
    auto file = schematic::schematicFileName(p.name.value());
    if (file.empty()) { p.problem = translated("schematic.save.noName"); return; }
    if (p.area.cells() > schematic::maxCells) { p.problem = translated("schematic.save.tooLarge", p.area.cells(), schematic::maxCells); return; }
    auto path = schematic::session::folder() / std::filesystem::u8path(file);
    std::error_code code;
    if (std::filesystem::exists(path, code) && !p.overwrite) {
        p.overwrite = true;
        p.problem = translated("schematic.save.exists", file);
        return;
    }
    if (!schematic::ghosts::save({p.area, p.dimension, p.entities, path, file})) { p.problem = translated("schematic.save.busy"); return; }
    // The area stays chosen, so it can be saved again after more building.
    showMessageToast(translated("schematic.save.started", file));
    close();
}
void handleSavePromptKey(int key) {
    if (!savePrompt) return;
    if (savePrompt->editAxis >= 0) {
        if (key == 0x0d || key == 0x09) endCornerEdit(*savePrompt, true);
        else if (key == 0x1b) endCornerEdit(*savePrompt, false);
        return;
    }
    if (key == 0x0d) commitSave();
    else if (key == 0x1b) close();
}
void handleSavePromptClick(float x, float y, glm::vec2 size) {
    if (!savePrompt) return;
    auto& p = *savePrompt;
    auto hit = SavePromptLayout::at(size.x, size.y).hit(x, y);
    using Part = SavePromptLayout::Part;
    bool sameValue = hit.part == Part::Value && hit.corner == p.editCorner && hit.axis == p.editAxis;
    if (!sameValue) endCornerEdit(p, true);
    switch (hit.part) {
    case Part::Value:
        if (!sameValue) {
            p.editCorner = hit.corner; p.editAxis = hit.axis;
            p.value.beginPrecise(cornerValue(p, hit.corner, hit.axis));
        }
        break;
    case Part::Minus: case Part::Plus: {
        int step = (hit.part == Part::Plus ? 1 : -1) * (heldShift() ? 10 : 1);
        cornerValue(p, hit.corner, hit.axis) += step;
        // The frame in the world follows at once.
        schematic::selection::setArea(p.area, p.dimension);
        p.problem.clear();
        break;
    }
    case Part::Entities: p.entities = !p.entities; break;
    case Part::Save: commitSave(); break;
    case Part::Cancel: close(); break;
    case Part::Clear:
        schematic::selection::clear();
        close();
        break;
    default: break;
    }
}
void renderSavePrompt(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) {
    auto& p = *savePrompt;
    auto l = SavePromptLayout::at(size.x, size.y);
    using L = SavePromptLayout;
    panel(context, l.left, l.top, L::width, L::height(), opacity::screen);
    frame(context, l.left, l.top, L::width, L::height(), palette::white, .14f);
    float x = l.left + L::pad;
    auto hover = l.hit(pointer.x, pointer.y);
    label(context, x, l.titleY(), l.inner(), translated("schematic.save.title"));
    for (int corner = 0; corner < 2; ++corner) {
        float y = l.cornerY(corner);
        auto const& c = corner == 0 ? p.area.a : p.area.b;
        // In the colors of the corner blocks in the world.
        label(context, x, y + boxTextInset(), L::labelWidth - 4, translated(corner == 0 ? "schematic.save.corner1" : "schematic.save.corner2"),
            corner == 0 ? palette::cornerOne : palette::cornerTwo);
        for (int axis = 0; axis < 3; ++axis) {
            float cx = l.cellX(axis), w = l.cellWidth();
            int value = axis == 0 ? c.x : axis == 1 ? c.y : c.z;
            bool overMinus = hover.part == L::Part::Minus && hover.corner == corner && hover.axis == axis;
            bool overPlus = hover.part == L::Part::Plus && hover.corner == corner && hover.axis == axis;
            static constexpr std::array<char const*, 3> axes{"X", "Y", "Z"};
            bool typing = p.editCorner == corner && p.editAxis == axis;
            drawStepper(context, cx, y, w, L::rowHeight, true, std::format("{} {}", axes[static_cast<size_t>(axis)], value),
                {.editing = typing ? &p.value : nullptr, .hot = overMinus ? -1 : overPlus ? 1 : 0, .cell = L::step});
        }
    }
    auto s = p.area.size();
    label(context, x, l.sizeY(), l.inner(), translated("schematic.save.size", s.x, s.y, s.z, p.area.cells()), palette::dim);
    drawTextField(context, x, l.fieldY(), l.inner(), L::fieldHeight, p.editAxis < 0, &p.name, p.name.value());
    auto file = schematic::schematicFileName(p.name.value());
    label(context, x, l.whereY(), l.inner(), translated("schematic.save.where", file.empty() ? std::string("-") : file), palette::faint);
    label(context, x, l.entitiesY() + boxTextInset(), l.inner() - L::switchWidth - 4, translated("schematic.save.entities"),
        hover.part == L::Part::Entities ? palette::text : palette::dim);
    toggleSwitch(context, l.switchX(), l.entitiesY() + (L::rowHeight - switchHeight) / 2, p.entities);
    auto running = schematic::ghosts::saveStatus();
    if (running) {
        int percent = running->total ? static_cast<int>(running->done * 100 / running->total) : 0;
        label(context, x, l.statusY(), l.inner(), translated(running->waiting ? "schematic.save.progressWaiting" : "schematic.save.progress",
            running->file, percent), running->waiting ? palette::warning : palette::dim);
    } else if (!p.problem.empty()) label(context, x, l.statusY(), l.inner(), p.problem, palette::warning);
    // Save onto an existing file is press twice: the first press finds it and arms Overwrite.
    auto saveText = translated(running ? "schematic.save.stop" : p.overwrite ? "schematic.save.overwrite" : "schematic.save.button");
    if (p.overwrite && !running)
        drawDangerButton(context, l.saveX(), l.buttonY(), L::buttonWidth, L::buttonHeight, saveText, hover.part == L::Part::Save, true);
    else drawButton(context, l.saveX(), l.buttonY(), L::buttonWidth, L::buttonHeight, saveText, hover.part == L::Part::Save,
        running ? ButtonKind::Plain : ButtonKind::Primary);
    drawButton(context, l.clearX(), l.buttonY(), L::buttonWidth, L::buttonHeight, translated("schematic.save.clear"),
        hover.part == L::Part::Clear);
    drawButton(context, l.cancelX(), l.buttonY(), L::buttonWidth, L::buttonHeight, translated("schematic.save.cancel"),
        hover.part == L::Part::Cancel);
    paragraph(context, x, l.hintY(), l.inner(), translated("schematic.save.hint"), 3, palette::faint);
    label(context, x, l.keysY(), l.inner(), translated("schematic.save.keys"), palette::faint);
    context.flushText(0, std::nullopt);
}
void enterCalculator(bool fromSettings) {
    finishNumber();
    table_view::unfocusSearch();
    calculatorOpen = true;
    calculatorFromSettings = fromSettings;
    calculator_view::begin(fromSettings);
}
void enterWorldMap(bool fromSettings, bool resume) {
    if (!client) return;
    finishNumber();
    worldMapOpen = true;
    pendingMapClose = false;
    if (!fromSettings) seedHeld(input::effectiveChord(Runtime::instance().preferences().bindings, input::Action::OpenWorldMap));
    mapFromSettings = fromSettings;
    if (fromSettings && !resume) mapReturn = navigation.current;
    viewFromMap = false;
    map::world::open(*client, resume);
}
bool isWorldMapPress(input::Token token) {
    auto chord = input::effectiveChord(Runtime::instance().preferences().bindings, input::Action::OpenWorldMap);
    return input::completesMenuBinding(chord, uiHeld, token);
}
void handleMapRequest(map::world::Request const& request) {
    using Kind = map::world::Request::Kind;
    switch (request.kind) {
    case Kind::CloseAll:
        close();
        break;
    case Kind::Close:
        if (!mapFromSettings) { close(); break; }
        map::world::close();
        worldMapOpen = false;
        mapFromSettings = false;
        table_view::rebuild(true);
        break;
    case Kind::AddWaypoint:
        prompt = WaypointPrompt{request.draft, {}};
        prompt->draft.temporary = map::waypoints::current().lastTemporary;
        prompt->name.append(prompt->draft.name);
        prompt->name.selectAll();
        promptOnMap = true;
        break;
    case Kind::OpenWaypoints: {
        bool fromSettings = mapFromSettings;
        map::world::close();
        worldMapOpen = false;
        selectNav(waypointsNav, !fromSettings);
        mapFromSettings = fromSettings;
        viewFromMap = true;
        waypoints_view::refresh();
        if (request.mark) waypoints_view::select(request.mark);
        break;
    }
    case Kind::OpenSchematic: {
        // The Placed tab with the placement chosen on the map, if it is still there.
        bool fromSettings = mapFromSettings;
        map::world::close();
        worldMapOpen = false;
        selectNav(schematicsNav, !fromSettings);
        mapFromSettings = fromSettings;
        viewFromMap = true;
        schematics_view::refresh(true);
        schematics_view::show(schematics_view::Tab::Placements);
        if (request.mark) schematics_view::showPlacement(request.mark->id);
        break;
    }
    case Kind::OpenSavedData:
        map::world::close();
        worldMapOpen = false;
        mapFromSettings = false;
        screen::showSavedData();
        break;
    case Kind::OpenSettings: {
        // The map's own row; leaving the settings returns to the map (L-487).
        bool const fromSettings = mapFromSettings;
        map::world::close();
        worldMapOpen = false;
        showFeature("worldMap", !fromSettings);
        mapFromSettings = fromSettings;
        viewFromMap = true;
        break;
    }
    case Kind::OpenShape: {
        bool fromSettings = mapFromSettings;
        map::world::close();
        worldMapOpen = false;
        selectNav(shapesNav, !fromSettings);
        mapFromSettings = fromSettings;
        viewFromMap = true;
        shapes_view::refresh();
        if (request.mark) shapes_view::select(request.mark->id);
        break;
    }
    default: break;
    }
}
bool hudView(ScreenView const& view) {
    auto const& tree = view.mVisualTree;
    return tree && std::string_view(*tree->mRootControlName).ends_with(".hud_screen");
}
void render(ll::event::UIRenderEvent& event) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    auto& context = event.uiRenderContext();
    auto& current = context.mClient;
    auto& view = event.screenView();
    glm::vec2 size = view.mSize;
    if (!scene) {
        // The gameplay screen renders four views per frame (crosshair, hud,
        // debug, toast). Drawing on each stacked translucent fills four times,
        // so draw once, on the HUD view itself.
        if (gameplayScreen(current.getScreenName()) && hudView(view)) {
            auto const published = Runtime::instance().snapshot();
            auto const& settings = published->information;
            // Play's per-frame work rides on this draw instead of a hook of
            // its own: the HUD view is drawn once every frame of play, hidden
            // HUD included, and only then. First, so the HUD shows this
            // frame's state (AGENTS.md rule 5).
            { LAMIUM_STAGE(PlayFrame); playFrame(context.mClient); }
            LAMIUM_STAGE(Hud);
            information::noteHotbar(view); // Before the HUD: the offhand slot may hang from it.
            auto drawn = information::drawHud(context,size.x,size.y,settings);
            information::noteCoveredVanilla(view,drawn,settings);
            paused_notice::frame(*published);
            if (!current.getOptions().getHideHud() && !camera::freeCameraHide::hudHidden()) {
                information::drawSaturation(context,view,settings);
            }
        } else if (current.getScreenName() == "start_screen" && !current.getLocalPlayer()) {
            // The title screen renders several views per frame; drawing on each
            // stacked the band nearly opaque. Keep to one view while it lasts.
            auto now = std::chrono::steady_clock::now();
            if (titleView != &view && titleView && now - titleViewSeen < std::chrono::milliseconds(250)) return;
            titleView = &view;
            titleViewSeen = now;
            // On a dark band like LeviLamina's version line, stacked right on
            // top of it in the same corner; height, opacity and text place were
            // measured from screenshots (2026-10-14). The band is the click target.
            auto text = "Lamium " + lamiumVersion();
            constexpr float h = 11.75f;
            float w = textWidth(context, text) + 3.5f;
            titleEntry = {size.x - w, size.y - 2 * h, w, h, current.getGuiData()->mInvGuiScale, true};
            glm::vec2 pointer = view.mPointerLocationPrevious;
            bool over = pointer.x >= titleEntry.x && pointer.x < titleEntry.x + w && pointer.y >= titleEntry.y
                && pointer.y < titleEntry.y + h;
            fill(context, titleEntry.x, titleEntry.y, w, h, palette::shade, over ? .7f : .53f);
            // Plain white without Lamium's shadow, as LeviLamina's line.
            labelScaled(context, titleEntry.x + 1.75f, titleEntry.y + 2.5f, w, text, 1.f, palette::white, Align::Left, false);
            if (over) fill(context, titleEntry.x + 1.75f, titleEntry.y + 10.5f, w - 3.5f, textStroke(), palette::white);
            context.flushText(0, std::nullopt);
        } else titleEntry.shown = false;
        return;
    }
    if (&current != client) return;
    if (!ownsTop()) { if (seen) clear(); return; }
    seen = true;
    map::waypoints::sharedFrame(); // Like the merge below: no play frame runs under a screen.
    overlay::shapes::sharedFrame();
    schematic::session::sharedFrame();
    map::sharedMap::frame(); // The open world map asks for what it shows.
    auto problem = map::waypoints::takeSharedProblem();
    if (!problem) problem = overlay::shapes::takeSharedProblem();
    if (!problem) problem = schematic::session::takeSharedProblem();
    if (problem) {
        if (worldMapOpen) map::world::notice(translated(*problem));
        else screen::setMessage(translated(*problem));
    }
    map::waypoints::stepMerge(); // A map merge (L-343) goes on under every view; the play frame that steps it does not run.
    screenScale = SettingsTable::scaleFor(size.x, size.y, navCount);
    lastPointer = glm::vec2(view.mPointerLocationPrevious) / layoutScale();
    applyNumber();
    shapes_view::applyName();
    waypoints_view::applyName();
    table_view::applyBinding();
    // A click inside the field being edited moves its caret (L-172).
    if (auto target = focusedText(); target.field) {
        if (pendingClick && !pendingClick->right && placeCaret(context, *target.field, pendingClick->x, pendingClick->y)) {
            pendingClick.reset();
            if (highlight_view::opened()) highlight_view::focusField();
        }
    } else forgetEditField();
    if (pageClosing) return;
    if (auto const* page = row_pages::open()) {
        if (!page->typing) releaseTextKeyboard();
        if (!closing) {
            // Outside the page the sidebar, Close and the rest work as usual;
            // the header's Back (a page reached from the settings) goes back
            // like Esc, keeping a typed value (L-417).
            if (auto click = std::exchange(pendingClick, std::nullopt); click && !page->click(click->x, click->y, click->right)) {
                bool back = !directTool && !click->right && table_view::onHeaderButton(click->x, click->y);
                if (back) page->calm();
                page->reset();
                directTool = false;
                // The planner's warning leaves with it, as by its Esc (L-419).
                if (back) { if (page == &row_pages::enchant()) error.clear(); table_view::rebuild(true); }
                else table_view::click(click->x, click->y, click->right);
            }
            for (auto wheel : std::exchange(pendingWheels, {})) if (page->opened()) page->wheel(wheel.direction);
            if (std::exchange(pendingRelease, false)) { page->release(); scroll_drag::release(); }
            for (int key : std::exchange(pendingKeys, {})) if (page->opened()) page->key(key);
            // calm() first: a value being typed is kept, as by the header's Back.
            if (std::exchange(pendingClose, false) && !closing) { page->calm(); close(); }
        }
        pendingSearch = pendingKeyFind = false;
        pageClosing = closing;
        if (!scene || closing) return;
        if (page->typing && page->opened()) syncTextKeyboard(lastPointer.x, lastPointer.y);
        displayedInverseScale = current.getGuiData()->mInvGuiScale;
        followScrollbar(lastPointer.y);
        DrawScale scale{screenScale};
        table_view::render(context, current, size / screenScale, lastPointer);
        return;
    }
    // No page: a tool opened by its key has become the ordinary settings.
    if (!hudEditorView()) directTool = false;
    if (calculatorOpen) {
        // Press before release, as on the map: a quick click delivers both
        // between two frames and must not leave the bar held.
        bool released = std::exchange(pendingRelease, false);
        if (!closing) {
            if (auto click = std::exchange(pendingClick, std::nullopt); click && !click->right
                && calculator_view::click(click->x, click->y, size) == calculator_view::Result::Close) {
                if (calculatorFromSettings) { calculatorOpen = false; pendingKeys.clear(); }
                else close();
            }
            for (int key : std::exchange(pendingKeys, {}))
                if (calculatorOpen && !closing && calculator_view::key(key) == calculator_view::Result::Close) {
                    if (calculatorFromSettings) { calculatorOpen = false; pendingKeys.clear(); break; }
                    close();
                }
        }
        if (released) { calculator_view::release(); scroll_drag::release(); }
        if (!scene || !calculatorOpen) return;
        displayedInverseScale = current.getGuiData()->mInvGuiScale;
        auto at = calculator_view::fieldPosition(size);
        syncTextKeyboard(at.x, at.y);
        followScrollbar(view.mPointerLocationPrevious->y);
        calculator_view::render(context, size, view.mPointerLocationPrevious);
        return;
    }
    if (worldMapOpen && !prompt) {
        if (std::exchange(pendingMapClose, false)) handleMapRequest(map::world::key(0, true));
        if (std::exchange(pendingClose, false) && worldMapOpen && !closing) close();
        if (!scene || !worldMapOpen || closing) return;
        // Press before release: a quick click delivers both between two
        // frames and must not leave a drag running.
        bool released = std::exchange(pendingRelease, false);
        if (!closing) {
            if (auto click = std::exchange(pendingClick, std::nullopt))
                handleMapRequest(map::world::press(click->x, click->y, click->right));
            for (auto wheel : std::exchange(pendingWheels, {})) map::world::wheel(wheel.direction);
            for (int key : std::exchange(pendingKeys, {}))
                if (worldMapOpen && !prompt && !closing) handleMapRequest(map::world::key(key, false));
        }
        if (released) map::world::release();
        if (!scene || !worldMapOpen) return;
        displayedInverseScale = current.getGuiData()->mInvGuiScale;
        auto at = map::world::namePosition();
        syncTextKeyboard(at.x, at.y);
#ifdef LAMIUM_UI_DRAW_TRACE
        {
            // One line a second while the world map is open: its frames, time
            // in render and between renders, and the widgets' fills in it.
            using Clock = std::chrono::steady_clock;
            static Clock::time_point windowStart{}, lastCall{};
            static int frames = 0;
            static double renderMs = 0, gapMs = 0, gapMax = 0, fillMs = 0, batchMs = 0;
            static long fills = 0, batchRects = 0;
            auto start = Clock::now();
            takeDrawTrace();
            map::world::render(context, size, view.mPointerLocationPrevious, Runtime::instance().snapshot()->map);
            auto end = Clock::now();
            auto drawn = takeDrawTrace();
            if (!frames || end - lastCall > std::chrono::milliseconds(500)) {
                windowStart = start; frames = 0; renderMs = gapMs = gapMax = fillMs = batchMs = 0; fills = batchRects = 0;
            } else {
                double gap = std::chrono::duration<double, std::milli>(start - lastCall).count();
                gapMs += gap; gapMax = std::max(gapMax, gap);
            }
            lastCall = end;
            ++frames;
            renderMs += std::chrono::duration<double, std::milli>(end - start).count();
            fills += drawn.fills; batchRects += drawn.batchRects; fillMs += drawn.fillMs; batchMs += drawn.batchMs;
            if (end - windowStart >= std::chrono::seconds(1)) {
                Runtime::instance().self().getLogger().info(std::format(
                    "World map draw: {} frames; render avg {:.2f} ms, between renders avg {:.2f} max {:.2f} ms; per frame {} fill() calls in {:.2f} ms, "
                    "{} fills() rects in {:.2f} ms",
                    frames, renderMs / frames, frames > 1 ? gapMs / (frames - 1) : 0., gapMax, fills / frames, fillMs / frames,
                    batchRects / frames, batchMs / frames));
                frames = 0;
            }
        }
#else
        map::world::render(context, size, view.mPointerLocationPrevious, Runtime::instance().snapshot()->map);
#endif
        return;
    }
    if (prompt) {
        pendingRelease = false;
        if (!closing) {
            if (auto click = std::exchange(pendingClick, std::nullopt); click && !click->right)
                handlePromptClick(click->x, click->y, size);
            for (int key : std::exchange(pendingKeys, {})) if (prompt && !closing) handlePromptKey(key);
        }
        if (!scene || !prompt) return;
        displayedInverseScale = current.getGuiData()->mInvGuiScale;
        auto l = WaypointPromptLayout::at(size.x, size.y);
        syncTextKeyboard(l.left + WaypointPromptLayout::pad, l.fieldY());
        if (worldMapOpen) map::world::render(context, size, {-1, -1}, Runtime::instance().snapshot()->map);
        renderPrompt(context, size, view.mPointerLocationPrevious);
        return;
    }
    if (schematicMenu) {
        pendingRelease = false;
        glm::vec2 pointer = view.mPointerLocationPrevious;
        if (!closing) {
            schematicMenu->hover = menuLayout(size).hit(pointer.x, pointer.y);
            if (auto click = std::exchange(pendingClick, std::nullopt))
                handleMenuClick(click->right, click->middle, menuLayout(size).hit(click->x, click->y));
            for (auto wheel : std::exchange(pendingWheels, {})) if (schematicMenu && !closing) handleMenuWheel(wheel.direction);
            for (int key : std::exchange(pendingKeys, {})) if (schematicMenu && !closing) handleMenuKey(key);
        }
        if (!scene) return;
        displayedInverseScale = current.getGuiData()->mInvGuiScale;
        if (schematicMenu) {
            renderSchematicMenu(context, size, pointer);
            return;
        }
    }
    if (savePrompt) {
        pendingRelease = false;
        if (!closing) {
            if (auto click = std::exchange(pendingClick, std::nullopt); click && !click->right)
                handleSavePromptClick(click->x, click->y, size);
            for (int key : std::exchange(pendingKeys, {})) if (savePrompt && !closing) handleSavePromptKey(key);
        }
        if (!scene || !savePrompt) return;
        displayedInverseScale = current.getGuiData()->mInvGuiScale;
        auto l = SavePromptLayout::at(size.x, size.y);
        syncTextKeyboard(l.left + SavePromptLayout::pad, l.fieldY());
        renderSavePrompt(context, size, view.mPointerLocationPrevious);
        return;
    }
    if (!closing && hudEditorView()) {
        // Release first so a click that lands after a drag starts fresh;
        // a quick click's release came after its press and ends what it began.
        bool released = std::exchange(pendingRelease, false), after = pressOrder.takeReleaseAfterPress();
        if (released && !after) hud_editor::release();
        bool const all = std::exchange(pendingClose, false);
        bool exit = all, settings = false;
        if (auto click = std::exchange(pendingClick, std::nullopt); !exit && click) {
            auto const result = click->right ? hud_editor::Result::Stay : hud_editor::press(click->x, click->y);
            if (click->right) hud_editor::pressRight(click->x, click->y);
            exit = result == hud_editor::Result::Exit;
            settings = result == hud_editor::Result::Settings;
        }
        if (released && after && !exit) hud_editor::release();
        for (int key : std::exchange(pendingKeys, {}))
            if (!exit && !settings) exit = hud_editor::key(key, heldShift()) == hud_editor::Result::Exit;
        if (exit) {
            hud_editor::reset();
            if (directTool || all) close();
            else selectNav(editorReturn);
        } else if (settings) openElementSettings();
    } else if (!closing && std::exchange(pendingClose, false)) {
        close();
    } else if (!closing) {
        // Press before release, as on the map: a quick click delivers both
        // between two frames and must not leave a drag running.
        bool released = std::exchange(pendingRelease, false);
        if (auto const* view = toolView()) {
            view->refresh();
            if (auto click = std::exchange(pendingClick, std::nullopt)) view->click(click->x, click->y, click->right);
            for (int key : std::exchange(pendingKeys, {})) view->key(key);
        } else {
            if (std::exchange(pendingSearch, false)) { finishNumber(); table_view::focusSearch(); }
            if (std::exchange(pendingKeyFind, false)) { finishNumber(); table_view::findByKey(); }
            if (auto click = std::exchange(pendingClick, std::nullopt)) table_view::click(click->x, click->y, click->right);
            for (int key : std::exchange(pendingKeys, {})) {
                if (row_pages::any()) break;
                table_view::key(key);
            }
        }
        if (released) {
            table_view::release();
            scroll_drag::release();
            schematics_view::release();
        }
        schematics_view::drag(lastPointer);
        followScrollbar(lastPointer.y);
    }
    dropMovedWarning();
    if (!scene) return;
    // No HUD under the settings list: the overlap made both hard to read.
    displayedInverseScale = current.getGuiData()->mInvGuiScale;
    if (hudEditorView()) {
        glm::vec2 pointer = view.mPointerLocationPrevious;
        // Only the toolbar's scale is typed here.
        if (auto caret = hud_editor::caret()) syncTextKeyboard(caret->x, caret->y);
        else releaseTextKeyboard();
        hud_editor::render(context, size.x, size.y, pointer.x, pointer.y);
        return;
    }
    DrawScale scale{screenScale};
    glm::vec2 pointer = lastPointer;
    size /= screenScale;
    if (auto const* view = toolView()) {
        view->refresh();
        auto caret = view->caret();
        syncTextKeyboard(caret.x, caret.y);
        if (view->docked()) view->renderDocked(context, size, pointer);
        else table_view::render(context, current, size, pointer);
    } else {
        auto caret = table_view::caret();
        syncTextKeyboard(caret.x, caret.y);
        table_view::render(context, current, size, pointer);
    }
}
}
namespace screen {
IClientInstance* client() { return ui::client; }
std::string const& message() { return error; }
void setMessage(std::string text) { error = std::move(text); errorWarns = true; }
void setInfo(std::string text) { error = std::move(text); errorWarns = false; }
Rgb messageColor() { return errorWarns ? palette::warning : palette::text; }
void clearMessage() { error.clear(); }
void warnRange(std::string text) { ui::warnRange(std::move(text)); }
NumberInput& number() { return numberInput; }
void numberTyped() { numberDirty = true; }
bool textKey(TextEdit& field, int key) {
    switch (editKey(key, ui::heldCtrl())) {
    case EditKey::Backspace: return field.backspace();
    case EditKey::SelectAll: field.selectAll(); break;
    case EditKey::Cancel: cancelEditing(); break;
    case EditKey::Finish: finishEditing(); break;
    case EditKey::None: break;
    }
    return false;
}
void numberKey(int key) { if (textKey(numberInput, key)) numberDirty = true; }
void finishEditing() { finishNumber(); }
void cancelEditing() {
    // Numbers and shape and waypoint names apply as they are typed (each frame): put the starting value back through the same path.
    if (numericEditing()) { numberInput.restore(); numberDirty = true; applyNumber(); }
    shapes_view::revertName();
    waypoints_view::revertName();
    numberDirty = false;
    releaseTextKeyboard();
    table_view::endEditing();
    tool_views::endEditing();
    hud_editor::endEditing();
}
bool heldCtrl() { return ui::heldCtrl(); }
bool heldShift() { return ui::heldShift(); }
bool heldAlt() { return ui::heldAlt(); }
void close() { ui::close(); }
bool leaveDirectTool() {
    if (!directTool) return false;
    ui::close();
    return true;
}
void endDirectTool() { directTool = false; }
bool directToolOpen() { return directTool; }
void nextNav(bool back) {
    bool world = ui::client && ui::client->getLocalPlayer();
    selectNav(nav::next(navigation.current, back, world));
}
bool navClick(float x, float y) {
    auto hit = table_view::layout().hit(x, y, navCount);
    if (hit.zone == Zone::Nav) { ui::selectNav(hit.index); return true; }
    if (hit.zone == Zone::Version) { table_view::copyVersion(); return true; }
    return false;
}
void holdScrollbar(ScrollBar const& bar, float y, std::function<void(float)> set, void const* owner) { scroll_drag::hold(bar, y, std::move(set), owner); }
bool pressScrollbar(ScrollBar const& bar, float x, float y, std::function<void(float)> set, void const* owner) { return scroll_drag::press(bar, x, y, std::move(set), owner); }
bool pressScrollbar(ShapesLayout const& layout, int& first, float x, float y) {
    if (!layout.onScrollbar(x, y)) return false;
    scroll_drag::hold(layout.scrollBar(), y, scroll_drag::firstRow(first), &first);
    return true;
}
bool scrollHeld(void const* owner) { return scroll_drag::holding(owner); }
void toggleOption(std::string_view id) { table_view::adjustOption(id, 1); }
void showFeatureKeys(std::string_view featureId) { showFeature(featureId, false); }
SettingsTable const& table() { return table_view::layout(); }
float scale() { return ui::layoutScale(); }
int currentNav() { return navigation.current; }
void selectNav(int index) { ui::selectNav(index); }
void openCalculator() { enterCalculator(true); }
input::Chord const& heldKeys() { return uiHeld; }
void numberReset() { numberDirty = false; }
std::optional<Place> standingPlace() { return ui::standingPlace(); }
int playerDimension() { return ui::playerDimension(); }
std::string dimensionName(int dimension) { return ui::dimensionName(dimension); }
bool waypointsHorizontal() { return ui::waypointsHorizontal(); }
int distanceTo(int x, int y, int z) { return ui::distanceTo(x, y, z); }
int horizontalDistanceTo(int x, int z) { return ui::horizontalDistanceTo(x, z); }
void leaveView() {
    if (auto link = std::exchange(editorLink, std::nullopt)) {
        finishNumber();
        ui::selectNav(hudNav, link->direct);
        editorReturn = link->page;
        directTool = link->direct;
        hud_editor::select(link->element);
        return;
    }
    if (!ui::viewFromMap) { ui::close(); return; }
    bool const fromSettings = mapFromSettings;
    shapes_view::leave(); // a draft ends with its view
    if (fromSettings) ui::selectNav(mapReturn);
    enterWorldMap(fromSettings, true);
}
bool viewFromMap() { return ui::viewFromMap; }
bool viewFromEditor() { return editorLink.has_value(); }
std::string_view viewCloseKey() { return nav::headerButtonKey(false, ui::viewFromMap); }
void showSavedData() {
    finishNumber();
    int category = 0;
    for (size_t i = 0; i < sections.size(); ++i) if (sections[i] == featureSection("savedData")) category = static_cast<int>(i) + 1;
    ui::selectNav(category);
    if (row_pages::begin(row_pages::savedData())) table_view::rebuild(true);
}
}
// Set while the enchantment order opens from the anvil list: the one case where the scene goes over a
// container screen (L-170 trial; whether the anvil is still there afterwards is checked in game).
bool overAnvilScreen = false;
// Set while the key settings open from an item screen's key help button (L-477 trial): the scene goes over
// that one screen, the one the press came from, in a world.
std::string overItemScreen;
void open(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene || !(gameplayScreen(current.getScreenName())
        || outsideWorldMenu(current.getScreenName(), current.getLocalPlayer() != nullptr)
        || (overAnvilScreen && current.getScreenName() == "anvil_screen")
        || (!overItemScreen.empty() && current.getScreenName() == overItemScreen && current.getLocalPlayer() != nullptr)
#ifdef LAMIUM_ITEM_SCREEN_PROBE
        // L-359 probe: over any game screen, to see whether its window stays undrawn and its items stay put.
        || current.getLocalPlayer() != nullptr
#endif
        )) return;
    CameraSessions::instance().suspendInput();
    error.clear(); rangeWarning.reset(); seen = false; closing = false; pageClosing = false; pendingClick.reset(); pendingKeys.clear(); pendingSearch = false;
    pendingKeyFind = false;
    pendingClose = false; pendingRelease = false; pressOrder.clear();
    numberDirty = false; uiHeld.clear();
    // The key that opened the screen may still be down: its repeats must not
    // close it again (L-188).
    seedHeld(input::effectiveChord(Runtime::instance().preferences().bindings, input::Action::Settings));
    shapes_view::endEditing();
    table_view::open();
    // Category, expansion and scroll persist between openings in a session.
    navigation.reopenNormal();
    // A world's view remembered from play: the general list outside a world.
    if (nav::needsWorld(navigation.current) && !current.getLocalPlayer()) navigation.current = 0;
    table_view::rebuild(true);
    // This native information screen supplies focus/cursor ownership. It has no
    // form ID, packet, or server callback. Lamium draws and handles its own UI.
    scene = current.getSceneFactory().createCommonDialogInfoScreen("Lamium", "");
    if (!scene) return;
    holdToasts(true);
    client = &current;
    openedAt = std::chrono::steady_clock::now();
    sceneStack(current)->pushScreen(scene, false);
}
void openShapes(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenShapes);
    selectNav(shapesNav, true);
}
void openWaypointPrompt(IClientInstance& current, map::Waypoint draft) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene) return; // Only from gameplay; the open settings screen keeps its own work.
    open(current);
    if (!scene) return;
    seedOpener(input::Action::AddWaypoint);
    prompt = WaypointPrompt{std::move(draft), {}};
    prompt->draft.temporary = map::waypoints::current().lastTemporary;
    prompt->name.append(prompt->draft.name);
    prompt->name.selectAll();
}
void openWaypoints(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenWaypoints);
    if (!prompt) selectNav(waypointsNav, true);
}
void openSchematics(IClientInstance& current, int tab) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) {
        auto opener = input::Action::OpenSchematics;
        if (tab == 0) opener = input::Action::OpenSchematicFiles;
        else if (tab == 1) opener = input::Action::OpenSchematicPlaced;
        else if (tab == 2) opener = input::Action::OpenSchematicCheck;
        else if (tab == 3) opener = input::Action::OpenSchematicMaterials;
        seedOpener(opener);
    }
    if (prompt || savePrompt) return;
    selectNav(schematicsNav, true);
    schematics_view::refresh(true);
    if (tab >= 0 && tab < 4) schematics_view::show(static_cast<schematics_view::Tab>(tab));
}
void openSchematicKeys(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenSchematicKeys);
    if (!prompt && !savePrompt) screen::showFeatureKeys("schematic");
}
void openFeatureKeys(IClientInstance& current, std::string_view feature, std::string const& overScreen, std::string_view option) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene) return;
    overItemScreen = overScreen;
    open(current);
    overItemScreen.clear();
    if (!scene || prompt || savePrompt) return;
    screen::showFeatureKeys(feature);
    if (!option.empty()) table_view::selectOption(option);
}
void openSchematicSave(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene) return; // Only from gameplay, like the waypoint prompt.
    auto state = schematic::selection::current();
    auto area = state.area();
    if (!area) return;
    open(current);
    if (!scene) return;
    seedOpener(input::Action::SaveSchematicArea);
    savePrompt = SavePrompt{*area, state.dimension, {}, false, false, {}};
    savePrompt->name.append("schematic");
    savePrompt->name.selectAll();
}
// The radial menu is a mode of the settings screen, so it can start from a
// menu key in gameplay or from an Open button on the settings table; both show
// it over the same world background.
void enterSchematicMenu() {
    auto const preferences = Runtime::instance().preferences();
    schematicMenu = SchematicMenu{};
    if (!preferences.schematic.enabled) {
        // Off: open where the switch is and say so (selecting did nothing before).
        schematicMenu->show(schematic::menu::showCategory);
        showMessageToast(translated("schematic.offMenu"));
        return;
    }
    schematicMenu->show(schematic::menu::openAt(preferences.schematic.menuReopen, schematicMenuClosedAt));
}
void openSchematicMenu(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene) return; // From gameplay only.
    open(current);
    if (!scene) return;
    // The menu key is still down; mark it held before the first repeat
    // arrives, or that repeat closes the menu it just opened (L-229).
    seedHeld(input::effectiveChord(Runtime::instance().preferences().bindings, input::Action::SchematicMenu));
    enterSchematicMenu();
}
void openCalculator(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene) return; // From gameplay only; over container screens is a later step (L-171).
    open(current);
    if (!scene) return;
    seedOpener(input::Action::OpenCalculator);
    enterCalculator(false);
}
// Block and Entity highlight share one list page (HighlightView.h).
static void openHighlightList(IClientInstance& current, highlight_view::Kind kind, input::Action opener) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(opener);
    if (prompt || savePrompt || calculatorOpen || worldMapOpen) return;
    screen::finishEditing();
    highlight_view::choose(kind);
    if (row_pages::begin(row_pages::highlight())) table_view::rebuild(true);
    directTool = openedNow && highlight_view::opened();
}
void openBlockHighlight(IClientInstance& current) {
    openHighlightList(current, highlight_view::Kind::Blocks, input::Action::OpenBlockHighlight);
}
void openEntityHighlight(IClientInstance& current) {
    openHighlightList(current, highlight_view::Kind::Entities, input::Action::OpenEntityHighlight);
}
void openEnchantOrder(IClientInstance& current, bool overAnvil) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) {
        overAnvilScreen = overAnvil;
        open(current);
        overAnvilScreen = false;
    }
    if (!scene) return;
    if (openedNow && !overAnvil) seedOpener(input::Action::OpenEnchantOrder);
    if (prompt || savePrompt || calculatorOpen || worldMapOpen) return;
    screen::finishEditing();
    if (row_pages::begin(row_pages::enchant())) table_view::rebuild(true);
    directTool = openedNow && enchant_view::opened();
}
void openSavedData(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenSavedData);
    if (prompt || savePrompt || calculatorOpen || worldMapOpen) return;
    screen::finishEditing();
    if (row_pages::begin(row_pages::savedData())) table_view::rebuild(true);
    directTool = openedNow && saved_data_view::opened();
}
void openGameLanguage(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenGameLanguage);
    if (prompt || savePrompt || calculatorOpen || worldMapOpen) return;
    screen::finishEditing();
    if (row_pages::begin(row_pages::language())) table_view::rebuild(true);
    directTool = openedNow && language_view::opened();
}
void openWorldMap(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    if (scene) return;
    open(current);
    if (!scene) return;
    enterWorldMap(false, false);
}
void openHotkeys(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenHotkeys);
    selectNav(hotkeysNav, true);
}
void openHudLayout(IClientInstance& current) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    bool const openedNow = !scene;
    if (!scene) open(current);
    if (!scene) return;
    if (openedNow) seedOpener(input::Action::OpenHudLayout);
    selectNav(hudNav, true);
    hud_editor::select(std::nullopt);
    directTool = openedNow && hudEditorView();
}
namespace screen {
// The Open button on a tool's settings row (L-231). The screen is already
// open, so each tool takes its in-settings path; the schematic menu replaces
// the table with the radial menu over the same world.
void openTool(input::Action action) {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    auto* current = client();
    if (!scene || !current) return;
    finishEditing();
    switch (action) {
    case input::Action::OpenShapes: openShapes(*current); return;
    case input::Action::OpenWaypoints: openWaypoints(*current); return;
    case input::Action::OpenSchematics: openSchematics(*current, -1); return;
    case input::Action::OpenHotkeys: openHotkeys(*current); return;
    case input::Action::OpenHudLayout: openHudLayout(*current); return;
    case input::Action::OpenWorldMap: selectNav(worldMapNav); return;
    case input::Action::OpenCalculator: enterCalculator(true); return;
    case input::Action::SchematicMenu: enterSchematicMenu(); return;
    case input::Action::OpenBlockHighlight:
    case input::Action::OpenEntityHighlight:
        highlight_view::choose(action == input::Action::OpenBlockHighlight ? highlight_view::Kind::Blocks : highlight_view::Kind::Entities);
        if (row_pages::begin(row_pages::highlight())) table_view::rebuild(true);
        return;
    case input::Action::OpenEnchantOrder: if (row_pages::begin(row_pages::enchant())) table_view::rebuild(true); return;
    case input::Action::OpenSavedData: if (row_pages::begin(row_pages::savedData())) table_view::rebuild(true); return;
    case input::Action::OpenGameLanguage: if (row_pages::begin(row_pages::language())) table_view::rebuild(true); return;
    default: return;
    }
}
}
bool ownsInput() {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    return scene != nullptr;
}
void cancelInputCapture() {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    // Pages that replace the rows stay where they are: looking at another window to compare, then coming back (L-343).
    row_pages::calmAll();
    // The button may go up in another window.
    scroll_drag::release();
    table_view::release();
    if (savePrompt && savePrompt->overwrite) { savePrompt->overwrite = false; savePrompt->problem.clear(); } // an armed Overwrite disarms
    if (savePrompt) endCornerEdit(*savePrompt, true);
    releaseTextKeyboard();
    if (table_view::capturing()) table_view::cancelCapture();
    finishNumber();
    table_view::unfocusSearch();
    waypoints_view::calm();
    schematics_view::calm();
    map::world::calm();
    uiHeld.clear();
}
void start() {
    backgroundHook = SettingsWorldBackground::hook(true) == 0;
    if (!backgroundHook) throw std::runtime_error("Could not install settings world background hook");
    textHook = SettingsSearchText::hook(true) == 0;
    if (!textHook) throw std::runtime_error("Could not install settings text input hook");
    renderHook = SettingsSceneRender::hook(true) == 0;
    if (!renderHook) throw std::runtime_error("Could not install settings scene render hook");
    exitHook = SettingsSceneExit::hook(true) == 0;
    if (!exitHook) throw std::runtime_error("Could not install settings scene exit hook");
    entranceHook = SettingsSceneEntrance::hook(true) == 0;
    if (!entranceHook) throw std::runtime_error("Could not install settings scene entrance hook");
    auto& bus = ll::event::EventBus::getInstance();
    listeners[0] = bus.emplaceListener<ll::event::AfterUIRenderEvent>([](auto& event) {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        retired.reset();
        if (scene && &event.uiRenderContext().mClient == client && !ownsTop()) {
            // A push can also be dropped by a screen transition without an exit
            // callback. Give an unseen dialog a moment to reach the top first.
            if (seen || std::chrono::steady_clock::now() - openedAt > std::chrono::seconds(3)) clear();
        }
        if (!scene) render(event);
    });
    listeners[4] = bus.emplaceListener<ll::event::BeforeUIRenderEvent>([](auto& event) {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        if (!scene || settingsRenderView != &event.screenView()) return;
        // Only replace our focus-owning dialog's drawing. Other native screens
        // and the world keep their normal rendering and resource-pack behavior.
        event.cancel();
        render(event);
    });
    listeners[1] = bus.emplaceListener<ll::event::input::MouseInputEvent>([](auto& event) {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        if (!scene && titleEntry.shown && event.actionButtonId() == MouseAction::ActionLeft
            && event.buttonData() == MouseAction::DataDown && titleEntry.inverseScale > 0) {
            float x = event.x() * titleEntry.inverseScale, y = event.y() * titleEntry.inverseScale;
            if (x >= titleEntry.x && x < titleEntry.x + titleEntry.w && y >= titleEntry.y && y < titleEntry.y + titleEntry.h) {
                event.cancel();
                input::queuePress(static_cast<int>(input::Action::Settings));
                return;
            }
        }
        if (!ownsTop()) return;
        if (event.actionButtonId() == MouseAction::ActionMove || event.actionButtonId() == MouseAction::ActionMoveRelative) return;
        bool wheel = event.actionButtonId() == MouseAction::ActionWheel;
        if (wheel && event.buttonData() == 0) return;
        int button = event.actionButtonId();
        input::Token token = wheel ? input::Token{input::Device::Wheel, event.buttonData() > 0 ? 1 : -1}
            : input::Token{input::Device::Mouse, button > MouseAction::ActionWheel ? button-1 : button};
        bool down = wheel || event.buttonData() == MouseAction::DataDown;
        // Render hover can still describe the previous pointer position when
        // movement and a click arrive between frames. Hit the displayed layout
        // using this event's pixel coordinates and the scale used to draw it.
        float x = event.x() * displayedInverseScale / layoutScale(), y = event.y() * displayedInverseScale / layoutScale();
        bool scaled = std::isfinite(displayedInverseScale) && displayedInverseScale > 0;
        bool repeat = down && std::find(uiHeld.begin(), uiHeld.end(), token) != uiHeld.end();
        observeHeld(token, down);
        if (table_view::capturing() && !toolView()) {
            if (down) event.cancel();
            if (button == MouseAction::ActionLeft && down && scaled && table_view::onCaptureButton(x, y)) pendingClick = Click{x, y, false};
            else table_view::captureInput(token, down);
            return;
        }
        // A button may already be down when L opens the panel. Let vanilla
        // observe its release, just as we do for keys, so it cannot stay held.
        if (!wheel && event.buttonData() == MouseAction::DataUp) {
            if (button == MouseAction::ActionLeft) { pendingRelease = true; pressOrder.released(); }
            return;
        }
        event.cancel();
        if (worldMapOpen && !prompt && !map::world::editingName() && !repeat && isWorldMapPress(token)) {
            pendingMapClose = true;
            return;
        }
        if (wheel) {
            // Lists scroll by rows, the map, the menu and the calculator by notches. Wheel events
            // carry no position: lists use the pointer as last drawn, and the selection stays put.
            int const rows = event.buttonData() > 0 ? -3 : 3, notch = event.buttonData() > 0 ? 1 : -1;
            auto const* tool = toolView();
            switch (screen_mode::wheel({.rowPage = row_pages::any(), .calculator = calculatorOpen, .schematicMenu = schematicMenu.has_value(),
                                        .worldMap = worldMapOpen, .prompt = prompt.has_value(), .savePrompt = savePrompt.has_value(),
                                        .hudEditor = hudEditorView(),
                                        .tool = tool != nullptr})) {
            case screen_mode::Wheel::RowPage: pendingWheels.push_back({x, y, rows}); break;
            case screen_mode::Wheel::Calculator: calculator_view::wheel(notch); break;
            case screen_mode::Wheel::SchematicMenu: pendingWheels.push_back({x, y, notch}); break;
            case screen_mode::Wheel::WorldMap: if (scaled) pendingWheels.push_back({x, y, notch}); break;
            case screen_mode::Wheel::Prompt: break;
            case screen_mode::Wheel::HudEditor: hud_editor::wheel(rows, lastPointer.x, lastPointer.y); break;
            case screen_mode::Wheel::Tool: tool->wheel(rows, lastPointer, heldShift()); break;
            case screen_mode::Wheel::Table: table_view::wheel(rows, lastPointer.x, lastPointer.y); break;
            }
            return;
        }
        if (!scaled || !down) return;
        if (button == MouseAction::ActionLeft) { pendingClick = Click{x, y, false}; pressOrder.pressed(); }
        if (button == MouseAction::ActionRight) pendingClick = Click{x, y, true};
        if (button == MouseAction::ActionMiddle && schematicMenu) pendingClick = Click{x, y, false, true};
    });
    listeners[2] = bus.emplaceListener<ll::event::input::KeyInputEvent>([](auto& event) {
        std::lock_guard lock(mutex);
        ScreenToasts screenToasts;
        if (!ownsTop()) return;
        input::Token token{input::Device::Key, event.keyCode()};
        bool const repeat = event.isDown() && std::find(uiHeld.begin(), uiHeld.end(), token) != uiHeld.end();
        observeHeld(token, event.isDown());
        if (table_view::capturing()) {
            if (event.isDown()) event.cancel();
            if (event.isDown() && event.keyCode() == 0x1b) table_view::cancelCapture();
            else table_view::captureInput(token, event.isDown());
            return;
        }
        // Let key-up through so keys pressed before opening cannot stick.
        if (!event.isDown()) return;
        // F11 toggles the window's fullscreen as during play; no Lamium screen uses it.
        if (event.keyCode() == 0x7a) return;
        // One held Esc must not finish an edit and then close the settings.
        if (repeat && event.keyCode() == 0x1b) { event.cancel(); return; }
        // Holding the opener must not close the menu its own press opened (L-229).
        if (repeat && schematicMenu && isKeyOf(input::Action::SchematicMenu, event.keyCode())) {
            event.cancel();
            return;
        }
        bool const settingsKey = !repeat
            && input::closesSettings(input::effectiveChord(Runtime::instance().preferences().bindings, input::Action::Settings), event.keyCode());
        if (row_pages::any() && !row_pages::highlight().opened()) {
            event.cancel();
            if (settingsKey) pendingClose = true;
            else pendingKeys.push_back(event.keyCode());
            return;
        }
        // The highlight list keeps the text keyboard: editing keys act at once
        // (and resume typing after Esc), text comes through the native
        // keyboard, the rest run next frame.
        if (highlight_view::opened()) {
            auto key = event.keyCode();
            if (textEditKey(key, heldCtrl())) {
                event.cancel();
                highlight_view::focusField();
                if (editText(highlight_view::field(), key, heldCtrl())) highlight_view::edited();
                return;
            }
            bool selectAll = key == 0x41 && heldCtrl();
            bool command = key == 0x08 || key == 0x1b || key == 0x0d || key == 0x26 || key == 0x28 || key == 0x21 || key == 0x22
                || key == 0x09 || selectAll;
            if (textKeyboardOwned && !command) return;
            event.cancel();
            if (key == 0x08) { highlight_view::focusField(); if (highlight_view::field().backspace()) highlight_view::edited(); }
            else if (selectAll) { highlight_view::focusField(); highlight_view::field().selectAll(); }
            else if (key != 0x09) pendingKeys.push_back(key);
            return;
        }
        // The calculator copies its result (Ctrl+C) or "expression = value"
        // (Ctrl+Shift+C), not the field's text (L-171).
        if (calculatorOpen && event.keyCode() == 0x43 && heldCtrl()) {
            event.cancel();
            if (heldShift()) calculator_view::copyLine();
            else calculator_view::copyValue();
            return;
        }
        if (auto target = focusedText(); target.field && textEditKey(event.keyCode(), heldCtrl())) {
            event.cancel();
            if (editText(*target.field, event.keyCode(), heldCtrl())) target.changed();
            return;
        }
        if (calculatorOpen) {
            auto key = event.keyCode();
            bool selectAll = key == 0x41 && heldCtrl();
            bool command = key == 0x08 || key == 0x1b || key == 0x0d || key == 0x26 || key == 0x28 || selectAll;
            if (textKeyboardOwned && !command) return;
            event.cancel();
            if (key == 0x08) { if (calculator_view::field().backspace()) calculator_view::edited(); }
            else if (selectAll) calculator_view::field().selectAll();
            else pendingKeys.push_back(key);
            return;
        }
        if (prompt) {
            // Text goes through the native keyboard; editing keys act at once,
            // the rest (Enter, Esc, Tab) run with the next frame.
            auto key = event.keyCode();
            bool selectAll = key == 0x41 && heldCtrl();
            bool command = key == 0x08 || key == 0x1b || key == 0x0d || key == 0x09 || selectAll;
            if (textKeyboardOwned && !command) return;
            event.cancel();
            if (key == 0x08) prompt->name.backspace();
            else if (selectAll) prompt->name.selectAll();
            else pendingKeys.push_back(key);
            return;
        }
        if (savePrompt) {
            auto key = event.keyCode();
            bool selectAll = key == 0x41 && heldCtrl();
            bool command = key == 0x08 || key == 0x1b || key == 0x0d || key == 0x09 || selectAll;
            if (textKeyboardOwned && !command) return;
            event.cancel();
            if (key == 0x08) { if (saveField(*savePrompt).backspace() && savePrompt->editAxis < 0) savePrompt->overwrite = false; }
            else if (selectAll) saveField(*savePrompt).selectAll();
            else pendingKeys.push_back(key);
            return;
        }
        if (worldMapOpen && map::world::editingName()) {
            auto key = event.keyCode();
            bool selectAll = key == 0x41 && heldCtrl();
            bool command = key == 0x08 || key == 0x1b || key == 0x0d || key == 0x09 || selectAll;
            if (textKeyboardOwned && !command) return;
            event.cancel();
            if (key == 0x08) map::world::backspace();
            else if (selectAll) map::world::selectAllName();
            else pendingKeys.push_back(key);
            return;
        }
        if (worldMapOpen && !repeat && isWorldMapPress(token)) {
            event.cancel();
            pendingMapClose = true;
            return;
        }
        // Keep search reachable from anywhere in the table. Capture handles
        // keys above this point, so Ctrl+F remains bindable.
        if (!worldMapOpen && !schematicMenu && !toolView() && event.keyCode() == 0x46 && heldCtrl()) {
            event.cancel();
            pendingSearch = true;
            return;
        }
        // Hotkeys' Find by key from the keyboard (L-417); the keys still held
        // are ignored by the capture until released.
        if (!worldMapOpen && !schematicMenu && !toolView() && navigation.current == hotkeysNav && event.keyCode() == 0x4b && heldCtrl()) {
            event.cancel();
            pendingKeyFind = true;
            return;
        }
        // Native text generation happens after HID onKeyDown. Keep editing
        // commands here, but let the focused native keyboard process the other
        // keys (including layout/IME input) while our modal scene owns gameplay.
        if (textKeyboardOwned && (table_view::searchFocused() || numericEditing() || shapes_view::editingName() || waypoints_view::editingName())) {
            auto key = event.keyCode();
            bool commandKey = key == 0x08 || key == 0x1b || key == 0x0d || key == 0x09
                || (table_view::searchFocused() && key == 0x28);
            bool selectAll = key == 0x41 && heldCtrl();
            if (!commandKey && !selectAll) return;
        }
        event.cancel();
        // Editing keys act immediately so rapid typing keeps its order. Keys
        // that finish a number or name save settings or shapes, so they run
        // with the next frame like the remaining navigation, never inside the
        // input event.
        auto key = event.keyCode();
        auto const* tool = toolView();
        bool editing = hudEditorView() ? hud_editor::editingNumber()
            : tool ? tool->editing()
            : (table_view::searchFocused() || table_view::editingNumber());
        bool finishes = (key == 0x1b || key == 0x0d || key == 0x09) && (tool || hudEditorView() || !table_view::searchFocused());
        if (editing && !finishes) {
            if (hudEditorView()) hud_editor::editKey(key);
            else if (tool) tool->key(key);
            else table_view::key(key);
            return;
        }
        // The Settings key leaves every screen at once, however deep (L-486).
        // The radial menu keeps its own keys: it only opens over the game.
        if (!editing && settingsKey && !schematicMenu) {
            pendingClose = true;
            return;
        }
        pendingKeys.push_back(key);
    });
    listeners[3] = bus.emplaceListener<ll::event::ClientExitLevelEvent>([](auto&) {
        std::lock_guard lock(mutex); clear();
        // Its blocks and block actors belong to the world being left; kept,
        // the next world's preview made actors from them and crashed (L-182).
        schematic::preview::reset();
    });
}
void stop() {
    std::lock_guard lock(mutex);
    ScreenToasts screenToasts;
    close();
    schematic::preview::reset();
    clear();
    for (auto& listener : listeners) {
        if (listener) ll::event::EventBus::getInstance().removeListener(listener);
        listener.reset();
    }
    if (entranceHook) { SettingsSceneEntrance::unhook(true); entranceHook = false; }
    if (exitHook) { SettingsSceneExit::unhook(true); exitHook = false; }
    if (renderHook) { SettingsSceneRender::unhook(true); renderHook = false; }
    if (textHook) { SettingsSearchText::unhook(true); textHook = false; }
    if (backgroundHook) { SettingsWorldBackground::unhook(true); backgroundHook = false; }
}
}
