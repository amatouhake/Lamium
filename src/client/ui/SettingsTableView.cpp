#include "ui/SettingsTableView.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/locale/I18n.h"
#include "mc/locale/Localization.h"
#include "mc/client/input/KeyboardRemappingLayout.h"
#include "mc/client/input/Keymapping.h"
#include "mc/client/options/IOptionRegistry.h"
#include "features/recipes/ItemList.h"
#include "features/information/ServerLink.h"
#include "ui/CapabilityStatus.h"
#include "ui/HighlightView.h"
#include "ui/EnchantView.h"
#include "ui/LanguageView.h"
#include "ui/SavedDataView.h"
#include "ui/GameLanguage.h"
#include "ui/ScreenParts.h"
#include "ui/ListViewWidgets.h"
#include "ui/RowPages.h"
#include "settings/Options.h"
#include "ui/SettingsRows.h"
#include "ui/KeyLabel.h"
#include "ui/SettingsNavigation.h"
#include "ui/SettingsTable.h"
#include "ui/TextFit.h"
#include "ui/ShapeEditor.h"
#include "ui/ShapesLayout.h"
#include "ui/ShapesView.h"
#include "features/map/WaypointsView.h"
#include "features/schematic/SchematicsView.h"
#include "ui/ToolViews.h"
#include "ui/ScreenParts.h"
#include "ui/ListViewWidgets.h"
#include "ui/WaypointPromptLayout.h"
#include "ui/SavePromptLayout.h"
#include "ui/RadialLayout.h"
#include "ui/Animations.h"
#include "ui/Toast.h"
#include "features/map/WaypointSession.h"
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
#include "features/map/WorldMap.h"
#include "ui/SearchQuery.h"
#include "ui/NumberInput.h"
#include "ui/Widgets.h"
#include "overlay/ShapeSession.h"
#include "ui/Localization.h"
#include "app/Runtime.h"
#include "app/Desktop.h"
#include "app/Versions.h"
#include "features/camera/CameraSessions.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/information/InfoHud.h"
#include "features/information/SaturationHud.h"
#include "features/information/InfoLines.h"
#include "ui/HudEditor.h"
#include <chrono>
#include "mc/client/gui/controls/VisualTree.h"
#include "input/Overlaps.h"
#include "input/GameKeymap.h"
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
#include <map>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <vector>


