#include "ui/ShapesView.h"
#include "app/PlayerEye.h"
#include "ui/PaneScroll.h"
#include "ui/DataNotice.h"
#include "ui/ListViewWidgets.h"
#include "ui/Localization.h"
#include "ui/RowSelection.h"
#include "ui/ScreenParts.h"
#include "ui/ScrollDrag.h"
#include "ui/SearchQuery.h"
#include "ui/ShapeEditor.h"
#include "ui/ShapesLayout.h"
#include "overlay/ShapeSession.h"
#include "features/camera/CameraSessions.h"
#include "features/camera/ViewFeet.h"
#include "app/Runtime.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/world/phys/HitResult.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <numeric>
#include <ranges>
#include <vector>

namespace lamium::ui::shapes_view {
namespace {
// Shapes view. The collection lives in the overlay session; this is only what
// the editor shows: the selected shape or an unsaved draft, and scroll state.
using ShapeZone = ShapesLayout::Zone;
bool shapesDocked = false;
std::optional<overlay::ShapeId> shapeSelected; // shapeRows' row while it is alone, which the editor works on
// What the list has selected (L-190); the draft row never takes part.
RowSelection<overlay::ShapeId> shapeRows;
BulkArm shapeBulk;
std::optional<overlay::ShapeId> shapeDeletedSelected; // A deleted one, shown in place of the editor; no row is selected then
void chooseShape(std::optional<overlay::ShapeId> id) {
    shapeDeletedSelected.reset();
    if (id) shapeRows.only(*id);
    else shapeRows.clear();
    shapeSelected = id;
    shapeBulk.disarm();
}
std::optional<overlay::ShapeDefinition> shapeDraft;
bool shapePicking = false, shapeDeleteArmed = false;
int shapeListFirst = 0, shapeFieldFirst = 0, shapeFieldSelected = -1, shapeLayer = 0;
shape::Reference shapeReference = shape::Reference::StandingBlock;
std::vector<overlay::shapes::Summary> shapeList; // Where shapes are shared, the shared ones first, as they are listed
// The lines with the two sides' headings and what was deleted lately; the folds are kept while the game runs.
overlay::shapes::Sides shapeSides;
std::vector<sharing::SidedLine> shapeLines;
std::vector<overlay::shapes::DeletedShape> shapesDeleted;
std::array<bool, 3> shapeFolds{false, false, true};
bool& foldOf(sharing::Side side) { return shapeFolds[static_cast<size_t>(side)]; }
overlay::shapes::DeletedShape const* selectedDeleted() {
    for (auto const& d : shapesDeleted) if (shapeDeletedSelected == d.id) return &d;
    return nullptr;
}
overlay::shapes::Summary const* selectedSummary() {
    if (shapeDraft || !shapeSelected) return nullptr;
    for (auto const& item : shapeList) if (item.id == *shapeSelected) return &item;
    return nullptr;
}
ShapesLayout shapesDisplayed;
int editingShapeField = -1;
bool editingShapeName = false;
SearchQuery shapeNameInput;
bool shapeNameDirty = false;
std::string shapeNameOrigin; // the name before typing, for Esc (names apply as typed)
// Applies an edited definition: a draft only updates its world preview; an
// existing shape is saved through the session, reporting failures in the footer.
void applyShape(overlay::ShapeDefinition definition) {
    try {
        if (shapeDraft) { overlay::shapes::setDraft(definition); shapeDraft = std::move(definition); }
        else if (shapeSelected) overlay::shapes::edit(*shapeSelected, std::move(definition));
        screen::clearMessage();
    } catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
}
std::optional<overlay::ShapeDefinition> currentShape() {
    if (shapeDraft) return shapeDraft;
    if (shapeSelected) return overlay::shapes::find(*shapeSelected);
    return {};
}
void applyShapeName() {
    if (!editingShapeName || !std::exchange(shapeNameDirty, false)) return;
    try {
        if (shapeDraft) {
            auto definition = *shapeDraft;
            definition.name = shapeNameInput.value();
            overlay::ShapeCollection{}.add(definition); // Validates the name only.
            shapeDraft = std::move(definition);
            overlay::shapes::setDraft(shapeDraft);
        } else if (shapeSelected) overlay::shapes::rename(*shapeSelected, shapeNameInput.value());
        screen::clearMessage();
    }
    catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
    catch (std::exception const&) { screen::setMessage(translated("shape.nameError")); }
}
// ---- Shapes view ----
// Where the drawn view stands: the body's feet, or the camera's virtual feet
// while Freelook or FreeCamera detaches it (L-248). The schematic placement
// actions use the same rule, so a shape lands where the crosshair is drawn.
std::optional<overlay::Point> viewPoint() {
    auto* client = screen::client();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return {};
    auto ray = CameraSessions::instance().detachedViewRay(*client);
    std::optional<camera::Position> detached;
    if (ray) detached = camera::Position{ray->x, ray->y, ray->z};
    auto eye = playerEye(*player);
    auto body = player->getFeetPos();
    auto point = camera::viewFeet(detached, {body.x, body.y, body.z}, {eye.x, eye.y, eye.z});
    if (!point) return {};
    return overlay::Point{point->x, point->y, point->z};
}
// Reference point for new or moved shapes, and the reference actually used: a
// missing target falls back to the standing block with a notice. A targeted
// block is taken before the view point is asked for, so a frame without a
// usable pose does not drop the block the crosshair picked.
std::optional<std::pair<overlay::Point, shape::Reference>> referencePoint() {
    if (shapeReference == shape::Reference::TargetBlock) {
        if (auto* client = screen::client()) {
            auto const& hit = client->getLatestHitResult();
            if (hit.mType == HitResultType::Tile)
                return std::pair{overlay::Point{hit.mBlock.x + .5, hit.mBlock.y + .5, hit.mBlock.z + .5}, shapeReference};
        }
        auto point = viewPoint();
        if (!point) return {};
        screen::setMessage(translated("shape.targetMissing"));
        return std::pair{*point, shape::Reference::StandingBlock};
    }
    auto point = viewPoint();
    if (!point) return {};
    return std::pair{*point, shapeReference};
}
overlay::Point centerOf(overlay::ShapeDefinition const& definition) {
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry)) return spec->center;
    auto const& origin = std::get<overlay::PlaneSpec>(definition.geometry).origin;
    return {double(origin.x), double(origin.y), double(origin.z)};
}
void resetShapeEditor() { shapeFieldFirst = 0; shapeFieldSelected = -1; shapeLayer = 0; shapeDeleteArmed = false; }
void cancelDraft() {
    if (shapeDraft) { shapeDraft.reset(); overlay::shapes::setDraft({}); }
    shapePicking = false;
}
void beginDraft(int type) {
    auto point = referencePoint();
    if (!point) return;
    overlay::ShapeDefinition definition;
    definition.name = translated(shape::types[type].name);
    definition.dimension = screen::playerDimension();
    shapeDraft = shape::withType(std::move(definition), type, point->first, point->second);
    shapePicking = false;
    chooseShape(std::nullopt);
    resetShapeEditor();
    try { overlay::shapes::setDraft(shapeDraft); }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
}
void createDraft() {
    if (!shapeDraft) return;
    try {
        auto id = overlay::shapes::add(*shapeDraft);
        foldOf(sharing::Side::Mine) = false;
        cancelDraft();
        chooseShape(id);
        resetShapeEditor();
        screen::clearMessage();
    } catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
}
void selectShape(std::optional<overlay::ShapeId> id) {
    cancelDraft();
    chooseShape(id);
    resetShapeEditor();
}
void refreshShapes() {
    shapeList = overlay::shapes::list();
    shapeSides = overlay::shapes::sides();
    std::ranges::stable_partition(shapeList, [](auto const& item) { return overlay::isShared(item.id); });
    shapesDeleted = overlay::shapes::recentlyDeleted();
    auto const listed = [](overlay::ShapeId id) { return std::ranges::any_of(shapeList, [&](auto const& item) { return item.id == id; }); };
    // One that moved to the server is followed there.
    if (auto const alone = shapeRows.single(); alone && !listed(*alone))
        if (auto const moved = overlay::shapes::movedTo(*alone); moved && listed(*moved)) {
            screen::finishEditing();
            shapeRows.only(*moved);
            foldOf(sharing::Side::Shared) = false;
            shapeDeleteArmed = false;
        }
    shapeRows.retain(listed);
    if (!shapeDraft) shapeSelected = shapeRows.single();
    if (shapeDeletedSelected && !selectedDeleted()) { shapeDeletedSelected.reset(); shapeDeleteArmed = false; }
    std::vector<size_t> order(shapeList.size());
    std::iota(order.begin(), order.end(), size_t{0});
    shapeLines = sharing::sidedLines(shapeSides.split, order, [](size_t i) { return overlay::isShared(shapeList[i].id); }, shapesDeleted.size(), shapeFolds);
}
// Opens the side a shape is listed under and selects it.
void showShape(overlay::ShapeId id) {
    foldOf(overlay::isShared(id) ? sharing::Side::Shared : sharing::Side::Mine) = false;
    selectShape(id);
    refreshShapes();
}
// ---- Lines, without the draft's row above them ----
sharing::SidedLine const* lineAt(int row) {
    return row < 0 || row >= static_cast<int>(shapeLines.size()) ? nullptr : &shapeLines[static_cast<size_t>(row)];
}
std::optional<overlay::ShapeId> shapeAtLine(int row) {
    auto const* line = lineAt(row);
    return line && line->kind == sharing::SidedLine::Kind::Thing ? std::optional(shapeList[line->index].id) : std::nullopt;
}
void selectLine(int row) {
    auto const* line = lineAt(row);
    if (line && line->kind == sharing::SidedLine::Kind::Deleted) {
        selectShape(std::nullopt);
        shapeDeletedSelected = shapesDeleted[line->index].id;
    } else selectShape(shapeAtLine(row));
}
int selectedLine() {
    for (int i = 0; i < static_cast<int>(shapeLines.size()); ++i) {
        auto const& line = shapeLines[static_cast<size_t>(i)];
        if (line.kind == sharing::SidedLine::Kind::Deleted ? shapeDeletedSelected == shapesDeleted[line.index].id
                                                           : shapeSelected && shapeAtLine(i) == shapeSelected) return i;
    }
    return -1;
}
// The next line in a direction that is not a heading, or -1.
int lineBeside(int row, int step) {
    do row += step;
    while (lineAt(row) && lineAt(row)->kind == sharing::SidedLine::Kind::Heading);
    return lineAt(row) ? row : -1;
}
std::vector<overlay::ShapeId> shapeOrder() {
    std::vector<overlay::ShapeId> order;
    order.reserve(shapeList.size());
    for (auto const& item : shapeList) order.push_back(item.id);
    return order;
}
// Ctrl + click toggles a row, Shift + click takes a range, Ctrl + A takes all.
// A draft or type choice ends first.
void pickShapes(overlay::ShapeId id) {
    cancelDraft();
    auto before = shapeSelected;
    shapeDeletedSelected.reset();
    std::vector<overlay::ShapeId> drawn; // A range takes no row under a folded heading.
    for (int i = 0; i < static_cast<int>(shapeLines.size()); ++i) if (auto at = shapeAtLine(i)) drawn.push_back(*at);
    shapeRows.click(id, screen::heldCtrl(), screen::heldShift(), drawn);
    shapeSelected = shapeRows.single();
    shapeBulk.disarm();
    if (shapeSelected != before) resetShapeEditor();
    shapeDeleteArmed = false;
}
void bulkShapes(BulkAction action) {
    try {
        if (action == BulkAction::Delete) overlay::shapes::remove(shapeRows.keys);
        else overlay::shapes::setVisible(shapeRows.keys, action == BulkAction::Show);
        screen::clearMessage();
    } catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); return; }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); return; }
    if (action == BulkAction::Delete) selectShape(std::nullopt);
    refreshShapes();
}
// Why one's own shape cannot be shared, empty when it can.
std::string shareRefusal(overlay::shapes::Summary const& item) {
    if (overlay::isShared(item.id)) return {};
    if (auto const reason = overlay::shapes::cannotShare(); !reason.empty()) return translated(reason);
    return item.definition.follow ? translated("shape.shareFollows") : std::string{};
}
// The bottom left action: moves one's own to the server, or copies a shared one.
void shareOrCopy() {
    auto const* item = selectedSummary();
    if (!item) return;
    if (!overlay::isShared(item->id)) {
        if (item->definition.follow || !overlay::shapes::canShare()) return;
        if (!overlay::shapes::share(item->id)) screen::setMessage(translated("shape.editError"));
        return;
    }
    try { showShape(overlay::shapes::copyToMine(item->id)); screen::clearMessage(); }
    catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
}
// What a deleted one offers: 0 puts it back, 1 deletes it for good.
void deletedAction(int index) {
    if (!selectedDeleted()) return;
    auto const id = *shapeDeletedSelected;
    if (index == 0) {
        if (!overlay::shapes::canShare()) return;
        overlay::shapes::restore(id);
        refreshShapes(); // Shown as put back already, or it could not be selected
        showShape(id);
        return;
    }
    if (index != 1 || !overlay::shapes::canDeleteForGood()) return;
    if (!shapeDeleteArmed) { shapeDeleteArmed = true; return; }
    overlay::shapes::deleteForGood(id);
    selectShape(std::nullopt);
    refreshShapes();
}
void duplicateShape() {
    auto definition = currentShape();
    if (!definition) return;
    definition->name = translated("shape.copyName", definition->name);
    if (definition->name.size() > 128) definition->name.resize(128);
    try { showShape(overlay::shapes::add(*definition)); screen::clearMessage(); }
    catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
}
void deleteShape() {
    if (!shapeSelected) return;
    if (!shapeDeleteArmed) { shapeDeleteArmed = true; return; }
    int const row = std::max(0, selectedLine());
    try {
        overlay::shapes::remove(*shapeSelected);
        refreshShapes();
        // The row that took its place, or the one before it.
        int const next = lineBeside(row - 1, 1);
        int const beside = next >= 0 && shapeAtLine(next) ? next : lineBeside(row, -1);
        selectShape(shapeAtLine(beside));
        screen::clearMessage();
    } catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
    catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
}
// A shared one never follows: it would be at another place for each player (L-507).
bool followHeld() { return !shapeDraft && shapeSelected && overlay::isShared(*shapeSelected); }
// Click or key activation of an editor row. part: -1/1 step, 0 value, 2 label.
void activateShapeField(int index, int part) {
    auto definition = currentShape();
    if (!definition) return;
    auto fields = shape::rows(*definition, shapeDraft.has_value());
    if (index < 0 || index >= static_cast<int>(fields.size()) || fields[index].kind == shape::Row::Kind::Group) return;
    shapeFieldSelected = index;
    if (part == 2) return;
    int direction = part == -1 ? -1 : 1;
    auto const& row = fields[index];
    if (row.field == shape::Field::Follow && followHeld()) return;
    switch (row.field) {
    case shape::Field::Type: {
        if (!shapeDraft) return;
        int count = static_cast<int>(shape::types.size());
        int old = shape::typeIndex(*shapeDraft), type = (old + direction + count) % count;
        auto next = shape::withType(*shapeDraft, type, centerOf(*shapeDraft), shapeReference);
        if (next.name == translated(shape::types[old].name)) next.name = translated(shape::types[type].name);
        applyShape(std::move(next));
        return;
    }
    case shape::Field::Reference: {
        shapeReference = static_cast<shape::Reference>((static_cast<int>(shapeReference) + direction + 3) % 3);
        if (shapeDraft) if (auto point = referencePoint()) {
            auto moved = *shapeDraft;
            shape::place(moved, point->first, point->second);
            applyShape(std::move(moved));
        }
        return;
    }
    case shape::Field::Follow: {
        // Off keeps the shape where it was last drawn: the body's block, not a
        // detached camera's. From another dimension, where the player left its
        // own; the saved place stands only if the player was not there this session.
        auto* player = screen::client() ? screen::client()->getLocalPlayer() : nullptr;
        std::optional<overlay::Cell> feet = overlay::shapes::lastFeet(definition->dimension);
        if (player && definition->dimension == screen::playerDimension()) {
            auto const body = player->getFeetPos();
            feet = overlay::Cell{static_cast<int>(std::floor(body.x)), static_cast<int>(std::floor(body.y)),
                                 static_cast<int>(std::floor(body.z))};
        }
        if (definition->follow && feet) { applyShape(overlay::settledAt(*definition, *feet)); return; }
        break;
    }
    case shape::Field::MoveHere: {
        if (auto point = referencePoint()) {
            auto moved = *definition;
            shape::place(moved, point->first, point->second);
            moved.dimension = screen::playerDimension();
            applyShape(std::move(moved));
        }
        return;
    }
    default: break;
    }
    if (auto range = shape::numeric(*definition, row.field); range && part == 0) {
        editingShapeField = index;
        screen::number().beginPrecise(range->value);
        screen::clearMessage();
        return;
    }
    // Shift steps a number ten of its own steps; a choice steps once.
    int const times = shape::numeric(*definition, row.field) && screen::heldShift() ? 10 : 1;
    auto stepped = *definition;
    for (int i = 0; i < times; ++i) stepped = shape::adjust(stepped, row.field, direction);
    applyShape(std::move(stepped));
}
void moveShapeField(int step) {
    auto definition = currentShape();
    if (!definition) return;
    auto fields = shape::rows(*definition, shapeDraft.has_value());
    int index = shapeFieldSelected;
    for (size_t tries = 0; tries < fields.size(); ++tries) {
        index = std::clamp(index + step, 0, static_cast<int>(fields.size()) - 1);
        if (fields[index].kind != shape::Row::Kind::Group) break;
        if (index == 0 || index == static_cast<int>(fields.size()) - 1) step = -step;
    }
    shapeFieldSelected = index;
    shapeFieldFirst = firstShowing(index, shapeFieldFirst, shapesDisplayed.fieldVisible);
}
void openShapeKeySettings() {
    // Show the Shape rendering row, expanded, in its category.
    cancelDraft();
    screen::showFeatureKeys("shapes");
}
void handleShapeClick(float x, float y, bool right) {
    screen::finishEditing();
    // A right click steps a stepper down and presses nothing else (L-346).
    if (right) {
        auto hit = shapesDisplayed.hit(x, y);
        if (hit.zone == ShapeZone::Field) activateShapeField(hit.index, -1);
        else if (hit.zone == ShapeZone::LayerDown || hit.zone == ShapeZone::LayerUp) --shapeLayer;
        return;
    }
    if (auto pressed = data_notice::press(x, y); pressed != data_notice::Pressed::Outside) {
        if (pressed == data_notice::Pressed::Open) screen::showSavedData();
        else refresh();
        if (auto done = data_notice::takeResult()) done->warns ? screen::setMessage(done->text) : screen::setInfo(done->text);
        return;
    }
    if (!right && screen::pressScrollbar(shapesDisplayed, shapeListFirst, x, y)) return;
    if (!right && screen::pressScrollbar(shapesDisplayed.fieldBar(), x, y, scroll_drag::firstRow(shapeFieldFirst), &shapeFieldFirst)) return;
    if (!shapesDocked && screen::navClick(x, y)) return;
    auto hit = shapesDisplayed.hit(x, y);
    if (!(hit.zone == ShapeZone::Action && hit.index == 1 && !shapeDraft)) shapeDeleteArmed = false;
    if (hit.zone != ShapeZone::Bulk) shapeBulk.disarm();
    switch (hit.zone) {
    case ShapeZone::Close: screen::leaveView(); return;
    case ShapeZone::Dock: shapesDocked = !shapesDocked; return;
    case ShapeZone::Keys: openShapeKeySettings(); return;
    case ShapeZone::DrawAll:
        screen::toggleOption("overlays.shapes");
        return;
    case ShapeZone::NewShape:
        cancelDraft();
        chooseShape(std::nullopt);
        shapePicking = true;
        resetShapeEditor();
        return;
    case ShapeZone::ListRow: {
        int index = hit.index - (shapeDraft ? 1 : 0);
        auto const* line = lineAt(index);
        if (!line) return;
        auto const& l = shapesDisplayed;
        if (line->kind == sharing::SidedLine::Kind::Heading) {
            auto const side = line->side;
            if (side != sharing::Side::Deleted && listColumns(l.listLeft, l.contentWidth(), 0, switchWidth).onShown(x))
                screen::toggleOption(side == sharing::Side::Shared ? "overlays.shapesShared" : "overlays.shapesMine");
            else foldOf(side) ^= true;
            refreshShapes();
            return;
        }
        if (line->kind == sharing::SidedLine::Kind::Deleted) {
            if (shapeDraft || shapeDeletedSelected != shapesDeleted[line->index].id) selectLine(index);
            return;
        }
        auto const& item = shapeList[line->index];
        if (listColumns(l.listLeft, l.contentWidth(), 0, switchWidth).onShown(x)) {
            try { overlay::shapes::setVisible(item.id, !item.definition.visible); screen::clearMessage(); }
            catch (overlay::ShapeSaveError const&) { screen::setMessage(translated("shape.saveError")); }
            catch (std::exception const&) { screen::setMessage(translated("shape.editError")); }
            return;
        }
        if (screen::heldCtrl() || screen::heldShift()) { pickShapes(item.id); return; }
        if (shapeSelected != item.id || shapeDraft || shapeRows.several()) selectShape(item.id);
        return;
    }
    case ShapeZone::Bulk: {
        auto const actions = bulkActions(SelectionList::Shapes);
        int at = hit.index;
        if (shapeRows.several() && at >= 0 && at < static_cast<int>(actions.size()) && shapeBulk.press(actions[static_cast<size_t>(at)]))
            bulkShapes(actions[static_cast<size_t>(at)]);
        return;
    }
    case ShapeZone::Name:
        if (auto definition = currentShape()) {
            editingShapeName = true;
            shapeNameOrigin = definition->name;
            shapeNameInput.clear();
            shapeNameInput.append(definition->name);
            shapeNameInput.selectAll();
            screen::clearMessage();
        }
        return;
    case ShapeZone::LayerDown: shapeLayer -= screen::heldShift() ? 10 : 1; return;
    case ShapeZone::LayerUp: shapeLayer += screen::heldShift() ? 10 : 1; return;
    case ShapeZone::Field:
        if (!right && hit.part != 2) if (auto definition = currentShape()) {
            auto fields = shape::rows(*definition, shapeDraft.has_value());
            if (hit.index >= 0 && hit.index < static_cast<int>(fields.size()) && fields[hit.index].field == shape::Field::Color) {
                shapeFieldSelected = hit.index;
                if (int swatch = shapesDisplayed.swatchAt(x, 4); swatch >= 0) {
                    definition->color = static_cast<overlay::ShapeColor>(swatch);
                    applyShape(std::move(*definition));
                }
                return;
            }
        }
        activateShapeField(hit.index, right ? -1 : hit.part);
        return;
    case ShapeZone::Pick: beginDraft(hit.index); return;
    case ShapeZone::Action:
        if (shapeDraft) { if (hit.index == 0) createDraft(); else cancelDraft(); return; }
        if (shapeDeletedSelected) deletedAction(hit.index);
        else if (hit.index == 0) shareOrCopy();
        else if (hit.index == 2) duplicateShape();
        else deleteShape();
        return;
    default: return;
    }
}
void handleShapeKey(int key) {
    if (editingShapeName) {
        if (screen::textKey(shapeNameInput, key)) shapeNameDirty = true;
        return;
    }
    if (editingShapeField >= 0) {
        screen::numberKey(key);
        return;
    }
    // Esc ends a draft or type choice first, then several rows, then closes;
    // Ctrl + A never drops a draft.
    if (!shapePicking && !shapeDraft)
        switch (selectionKey(key, screen::heldCtrl(), shapeRows.several())) {
        case SelectionKey::SelectAll:
            shapeDeletedSelected.reset();
            shapeRows.selectAll(shapeOrder());
            if (shapeRows.single() != shapeSelected) resetShapeEditor();
            shapeSelected = shapeRows.single();
            shapeDeleteArmed = false;
            shapeBulk.disarm();
            return;
        case SelectionKey::Clear: selectShape(std::nullopt); return;
        case SelectionKey::None: break;
        }
    switch (auto const pressed = viewKey(key); pressed) {
    case ViewKey::Close:
        if (shapePicking || shapeDraft) cancelDraft();
        else screen::leaveView();
        break;
    case ViewKey::FieldUp: moveShapeField(-1); break;
    case ViewKey::FieldDown: moveShapeField(1); break;
    case ViewKey::StepDown: activateShapeField(shapeFieldSelected, -1); break;
    case ViewKey::StepUp: activateShapeField(shapeFieldSelected, 1); break;
    case ViewKey::Activate: activateShapeField(shapeFieldSelected, 0); break;
    case ViewKey::RowUp: case ViewKey::RowDown: {
        // Previous / next shape in the list.
        int const at = selectedLine(), row = lineBeside(at, pressed == ViewKey::RowDown || at < 0 ? 1 : -1);
        if (row >= 0) selectLine(row);
        break;
    }
    case ViewKey::NextNav: screen::nextNav(screen::heldShift()); break;
    case ViewKey::None: break;
    }
}

