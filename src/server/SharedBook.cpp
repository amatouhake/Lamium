#include "server/SharedBook.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace lamium::server {
using common::SharedAct;
using common::SharedOutcome;
namespace {
constexpr std::int64_t keptFor = std::int64_t{common::daysDeletedKept} * common::secondsADay;

using Json = nlohmann::ordered_json;
int whole(Json const& entry, char const* key) {
    auto const value = entry.at(key).get<std::int64_t>();
    if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) throw std::out_of_range(key);
    return static_cast<int>(value);
}
template <std::size_t N>
std::uint8_t named(Json const& entry, char const* key, std::array<std::string_view, N> const& names) {
    auto const found = std::ranges::find(names, entry.at(key).get<std::string>());
    if (found == names.end()) throw std::invalid_argument(key);
    return static_cast<std::uint8_t>(found - names.begin());
}
// What each kind's file holds beside who and when.
constexpr char const* listName(common::Kind<common::SharedWaypoint>) { return "waypoints"; }
void write(Json& entry, common::SharedWaypoint const& w) {
    entry["name"] = w.name;
    entry["color"] = w.color;
    entry["x"] = w.x;
    entry["y"] = w.y;
    entry["z"] = w.z;
    entry["dimension"] = w.dimension;
    if (w.death) entry["death"] = true;
}
void read(Json const& entry, common::SharedWaypoint& w) {
    w.name = entry.at("name").get<std::string>();
    w.color = static_cast<std::uint8_t>(std::clamp(whole(entry, "color"), 0, common::waypointColorCount - 1));
    w.x = whole(entry, "x");
    w.y = whole(entry, "y");
    w.z = whole(entry, "z");
    w.dimension = whole(entry, "dimension");
    w.death = entry.value("death", false);
    w.temporary = entry.value("temporarySince", std::int64_t{0}) > 0;
}
// The names of the shapes' own file (ShapeDocument.cpp).
constexpr std::array<std::string_view, 10> types{"circle", "cylinder", "sphere", "box", "cone", "frustum", "pyramid", "ellipsoid", "dome", "plane"};
constexpr std::array<std::string_view, 3> snaps{"block_center", "block_corner", "off"}, axes{"y", "x", "z"}, planes{"xz", "xy", "yz"};
constexpr std::array<std::string_view, 2> styles{"face", "line"};
constexpr std::array<std::string_view, 4> colors{"cyan", "yellow", "pink", "white"};
constexpr char const* listName(common::Kind<common::SharedShape>) { return "shapes"; }
void write(Json& entry, common::SharedShape const& s) {
    entry["name"] = s.name;
    entry["type"] = types.at(static_cast<std::size_t>(s.type));
    entry["dimension"] = s.dimension;
    entry["color"] = colors.at(s.color);
    entry["style"] = styles.at(s.style);
    entry["x"] = s.x;
    entry["y"] = s.y;
    entry["z"] = s.z;
    if (s.type == common::SharedShapeType::Plane) {
        entry["plane"] = planes.at(s.axis);
        entry["width"] = s.width;
        entry["depth"] = s.depth;
        entry["spacing"] = s.spacing;
        return;
    }
    entry["axis"] = axes.at(s.axis);
    entry["snap"] = snaps.at(s.snap);
    entry["radius"] = s.radius;
    entry["height"] = s.height;
    entry["topRadius"] = s.topRadius;
    entry["heightRadius"] = s.heightRadius;
    if (s.upperHalf) entry["upperHalf"] = true;
}
void read(Json const& entry, common::SharedShape& s) {
    s.name = entry.at("name").get<std::string>();
    s.type = static_cast<common::SharedShapeType>(named(entry, "type", types));
    s.dimension = whole(entry, "dimension");
    s.color = named(entry, "color", colors);
    s.style = named(entry, "style", styles);
    s.x = entry.at("x").get<double>();
    s.y = entry.at("y").get<double>();
    s.z = entry.at("z").get<double>();
    if (s.type == common::SharedShapeType::Plane) {
        s.axis = named(entry, "plane", planes);
        s.width = whole(entry, "width");
        s.depth = whole(entry, "depth");
        s.spacing = whole(entry, "spacing");
        return;
    }
    s.axis = named(entry, "axis", axes);
    s.snap = named(entry, "snap", snaps);
    s.radius = entry.at("radius").get<double>();
    s.height = whole(entry, "height");
    s.topRadius = entry.at("topRadius").get<double>();
    s.heightRadius = entry.at("heightRadius").get<double>();
    s.upperHalf = entry.value("upperHalf", false);
}
constexpr std::array<std::string_view, 3> mirrors{"none", "x", "z"};
constexpr char const* listName(common::Kind<common::SharedSchematic>) { return "schematics"; }
void write(Json& entry, common::SharedSchematic const& s) {
    entry["name"] = s.name;
    entry["file"] = common::hexName(s.file);
    entry["fileName"] = s.fileName;
    entry["bytes"] = s.bytes;
    entry["dimension"] = s.dimension;
    entry["x"] = s.x;
    entry["y"] = s.y;
    entry["z"] = s.z;
    entry["rotation"] = s.rotation;
    entry["mirror"] = mirrors.at(s.mirror);
    entry["size"] = {s.sizeX, s.sizeY, s.sizeZ};
}
void read(Json const& entry, common::SharedSchematic& s) {
    s.name = entry.at("name").get<std::string>();
    s.file = common::nameFromHex(entry.at("file").get<std::string>()).value_or(std::string{});
    s.fileName = entry.at("fileName").get<std::string>();
    s.bytes = static_cast<std::uint32_t>(std::max(whole(entry, "bytes"), 0));
    s.dimension = whole(entry, "dimension");
    s.x = whole(entry, "x");
    s.y = whole(entry, "y");
    s.z = whole(entry, "z");
    s.rotation = static_cast<std::uint8_t>(whole(entry, "rotation") & 3);
    s.mirror = named(entry, "mirror", mirrors);
    auto const size = entry.at("size").get<std::array<int, 3>>();
    s.sizeX = size[0];
    s.sizeY = size[1];
    s.sizeZ = size[2];
}
}
template <class Thing>
std::size_t SharedBook<Thing>::here() const {
    return static_cast<std::size_t>(std::count_if(kept.begin(), kept.end(), [](auto const& e) { return !e.second.deletedAt; }));
}
template <class Thing>
void SharedBook<Thing>::dropOldestDeleted() {
    if (kept.size() - here() <= Thing::mostDeleted) return;
    auto oldest = kept.end();
    for (auto it = kept.begin(); it != kept.end(); ++it)
        if (it->second.deletedAt && (oldest == kept.end() || it->second.deletedAt < oldest->second.deletedAt)) oldest = it;
    if (oldest != kept.end()) kept.erase(oldest);
}
template <class Thing>
typename SharedBook<Thing>::Result SharedBook<Thing>::apply(common::SharedOp<Thing> const& op, std::string const& by, std::int64_t now) {
    auto const found = kept.find(op.id);
    bool const known = found != kept.end(), deleted = known && found->second.deletedAt != 0;
    auto const since = [&](Thing const& w) { return isTemporary(w) ? std::max<std::int64_t>(now, 1) : 0; };
    auto const full = [&] { return here() >= Thing::most; };
    switch (op.act) {
    case SharedAct::Add:
        if (known) return {};
        if (full()) return {SharedOutcome::Full};
        kept.emplace(op.id, Kept{op.thing, by, 0, since(op.thing)});
        return {SharedOutcome::Done, true};
    case SharedAct::Edit: {
        if (!known || deleted) return {SharedOutcome::Gone};
        auto changed = op.thing;
        keepFixed(changed, found->second.thing);
        if (changed == found->second.thing) return {};
        if (isTemporary(changed) != isTemporary(found->second.thing)) found->second.temporarySince = since(changed);
        found->second.thing = std::move(changed);
        found->second.by = by;
        return {SharedOutcome::Done, true};
    }
    case SharedAct::Delete:
        if (!known) return {SharedOutcome::Gone};
        if (deleted) return {};
        found->second.by = by;
        found->second.deletedAt = std::max<std::int64_t>(now, 1);
        dropOldestDeleted();
        return {SharedOutcome::Done, true};
    case SharedAct::Restore:
        if (!known) return {SharedOutcome::Gone};
        if (!deleted) return {};
        if (full()) return {SharedOutcome::Full};
        found->second.by = by;
        found->second.deletedAt = 0;
        found->second.temporarySince = since(found->second.thing); // Its day starts again, or it would go at once.
        return {SharedOutcome::Done, true};
    case SharedAct::Forget:
        if (!known) return {};
        if (!deleted) return {SharedOutcome::Gone}; // Put back by someone else meanwhile: it stays.
        kept.erase(found);
        return {SharedOutcome::Done, true};
    default: return {SharedOutcome::NotAllowed};
    }
}
template <class Thing>
std::vector<std::uint64_t> SharedBook<Thing>::prune(std::int64_t now) {
    std::vector<std::uint64_t> gone;
    std::erase_if(kept, [&](auto const& e) {
        auto const& at = e.second;
        bool const over = at.deletedAt ? now - at.deletedAt >= keptFor
                                       : isTemporary(at.thing) && now - at.temporarySince >= std::int64_t{common::temporaryKept};
        if (over) gone.push_back(e.first);
        return over;
    });
    return gone;
}
template <class Thing>
common::SharedEntry<Thing> SharedBook<Thing>::entry(std::uint64_t id, std::int64_t now) const {
    common::SharedEntry<Thing> out;
    out.id = id;
    auto const found = kept.find(id);
    if (found == kept.end()) {
        out.state = common::SharedState::Gone;
        return out;
    }
    auto const& at = found->second;
    out.state = at.deletedAt ? common::SharedState::Deleted : common::SharedState::Here;
    out.thing = at.thing;
    out.by = at.by;
    // A clock set back since then reads as deleted just now.
    if (at.deletedAt) out.deletedAgo = static_cast<std::uint32_t>(std::clamp<std::int64_t>(now - at.deletedAt, 0, keptFor));
    return out;
}
template <class Thing>
std::vector<common::SharedEntry<Thing>> SharedBook<Thing>::page(std::uint64_t after, std::int64_t now, bool& more) const {
    std::vector<common::SharedEntry<Thing>> out;
    auto it = kept.upper_bound(after);
    for (; it != kept.end() && out.size() < common::entriesPerMessage<Thing>; ++it) out.push_back(entry(it->first, now));
    more = it != kept.end();
    return out;
}

