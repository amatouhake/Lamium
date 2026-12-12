#include "features/information/AimedHighlight.h"
#include "app/Runtime.h"
#include "features/information/TargetInfo.h"
#include "features/visuals/BlockHighlight.h"
#include "features/visuals/EntityHighlight.h"
#include "ui/Localization.h"
#include "ui/Toast.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/locale/I18n.h"
#include "mc/locale/Localization.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/HitResult.h"
#include <optional>
#include <string>

namespace lamium::information {
void highlightAimedBlock(IClientInstance& client) {
    auto& runtime = Runtime::instance();
    auto value = runtime.preferences();
    auto* player = client.getLocalPlayer();
    std::optional<BlockPos> aimed;
    if (auto ray = detachedTargetRay(client, value.information.targetDistance, value.information.targetFullRange)) {
        // As far as the target card reaches from the detached view.
        auto target = collectTargetInfo(client, false, ray, false);
        if (target && target->blockPosition) aimed = BlockPos{target->blockPosition->x, target->blockPosition->y, target->blockPosition->z};
    } else if (player) {
        auto const& hit = client.getLatestHitResult();
        if (hit.mType == HitResultType::Tile && !hit.mIndirectHit) aimed = hit.mBlock;
    }
    if (!aimed) {
        ui::showMessageToast(ui::translated("highlight.noBlock"));
        return;
    }
    auto const& block = player->getDimensionBlockSource().getBlock(*aimed);
    auto change = visuals::highlight::toggle(value.visuals.highlightBlocks, block.getTypeName());
    if (change == visuals::highlight::Change::Invalid) return;
    if (change == visuals::highlight::Change::Full) { ui::showMessageToast(ui::translated("highlight.full")); return; }
    // Adding a type means wanting to see it.
    if (change == visuals::highlight::Change::Added) value.visuals.blockHighlight = true;
    if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save block highlight list"); return; }
    ui::showMessageToast(ui::translated(change == visuals::highlight::Change::Added ? "highlight.added" : "highlight.removed",
                                        block.buildDescriptionName()));
}
void highlightAimedEntity(IClientInstance& client) {
    auto& runtime = Runtime::instance();
    auto value = runtime.preferences();
    if (!client.getLocalPlayer()) return;
    auto ray = detachedTargetRay(client, value.information.targetDistance, value.information.targetFullRange);
    auto target = collectTargetInfo(client, false, ray, false);
    // An entity is the target when it has a type and no block position.
    if (!target || target->blockPosition || target->ghost || target->identifier.empty()) {
        ui::showMessageToast(ui::translated("entityHighlight.noEntity"));
        return;
    }
    auto change = visuals::entity_highlight::toggle(value.visuals.highlightEntities, target->identifier);
    if (change == visuals::entity_highlight::Change::Invalid) return;
    if (change == visuals::entity_highlight::Change::Full) { ui::showMessageToast(ui::translated("highlight.full")); return; }
    if (change == visuals::entity_highlight::Change::Added) value.visuals.entityHighlight = true;
    if (!runtime.save(value)) { runtime.self().getLogger().error("Could not save entity highlight list"); return; }
    // The whole type changed, so name the type, not this entity's name tag.
    auto key = visuals::entity_highlight::nameKey(target->identifier);
    std::string typeName;
    try { typeName = getI18n().get(key, getI18n().getCurrentLanguage()); } catch (...) {}
    if (typeName.empty() || typeName == key) typeName = target->identifier;
    ui::showMessageToast(ui::translated(change == visuals::entity_highlight::Change::Added ? "highlight.added" : "highlight.removed",
                                        typeName));
}
}