namespace lamium::ui::table_view {
namespace {
using Zone = SettingsTable::Zone;
using Column = SettingsTable::Column;
void copyVersion_();
settings::Option const* sliderDrag = nullptr; // Slider being dragged with the left button.
// The value column each slider row drew with, for the click and the drag that follow the frame.
std::unordered_map<settings::Option const*, float> sliderValueWidths;
float sliderValueWidthOf(settings::Option const& option) {
    auto found = sliderValueWidths.find(&option);
    return found == sliderValueWidths.end() ? SettingsTable::sliderValueWidth : found->second;
}
// A scrollbar held with the left button follows the pointer until release.
// The list's and the footer description's scroll bars (the shared drag).
ScrollBar listBar(SettingsTable const& t) {
    return rowScrollBar(t.rowsRight() - 3, t.rowsTop, t.visible * SettingsTable::rowHeight, t.count, t.visible, t.first);
}
ScrollBar descriptionBar(SettingsTable const& t, int lines, int first) {
    return rowScrollBar(t.left + t.width - SettingsTable::pad, t.footerTop + 3, SettingsTable::descriptionLines * SettingsTable::descriptionLineHeight,
        lines, SettingsTable::descriptionLines, first, 4);
}
std::set<std::string_view> expanded;
std::set<std::string_view> searchCollapsed;
// Hotkeys: parents pressed while searching show all their children; cleared when the search changes (L-372).
std::set<std::string_view> revealed;
std::string revealedFor;
std::vector<SettingsRow> rows;
int selected = -1;
int first = 0;
// Keyboard navigation shows the selected row's key tooltip; moving the mouse
// hands it back to hover.
bool keyboardTip = false;
glm::vec2 tipPointer{};
SettingsTable displayed;
// The footer keeps two description lines; longer text scrolls there with the
// wheel or its scrollbar, back to the top when another row is selected.
std::optional<SettingsRow> descriptionRow;
std::string helpText;
// Wrapping measures every prefix with the native font; redo it only when the
// text or the width changes, not every frame.
struct { float width = -1; std::vector<std::string> lines; } wrapped;
int helpFirst = 0, helpLineCount = 0;
std::string description();
SearchQuery query;
bool searchFocusedValue = false;
bool& searchFocused_() { return searchFocusedValue; }
settings::Option const* editingNumber_ = nullptr;
// L-46: General resets every setting, Hotkeys resets key bindings. The
// first press arms the button; the second applies. Shapes are per-world
// data and are never touched.
enum class ResetScope { None, All, Section, Keys };
bool resetArmed = false;
bool mapCacheArmed = false;
// The delete button as last drawn: only a click on it deletes.
float mapCacheButtonX = 0, mapCacheButtonWidth = 0;
bool onMapCacheButton(float x) { return mapCacheButtonWidth > 0 && x >= mapCacheButtonX && x < mapCacheButtonX + mapCacheButtonWidth; }
std::optional<input::Target> capturing_;
int captureRow = -1; // The edited row: its buttons replace its switch or stepper.
// Set when a row is chosen before the table was laid out (from the schematic
// menu): scrolled into view on the next draw, with its partner row if any.
bool revealPending = false;
int revealAlso = -1;
input::BindingCapture capture;
input::Behavior targetBehavior(input::Target target);
struct BindingEdit { input::Target target; std::optional<input::Chord> binding; };
std::optional<BindingEdit> bindingEdit;
// The game-key note a binding left in the footer, and the page and row it belongs to: it goes on leaving them.
struct FooterNote { int nav, row; std::string text; };
std::optional<FooterNote> footerNote;
// Find by key (Hotkeys): waiting for the inputs, the inputs pressed (applied
// with the next frame, outside input events), then the inputs shown.
bool findingKey = false;
std::optional<input::Chord> foundKey, keyQuery;
std::string keyQueryName; // As drawn: names need the client, which descriptions lack.
std::string_view categoryKey() {
    return screen::currentNav() > 0 && screen::currentNav() < nav::hotkeys
        ? sections[screen::currentNav() - 1] : std::string_view{};
}
bool hotkeysView() { return screen::currentNav() == nav::hotkeys; }
bool valid(int row) { return row >= 0 && row < static_cast<int>(rows.size()); }
int nextSelectable(int from, int step) {
    for (int row = from; valid(row); row += step) if (rows[row].selectable()) return row;
    return -1;
}
std::vector<int> gameKeys(IClientInstance& current, char const* name) { return input::gameKeymapKeys(current, name); }
std::vector<int> gameDropKeys(IClientInstance& current) { return gameKeys(current, "key.drop"); }
using input::gameKeyCodes;
void rebuild_(bool keepSelection) {
    std::optional<SettingsRow> previous;
    if (keepSelection && valid(selected)) previous = rows[selected];
    // preferences() returns a copy: keep it alive while its bindings are read.
    auto const preferences = Runtime::instance().preferences();
    std::optional<KeyFilter> keys;
    if (keyQuery && hotkeysView()) {
        keys = KeyFilter{*keyQuery, preferences.bindings};
        if (auto client = ll::service::getClientInstance()) {
            keys->dropKeys = gameDropKeys(*client);
            keys->inventoryKeys = gameKeys(*client, "key.inventory");
        }
    }
    std::string search = query.value();
    if (keyQuery) for (auto token : *keyQuery) search += "|" + std::to_string(static_cast<int>(token.device)) + ":" + std::to_string(token.code);
    if (search != revealedFor) { revealed.clear(); revealedFor = search; }
    rows = buildSettingsRows(hotkeysView(), categoryKey(), query, hotkeysView() ? revealed : expanded,
        [](std::string_view key) { return translated(key); },
        searchCollapsed, keys ? &*keys : nullptr);
    selected = -1;
    if (previous)
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i] == *previous) { selected = static_cast<int>(i); break; }
    if (selected < 0) selected = nextSelectable(0, 1);
    first = SettingsTable::clampFirst(first, static_cast<int>(rows.size()), displayed.visible);
}
void captureInput_(input::Token token, bool down) {
    if (findingKey) {
        if (foundKey) return;
        try {
            if (auto value = capture.observe(token, down, input::Behavior::Press)) foundKey = std::move(value);
        } catch (std::exception const&) { screen::setMessage(translated("invalidBinding")); }
        return;
    }
    if (!capturing_ || bindingEdit) return;
    try {
        auto value = capture.observe(token, down, targetBehavior(*capturing_));
        if (value) bindingEdit = BindingEdit{*capturing_, std::move(value)};
    } catch (std::exception const&) { screen::setMessage(translated("invalidBinding")); }
}
void cancelCapture_() {
    // The table stays where it was: selection and scroll are not rebuilt.
    capturing_.reset(); capture.clear(); bindingEdit.reset(); screen::clearMessage();
    findingKey = false; foundKey.reset();
}
void startCapture(input::Target target) {
    capturing_ = target; capture.begin(screen::heldKeys()); screen::clearMessage();
    captureRow = selected;
    first = SettingsTable::reveal(first, captureRow, displayed.visible);
}
// Clear is absent where unbinding would lock the screen shut.
std::vector<std::string_view> captureButtons() {
    if (capturing_ && !capturing_->isRow() && !input::canClear(capturing_->action)) return {"resetShort", "cancelShort"};
    return {"clearShort", "resetShort", "cancelShort"};
}
int captureButtonAt(float x, float y) {
    if (!capturing_ || !valid(captureRow)) return -1;
    int count = static_cast<int>(captureButtons().size());
    int button = displayed.captureButton(x, y, displayed.rowY(captureRow), count);
    return button < 0 ? -1 : button + 3 - count; // 0 Clear, 1 Reset, 2 Cancel
}
void queryChanged() { searchCollapsed.clear(); first = 0; rebuild_(false); }
void startKeyFind() {
    query.clear(); searchFocused_() = false; resetArmed = false;
    findingKey = true; foundKey.reset(); capture.begin(screen::heldKeys()); screen::clearMessage();
}
void clearKeyQuery() {
    if (!keyQuery) return;
    keyQuery.reset(); first = 0; rebuild_(false);
}
// ---- Settings table actions ----
// Read current preferences for every edit so another action cannot be
// overwritten by a stale copy captured when the screen opened.
void adjustOption_(settings::Option const& option, int direction) {
    auto value = Runtime::instance().preferences();
    // Shift steps a number ten of its own steps (DESIGN "Controls"); a choice or switch steps once.
    int const times = option.numeric && screen::heldShift() ? 10 : 1;
    for (int i = 0; i < times; ++i) option.adjust(value, direction);
    screen::setMessage(Runtime::instance().save(value) ? std::string{} : translated("saveError"));
    if (option.id == "schematic.enabled") schematic::actions::resetState();
    // The stepper of a row being typed into shows the typed text; replace it
    // with the stepped value so -/+ are visible at once.
    if (editingNumber_ == &option) {
        screen::number().begin(std::get<float>(option.read(Runtime::instance().preferences())));
        screen::numberReset();
    }
}
bool hasSwitch(FeatureInfo const& feature) {
    return !feature.toggle.empty() || isSessionFeature(feature.id);
}
void toggleFeature(FeatureInfo const& feature) {
    if (auto option = settings::find(feature.toggle)) adjustOption_(*option, 1);
    else if (screen::client() && isSessionFeature(feature.id)) toggleSession(*screen::client(), feature.id);
}
void setExpanded(int row, bool open) {
    if (!valid(row) || !rows[row].heading() || !rows[row].children) return;
    if (open == rows[row].expanded) return;
    if (hotkeysView()) {
        // Hotkeys never folds: pressing a parent shows the children a search left out.
        if (!open) return;
        selected = row;
        revealed.insert(rows[row].feature->id);
        rebuild_(true);
        return;
    }
    bool searching = query.value().find_first_not_of(' ') != std::string::npos;
    auto id = rows[row].feature->id;
    selected = row;
    if (open) { expanded.insert(id); searchCollapsed.erase(id); }
    else { expanded.erase(id); if (searching) searchCollapsed.insert(id); }
    // Rows above the feature are unchanged, so it keeps its index and screen
    // position. Reveal new children only as far as the feature stays visible.
    rebuild_(true);
    if (open && displayed.visible > 0) {
        int last = row;
        while (last + 1 < static_cast<int>(rows.size()) && rows[last + 1].child()
            && rows[last + 1].feature == rows[row].feature) ++last;
        if (last >= first + displayed.visible) first = std::min(row, last - displayed.visible + 1);
    }
    first = SettingsTable::clampFirst(first, static_cast<int>(rows.size()), displayed.visible);
}
void beginNumber(settings::Option const& option) {
    if (!typesNumber(option)) return;
    editingNumber_ = &option;
    screen::number().begin(std::get<float>(option.read(Runtime::instance().preferences())));
    screen::clearMessage();
}
// Enter / Space / click on the name of a row.
void openLayout(std::optional<HudElementId> element) {
    screen::selectNav(nav::hud);
    // Game HUD placement's link names the chat; a part left Standard is not
    // in the editor, so the first one that is, or none.
    auto const preferences = Runtime::instance().preferences();
    if (element && !settings::hudInEditor(preferences, *element))
        element = hudGameDrawn(*element) ? settings::firstGameHudPart(preferences) : std::nullopt;
    hud_editor::select(element);
}
// The bands' editor opens over the inventory once the settings are closed (L-375).
void openBandLayout(recipes::band::Page page) {
    if (!game_language::inWorld()) return;
    recipes::itemList::editLayout(page);
    screen::close();
}
void setSlider(settings::Option const& option, float fraction) {
    auto const& range = *option.numeric;
    float value = settings::stepAt(range.steps(), fraction);
    auto preferences = Runtime::instance().preferences();
    if (option.read(preferences) == settings::OptionValue{value}) return;
    range.write(preferences, value);
    preferences.normalize();
    screen::setMessage(Runtime::instance().save(preferences) ? std::string{} : translated("saveError"));
}
void pressMapCache() {
    if (!std::exchange(mapCacheArmed, true)) return;
    mapCacheArmed = false;
    if (map::store::clear()) screen::setInfo(translated("mapCacheCleared"));
}
// Open buttons on tool rows (L-231): the 24 px state cell is too narrow for
// the word, so the button borrows the gap and a little of the name cell.
constexpr float openButtonWidth = 38;
float openButtonX(SettingsTable const& t) { return t.stateX - (openButtonWidth - SettingsTable::stateWidth); }
void activateRow(int row, bool space) {
    if (!valid(row)) return;
    auto const& entry = rows[row];
    switch (entry.kind) {
    case RowKind::Section: return;
    case RowKind::Feature:
        if (hotkeysView()) {
            if (!entry.expanded) { setExpanded(row, true); return; }
            if (auto primary = primaryAction(*entry.feature)) startCapture(*primary);
            return;
        }
        if (auto primary = primaryAction(*entry.feature); primary && opensTool(*primary)) { screen::openTool(*primary); return; }
        if (space && hasSwitch(*entry.feature)) { toggleFeature(*entry.feature); return; }
        if (entry.children) { setExpanded(row, !entry.expanded); return; }
        if (hasSwitch(*entry.feature)) { toggleFeature(*entry.feature); return; }
        if (auto primary = primaryAction(*entry.feature)) startCapture(*primary);
        return;
    case RowKind::Option:
        if (hotkeysView()) {
            if (auto target = rowTarget(entry)) startCapture(*target);
            return;
        }
        if (entry.option->numeric) beginNumber(*entry.option);
        else adjustOption_(*entry.option, 1);
        return;
    case RowKind::Action: startCapture(*entry.action); return;
    case RowKind::Layout: openLayout(*entry.layout); return;
    case RowKind::BandLayout: openBandLayout(*entry.bandPage); return;
    case RowKind::MapCache: pressMapCache(); return;
    case RowKind::SavedData: row_pages::begin(row_pages::savedData()); return;
    case RowKind::Fixed: return; // read-only: its key cannot be changed
    }
}
void moveSelection(int step) {
    int target = valid(selected) ? selected + step : (step > 0 ? 0 : static_cast<int>(rows.size()) - 1);
    target = std::clamp(target, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    int found = nextSelectable(target, step > 0 ? 1 : -1);
    if (found < 0) found = nextSelectable(target, step > 0 ? -1 : 1);
    if (found >= 0) selected = found;
    first = SettingsTable::reveal(first, selected, displayed.visible);
}
ResetScope resetScope() {
    if (hotkeysView()) return ResetScope::Keys;
    if (query.value().find_first_not_of(' ') != std::string::npos) return ResetScope::None;
    if (screen::currentNav() == 0) return ResetScope::All;
    return categoryKey().empty() ? ResetScope::None : ResetScope::Section;
}
void pressReset(ResetScope scope) {
    if (!resetArmed) { resetArmed = true; return; }
    resetArmed = false;
    auto value = Runtime::instance().preferences();
    if (scope == ResetScope::Keys) value.bindings = {};
    else if (scope == ResetScope::Section) resetSection(value, categoryKey());
    else value = Settings{};
    screen::setMessage(Runtime::instance().save(value) ? std::string{} : translated("saveError"));
    rebuild_(false);
}
void handleClick(SettingsTable::Hit const& hit, bool right) {
    if (!right && displayed.onListScrollbar(hit.x, hit.y)) {
        screen::holdScrollbar(listBar(displayed), hit.y, [](float pos) { first = static_cast<int>(std::lround(pos)); }, &first);
        return;
    }
    if (!right && displayed.onDescriptionScrollbar(hit.x, hit.y, helpLineCount)) {
        screen::holdScrollbar(descriptionBar(displayed, helpLineCount, helpFirst), hit.y,
            [](float pos) { helpFirst = static_cast<int>(std::lround(pos)); }, &helpFirst);
        return;
    }
    if (!(hit.zone == Zone::Row && valid(hit.index) && rows[hit.index].kind == RowKind::MapCache && !right
          && onMapCacheButton(hit.x)))
        mapCacheArmed = false;
    if (!capturing_ && !findingKey && hotkeysView() && !right && displayed.keyFind(hit.x, hit.y)) {
        resetArmed = false; screen::finishEditing(); startKeyFind(); return;
    }
    auto scope = capturing_ || findingKey ? ResetScope::None : resetScope();
    bool head = scope != ResetScope::None && displayed.headAction(hit.x, hit.y, hotkeysView());
    if (!head || right) resetArmed = false;
    if (head && !right) { screen::finishEditing(); pressReset(scope); return; }
    if (hit.zone != Zone::Row || !valid(hit.index) || rows[hit.index].kind != RowKind::Option
        || editingNumber_ != rows[hit.index].option) screen::finishEditing();
    if (findingKey) {
        if (hit.zone == Zone::Footer && !right && displayed.footerButton(hit.x, hit.y) == 0) cancelCapture_();
        return;
    }
    if (capturing_) {
        int button = right ? -1 : captureButtonAt(hit.x, hit.y);
        if (button == 2) cancelCapture_();
        else if (button >= 0) bindingEdit = BindingEdit{*capturing_, button == 0
            ? std::optional<input::Chord>(input::Chord{}) : std::nullopt};
        return;
    }
    // The header and the sidebar answer the left button only.
    if (right && hit.zone != Zone::Row) return;
    switch (hit.zone) {
    case Zone::Search: clearKeyQuery(); searchFocused_() = true; return;
    case Zone::Close: screen::leaveView(); return;
    case Zone::Version: copyVersion_(); return;
    case Zone::Nav: searchFocused_() = false; screen::selectNav(hit.index); return;
    case Zone::Row: break;
    default: return;
    }
    searchFocused_() = false;
    keyboardTip = false;
    if (!valid(hit.index) || !rows[hit.index].selectable()) return;
    selected = hit.index;
    auto const& entry = rows[hit.index];
    if (right) {
        if (entry.option && !hotkeysView()) adjustOption_(*entry.option, -1);
        return;
    }
    // Hotkeys has no state column: a press edits the key in the key column, nothing else changes a setting.
    if (hotkeysView() && (entry.kind == RowKind::Feature || entry.kind == RowKind::Option)) {
        auto const target = rowTarget(entry);
        if (hit.column == Column::Key && target) startCapture(*target);
        else if (entry.kind == RowKind::Feature && !entry.expanded) setExpanded(hit.index, true);
        return;
    }
    switch (entry.kind) {
    case RowKind::Feature:
        if (auto primary = primaryAction(*entry.feature); primary && opensTool(*primary)) {
            float openX = openButtonX(displayed);
            if (hit.x >= openX && hit.x < openX + openButtonWidth) { screen::openTool(*primary); return; }
        }
        if (hit.column == Column::State) toggleFeature(*entry.feature);
        else if (hit.column == Column::Key) {
            if (auto primary = primaryAction(*entry.feature)) startCapture(*primary);
        } else if (entry.children) setExpanded(hit.index, !entry.expanded);
        return;
    case RowKind::Option: {
        // A press on the key cell edits the row's key, its action's or its own (L-472).
        if (auto target = rowTarget(entry); target && hit.column == Column::Key) { startCapture(*target); return; }
        auto value = entry.option->read(Runtime::instance().preferences());
        if (std::holds_alternative<bool>(value)) {
            // A gesture's key caps are read-only: a press on them does nothing (SETTINGS-KEYMAP.md).
            if (hit.column == Column::Key && fixedPressOf(entry.option->id)) return;
            if (hit.column != Column::Name) adjustOption_(*entry.option, 1);
            return;
        }
        if (entry.option->numeric) {
            // While typing, the row shows `- value +`, so clicks go to its ends.
            if (editingNumber_ == entry.option) {
                int part = displayed.numberEditPart(hit.x);
                if (part == -1 || part == 1) adjustOption_(*entry.option, part);
                else if (part == 0) beginNumber(*entry.option);
                return;
            }
            float const valueWidth = sliderValueWidthOf(*entry.option);
            float fraction = displayed.sliderFraction(hit.x, valueWidth);
            if (fraction < 0) { beginNumber(*entry.option); return; }
            if (hit.x < displayed.sliderX()) return;
            sliderDrag = entry.option;
            setSlider(*entry.option, fraction);
            return;
        }
        int part = displayed.stepperPart(hit.x);
        if (part == -1 || part == 1) adjustOption_(*entry.option, part);
        else if (part == 0) adjustOption_(*entry.option, 1);
        return;
    }
    case RowKind::Action:
        if (!hotkeysView() && opensTool(*entry.action)) {
            float openX = openButtonX(displayed);
            if (hit.x >= openX && hit.x < openX + openButtonWidth) { screen::openTool(*entry.action); return; }
        }
        if (hit.column == Column::Key) startCapture(*entry.action);
        return;
    case RowKind::Layout: openLayout(*entry.layout); return;
    case RowKind::BandLayout: openBandLayout(*entry.bandPage); return;
    case RowKind::MapCache: if (onMapCacheButton(hit.x)) pressMapCache(); return;
    case RowKind::SavedData: row_pages::begin(row_pages::savedData()); return;
    default: return;
    }
}
void handleKey(int key) {
    if (searchFocused_()) {
        // A found key is one unit in the field (L-159); Esc leaves the field keeping it (L-417).
        if (keyQuery && key == 0x08) { clearKeyQuery(); return; }
        switch (key) {
        case 0x41: if (screen::heldCtrl() && !keyQuery) query.selectAll(); break;
        case 0x08: if (query.backspace()) queryChanged(); break;
        case 0x1b: searchFocused_() = false; break;
        case 0x0d: case 0x09: case 0x28:
            searchFocused_() = false; selected = nextSelectable(0, 1); first = 0; break;
        }
        return;
    }
    if (editingNumber_) {
        screen::numberKey(key);
        return;
    }
    auto* entry = valid(selected) ? &rows[selected] : nullptr;
    int page = std::max(1, displayed.visible - 1);
    switch (key) {
    case 0x1b: screen::leaveView(); break;
    case 0x08: clearKeyQuery(); break;
    case 0x26: moveSelection(-1); keyboardTip = true; break;
    case 0x28: moveSelection(1); keyboardTip = true; break;
    case 0x21: moveSelection(-page); keyboardTip = true; break;
    case 0x22: moveSelection(page); keyboardTip = true; break;
    case 0x24: selected = -1; moveSelection(1); keyboardTip = true; break; // Home
    case 0x23: selected = static_cast<int>(rows.size()); moveSelection(-1); keyboardTip = true; break; // End
    case 0x09: screen::nextNav(screen::heldShift()); break;
    case 0x25: case 0x27: {
        int direction = key == 0x27 ? 1 : -1;
        if (!entry) break;
        if (entry->heading()) setExpanded(selected, direction > 0);
        else if (entry->option && !hotkeysView()) adjustOption_(*entry->option, direction); // Hotkeys changes keys only
        break;
    }
    case 0x0d: activateRow(selected, false); break;
    case 0x20: activateRow(selected, true); break;
    }
}

// ---- Settings table drawing ----
std::string featureName(FeatureInfo const& feature) { return translated(feature.name); }
// The note after the header's version while features are paused (L-137).
std::string pausedHeader() { return capabilitiesPaused() ? "  " + translated("paused.header") : std::string{}; }
// " (paused)" after a gated feature on an unverified game (L-137).
std::string pausedSuffix(std::string_view feature) {
    auto level = pausedLevel(feature);
    if (level == paused::Level::No) return {};
    return " (" + translated(level == paused::Level::Fully ? "paused.full" : "paused.partly") + ")";
}
// Why a feature or row that needs the server side does not work where the player is, as a string's key.
std::string_view unusableHere(std::uint32_t serverSide) {
    if (!serverSide) return {};
    auto* client = screen::client();
    return information::unusableReason(information::serverLink::support(serverSide, client && client->getLocalPlayer()));
}
// " (unavailable)" after it, as " (paused)".
std::string unusableSuffix(std::uint32_t serverSide) {
    return unusableHere(serverSide).empty() ? std::string{} : " (" + translated("serverSide.unavailable") + ")";
}
std::string actionLabel(input::Action action, bool child = false) {
    return actionName(translated(actionTranslationKey(action, child)));
}
// An action named alone: composed from the tree (L-372).
std::string actionTitle(input::Action action) {
    return ui::actionTitle(action, [](std::string_view key) { return translated(key); });
}
// An action or a row's own key named alone.
std::string targetTitle(input::Target target) {
    return ui::targetTitle(target, [](std::string_view key) { return translated(key); });
}
input::Behavior targetBehavior(input::Target target) {
    if (!target.isRow()) return input::actions[static_cast<size_t>(target.action)].behavior;
    auto const* option = settings::find(target.row);
    return option ? rowKeyBehavior(*option) : input::Behavior::Press;
}
std::string behaviorText(input::Target target) {
    auto behavior = targetBehavior(target);
    // Freelook is the one action whose activation is a named feature setting.
    if (target == input::Action::Freelook && Runtime::instance().preferences().camera.freelookToggle)
        behavior = input::Behavior::Toggle;
    return translated(behavior == input::Behavior::Hold ? "behavior.hold"
        : behavior == input::Behavior::Toggle ? "behavior.toggle" : "behavior.press");
}
// What the capture accepts, where the binding is edited (L-231): wheel turns
// are valid only for actions that fire once per input.
std::string captureText(input::Target target) {
    return translated(targetBehavior(target) == input::Behavior::Hold
        ? "captureInlineHold" : "captureInline");
}
std::string optionValueText(settings::Option const& option, settings::OptionValue const& value) {
    return ui::optionValueText(option, value, [](std::string_view key) { return translated(key); });
}
std::vector<std::string> bindingKeys(IClientInstance& current, input::Target target) {
    // The snapshot is shared, not copied as preferences() would: keep it alive while its bindings are read.
    auto const published = Runtime::instance().snapshot();
    std::vector<std::string> keys;
    if (target.isRow()) {
        for (auto token : input::effectiveChord(published->bindings, target)) keys.push_back(bindingChordName(current, input::Chord{token}));
        return keys;
    }
    auto const action = target.action;
    auto const& binding = published->bindings[static_cast<size_t>(action)];
    if (binding) {
        for (auto token : *binding) keys.push_back(bindingChordName(current, input::Chord{token}));
        return keys;
    }
    // Defaults draw as one cap per token too, so Alt + Wheel up/down do not
    // become one clipped cap while the same user-set chord shows two (L-242).
    for (auto token : input::defaultChord(action)) keys.push_back(bindingChordName(current, input::Chord{token}));
    return keys;
}
std::vector<std::string> chordKeys(IClientInstance& current, input::Chord const& chord) {
    std::vector<std::string> keys;
    for (auto token : chord) keys.push_back(bindingChordName(current, input::Chord{token}));
    return keys;
}
// The caps a binding meeting something gets (L-412): filled when it takes a whole chord, a fixed press or a
// game key (that stops there), outlined when it only overlaps or shares a click (both happen).
KeyTone conflictTone(input::Relation relation) {
    return relation == input::Relation::Shared ? KeyTone::Filled
        : relation == input::Relation::Overlap ? KeyTone::Outline : KeyTone::Plain;
}
// The tone of a binding listed in the conflict tip, by how it meets the one the tip is for.
KeyTone linkTone(input::Link link) { return link == input::Link::Same ? KeyTone::Filled : KeyTone::Outline; }
input::GameKeyCodes const& currentGameKeys() {
    static input::GameKeyCodes const none{};
    auto client = ll::service::getClientInstance();
    return client ? gameKeyCodes(*client) : none;
}
// Everything the chord meets where it works (input::overlaps), for every display. The snapshot is shared, not
// copied as preferences() would.
std::vector<input::Overlap> overlapsOf(input::Target target, input::Chord const& chord) {
    auto const published = Runtime::instance().snapshot();
    return input::overlaps(input::whereActs(target).layers, chord, published->bindings, currentGameKeys(), target);
}
std::vector<input::Overlap> overlapsOf(input::Target target) {
    auto const published = Runtime::instance().snapshot();
    return input::overlaps(published->bindings, target, currentGameKeys());
}
// The key cells' tones, worked out again only when the bindings or the game's keys change (DESIGN rule 9).
KeyTone keyCellTone(input::Target target) {
    static std::shared_ptr<Settings const> settings;
    static input::GameKeyCodes game;
    static std::array<std::optional<KeyTone>, input::actions.size()> tones;
    static std::map<std::string_view, KeyTone> rowTones; // by option id, as the bindings keep them
    auto published = Runtime::instance().snapshot();
    auto const& codes = currentGameKeys();
    if (published != settings || codes != game) {
        settings = std::move(published);
        game = codes;
        tones.fill(std::nullopt);
        rowTones.clear();
    }
    auto const work = [&] { return conflictTone(input::strongest(input::overlaps(settings->bindings, target, game))); };
    if (target.isRow()) {
        auto found = rowTones.find(target.row);
        if (found == rowTones.end()) found = rowTones.emplace(target.row, work()).first;
        return found->second;
    }
    auto& tone = tones[static_cast<size_t>(target.action)];
    if (!tone) tone = work();
    return *tone;
}
std::string fixedName(input::FixedPress const& press);
std::vector<std::string> fixedKeys(IClientInstance& current, input::FixedPress const& press);
// The game's own words for one of its keys, as its controls screen names it.
std::string gameKeyName(size_t index) {
    std::string const key{input::gameKeys[index].name};
    std::string name = getI18n().get(key, getI18n().getCurrentLanguage());
    return name.empty() ? key : name;
}
// The tip's lines for the game's click or key, empty for another binding or a fixed press: a key taken in play
// and on item screens has a line for each.
std::vector<std::string> gameLines(input::Overlap const& entry) {
    if (entry.source != input::OverlapSource::GameKey) return {};
    std::vector<std::string> lines;
    if (entry.where & input::layer::gameplay) lines.push_back(translated("tip.gameKeyPlay", gameKeyName(entry.index)));
    if (entry.where & input::layer::itemScreen) lines.push_back(translated("tip.gameKeyScreen", gameKeyName(entry.index)));
    return lines;
}
std::string gameLine(input::Overlap const& entry) {
    if (entry.source == input::OverlapSource::GameClick) {
        switch (entry.click) {
        case input::GameClick::Attack: return translated("tip.gameAttack");
        case input::GameClick::Use: return translated("tip.gameUse");
        case input::GameClick::Pick: return translated("tip.gamePick");
        default: return translated("tip.screenClick");
        }
    }
    auto const lines = gameLines(entry);
    return lines.empty() ? std::string{} : lines.front();
}
// What a listed binding or fixed press is called alone: "Feature > child" for a fixed press.
std::string overlapName(input::Overlap const& entry) {
    if (entry.source == input::OverlapSource::Binding) return targetTitle(entry.target());
    auto const& press = input::fixedPresses[entry.index];
    return translated(featureNameKey(press.feature)) + " > " + fixedName(press);
}
// One line for the capture line and the footer after binding: the game's line alone, or the count with the
// first thing met; empty when nothing is met.
std::string overlapSummary(std::vector<input::Overlap> const& list) {
    if (list.empty()) return {};
    if (list.size() == 1 && !gameLine(list.front()).empty()) return gameLine(list.front());
    auto const first = std::find_if(list.begin(), list.end(), [](auto const& e) { return gameLine(e).empty(); });
    return translated("tip.overlapLine", std::to_string(list.size()), first != list.end() ? overlapName(*first) : gameLine(list.front()));
}
// Open buttons on tool rows (L-231). The 24 px state cell is too narrow for
// the word, so the button borrows the gap and a little of the name cell.
bool openButtonHovered(SettingsTable const& t, SettingsTable::Hit const& hover, int row) {
    float x = openButtonX(t);
    return hover.zone == Zone::Row && hover.index == row && hover.x >= x && hover.x < x + openButtonWidth;
}
void drawOpenButton(MinecraftUIRenderContext& context, SettingsTable const& t, float y, bool hovered) {
    // Same row and cap style as the key cell beside it, so the two line up.
    float x = openButtonX(t), cy = y + 2;
    fill(context,x,cy,openButtonWidth,capHeight,palette::keyFill);
    if (hovered) fill(context,x,cy,openButtonWidth,capHeight,palette::white,.1f);
    frame(context,x,cy,openButtonWidth,capHeight,palette::keyEdge);
    fill(context,x+1,cy+capHeight-2,openButtonWidth-2,1,palette::shade,.5f);
    labelScaled(context,x,cy+boxTextInset(),openButtonWidth,translated("open"),1.f,palette::text,Align::Center,true);
}
void drawKeyCell(MinecraftUIRenderContext& context, IClientInstance& current, float y, input::Target action) {
    // Cap text sits at the cap top in Japanese; start the cap low enough that
    // its text lines up with the row name at y + 3.
    float x = displayed.keyX, width = displayed.keyWidth, cy = y + 2;
    if (capturing_ == action) {
        // The selected row marks the cell; the keys held draw as the caps they
        // become, followed by a text field's caret, so a kept chord does not move.
        if (capture.value().empty()) {
            label(context,x,cy+1,width,translated("captureBox"),palette::faint);
            caretBar(context,x,cy-1,capHeight+2);
        } else caretBar(context,x+keycaps(context,x,cy,width-3,chordKeys(current,capture.value()))+2,cy-1,capHeight+2);
        return;
    }
    auto keys = bindingKeys(current, action);
    if (keys.empty()) { label(context,x,cy+1,width,translated("unbound"),palette::faint); return; }
    keycaps(context,x,cy,width,keys,keyCellTone(action));
}
float badge(MinecraftUIRenderContext& context, float x, float y, std::string text, Rgb color) {
    float w = textWidth(context, text) + 5;
    // On the key caps' line, so its letters stand on the row's.
    frame(context,x,y+2,w,capHeight,color);
    label(context,x+3,y+2+boxTextInset(),w-3,std::move(text),color);
    return w;
}
// Name cell with optional trailing count and badges (experimental, needs the server side), truncated to fit.
void drawName(MinecraftUIRenderContext& context, float x, float y, float right, std::string name, Rgb color,
              int count, bool experimental, bool serverSide = false) {
    std::string countText = count > 0 ? std::to_string(count) : std::string{};
    std::string exp = experimental ? translated("experimental") : std::string{};
    std::string side = serverSide ? translated("serverSide.badge") : std::string{};
    float extras = (count > 0 ? textWidth(context, countText) + 5 : 0) + (experimental ? textWidth(context, exp) + 10 : 0)
        + (serverSide ? textWidth(context, side) + 10 : 0);
    float nameWidth = std::max(0.0f, right - x - extras);
    label(context,x,y+3,nameWidth,name,color);
    float cursor = x + std::min(nameWidth, textWidth(context, name)) + 5;
    if (count > 0) { label(context,cursor,y+3,right-cursor,countText,palette::faint); cursor += textWidth(context, countText) + 5; }
    if (experimental && cursor + 8 < right) cursor += badge(context,cursor,y,std::move(exp),palette::experimental) + 5;
    if (serverSide && cursor + 8 < right) badge(context,cursor,y,std::move(side),palette::dim);
}
void drawOptionStepper(MinecraftUIRenderContext& context, float y, settings::Option const& option, std::string const& value,
                 bool editing, glm::vec2 pointer, bool warn = false) {
    // A number shows this box only while it is typed, at the row's right end (L-469).
    float x = option.numeric ? displayed.numberEditX() : displayed.stepperX(), w = displayed.stepperWidth(), aw = SettingsTable::arrowWidth;
    drawStepper(context,x,y+1,w,SettingsTable::rowHeight-2,option.numeric.has_value(),value,
        {.editing = editing ? &screen::number() : nullptr, .warn = warn, .cell = aw, .pointerX = pointer.x, .pointerY = pointer.y});
}
// A link row's value ("Edit in HUD layout >") starts at the key column, where the eye already is
// (maintainer 2026-11-23); a text longer than that column moves left to end at the row's edge, never cut.
float linkX(MinecraftUIRenderContext& context, SettingsTable const& t, std::string const& text) {
    float const right = t.stateX + t.controlWidth();
    return std::max(t.stateX, std::min(t.keyX, right - textWidth(context, text)));
}
// The tree guide of a child row. A row under a row (L-475) has its own, one step in; the feature's
// passes it while a later row still hangs on it.
void drawGuide(MinecraftUIRenderContext& context, float y, SettingsRow const& row) {
    auto line = [&](float left, float top, float width, float height) { fill(context,left,top,width,height,palette::white,.18f); };
    float x = displayed.nameX + 3;
    if (row.under) {
        if (row.guidePasses) line(x,y,1,SettingsTable::rowHeight);
        x += SettingsTable::childIndent;
    }
    // The last row's line reaches the branch, so the corner has its pixel.
    line(x,y,1,row.lastChild ? SettingsTable::rowHeight / 2 + 1 : SettingsTable::rowHeight);
    line(x+1,y+SettingsTable::rowHeight/2,5,1);
}
std::string navLabel(int index) {
    if (index == 0) return translated("nav.all");
    if (index == nav::hotkeys) return translated("nav.hotkeys");
    if (index == nav::shapes) return translated("nav.shapes");
    if (index == nav::waypoints) return translated("nav.waypoints");
    if (index == nav::schematics) return translated("nav.schematics");
    if (index == nav::worldMap) return translated("nav.worldMap");
    if (index == nav::hud) return translated("nav.hudLayout");
    auto key = std::string(sections[index-1]);
    return translated(key);
}
// Where an action works (L-372): the tip and the footer use the full names, Hotkeys' place column the short ones.
std::string placeNames(unsigned layers, bool brief) {
    std::string text;
    auto add = [&](unsigned bit, char const* full, char const* shortKey) {
        if (layers & bit) text += (text.empty() ? std::string{} : translated("where.join")) + translated(brief ? shortKey : full);
    };
    add(input::layer::gameplay, "where.gameplay", "where.short.gameplay");
    add(input::layer::itemScreen, "where.itemScreen", "where.short.itemScreen");
    add(input::layer::window, "where.window", "where.short.window");
    add(input::layer::outsideWorld, "where.outsideWorld", "where.short.outsideWorld");
    return text;
}
std::string whereText(unsigned layers) { return placeNames(layers, false); }
// The footer's line: the places in full, then on what and the condition.
std::string placeLine(unsigned layers, input::Condition condition, input::FixedTarget target) {
    auto text = whereText(layers);
    auto note = [&](char const* key) { text = translated("where.withNote", text, translated(key)); };
    if (target == input::FixedTarget::LamiumList) note("where.target.lamiumList");
    if (target == input::FixedTarget::GameSlot) note("where.target.gameSlot");
    if (condition == input::Condition::FreeCamera) note("where.cond.freeCamera");
    if (condition == input::Condition::Recipes) note("where.cond.recipes");
    if (condition == input::Condition::Plan) note("where.cond.plan");
    return translated("where.line", text);
}
// A fixed press's caps: as a binding names the token, the game's key for the drop key, or words (a drag).
std::vector<std::string> fixedKeys(IClientInstance& current, input::FixedPress const& press) {
    std::vector<std::string> keys;
    for (int i = 0; i < input::fixedCapCount(press); ++i) {
        auto const& cap = press.caps[i];
        if (cap.game()) {
            // The key the game has for dropping or its inventory, as its keymap names it; the words where it has none.
            auto const codes = cap.drop ? gameDropKeys(current) : gameKeys(current, "key.inventory");
            keys.push_back(codes.empty() ? translated(cap.text) : keyName(current, codes.front()));
            continue;
        }
        if (cap.bound())
            if (auto names = chordKeys(current, input::heldKeys(Runtime::instance().snapshot()->bindings, cap.action)); !names.empty()) {
                keys.insert(keys.end(), names.begin(), names.end());
                continue;
            }
        if (!cap.text.empty()) { keys.push_back(translated(cap.text)); continue; }
        if (auto names = chordKeys(current, input::Chord{cap.token}); !names.empty()) keys.push_back(names.front());
    }
    return keys;
}
std::string fixedName(input::FixedPress const& press) {
    if (auto option = settings::find(press.option)) return splitLabel(translated(option->label)).name;
    return translated(press.name);
}
// A fixed press whose feature or own switch is off: its row is drawn dimmed.
bool fixedOff(input::FixedPress const& press, Settings const& value) {
    if (effectsPaused(press.feature, value)) return true;
    auto option = settings::find(press.option);
    return option && !std::get<bool>(option->read(value));
}
// Hotkeys' place column: as wide as its longest short name, never more than a third of the names' room.
float placeWidth = 0;
float placeColumnWidth(MinecraftUIRenderContext& context, SettingsTable const& t) {
    float width = 0;
    std::set<unsigned> seen;
    for (size_t i = 0; i < input::actions.size(); ++i) seen.insert(input::whereActs(static_cast<input::Action>(i)).layers);
    for (auto const& press : input::fixedPresses) seen.insert(press.where);
    for (unsigned layers : seen) width = std::max(width, textWidth(context, placeNames(layers, true)));
    return std::min(width + 2, (t.keyX - t.nameX) / 3);
}
float placeX(SettingsTable const& t) { return t.keyX - SettingsTable::gap - placeWidth; }
std::string baseDescription() {
    if (capturing_) return targetTitle(*capturing_) + " - " + behaviorText(*capturing_);
    // A category's reset waits for its second press: say what it resets (L-340).
    if (resetArmed && resetScope() == ResetScope::Section) {
        std::string names;
        for (auto const& group : groups)
            if (group.section == categoryKey()) names += (names.empty() ? "" : ", ") + translated(group.key);
        return translated("reset.sectionWhat", names);
    }
    if (findingKey) return translated("keyFind.prompt");
    if (!valid(selected) && keyQuery && hotkeysView())
        return translated("keyFind.none", keyQueryName);
    if (!valid(selected)) return query.value().find_first_not_of(' ') != std::string::npos
        ? translated("noResultsFor", query.value()) : std::string{};
    auto const& entry = rows[selected];
    switch (entry.kind) {
    case RowKind::Feature: {
        auto text = translated(entry.feature->description);
        if (auto primary = primaryAction(*entry.feature)) {
            text += " " + behaviorText(*primary);
            if (hotkeysView()) {
                auto const where = input::whereActs(*primary);
                text += "\n" + placeLine(where.layers, where.condition, input::FixedTarget::None);
            }
        }
        return text;
    }
    case RowKind::Option: {
        if (auto warning = optionWarning(entry.option->id,Runtime::instance().preferences())) return translated(*warning);
        auto helpKey = "help." + std::string(entry.option->id);
        auto help = translated(helpKey);
        auto text = help != helpKey ? help : translated(entry.feature->description);
        if (typesNumber(*entry.option)) {
            auto const& range = *entry.option->numeric;
            text += "\n" + translated("numberRangeLine", range.smallest(), range.maximum);
        }
        // The setting's own help stays readable under the note.
        switch (rowPause(entry.feature->id,entry.option->id,Runtime::instance().preferences())) {
        case RowPause::MainSwitch: text = translated("help.effectsPaused") + "\n" + text; break;
        case RowPause::NeededRow:
            text = rowNeedNote(*rowNeed(entry.option->id),true,[](std::string_view key) { return translated(key); }) + "\n" + text;
            break;
        case RowPause::None: break;
        }
        // Where its key works (Hotkeys) or where its fixed gesture does (L-372).
        if (auto target = rowTarget(entry); target && hotkeysView()) {
            auto const where = input::whereActs(*target);
            text += "\n" + placeLine(where.layers, where.condition, input::FixedTarget::None);
        } else if (auto press = fixedPressOf(entry.option->id)) {
            text += "\n" + translated("fixed.sentences", translated("fixed.help"),
                placeLine(press->where, input::Condition::None, press->target));
        }
        return text;
    }
    case RowKind::Action: {
        // An action may explain itself ("help.key.<id>"); the press/hold/toggle note follows.
        auto helpKey = "help.key." + std::string(input::actions[static_cast<size_t>(*entry.action)].id);
        auto help = translated(helpKey);
        auto text = (hotkeysView() ? featureName(*entry.feature) + ": " : std::string{})
            + (help != helpKey ? help + " " : std::string{}) + behaviorText(*entry.action);
        // Hotkeys names where it works in full, with what must also hold (L-372).
        if (hotkeysView()) {
            auto const where = input::whereActs(*entry.action);
            text += "\n" + placeLine(where.layers, where.condition, input::FixedTarget::None);
        }
        return text;
    }
    case RowKind::Fixed: {
        auto const& press = input::fixedPresses[static_cast<size_t>(entry.press)];
        std::string keys;
        if (auto client = ll::service::getClientInstance())
            for (auto const& key : fixedKeys(*client, press)) keys += (keys.empty() ? "" : " + ") + key;
        // Sentences joined as the language does: Japanese and Chinese take no space after "。".
        auto help = translated(input::fixedAction(press) ? "fixed.helpShapeKey" : "fixed.help");
        if (!press.option.empty()) help = translated("fixed.sentences", help, translated("fixed.helpSwitch"));
        auto text = featureName(*entry.feature) + ": " + translated("fixed.summary", fixedName(press), keys, help);
        return text + "\n" + placeLine(press.where, input::Condition::None, press.target);
    }
    case RowKind::Layout: return translated("help.layoutLink");
    case RowKind::BandLayout: return translated(game_language::inWorld() ? "help.band.layoutLink" : "help.band.layoutLinkOutside");
    case RowKind::MapCache: return translated("help.mapCache");
    case RowKind::SavedData: {
        // The footer has the name in full, however little of it the row has room for.
        auto name = saved_data_view::currentName();
        return (name.empty() ? std::string() : translated("savedData.current", name) + "  ") + translated("help.savedData");
    }
    default: return {};
    }
}
std::string description() {
    auto text = baseDescription();
    if (!capturing_ && !findingKey && valid(selected) && rows[selected].feature) {
        auto detail = capabilityDetails(rows[selected].feature->id);
        if (!detail.empty()) text += (text.empty() ? "" : "\n") + detail;
        // First, as the footer shows two lines before it is scrolled.
        auto const& row = rows[selected];
        if (auto reason = unusableHere(row.option ? optionServerSide(row.option->id) : row.feature->serverSide); !reason.empty()) text = translated(reason) + "\n" + text;
    }
    return text;
}
// The action whose key cell gets the conflict tooltip: the hovered key cell,
// else the keyboard-selected row.
std::optional<std::pair<int, input::Target>> tipTarget(SettingsTable const& t, SettingsTable::Hit const& hover) {
    auto actionAt = [&](int row) -> std::optional<std::pair<int, input::Target>> {
        if (!valid(row) || row < t.first || row >= t.first + t.visible) return {};
        if (auto target = rowTarget(rows[row])) return std::pair{row, *target};
        return {};
    };
    if (hover.zone == Zone::Row && hover.column == Column::Key)
        if (auto target = actionAt(hover.index)) return target;
    if (keyboardTip) return actionAt(selected);
    return {};
}
std::string linkTitle(input::Link link) {
    switch (link) {
    case input::Link::Same: return "tip.same";
    case input::Link::StartsWithThis: return "tip.starts";
    case input::Link::ContainsThis: return "tip.contains";
    case input::Link::InsideThis: return "tip.inside";
    default: return "tip.reordered";
    }
}
// Lists everything the action's chord meets (L-412): the game's click and keys as lines, then other
// bindings grouped by how they relate and fixed presses, below the key cell (above it when there is more
// room there).
bool drawConflictTip(MinecraftUIRenderContext& context, IClientInstance& current, SettingsTable const& t, int row,
                     input::Target action, bool hoveredKey) {
    auto const preferences = Runtime::instance().preferences();
    auto const chord = input::effectiveChord(preferences.bindings, action);
    if (chord.empty()) return false;
    auto const met = overlapsOf(action, chord);
    auto const keys = chordKeys(current, chord);
    // The listed rows: other bindings and fixed presses; the game's uses are lines above them.
    struct Item { std::vector<std::string> caps; std::string name, where, group, groupNote; KeyTone tone; };
    std::vector<Item> items;
    std::vector<std::string> notes;
    for (auto const& entry : met) {
        if (auto lines = gameLines(entry); !lines.empty()) { notes.insert(notes.end(), lines.begin(), lines.end()); continue; }
        if (auto line = gameLine(entry); !line.empty()) { notes.push_back(std::move(line)); continue; }
        if (entry.source == input::OverlapSource::Binding) {
            items.push_back({chordKeys(current, input::effectiveChord(preferences.bindings, entry.target())), overlapName(entry),
                whereText(entry.where), translated(linkTitle(entry.link)), translated(linkTitle(entry.link) + "Note"), linkTone(entry.link)});
        } else {
            items.push_back({fixedKeys(current, input::fixedPresses[entry.index]), overlapName(entry), whereText(entry.where),
                translated("tip.fixed"), translated(entry.both ? "tip.fixedBothNote" : "tip.fixedNote"),
                entry.relation == input::Relation::Shared && !entry.both ? KeyTone::Filled : KeyTone::Outline});
        }
    }
    // Hovering the key cell reveals a binding only when the cell clips it; the
    // keyboard tip still appears only when the chord meets something (L-235).
    bool const warns = !met.empty();
    if (!hoveredKey && !warns) return false;
    if (hoveredKey && !warns && keycapsWidth(context, keys) <= t.keyWidth) return false;
    constexpr float pad = 4, headHeight = 15, lineHeight = 12, titleHeight = 13, itemHeight = 14;
    // Size the tip to the chord it reveals: the count on the right must not
    // squeeze the caps the row clipped (L-235).
    auto const relation = input::strongest(met);
    std::string count = met.empty() ? std::string{}
        : translated(relation == input::Relation::Shared ? "tip.countShared" : "tip.count", std::to_string(met.size()));
    float capsWidth = keycapsWidth(context, keys);
    float countWidth = count.empty() ? 0 : textWidth(context, count) + 8;
    float available = std::max(80.0f, t.width - 2*SettingsTable::pad);
    // Wide enough for a short note in two lines and for each listed binding's caps, name and place on one (L-372).
    float width = std::max(met.empty() ? 120.0f : 240.0f, 2*pad + capsWidth + countWidth);
    for (auto const& item : items) {
        float caps = keycapsWidth(context, item.caps);
        float text = 5 + textWidth(context, item.name) + 6 + textWidth(context, item.where);
        width = std::max(width, 2*pad + std::max(caps / .45f, caps + text));
    }
    width = std::min(available, width);
    float inner = width - 2*pad;
    float headerWidth = std::max(40.0f, inner - countWidth);
    float capsHeight = keycapsWrapHeight(context, headerWidth, keys, 3);
    // With a count the caps share the top row with it and leave a little
    // space below; alone they keep equal padding.
    float header = met.empty() ? capsHeight : std::max(headHeight, capsHeight + 4);
    bool leads = std::any_of(met.begin(), met.end(), [](auto const& e) {
        return e.source == input::OverlapSource::Binding && e.link == input::Link::StartsWithThis; });
    if (input::firesOnRelease(preferences.bindings, action)) notes.push_back(translated("tip.release"));
    else if (leads && targetBehavior(action) == input::Behavior::Hold)
        notes.push_back(translated("tip.holdLeads"));
    // As many lines as the note wraps to (a Japanese note can take three), not a guessed two.
    auto lines = [&](std::string const& text) { return paragraphLines(context, inner, text, 4); };
    float notesHeight = 0;
    for (auto const& note : notes) notesHeight += lines(note) * lineHeight;
    // Items that fit the budget; the rest are counted on a last line.
    auto fitting = [&](float budget, float& height) {
        height = 2*pad + header + notesHeight;
        size_t shown = 0;
        for (; shown < items.size(); ++shown) {
            bool group = shown == 0 || items[shown].group != items[shown-1].group;
            float need = (group ? titleHeight + lines(items[shown].groupNote) * lineHeight : 0) + itemHeight;
            float reserve = shown + 1 < items.size() ? lineHeight : 0;
            if (height + need + reserve > budget) break;
            height += need;
        }
        if (shown < items.size()) height += lineHeight;
        return shown;
    };
    float rowTop = t.rowY(row), rowBottom = rowTop + SettingsTable::rowHeight;
    float below = t.top + t.height - 2 - (rowBottom + 1), above = rowTop - 1 - (t.top + 2);
    float height = 0;
    size_t shown = fitting(std::numeric_limits<float>::infinity(), height);
    bool under = height <= below || (height > above && below >= above);
    if (height > (under ? below : above)) shown = fitting(under ? below : above, height);
    float x = std::max(t.left + 2, t.keyX + t.keyWidth - width);
    float y = under ? rowBottom + 1 : rowTop - 1 - height;

    drawTipBox(context,x,y,width,height,warns);
    float cursor = y + pad;
    keycapsWrap(context,x+pad,cursor,headerWidth,keys,conflictTone(relation),3);
    if (!count.empty())
        label(context,x+pad,cursor+boxTextInset(),inner,count,palette::warning,Align::Right);
    cursor += header;
    for (auto const& note : notes) {
        paragraph(context,x+pad,cursor,inner,note,lines(note),palette::warning);
        cursor += lines(note) * lineHeight;
    }
    for (size_t i = 0; i < shown; ++i) {
        auto const& item = items[i];
        if (i == 0 || item.group != items[i-1].group) {
            fill(context,x+pad,cursor+1,inner,1,palette::white,.1f);
            label(context,x+pad,cursor+3,inner,item.group,palette::dim);
            paragraph(context,x+pad,cursor+3+lineHeight,inner,item.groupNote,lines(item.groupNote),palette::faint);
            cursor += titleHeight + lines(item.groupNote) * lineHeight;
        }
        float used = keycaps(context,x+pad,cursor+1,inner*.45f,item.caps,item.tone);
        float const nameX = x + pad + used + 5, room = inner - used - 5;
        label(context,nameX,cursor+1+boxTextInset(),room,item.name);
        if (float const nameW = textWidth(context, item.name) + 6; nameW < room)
            label(context,nameX+nameW,cursor+1+boxTextInset(),room-nameW,item.where,palette::faint);
        cursor += itemHeight;
    }
    if (shown < items.size())
        label(context,x+pad,cursor+1,inner,translated("tip.more", std::to_string(items.size() - shown)),palette::faint);
    return true;
}
// The full version line and shared reasons for unavailable capabilities.
void drawVersionTip(MinecraftUIRenderContext& context, SettingsTable const& t, SettingsTable::Hit const& hover) {
    if (hover.zone != Zone::Version) return;
    constexpr float pad = 4, lineHeight = 12;
    auto line = runningVersionLine();
    auto hint = translated("version.copyHint");
    std::string note = capabilitySummary();
    float width = std::min(t.width - 2*SettingsTable::pad, std::max(textWidth(context, line), textWidth(context, hint)) + 2*pad);
    if (!note.empty()) width = std::min(t.width - 2*SettingsTable::pad, std::max(width, 220.f));
    size_t noteLines = note.empty() ? 0 : paragraphLines(context, width - 2*pad, note, 4);
    float height = (2 + noteLines)*lineHeight + 2*pad;
    float x = std::min(t.versionX, t.left + t.width - SettingsTable::pad - width), y = t.top + SettingsTable::headerHeight + 1;
    drawTipBox(context,x,y,width,height);
    label(context,x+pad,y+pad,width-2*pad,std::move(line));
    if (noteLines) paragraph(context,x+pad,y+pad+lineHeight,width-2*pad,note,noteLines,palette::warning);
    label(context,x+pad,y+pad+(1 + noteLines)*lineHeight,width-2*pad,std::move(hint),palette::faint);
    context.flushText(0, std::nullopt);
}
// A fixed key cut short in its cell shows whole under it on hover (L-372), like a bound key's.
// Returns the row it is drawn for, or -1.
int drawFixedTip(MinecraftUIRenderContext& context, IClientInstance& current, SettingsTable const& t, SettingsTable::Hit const& hover) {
    if (hover.zone != Zone::Row || hover.column != Column::Key || !valid(hover.index)) return -1;
    if (hover.index < t.first || hover.index >= t.first + t.visible) return -1;
    auto const& entry = rows[hover.index];
    input::FixedPress const* press = entry.kind == RowKind::Fixed ? &input::fixedPresses[static_cast<size_t>(entry.press)]
        : entry.kind == RowKind::Option && !(hotkeysView()) ? fixedPressOf(entry.option->id) : nullptr;
    if (!press) return -1;
    auto keys = fixedKeys(current, *press);
    // The bindings that take this press where it works (L-412): the cell keeps its look, the tip lists them,
    // those that take it whole first, then lone clicks, where both happen.
    auto const published = Runtime::instance().snapshot();
    auto const& bindings = published->bindings;
    auto takers = input::fixedOverlaps(static_cast<size_t>(press - input::fixedPresses.data()), bindings, currentGameKeys());
    std::stable_partition(takers.begin(), takers.end(), [](auto const& e) { return !e.both; });
    if (takers.empty() && keycapsWidth(context, keys) <= t.keyWidth) return -1;
    constexpr float pad = 4, lineHeight = 12, titleHeight = 13, itemHeight = 14;
    float width = std::min(t.width - 2*SettingsTable::pad, std::max(takers.empty() ? 0.0f : 240.0f, keycapsWidth(context, keys) + 2*pad));
    float inner = width - 2*pad;
    auto noteOf = [](input::Overlap const& e) { return translated(e.both ? "tip.fixedBothNote" : "tip.takenByNote"); };
    auto lines = [&](std::string const& text) { return static_cast<float>(paragraphLines(context, inner, text, 4)); };
    float capsHeight = keycapsWrapHeight(context, inner, keys, 3);
    float rowTop = t.rowY(hover.index), rowBottom = rowTop + SettingsTable::rowHeight;
    float const below = t.top + t.height - 2 - (rowBottom + 1), above = rowTop - 1 - t.top;
    // Takers that fit the room on the roomier side; the rest are counted on a last line (as drawConflictTip).
    float height = capsHeight + 2*pad + (takers.empty() ? 0 : 4);
    size_t shown = 0;
    for (float const budget = std::max(below, above); shown < takers.size(); ++shown) {
        bool const group = shown == 0 || takers[shown].both != takers[shown-1].both;
        float const need = (group ? titleHeight + lines(noteOf(takers[shown])) * lineHeight : 0) + itemHeight;
        float const reserve = shown + 1 < takers.size() ? lineHeight : 0;
        if (shown > 0 && height + need + reserve > budget) break;
        height += need;
    }
    if (shown < takers.size()) height += lineHeight;
    bool under = height <= below || below >= above;
    float x = std::max(t.left + 2, t.keyX + t.keyWidth - width), y = under ? rowBottom + 1 : rowTop - 1 - height;
    drawTipBox(context,x,y,width,height,!takers.empty());
    float cursor = y + pad;
    keycapsWrap(context,x+pad,cursor,inner,keys,KeyTone::Fixed,3);
    if (takers.empty()) return hover.index;
    cursor += capsHeight + 4;
    for (size_t i = 0; i < shown; ++i) {
        auto const& taker = takers[i];
        if (i == 0 || taker.both != takers[i-1].both) {
            auto const note = noteOf(taker);
            fill(context,x+pad,cursor+1,inner,1,palette::white,.1f);
            label(context,x+pad,cursor+3,inner,translated("tip.takenBy"),palette::dim);
            paragraph(context,x+pad,cursor+3+lineHeight,inner,note,static_cast<size_t>(lines(note)),palette::faint);
            cursor += titleHeight + lines(note) * lineHeight;
        }
        float used = keycaps(context,x+pad,cursor+1,inner*.45f,chordKeys(current, input::effectiveChord(bindings, taker.target())),
            taker.both ? KeyTone::Outline : linkTone(taker.link));
        auto name = targetTitle(taker.target());
        float const nameX = x + pad + used + 5, room = inner - used - 5;
        label(context,nameX,cursor+1+boxTextInset(),room,name);
        if (float const nameW = textWidth(context, name) + 6; nameW < room)
            label(context,nameX+nameW,cursor+1+boxTextInset(),room-nameW,whereText(taker.where),palette::faint);
        cursor += itemHeight;
    }
    if (shown < takers.size())
        label(context,x+pad,cursor+1,inner,translated("tip.more", std::to_string(takers.size() - shown)),palette::faint);
    return hover.index;
}
// A stepper's or slider's value cut with "..." shows whole below it, like a key
// cell that clips its binding: on hover, or for the keyboard-selected row.
// `taken`: the row whose conflict tip is already in that place.
void drawValueTip(MinecraftUIRenderContext& context, SettingsTable const& t, SettingsTable::Hit const& hover, int taken) {
    if (editingNumber_) return;
    int row = -1;
    if (hover.zone == Zone::Row && valid(hover.index) && rows[hover.index].kind == RowKind::Option
        && (rows[hover.index].option->numeric ? hover.x >= t.sliderX() : t.stepperPart(hover.x) != 2)) row = hover.index;
    else if (keyboardTip && valid(selected)) row = selected;
    if (row == taken || row < t.first || row >= t.first + t.visible || rows[row].kind != RowKind::Option) return;
    auto const& option = *rows[row].option;
    auto value = option.read(Runtime::instance().preferences());
    if (std::holds_alternative<bool>(value)) return;
    float sx = t.stepperX(), sw = t.stepperWidth(), room = sw - 2*SettingsTable::arrowWidth - 2;
    if (option.numeric) { room = sw = sliderValueWidthOf(option); sx = t.sliderValueX(sw); }
    auto text = optionValueText(option, value);
    if (textWidth(context, text) <= room) return;
    constexpr float pad = 4, lineHeight = 12;
    float width = std::min(t.width - 2*SettingsTable::pad, textWidth(context, text) + 2*pad), height = lineHeight + 2*pad;
    float rowTop = t.rowY(row), rowBottom = rowTop + SettingsTable::rowHeight;
    bool under = rowBottom + 1 + height <= t.top + t.height - 2;
    float x = std::max(t.left + 2, sx + sw - width), y = under ? rowBottom + 1 : rowTop - 1 - height;
    drawTipBox(context,x,y,width,height);
    label(context,x+pad,y+pad,width-2*pad,std::move(text));
}
void copyVersion_() {
    if (copyText(runningVersionLine())) screen::setInfo(translated("version.copied"));
    else screen::setMessage(translated("version.copyFailed"));
}
void drawTableHeader(MinecraftUIRenderContext& context, SettingsTable const& t, SettingsTable::Hit const& hover) {
    // Header: title, search field (table views), Close.
    // The sidebar or tabs show where you are; the header names only Lamium (L-101).
    label(context,t.left+SettingsTable::pad,t.top+6,80,"Lamium");
    if (t.versionWidth > 0) {
        auto version = lamiumVersion();
        float versionWidth = textWidth(context, version);
        label(context,t.versionX,t.top+6,versionWidth+2,version,hover.zone == Zone::Version ? palette::dim : palette::faint);
        if (auto paused = pausedHeader(); !paused.empty())
            label(context,t.versionX+versionWidth,t.top+6,t.versionWidth-versionWidth+2,std::move(paused),palette::warning);
    }
    if (!tool_views::at(screen::currentNav()) && !row_pages::any()) {
    drawFieldBox(context,t.searchX,t.top+4,t.searchWidth,12,searchFocused_() || (findingKey && hotkeysView()));
    if (findingKey && hotkeysView())
        label(context,t.searchX+4,t.top+5+boxTextInset(),t.searchWidth-8,translated("captureBox"),palette::accent);
    else if (keyQuery && hotkeysView())
        label(context,t.searchX+4,t.top+5+boxTextInset(),t.searchWidth-8,translated("keyFind.query", keyQueryName) + (searchFocused_() ? "_" : ""));
    else if (query.value().empty() && !searchFocused_())
        label(context,t.searchX+4,t.top+5+boxTextInset(),t.searchWidth-8,translated("searchPlaceholder") + "  Ctrl+F",palette::faint);
    else if (searchFocused_()) drawEditField(context,t.searchX+4,t.top+4,12,t.searchWidth-8,query);
    else label(context,t.searchX+4,t.top+5+boxTextInset(),t.searchWidth-8,query.value());
    }
    bool closeHover = hover.zone == Zone::Close;
    drawButton(context,t.closeX,t.top+4,SettingsTable::closeWidth,12,
        translated(nav::headerButtonKey((row_pages::any() && !screen::directToolOpen()) || screen::viewFromEditor(), screen::viewFromMap())),
        closeHover);
    fill(context,t.left,t.top+SettingsTable::headerHeight-1,t.width,1,palette::white,.14f);
}
void drawTableSidebar(MinecraftUIRenderContext& context, SettingsTable const& t, SettingsTable::Hit const& hover) {
    // Categories in the sidebar.
    // A query searches every category, so the navigation shows "All" meanwhile.
    bool searching = query.value().find_first_not_of(' ') != std::string::npos;
    int activeNav = searching && !hotkeysView() ? 0 : screen::currentNav();
    fill(context,t.tableLeft-1,t.navTop,1,t.navBottom-t.navTop,palette::white,.14f);
    for (int i = 0; i < nav::count; ++i) {
        bool pinned = i >= nav::count - SettingsTable::pinnedItems;
        float y = pinned ? t.pinnedItemY(i - (nav::count - SettingsTable::pinnedItems)) : t.navItemY(i);
        float x = t.left + 1, w = SettingsTable::sidebarWidth - 2;
        bool active = i == activeNav, over = hover.zone == Zone::Nav && hover.index == i;
        if (i == nav::count - SettingsTable::pinnedItems) fill(context,x+6,y-4,w-12,1,palette::white,.14f);
        if (active) { fill(context,x,y,w,t.navStep,palette::accent,.16f); fill(context,x,y,2,t.navStep,palette::accent); }
        else if (over) fill(context,x,y,w,t.navStep,palette::white,.07f);
        bool unavailable = nav::needsWorld(i) && !(screen::client() && screen::client()->getLocalPlayer());
        // The categories show no count (L-392: an on/total count read as a riddle); a pinned screen its items.
        std::string count = unavailable ? std::string{}
            : i == nav::shapes ? std::to_string(overlay::shapes::list().size())
            : i == nav::waypoints ? std::to_string(map::waypoints::current().waypoints.size())
            : i == nav::schematics ? std::to_string(schematic::session::current().placements.size()) : std::string{};
        float countWidth = count.empty() ? 0 : textWidth(context, count) + 4;
        float ty = y + (t.navStep - 8) / 2;
        label(context,x+7,ty,w-12-countWidth,navLabel(i),unavailable ? palette::faint : active || over ? palette::text : palette::dim);
        if (!count.empty()) label(context,x+w-5-countWidth,ty,countWidth,count,palette::faint,Align::Right);
    }
}
void drawTableHeadings(MinecraftUIRenderContext& context, SettingsTable const& t, SettingsTable::Hit const& hover) {
    // Column headings.
    float theadY = t.theadTop + 2;
    if (hotkeysView()) {
        label(context,t.nameX,theadY,t.keyX-t.nameX-SettingsTable::gap,translated("column.action"),palette::faint);
    } else {
        label(context,t.nameX,theadY,t.stateX-t.nameX-SettingsTable::gap,translated("column.feature"),palette::faint);
        label(context,t.stateX-6,theadY,SettingsTable::stateWidth+12,translated("column.state"),palette::faint,Align::Center);
    }
    label(context,t.keyX,theadY,t.keyWidth,translated("column.key"),palette::faint);
    if (hotkeysView() && !capturing_ && t.keyFindShown())
        drawButton(context,t.keyFindX(),t.theadTop,SettingsTable::keyFindWidth,11,translated("keyFind.button"),
            t.keyFind(hover.x,hover.y),findingKey || keyQuery ? ButtonKind::Primary : ButtonKind::Plain);
    if (auto scope = capturing_ || findingKey ? ResetScope::None : resetScope(); scope != ResetScope::None) {
        bool keys = scope == ResetScope::Keys;
        drawDangerButton(context,t.headActionX(keys),t.theadTop,SettingsTable::headActionWidth,11,
            armedLabel(context,translated(keys ? "reset.keys" : scope == ResetScope::Section ? "reset.section" : "reset.all"),
                translated("confirm.reset"),resetArmed,SettingsTable::headActionWidth),
            t.headAction(hover.x,hover.y,keys),
            resetArmed);
    }
    fill(context,t.tableLeft,t.rowsTop-1,t.tableWidth,1,palette::white,.14f);
}
void drawTableRows(MinecraftUIRenderContext& context, IClientInstance& current, SettingsTable const& t, glm::vec2 pointer,
                   SettingsTable::Hit const& hover, Settings const& preferences) {
    // Rows.
    if (rows.empty())
        label(context,t.nameX,t.rowsTop+4,t.tableWidth-2*SettingsTable::pad,translated("noResultsFor",query.value()),palette::faint);
    for (int i = t.first; i < t.first + t.visible && valid(i); ++i) {
        float y = t.rowY(i), rowLeft = t.tableLeft + 1, rowWidth = t.rowWidth();
        auto const& entry = rows[i];
        float const childX = t.nameX + SettingsTable::childIndent * (entry.under ? 2 : 1);
        if (entry.kind == RowKind::Section) {
            label(context,t.nameX,y+4,t.tableWidth-2*SettingsTable::pad,translated(entry.group),palette::accent);
            fill(context,rowLeft,y+SettingsTable::rowHeight-1,rowWidth,1,palette::accent,.3f);
            continue;
        }
        if (i % 2) fill(context,rowLeft,y,rowWidth,SettingsTable::rowHeight,palette::white,.025f);
        if (entry.heading() && entry.expanded) fill(context,rowLeft,y,rowWidth,SettingsTable::rowHeight,palette::white,.05f);
        rowBackground(context,rowLeft,y,rowWidth,SettingsTable::rowHeight,selected == i,hover.zone == Zone::Row && hover.index == i);
        // The edited row's buttons take the place of its switch or stepper.
        bool editingRow = capturing_ && i == captureRow;
        // Dims everything the row draws after its background, text included (text is
        // drawn at the end, so a band laid over it would not cover it).
        bool const paused = entry.kind == RowKind::Fixed
            ? fixedOff(input::fixedPresses[static_cast<size_t>(entry.press)], preferences)
            : dimsWhenPaused(entry.kind) && entry.feature
                && rowDims(entry.feature->id,entry.option ? entry.option->id : std::string_view{},preferences);
        DrawOpacity dim{paused ? pausedRowOpacity : 1.f};
        auto buttons = captureButtons();
        float buttonsX = t.captureButtonX(0, static_cast<int>(buttons.size()));
        float nameRight = editingRow ? buttonsX - SettingsTable::gap : t.stateX - SettingsTable::gap;
        switch (entry.kind) {
        case RowKind::Feature: {
            auto primary = primaryAction(*entry.feature);
            if (hotkeysView()) {
                // Always open, no chevron; the toggle key on the feature's own row (L-372).
                float const place = placeX(t);
                drawName(context,t.nameX,y,editingRow ? std::min(nameRight, place - SettingsTable::gap) : place - SettingsTable::gap,
                    featureName(*entry.feature),palette::text,0,entry.feature->experimental,entry.feature->serverSide);
                if (primary) {
                    if (!editingRow || buttonsX > place + placeWidth)
                        label(context,place,y+3,placeWidth,placeNames(input::whereActs(*primary).layers, true),palette::dim);
                    drawKeyCell(context,current,y,*primary);
                }
                break;
            }
            bool open = primary && opensTool(*primary) && !editingRow;
            if (entry.children) chevron(context,t.nameX,y+5,entry.expanded);
            drawName(context,t.nameX+9,y,open ? nameRight - 14 : nameRight,featureName(*entry.feature)+pausedSuffix(entry.feature->id)+unusableSuffix(entry.feature->serverSide),palette::text,
                entry.children,entry.feature->experimental,entry.feature->serverSide);
            if (editingRow) {}
            else if (auto option = settings::find(entry.feature->toggle))
                toggleSwitch(context,t.stateX+(SettingsTable::stateWidth-switchWidth)/2,y+(SettingsTable::rowHeight-switchHeight)/2,
                    std::get<bool>(option->read(preferences)));
            else if (isSessionFeature(entry.feature->id))
                toggleSwitch(context,t.stateX+(SettingsTable::stateWidth-switchWidth)/2,y+(SettingsTable::rowHeight-switchHeight)/2,
                    sessionState(entry.feature->id));
            if (primary) drawKeyCell(context,current,y,*primary);
            if (entry.feature->id == "gameLanguage" && !editingRow) {
                // The current language faintly beside the Open button.
                float nameLeft = t.nameX + 9 + textWidth(context, featureName(*entry.feature)) + 2 * SettingsTable::gap;
                float openX = openButtonX(t) - SettingsTable::gap;
                if (openX > nameLeft) label(context, nameLeft, y + 3, openX - nameLeft, game_language::currentName(), palette::faint, Align::Right);
            }
            if (open) drawOpenButton(context,t,y,openButtonHovered(t,hover,i));
            break;
        }
        case RowKind::Option: {
            drawGuide(context,y,entry);
            auto value = entry.option->read(preferences);
            auto name = splitLabel(translated(entry.option->label)).name;
            if (hotkeysView()) {
                float const place = placeX(t);
                auto const target = rowTarget(entry);
                drawName(context,childX,y,editingRow ? std::min(nameRight, place - SettingsTable::gap) : place - SettingsTable::gap,
                    std::move(name),palette::dim,0,false,optionServerSide(entry.option->id));
                if (target) {
                    if (!editingRow || buttonsX > place + placeWidth)
                        label(context,place,y+3,placeWidth,placeNames(input::whereActs(*target).layers, true),palette::dim);
                    drawKeyCell(context,current,y,*target);
                }
                break;
            }
            // Dimmed by `dim` above, the name as it is: the footer says why.
            if (editingRow) {
                label(context,childX,y+3,nameRight-childX,std::move(name),palette::dim);
            } else if (auto flag = std::get_if<bool>(&value)) {
                auto const side = optionServerSide(entry.option->id);
                drawName(context,childX,y,nameRight,name+unusableSuffix(side),palette::dim,0,false,side);
                toggleSwitch(context,t.stateX+(SettingsTable::stateWidth-switchWidth)/2,y+(SettingsTable::rowHeight-switchHeight)/2,*flag);
            } else {
                bool asSlider = entry.option->numeric && editingNumber_ != entry.option;
                float nameEnd = asSlider ? t.sliderX() : entry.option->numeric ? t.numberEditX() : t.stepperX();
                label(context,childX,y+3,nameEnd-SettingsTable::gap-childX,std::move(name),palette::dim);
                if (asSlider) {
                    auto const steps = entry.option->numeric->steps();
                    auto shown = optionValueText(*entry.option,value);
                    // As wide as the widest value of the row, so the track keeps its length while it is dragged.
                    float widest = textWidth(context, shown);
                    for (float each : settings::widestValues(*entry.option->numeric))
                        widest = std::max(widest, textWidth(context, optionValueText(*entry.option, settings::OptionValue{each})));
                    // Held while dragged, whatever the value's text: a track that moves under the pointer picks another value.
                    auto& valueWidth = sliderValueWidths[entry.option];
                    if (sliderDrag != entry.option || valueWidth <= 0) valueWidth = t.sliderValueFor(widest + 2);
                    slider(context,t.sliderX(),y+2,t.sliderWidth(valueWidth),
                        settings::stepFraction(steps,std::get<float>(value)),sliderDrag == entry.option);
                    label(context,t.sliderValueX(valueWidth),y+3,valueWidth,std::move(shown),palette::text,Align::Right);
                } else {
                    drawOptionStepper(context,y,*entry.option,optionValueText(*entry.option,value),editingNumber_ == entry.option,pointer,
                        optionWarning(entry.option->id,preferences).has_value());
                }
            }
            if (auto target = rowTarget(entry)) drawKeyCell(context,current,y,*target);
            else if (auto press = fixedPressOf(entry.option->id)) keycaps(context,t.keyX,y+2,t.keyWidth,fixedKeys(current, *press),KeyTone::Fixed);
            break;
        }
        case RowKind::Action: {
            bool open = !hotkeysView() && opensTool(*entry.action) && !editingRow;
            if (hotkeysView()) {
                // A child of its feature, named as on the settings screen; the place column (L-372) gives way to
                // the edited row's buttons.
                drawGuide(context,y,entry);
                float const place = placeX(t);
                label(context,childX,y+3,(editingRow ? std::min(nameRight, place - SettingsTable::gap) : place - SettingsTable::gap)-childX,
                    actionName(translated(ui::actionRowNameKey(rows, static_cast<size_t>(i)))),palette::dim);
                if (!editingRow || buttonsX > place + placeWidth)
                    label(context,place,y+3,placeWidth,placeNames(input::whereActs(*entry.action).layers, true),palette::dim);
            } else {
                drawGuide(context,y,entry);
                label(context,childX,y+3,(open ? nameRight - 14 : nameRight)-childX,actionName(translated(ui::actionRowNameKey(rows, static_cast<size_t>(i)))),palette::dim);
            }
            drawKeyCell(context,current,y,*entry.action);
            if (open) drawOpenButton(context,t,y,openButtonHovered(t,hover,i));
            break;
        }
        case RowKind::Fixed: {
            auto const& press = input::fixedPresses[static_cast<size_t>(entry.press)];
            drawGuide(context,y,entry);
            float const nameEnd = hotkeysView() ? placeX(t) - SettingsTable::gap : t.keyX - SettingsTable::gap;
            label(context,childX,y+3,nameEnd-childX,fixedName(press),palette::dim);
            if (hotkeysView()) label(context,placeX(t),y+3,placeWidth,placeNames(press.where, true),palette::dim);
            keycaps(context,t.keyX,y+2,t.keyWidth,fixedKeys(current, press),KeyTone::Fixed);
            break;
        }
        case RowKind::Layout: {
            drawGuide(context,y,entry);
            label(context,childX,y+3,nameRight-childX,translated(layoutLinkLabel(*entry.layout)),palette::dim);
            auto link = translated("layoutLinkValue");
            float const x = linkX(context, t, link);
            label(context,x,y+3,t.stateX + t.controlWidth() - x,std::move(link),palette::accent);
            break;
        }
        case RowKind::BandLayout: {
            // Like the HUD's link; outside a world there is no inventory to edit over.
            bool const can = game_language::inWorld();
            drawGuide(context,y,entry);
            label(context,childX,y+3,nameRight-childX,translated("band.layoutLink"),can ? palette::dim : palette::faint);
            auto link = translated("band.layoutLinkValue");
            float const x = linkX(context, t, link);
            label(context,x,y+3,t.stateX + t.controlWidth() - x,std::move(link),can ? palette::accent : palette::faint);
            break;
        }
        case RowKind::SavedData: {
            // Like the layout link: what is in use, and the way to the page that chooses it.
            drawGuide(context,y,entry);
            auto name = saved_data_view::currentName();
            auto link = translated(name.empty() ? "savedData.rowOpen" : "savedData.rowChoose");
            float const linkLeft = linkX(context, t, link);
            auto title = translated(entry.feature->id == "savedData" ? "savedData.rowServer" : "savedData.row");
            // The name takes the row's free width, not only the value column: an address is long.
            float nameLeft = childX + textWidth(context,title) + 2 * SettingsTable::gap;
            float nameEnd = linkLeft - SettingsTable::gap;
            label(context,childX,y+3,nameRight-childX,std::move(title),palette::dim);
            if (nameEnd > nameLeft) label(context,nameLeft,y+3,nameEnd-nameLeft,std::move(name),palette::text,Align::Right);
            label(context,linkLeft,y+3,t.stateX + t.controlWidth() - linkLeft,std::move(link),palette::accent);
            break;
        }
        case RowKind::MapCache: {
            drawGuide(context,y,entry);
            auto bytes = map::store::usage();
            mapCacheButtonWidth = 0;
            auto name = translated("mapCache") + "  " + (bytes ? std::format("{:.1f} MB", *bytes / 1048576.0) : translated("mapCacheNone"));
            label(context,childX,y+3,nameRight-childX,std::move(name),palette::dim);
            if (bytes) {
                // Delete holds both its labels, so arming moves nothing.
                float w = armedWidth(context,translated("mapCacheClear"),confirmDelete(),8), bx = t.stateX + t.controlWidth() - w;
                auto text = armedLabel(context,translated("mapCacheClear"),confirmDelete(),mapCacheArmed,w);
                mapCacheButtonX = bx;
                mapCacheButtonWidth = w;
                bool over = pointer.x >= bx && pointer.x < bx + w && pointer.y >= y + 2 && pointer.y < y + 2 + capHeight;
                drawDangerButton(context,bx,y+2,w,capHeight,std::move(text),over,mapCacheArmed);
            }
            break;
        }
        default: break;
        }
        if (editingRow)
            for (size_t b = 0; b < buttons.size(); ++b) {
                float bx = t.captureButtonX(static_cast<int>(b), static_cast<int>(buttons.size())), by = y + 1.5f;
                bool over = t.captureButton(hover.x, hover.y, y, static_cast<int>(buttons.size())) == static_cast<int>(b);
                drawButton(context,bx,by,SettingsTable::captureButtonWidth,SettingsTable::footerButtonHeight,translated(buttons[b]),over);
            }
    }
    if (static_cast<int>(rows.size()) > t.visible) {
        auto bar = listBar(t);
        drawScrollbar(context,bar.x,bar.top,bar.track,bar.thumbTop(),bar.thumb,
            screen::scrollHeld(&first) || t.onListScrollbar(pointer.x,pointer.y));
    }
}
void drawTableFooter(MinecraftUIRenderContext& context, SettingsTable const& t, glm::vec2 pointer, SettingsTable::Hit const& hover,
                     Settings const& preferences, std::string const& fullDescription, float descriptionWidth) {
    // Footer: description and hints, or the binding editor's buttons.
    if (footerNote && (footerNote->nav != screen::currentNav() || footerNote->row != selected)) {
        if (screen::message() == footerNote->text) screen::clearMessage();
        footerNote.reset();
    }
    fill(context,t.left,t.footerTop,t.width,1,palette::white,.14f);
    float textLeft = t.left + SettingsTable::pad, textWidthAvailable = t.width - 2*SettingsTable::pad;
    bool warns = valid(selected) && rows[selected].option
        && optionWarning(rows[selected].option->id,preferences).has_value();
    std::string hint = !screen::message().empty() ? screen::message()
        : translated(keyQuery && hotkeysView() ? "keyFind.hint" : searchFocused_() ? "searchHint" : editingNumber_ ? "numberHint"
            : valid(selected) && rows[selected].option && rows[selected].option->numeric ? (typesNumber(*rows[selected].option) ? "numberControl" : "namedSliderControl") : hotkeysView() ? "hotkeysHint" : "tableHint");
    if (findingKey) {
        float x = t.footerButtonX(0), y = t.footerButtonY();
        bool over = hover.zone == Zone::Footer && t.footerButton(hover.x, hover.y) == 0;
        drawButton(context,x,y,SettingsTable::footerButtonWidth,SettingsTable::footerButtonHeight,translated("cancelShort"),over);
        float after = t.footerButtonX(1);
        label(context,after,t.footerButtonY()+1,t.left+t.width-SettingsTable::pad-after,
            screen::message().empty() ? fullDescription : screen::message(),screen::message().empty() ? palette::dim : screen::messageColor());
    } else if (capturing_) {
        label(context,textLeft,t.footerTop+3,textWidthAvailable,
            screen::message().empty() ? fullDescription : screen::message(),screen::message().empty() ? palette::dim : screen::messageColor());
        if (auto note = overlapSummary(overlapsOf(*capturing_, capture.value())); !note.empty())
            label(context,textLeft,t.footerTop+16,textWidthAvailable,note,palette::warning);
        label(context,textLeft,t.footerTop+30,textWidthAvailable,captureText(*capturing_),palette::faint);
    } else {
        for (int i = 0; i < SettingsTable::descriptionLines && helpFirst + i < helpLineCount; ++i)
            label(context,textLeft,t.footerTop+3+i*SettingsTable::descriptionLineHeight,
                descriptionWidth,wrapped.lines[helpFirst+i],warns ? palette::warning : palette::text);
        bool overflow = helpLineCount > SettingsTable::descriptionLines;
        if (overflow) {
            auto bar = descriptionBar(t, helpLineCount, helpFirst);
            drawScrollbar(context,bar.x,bar.top,bar.track,bar.thumbTop(),bar.thumb,
                screen::scrollHeld(&helpFirst) || t.onDescriptionScrollbar(pointer.x,pointer.y,helpLineCount));
            if (screen::message().empty()) hint = translated("description.hint") + " | " + hint;
        }
        label(context,textLeft,t.descriptionHintY(),textWidthAvailable,std::move(hint),screen::message().empty() ? palette::faint : screen::messageColor());
    }
}
void renderTable(MinecraftUIRenderContext& context, IClientInstance& current, glm::vec2 size, glm::vec2 pointer) {
    auto t = SettingsTable::fit(size.x, size.y, static_cast<int>(rows.size()), first, nav::count);
    if (std::exchange(revealPending, false) && valid(selected) && t.visible > 0) {
        first = SettingsTable::revealPair(t.first, selected, valid(revealAlso) ? revealAlso : -1, t.visible);
        t = SettingsTable::fit(size.x, size.y, static_cast<int>(rows.size()), first, nav::count);
    }
    placeWidth = hotkeysView() ? placeColumnWidth(context, t) : 0;
    auto row = valid(selected) ? std::optional{rows[selected]} : std::nullopt;
    if (row != descriptionRow) {
        descriptionRow = row;
        helpFirst = 0;
    }
    // The same row's text can change (editing swaps its range line); keep
    // the reader's place, clamped once the new text is wrapped.
    auto fullDescription = description();
    if (fullDescription != helpText) {
        helpText = fullDescription;
        wrapped.width = -1;
    }
    float descriptionWidth = t.width - 2 * SettingsTable::pad - SettingsTable::gap;
    if (wrapped.width != descriptionWidth)
        wrapped = {descriptionWidth, wrapFullText(helpText,descriptionWidth,[&](std::string_view text) { return textWidth(context,text); })};
    helpLineCount = static_cast<int>(wrapped.lines.size());
    helpFirst = SettingsTable::clampFirst(helpFirst,helpLineCount,SettingsTable::descriptionLines);
    t.placeVersion(textWidth(context, "Lamium"), textWidth(context, lamiumVersion() + pausedHeader()));
    displayed = t;
    if (sliderDrag && sliderDrag->numeric) {
        float const valueWidth = sliderValueWidthOf(*sliderDrag);
        setSlider(*sliderDrag, std::max(0.f, t.sliderFraction(std::min(pointer.x, t.sliderValueX(valueWidth) - 1), valueWidth)));
    }
    first = t.first;
    fill(context,0,0,size.x,size.y,palette::shade,.2f);
    if (!t.usable()) {
        label(context, 4, 4, std::max(1.0f, size.x - 8), translated("smallWindow"));
        context.flushText(0, std::nullopt);
        return;
    }
    auto const preferences = Runtime::instance().preferences();
    keyQueryName = keyQuery ? bindingChordName(current, *keyQuery) : std::string{};
    auto hover = t.hit(pointer.x, pointer.y, nav::count);
    if (pointer != tipPointer) { keyboardTip = false; tipPointer = pointer; }
    panel(context,t.left,t.top,t.width,t.height,opacity::screen);
    frame(context,t.left,t.top,t.width,t.height,palette::white,.14f);
    drawTableHeader(context, t, hover);
    drawTableSidebar(context, t, hover);

    if (auto const* page = row_pages::open()) {
        page->render(context, t, pointer);
        drawVersionTip(context, t, hover);
        return;
    }
    if (auto const* view = tool_views::at(screen::currentNav())) {
        view->renderContent(context, size, pointer, t);
        drawVersionTip(context, t, hover);
        return;
    }

    drawTableHeadings(context, t, hover);
    drawTableRows(context, current, t, pointer, hover, preferences);
    drawTableFooter(context, t, pointer, hover, preferences, fullDescription, descriptionWidth);
    int conflictRow = -1;
    if (!capturing_ && !findingKey)
        if (auto target = tipTarget(t, hover))
            if (drawConflictTip(context,current,t,target->first,target->second,
                    hover.zone == Zone::Row && hover.column == Column::Key))
                conflictRow = target->first;
    if (!capturing_ && !findingKey && conflictRow < 0) conflictRow = drawFixedTip(context, current, t, hover);
    if (!capturing_ && !findingKey) drawValueTip(context, t, hover, conflictRow);
    drawVersionTip(context, t, hover);
    context.flushText(0,std::nullopt);
}

}

