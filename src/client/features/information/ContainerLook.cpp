#include "features/information/ContainerLook.h"
#include "features/information/ChestGap.h"
#include "features/information/ContainerWindow.h"
#include "features/information/ServerContents.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/schematic/SchematicItems.h"
#include "ui/Toast.h"
#include "ui/Localization.h"
#include "ui/Widgets.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/locale/I18n.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/actor/BlockActorType.h"
#include "mc/world/level/block/actor/ChestBlockActor.h"
#include <atomic>
#include <cmath>
#include <map>
#include <tuple>

namespace lamium::information::containerLook {
namespace {
using serverContents::State;
using serverContents::View;
namespace window = containerWindow;
std::atomic<bool> keyHeld{false};
std::atomic<bool> told{false}; // One notice a press where nobody answers.

struct Aimed {
    common::BlockAt block;
    std::string name;
    // Aimed at the space between the block and this one, which only the answer can tell are one chest
    std::optional<common::BlockAt> between;
};
// As the client's own chest knows it, before any answer says so.
bool pairedHere(BlockSource const& source, common::BlockAt const& block, common::BlockAt const& other) {
    auto const* actor = source.getBlockEntity(BlockPos{block.x, block.y, block.z});
    if (!actor || actor->mType != BlockActorType::Chest) return false;
    auto const& chest = static_cast<ChestBlockActor const&>(*actor);
    if (!chest.mLargeChestPaired) return false;
    BlockPos const pair = chest.mLargeChestPairedPosition;
    return pair.x == other.x && pair.y == other.y && pair.z == other.z;
}
std::optional<Aimed> aimedContainer(IClientInstance& client, std::optional<ViewRay> const& ray) {
    auto* player = client.getLocalPlayer();
    if (!player || !ray) return std::nullopt;
    auto& source = player->getDimensionBlockSource();
    int const dimension = static_cast<int>(player->getDimensionId());
    // The real block: a schematic ghost holds nothing.
    auto target = collectTargetInfo(client, false, ray, false);
    std::optional<Aimed> hit;
    if (target && target->blockPosition) {
        auto const [x, y, z] = *target->blockPosition;
        // The kinds the server side reads (server/ContainerReader.cpp).
        auto const type = source.getBlock(BlockPos{x, y, z}).getBlockType().mBlockEntityType;
        if (type == BlockActorType::Chest || type == BlockActorType::BarrelBlock || type == BlockActorType::ShulkerBox)
            hit = Aimed{{dimension, x, y, z}, std::move(target->name), std::nullopt};
    }
    // A large chest has a space between its halves that the crosshair goes through.
    double const limit = target ? target->distance.value_or(ray->reach) : ray->reach;
    auto const gap = chestGap(ray->x, ray->y, ray->z, ray->dx, ray->dy, ray->dz, limit, [&](schematic::Point const& cell) {
        return source.getBlock(BlockPos{cell.x, cell.y, cell.z}).getBlockType().mBlockEntityType == BlockActorType::Chest;
    });
    if (!gap) return hit;
    common::BlockAt const block{dimension, gap->cell.x, gap->cell.y, gap->cell.z};
    auto const other = common::halfAt(block, gap->half);
    // Two chests that only stand side by side do not hide a container behind them.
    bool const paired = pairedHere(source, block, other);
    if (hit && !paired && !serverContents::oneChest(block, other)) return hit;
    return Aimed{block, source.getBlock(BlockPos{block.x, block.y, block.z}).buildDescriptionName(),
                 paired ? std::nullopt : std::optional(other)};
}
std::string largeChestName(std::string single) {
    static constexpr char const* key = "container.chestDouble";
    auto name = getI18n().get(key, getI18n().getCurrentLanguage());
    return name.empty() || name == key ? single : name;
}
ui::hud_editor::Box drawWindow(MinecraftUIRenderContext& context, float width, float height, ui::HudElement const& element,
                               std::string title, View const& view, bool measureOnly) {
    bool const filled = view.state == State::Contents;
    int const slots = filled ? view.slots : 0;
    float const z = ui::clampHudScale(element.scale) / 100, w = window::width, h = window::height(slots);
    auto const placed = ui::placeElement(width, height, w * z, h * z, element);
    // Whole GUI units, as in the inventory grid: layered icons show seams at fractional positions.
    float const left = std::round(placed.x), top = std::round(placed.y);
    ui::hud_editor::Box const box{left, top, w * z, h * z};
    if (measureOnly) return box;
    std::vector<inspection::render::IconAt> icons;
    {
        ui::DrawScale scale{z};
        float const x = left / z, y = top / z;
        ui::windowPanel(context, x, y, w, h);
        ui::windowLabel(context, x + window::titleX, y + window::titleY, w - 2 * window::titleX, std::move(title));
        if (!filled)
            ui::windowLabel(context, x + window::side, y + window::top + 4, w - 2 * window::side,
                            ui::translated(view.state == State::LootNotMade ? "target.contentsLoot" : "unavailable"), false,
                            ui::Align::Center);
        for (int slot = 0; slot < slots; ++slot) {
            auto const at = window::slotAt(slot);
            ui::windowSlot(context, x + at.x, y + at.y);
        }
        for (auto const& item : view.items) {
            auto const at = window::slotAt(item.slot);
            // An item this client does not know has a frame in place of its picture.
            if (auto const* stack = schematic::items::iconStack(item.icon))
                icons.push_back({stack, std::round(left + (at.x + 1) * z), std::round(top + (at.y + 1) * z), z});
            else ui::frame(context, x + at.x + 1, y + at.y + 1, 16, 16, ui::palette::vanilla::slotDark);
        }
        context.flushText(0, std::nullopt);
    }
    inspection::render::drawItemIcons(context, icons, 17);
    {
        ui::DrawScale scale{z};
        for (auto const& item : view.items) {
            auto const at = window::slotAt(item.slot);
            if (item.count > 1) ui::slotCount(context, left / z + at.x, top / z + at.y, std::to_string(item.count));
        }
        context.flushText(0, std::nullopt);
    }
    return box;
}
}
void setHeld(bool value) {
    if (value && !keyHeld) told = false;
    keyHeld = value;
}
bool held() { return keyHeld; }
std::optional<ui::hud_editor::Box> draw(MinecraftUIRenderContext& context, float width, float height,
                                        ui::HudElement const& element, std::optional<ViewRay> const& ray) {
    auto aimed = aimedContainer(context.mClient, ray);
    if (!aimed) return std::nullopt;
    auto const view = serverContents::look(aimed->block);
    if (view.state == State::NoServer) {
        if (!told.exchange(true)) ui::showMessageToast(ui::translated("lookInside.noServer"));
        return std::nullopt;
    }
    if (view.state == State::Waiting) return std::nullopt;
    if (aimed->between && !serverContents::oneChest(aimed->block, *aimed->between)) return std::nullopt;
    auto title = view.slots == window::largeChest ? largeChestName(std::move(aimed->name)) : std::move(aimed->name);
    return drawWindow(context, width, height, element, std::move(title), view, false);
}
ui::hud_editor::Box drawSample(MinecraftUIRenderContext& context, float width, float height, ui::HudElement const& element,
                               bool measureOnly) {
    View view{State::Contents, window::largeChest, {}};
    if (!measureOnly)
        for (auto [slot, name, count] : {std::tuple{0, "minecraft:cobblestone", 64}, {1, "minecraft:cobblestone", 23},
                                         {9, "minecraft:oak_log", 48}, {13, "minecraft:torch", 40}, {31, "minecraft:diamond", 5}}) {
            // Built once: the same few names every frame.
            static std::map<std::string_view, std::string> icons;
            auto [icon, fresh] = icons.try_emplace(name);
            if (fresh) icon->second = schematic::items::iconOfKey(name);
            view.items.push_back({slot, count, icon->second});
        }
    return drawWindow(context, width, height, element, largeChestName(ui::translated("feature.lookInside")), view, measureOnly);
}
}