// Preview is regenerated only when the geometry or layer changes.
struct PreviewCache {
    std::optional<overlay::ShapeDefinition> definition;
    int layer = 0;
    std::optional<shape::Preview> preview;
} previewCache;
bool sameGeometry(overlay::ShapeDefinition const& a, overlay::ShapeDefinition const& b) {
    auto sa = std::get_if<overlay::ShapeSpec>(&a.geometry), sb = std::get_if<overlay::ShapeSpec>(&b.geometry);
    if (sa && sb) return sa->shape == sb->shape && sa->center == sb->center && sa->snap == sb->snap
        && sa->radius == sb->radius && sa->height == sb->height;
    auto pa = std::get_if<overlay::PlaneSpec>(&a.geometry), pb = std::get_if<overlay::PlaneSpec>(&b.geometry);
    return pa && pb && pa->origin == pb->origin && pa->width == pb->width && pa->depth == pb->depth
        && pa->spacing == pb->spacing && pa->plane == pb->plane;
}
shape::Preview const* previewFor(overlay::ShapeDefinition const& definition) {
    if (!previewCache.definition || !sameGeometry(*previewCache.definition, definition) || previewCache.layer != shapeLayer) {
        previewCache.definition = definition;
        previewCache.layer = shapeLayer;
        try { previewCache.preview = shape::preview(definition, shapeLayer); }
        catch (std::exception const&) { previewCache.preview.reset(); }
        if (previewCache.preview) {
            // Keep the shown layer inside the shape, then rebuild once for it.
            int layer = std::clamp(shapeLayer, previewCache.preview->lowLayer, previewCache.preview->highLayer);
            if (layer != shapeLayer) {
                shapeLayer = previewCache.layer = layer;
                try { previewCache.preview = shape::preview(definition, shapeLayer); }
                catch (std::exception const&) { previewCache.preview.reset(); }
            }
        }
    }
    return previewCache.preview ? &*previewCache.preview : nullptr;
}
Rgb shapeRgb(overlay::ShapeColor color) {
    switch (color) {
    case overlay::ShapeColor::Yellow: return palette::shapeYellow;
    case overlay::ShapeColor::Pink: return palette::shapePink;
    case overlay::ShapeColor::White: return palette::shapeWhite;
    default: return palette::shapeCyan;
    }
}
// The distance column (L-190): from the player to the shape's center or a
// plane's origin, as the Waypoints list measures; a following shape is
// drawn around the player, so it has none.
std::string shapeDistanceText(overlay::ShapeDefinition const& definition) {
    if (definition.follow && definition.dimension == screen::playerDimension()) return "-";
    if (auto spec = std::get_if<overlay::ShapeSpec>(&definition.geometry))
        return listDistanceText(static_cast<int>(std::floor(spec->center.x)), static_cast<int>(std::floor(spec->center.z)), definition.dimension);
    auto const& origin = std::get<overlay::PlaneSpec>(definition.geometry).origin;
    return listDistanceText(origin.x, origin.z, definition.dimension);
}
// `glow`: how many of a shared one's rings stand around its black edge; negative: not shared.
void drawTypeIcon(MinecraftUIRenderContext& context, float x, float y, int type, Rgb color, int glow = -1, float opacity = 1) {
    if (glow >= 0) {
        static std::map<int, std::vector<shape::GlowRun>> made;
        auto& runs = made[type];
        if (runs.empty()) runs = shape::glyphGlow(type);
        for (auto const& run : runs)
            if (run.ring <= glow)
                fill(context, x + static_cast<float>(run.x), y + static_cast<float>(run.y), static_cast<float>(run.width), 1,
                     run.ring ? color : palette::shade, (run.ring ? shape::glyphFade[static_cast<size_t>(run.ring - 1)] : opacity::edge) * opacity);
    }
    auto pattern = shape::typeGlyphs[static_cast<size_t>(std::clamp(type, 0, static_cast<int>(shape::typeGlyphs.size()) - 1))];
    for (int i = 0; i < 25 && i < static_cast<int>(pattern.size()); ++i)
        if (pattern[i] == '#') fill(context, x + (i % 5) * 2, y + (i / 5) * 2, 2, 2, color, opacity);
}
// A list's mark: dim where the shape is not drawn, and glowing when shared.
void drawListIcon(MinecraftUIRenderContext& context, float x, float y, overlay::ShapeDefinition const& definition, bool shared, bool lit) {
    Rgb color = shapeRgb(definition.color);
    if (shared) return drawTypeIcon(context, x, y, shape::typeIndex(definition), color, static_cast<int>(shape::glyphFade.size()), lit ? 1.f : .4f);
    if (!lit) color = {color.r * .4f, color.g * .4f, color.b * .4f};
    drawTypeIcon(context, x, y, shape::typeIndex(definition), color);
}
std::string shapeDescription(std::optional<overlay::ShapeDefinition> const& definition) {
    if (shapePicking) return translated("shape.pickType");
    if (auto const* gone = selectedDeleted()) {
        auto const reason = overlay::shapes::cannotDeleteForGood();
        return reason.empty() ? gone->definition.name + ": " + daysLeftText(gone->daysAgo)
                              : translated("waypoint.deleteForGood") + ": " + translated(reason);
    }
    if (shapeRows.several()) return translated("list.selectedCount", shapeRows.keys.size());
    if (!definition) return translated(shapeList.empty() ? "shape.empty" : "shape.selectHint");
    if (shapeDraft) return translated("shape.draftNote");
    if (editingShapeField >= 0) {
        auto fields = shape::rows(*definition, false);
        if (editingShapeField < static_cast<int>(fields.size()))
            if (auto range = shape::numeric(*definition, fields[editingShapeField].field))
                return translated(range->integer ? "integerRange" : "numberRange", range->minimum, range->maximum);
    }
    if (auto const* item = selectedSummary()) {
        if (auto refusal = shareRefusal(*item); !refusal.empty()) return translated("waypoint.share") + ": " + refusal;
        if (item->tooLarge) return definition->name + ": " + translated("shape.sharedTooLarge");
    }
    if (definition->dimension != screen::playerDimension()) return definition->name + ": " + translated("shape.elsewhere");
    if (shapeSelected && overlay::isShared(*shapeSelected)) return definition->name + ": " + translated("shape.sharedState");
    return definition->name + ": " + translated(definition->visible ? "shape.shownState" : "shape.hiddenState");
}
// List, editor, header controls and footer of the Shapes view.
void drawShapesBody(MinecraftUIRenderContext& context, ShapesLayout const& l, glm::vec2 pointer,
                    std::optional<overlay::ShapeDefinition> const& definition) {
    if (l.noticeHeight > 0)
        data_notice::draw(context, l.listLeft + ShapesLayout::pad, l.noticeTop + 2, l.listWidth - 2 * ShapesLayout::pad,
            data_notice::Kind::Shapes, pointer);
    else data_notice::hide();
    auto const preferences = Runtime::instance().preferences();
    auto hover = l.hit(pointer.x, pointer.y);
    auto over = [&](ShapeZone zone, int index = -1) { return hover.zone == zone && (index < 0 || hover.index == index); };
    // Header controls.
    drawToolHeader(context,l,translated("shape.drawAll"),preferences.overlays.shapes,shapesDocked,over(ShapeZone::DrawAll),over(ShapeZone::Keys),over(ShapeZone::Dock));

    // List pane.
    drawButton(context,l.listLeft+ShapesLayout::pad,l.toolbarTop+2,ShapesLayout::newWidth,12,translated("shape.new"),
        over(ShapeZone::NewShape) || shapePicking,ButtonKind::Primary); // lit while picking a type
    fill(context,l.listLeft,l.theadTop-1,l.listWidth,1,palette::white,.14f);
    auto const columns = listColumns(l.listLeft, l.contentWidth(), 0, switchWidth);
    drawListHeadings(context,columns,l.theadTop);
    fill(context,l.listLeft,l.rowsTop-1,l.listWidth,1,palette::white,.14f);
    int draftOffset = shapeDraft ? 1 : 0;
    if (l.listCount == 0)
        paragraph(context,l.listLeft+ShapesLayout::pad,l.rowsTop+3,l.listWidth-2*ShapesLayout::pad,translated("shape.empty"),3,palette::faint);
    for (int i = l.listFirst; i < l.listFirst + l.listVisible && i < l.listCount; ++i) {
        float y = l.listRowY(i);
        bool isDraft = shapeDraft && i == 0;
        auto const* line = isDraft ? nullptr : lineAt(i - draftOffset);
        if (line && line->kind == sharing::SidedLine::Kind::Heading) {
            std::optional<bool> on;
            if (line->side != sharing::Side::Deleted) on = line->side == sharing::Side::Shared ? shapeSides.sharedShown : shapeSides.mineShown;
            drawSideHeading(context,l,columns,y,line->side,line->count,foldOf(line->side),on,over(ShapeZone::ListRow,i));
            continue;
        }
        if (i % 2) fill(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,palette::white,.025f);
        if (line && line->kind == sharing::SidedLine::Kind::Deleted) {
            auto const& gone = shapesDeleted[line->index];
            rowBackground(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,!shapeDraft && shapeDeletedSelected == gone.id,over(ShapeZone::ListRow,i));
            drawListIcon(context,columns.markX+sideIndent,y+2,gone.definition,true,false);
            drawDeletedRow(context,columns,y,gone.definition.name,gone.by,gone.daysAgo);
            continue;
        }
        auto const* item = line ? &shapeList[line->index] : nullptr;
        float const indent = item && shapeSides.split ? sideIndent : 0.f;
        auto const& shown = isDraft ? *shapeDraft : item->definition;
        bool chosen = isDraft || (!shapeDraft && item && shapeRows.contains(item->id));
        rowBackground(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,chosen && !isDraft,over(ShapeZone::ListRow,i));
        if (isDraft) frame(context,l.listLeft+1,y,l.rowWidth(),ShapesLayout::rowHeight,palette::info);
        bool elsewhere = shown.dimension != screen::playerDimension();
        bool const sideShown = !item || shapeSides.shown(item->id);
        // The same type glyph and color as the opened shape; dimmed when hidden or elsewhere.
        if (isDraft) drawTypeIcon(context,columns.markX,y+2,shape::typeIndex(shown),palette::info);
        else drawListIcon(context,columns.markX+indent,y+2,shown,overlay::isShared(item->id),shown.visible && !elsewhere && sideShown);
        std::string suffix = isDraft ? translated("shape.draftTag") : "";
        float suffixWidth = suffix.empty() ? 0 : textWidth(context, suffix) + 6;
        float nameEnd = columns.nameX + columns.nameWidth;
        label(context,columns.nameX+indent,y+3,columns.nameWidth-indent-suffixWidth,shown.name,isDraft ? palette::info : elsewhere || !sideShown ? palette::faint : palette::text);
        if (!suffix.empty()) label(context,nameEnd-suffixWidth+2,y+3,suffixWidth,suffix,palette::info);
        if (columns.hasDistance()) label(context,columns.distanceX,y+3,columns.distanceWidth,shapeDistanceText(shown),palette::dim,Align::Right);
        if (!isDraft) toggleSwitch(context,columns.shownX,y+(ShapesLayout::rowHeight-switchHeight)/2,shown.visible);
    }
    drawListScrollbar(context,l,screen::scrollHeld(&shapeListFirst) || l.onScrollbar(pointer.x,pointer.y));
    // Divider between list and editor.
    if (l.docked) fill(context,l.left,l.detailTop-1,l.width,1,palette::white,.14f);
    else fill(context,l.detailLeft-1,l.toolbarTop,1,l.footerTop-l.toolbarTop,palette::white,.14f);

    // Editor pane.
    if (definition || shapePicking) drawEditorFrame(context,l,screen::scrollHeld(&shapeFieldFirst) || l.fieldBar().hit(pointer.x,pointer.y));
    float dx = l.detailLeft + ShapesLayout::pad, dw = l.detailWidth - 2 * ShapesLayout::pad;
    if (shapePicking) {
        label(context,dx,l.nameY+2,dw,translated("shape.group.basic"),palette::accent);
        for (int i = l.fieldFirst; i < l.fieldFirst + l.fieldVisible && i < static_cast<int>(shape::types.size()); ++i) {
            float y = l.fieldY(i);
            if (over(ShapeZone::Pick, i)) fill(context,l.detailLeft+1,y,l.fieldRowWidth(),ShapesLayout::pickHeight,palette::white,.07f);
            drawTypeIcon(context,dx+1,y+6,i,palette::dim);
            label(context,dx+16,y+2,dw-16,translated(shape::types[i].name));
            label(context,dx+16,y+11,dw-16,translated(shape::types[i].description),palette::faint);
        }
    } else if (!l.selecting.empty()) {
        auto const chosen = shapeRows.inOrder(shapeOrder());
        auto const pane = l.selectionPane(static_cast<int>(chosen.size()));
        std::vector<SelectedName> names;
        std::vector<overlay::shapes::Summary const*> marks;
        size_t shown = 0;
        for (auto const& item : shapeList) {
            if (!shapeRows.contains(item.id)) continue;
            if (item.definition.visible) ++shown;
            if (names.size() >= static_cast<size_t>(pane.fit.names)) continue;
            names.push_back({item.definition.name, item.definition.dimension != screen::playerDimension(), shapeDistanceText(item.definition)});
            marks.push_back(&item);
        }
        drawSelectionPane(context,pane,chosen.size(),names,[&](size_t i, float gx, float gy) {
            auto const& d = marks[i]->definition;
            drawListIcon(context,gx-4,gy-5,d,overlay::isShared(marks[i]->id),
                d.visible && d.dimension == screen::playerDimension() && shapeSides.shown(marks[i]->id));
        },l.selecting,shapeBulk,pointer.x,pointer.y,shown,0,{},
            shapeRows.any([](overlay::ShapeId id) { return overlay::isShared(id); }));
        fill(context,l.detailLeft,l.actionsY-2,l.detailWidth,1,palette::white,.14f);
    } else if (!definition) {
        paragraph(context,dx,l.detailTop+6,dw,translated(shapeList.empty() ? "shape.empty" : "shape.selectHint"),3,palette::faint);
    } else {
        if (shapeDraft) label(context,dx,l.detailTop+4,dw,translated("shape.draftNote"),palette::info);
        auto const* gone = selectedDeleted();
        auto const* item = selectedSummary();
        bool const shared = gone || (item && overlay::isShared(item->id));
        // Name field.
        drawTextField(context,dx,l.nameY,dw,ShapesLayout::rowHeight-1,editingShapeName,&shapeNameInput,definition->name,{},17);
        drawTypeIcon(context,dx+3,l.nameY+1.5f,shape::typeIndex(*definition),shapeDraft ? palette::info : shapeRgb(definition->color),shared ? 0 : -1);
        // Preview: one layer seen from above; plane seen along its normal.
        float px = dx, py = l.previewY, size = ShapesLayout::previewSize;
        fill(context,px,py,size,size,palette::shade,.35f);
        frame(context,px,py,size,size,palette::white,.14f);
        auto const* preview = previewFor(*definition);
        if (preview) {
            float spanU = float(preview->maxU - preview->minU + 1), spanV = float(preview->maxV - preview->minV + 1);
            float scale = std::min((size - 4) / spanU, (size - 4) / spanV);
            float ox = px + (size - spanU * scale) / 2 - preview->minU * scale;
            float oy = py + (size - spanV * scale) / 2 - preview->minV * scale;
            Rgb color = shapeDraft ? palette::info : shapeRgb(definition->color);
            for (auto const& run : preview->runs)
                fill(context,ox + run.u * scale,oy + run.v * scale,std::max(1.0f, run.length * scale),std::max(1.0f, scale),color,.9f);
            fill(context,ox,oy,std::max(1.0f, scale),std::max(1.0f, scale),palette::accent);
        }
        float ix = px + size + 8, iw = dw - size - 8;
        label(context,ix,py+1,iw,translated(shape::types[shape::typeIndex(*definition)].name));
        if (preview) label(context,ix,py+12,iw,translated("shape.cellCount",preview->cells),palette::dim);
        if (auto* player = screen::client() ? screen::client()->getLocalPlayer() : nullptr) {
            auto feet = player->getFeetPos();
            auto center = centerOf(*definition);
            int distance = static_cast<int>(std::round(std::hypot(center.x - feet.x, center.z - feet.z)));
            label(context,ix,py+22,iw,translated("shape.distance",distance),palette::dim);
        }
        if (preview && preview->lowLayer != preview->highLayer) {
            float lx = l.layerStepperX(), ly = l.layerY(), lw = 64, aw = ShapesLayout::arrowWidth;
            drawStepper(context,lx,ly+1,lw,ShapesLayout::rowHeight-2,true,
                translated("shape.layer",(shapeLayer >= 0 ? "+" : "") + std::to_string(shapeLayer)),
                {.cell = aw, .pointerX = pointer.x, .pointerY = pointer.y});
        }
        paragraph(context,ix,py+45,iw,gone ? translated("waypoint.deletedBy", gone->by) : shared && item ? translated("waypoint.changedBy", item->by)
            : translated("shape.previewHint"),1,palette::faint);
        // Fields.
        auto fields = gone ? std::vector<shape::Row>{} : shape::rows(*definition, shapeDraft.has_value());
        for (int i = l.fieldFirst; i < l.fieldFirst + l.fieldVisible && i < static_cast<int>(fields.size()); ++i) {
            float y = l.fieldY(i);
            auto const& row = fields[i];
            if (row.kind == shape::Row::Kind::Group) {
                label(context,dx,y+4,dw,translated(row.label),palette::faint);
                continue;
            }
            bool const held = row.field == shape::Field::Follow && followHeld();
            rowBackground(context,l.detailLeft+1,y,l.fieldRowWidth(),ShapesLayout::rowHeight,shapeFieldSelected == i,!held && over(ShapeZone::Field,i));
            label(context,dx,y+3,l.fieldLabelWidth(row.kind == shape::Row::Kind::Switch, switchWidth),translated(row.label),held ? palette::faint : palette::dim);
            switch (row.kind) {
            case shape::Row::Kind::Switch:
                toggleSwitch(context,l.switchX(switchWidth),y+(ShapesLayout::rowHeight-switchHeight)/2,
                    row.field == shape::Field::Follow ? definition->follow : definition->visible);
                break;
            case shape::Row::Kind::Button:
                drawButton(context,l.stepperX(),y+1,l.stepperWidth(),ShapesLayout::rowHeight-2,translated(row.label),over(ShapeZone::Field,i));
                break;
            default: {
                if (row.field == shape::Field::Color) {
                    drawSwatchRow(context,l,y,4,static_cast<int>(definition->color),
                        [](int c) { return shapeRgb(static_cast<overlay::ShapeColor>(c)); });
                    break;
                }
                auto range = shape::numeric(*definition, row.field);
                std::string value;
                if (range) {
                    value = range->integer ? std::to_string(static_cast<long long>(range->value)) : shape::numberText(range->value);
                    if (row.field == shape::Field::X || row.field == shape::Field::Y || row.field == shape::Field::Z)
                        value = range->integer ? value : std::format("{:.3f}", range->value);
                    else value = translated("shape.blocks", value);
                } else value = translated(shape::choiceLabel(*definition, row.field, shapeReference));
                drawShapeStepper(context,l,y,range.has_value(),std::move(value),editingShapeField == i ? &screen::number() : nullptr,pointer.x,pointer.y);
                break;
            }
            }
        }
        // Actions.
        fill(context,l.detailLeft,l.actionsY-2,l.detailWidth,1,palette::white,.14f);
        if (shapeDraft) {
            drawButton(context,l.actionX(0),l.actionsY+2,ShapesLayout::actionWidth,12,translated("shape.create"),
                over(ShapeZone::Action,0),ButtonKind::Primary);
            drawButton(context,l.actionX(1),l.actionsY+2,ShapesLayout::actionWidth,12,translated("shape.cancel"),over(ShapeZone::Action,1));
        } else if (gone) {
            bool const may = overlay::shapes::canShare(), forGood = overlay::shapes::canDeleteForGood();
            drawButton(context,l.actionX(0),l.actionsY+2,l.firstActionWidth,12,translated("waypoint.restore"),may && over(ShapeZone::Action,0),ButtonKind::Primary,may);
            if (!forGood) drawButton(context,l.deleteX(),l.actionsY+2,l.deleteW,12,translated("waypoint.deleteForGood"),false,ButtonKind::Plain,false);
            else drawDangerButton(context,l.deleteX(),l.actionsY+2,l.deleteW,12,
                armedLabel(context,translated("waypoint.deleteForGood"),translated("waypoint.confirmForGood"),shapeDeleteArmed,l.deleteW),
                over(ShapeZone::Action,1),shapeDeleteArmed);
        } else if (item) {
            bool const enabled = shareRefusal(*item).empty();
            drawButton(context,l.actionX(0),l.actionsY+2,l.firstActionWidth,12,translated(shared ? "waypoint.copyToMine" : "waypoint.share"),
                enabled && over(ShapeZone::Action,0),ButtonKind::Plain,enabled);
            if (l.secondAction)
                drawButton(context,l.secondActionX(),l.actionsY+2,ShapesLayout::actionWidth,12,translated("shape.duplicateShort"),over(ShapeZone::Action,2));
            drawDangerButton(context,l.deleteX(),l.actionsY+2,l.deleteW,12,
                armedLabel(context,translated("shape.delete"),shared ? translated("waypoint.confirmForAll") : confirmDelete(),shapeDeleteArmed,l.deleteW),
                over(ShapeZone::Action,1),shapeDeleteArmed);
        }
    }

    // Footer.
    fill(context,l.left,l.footerTop,l.width,1,palette::white,.14f);
    float textLeft = l.left + ShapesLayout::pad, available = l.width - 2 * ShapesLayout::pad;
    bool shortFooter = l.docked;
    // Simple graphics draw faces poorly (additive, order dependent); say so
    // rather than tuning that mode further.
    bool simple = screen::client() && screen::client()->getOptions().getGraphicsMode() == GraphicsMode::Simple;
    bool warn = !screen::message().empty() || simple;
    std::string text = !screen::message().empty() ? screen::message() : simple && shortFooter ? translated("shape.simpleWarning") : shapeDescription(definition);
    if (shortFooter) label(context,textLeft,l.footerTop+3,available,std::move(text),
        !screen::message().empty() ? screen::messageColor() : warn ? palette::warning : palette::text);
    else {
        paragraph(context,textLeft,l.footerTop+3,available,text,2,screen::message().empty() ? palette::text : screen::messageColor());
        label(context,textLeft,l.footerTop+30,available,translated(simple ? "shape.simpleWarning"
            : editingShapeName || editingShapeField >= 0 ? "shape.numberHint" : "shape.hint"),simple ? palette::warning : palette::faint);
    }
}
std::optional<overlay::ShapeDefinition> visibleShape() {
    auto definition = currentShape();
    if (!definition && shapeSelected) { // Removed elsewhere.
        shapeRows.retain([](overlay::ShapeId id) { return overlay::shapes::find(id).has_value(); });
        shapeSelected = shapeRows.single();
        definition = currentShape();
    }
    if (auto const* gone = selectedDeleted(); gone && !shapeDraft && !shapePicking) return gone->definition;
    return definition;
}
// The buttons under the editor, sized by their words.
void placeActions(MinecraftUIRenderContext& context, ShapesLayout& l) {
    float const room = l.detailWidth - 2 * ShapesLayout::pad;
    auto width = [&](std::string_view key, float most) {
        return std::clamp(textWidth(context, translated(key)) + 12, 40.f, most);
    };
    auto const* item = selectedSummary();
    if (shapeDraft || shapePicking) return;
    if (selectedDeleted()) l.firstActionWidth = width("waypoint.restore", room - ShapesLayout::deleteWidth - 4);
    else if (item && overlay::isShared(item->id)) l.firstActionWidth = width("waypoint.copyToMine", room - ShapesLayout::deleteWidth - 4);
    else if (item) l.placeSecondAction(width("waypoint.share", ShapesLayout::deleteWidth));
}
void renderShapesContent(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer,
                         SettingsTable const& t) {
    auto definition = visibleShape();
    int fieldCount = shapePicking ? static_cast<int>(shape::types.size())
        : definition ? static_cast<int>(shape::rows(*definition, shapeDraft.has_value()).size()) : 0;
    auto l = ShapesLayout::fit(t, size.x, size.y, false, static_cast<int>(shapeLines.size()) + (shapeDraft ? 1 : 0),
        shapeListFirst, fieldCount, shapeFieldFirst, shapeDraft.has_value(), shapePicking, false,
        data_notice::height(data_notice::Kind::Shapes));
    if (shapeRows.several() && !shapeDraft && !shapePicking) l.selecting = bulkActions(SelectionList::Shapes);
    placeActions(context, l);
    shapesDisplayed = l;
    shapeListFirst = l.listFirst; shapeFieldFirst = l.fieldFirst;
    if (l.usable()) drawShapesBody(context, l, pointer, definition);
    context.flushText(0,std::nullopt);
}
void renderShapesDocked(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) {
    auto definition = visibleShape();
    int fieldCount = shapePicking ? static_cast<int>(shape::types.size())
        : definition ? static_cast<int>(shape::rows(*definition, shapeDraft.has_value()).size()) : 0;
    auto l = ShapesLayout::fit(screen::table(), size.x, size.y, true, static_cast<int>(shapeLines.size()) + (shapeDraft ? 1 : 0),
        shapeListFirst, fieldCount, shapeFieldFirst, shapeDraft.has_value(), shapePicking, false,
        data_notice::height(data_notice::Kind::Shapes));
    if (shapeRows.several() && !shapeDraft && !shapePicking) l.selecting = bulkActions(SelectionList::Shapes);
    placeActions(context, l);
    shapesDisplayed = l;
    shapeListFirst = l.listFirst; shapeFieldFirst = l.fieldFirst;
    if (l.width <= 0) {
        label(context, 4, 4, std::max(1.0f, size.x - 8), translated("smallWindow"));
        context.flushText(0, std::nullopt);
        return;
    }
    // Docked: the world stays visible; only the panel is drawn.
    drawDockedFrame(context,l,translated("nav.shapes"),translated(screen::viewCloseKey()),l.hit(pointer.x, pointer.y).zone == ShapeZone::Close);
    if (l.usable()) drawShapesBody(context, l, pointer, definition);
    else drawDockedTooShort(context, l, pointer.x, pointer.y);
    context.flushText(0,std::nullopt);
}

}