void open() {
    descriptionRow.reset();
    endEditing();
    query.clear(); searchCollapsed.clear(); searchFocused_() = false; capturing_.reset(); bindingEdit.reset();
    findingKey = false; foundKey.reset(); keyQuery.reset();
    resetArmed = false; // armed before the screen closed: one press must not reset after reopening
}
void reset() {
    helpText.clear(); wrapped = {};
    descriptionRow.reset();
    sliderDrag = nullptr;
    endEditing();
    capturing_.reset(); bindingEdit.reset(); capture.clear();
    findingKey = false; foundKey.reset(); keyQuery.reset();
    mapCacheArmed = false;
}
void endSearch() {
    query.clear();
    keyQuery.reset();
    searchCollapsed.clear();
    resetArmed = false;
}
void enterCategory() {
    first = 0;
    rebuild(false);
}
void rebuild(bool keepSelection) { rebuild_(keepSelection); }
bool searchFocused() { return searchFocused_(); }
void focusSearch() { searchFocused_() = true; query.selectAll(); }
void findByKey() {
    if (capturing_ || findingKey || !hotkeysView()) return;
    resetArmed = false; screen::finishEditing(); startKeyFind();
}
void unfocusSearch() { searchFocused_() = false; }
void typeSearch(std::string const& text) {
    if (!capturing_ && searchFocused_() && query.type(text)) { keyQuery.reset(); queryChanged(); }
}
TextEdit* searchField() { return !capturing_ && searchFocused_() && !keyQuery ? &query : nullptr; }
void searchEdited() { queryChanged(); }
bool editingNumber() { return editingNumber_ != nullptr; }
void applyNumber() {
    if (!editingNumber_) return;
    auto const& range = *editingNumber_->numeric;
    auto parsed = screen::number().parsed(range.minimum, range.maximum);
    if (!parsed) { screen::warnRange(translated("numberRange", range.minimum, range.maximum)); return; }
    auto value = Runtime::instance().preferences();
    if (std::get<float>(editingNumber_->read(value)) == *parsed) { screen::clearMessage(); return; }
    range.write(value, *parsed);
    screen::setMessage(Runtime::instance().save(value) ? std::string{} : translated("saveError"));
}
void endEditing() { editingNumber_ = nullptr; }
void adjustOption(std::string_view id, int direction) {
    if (auto option = settings::find(id)) adjustOption_(*option, direction);
}
bool capturing() { return capturing_.has_value() || findingKey; }
void captureInput(input::Token token, bool down) { captureInput_(token, down); }
void cancelCapture() { cancelCapture_(); }
void applyBinding() {
    if (foundKey) {
        keyQuery = std::move(foundKey);
        cancelCapture_();
        searchFocused_() = true;
        first = 0;
        rebuild_(false);
        return;
    }
    if (!bindingEdit) return;
    auto value = Runtime::instance().preferences();
    input::setBinding(value.bindings, bindingEdit->target, bindingEdit->binding);
    bool saved = Runtime::instance().save(value);
    // What the new binding meets keeps being said in the footer after the button is let go (L-412).
    auto note = saved ? overlapSummary(overlapsOf(bindingEdit->target)) : std::string{};
    cancelCapture_();
    screen::setMessage(saved ? note : translated("saveError"));
    if (saved && !note.empty()) footerNote = FooterNote{screen::currentNav(), selected, std::move(note)};
}
bool onCaptureButton(float x, float y) {
    if (findingKey) {
        auto hit = displayed.hit(x, y, nav::count);
        return hit.zone == Zone::Footer && displayed.footerButton(hit.x, hit.y) == 0;
    }
    return captureButtonAt(x, y) >= 0;
}
void click(float x, float y, bool right) { handleClick(displayed.hit(x, y, nav::count), right); }
bool onHeaderButton(float x, float y) { return displayed.hit(x, y, nav::count).zone == Zone::Close; }
void key(int key) { handleKey(key); }
void wheel(int step, float x, float y) {
    if (helpLineCount > SettingsTable::descriptionLines && displayed.hit(x,y,nav::count).zone == Zone::Footer)
        helpFirst = SettingsTable::clampFirst(helpFirst + step,helpLineCount,SettingsTable::descriptionLines);
    else first = SettingsTable::clampFirst(first + step, static_cast<int>(rows.size()), displayed.visible);
}
void release() { sliderDrag = nullptr; }
void disarm() { resetArmed = false; }
glm::vec2 caret() {
    float caretY = editingNumber_ && valid(selected) ? displayed.rowY(selected) : displayed.top + 4;
    return {editingNumber_ ? displayed.numberEditX() : displayed.searchX, caretY};
}
void render(MinecraftUIRenderContext& context, IClientInstance& client, glm::vec2 size, glm::vec2 pointer) {
    renderTable(context, client, size, pointer);
}
SettingsTable const& layout() { return displayed; }
void copyVersion() { copyVersion_(); }
int selectedRow() { return selected; }
void expand(std::string_view featureId) {
    for (auto const& feature : features) if (feature.id == featureId) expanded.insert(feature.id);
}
void selectFeature(std::string_view featureId) {
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].heading() && rows[i].feature->id == featureId) { selected = static_cast<int>(i); break; }
    first = SettingsTable::reveal(first, selected, displayed.visible);
}
void selectOption(std::string_view optionId) {
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].kind == RowKind::Option && rows[i].option && rows[i].option->id == optionId) { selected = static_cast<int>(i); break; }
    first = SettingsTable::reveal(first, selected, displayed.visible);
}
bool selectAction(input::Action action, bool capture, std::optional<input::Action> also) {
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rowAction(rows[i]) != action) continue;
        selected = static_cast<int>(i);
        revealPending = true;
        revealAlso = -1;
        if (also)
            for (size_t j = 0; j < rows.size(); ++j)
                if (rowAction(rows[j]) == *also) { revealAlso = static_cast<int>(j); break; }
        if (capture) startCapture(action);
        return true;
    }
    return false;
}
}
