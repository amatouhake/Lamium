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
#include "mc/client/player/LocalPlayer.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/block/actor/BeaconBlockActor.h"
#include <exception>
#include <optional>

namespace lamium::information {
namespace {
// TypedStorage of a trivial type is the type itself; of others a wrapper.
template <class T>
decltype(auto) val(T const& v) {
    if constexpr (requires { v.get(); }) return v.get(); else return (v);
}
// The block the target card shows, at the card's reach in either view (L-173): water or lava in front when the
// card targets them, as it does. Schematic ghosts are not blocks.
std::optional<BlockPos> aimedBlock(IClientInstance& client) {
    auto const& value = Runtime::instance().preferences();
    auto target = collectTargetInfo(client, false,
        targetRay(client, value.information.targetDistance, value.information.targetFullRange), false,
        value.information.targetLiquids);
    if (target && target->blockPosition)
        return BlockPos{target->blockPosition->x, target->blockPosition->y, target->blockPosition->z};
    return std::nullopt;
}
}
void beaconRangeShape(IClientInstance& client) {
    auto& runtime = Runtime::instance();
    auto* player = client.getLocalPlayer();
    if (!player) return;
    auto aimed = aimedBlock(client);
    auto const& region = static_cast<BlockSource const&>(player->getDimensionBlockSource());
    if (!aimed || region.getBlock(*aimed).getTypeName() != "minecraft:beacon") {
        ui::showMessageToast(ui::translated("beaconRange.noBeacon"));
        return;
    }
    // The level is read from the block actor's members, so this game's layout must be checked.
    if (!versionSensitiveAllowed(capabilities::Id::BeaconLevels)) {
        ui::showMessageToast(ui::translated("beaconRange.unreadable"));
        return;
    }
    auto const* actor = region.getBlockEntity(*aimed);
    if (!actor) {
        ui::showMessageToast(ui::translated("beaconRange.unreadable"));
        return;
    }
    int const levels = static_cast<int>(val(static_cast<BeaconBlockActor const*>(actor)->mNumLevels));
    auto spec = overlay::beacon::rangeBox(aimed->x, aimed->y, aimed->z, levels, region.getMinHeight(), region.getMaxHeight());
    if (!spec) {
        ui::showMessageToast(ui::translated("beaconRange.noPyramid"));
        return;
    }
    overlay::ShapeDefinition definition;
    definition.name = ui::translated("beaconRange.name", levels);
    definition.dimension = static_cast<int>(player->getDimensionId());
    definition.geometry = *spec;
    try {
        overlay::shapes::add(std::move(definition));
    } catch (std::exception const&) {
        ui::showMessageToast(ui::translated("shape.editError"));
        return;
    }
    // Making a shape means wanting to see it.
    auto value = runtime.preferences();
    if (!value.overlays.shapes) {
        value.overlays.shapes = true;
        if (!runtime.save(value)) runtime.self().getLogger().error("Could not save shape rendering");
    }
    ui::showMessageToast(ui::translated("beaconRange.added", levels));
}
}
