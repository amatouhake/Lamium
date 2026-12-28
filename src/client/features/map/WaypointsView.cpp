#include "ui/DataNotice.h"
#include "features/map/WaypointsView.h"
#include "ui/PaneScroll.h"
#include "ui/ListViewWidgets.h"
#include "ui/Localization.h"
#include "ui/RowSelection.h"
#include "ui/ScreenParts.h"
#include "ui/SearchQuery.h"
#include "ui/ShapesLayout.h"
#include "features/map/WaypointSession.h"
#include "features/map/Waypoints.h"
#include "features/map/WaypointDiamondDraw.h"
#include "features/map/Teleport.h"
#include "features/camera/CameraSessions.h"
#include "app/Runtime.h"
#include "app/SessionIds.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <functional>
#include <vector>

namespace lamium::ui::waypoints_view {
namespace {
using ShapeZone = ShapesLayout::Zone;
// Waypoints view (L-60 step 5c): built like Shapes, from a copy of the
// current world's waypoints taken each frame.
bool waypointsDocked = false;
std::optional<map::MarkKey> waypointSelected; // the death point or a waypoint, by its session id
// What the list has selected (L-190); waypointSelected is the row the editor
// works on while it is alone, none while several show the selection pane.
RowSelection<map::MarkKey> waypointRows;
BulkArm waypointBulk;
bool severalSelected() { return waypointRows.several(); }
void syncSelected() { waypointSelected = waypointRows.single(); }
map::WaypointSet waypointSet;
std::vector<size_t> waypointList; // Display order, indices into the set.
// Where waypoints are shared (L-502): the lines with the two sides' headings
// and what was deleted lately; the folds are kept while the game runs.
std::vector<map::WaypointLine> waypointLines;
std::vector<map::waypoints::DeletedWaypoint> waypointsDeleted;
std::array<bool, 3> waypointFolds{false, false, true};
std::optional<std::uint64_t> deletedSelected; // shown in place of the editor; no row is selected then
map::waypoints::DeletedWaypoint const* selectedDeleted() {
    for (auto const& d : waypointsDeleted) if (deletedSelected == d.waypoint.id) return &d;
    return nullptr;
}
ShapesLayout waypointsDisplayed;
int waypointListFirst = 0, waypointFieldFirst = 0, waypointFieldSelected = -1;
bool waypointDeleteArmed = false;
bool waypointMoveArmed = false;
int editingWaypointField = -1;
bool editingWaypointName = false, waypointNameDirty = false;
std::string waypointNameOrigin; // the name when editing began, for Esc (L-418)
SearchQuery waypointNameInput;
void applyWaypointName();
map::Waypoint const* selectedWaypoint();
void changeSelected(std::function<void(map::Waypoint&)> const& apply);
// ---- Waypoints view ----
void refreshWaypoints() {
    waypointSet = map::waypoints::current();
    double x = 0, y = 0, z = 0;
    if (auto* player = screen::client() ? screen::client()->getLocalPlayer() : nullptr) {
        auto feet = player->getFeetPos();
        x = feet.x;
        y = feet.y;
        z = feet.z;
    }
    waypointList = map::waypointOrder(waypointSet.waypoints, screen::playerDimension(), x, y, z, screen::waypointsHorizontal());
    // The shared ones first, as they are listed; each side stays nearest first.
    std::stable_partition(waypointList.begin(), waypointList.end(), [](size_t i) { return isShared(waypointSet.waypoints[i]); });
    waypointsDeleted = map::waypoints::recentlyDeleted();
    // One that moved to the server is followed there.
    if (auto const alone = waypointRows.single(); alone && indexOfId(waypointSet.waypoints, alone->id) < 0)
        if (auto const moved = map::waypoints::movedTo(alone->id); moved && indexOfId(waypointSet.waypoints, *moved) >= 0) {
            waypointRows.only(map::waypointKey(*moved));
            waypointFolds[static_cast<size_t>(map::WaypointSide::Shared)] = false;
            waypointFieldSelected = -1;
            waypointDeleteArmed = waypointMoveArmed = false;
        }
    waypointRows.retain([](map::MarkKey const& key) { return indexOfId(waypointSet.waypoints, key.id) >= 0; });
    syncSelected();
    if (deletedSelected && !selectedDeleted()) { deletedSelected.reset(); waypointDeleteArmed = false; }
    waypointLines = map::waypointLines(waypointSet, waypointList, waypointsDeleted.size(), waypointFolds);
}
int waypointRowCount() { return static_cast<int>(waypointLines.size()); }
map::WaypointLine const* lineAt(int row) {
    return row < 0 || row >= waypointRowCount() ? nullptr : &waypointLines[static_cast<size_t>(row)];
}
// The selection a list row stands for.
std::optional<map::MarkKey> waypointAtRow(int row) {
    auto const* line = lineAt(row);
    if (!line || line->kind != map::WaypointLine::Kind::Waypoint) return std::nullopt;
    return map::waypointKey(waypointSet.waypoints[line->index].id);
}
map::Waypoint const* selectedWaypoint() {
    if (!waypointSelected || waypointSelected->layer != map::MarkLayer::Waypoint) return nullptr;
    int index = indexOfId(waypointSet.waypoints, waypointSelected->id);
    return index < 0 ? nullptr : &waypointSet.waypoints[static_cast<size_t>(index)];
}
bool teleportShown(map::Waypoint const* w) {
    return w && screen::client() && map::canTeleportTo(*screen::client(), w->dimension);
}
int fieldCountOf(map::Waypoint const* w) { return w ? static_cast<int>(map::waypointFieldCount(teleportShown(w))) : 0; }
map::WaypointField fieldAt(int row, map::Waypoint const& w) {
    return map::waypointFieldAt(static_cast<size_t>(row), teleportShown(&w));
}
// A change to one waypoint, found by its id when the change runs.
bool changeWaypoint(std::optional<map::MarkKey> mark, std::function<void(map::Waypoint&)> const& apply) {
    return mark && mark->layer == map::MarkLayer::Waypoint && map::waypoints::change([&](map::WaypointSet& set) {
        int index = indexOfId(set.waypoints, mark->id);
        if (index < 0) return false;
        apply(set.waypoints[static_cast<size_t>(index)]);
        return true;
    });
}
void selectWaypoint(std::optional<map::MarkKey> value) {
    screen::finishEditing();
    deletedSelected.reset();
    if (value) waypointRows.only(*value);
    else waypointRows.clear();
    syncSelected();
    waypointFieldFirst = 0;
    waypointFieldSelected = -1;
    waypointDeleteArmed = false;
    waypointMoveArmed = false;
    waypointBulk.disarm();
}
void selectDeleted(std::uint64_t id) {
    selectWaypoint(std::nullopt);
    deletedSelected = id;
}
// Opens the side a waypoint is listed under and selects it.
void showWaypoint(std::uint64_t id) {
    waypointFolds[static_cast<size_t>(common::isSharedId(id) ? map::WaypointSide::Shared : map::WaypointSide::Mine)] = false;
    refreshWaypoints();
    selectWaypoint(map::waypointKey(id));
}
int selectedLine() {
    for (int i = 0; i < waypointRowCount(); ++i) {
        auto const& line = waypointLines[static_cast<size_t>(i)];
        if (line.kind == map::WaypointLine::Kind::Deleted ? deletedSelected == waypointsDeleted[line.index].waypoint.id
                                                          : waypointSelected && waypointAtRow(i) == waypointSelected) return i;
    }
    return -1;
}
void selectLine(int row) {
    auto const* line = lineAt(row);
    if (line && line->kind == map::WaypointLine::Kind::Deleted) selectDeleted(waypointsDeleted[line->index].waypoint.id);
    else selectWaypoint(waypointAtRow(row));
}
// The next line in a direction that is not a heading, or -1.
int lineBeside(int row, int step) {
    do row += step;
    while (lineAt(row) && lineAt(row)->kind == map::WaypointLine::Kind::Heading);
    return lineAt(row) ? row : -1;
}
void applyWaypointName() {
    if (!editingWaypointName || !std::exchange(waypointNameDirty, false)) return;
    auto name = waypointNameInput.value();
    if (name.find_first_not_of(' ') == std::string::npos) return; // An empty name keeps the old one.
    if (!changeWaypoint(waypointSelected, [&](map::Waypoint& w) { w.name = name; })) screen::setMessage(translated("waypoint.saveError"));
    refreshWaypoints();
}
// Waypoints placed or moved "here" follow FreeCamera's position.
std::optional<screen::Place> waypointPlace() {
    auto place = screen::standingPlace();
    if (!place || !screen::client()) return place;
    if (auto feet = CameraSessions::instance().freeCameraPose(*screen::client());
        feet && std::isfinite(feet->x) && std::isfinite(feet->y) && std::isfinite(feet->z))
        return screen::Place{static_cast<int>(std::floor(feet->x)), static_cast<int>(std::floor(feet->y)),
                     static_cast<int>(std::floor(feet->z)), place->dimension};
    return place;
}
void addWaypointHere() {
    auto place = waypointPlace();
    if (!place) return;
    map::Waypoint w;
    w.x = place->x; w.y = place->y; w.z = place->z; w.dimension = place->dimension;
    w.color = map::nextColor(waypointSet.lastColor);
    w.temporary = waypointSet.lastTemporary; // as the key and map prompts start
    w.name = map::defaultWaypointName(waypointSet.waypoints, [](int n) { return translated("waypoint.defaultName", n); });
    if (auto id = map::waypoints::add(w)) {
        showWaypoint(id);
        screen::clearMessage();
    } else screen::setMessage(translated("waypoint.saveError"));
}
// A change to the selected waypoint; reports only a failed save.
void changeSelected(std::function<void(map::Waypoint&)> const& apply) {
    if (!changeWaypoint(waypointSelected, apply)) screen::setMessage(translated("waypoint.saveError"));
    else screen::clearMessage();
    refreshWaypoints();
}
// Click or key activation of an editor row. part: -1/1 step, 0 value, 2 label.
void activateWaypointField(int index, int part) {
    auto const* w = selectedWaypoint();
    if (!w || index < 0 || index >= fieldCountOf(w)) return;
    waypointFieldSelected = index;
    if (part == 2) return;
    int direction = part == -1 ? -1 : 1;
    auto field = fieldAt(index, *w);
    if (field != map::WaypointField::MoveHere) waypointMoveArmed = false;
    switch (field) {
    case map::WaypointField::X: case map::WaypointField::Y: case map::WaypointField::Z: {
        int value = index == 0 ? w->x : index == 1 ? w->y : w->z;
        if (part == 0) {
            editingWaypointField = index;
            screen::number().beginPrecise(value);
            screen::clearMessage();
            return;
        }
        changeSelected([&](map::Waypoint& t) {
            int& c = index == 0 ? t.x : index == 1 ? t.y : t.z;
            c = std::clamp(c + direction * (screen::heldShift() ? 10 : 1), -map::coordinateLimit, map::coordinateLimit);
        });
        return;
    }
    case map::WaypointField::MoveHere:
        if (!waypointMoveArmed) { waypointMoveArmed = true; return; }
        waypointMoveArmed = false;
        if (auto place = waypointPlace())
            changeSelected([&](map::Waypoint& t) { t.x = place->x; t.y = place->y; t.z = place->z; t.dimension = place->dimension; });
        return;
    case map::WaypointField::Teleport:
        // The screen stays open: it is translucent and the distances update (L-484).
        if (screen::client())
            if (auto target = map::teleportTarget(*screen::client(), w->x, w->y, w->z, w->dimension);
                target && map::sendTeleport(*screen::client(), *target))
                screen::setMessage(translated("worldMap.teleported", target->x, target->y, target->z));
        return;
    case map::WaypointField::Visible: changeSelected([](map::Waypoint& t) { t.visible = !t.visible; }); return;
    case map::WaypointField::Temporary: changeSelected([](map::Waypoint& t) { t.temporary = !t.temporary; }); return;
    case map::WaypointField::Color: {
        int count = static_cast<int>(map::waypointColors.size());
        changeSelected([&](map::Waypoint& t) { t.color = (map::clampColor(t.color) + direction + count) % count; });
        return;
    }
    }
}
void moveWaypointField(int step) {
    auto const* w = selectedWaypoint();
    if (!w) return;
    int count = fieldCountOf(w);
    waypointFieldSelected = std::clamp(waypointFieldSelected + step, 0, count - 1);
    waypointFieldFirst = firstShowing(waypointFieldSelected, waypointFieldFirst, waypointsDisplayed.fieldVisible);
    waypointMoveArmed = false;
}
void openWaypointKeySettings() { screen::showFeatureKeys("waypoints"); }
void deleteSelectedWaypoint() {
    auto selection = waypointSelected;
    if (!selection) return;
    int const row = std::max(0, selectedLine());
    bool saved = map::waypoints::change([&](map::WaypointSet& set) {
        int index = indexOfId(set.waypoints, selection->id);
        if (index < 0) return false;
        set.waypoints.erase(set.waypoints.begin() + index);
        return true;
    });
    if (!saved) { screen::setMessage(translated("waypoint.saveError")); return; }
    screen::clearMessage();
    refreshWaypoints();
    // The row that took its place, or the one before it.
    int const next = lineBeside(row - 1, 1);
    int const beside = next >= 0 && waypointAtRow(next) ? next : lineBeside(row, -1);
    selectWaypoint(waypointAtRow(beside));
}
// Left of Delete: moves one's own to the server, or copies a shared one.
void shareOrCopy() {
    auto const* w = selectedWaypoint();
    if (!w) return;
    if (isShared(*w)) {
        if (auto const id = map::waypoints::copyToMine(w->id)) { showWaypoint(id); screen::clearMessage(); }
        else screen::setMessage(translated("waypoint.saveError"));
        return;
    }
    if (map::waypoints::canShare()) map::waypoints::share(w->id);
}
// What a deleted one offers: 0 puts it back, 1 deletes it for good.
void deletedAction(int index) {
    if (!selectedDeleted()) return;
    auto const id = *deletedSelected;
    if (index == 0) {
        if (!map::waypoints::canShare()) return;
        map::waypoints::restore(id);
        showWaypoint(id);
        return;
    }
    if (!map::waypoints::canDeleteForGood()) return;
    if (!waypointDeleteArmed) { waypointDeleteArmed = true; return; }
    map::waypoints::deleteForGood(id);
    selectWaypoint(std::nullopt);
    refreshWaypoints();
}
std::vector<map::MarkKey> waypointOrder() {
    std::vector<map::MarkKey> order;
    order.reserve(waypointList.size());
    for (size_t index : waypointList) order.push_back(map::waypointKey(waypointSet.waypoints[index].id));
    return order;
}
// Ctrl + click toggles a row, Shift + click takes a range, Ctrl + A takes all.
void pickRows(map::MarkKey const& value) {
    screen::finishEditing();
    deletedSelected.reset();
    auto before = waypointSelected;
    std::vector<map::MarkKey> drawn; // A range takes no row under a folded heading.
    for (int i = 0; i < waypointRowCount(); ++i) if (auto key = waypointAtRow(i)) drawn.push_back(*key);
    waypointRows.click(value, screen::heldCtrl(), screen::heldShift(), drawn);
    syncSelected();
    if (waypointSelected != before) { waypointFieldFirst = 0; waypointFieldSelected = -1; }
    waypointDeleteArmed = false;
    waypointMoveArmed = false;
    waypointBulk.disarm();
}
void bulkWaypoints(BulkAction action) {
    auto const keys = waypointRows.keys;
    bool saved = map::waypoints::change([&](map::WaypointSet& set) {
        for (auto const& key : keys) {
            int index = indexOfId(set.waypoints, key.id);
            if (index < 0) continue;
            if (action == BulkAction::Delete) set.waypoints.erase(set.waypoints.begin() + index);
            else set.waypoints[static_cast<size_t>(index)].visible = action == BulkAction::Show;
        }
        return true;
    });
    if (!saved) { screen::setMessage(translated("waypoint.saveError")); return; }
    screen::clearMessage();
    if (action == BulkAction::Delete) selectWaypoint(std::nullopt);
    refreshWaypoints();
}
void handleWaypointClick(float x, float y, bool right) {
    screen::finishEditing();
    auto const* selected = selectedWaypoint();
    int const fields = fieldCountOf(selected);
    auto hit = waypointsDisplayed.hit(x, y);
    if (!right) {
        bool moveHit = hit.zone == ShapeZone::Field && hit.part != 2 && hit.index >= 0
            && hit.index < fields && fieldAt(hit.index, *selected) == map::WaypointField::MoveHere;
        if (!moveHit) waypointMoveArmed = false;
    }
    // A right click steps a stepper down and presses nothing else (L-346).
    if (right) {
        if (hit.zone == ShapeZone::Field) {
            bool button = hit.index >= 0 && hit.index < fields
                && (fieldAt(hit.index, *selected) == map::WaypointField::MoveHere || fieldAt(hit.index, *selected) == map::WaypointField::Teleport);
            if (!button) activateWaypointField(hit.index, -1);
        }
        return;
    }
    if (auto pressed = right ? data_notice::Pressed::Outside : data_notice::press(x, y); pressed != data_notice::Pressed::Outside) {
        if (pressed == data_notice::Pressed::Open) screen::showSavedData();
        else refresh();
        if (auto done = data_notice::takeResult()) done->warns ? screen::setMessage(done->text) : screen::setInfo(done->text);
        return;
    }
    if (!right && screen::pressScrollbar(waypointsDisplayed, waypointListFirst, x, y)) return;
    if (!waypointsDocked && screen::navClick(x, y)) return;
    if (!(hit.zone == ShapeZone::Action && hit.index == 1)) waypointDeleteArmed = false;
    if (hit.zone != ShapeZone::Bulk) waypointBulk.disarm();
    switch (hit.zone) {
    case ShapeZone::Close: screen::leaveView(); return;
    case ShapeZone::Dock: waypointsDocked = !waypointsDocked; return;
    case ShapeZone::Keys: openWaypointKeySettings(); return;
    case ShapeZone::DrawAll:
        screen::toggleOption("map.waypoints");
        return;
    case ShapeZone::NewShape: addWaypointHere(); return;
    case ShapeZone::ListRow: {
        auto value = waypointAtRow(hit.index);
        auto const& l = waypointsDisplayed;
        auto const* line = lineAt(hit.index);
        if (line && line->kind == map::WaypointLine::Kind::Heading) {
            auto const side = line->side;
            if (side != map::WaypointSide::Deleted && listColumns(l.listLeft, l.contentWidth(), 0, switchWidth).onShown(x))
                screen::toggleOption(side == map::WaypointSide::Shared ? "map.waypointsShared" : "map.waypointsMine");
            else waypointFolds[static_cast<size_t>(side)] ^= true;
            refreshWaypoints();
            return;
        }
        if (line && line->kind == map::WaypointLine::Kind::Deleted) {
            if (deletedSelected != waypointsDeleted[line->index].waypoint.id) selectLine(hit.index);
            return;
        }
        if (value && value->layer == map::MarkLayer::Waypoint && listColumns(l.listLeft, l.contentWidth(), 0, switchWidth).onShown(x)) {
            if (!changeWaypoint(value, [](map::Waypoint& t) { t.visible = !t.visible; })) screen::setMessage(translated("waypoint.saveError"));
            else screen::clearMessage();
            refreshWaypoints();
            return;
        }
        if (value && (screen::heldCtrl() || screen::heldShift())) {
            pickRows(*value);
            return;
        }
        if (value && (value != waypointSelected || severalSelected())) selectWaypoint(value);
        return;
    }
    case ShapeZone::Name:
        if (auto const* w = selectedWaypoint()) {
            editingWaypointName = true;
            waypointNameOrigin = w->name;
            waypointNameInput.clear();
            waypointNameInput.append(w->name);
            waypointNameInput.selectAll();
            screen::clearMessage();
        }
        return;
    case ShapeZone::Field:
        if (!right && hit.part != 2 && hit.index >= 0 && hit.index < fields
            && fieldAt(hit.index, *selected) == map::WaypointField::Color) {
            waypointFieldSelected = hit.index;
            int count = static_cast<int>(map::waypointColors.size());
            if (int swatch = waypointsDisplayed.swatchAt(x, count); swatch >= 0)
                changeSelected([&](map::Waypoint& t) { t.color = swatch; });
            return;
        }
        activateWaypointField(hit.index, right ? -1 : hit.part);
        return;
    case ShapeZone::Bulk: {
        auto const actions = bulkActions(SelectionList::Waypoints);
        int at = hit.index;
        if (severalSelected() && at >= 0 && at < static_cast<int>(actions.size()) && waypointBulk.press(actions[static_cast<size_t>(at)]))
            bulkWaypoints(actions[static_cast<size_t>(at)]);
        return;
    }
    case ShapeZone::Action:
        if (deletedSelected) { deletedAction(hit.index); return; }
        if (hit.index == 0) { shareOrCopy(); return; }
        if (!waypointSelected) return;
        // A temporary waypoint goes on the first click (L-261), not one others see too.
        if (auto const* w = selectedWaypoint(); !waypointDeleteArmed && !(w && w->temporary && !isShared(*w))) { waypointDeleteArmed = true; return; }
        deleteSelectedWaypoint();
        return;
    default: return;
    }
}
void handleWaypointKey(int key) {
    if (editingWaypointName) {
        if (screen::textKey(waypointNameInput, key)) waypointNameDirty = true;
        return;
    }
    if (editingWaypointField >= 0) {
        screen::numberKey(key);
        return;
    }
    switch (selectionKey(key, screen::heldCtrl(), severalSelected())) {
    case SelectionKey::SelectAll:
        deletedSelected.reset();
        waypointRows.selectAll(waypointOrder());
        syncSelected();
        waypointFieldFirst = 0;
        waypointFieldSelected = -1;
        waypointDeleteArmed = false;
        waypointMoveArmed = false;
        waypointBulk.disarm();
        return;
    case SelectionKey::Clear: selectWaypoint(std::nullopt); return;
    case SelectionKey::None: break;
    }
    switch (auto const pressed = viewKey(key); pressed) {
    case ViewKey::Close: screen::leaveView(); break;
    case ViewKey::FieldUp: moveWaypointField(-1); break;
    case ViewKey::FieldDown: moveWaypointField(1); break;
    case ViewKey::StepDown: activateWaypointField(waypointFieldSelected, -1); break;
    case ViewKey::StepUp: activateWaypointField(waypointFieldSelected, 1); break;
    case ViewKey::Activate: activateWaypointField(waypointFieldSelected, 0); break;
    case ViewKey::RowUp: case ViewKey::RowDown: {
        int const row = lineBeside(selectedLine(), pressed == ViewKey::RowDown || selectedLine() < 0 ? 1 : -1);
        if (row >= 0) selectLine(row);
        break;
    }
    case ViewKey::NextNav: screen::nextNav(screen::heldShift()); break;
    case ViewKey::None: break;
    }
}
Rgb waypointRgb(int color) {
    auto c = map::waypointColors[static_cast<size_t>(map::clampColor(color))];
    return {map::channel(c, 0) / 255.f, map::channel(c, 1) / 255.f, map::channel(c, 2) / 255.f};
}
// A death's waypoint (L-328): a cross of `reach` units each way, `thick` wide.
void drawCrossGlyph(MinecraftUIRenderContext& context, float cx, float cy, Rgb color, int reach = 2, float thick = 1,
                    float opacity = 1) {
    for (int i = -reach; i <= reach; ++i) {
        fill(context, cx + i - thick / 2, cy + i - thick / 2, thick, thick, color, opacity);
        fill(context, cx + i - thick / 2, cy - i - thick / 2, thick, thick, color, opacity);
    }
}
// A waypoint's mark at the list's size, over the halo a shared one has.
void drawMarkGlyph(MinecraftUIRenderContext& context, float cx, float cy, map::Waypoint const& w, float opacity) {
    auto const color = waypointRgb(w.color);
    if (isShared(w)) {
        map::drawSharedHalo(context, cx, cy, w.death ? map::smallCross : map::HaloShape::diamond(7), color, opacity);
        if (w.death) drawCrossGlyph(context, cx, cy, palette::shade, 2, 3, opacity::edge * opacity);
        else return map::drawWaypointDiamond(context, cx, cy, 7, color, {opacity, w.temporary});
    }
    if (w.death) drawCrossGlyph(context, cx, cy, color, 2, 1, opacity);
    else map::drawWaypointDiamond(context, cx, cy, 7, color, {opacity, w.temporary, false, .85f}); // hollow: temporary (L-261)
}
std::string daysAgoText(int days) {
    return days <= 0 ? translated("waypoint.today") : days == 1 ? translated("waypoint.yesterday") : translated("waypoint.daysAgo", days);
}
std::string daysLeftText(int days) { return translated("waypoint.daysLeft", static_cast<int>(common::daysDeletedKept) - days); }
// Why one's own waypoint cannot be shared, empty when it can.
std::string shareRefusal(map::Waypoint const& w) {
    if (isShared(w)) return {};
    auto const reason = map::waypoints::cannotShare();
    return reason.empty() ? std::string{} : translated(reason);
}
std::string waypointDescription() {
    if (auto const* gone = selectedDeleted()) {
        auto const reason = map::waypoints::cannotDeleteForGood();
        return reason.empty() ? gone->waypoint.name + ": " + daysLeftText(gone->daysAgo)
                              : translated("waypoint.deleteForGood") + ": " + translated(reason);
    }
    if (severalSelected()) return translated("list.selectedCount", waypointRows.keys.size());
    auto const* w = selectedWaypoint();
    if (!w) return translated(waypointSet.waypoints.empty() ? "waypoint.empty" : "waypoint.selectHint");
    if (editingWaypointField >= 0) return translated("integerRange", -map::coordinateLimit, map::coordinateLimit);
    if (auto refusal = shareRefusal(*w); !refusal.empty()) return translated("waypoint.share") + ": " + refusal;
    if (isShared(*w) && w->temporary) return w->name + ": " + translated("waypoint.sharedTemporary");
    if (w->dimension != screen::playerDimension()) return w->name + ": " + translated("waypoint.elsewhere");
    return w->name + ": " + translated(w->visible ? "waypoint.shownState" : "waypoint.hiddenState");
}
// The mark in the name field, a large one below it and where the waypoint is, with the notes beside it.
void drawWaypointHead(MinecraftUIRenderContext& context, ShapesLayout const& l, map::Waypoint const& w, std::vector<std::string> const& notes) {
    float const dx = l.detailLeft + ShapesLayout::pad, dw = l.detailWidth - 2 * ShapesLayout::pad;
    drawMarkGlyph(context, dx + 7, l.nameY + 6.5f, w, 1);
    // The preview area: a large diamond and where the waypoint is.
    float size = ShapesLayout::previewSize;
    fill(context,dx,l.previewY,size,size,palette::shade,.35f);
    frame(context,dx,l.previewY,size,size,palette::white,.14f);
    int const outer = 31;
    if (isShared(w)) map::drawSharedHalo(context, dx + size / 2, l.previewY + size / 2,
        w.death ? map::HaloShape{3, 10, 4} : map::HaloShape::diamond(outer), waypointRgb(w.color));
    if (w.death) {
        drawCrossGlyph(context, dx + size / 2, l.previewY + size / 2, palette::shade, 10, 6, .8f);
        drawCrossGlyph(context, dx + size / 2, l.previewY + size / 2, waypointRgb(w.color), 9, 3);
    } else {
        map::drawWaypointDiamond(context, dx + size / 2, l.previewY + size / 2, outer, palette::shade, {.8f, false, false});
        map::drawWaypointDiamond(context, dx + size / 2, l.previewY + size / 2, 25, waypointRgb(w.color),
            {1.f, w.temporary, false, .85f});
    }
    float ix = dx + size + 8, iw = dw - size - 8;
    label(context,ix,l.previewY+1,iw,std::format("{}, {}, {}", w.x, w.y, w.z));
    label(context,ix,l.previewY+12,iw,screen::dimensionName(w.dimension),palette::dim);
    if (w.dimension == screen::playerDimension()) {
        int const away = screen::distanceTo(w.x, w.y, w.z);
        label(context,ix,l.previewY+23,iw,translated("waypoint.distance", away),palette::dim);
    }
    // One note may take two lines; two take one each.
    for (size_t i = 0; i < notes.size(); ++i)
        paragraph(context,ix,l.previewY+36+11*static_cast<float>(i),iw,notes[i],notes.size() > 1 ? 1 : 2,palette::faint);
}
void drawWaypointsBody(MinecraftUIRenderContext& context, ShapesLayout const& l, glm::vec2 pointer) {
    if (l.noticeHeight > 0)
        data_notice::draw(context, l.listLeft + ShapesLayout::pad, l.noticeTop + 2, l.listWidth - 2 * ShapesLayout::pad,
            data_notice::Kind::Waypoints, pointer);
    else data_notice::hide();
    auto const preferences = Runtime::instance().preferences();
    auto hover = l.hit(pointer.x, pointer.y);
    auto over = [&](ShapeZone zone, int index = -1) { return hover.zone == zone && (index < 0 || hover.index == index); };
    drawToolHeader(context,l,translated("feature.waypoints"),preferences.map.waypoints,waypointsDocked,over(ShapeZone::DrawAll),over(ShapeZone::Keys),over(ShapeZone::Dock));

    // List pane.
    drawButton(context,l.listLeft+ShapesLayout::pad,l.toolbarTop+2,ShapesLayout::newWidth,12,translated("waypoint.addHere"),
        over(ShapeZone::NewShape),ButtonKind::Primary);
    fill(context,l.listLeft,l.theadTop-1,l.listWidth,1,palette::white,.14f);
    auto const columns = listColumns(l.listLeft, l.contentWidth(), 0, switchWidth);
    drawListHeadings(context,columns,l.theadTop);
    fill(context,l.listLeft,l.rowsTop-1,l.listWidth,1,palette::white,.14f);
    if (l.listCount == 0)
        paragraph(context,l.listLeft+ShapesLayout::pad,l.rowsTop+3,l.listWidth-2*ShapesLayout::pad,translated("waypoint.empty"),3,palette::faint);
    for (int i = l.listFirst; i < l.listFirst + l.listVisible && i < l.listCount; ++i) {
        float y = l.listRowY(i);
        auto value = waypointAtRow(i);
        auto const& line = waypointLines[static_cast<size_t>(i)];
        bool const goneRow = line.kind == map::WaypointLine::Kind::Deleted;
        if (line.kind == map::WaypointLine::Kind::Heading) {
            // White, as on the world map (maintainer 2026-12-29); the switch hides the side as a whole.
            constexpr std::array<std::string_view, 3> names{"waypoint.sideShared", "waypoint.sideMine", "waypoint.recentlyDeleted"};
            bool const switched = line.side != map::WaypointSide::Deleted;
            bool const on = line.side == map::WaypointSide::Shared ? waypointSet.sharedShown : line.side == map::WaypointSide::Mine ? waypointSet.mineShown : true;
            if (over(ShapeZone::ListRow, i)) fill(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,palette::white,opacity::hover);
            fill(context,l.listLeft+1,y+ShapesLayout::rowHeight-1,l.rowWidth(),1,palette::white,opacity::rule);
            chevron(context,columns.markX+1,y+5,!waypointFolds[static_cast<size_t>(line.side)],on ? palette::dim : palette::faint);
            auto const name = translated(names[static_cast<size_t>(line.side)]);
            float const nameX = columns.markX + 10, nameW = textWidth(context, name);
            label(context,nameX,y+3,columns.shownX-nameX-4,name,on ? palette::text : palette::faint);
            label(context,nameX+nameW+4,y+3,30,std::to_string(line.count),palette::faint);
            if (switched) toggleSwitch(context,columns.shownX,y+(ShapesLayout::rowHeight-switchHeight)/2,on);
            continue;
        }
        if (i % 2) fill(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,palette::white,.025f);
        rowBackground(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,
            goneRow ? deletedSelected == waypointsDeleted[line.index].waypoint.id : value && waypointRows.contains(*value),over(ShapeZone::ListRow,i));
        float const indent = waypointSet.split ? 4.f : 0.f; // under a heading, as on the world map
        float gx = columns.markX + 4 + indent, gy = y + ShapesLayout::rowHeight / 2;
        if (goneRow) {
            auto const& gone = waypointsDeleted[line.index];
            drawMarkGlyph(context, gx, gy, gone.waypoint, .35f);
            auto const aside = gone.waypoint.by + " · " + daysAgoText(gone.daysAgo);
            float const end = columns.shownX + columns.shownWidth, room = end - columns.nameX - indent;
            float const asideW = std::min(textWidth(context, aside) + 2, room * .6f);
            label(context,columns.nameX+indent,y+3,room-asideW-4,gone.waypoint.name,palette::faint);
            label(context,end-asideW,y+3,asideW,aside,palette::faint,Align::Right);
            continue;
        }
        auto const& w = waypointSet.waypoints[line.index];
        bool here = w.dimension == screen::playerDimension(), bright = here && sideShown(waypointSet, w);
        drawMarkGlyph(context, gx, gy, w, w.visible && bright ? 1.f : .35f);
        label(context,columns.nameX+indent,y+3,columns.nameWidth-indent,w.name,bright ? palette::text : palette::faint);
        if (columns.hasDistance())
            label(context,columns.distanceX,y+3,columns.distanceWidth,listDistanceText(w.x, w.y, w.z, w.dimension),palette::dim,Align::Right);
        toggleSwitch(context,columns.shownX,y+(ShapesLayout::rowHeight-switchHeight)/2,w.visible);
    }
    drawListScrollbar(context,l,screen::scrollHeld(&waypointListFirst) || l.onScrollbar(pointer.x,pointer.y));
    if (l.docked) fill(context,l.left,l.detailTop-1,l.width,1,palette::white,.14f);
    else fill(context,l.detailLeft-1,l.toolbarTop,1,l.footerTop-l.toolbarTop,palette::white,.14f);

    // Editor pane.
    float dx = l.detailLeft + ShapesLayout::pad, dw = l.detailWidth - 2 * ShapesLayout::pad;
    auto const* w = selectedWaypoint();
    if (severalSelected()) {
        auto const chosen = waypointRows.inOrder(waypointOrder());
        auto const pane = l.selectionPane(static_cast<int>(chosen.size()));
        std::vector<SelectedName> names;
        std::vector<map::Waypoint const*> marks;
        size_t shown = 0;
        for (auto const& key : chosen) {
            int index = indexOfId(waypointSet.waypoints, key.id);
            if (index < 0) continue;
            auto const& c = waypointSet.waypoints[static_cast<size_t>(index)];
            if (c.visible) ++shown;
            if (names.size() >= static_cast<size_t>(pane.fit.names)) continue;
            names.push_back({c.name, c.dimension != screen::playerDimension(), listDistanceText(c.x, c.y, c.z, c.dimension)});
            marks.push_back(&c);
        }
        drawSelectionPane(context,pane,chosen.size(),names,[&](size_t i, float gx, float gy) {
            auto const& c = *marks[i];
            float opacity = c.visible && c.dimension == screen::playerDimension() ? 1.f : .35f;
            drawMarkGlyph(context, gx, gy, c, opacity);
        },l.selecting,waypointBulk,pointer.x,pointer.y,shown);
        fill(context,l.detailLeft,l.actionsY-2,l.detailWidth,1,palette::white,.14f);
    } else if (auto const* gone = selectedDeleted()) {
        drawTextField(context,dx,l.nameY,dw,ShapesLayout::rowHeight-1,false,nullptr,gone->waypoint.name,{},17);
        drawWaypointHead(context,l,gone->waypoint,{translated("waypoint.deletedBy", gone->waypoint.by) + " (" + daysAgoText(gone->daysAgo) + ")",
            daysLeftText(gone->daysAgo)});
        fill(context,l.detailLeft,l.actionsY-2,l.detailWidth,1,palette::white,opacity::rule);
        drawButton(context,l.actionX(0),l.actionsY+2,l.firstActionWidth,12,translated("waypoint.restore"),map::waypoints::canShare() && over(ShapeZone::Action,0),ButtonKind::Primary,map::waypoints::canShare());
        if (!map::waypoints::canDeleteForGood())
            drawButton(context,l.deleteX(),l.actionsY+2,ShapesLayout::deleteWidth,12,translated("waypoint.deleteForGood"),false,ButtonKind::Plain,false);
        else drawDangerButton(context,l.deleteX(),l.actionsY+2,ShapesLayout::deleteWidth,12,
            armedLabel(context,translated("waypoint.deleteForGood"),translated("waypoint.confirmForGood"),waypointDeleteArmed,ShapesLayout::deleteWidth),
            over(ShapeZone::Action,1),waypointDeleteArmed);
    } else if (!w) {
        paragraph(context,dx,l.detailTop+6,dw,translated(waypointSet.waypoints.empty() ? "waypoint.empty"
            : "waypoint.selectHint"),3,palette::faint);
    } else {
        // Name field with the waypoint's diamond.
        drawTextField(context,dx,l.nameY,dw,ShapesLayout::rowHeight-1,editingWaypointName,&waypointNameInput,w->name,{},17);
        std::vector<std::string> notes;
        if (isShared(*w)) notes = {translated("waypoint.sideShared") + (w->temporary ? " / " + translated("waypoint.temporary") : ""), translated("waypoint.changedBy", w->by)};
        else if (w->temporary) notes = {translated("waypoint.temporaryNote")};
        drawWaypointHead(context, l, *w, notes);
        // Fields. Teleport's row is there only while /tp is (L-484).
        int const fieldCount = fieldCountOf(w);
        for (int i = l.fieldFirst; i < l.fieldFirst + l.fieldVisible && i < fieldCount; ++i) {
            float y = l.fieldY(i);
            auto field = fieldAt(i, *w);
            rowBackground(context,l.detailLeft+1,y,l.detailWidth-2,ShapesLayout::rowHeight,waypointFieldSelected == i,over(ShapeZone::Field,i));
            std::string text;
            switch (field) {
            case map::WaypointField::X: text = "X"; break;
            case map::WaypointField::Y: text = "Y"; break;
            case map::WaypointField::Z: text = "Z"; break;
            case map::WaypointField::MoveHere: text = translated("waypoint.moveHere"); break;
            case map::WaypointField::Teleport: text = translated("worldMap.teleport"); break;
            case map::WaypointField::Visible: text = translated("waypoint.shown"); break;
            case map::WaypointField::Temporary: text = translated("waypoint.temporary"); break;
            case map::WaypointField::Color: text = translated("waypoint.color"); break;
            }
            bool const isSwitch = field == map::WaypointField::Visible || field == map::WaypointField::Temporary;
            label(context,dx,y+3,l.fieldLabelWidth(isSwitch, switchWidth),text,palette::dim);
            switch (field) {
            case map::WaypointField::Visible:
                toggleSwitch(context,l.switchX(switchWidth),y+(ShapesLayout::rowHeight-switchHeight)/2,w->visible);
                break;
            case map::WaypointField::Temporary:
                toggleSwitch(context,l.switchX(switchWidth),y+(ShapesLayout::rowHeight-switchHeight)/2,w->temporary);
                break;
            case map::WaypointField::MoveHere:
                drawButton(context,l.stepperX(),y+1,l.stepperWidth(),ShapesLayout::rowHeight-2,
                    armedLabel(context,translated("waypoint.moveHere"),translated("confirm.moveToFeet"),waypointMoveArmed,l.stepperWidth()),
                    over(ShapeZone::Field,i));
                break;
            case map::WaypointField::Teleport:
                drawButton(context,l.stepperX(),y+1,l.stepperWidth(),ShapesLayout::rowHeight-2,translated("worldMap.teleport"),
                    over(ShapeZone::Field,i));
                break;
            case map::WaypointField::Color:
                drawSwatchRow(context,l,y,static_cast<int>(map::waypointColors.size()),map::clampColor(w->color),
                    [](int c) { return waypointRgb(c); });
                break;
            default: {
                int value = i == 0 ? w->x : i == 1 ? w->y : w->z;
                drawShapeStepper(context,l,y,true,std::to_string(value),editingWaypointField == i ? &screen::number() : nullptr,pointer.x,pointer.y);
                break;
            }
            }
        }
        fill(context,l.detailLeft,l.actionsY-2,l.detailWidth,1,palette::white,.14f);
    }
    if (w && waypointSelected) {
        bool const shared = isShared(*w), enabled = shared || shareRefusal(*w).empty();
        drawButton(context,l.actionX(0),l.actionsY+2,l.firstActionWidth,12,translated(shared ? "waypoint.copyToMine" : "waypoint.share"),
            enabled && over(ShapeZone::Action,0),ButtonKind::Plain,enabled);
        drawDangerButton(context,l.deleteX(),l.actionsY+2,ShapesLayout::deleteWidth,12,
            armedLabel(context,translated("shape.delete"),shared ? translated("waypoint.confirmForAll") : confirmDelete(),waypointDeleteArmed,ShapesLayout::deleteWidth),over(ShapeZone::Action,1), waypointDeleteArmed);
    }

    // Footer.
    fill(context,l.left,l.footerTop,l.width,1,palette::white,.14f);
    float textLeft = l.left + ShapesLayout::pad, available = l.width - 2 * ShapesLayout::pad;
    bool shortFooter = l.docked;
    std::string text = !screen::message().empty() ? screen::message() : waypointDescription();
    if (shortFooter) label(context,textLeft,l.footerTop+3,available,std::move(text),screen::message().empty() ? palette::text : screen::messageColor());
    else {
        paragraph(context,textLeft,l.footerTop+3,available,text,2,screen::message().empty() ? palette::text : screen::messageColor());
        label(context,textLeft,l.footerTop+30,available,translated(editingWaypointName || editingWaypointField >= 0
            ? "shape.numberHint" : "waypoint.screenHint"),palette::faint);
    }
}
ShapesLayout fitWaypoints(MinecraftUIRenderContext& context, SettingsTable const& t, glm::vec2 size, bool docked) {
    auto const* selected = selectedWaypoint();
    int const fieldCount = fieldCountOf(selected);
    auto l = ShapesLayout::fit(t, size.x, size.y, docked, waypointRowCount(), waypointListFirst, fieldCount,
        waypointFieldFirst, false, false, false, data_notice::height(data_notice::Kind::Waypoints));
    if (selected || deletedSelected) {
        auto const text = translated(deletedSelected ? "waypoint.restore" : isShared(*selected) ? "waypoint.copyToMine" : "waypoint.share");
        l.firstActionWidth = std::clamp(textWidth(context, text) + 12, ShapesLayout::actionWidth,
            std::max(ShapesLayout::actionWidth, l.deleteX() - 4 - l.actionX(0)));
    }
    if (severalSelected()) l.selecting = bulkActions(SelectionList::Waypoints);
    waypointsDisplayed = l;
    waypointListFirst = l.listFirst;
    waypointFieldFirst = l.fieldFirst;
    return l;
}
void renderWaypointsContent(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer, SettingsTable const& t) {
    auto l = fitWaypoints(context, t, size, false);
    if (l.usable()) drawWaypointsBody(context, l, pointer);
    context.flushText(0,std::nullopt);
}
void renderWaypointsDocked(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) {
    auto l = fitWaypoints(context, screen::table(), size, true);
    if (l.width <= 0) {
        label(context, 4, 4, std::max(1.0f, size.x - 8), translated("smallWindow"));
        context.flushText(0, std::nullopt);
        return;
    }
    drawDockedFrame(context,l,translated("nav.waypoints"),translated(screen::viewCloseKey()),
        l.hit(pointer.x, pointer.y).zone == ShapeZone::Close);
    if (l.usable()) drawWaypointsBody(context, l, pointer);
    else drawDockedTooShort(context, l, pointer.x, pointer.y);
    context.flushText(0,std::nullopt);
}

}

void refresh() { refreshWaypoints(); }
void select(std::optional<map::MarkKey> mark) {
    if (mark) showWaypoint(mark->id);
    else selectWaypoint(std::nullopt);
}
void click(float x, float y, bool right) { handleWaypointClick(x, y, right); }
void key(int key) { handleWaypointKey(key); }
void wheel(int step, glm::vec2 pointer) {
    auto const& l = waypointsDisplayed;
    bool overList = pointer.x >= l.listLeft && pointer.x < l.listLeft + l.listWidth && (!l.docked || pointer.y < l.detailTop);
    if (overList) waypointListFirst = std::max(0, waypointListFirst + step);
    else waypointFieldFirst = std::max(0, waypointFieldFirst + step);
}
bool editingName() { return editingWaypointName; }
TextEdit* nameField() { return editingWaypointName ? &waypointNameInput : nullptr; }
void nameEdited() { waypointNameDirty = true; }
bool editingNumber() { return editingWaypointField >= 0; }
void type(std::string const& text) { if (waypointNameInput.type(text)) waypointNameDirty = true; }
void applyNumber() {
    if (editingWaypointField < 0) return;
    auto parsed = screen::number().parsedPrecise(-map::coordinateLimit, map::coordinateLimit, true);
    if (!parsed) { screen::warnRange(translated("integerRange", -map::coordinateLimit, map::coordinateLimit)); return; }
    int field = editingWaypointField, value = static_cast<int>(*parsed);
    auto const* w = selectedWaypoint();
    if (!w || (field == 0 ? w->x : field == 1 ? w->y : w->z) == value) { screen::clearMessage(); return; }
    changeSelected([&](map::Waypoint& t) { (field == 0 ? t.x : field == 1 ? t.y : t.z) = value; });
}
void applyName() { applyWaypointName(); }
void revertName() {
    if (!editingWaypointName) return;
    waypointNameInput.clear();
    waypointNameInput.append(waypointNameOrigin);
    waypointNameDirty = true;
    applyWaypointName();
}
void endEditing() {
    // Left empty, the name editing began with comes back: the fragments typed on the way were saved (L-418).
    if (editingWaypointName && waypointNameInput.value().find_first_not_of(' ') == std::string::npos) revertName();
    editingWaypointField = -1; editingWaypointName = false; waypointNameDirty = false;
}
glm::vec2 caret() {
    return {waypointsDisplayed.stepperX(), editingWaypointName ? waypointsDisplayed.nameY
        : waypointsDisplayed.fieldY(std::max(0, editingWaypointField))};
}
bool docked() { return waypointsDocked; }
void renderDocked(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) { renderWaypointsDocked(context, size, pointer); }
void renderContent(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer, SettingsTable const& table) {
    renderWaypointsContent(context, size, pointer, table);
}
void reset() {
    endEditing();
    if (waypointRows.clearSeveral()) syncSelected(); // a closed screen keeps one row, not several
    waypointBulk.disarm();
    waypointDeleteArmed = false;
    waypointMoveArmed = false;
}
void calm() { waypointMoveArmed = false; }
}
