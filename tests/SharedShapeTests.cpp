#include "common/SharedShapes.h"
#include "overlay/ShapeDocument.h"
#include "overlay/SharedShapes.h"
#include "server/SharedBook.h"
#include "ui/ShapeEditor.h"
#include <limits>
#include <string>
void check(bool, char const*);
namespace {
using namespace lamium;
using common::SharedShape;
using common::SharedShapeType;
using Act = common::SharedAct;
using Request = common::SharedRequest<SharedShape>;
using Reply = common::SharedReply<SharedShape>;
constexpr std::uint64_t id(std::uint64_t n) { return common::sharedIdBit | n; }
overlay::ShapeDefinition sphere(double radius, std::string name = "Farm") {
    overlay::ShapeDefinition d;
    d.name = std::move(name);
    d.dimension = 1;
    d.color = overlay::ShapeColor::Pink;
    d.style = overlay::ShapeStyle::Line;
    d.geometry = overlay::ShapeSpec{overlay::Shape::Sphere, {10.5, 64.5, -3.5}, overlay::Snap::BlockCenter, radius};
    return d;
}
overlay::ShapeDefinition grid(int width, int depth) {
    overlay::ShapeDefinition d;
    d.name = "Grid";
    d.geometry = overlay::PlaneSpec{{-5, 70, 9}, width, depth, 2, overlay::Plane::XY};
    return d;
}

void wire() {
    bool same = true, kinds = true;
    for (int type = 0; type < static_cast<int>(ui::shape::types.size()); ++type) {
        auto const definition = ui::shape::withType(sphere(6), type, {1.5, 2.5, 3.5}, ui::shape::Reference::StandingBlock);
        auto const shape = overlay::sharedForm(definition);
        same = same && common::sound(shape) && overlay::sharedForm(overlay::shapeFrom(shape)) == shape
            && ui::shape::typeIndex(overlay::shapeFrom(shape)) == ui::shape::typeIndex(definition);
        Request const request{3, 0, {{Act::Add, id(static_cast<std::uint64_t>(type)), shape}}};
        kinds = kinds && common::decodeSharedRequest<SharedShape>(common::encode(request)) == request;
    }
    check(same, "every type goes to the server's form and back as it was");
    check(kinds, "and survives the wire");
    auto const made = overlay::shapeFrom(overlay::sharedForm(sphere(4)));
    check(made.name == "Farm" && made.dimension == 1 && made.color == overlay::ShapeColor::Pink && made.style == overlay::ShapeStyle::Line && !made.follow,
          "with its name, dimension, color and style");

    auto bad = [](auto change) {
        auto shape = overlay::sharedForm(sphere(4));
        change(shape);
        return !common::sound(shape) && !common::decodeSharedRequest<SharedShape>(common::encode(Request{1, 0, {{Act::Add, id(1), shape}}}));
    };
    check(bad([](auto& s) { s.radius = 513; }) && bad([](auto& s) { s.radius = std::numeric_limits<double>::quiet_NaN(); })
              && bad([](auto& s) { s.height = 0; }) && bad([](auto& s) { s.x = 4e7; }) && bad([](auto& s) { s.color = 4; })
              && bad([](auto& s) { s.style = 2; }) && bad([](auto& s) { s.type = SharedShapeType::Count; }) && bad([](auto& s) { s.axis = 3; })
              && bad([](auto& s) { s.name = " "; }) && bad([](auto& s) { s.dimension = -1; }),
          "one past the editor's limits, or with a value nobody knows, is refused");
    check(common::sound(overlay::sharedForm(grid(500, 500))) && !common::sound(overlay::sharedForm(grid(512, 512))), "a plane is bounded by its blocks");

    Reply full;
    auto longest = overlay::sharedForm(sphere(4, std::string(common::maxShapeName, 'n')));
    for (std::size_t i = 0; i < common::entriesPerMessage<SharedShape>; ++i)
        full.entries.push_back({id(i), common::SharedState::Here, longest, std::string(common::maxPlayerName, 'p'), 0});
    full.outcomes.assign(common::maxSharedOps, common::SharedOutcome::Done);
    auto const bytes = common::encode(full);
    check(bytes.size() <= common::maxMessage && common::decodeSharedReply<SharedShape>(bytes) == full, "the longest entries fit one message");
    check(common::sharedIdAt(1000, ~0ull) < common::sharedIdAt(1001, 0) && common::isSharedId(common::sharedIdAt(0, 0))
              && common::sharedIdAt(1798500000000ull, 5) > common::sharedIdAt(1767000000000ull, 5), "a later one's id is larger");
}
void book() {
    server::ShapeBook book;
    constexpr std::int64_t now = 1000 * common::secondsADay;
    bool added = true;
    for (std::size_t i = 0; i < SharedShape::most; ++i)
        added = added && book.apply({Act::Add, id(i), overlay::sharedForm(i % 2 ? sphere(i + .25) : grid(9, 5))}, "Alex", now).changed;
    check(added && book.apply({Act::Add, id(99), overlay::sharedForm(sphere(1))}, "Alex", now).outcome == common::SharedOutcome::Full,
          "the server keeps 32 shapes");
    book.apply({Act::Delete, id(3), {}}, "Sam", now);
    check(server::ShapeBook::decode(book.encode()) == book, "its file keeps them, and what was deleted");
    check(book.prune(now + 2 * common::secondsADay).empty(), "a shape is never temporary");
}
void drawn() {
    using overlay::SharedShapeSet;
    SharedShapeSet set;
    auto const small = overlay::sharedForm(sphere(3)), other = overlay::sharedForm(sphere(5));
    set.update({{id(1), small, "Sam"}, {id(2), other, "Alex"}}, {id(2)});
    check(set.entries().size() == 2 && set.find(id(1))->shape.lines.empty() && !set.find(id(2))->shape.definition.visible && set.find(id(1))->by == "Sam",
          "shapes from the server are listed before they are made, hidden as this player left them");
    check(set.makeOne(0) && set.makeOne(0) && !set.makeOne(0) && !set.find(id(1))->shape.lines.empty() && !set.find(id(2))->shape.lines.empty(),
          "they are made one at a time, each once");
    auto const revision = set.find(id(1))->shape.revision;
    set.update({{id(1), small, "Kim"}, {id(2), other, "Alex"}}, {});
    check(set.find(id(1))->shape.revision == revision && !set.makeOne(0) && set.find(id(2))->shape.definition.visible, "what did not change is not made again");
    auto painted = small;
    painted.color = 1;
    set.update({{id(1), painted, "Kim"}}, {});
    check(set.find(id(1))->shape.revision != revision && !set.makeOne(0) && !set.find(id(2)) && !set.find(id(1))->shape.lines.empty(),
          "a new color keeps the blocks; one no longer told is gone");
    set.edit(id(1), sphere(8), 0);
    check(!set.makeOne(0) && std::get<overlay::ShapeSpec>(set.find(id(1))->shape.definition.geometry).radius == 8, "the player's own change is made at once");
    set.update({{id(1), overlay::sharedForm(sphere(8)), "Kim"}}, {});
    check(!set.makeOne(0), "and the server's answer changes nothing");

    size_t const full = overlay::ShapeCollection::defaultLines;
    set.update({{id(1), overlay::sharedForm(sphere(9)), "Kim"}}, {});
    check(set.makeOne(full - 10) && set.find(id(1))->tooLarge && set.find(id(1))->shape.lines.empty() && !set.makeOne(full - 10),
          "one that does not fit beside one's own is listed, not drawn, and not tried again");
    bool threw = false;
    try { set.edit(id(1), sphere(10), full - 10); } catch (std::exception const&) { threw = true; }
    check(threw && std::get<overlay::ShapeSpec>(set.find(id(1))->shape.definition.geometry).radius == 9, "nor may it be changed into another that does not");
    check(set.makeOne(0) && !set.find(id(1))->tooLarge, "with more room it is made");
    check(overlay::roughFootprint(sphere(4)) == overlay::ShapeFootprint{6, -8, 15, 1}, "one not made has its rough place on the maps");
}
void file() {
    std::vector<overlay::ShapeDefinition> const own{sphere(3), grid(4, 4)};
    auto const back = overlay::decodeShapeFile(overlay::encodeShapes(own, {id(4), id(9)}));
    check(back.shapes.size() == 2 && back.hiddenShared == std::vector<std::uint64_t>{id(4), id(9)}, "the shared ones a player hides are kept in their file");
    check(overlay::decodeShapes(overlay::encodeShapes(own, {id(4)})).size() == 2 && overlay::decodeShapeFile(overlay::encodeShapes(own)).hiddenShared.empty(),
          "beside their own, which read as before");
}
void glyphs() {
    bool outside = true, edged = true;
    for (int type = 0; type < static_cast<int>(ui::shape::typeGlyphs.size()); ++type) {
        auto const pattern = ui::shape::typeGlyphs[static_cast<size_t>(type)];
        int rings[3]{};
        for (auto const& run : ui::shape::glyphGlow(type))
            for (int x = run.x; x < run.x + run.width; ++x) {
                ++rings[run.ring];
                bool const within = x >= 0 && run.y >= 0 && x < 10 && run.y < 10;
                outside = outside && !(within && pattern[static_cast<size_t>(run.y / 2 * 5 + x / 2)] == '#');
            }
        edged = edged && rings[0] > 0 && rings[1] > 0 && rings[2] >= rings[1];
    }
    check(outside && edged, "a shared type's glyph has its edge and two rings around it, over none of its own dots");
    auto const ring = ui::shape::glyphGlow(0); // A circle encloses its middle
    check(std::none_of(ring.begin(), ring.end(), [](auto const& run) { return run.y == 5 && run.x < 5 && run.x + run.width > 5; }), "what it encloses stays empty");
}
}
void sharedShapeTests() {
    wire();
    book();
    drawn();
    file();
    glyphs();
}
