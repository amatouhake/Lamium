#include "overlay/ShapeSession.h"
#include "app/Runtime.h"
#include "features/information/ServerSupport.h"
#include "features/map/WaypointSession.h"
#include "features/sharing/SharedLink.h"
#include "features/visuals/BlockHighlightHooks.h"
#include "overlay/ShapeDrawing.h"
#include "overlay/ShapeWorkspace.h"
#include <atomic>
#include <map>
#include <mutex>

namespace lamium::overlay::shapes {
namespace {
std::mutex shapeMutex;
ShapeWorkspace shapeWorkspace;
auto const& shapeCollection = shapeWorkspace.collection();
// The joined world the shapes were loaded for (map::waypoints::place().world, L-356): a local world's
// Lamium folder or a server's file in the config folder, as the waypoints and placements.
unsigned shapeWorld = 0;
// World exit (or a reload of the shapes) asks the next frame to release the uploaded meshes.
std::atomic<bool> releaseMeshes{false};
// The latest feet block per dimension, under shapeMutex (L-311): a following
// shape stays where the player left its dimension.
std::map<int, Cell> followFeet;
// A shape being created is previewed as lines and never persisted.
ShapeCollection draftCollection(1);
// The server's, as of the link's revision, under shapeMutex.
SharedShapeSet sharedSet;
std::uint64_t sharedRevision = 0;
bool sharedStale = true;
sharing::Moves moves;
std::optional<std::string_view> sharedProblem;
auto& link = sharing::shapes;
using End = sharing::SharedEnd;
using Act = common::SharedAct;

// Loads the shapes of the joined world when it changed (a join, other server data chosen, a merge).
// Without a file the shapes are kept for the session only.
void followWorld() {
    auto place = map::waypoints::place();
    if (place.world == shapeWorld) return;
    shapeWorld = place.world;
    shapeWorkspace.leave();
    sharedStale = true; // The hidden ones are the file's.
    releaseMeshes = true; // Reloaded shapes get new ids; the old ids' meshes go.
    if (!place.active || !place.shapeFile) return;
    try { shapeWorkspace.enter(*place.shapeFile); }
    catch (std::exception const& error) {
        try { Runtime::instance().self().getLogger().error("Shape workspace load failed: {}", error.what()); } catch (...) {}
    } catch (...) {}
}
// The caller holds shapeMutex, here and in the next two.
void refresh() {
    followWorld();
    auto const revision = link.revision();
    if (!sharedStale && revision == sharedRevision) return;
    sharedStale = false;
    sharedRevision = revision;
    std::vector<SharedShapeSet::Told> told;
    for (auto& item : link.items())
        if (!item.deleted) told.push_back({item.id, std::move(item.thing), std::move(item.by)});
    auto const& hidden = shapeWorkspace.hiddenShared();
    sharedSet.update(told, {hidden.begin(), hidden.end()});
}
void showShared(std::vector<ShapeId> const& ids, bool visible) {
    auto hidden = shapeWorkspace.hiddenShared();
    for (auto id : ids) {
        std::erase(hidden, id);
        if (!visible && sharedSet.find(id)) hidden.push_back(id);
    }
    if (hidden == shapeWorkspace.hiddenShared()) return;
    shapeWorkspace.setHiddenShared(std::move(hidden));
    sharedStale = true;
}
void editShared(ShapeId id, ShapeDefinition definition) {
    auto const* at = sharedSet.find(id);
    if (!at) return;
    if (definition.visible != at->shape.definition.visible) showShared({id}, definition.visible);
    auto form = sharedForm(definition);
    if (form == sharedForm(at->shape.definition)) return;
    if (!common::sound(form)) throw std::invalid_argument("Shape past what may be shared");
    sharedSet.edit(id, std::move(definition), shapeCollection.lineCount());
    link.queue({Act::Edit, id, std::move(form)});
}
Sides sidesNow() {
    auto const settings = Runtime::instance().snapshot();
    return {link.seeing() == information::Support::Works, settings->overlays.shapesShared, settings->overlays.shapesMine};
}
std::pair<std::vector<ShapeId>, std::vector<ShapeId>> parted(std::vector<ShapeId> const& ids) {
    std::pair<std::vector<ShapeId>, std::vector<ShapeId>> out; // Shared, own
    for (auto id : ids) (isShared(id) ? out.first : out.second).push_back(id);
    return out;
}
}
// ---- For the renderer ----
bool any() {
    std::lock_guard lock(shapeMutex);
    refresh();
    return !shapeCollection.entries().empty() || !draftCollection.entries().empty() || !sharedSet.entries().empty();
}
bool takeReload() { return releaseMeshes.exchange(false); }
void draw(int dimension, Cell feet, std::function<void(ShapeId, ManagedShape const&)> const& drawOne) {
    std::lock_guard lock(shapeMutex);
    followFeet[dimension] = feet;
    auto const sides = sidesNow();
    if (!sides.split || sides.mineShown) shapeCollection.forVisible(dimension, drawOne);
    if (sides.split && sides.sharedShown)
        for (auto const& [id, at] : sharedSet.entries())
            if (at.shape.definition.visible && at.shape.definition.dimension == dimension && !at.shape.faces.empty()) drawOne(id, at.shape);
    draftCollection.forVisible(dimension, [&](ShapeId, ManagedShape const& shape) { drawOne(draftKey, shape); });
}
size_t count() {
    std::lock_guard lock(shapeMutex);
    return shapeCollection.entries().size() + sharedSet.entries().size() + draftCollection.entries().size();
}
bool held(ShapeId id) {
    std::lock_guard lock(shapeMutex);
    return id == draftKey ? !draftCollection.entries().empty() : isShared(id) ? sharedSet.find(id) != nullptr : shapeCollection.find(id) != nullptr;
}
// ---- For the rest of the client ----
std::vector<Summary> list() {
    std::lock_guard lock(shapeMutex);
    refresh();
    std::vector<Summary> result;
    result.reserve(shapeCollection.entries().size() + sharedSet.entries().size());
    for (auto const& [id, shape] : shapeCollection.entries()) result.push_back({id, shape.definition});
    for (auto const& [id, at] : sharedSet.entries()) result.push_back({id, at.shape.definition, at.by, at.tooLarge});
    return result;
}
std::optional<ShapeDefinition> find(ShapeId id) {
    std::lock_guard lock(shapeMutex);
    refresh();
    if (isShared(id)) {
        auto const* at = sharedSet.find(id);
        return at ? std::optional(at->shape.definition) : std::nullopt;
    }
    auto shape = shapeCollection.find(id);
    return shape ? std::optional(shape->definition) : std::nullopt;
}
ShapeId add(ShapeDefinition definition) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    return shapeWorkspace.change([&](auto& values) { return values.add(std::move(definition)); });
}
void edit(ShapeId id, ShapeDefinition definition) {
    std::lock_guard lock(shapeMutex);
    refresh();
    if (isShared(id)) return editShared(id, std::move(definition));
    shapeWorkspace.change([&](auto& values) { values.edit(id, std::move(definition)); });
}
void setVisible(ShapeId id, bool visible) { setVisible(std::vector{id}, visible); }
void rename(ShapeId id, std::string name) {
    std::lock_guard lock(shapeMutex);
    refresh();
    if (isShared(id)) {
        auto const* at = sharedSet.find(id);
        if (!at) return;
        auto definition = at->shape.definition;
        definition.name = std::move(name);
        if (!common::plainText(definition.name) || definition.name.size() > common::maxShapeName
            || definition.name.find_first_not_of(' ') == std::string::npos) throw std::invalid_argument("Shape name must contain visible text");
        return editShared(id, std::move(definition));
    }
    shapeWorkspace.change([&](auto& values) { values.rename(id,std::move(name)); });
}
void remove(ShapeId id) { remove(std::vector{id}); }
void setVisible(std::vector<ShapeId> const& ids, bool visible) {
    std::lock_guard lock(shapeMutex);
    refresh();
    auto const [shared, own] = parted(ids);
    if (!shared.empty()) showShared(shared, visible);
    if (own.empty()) return;
    shapeWorkspace.change([&](auto& values) {
        for (auto id : own) if (values.find(id)) values.setVisible(id, visible);
    });
}
void remove(std::vector<ShapeId> const& ids) {
    std::lock_guard lock(shapeMutex);
    refresh();
    auto const [shared, own] = parted(ids);
    if (!own.empty()) shapeWorkspace.change([&](auto& values) { for (auto id : own) values.remove(id); });
    for (auto id : shared) if (sharedSet.find(id)) link.queue({Act::Delete, id, {}});
}
std::optional<Cell> lastFeet(int dimension) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    auto found = followFeet.find(dimension);
    return found == followFeet.end() ? std::nullopt : std::optional(found->second);
}
std::vector<Footprint> footprints(int dimension) {
    std::lock_guard lock(shapeMutex);
    refresh();
    // Boxes by shape and the revision they were computed for.
    static std::map<ShapeId, std::pair<uint64_t, std::optional<ShapeFootprint>>> cache;
    std::erase_if(cache, [](auto const& entry) { return !shapeCollection.find(entry.first) && !sharedSet.find(entry.first); });
    auto const sides = sidesNow();
    std::vector<Footprint> result;
    auto const take = [&](ShapeId id, ManagedShape const& shape, std::string const& by) {
        if (shape.definition.dimension != dimension) return;
        auto& cached = cache[id];
        if (cached.first != shape.revision || !cached.first) cached = {shape.revision, shapeFootprint(shape)};
        if (!cached.second && !isShared(id)) return;
        auto area = cached.second ? *cached.second : roughFootprint(shape.definition);
        if (auto feet = followFeet.find(dimension); shape.definition.follow && feet != followFeet.end()) {
            auto const shift = followShift(shape.definition, feet->second);
            area = {area.x0 + shift.x, area.z0 + shift.z, area.x1 + shift.x, area.z1 + shift.z};
        }
        result.push_back({id, shape.definition.name, shape.definition.color, shape.definition.visible, area,
                          roundFromAbove(shape.definition), sides.shown(id), by});
    };
    for (auto const& [id, shape] : shapeCollection.entries()) take(id, shape, {});
    for (auto const& [id, at] : sharedSet.entries()) take(id, at.shape, at.by);
    return result;
}
void setDraft(std::optional<ShapeDefinition> definition) {
    std::lock_guard lock(shapeMutex);
    followWorld();
    draftCollection.clear();
    if (definition) draftCollection.add(std::move(*definition));
}
void clear() {
    std::lock_guard lock(shapeMutex);
    draftCollection.clear();
    releaseMeshes = true;
    visuals::highlight::clearMarks();
    followFeet.clear();
    shapeWorkspace.leave();
    sharedSet.clear();
    sharedStale = true;
    moves.clear();
    sharedProblem.reset();
}
Storage storage() {
    std::lock_guard lock(shapeMutex);
    followWorld();
    return shapeWorkspace.failedToLoad() ? Storage::LoadFailed
        : shapeWorkspace.persistent() ? Storage::Saved : Storage::Session;
}
// ---- Shared shapes ----
Sides sides() { return sidesNow(); }
void sharedFrame() {
    link.frame();
    auto const ended = link.takeEnded();
    std::lock_guard lock(shapeMutex);
    refresh();
    for (auto const& [op, end] : ended) {
        if (op.act == Act::Add)
            if (auto const own = moves.end(op.id, end == End::Done); own && end == End::Done)
                if (auto const* shape = shapeCollection.find(*own)) {
                    // Changed while it was on its way.
                    if (auto form = sharedForm(shape->definition); form != op.thing && common::sound(form)) link.queue({Act::Edit, op.id, std::move(form)});
                    try {
                        if (!shape->definition.visible) showShared({op.id}, false);
                        shapeWorkspace.change([&](auto& values) { values.remove(*own); });
                    } catch (std::exception const&) { sharedProblem = "shape.saveError"; }
                }
        switch (end) {
        case End::Done: break;
        case End::NotAllowed: sharedProblem = "shape.shareNotAllowed"; break;
        case End::Gone: case End::NoFile: sharedProblem = "shape.shareGone"; break;
        case End::Full: sharedProblem = "shape.shareFull"; break;
        case End::NoAnswer: sharedProblem = "shape.shareNoAnswer"; break;
        }
    }
    // Ids of what is gone for good need no remembering.
    if (!ended.empty() && link.complete() && !shapeWorkspace.hiddenShared().empty()) {
        auto hidden = shapeWorkspace.hiddenShared();
        std::unordered_set<ShapeId> known;
        for (auto const& item : link.items()) known.insert(item.id);
        if (std::erase_if(hidden, [&](ShapeId id) { return !known.contains(id); }))
            try { shapeWorkspace.setHiddenShared(std::move(hidden)); } catch (std::exception const&) {} // Tried again after the next change.
    }
    refresh();
    sharedSet.makeOne(shapeCollection.lineCount());
}
std::string_view cannotShare() { return information::unusableReason(link.changing()); }
bool canShare() { return link.changing() == information::Support::Works; }
bool share(ShapeId id) {
    std::lock_guard lock(shapeMutex);
    refresh();
    auto const* shape = shapeCollection.find(id);
    if (!shape || shape->definition.follow || !canShare()) return false;
    if (moves.underWay(id)) return true;
    auto form = sharedForm(shape->definition);
    if (!common::sound(form)) return false;
    auto const as = sharing::newId();
    moves.begin(id, as);
    link.queue({Act::Add, as, std::move(form)});
    return true;
}
std::optional<ShapeId> movedTo(ShapeId id) {
    std::lock_guard lock(shapeMutex);
    return moves.to(id);
}
ShapeId copyToMine(ShapeId id) {
    auto definition = find(id);
    if (!definition) throw std::invalid_argument("No such shape");
    return add(std::move(*definition));
}
std::vector<DeletedShape> recentlyDeleted() {
    auto items = link.items();
    std::erase_if(items, [](auto const& item) { return !item.deleted; });
    std::ranges::stable_sort(items, [](auto const& a, auto const& b) { return a.deletedAt > b.deletedAt; });
    std::vector<DeletedShape> out;
    auto const now = std::chrono::steady_clock::now();
    for (auto const& item : items)
        if (int const days = sharing::daysSince(item.deletedAt, now); days < static_cast<int>(common::daysDeletedKept))
            out.push_back({item.id, shapeFrom(item.thing), item.by, days});
    return out;
}
void restore(ShapeId id) { link.queue({Act::Restore, id, {}}); }
std::string_view cannotDeleteForGood() { return information::unusableReason(link.forgetting()); }
bool canDeleteForGood() { return link.forgetting() == information::Support::Works; }
void deleteForGood(ShapeId id) { link.queue({Act::Forget, id, {}}); }
std::optional<std::string_view> takeSharedProblem() {
    std::lock_guard lock(shapeMutex);
    return std::exchange(sharedProblem, std::nullopt);
}
}
