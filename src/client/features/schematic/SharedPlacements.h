#pragma once
#include "common/SharedSchematics.h"
#include "features/schematic/PlacementStore.h"
#include <functional>

namespace lamium::schematic {
// The placements the server keeps for everyone (docs/SHARED-SCHEMATICS.md) in
// one list with the player's own, which come first, so their places in it do
// not depend on the server. Pure; SchematicSession.cpp keeps the two in step.
using SharedOp = common::SharedOp<common::SharedSchematic>;
inline bool isShared(SavedPlacement const& p) { return p.shared.has_value(); }
// What stands as the file of a shared one. No path of the schematics folder has a colon.
inline constexpr std::string_view sharedFilePrefix = ":shared/";
inline std::string sharedFilePath(std::string_view contentName) { return std::string(sharedFilePrefix) + common::hexName(contentName); }
inline std::optional<std::string> sharedFileOf(std::string_view path) {
    return path.starts_with(sharedFilePrefix) ? common::nameFromHex(path.substr(sharedFilePrefix.size())) : std::nullopt;
}
// The size to work with: the read file's, or what the server says while it is not here.
inline std::optional<Size> knownSize(SavedPlacement const& p, Structure const* structure) {
    return structure ? std::optional(structure->size) : p.shared ? std::optional(p.shared->size) : std::nullopt;
}
inline common::SharedSchematic sharedForm(SavedPlacement const& p, SharedInfo const& info) {
    common::SharedSchematic out;
    out.name = common::plainPart(p.name, common::maxSchematicName);
    if (out.name.find_first_not_of(' ') == std::string::npos) out.name = "?";
    out.file = info.file;
    out.fileName = info.fileName;
    out.bytes = info.bytes;
    out.dimension = p.dimension;
    out.x = p.placement.origin.x;
    out.y = p.placement.origin.y;
    out.z = p.placement.origin.z;
    out.rotation = static_cast<std::uint8_t>(quarterTurns(p.placement.rotation));
    out.mirror = static_cast<std::uint8_t>(p.placement.mirror);
    out.sizeX = info.size.x;
    out.sizeY = info.size.y;
    out.sizeZ = info.size.z;
    return out;
}
template <class To, class From>
void takeView(To& to, From const& from) {
    to.visible = from.visible;
    to.countExtras = from.countExtras;
    to.entities = from.entities;
    to.layers = from.layers;
    to.ignored = from.ignored;
}
inline SavedPlacement placementFrom(std::uint64_t id, common::SharedSchematic const& s, std::string by) {
    SavedPlacement out;
    out.id = id;
    out.name = s.name;
    out.file = sharedFilePath(s.file);
    out.dimension = s.dimension;
    out.placement = {{s.x, s.y, s.z}, s.rotation, static_cast<Mirror>(s.mirror)};
    out.shared = SharedInfo{std::move(by), s.file, s.fileName, s.bytes, {s.sizeX, s.sizeY, s.sizeZ}};
    return out;
}
inline void keepView(std::vector<SharedView>& views, std::uint64_t id, SavedPlacement const& p) {
    auto at = std::find_if(views.begin(), views.end(), [&](SharedView const& v) { return v.id == id; });
    if (at == views.end()) at = views.insert(views.end(), SharedView{.id = id});
    takeView(*at, p);
}
// The player's own with `shared` after them, each as this player sees it.
inline PlacementSet merged(PlacementSet const& own, std::vector<SavedPlacement> shared) {
    PlacementSet out;
    out.placements = own.placements;
    out.selected = own.selected;
    for (auto& p : shared) {
        for (auto const& view : own.sharedViews) if (view.id == p.id) takeView(p, view);
        if (own.selectedShared == p.id) out.selected = static_cast<int>(out.placements.size());
        out.placements.push_back(std::move(p));
    }
    return out;
}
struct SplitChange {
    PlacementSet own;          // To be saved
    std::vector<SharedOp> ops; // To be asked of the server
};
// What a change of the whole list means for each side. `held`: its place is locked, so it stays where it was.
inline SplitChange splitChange(PlacementSet const& own, PlacementSet const& before, PlacementSet after,
                               std::function<bool(std::uint64_t)> const& held) {
    SplitChange out;
    out.own.sharedViews = own.sharedViews;
    out.own.selected = own.selected;
    out.own.selectedShared = own.selectedShared;
    auto const find = [](PlacementSet const& set, std::uint64_t id) -> SavedPlacement const* {
        for (auto const& p : set.placements) if (id && p.id == id) return &p;
        return nullptr;
    };
    auto const selectedOf = [](PlacementSet const& set) -> std::uint64_t {
        return set.selected >= 0 && set.selected < static_cast<int>(set.placements.size()) ? set.placements[static_cast<size_t>(set.selected)].id : 0;
    };
    bool const chosenAnew = after.selected != before.selected || selectedOf(after) != selectedOf(before);
    if (chosenAnew) {
        out.own.selected = -1;
        out.own.selectedShared = 0;
    }
    using Act = common::SharedAct;
    for (auto const& p : before.placements)
        if (isShared(p) && !find(after, p.id)) out.ops.push_back({Act::Delete, p.id, {}});
    for (size_t i = 0; i < after.placements.size(); ++i) {
        auto& p = after.placements[i];
        auto const* was = find(before, p.id);
        if (was && held(p.id)) {
            p.dimension = was->dimension;
            p.placement = was->placement;
        }
        bool const chosen = chosenAnew && static_cast<int>(i) == after.selected;
        if (!isShared(p)) {
            if (chosen) out.own.selected = static_cast<int>(out.own.placements.size());
            out.own.placements.push_back(std::move(p));
            continue;
        }
        if (!was || !was->shared) continue;
        normalize(p);
        if (chosen) out.own.selectedShared = p.id;
        keepView(out.own.sharedViews, p.id, p);
        if (auto form = sharedForm(p, *was->shared); form != sharedForm(*was, *was->shared)) out.ops.push_back({Act::Edit, p.id, std::move(form)});
    }
    // An own one deleted before the selected own one moves it up.
    if (!chosenAnew && out.own.selected >= 0) {
        auto const id = selectedOf(own);
        out.own.selected = -1;
        for (size_t i = 0; i < out.own.placements.size(); ++i) if (id && out.own.placements[i].id == id) out.own.selected = static_cast<int>(i);
    }
    return out;
}
}
