#include "ui/ShapeEditor.h"
#include "ui/ShapesLayout.h"
#include "ui/Translations.h"
#include <format>
void check(bool, char const*);
void shapeEditorTests() {
    using namespace lamium;
    using ui::shape::Field;
    using ui::shape::Reference;
    overlay::Point feet{10.7, 64, -3.2};

    check(ui::shape::typeGlyphs.size() == ui::shape::types.size(), "every shape type has its own glyph");
    check(ui::shape::numberText(100.5) == "100.5" && ui::shape::numberText(104.5) == "104.5"
          && ui::shape::numberText(512) == "512" && ui::shape::numberText(100) == "100",
          "a radius above 100 keeps its decimal and a whole one has none");
    check(ui::shape::numberText(0) == "0" && ui::shape::numberText(1.25) == "1.25",
          "zero and a typed value read as stored");
    for (size_t a = 0; a < ui::shape::typeGlyphs.size(); ++a) {
        auto glyph = ui::shape::typeGlyphs[a];
        check(glyph.size() == 25 && glyph.find_first_not_of(".#") == std::string_view::npos,
              "type glyphs are complete 5x5 patterns");
        for (size_t b = a + 1; b < ui::shape::typeGlyphs.size(); ++b)
            check(glyph != ui::shape::typeGlyphs[b], "each type glyph is distinct");
    }

    // Every type builds a valid definition, placed by the chosen reference.
    for (size_t type = 0; type < ui::shape::types.size(); ++type) {
        overlay::ShapeDefinition base;
        base.name = "Draft";
        auto definition = ui::shape::withType(base, static_cast<int>(type), feet, Reference::StandingBlock);
        check(ui::shape::typeIndex(definition) == static_cast<int>(type), "type index follows the created type");
        overlay::ShapeCollection collection;
        check(collection.add(definition) > 0, "every offered type produces valid geometry");
        for (auto locale : {"en_US", "ja_JP", "zh_CN", "zh_TW"}) {
            check(!ui::translations::find(ui::shape::types[type].name, locale).empty()
                && !ui::translations::find(ui::shape::types[type].description, locale).empty(), "type names and descriptions are localized");
        }
        for (bool draft : {true, false}) {
            auto rows = ui::shape::rows(definition, draft);
            check(rows.front().kind == ui::shape::Row::Kind::Group, "editor rows start with a group");
            bool hasType = false, hasCoordinates = false, hasMove = false;
            for (auto const& row : rows) {
                hasType = hasType || row.field == Field::Type && row.kind != ui::shape::Row::Kind::Group;
                hasCoordinates = hasCoordinates || row.field == Field::X;
                hasMove = hasMove || row.field == Field::MoveHere;
                if (row.kind == ui::shape::Row::Kind::Value && !ui::shape::numeric(definition, row.field))
                    check(!ui::shape::choiceLabel(definition, row.field, Reference::StandingBlock).empty(),
                        "every non-numeric value has a choice label");
                if (row.label.size() > 1) for (auto locale : {"en_US", "ja_JP", "zh_CN", "zh_TW"})
                    check(!ui::translations::find(row.label, locale).empty(), "editor labels are localized");
            }
            check(hasType == draft && hasCoordinates != draft && hasMove != draft,
                "drafts choose type and reference; existing shapes edit coordinates and move");
        }
    }

    // References choose snapping for round shapes; planes use the block.
    overlay::ShapeDefinition sphere = ui::shape::withType({"S"}, 2, feet, Reference::ExactPosition);
    auto spec = std::get<overlay::ShapeSpec>(sphere.geometry);
    check(spec.snap == overlay::Snap::Off && spec.center == feet, "exact position keeps the precise center");
    ui::shape::place(sphere, feet, Reference::StandingBlock);
    check(std::get<overlay::ShapeSpec>(sphere.geometry).snap == overlay::Snap::BlockCenter, "standing block snaps to its center");
    auto plane = ui::shape::withType({"P"}, 9, feet, Reference::ExactPosition);
    check(std::get<overlay::PlaneSpec>(plane.geometry).origin == overlay::Cell{10, 64, -4}, "planes start at the block containing the point");

    // Numbers step within range; choices cycle; invalid values are rejected.
    auto bigger = ui::shape::adjust(sphere, Field::Radius, 1);
    check(std::get<overlay::ShapeSpec>(bigger.geometry).radius == 4.5, "radius steps by half a block");
    auto smallest = ui::shape::setNumber(sphere, Field::Radius, 0);
    check(std::get<overlay::ShapeSpec>(ui::shape::adjust(smallest, Field::Radius, -1).geometry).radius == 0, "steps clamp at the minimum");
    bool rejected = false;
    try { (void)ui::shape::setNumber(plane, Field::Width, 2.5); } catch (std::invalid_argument const&) { rejected = true; }
    check(rejected, "integer fields reject fractions");
    auto restyled = ui::shape::adjust(sphere, Field::Style, 1);
    check(restyled.style == overlay::ShapeStyle::Line && ui::shape::adjust(restyled, Field::Style, 1).style == overlay::ShapeStyle::Face,
        "style cycles between faces and lines");
    check(ui::shape::adjust(sphere, Field::Color, -1).color == overlay::ShapeColor::White, "color cycles backwards");
    check(!ui::shape::adjust(sphere, Field::Visible, 1).visible, "visibility toggles");
    check(ui::shape::adjust(sphere, Field::Follow, 1).follow, "following toggles");

    // Preview: layers of a sphere, rings of a circle, runs of a filled plane.
    auto ball = ui::shape::withType({"B"}, 2, {0.5, 0.5, 0.5}, Reference::StandingBlock);
    auto equator = ui::shape::preview(ball, 0);
    check(equator.lowLayer == -4 && equator.highLayer == 4 && equator.cells > 0, "sphere preview spans its layers");
    check(ui::shape::preview(ball, 9).cells == 0, "layers outside the shape are empty");
    auto ring = ui::shape::preview(ui::shape::withType({"C"}, 0, {0.5, 0.5, 0.5}, Reference::StandingBlock), 0);
    bool hollow = true;
    for (auto const& run : ring.runs) hollow = hollow && !(run.v == 0 && run.u <= 0 && run.u + run.length > 0);
    check(hollow && ring.lowLayer == 0 && ring.highLayer == 0, "circle preview is a ring on one layer");
    auto grid = ui::shape::withType({"G"}, 9, {0, 0, 0}, Reference::StandingBlock);
    auto filled = ui::shape::preview(grid, 0);
    check(filled.cells == 81 && filled.runs.size() == 9, "a filled plane previews as one run per row");

    // Layout: side by side inside the panel; docked keeps the world visible.
    auto table = ui::SettingsTable::fit(640, 360, 20, 0);
    auto inside = ui::ShapesLayout::fit(table, 640, 360, false, 3, 0, 16, 0, false, false);
    check(inside.usable() && inside.listLeft + inside.listWidth == inside.detailLeft
        && inside.detailLeft + inside.detailWidth == table.rowsRight(), "list and editor share the table area");
    check(inside.fieldLabelWidth(true, 18) > inside.fieldLabelWidth(false, 18)
              && inside.detailLeft + ui::ShapesLayout::pad + inside.fieldLabelWidth(true, 18) + 4 == inside.switchX(18)
              && inside.switchX(18) + 18 == inside.stepperX() + inside.stepperWidth(),
          "a switch row's label reaches the switch at the stepper's right end; a stepper row's stops at the stepper");
    {
        auto plain = ui::ShapesLayout::fit(table, 640, 360, false, 80, 0, 16, 0, false, false);
        auto noted = ui::ShapesLayout::fit(table, 640, 360, false, 80, 0, 16, 0, false, false, false, 46);
        check(noted.noticeTop == plain.theadTop && noted.theadTop == plain.theadTop + 46 && noted.rowsTop == plain.rowsTop + 46
              && noted.listVisible < plain.listVisible && noted.listVisible > 3 && noted.detailTop == plain.detailTop
              && plain.noticeHeight == 0, "a notice sits between the toolbar and the list and takes its room from the rows");
        auto dockedNoted = ui::ShapesLayout::fit(table, 640, 360, true, 8, 0, 16, 0, false, false, false, 46);
        check(dockedNoted.usable() && dockedNoted.rowsTop == ui::ShapesLayout::fit(table, 640, 360, true, 8, 0, 16, 0, false, false).rowsTop + 46,
              "docked, the list and the editor move down by the notice");
        auto shortTable = ui::SettingsTable::fit(480, 262, 20, 0);
        auto shortPlain = ui::ShapesLayout::fit(shortTable, 480, 262, true, 8, 0, 16, 0, false, false);
        auto shortNoted = ui::ShapesLayout::fit(shortTable, 480, 262, true, 8, 0, 16, 0, false, false, false, 46);
        check(shortPlain.usable() && shortNoted.usable() && shortNoted.noticeHeight == 0 && shortNoted.rowsTop == shortPlain.rowsTop,
              "docked and too short for both, the editor stays and the notice is left out");
    }
    for (bool docked : {false, true}) {
        auto const l = ui::ShapesLayout::fit(table, 640, 360, docked, 8, 0, 30, 4, false, false);
        auto const bar = l.fieldBar();
        using Zone = ui::ShapesLayout::Zone;
        check(l.fieldVisible < 30 && bar.scrolls() && bar.top == l.fieldsTop && bar.top + bar.track <= l.actionsY - 2
                  && l.stepperX() + l.stepperWidth() <= bar.x - ui::barReach && l.detailLeft + 1 + l.fieldRowWidth() < bar.x,
              "rows that do not fit the editor have a bar beside them, clear of their values");
        check(l.hit(bar.x, l.fieldsTop + 4).zone == Zone::None && l.hit(l.stepperX() + 20, l.fieldsTop + 4).zone == Zone::Field, "a press on it is no row's");
        auto const few = ui::ShapesLayout::fit(table, 640, 360, docked, 8, 0, 2, 0, false, false);
        check(!few.fieldBar().scrolls() && few.fieldRowWidth() == few.detailWidth - 2, "rows that fit have none");
        auto const tall = ui::ShapesLayout::fit(table, 640, 360, docked, 8, 0, 30, 0, false, false, false, 0, 68);
        check(tall.usable() && tall.fieldsTop - tall.previewY == 72, "a taller head moves the rows down");
    }
    auto many = ui::ShapesLayout::fit(table, 640, 360, false, 80, 0, 16, 0, false, false);
    for (bool docked : {false, true}) {
        auto pane = ui::ShapesLayout::fit(table, 640, 360, docked, 80, 0, 0, 0, false, false);
        auto plain = pane;
        pane.selecting = ui::bulkActions(ui::SelectionList::Shapes);
        auto p = pane.selectionPane(30);
        using Zone = ui::ShapesLayout::Zone;
        float buttonY = pane.actionsY + 4;
        check(pane.listVisible == plain.listVisible && pane.hit(pane.listLeft + 20, pane.rowsTop + 2).zone == Zone::ListRow,
              "the selection pane leaves the list as it is");
        check(pane.hit(pane.actionX(0) + 1, buttonY).zone == Zone::Bulk && pane.hit(pane.actionX(0) + 1, buttonY).index == 0
              && pane.hit(pane.deleteX() + 1, buttonY).index == 2 && plain.hit(plain.deleteX() + 1, buttonY).zone == Zone::Action
              && p.buttonX[2] == pane.deleteX() && p.buttonW[2] == ui::ShapesLayout::deleteWidth,
              "the selection pane's Delete is where the editor's Delete is");
        check(pane.hit(pane.detailLeft + 20, pane.nameY + 2).zone == Zone::None && pane.hit(pane.layerStepperX() + 1, pane.layerY() + 2).zone == Zone::None
              && pane.hit(pane.stepperX() + 1, pane.fieldsTop + 2).zone == Zone::None, "nothing of the editor takes clicks under the selection pane");
        check(p.y == pane.nameY && p.summaryY == pane.nameY + ui::ShapesLayout::rowHeight && p.linesTop == p.summaryY + p.lineHeight && p.fit.more > 0
              && p.linesTop + (p.fit.names + 1) * p.lineHeight <= pane.actionsY - 4, "the names stop above the buttons, the last line saying how many more");
    }
    float bar = many.listLeft + many.listWidth - 2;
    check(many.onScrollbar(bar, many.rowsTop + 1) && !many.onScrollbar(many.listLeft + 10, many.rowsTop + 1) && !inside.onScrollbar(bar, inside.rowsTop + 1)
          && many.scrollBar().scrolls() && many.scrollBar().range == 80 - many.listVisible && !inside.scrollBar().scrolls(),
          "the scrollbar takes presses only while rows overflow, and its bar spans every first row");
    check(inside.hit(inside.listLeft + 10, inside.listRowY(1) + 3).zone == ui::ShapesLayout::Zone::ListRow
        && inside.hit(inside.listLeft + 10, inside.listRowY(1) + 3).index == 1, "list rows are hit by index");
    auto field = inside.hit(inside.stepperX() + 2, inside.fieldY(2) + 3);
    check(field.zone == ui::ShapesLayout::Zone::Field && field.index == 2 && field.part == -1, "stepper decrease part");
    check(inside.hit(inside.stepperX() + inside.stepperWidth() - 2, inside.fieldY(2) + 3).part == 1, "stepper increase part");
    check(inside.hit(inside.detailLeft + 8, inside.fieldY(2) + 3).part == 2, "labels select without changing");
    for (int count : {4, 12}) {
        float size = inside.swatchSize(count);
        check(size >= 6 && inside.swatchX(count - 1, count) + size <= inside.stepperX() + inside.stepperWidth() + .01f,
              "every color swatch fits in the value column");
        bool each = true;
        for (int i = 0; i < count; ++i) each = each && inside.swatchAt(inside.swatchX(i, count) + size / 2, count) == i;
        check(each, "a click on a swatch picks that color");
    }
    check(inside.swatchAt(inside.stepperX() - 5, 12) == -1, "left of the swatches picks nothing");
    check(inside.hit(inside.closeX + 2, inside.top + 8).zone == ui::ShapesLayout::Zone::Close, "close button");
    check(inside.hit(inside.listLeft + 10, inside.toolbarTop + 6).zone == ui::ShapesLayout::Zone::NewShape, "new shape button");
    auto docked = ui::ShapesLayout::fit(table, 640, 360, true, 8, 0, 16, 0, true, false);
    check(docked.usable() && docked.left > 640 * .5f && docked.detailTop > docked.rowsTop, "docked panel sits right, list above editor");
    check(docked.hit(docked.drawAllX + 2, docked.drawAllY + 4).zone == ui::ShapesLayout::Zone::DrawAll,
        "docked draw-all switch moves to the toolbar");
    auto narrow = ui::ShapesLayout::fit(table, 480, 253, true, 8, 0, 16, 0, false, false, true);
    check(narrow.left + ui::ShapesLayout::pad + narrow.dockedTitleWidth() <= narrow.keysX,
        "a docked title stops before the key settings link");
    // Schematics fills the toolbar with its tabs: docked, the switch gets its own row
    // below the toolbar, clear of the tabs and above the column headings.
    auto tabs = ui::ShapesLayout::fit(table, 640, 360, true, 8, 0, 16, 0, false, false, true);
    check(tabs.usable() && tabs.drawAllY >= tabs.toolbarTop + ui::ShapesLayout::toolbarHeight
        && tabs.drawAllY + 12 <= tabs.theadTop, "docked draw-all switch below a full toolbar");
    check(tabs.hit(tabs.drawAllX + 2, tabs.drawAllY + 4).zone == ui::ShapesLayout::Zone::DrawAll
        && tabs.hit(tabs.drawAllX + 2, tabs.toolbarTop + 6).zone != ui::ShapesLayout::Zone::DrawAll,
        "the switch is hit in its own row, not in the toolbar");
    check(tabs.detailTop > tabs.rowsTop && tabs.rowsTop - docked.rowsTop == ui::ShapesLayout::toolbarHeight,
        "the list moves down by one toolbar row");
    // A short screen (1920x1012 at GUI scale 4 is 480x253): the docked list gives
    // up rows so the editor keeps some, and the header works even with none left.
    auto shortScreen = ui::ShapesLayout::fit(table, 480, 253, true, 8, 0, 13, 0, false, false, true);
    check(shortScreen.width > 0 && shortScreen.listVisible < ui::ShapesLayout::dockedListRows
        && shortScreen.listVisible >= 2 && shortScreen.fieldVisible >= 1, "a short docked panel shares its height");
    auto cramped = ui::ShapesLayout::fit(table, 480, 150, true, 8, 0, 13, 0, false, false, true);
    check(cramped.width > 0 && cramped.fieldVisible == 0, "a very short docked panel has no editor rows");
    check(cramped.hit(cramped.dockX + 2, cramped.top + 8).zone == ui::ShapesLayout::Zone::Dock
        && cramped.hit(cramped.closeX + 2, cramped.top + 8).zone == ui::ShapesLayout::Zone::Close,
        "it can still be undocked or closed");
    // Nothing else is drawn then (drawDockedTooShort), so nothing else answers.
    bool nothingElse = cramped.hit(cramped.keysX + 2, cramped.top + 8).zone == ui::ShapesLayout::Zone::None
        && cramped.hit(cramped.drawAllX + 2, cramped.drawAllY + 4).zone == ui::ShapesLayout::Zone::None
        && cramped.hit(cramped.listLeft + 10, cramped.rowsTop + 3).zone == ui::ShapesLayout::Zone::None
        && cramped.hit(cramped.deleteX() + 2, cramped.actionsY + 4).zone == ui::ShapesLayout::Zone::None
        && cramped.hit(cramped.left + 10, cramped.footerTop + 4).zone == ui::ShapesLayout::Zone::None
        && !cramped.onScrollbar(cramped.listLeft + cramped.listWidth - 2, cramped.rowsTop + 3);
    check(nothingElse, "a panel too short for its body answers only Close and Expand");
    // Whenever a layout is usable, its parts stack without overlapping: the list
    // above the detail pane, the preview above the fields, the fields above the
    // actions, the actions above the footer. The Check tab's 60-unit preview and
    // one text line also fit above the actions.
    int usableLayouts = 0;
    for (bool dockedView : {true, false})
        for (bool full : {false, true})
            for (bool draft : {false, true})
                for (float h : {150.f, 180.f, 200.f, 253.f, 300.f, 360.f, 480.f}) {
                    auto l = ui::ShapesLayout::fit(table, 480, h, dockedView, 12, 0, 13, 0, draft, false, full);
                    if (!l.usable()) continue;
                    ++usableLayouts;
                    bool listAbove = !dockedView || l.rowsTop + l.listVisible * ui::ShapesLayout::rowHeight <= l.detailTop;
                    bool stacked = listAbove && l.previewY + ui::ShapesLayout::previewSize <= l.fieldsTop
                        && l.fieldY(l.fieldFirst + l.fieldVisible) <= l.actionsY - 2
                        && l.actionsY + ui::ShapesLayout::actionsHeight <= l.footerTop
                        && l.actionsY - 6 >= l.previewY - 2 + 60 + 5 + 10;
                    check(stacked, std::format("usable layout stacks without overlap (docked={} full={} draft={} h={})",
                        dockedView, full, draft, h).c_str());
                }
    check(usableLayouts >= 40, "most of those sizes fit their body");
    check(docked.hit(docked.actionX(1) + 2, docked.actionsY + 4).zone == ui::ShapesLayout::Zone::Action
        && docked.hit(docked.actionX(1) + 2, docked.actionsY + 4).index == 1, "draft cancel action");
    auto picking = ui::ShapesLayout::fit(table, 640, 360, false, 0, 0, 4, 0, false, true);
    check(picking.hit(picking.detailLeft + 20, picking.fieldY(3) + 5).zone == ui::ShapesLayout::Zone::Pick
        && picking.hit(picking.detailLeft + 20, picking.fieldY(3) + 5).index == 3, "type picker rows");
}