template <class Thing>
std::string SharedBook<Thing>::encode() const {
    auto list = Json::array();
    for (auto const& [id, at] : kept) {
        Json entry{{"id", id}};
        write(entry, at.thing);
        if (isTemporary(at.thing)) entry["temporarySince"] = at.temporarySince;
        entry["by"] = at.by;
        if (at.deletedAt) entry["deletedAt"] = at.deletedAt;
        list.push_back(std::move(entry));
    }
    return Json{{"version", 1}, {listName(common::Kind<Thing>{}), std::move(list)}}.dump(1);
}
template <class Thing>
SharedBook<Thing> SharedBook<Thing>::decode(std::string_view text) {
    auto const root = Json::parse(text);
    auto const* list = listName(common::Kind<Thing>{});
    if (!root.is_object() || root.value("version", 0) != 1 || !root.contains(list) || !root.at(list).is_array())
        throw std::invalid_argument(std::string("not a list of shared ") + list + " this version knows");
    SharedBook book;
    for (auto const& entry : root.at(list)) {
        try {
            Kept at;
            auto const id = entry.at("id").template get<std::uint64_t>();
            read(entry, at.thing);
            if (isTemporary(at.thing)) at.temporarySince = entry.value("temporarySince", std::int64_t{0});
            at.by = common::plainPart(entry.value("by", std::string{}), common::maxPlayerName);
            at.deletedAt = std::max<std::int64_t>(entry.value("deletedAt", std::int64_t{0}), 0);
            if (!common::isSharedId(id) || !sound(at.thing)) continue;
            if (!at.deletedAt && book.here() >= Thing::most) continue;
            book.kept.emplace(id, std::move(at));
        } catch (std::exception const&) {} // One entry edited by hand must not lose the rest.
    }
    return book;
}
template class SharedBook<common::SharedWaypoint>;
template class SharedBook<common::SharedShape>;
template class SharedBook<common::SharedSchematic>;
}
