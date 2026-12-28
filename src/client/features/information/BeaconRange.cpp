#include "features/information/BeaconRange.h"
#include "app/Capabilities.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/information/TargetInfo.h"
#include "overlay/BeaconRange.h"
#include "overlay/ShapeSession.h"
#include "ui/Localization.h"
#include "ui/Toast.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/block/actor/BeaconBlockActor.h"
#include "mc/world/phys/AABB.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <optional>
#include <variant>
#include <vector>

namespace lamium::information {
namespace {
// TypedStorage of a trivial type is the type itself; of others a wrapper.
template <class T>
decltype(auto) val(T const& v) {
    if constexpr (requires { v.get(); }) return v.get(); else return (v);
}
int levelsOf(BlockActor const& actor) {
    return static_cast<int>(val(static_cast<BeaconBlockActor const&>(actor).mNumLevels));
}
// The aimed beacon, as far as the render distance whatever the target card's
// reach is (maintainer 2026-12-16), through water and past schematic ghosts.
std::optional<overlay::beacon::Beacon> aimedBeacon(IClientInstance& client, BlockSource const& region, ViewRay const& ray) {
    auto target = collectTargetInfo(client, false, ray, false, false);
    if (!target || !target->blockPosition) return std::nullopt;
    BlockPos const pos{target->blockPosition->x, target->blockPosition->y, target->blockPosition->z};
    auto const* actor = region.getBlockEntity(pos);
    if (!actor || actor->mType != BlockActorType::Beacon) return std::nullopt;
    return overlay::beacon::Beacon{pos.x, pos.y, pos.z, levelsOf(*actor)};
}
// The nearest beacon in the loaded chunks within the render distance.
std::optional<overlay::beacon::Beacon> nearestBeacon(IClientInstance& client, BlockSource const& region, overlay::Point from) {
    auto const side = static_cast<float>(std::max(client.getOptions().getViewDistanceChunks(), 1) * 16);
    auto const x = static_cast<float>(from.x), z = static_cast<float>(from.z);
    AABB const around{Vec3{x - side, static_cast<float>(region.getMinHeight()), z - side},
                      Vec3{x + side, static_cast<float>(region.getMaxHeight()), z + side}};
    std::vector<overlay::beacon::Beacon> found;
    for (auto const* actor : region.fetchBlockEntities(BlockActorType::Beacon, around)) {
        if (!actor || actor->mType != BlockActorType::Beacon) continue;
        auto const& pos = actor->getPosition();
        found.push_back({pos.x, pos.y, pos.z, levelsOf(*actor)});
    }
    return overlay::beacon::nearest(found, from);
}
// Making a shape, or pressing for one that is there, means wanting to see it.
void showShapes() {
    auto& runtime = Runtime::instance();
    auto value = runtime.preferences();
    if (value.overlays.shapes) return;
    value.overlays.shapes = true;
    if (!runtime.save(value)) runtime.self().getLogger().error("Could not save shape rendering");
}
}
void beaconRangeShape(IClientInstance& client) {
    auto* player = client.getLocalPlayer();
    if (!player) return;
    // The level is read from the block actor's members, so this game's layout must be checked.
    if (!versionSensitiveAllowed(capabilities::Id::BeaconLevels)) {
        ui::showMessageToast(ui::translated("beaconRange.unreadable"));
        return;
    }
    auto const& region = static_cast<BlockSource const&>(player->getDimensionBlockSource());
    auto const ray = targetRay(client, 64, true);
    if (!ray) return;
    overlay::Point const eye{ray->x, ray->y, ray->z};
    auto beacon = aimedBeacon(client, region, *ray);
    if (!beacon) beacon = nearestBeacon(client, region, eye);
    if (!beacon) {
        ui::showMessageToast(ui::translated("beaconRange.noBeacon"));
        return;
    }
    int const levels = beacon->levels;
    auto const away = static_cast<int>(std::lround(overlay::beacon::distance(*beacon, eye)));
    auto spec = overlay::beacon::rangeBox(beacon->x, beacon->y, beacon->z, levels, region.getMinHeight(), region.getMaxHeight());
    if (!spec) {
        ui::showMessageToast(ui::translated("beaconRange.noPyramid"));
        return;
    }
    overlay::ShapeDefinition definition;
    definition.name = ui::translated("beaconRange.name", levels);
    definition.dimension = static_cast<int>(player->getDimensionId());
    definition.geometry = *spec;
    try {
        // The same beacon at the same level again: no second shape over the first.
        auto const sides = overlay::shapes::sides();
        for (auto const& known : overlay::shapes::list()) {
            auto const& shape = known.definition;
            if (!sides.shown(known.id)) continue; // Showing it would show nothing.
            auto const* other = std::get_if<overlay::ShapeSpec>(&shape.geometry);
            if (!other || shape.follow || shape.dimension != definition.dimension || !overlay::beacon::sameBox(*other, *spec)) continue;
            if (!shape.visible) overlay::shapes::setVisible(known.id, true);
            showShapes();
            ui::showMessageToast(ui::translated("beaconRange.exists", levels, away));
            return;
        }
        overlay::shapes::add(std::move(definition));
    } catch (std::exception const&) {
        ui::showMessageToast(ui::translated("shape.editError"));
        return;
    }
    showShapes();
    ui::showMessageToast(ui::translated("beaconRange.added", levels, away));
}
}