void refresh() { refreshShapes(); }
void click(float x, float y, bool right) { handleShapeClick(x, y, right); }
void key(int key) { handleShapeKey(key); }
void select(overlay::ShapeId id) {
    if (overlay::shapes::find(id)) showShape(id);
}
void wheel(int step, glm::vec2 pointer) {
    auto const& l = shapesDisplayed;
    bool overList = pointer.x >= l.listLeft && pointer.x < l.listLeft + l.listWidth && (!l.docked || pointer.y < l.detailTop);
    if (overList) shapeListFirst = std::max(0, shapeListFirst + step);
    else shapeFieldFirst = std::max(0, shapeFieldFirst + step);
}
bool editingName() { return editingShapeName; }
TextEdit* nameField() { return editingShapeName ? &shapeNameInput : nullptr; }
void nameEdited() { shapeNameDirty = true; }
bool editingNumber() { return editingShapeField >= 0; }
void type(std::string const& text) { if (shapeNameInput.type(text)) shapeNameDirty = true; }
void applyNumber() {
    if (editingShapeField < 0) return;
    auto definition = currentShape();
    auto fields = definition ? shape::rows(*definition, shapeDraft.has_value()) : std::vector<shape::Row>{};
    if (!definition || editingShapeField >= static_cast<int>(fields.size())) { editingShapeField = -1; return; }
    auto field = fields[editingShapeField].field;
    auto range = shape::numeric(*definition, field);
    if (!range) { editingShapeField = -1; return; }
    auto parsed = screen::number().parsedPrecise(range->minimum,range->maximum,range->integer);
    if (!parsed) {
        screen::warnRange(translated(range->integer ? "integerRange" : "numberRange",range->minimum,range->maximum));
        return;
    }
    if (*parsed == range->value) { screen::clearMessage(); return; }
    applyShape(shape::setNumber(*definition, field, *parsed));
}
void applyName() { applyShapeName(); }
void revertName() {
    if (!editingShapeName) return;
    shapeNameInput.clear();
    shapeNameInput.append(shapeNameOrigin);
    shapeNameDirty = true;
    applyShapeName();
}
void endEditing() { editingShapeField = -1; editingShapeName = false; shapeNameDirty = false; }
glm::vec2 caret() {
    return {shapesDisplayed.stepperX(), editingShapeName ? shapesDisplayed.nameY : shapesDisplayed.fieldY(std::max(0, editingShapeField))};
}
bool docked() { return shapesDocked; }
void renderDocked(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer) { renderShapesDocked(context, size, pointer); }
void renderContent(MinecraftUIRenderContext& context, glm::vec2 size, glm::vec2 pointer, SettingsTable const& table) {
    renderShapesContent(context, size, pointer, table);
}
void leave() { shapeDraft.reset(); shapePicking = false; overlay::shapes::setDraft({}); }
void reset() {
    if (shapeDraft) { shapeDraft.reset(); overlay::shapes::setDraft({}); }
    shapePicking = false; shapeDeleteArmed = false;
    if (shapeRows.clearSeveral()) shapeSelected.reset(); // a closed screen keeps one row, not several
    shapeBulk.disarm();
    endEditing();
}
int fieldSelected() { return shapeFieldSelected; }
std::optional<overlay::ShapeId> selected() { return shapeSelected; }
}
