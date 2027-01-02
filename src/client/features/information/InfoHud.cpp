#include "features/information/InfoHud.h"
#include "features/information/ContainerLook.h"
#include "common/Messages.h"
#include "app/PlayerEye.h"
#include "features/recipes/RecipeState.h"
#include "features/camera/FreeCameraHide.h"
#include "features/information/ChatPosition.h"
#include "features/information/ScoreboardPosition.h"
#include "features/information/BossBarPosition.h"
#include "features/information/PlayerInfo.h"
#include "features/information/FrameTiming.h"
#include "features/information/NetworkInfo.h"
#include "features/information/NoteSounds.h"
#include "features/information/ServerPerformance.h"
#include "features/information/TargetInfo.h"
#include "features/information/TargetCard.h"
#include "features/information/DebugLines.h"
#include "features/information/SlimeChunk.h"
#include "features/information/SystemInfo.h"
#include "features/camera/CameraSessions.h"
#include "features/interaction/BreakingRestriction.h"
#include "features/interaction/PlacementRestriction.h"
#include "features/interaction/PeriodicInput.h"
#include "features/interaction/PermanentSneak.h"
#include "features/map/Minimap.h"
#include "features/map/WaypointMarkers.h"
#include "app/FrameStages.h"
#include "app/Runtime.h"
#include "ui/HudElement.h"
#include "ui/Toast.h"
#include "ui/Widgets.h"
#include "ui/Localization.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/actor/ItemRenderer.h"
#include "features/schematic/GhostRenderer.h"
#include "features/schematic/LiquidName.h"
#include "features/schematic/RayCells.h"
#include "features/schematic/SchematicItems.h"
#include "features/schematic/SchematicSession.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemInstance.h"
#include "mc/deps/shared_types/legacy/actor/ArmorSlot.h"
#include "features/information/DurabilityHud.h"
#include "features/information/StatusEffects.h"
#include "features/information/StatusEffectsVanilla.h"
#include "mc/deps/ecs/gamerefs_entity/EntityContext.h"
#include "mc/entity/components/MobEffectsComponent.h"
#include "mc/world/effect/MobEffect.h"
#include "mc/world/effect/MobEffectIds.h"
#include "mc/world/effect/MobEffectInstance.h"
#include "features/information/ClientCounters.h"
#include "features/information/OffhandSlot.h"
#include "features/information/PaperDoll.h"
#include "ui/TextFit.h"
#include "features/information/DebugVanillaHud.h"
#include "features/inspection/render/PreviewLayout.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/Font.h"
#include "ui/GameFont.h"
#include "mc/client/gui/FontRepository.h"
#include "mc/client/gui/TextAlignment.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/controls/MeasureResult.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/UIMeasureStrategy.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/utility/NonOwnerPointer.h"
#include "mc/deps/input/RectangleArea.h"
#include "features/inspection/render/DurabilityBar.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/information/PlayerList.h"
#include "features/information/InventoryHud.h"
#include "features/inspection/ShulkerSlotItem.h"
#include "features/inspection/SlotItem.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "features/map/RadarFaces.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/multiplayer/ClientLevel.h"
#include "mc/world/level/Level.h"
#include "mc/deps/shared_types/legacy/Difficulty.h"
#include "mc/locale/I18n.h"
#include "app/Versions.h"
#include "ui/Animations.h"
#include "ui/HudLines.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <utility>
#include <mutex>
#include <cmath>
#include <ctime>
#include <vector>

namespace lamium::information {
namespace {
// HUD background opacity for this frame (settings, L-98); set by drawHud.
float cardOpacity = .72f;
// The layout editor wants this element's box without its drawing (L-321);
// set by drawHud around one element's draw call.
bool measureOnly = false;
SpeedSampler speedSampler;
// Ids of the status effect rows shown last frame, top to bottom: a row keeps
// its place until its effect ends (L-247). Cleared when a successful read
// shows no effects, when the effects feature stops and on world exit; kept
// while the HUD is simply not drawn, so turning it off and on again does not
// reshuffle the rows.
std::vector<unsigned> shownEffects;
// One element row: text with an optional leading marker square.
struct ElementLine { std::string text; std::optional<ui::Rgb> marker; ui::Rgb color = ui::palette::text; };
float elementZoom(ui::HudElement const& element) {
    return ui::clampHudScale(element.scale) / 100;
}
// Draw lines through the element model: card background, shadow, scale.
std::optional<ui::hud_editor::Box> drawElement(MinecraftUIRenderContext& context, float width, float height,
                                               ui::HudElement const& element, std::vector<ElementLine> const& lines,
                                               float rowUnits = 14) {
    if (lines.empty()) return std::nullopt;
    float zoom = elementZoom(element);
    float rowHeight = rowUnits * zoom;
    bool band = element.background == ui::ElementBackground::Line;
    float contentWidth = 0;
    std::vector<float> textWidths;
    textWidths.reserve(lines.size());
    for (auto const& line : lines) {
        float textWidth = ui::labelWidth(context, line.text, zoom);
        textWidths.push_back(textWidth);
        contentWidth = std::max(contentWidth, (line.marker ? 8 + 4 : 0) + textWidth);
    }
    contentWidth = std::min(contentWidth, 230 * zoom);
    float padX = element.background == ui::ElementBackground::Card ? 5 * zoom : band ? ui::lineSidePadding * zoom : 0;
    float padY = element.background == ui::ElementBackground::Card ? 3 * zoom : 0;
    float boxWidth = contentWidth + 2 * padX, boxHeight = static_cast<float>(lines.size()) * rowHeight + 2 * padY;
    auto placement = ui::placeElement(width, height, boxWidth, boxHeight, element);
    if (measureOnly) return ui::hud_editor::Box{placement.x, placement.y, boxWidth, boxHeight};
    if (element.background == ui::ElementBackground::Card)
        ui::card(context, placement.x, placement.y, boxWidth, boxHeight, cardOpacity);
    // Per-line bands on the right side of the screen line up on the right edge.
    bool alignRight = band && ui::anchorFactors(element.anchor).x == 1;
    for (size_t i = 0; i < lines.size(); ++i) {
        float markerWidth = lines[i].marker ? 8 * zoom + 4 : 0;
        float textWidth = std::min(textWidths[i], contentWidth - markerWidth);
        float x = alignRight ? placement.x + boxWidth - padX - markerWidth - textWidth : placement.x + padX;
        float y = placement.y + padY + i * rowHeight;
        float textX = x;
        if (band) {
            auto line = ui::lineBox(x, y, markerWidth + textWidth, rowHeight, zoom);
            ui::fill(context, line.x, line.y, line.width, line.height, ui::palette::panel, cardOpacity);
        }
        if (lines[i].marker) {
            float markerY = y + (rowHeight - 8 * zoom) / 2;
            ui::fill(context, x, markerY, 8 * zoom, 8 * zoom, *lines[i].marker);
            textX += markerWidth;
        }
        ui::labelScaled(context, textX, ui::lineTextTop(y, rowHeight, zoom, band), textWidth + 2, lines[i].text, zoom,
            lines[i].color, ui::Align::Left, element.shadow);
    }
    context.flushText(0, std::nullopt);
    return ui::hud_editor::Box{placement.x, placement.y, boxWidth, boxHeight};
}
// ---- Offhand slot ----
// The box the game laid the hotbar out in this frame. hud_screen places it as
// "desktop_hotbar" or "pocket_hotbar" (hotbar_chooser), and the Pocket UI
// layout as "hotbar_panel".
struct HotbarLookup { std::string name; std::optional<offhand::Box> box; };
HotbarLookup hotbarBox(ScreenView const& view) {
    VisualTree* tree = view.mVisualTree.get();
    if (!tree) return {};
    for (auto name : {"desktop_hotbar", "pocket_hotbar", "hotbar_panel"}) {
        auto control = tree->getControlByName(name, true);
        if (!control) continue;
        if (control->mCachedPositionDirty) return {name};
        glm::vec2 position = *control->mCachedPosition, size = *control->mSize;
        return {name, offhand::Box{position.x, position.y, size.x, size.y}};
    }
    return {};
}
struct SeenHotbar { offhand::Box box; float screenW, screenH; };
std::optional<SeenHotbar> seenHotbar;
// What this frame of play found; without a box nothing is drawn beside the hotbar.
HotbarLookup hotbarNow;
}
void noteHotbar(ScreenView const& view) {
    hotbarNow = hotbarBox(view);
    if (!hotbarNow.box) return;
    glm::vec2 screen = *view.mSize;
    seenHotbar = SeenHotbar{*hotbarNow.box, screen.x, screen.y};
}
void noteCoveredVanilla(ScreenView const& view, ui::hud_editor::Boxes const& drawn, Settings::Information const& settings) {
    auto const& info = drawn[static_cast<size_t>(ui::HudElementId::Info)];
    std::optional<paperDoll::Box> doll, position, hud;
    if (info) {
        hud = paperDoll::Box{info->x, info->y, info->w, info->h};
        if (VisualTree* tree = view.mVisualTree.get()) {
            auto boxOf = [&](char const* name) -> std::optional<paperDoll::Box> {
                auto control = tree->getControlByName(name, true);
                if (!control || control->mCachedPositionDirty) return std::nullopt;
                glm::vec2 at = *control->mCachedPosition, size = *control->mSize;
                return paperDoll::Box{at.x, at.y, size.x, size.y};
            };
            doll = boxOf("hud_player");
            position = boxOf("player_position");
        }
    }
    // A doll placed by the HUD layout is covered where its placed box is.
    auto const& placed = drawn[static_cast<size_t>(ui::HudElementId::PaperDoll)];
    bool dollCovered = placed ? hud && paperDoll::overlaps({placed->x, placed->y, placed->w, placed->h}, *hud)
                              : paperDoll::covered(doll, hud);
    debugVanilla::infoCovers(dollCovered, paperDoll::meets(position, hud));
}
HotbarPlace editorHotbar(float width, float height) {
    auto box = offhand::editorHotbar(seenHotbar ? std::optional(seenHotbar->box) : std::nullopt,
        seenHotbar ? seenHotbar->screenW : 0, seenHotbar ? seenHotbar->screenH : 0, width, height);
    return {box.x, box.y, box.w, box.h};
}
namespace {
// One line whenever what the slot was placed from changes.
void logPlacement(HotbarLookup const& hotbar, std::optional<offhand::Box> const& slot, glm::vec2 screen) {
    static std::string last;
    std::string line = hotbar.name.empty() ? std::string("no hotbar control")
        : !hotbar.box ? hotbar.name + " position not laid out yet"
        : std::format("{} at {:.1f},{:.1f} size {:.1f}x{:.1f} on {:.1f}x{:.1f}: {}", hotbar.name, hotbar.box->x,
                      hotbar.box->y, hotbar.box->w, hotbar.box->h, screen.x, screen.y,
                      slot ? std::format("slot at {:.1f},{:.1f}", slot->x, slot->y) : std::string("no usable box"));
    if (line == last) return;
    last = line;
    Runtime::instance().self().getLogger().info("Offhand slot: {}", line);
}
// Stack count as the hotbar draws it: the "default" UI font, right-aligned at
// the bottom-right of the 18x18 cell, one unit lower, with the label's shadow.
// drawText ignores renderShadow, so the shadow is a darker copy one unit away.
void slotCount(MinecraftUIRenderContext& context, offhand::Box icon, float unit, int count) {
    float const opacity = ui::drawOpacity();
    if (opacity <= 0) return;
    auto const& handle = context.mClient.getMinecraftGame_DEPRECATED().getFontRepository()->getFontFromFontType("default");
    Bedrock::NotNullNonOwnerPtr<FontHandle const> const fontRef{Bedrock::NonOwnerPointer<FontHandle const>{handle}};
    TextMeasureData const textData{unit, 0.0f, false, false, false, ::ui::TextAlignment::Right};
    CaretMeasureData const caret{-1, false};
    std::string text = std::to_string(count);
    glm::vec2 size = context.getMeasureStrategy().measureText(fontRef, text, 1000, 1000, textData, caret).mSize;
    float right = icon.x + 17 * unit, bottom = icon.y + 18 * unit;
    auto draw = [&](float offset, mce::Color const& color) {
        context.drawText(ui::fontOf(handle), RectangleArea{right - size.x + offset, right + offset,
                         bottom - size.y + offset, bottom + offset}, std::string(text), color, 1.0f,
                         ::ui::TextAlignment::Right, textData, caret);
    };
    draw(unit, mce::Color{.25f, .25f, .25f, opacity});
    draw(0, mce::Color{1.f, 1.f, 1.f, opacity});
    context.flushText(0, std::nullopt);
}
// ---- Target card ----
// Hearts use the game's own health-bar sprites (9x9, overlapping by one), ten
// per line; further lines stack downward with the same one-unit overlap.
void heartRows(MinecraftUIRenderContext& context, float x, float y, float unit, std::vector<Heart> const& icons) {
    std::vector<ui::ImageRect> backs, fulls, halves;
    for (int h = 0; h < static_cast<int>(icons.size()); ++h) {
        ui::ImageRect r{x + h % heartsPerLine * 8 * unit, y + h / heartsPerLine * 8 * unit, 9 * unit, 9 * unit};
        backs.push_back(r);
        if (icons[h] == Heart::Full) fulls.push_back(r);
        else if (icons[h] == Heart::Half) halves.push_back(r);
    }
    ui::images(context, "textures/ui/heart_background", backs);
    ui::images(context, "textures/ui/heart", fulls);
    ui::images(context, "textures/ui/heart_half", halves);
}
// Armor points use the vanilla armor-bar sprites, ten icons for 0-20 points.
void armorRow(MinecraftUIRenderContext& context, float x, float y, float unit, std::array<Heart, 10> const& icons) {
    std::vector<ui::ImageRect> backs, fulls, halves;
    for (int slot = 0; slot < 10; ++slot) {
        ui::ImageRect r{x + slot * 8 * unit, y, 9 * unit, 9 * unit};
        backs.push_back(r);
        if (icons[slot] == Heart::Full) fulls.push_back(r);
        else if (icons[slot] == Heart::Half) halves.push_back(r);
    }
    ui::images(context, "textures/ui/armor_empty", backs);
    ui::images(context, "textures/ui/armor_full", fulls);
    ui::images(context, "textures/ui/armor_half", halves);
}
struct CardMorph {
    std::string identity;
    std::optional<ui::hud_editor::Box> shown, from;
    double start = 0;
};
CardMorph cardMorph;
// The stack the card draws: decoded from the item's data when the icon has it
// (L-393), else rebuilt from name and aux into `rebuilt`. Null when none.
ItemStack const* iconStack(TargetInfo const& target, ItemStack& rebuilt) {
    if (target.icon.kind != IconKind::Item) return nullptr;
    if (auto const* decoded = schematic::items::iconStack(target.icon.stack)) return decoded;
    if (target.icon.name.empty()) return nullptr;
    try { rebuilt.reinit(target.icon.name, 1, target.icon.aux); } catch (...) { rebuilt = ItemStack(); }
    // A fresh stack counts as just picked up, and the renderer would keep
    // playing the pickup squash on it.
    rebuilt.mShowPickUp = false;
    rebuilt.mWasPickedUp = false;
    return rebuilt.isNull() ? nullptr : &rebuilt;
}
// ---- Schematic HUD (L-93) ----
// The selected placement in a fixed-width card: name and layers, the check
// counts as a two-by-two grid with color marks, then the materials with the
// most left, with right-aligned "left" and "have" columns. Off unless the
// player turns it on.
std::optional<ui::hud_editor::Box> drawSchematicHud(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, Settings::Schematic const& prefs, bool preview) {
    auto set = schematic::session::current();
    auto result = schematic::ghosts::verification();
    auto* player = context.mClient.getLocalPlayer();
    schematic::SavedPlacement const* selected = set.selected >= 0 && set.selected < static_cast<int>(set.placements.size())
        ? &set.placements[static_cast<size_t>(set.selected)] : nullptr;
    if (!selected && !preview) return std::nullopt;
    bool ready = selected && result->ready(set.selected);
    schematic::Tally tally = ready ? result->visible : schematic::Tally{};
    if (!selected) { tally.correct = 99; tally.missing = 18; tally.wrong = 2; tally.state = 1; }
    std::optional<int> nearest;
    if (ready && player) {
        auto p = player->getFeetPos();
        double best = 0;
        // The same rule as the nearest-mistake key: ignored rows are skipped (L-183).
        if (schematic::nearestMistake(result->mismatches, p.x, p.y, p.z, &best))
            nearest = static_cast<int>(std::lround(std::sqrt(best)));
    }
    struct Material { std::string icon, name; std::uint64_t left, have; bool unknown; };
    std::vector<Material> materials;
    if (prefs.hudMaterials && ready) {
        auto have = player ? recipes::state::heldByName(*player) : std::map<std::string, std::uint64_t>{};
        for (auto const& line : result->visibleMaterials) {
            if (!line.remaining()) continue;
            // An entity counts as carried only when an item places it (armor stand).
            bool unknown = line.item.empty() || (line.entity && !schematic::items::iconStack(line.icon));
            materials.push_back({line.icon, line.name, line.remaining(), unknown ? 0 : have[line.item], unknown});
            if (materials.size() == 5) break;
        }
    }

    float z = elementZoom(element);
    // Its rows are text with small marks beside them: they all keep the standard size or follow the
    // scale (L-357); only the card's padding follows the scale always.
    float const tz = ui::hudTextZoom(ui::HudElementId::Schematic, element);
    bool card = element.background == ui::ElementBackground::Card;
    float pad = card ? 4 * z : 0, rowH = 10 * tz, small = .8f * tz, icon = 9 * tz, gap = 6 * tz;
    auto widthOf = [&](std::string_view value, float scale) { return ui::textWidthScaled(context, value, scale); };
    bool verify = prefs.hudVerify || !selected;

    // Texts first, so the card is only as wide as its content.
    std::string name = selected ? selected->name : ui::translated("feature.schematicHud");
    std::string layers;
    if (selected) {
        auto structure = schematic::session::structure(selected->file);
        if (!structure && !schematic::session::loadError(selected->file).empty())
            layers = ui::translated("schematic.hud.unreadable");
        else if (structure && !schematic::showsAllLayers(selected->layers)) {
            auto view = schematic::resolvedLayers(selected->layers, structure->size, selected->placement);
            if (view.mode != schematic::LayerMode::All) {
                int count = std::max(1, schematic::layerCount(structure->size, view.axis));
                layers = ui::translated("schematic.layerValue", view.cut + 1, count);
            }
        }
    }
    struct Cell { ui::Rgb mark; std::string text; };
    std::array<Cell, 4> cells{{
        {ui::palette::accent, ui::translated("schematic.hud.correct") + " " + std::format("{}/{}", tally.correct, tally.total())},
        {ui::palette::info, ui::translated("schematic.kind.missing") + " " + std::to_string(tally.missing)},
        {ui::palette::mismatch, ui::translated("schematic.hud.wrong") + " " + std::to_string(tally.wrong + tally.extra)},
        {ui::palette::warning, ui::translated("schematic.kind.state") + " " + std::to_string(tally.state)}}};
    std::string nearText = nearest ? ui::translated("schematic.hud.nearest", *nearest) : std::string{};
    // L-265: the placement assist's switch, shown while it is on.
    std::string assistText = Runtime::instance().snapshot()->schematic.placementAssist ? ui::translated("schematic.hud.assist") : std::string{};
    float mark = 7 * tz;
    float columnA = std::max(widthOf(cells[0].text, small), widthOf(cells[2].text, small)) + mark;
    float columnB = std::max(widthOf(cells[1].text, small), widthOf(cells[3].text, small)) + mark;
    std::string leftHead = ui::translated("schematic.column.left"), haveHead = ui::translated("schematic.column.carried");
    float numW = std::max(widthOf(leftHead, small), widthOf(haveHead, small)), nameW = widthOf(ui::translated("schematic.hud.left"), small);
    for (auto const& m : materials) {
        numW = std::max({numW, widthOf(std::to_string(m.left), small), widthOf(std::to_string(m.have), small)});
        nameW = std::max(nameW, icon + 2 * tz + widthOf(m.name, small));
    }
    float contentW = widthOf(name, tz) + (layers.empty() ? 0 : gap + widthOf(layers, small));
    if (ready && verify) contentW = std::max({contentW, columnA + gap + columnB, widthOf(nearText, small)});
    if (!materials.empty()) contentW = std::max(contentW, nameW + 2 * (numW + gap));
    if (!ready && selected) contentW = std::max(contentW, widthOf(ui::translated("schematic.counting"), small));
    if (!assistText.empty()) contentW = std::max(contentW, widthOf(assistText, small));
    contentW = std::clamp(contentW, 80 * tz, 170 * tz);

    float h = rowH + 4 * tz;
    if (!assistText.empty()) h += rowH;
    if (!ready && selected) h += rowH;
    if (ready && verify) h += 2 * rowH + (nearest ? rowH : 0) + 2 * tz;
    if (!materials.empty()) h += 2 * tz + rowH * (1 + static_cast<float>(materials.size()));
    float boxW = contentW + 2 * pad, boxH = h + 2 * pad;
    auto at = ui::placeElement(width, height, boxW, boxH, element);
    if (measureOnly) return ui::hud_editor::Box{at.x, at.y, boxW, boxH};
    if (card) ui::card(context, at.x, at.y, boxW, boxH, cardOpacity);
    float x = at.x + pad, y = at.y + pad;
    auto text = [&](float tx, float ty, float w, std::string value, ui::Rgb color, float scale, ui::Align align = ui::Align::Left) {
        ui::labelScaled(context, tx, ty, w, std::move(value), scale, color, align, element.shadow);
    };
    auto rule = [&](float ry) { ui::fill(context, x, ry, contentW, 1, ui::palette::white, ui::opacity::rule); };

    float layersW = layers.empty() ? 0 : widthOf(layers, small) + 2 * tz;
    text(x, y, contentW - layersW - (layers.empty() ? 0 : gap), name, ui::palette::text, tz);
    if (!layers.empty()) text(x + contentW - layersW, y + 1 * tz, layersW, layers, ui::palette::dim, small, ui::Align::Right);
    y += rowH + 1 * tz;
    rule(y);
    y += 3 * tz; // room under the rule before the counts
    if (!assistText.empty()) {
        text(x, y, contentW, assistText, ui::palette::accent, small);
        y += rowH;
    }
    if (!ready && selected) {
        text(x, y, contentW, ui::translated("schematic.counting"), ui::palette::dim, small);
        y += rowH;
    }
    if (ready && verify) {
        float secondX = x + columnA + gap;
        for (int i = 0; i < 4; ++i) {
            float cx = i % 2 ? secondX : x, cy = y + (i / 2) * rowH;
            ui::fill(context, cx, cy + 2.5f * tz, 4.5f * tz, 4.5f * tz, cells[static_cast<size_t>(i)].mark);
            text(cx + mark, cy, (i % 2 ? columnB : columnA), cells[static_cast<size_t>(i)].text, ui::palette::text, small);
        }
        y += 2 * rowH;
        if (nearest) {
            text(x, y, contentW, nearText, ui::palette::dim, small);
            y += rowH;
        }
        y += 2 * tz;
    }
    if (!materials.empty()) {
        rule(y);
        y += 2 * tz;
        float haveX = x + contentW - numW, leftX = haveX - gap - numW;
        text(x, y, leftX - x, ui::translated("schematic.hud.left"), ui::palette::dim, small);
        text(leftX, y, numW, leftHead, ui::palette::dim, small, ui::Align::Right);
        text(haveX, y, numW, haveHead, ui::palette::dim, small, ui::Align::Right);
        y += rowH;
        auto* renderer = context.mClient.getItemRenderer();
        for (auto const& m : materials) {
            if (auto const* stack = schematic::items::iconStack(m.icon); stack && renderer)
                inspection::render::drawItemIcon(context, {stack, std::round(x), std::round(y), icon / 16}, 17);
            text(x + icon + 2 * tz, y, leftX - x - icon - 4 * tz, m.name, ui::palette::text, small);
            text(leftX, y, numW, std::to_string(m.left), ui::palette::text, small, ui::Align::Right);
            text(haveX, y, numW, m.unknown ? "-" : std::to_string(m.have),
                m.unknown ? ui::palette::dim : m.have >= m.left ? ui::palette::accent : ui::palette::warning, small, ui::Align::Right);
            y += rowH;
        }
    }
    context.flushText(0, std::nullopt);
    return ui::hud_editor::Box{at.x, at.y, boxW, boxH};
}
// The icon frame an inventory slot would draw: a crossbow being drawn, loaded with an arrow or a firework, a
// bow's pull, a compass. Asked of the player's own stack, not a copy: the pull belongs to the item in use.
// The game answers with the pull of whatever the player is using, for any stack asked about: a second crossbow
// in the inventory was drawn along with the one in the hand (2026-11-14). So while an item is in use, a stack
// that is not the held one keeps the frame it had before.
struct KeptFrame { int item = 0, frame = 0; };
int iconFrame(LocalPlayer* player, ItemStack const& stack, bool held, KeptFrame& kept) {
    if (!player || !stack.mItem) { kept = {}; return 0; }
    int const item = stack.getId();
    try {
        if (!held && player->getItemUseDuration() > 0) return kept.item == item ? kept.frame : 0;
        kept = {item, stack.mItem->getAnimationFrameFor(player, false, &stack, true)};
    } catch (...) { kept = {item, 0}; }
    return kept.frame;
}
// ---- Durability HUD (L-61) ----
std::optional<ui::hud_editor::Box> drawDurability(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, Settings::Information const& settings, bool preview) {
    namespace dur = durability;
    auto look = static_cast<dur::Look>(std::clamp(settings.durabilityLook, 0, 2));
    // Copies for this frame only: the renderer must not replay a pickup squash.
    std::array<ItemStack, 6> stacks;
    std::array<int, 6> frames{};
    dur::Samples samples{};
    auto* player = context.mClient.getLocalPlayer();
    auto sample = [&](dur::Slot slot, ItemStack const& source) {
        auto i = static_cast<size_t>(slot);
        if (source.isNull() || source.mCount <= 0 || !source.mItem || !source.isDamageableItem()) return;
        stacks[i] = source;
        stacks[i].mShowPickUp = false;
        stacks[i].mWasPickedUp = false;
        samples[i] = {true, source.getDamageValue(), static_cast<int>(source.mItem->getMaxDamage()),
                      dur::weaponOf(source.getTypeName())};
        // A loaded crossbow shows what it holds in its own texture, as in a slot (the small mark of L-150 is gone).
        static std::array<KeptFrame, 6> kept;
        frames[i] = iconFrame(player, source, slot == dur::Slot::MainHand, kept[i]);
    };
    dur::AmmoCounts ammo;
    if (player) {
        using ArmorSlot = SharedTypes::Legacy::ArmorSlot;
        sample(dur::Slot::MainHand, player->getSelectedItem());
        sample(dur::Slot::Offhand, player->getOffhandSlot());
        sample(dur::Slot::Head, player->getArmor(ArmorSlot::Head));
        sample(dur::Slot::Chest, player->getArmor(ArmorSlot::Torso));
        sample(dur::Slot::Legs, player->getArmor(ArmorSlot::Legs));
        sample(dur::Slot::Feet, player->getArmor(ArmorSlot::Feet));
    }
    auto rows = dur::rows(samples, settings.durabilityOffhand, settings.durabilityArmor, settings.durabilityElytra,
                          settings.durabilityMainHand);
    auto ammoOf = [&](dur::Row const& row) {
        return settings.durabilityAmmo ? dur::ammoFor(samples[static_cast<size_t>(row.slot)].weapon) : std::vector<dur::Ammo>{};
    };
    // Bounded: the 36 inventory slots and the offhand, only while a row needs them.
    if (player && std::any_of(rows.begin(), rows.end(), [&](auto const& row) { return !ammoOf(row).empty(); })) {
        auto count = [&](ItemStack const& stack) {
            if (!stack.isNull() && stack.mItem) ammo.add(stack.getTypeName(), stack.mCount);
        };
        auto& inventory = player->getInventory();
        for (int slot = 0; slot < 36; ++slot) count(inventory.getItem(slot));
        count(player->getOffhandSlot());
    }
    if (rows.empty() && preview) {
        // The layout editor needs something to place even with bare hands.
        ItemStack pick;
        try { pick.reinit("minecraft:diamond_pickaxe", 1, 0); } catch (...) { pick = ItemStack(); }
        if (!pick.isNull()) {
            sample(dur::Slot::MainHand, pick);
            samples[0].damage = samples[0].max / 4;
            rows = dur::rows(samples, false, false, false, true);
        }
    }
    if (rows.empty()) return std::nullopt;
    float z = elementZoom(element);
    bool card = element.background == ui::ElementBackground::Card;
    // Per line: a band behind each row, as long as that row (maintainer,
    // 2026-10-12: rows differ more once ammo counts join them).
    bool band = element.background == ui::ElementBackground::Line;
    float padX = card ? 5 * z : band ? ui::lineSidePadding * z : 0, padY = card ? 3 * z : 0;
    // The text keeps the standard size or follows the scale (L-357); a row holds its icon or its text.
    float const tz = ui::hudTextZoom(ui::HudElementId::Durability, element);
    float icon = 16 * z, gap = 4 * z, barW = 32 * z, barH = 3 * z, rowH = std::max(18 * z, 11 * tz);
    std::vector<std::string> texts;
    std::vector<float> rowWidths;
    // Ammo sits right of the durability: more space before it, the item icon
    // and its total close together.
    // 8 units after the durability, 6 between two kinds (8 looked too wide
    // between a crossbow's arrows and fireworks, 2026-10-12).
    float ammoGap = 8 * z, ammoKindGap = 6 * z;
    std::array<ItemStack, 2> ammoIcons;
    auto ammoIcon = [&](dur::Ammo kind) -> ItemStack const& {
        auto& stack = ammoIcons[static_cast<size_t>(kind)];
        if (stack.isNull()) {
            try { stack.reinit(kind == dur::Ammo::Arrows ? "minecraft:arrow" : "minecraft:firework_rocket", 1, 0); }
            catch (...) { stack = ItemStack(); }
            // A new stack plays the pickup pop, drawn about a fifth larger
            // than the tools beside it (measured 2026-10-12).
            stack.mShowPickUp = false;
            stack.mWasPickedUp = false;
        }
        return stack;
    };
    float contentW = 0;
    for (auto const& row : rows) {
        texts.push_back(dur::showsNumber(look, row) ? dur::numberText(look, row) : std::string{});
        float w = icon + (dur::showsBar(look) ? gap + barW : 0);
        if (!texts.back().empty()) w += gap + ui::textWidthScaled(context, texts.back(), tz);
        auto kinds = ammoOf(row);
        for (size_t k = 0; k < kinds.size(); ++k)
            w += (k ? ammoKindGap : ammoGap) + icon + gap + ui::textWidthScaled(context, std::to_string(ammo.of(kinds[k])), tz);
        rowWidths.push_back(w + 2 * z);
        contentW = std::max(contentW, w + 2 * z);
    }
    float boxW = contentW + 2 * padX, boxH = rows.size() * rowH + 2 * padY;
    auto placement = ui::placeElement(width, height, boxW, boxH, element);
    if (card) ui::card(context, placement.x, placement.y, boxW, boxH, cardOpacity);
    // Bands on the right side of the screen line up on the right edge.
    bool alignRight = band && ui::anchorFactors(element.anchor).x == 1;
    auto* renderer = context.mClient.getItemRenderer();
    // Drawn in one call after the rows, so enchanted items keep their glint
    // (a glint drawn after another batch of icons does not show, ItemIcon.cpp).
    std::vector<inspection::render::IconAt> icons;
    for (size_t i = 0; i < rows.size(); ++i) {
        auto const& row = rows[i];
        float left = alignRight ? placement.x + boxW - padX - rowWidths[i] : placement.x + padX;
        float x = left + z, y = placement.y + padY + i * rowH;
        if (band) {
            auto line = ui::lineBox(left, y, rowWidths[i], rowH, z);
            ui::fill(context, line.x, line.y, line.width, line.height, ui::palette::panel, cardOpacity);
        }
        // Whole GUI units, as in inventory slots: layered icons (dyed
        // leather) show seams between their layers at fractional positions.
        if (renderer) {
            icons.push_back({&stacks[static_cast<size_t>(row.slot)], std::round(x), std::round(y + (rowH - icon) / 2), z,
                             frames[static_cast<size_t>(row.slot)], 1.f, true});
        }
        float cx = x + icon;
        if (dur::showsBar(look)) {
            cx += gap;
            float by = y + (rowH - barH) / 2;
            ui::fill(context, cx, by, barW, barH, ui::palette::shade);
            auto color = inspection::render::durabilityColor(row.ratio());
            float fillW = dur::barFill(row, barW / z) * z;
            if (fillW > 0) ui::fill(context, cx, by, fillW, barH - z, ui::Rgb{color.r, color.g, color.b});
            cx += barW;
        }
        if (!texts[i].empty()) {
            ui::labelScaled(context, cx + gap, y + (rowH - 10 * tz) / 2, contentW, texts[i], tz, ui::palette::text,
                            ui::Align::Left, element.shadow);
            cx += gap + ui::textWidthScaled(context, texts[i], tz);
        }
        auto kinds = ammoOf(row);
        for (size_t k = 0; k < kinds.size(); ++k) {
            auto kind = kinds[k];
            cx += k ? ammoKindGap : ammoGap;
            if (renderer) {
                auto const& stack = ammoIcon(kind);
                if (!stack.isNull()) icons.push_back({&stack, std::round(cx), std::round(y + (rowH - icon) / 2), z});
            }
            cx += icon + gap;
            int total = ammo.of(kind);
            auto text = std::to_string(total);
            // None left: the warning color, as a full used-slot counter.
            ui::labelScaled(context, cx, y + (rowH - 10 * tz) / 2, contentW, text, tz,
                            total == 0 ? ui::palette::warning : ui::palette::text, ui::Align::Left, element.shadow);
            cx += ui::textWidthScaled(context, text, tz);
        }
    }
    context.flushText(0, std::nullopt);
    inspection::render::drawItemIcons(context, icons, 17);
    return ui::hud_editor::Box{placement.x, placement.y, boxW, boxH};
}
// ---- Status Effects HUD (L-147, docs/demos/status-effects-hud.html) ----
std::optional<statusEffects::Effect> effectFor(unsigned id, int ticks, int amplifier, bool ambient) {
    if (id == 0 || id >= static_cast<unsigned>(MobEffectIds::Count)) return std::nullopt;
    MobEffect const* type = MobEffect::mMobEffects()[static_cast<MobEffectIds>(id)].get();
    if (!type) return std::nullopt;
    statusEffects::Effect effect{id, ticks, amplifier, ambient, type->mIsHarmful};
    effect.name = getI18n().get(*type->mDescriptionId, getI18n().getCurrentLanguage());
    return effect;
}
// The local player's effects as the client holds them; nullopt when the
// component cannot be read (vanilla icons then stay drawn).
std::optional<std::vector<statusEffects::Effect>> readEffects(LocalPlayer& player) {
    auto component = player.getEntityContext().tryGetComponent<MobEffectsComponent>();
    if (!component) return std::nullopt;
    std::vector<statusEffects::Effect> effects;
    for (auto const& instance : *component->mMobEffects)
        if (auto effect = effectFor(instance.mId, instance.mDuration->mValue, instance.mAmplifier, instance.mAmbient))
            effects.push_back(std::move(*effect));
    return effects;
}
std::optional<ui::hud_editor::Box> drawStatusEffects(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, Settings::Information const& settings, bool preview) {
    namespace fx = statusEffects;
    std::optional<std::vector<fx::Effect>> read;
    if (auto* player = context.mClient.getLocalPlayer()) {
        try { read = readEffects(*player); } catch (...) { read.reset(); }
    }
    fx::covers(!preview && read && settings.effectsHideVanilla);
    std::vector<fx::Effect> effects = read ? std::move(*read) : std::vector<fx::Effect>{};
    if (effects.empty() && preview) {
        // The layout editor needs something to place without active effects.
        for (auto [id, ticks, amplifier] : {std::tuple{1u, 3300, 1}, std::tuple{19u, 80, 0}, std::tuple{16u, -1, 0}})
            if (auto effect = effectFor(id, ticks, amplifier, false)) effects.push_back(std::move(*effect));
    }
    if (effects.empty()) {
        // Only a read that succeeded ends the row order: an unreadable frame
        // draws nothing and keeps the rows, so a single failed read cannot
        // fall back to a fresh time sort (L-247).
        if (fx::endsRowOrder(read.has_value(), preview)) shownEffects.clear();
        return std::nullopt;
    }
    // Rows keep their place across frames (L-247); the layout editor's sample
    // effects must not set the order the game HUD shows.
    effects = fx::arrange(preview ? std::vector<unsigned>{} : shownEffects, effects);
    if (!preview) shownEffects = fx::rowIds(effects);
    float z = elementZoom(element);
    bool card = element.background == ui::ElementBackground::Card;
    bool band = element.background == ui::ElementBackground::Line;
    float padX = card ? 5 * z : band ? ui::lineSidePadding * z : 0, padY = card ? 3 * z : 0;
    float const tz = ui::hudTextZoom(ui::HudElementId::StatusEffects, element); // L-357
    float icon = 16 * z, gap = 4 * z, timeGap = 8 * z;
    bool iconsOnly = settings.effectsIconsOnly;
    float rowH = iconsOnly ? 18 * z : std::max(18 * z, 11 * tz);
    // Names on: name and level, then the time in its own right-aligned column.
    // Names off: the level before the time.
    // Icons only: no text columns; row width and height come from the icon.
    // Columns laid out by width, no separators: icon, name (left), level and
    // time (right-aligned). A column nobody uses takes no room.
    float levelGap = 6 * z;
    std::vector<std::string> names, levels, times;
    float nameW = 0, levelW = 0, timeW = 0;
    for (auto const& effect : effects) {
        names.push_back(!iconsOnly && settings.effectsNames ? effect.name : std::string{});
        levels.push_back(iconsOnly ? std::string{} : fx::levelText(effect.amplifier));
        times.push_back(iconsOnly ? std::string{} : (fx::infinite(effect) ? ui::translated("effectsInfinite") : fx::timeText(effect.ticks)));
        nameW = std::max(nameW, ui::textWidthScaled(context, names.back(), tz));
        levelW = std::max(levelW, ui::textWidthScaled(context, levels.back(), tz));
        timeW = std::max(timeW, ui::textWidthScaled(context, times.back(), tz));
    }
    float nameX = icon + gap, levelX = nameX + (nameW > 0 ? nameW + levelGap : 0);
    float timeX = levelX + (levelW > 0 ? levelW + timeGap : 0);
    float rowW = iconsOnly ? icon : timeX + timeW;
    float boxW = rowW + 2 * padX, boxH = effects.size() * rowH + 2 * padY;
    auto placement = ui::placeElement(width, height, boxW, boxH, element);
    if (card) ui::card(context, placement.x, placement.y, boxW, boxH, cardOpacity);
    float x = placement.x + padX;
    for (size_t i = 0; i < effects.size(); ++i) {
        auto const& effect = effects[i];
        float y = placement.y + padY + i * rowH, textY = y + (rowH - 10 * tz) / 2;
        if (band) {
            auto line = ui::lineBox(x, y, rowW, rowH, z);
            ui::fill(context, line.x, line.y, line.width, line.height, ui::palette::panel, cardOpacity);
        }
        bool warn = settings.effectsWarning && fx::runningOut(effect);
        // The flash is the only running-out warning in icons-only, so it stays
        // on when animations are off (L-481).
        if (auto path = fx::iconPath(effect.id); !path.empty()) {
            float side = fx::borrowedIcon(effect.id) ? fx::borrowedIconUnits * z : icon;
            ui::imageUv(context, path, {std::round(x + (icon - side) / 2), std::round(y + (rowH - side) / 2), side, side},
                        0, 0, 1, 1, iconsOnly && warn ? fx::flashOpacity(effect.ticks) : 1);
        }
        if (!names[i].empty())
            ui::labelScaled(context, x + nameX, textY, nameW, names[i], tz,
                            effect.harmful ? ui::palette::vanilla::heart : ui::palette::text, ui::Align::Left, element.shadow);
        if (!levels[i].empty())
            ui::labelScaled(context, x + levelX, textY, levelW, levels[i], tz, ui::palette::text, ui::Align::Right,
                            element.shadow);
        if (!times[i].empty())
            ui::labelScaled(context, x + timeX, textY, timeW, times[i], tz, warn ? ui::palette::warning : ui::palette::text,
                            ui::Align::Right, element.shadow);
    }
    context.flushText(0, std::nullopt);
    return ui::hud_editor::Box{placement.x, placement.y, boxW, boxH};
}
std::optional<ui::hud_editor::Box> drawTargetCard(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, TargetInfo const& target, Settings::Information const& settings, bool animate) {
    float z = elementZoom(element);
    // The text keeps the standard size or follows the scale (L-357); meters and icons follow the scale.
    float const tz = ui::hudTextZoom(ui::HudElementId::Target, element);
    float lineH = 11 * tz, rowH = std::max(12 * tz, 10 * z + 2 * tz);
    bool card = element.background == ui::ElementBackground::Card;
    float padX = card ? 5 * z : 0, padY = card ? 4 * z : 0;
    CardOptions options;
    options.details = settings.targetStates;
    options.blockData = settings.targetBlockData;
    options.coordinates = settings.targetCoordinates;
    options.distance = settings.targetMeasure;
    options.health = settings.targetHealth == 1 ? Meter::Bar : settings.targetHealth == 2 ? Meter::Number : Meter::Hearts;
    options.armor = settings.targetArmor == 1 ? Meter::Bar : settings.targetArmor == 2 ? Meter::Number : Meter::Icons;
    options.growth = settings.targetGrowth == 1 ? Meter::Number : Meter::Bar;
    int capacity = std::max(0, static_cast<int>((height - 40) / rowH));
    auto rows = cardRows(target, options, static_cast<size_t>(capacity));
    ItemStack rebuilt;
    auto const* stack = settings.targetIcon ? iconStack(target, rebuilt) : nullptr;
    bool icon = stack != nullptr;
    bool texture = settings.targetIcon && !icon && target.icon.kind == IconKind::Texture
        && !target.icon.name.empty();
    float iconSize = icon || texture ? 16 * z : 0, iconGap = icon || texture ? 5 * z : 0;
    // A Hearts row grows by one heart line per further ten hearts.
    auto heightOf = [&](CardRow const& row) {
        return row.meter == Meter::Hearts ? rowH + (std::max(heartLines(row.maximum), 1) - 1) * 8 * z : rowH;
    };
    auto heartsWidth = [&](CardRow const& row) {
        return (std::min(heartSlots(row.maximum), heartsPerLine) * 8 + 1 + 4) * z;
    };
    // A row's item icon (the schematic's expected block), as tall as the text.
    float rowIcon = 10 * tz;
    auto rowStack = [](CardRow const& row) {
        return row.icon.empty() ? nullptr : schematic::items::iconStack(row.icon);
    };
    // Measure.
    std::vector<std::string> labels, values;
    float labelW = 0, valuesW = 0;
    constexpr float barUnits = 48;
    // L-395: a text value wraps past this width (text units), so a sign's or a
    // banner's long value makes the card taller instead of most of the screen wide.
    float const valueCap = 120 * tz;
    for (auto const& row : rows) {
        labels.push_back(row.labelIsKey ? ui::translated(row.label) : row.label);
        values.push_back(row.valueIsKey ? ui::translated(row.value) : row.value);
        labelW = std::max(labelW, ui::textWidthScaled(context, labels.back(), tz));
        float valueW = ui::textWidthScaled(context, values.back(), tz);
        if (row.progress && row.meter == Meter::Bar) valueW += (barUnits + 4) * z;
        if (row.progress && row.meter == Meter::Hearts) valueW += heartsWidth(row);
        if (row.progress && row.meter == Meter::Icons) valueW += (10 * 8 + 1 + 4) * z;
        if (rowStack(row)) valueW += rowIcon + 2 * z;
        if (!row.before.empty())
            valueW += ui::textWidthScaled(context, row.before, tz) + (ui::changeArrowWidth + 3) * tz + 3 * z;
        bool const plain = !row.progress && !rowStack(row) && row.before.empty();
        valuesW = std::max(valuesW, plain ? std::min(valueW, valueCap) : valueW);
    }
    float nameW = ui::textWidthScaled(context, target.name, tz);
    float idW = settings.targetIdentifier ? ui::textWidthScaled(context, target.identifier, tz) : 0;
    float headerTextH = (settings.targetIdentifier ? 2 : 1) * lineH;
    float headerH = std::max(iconSize, headerTextH);
    float headerW = iconSize + iconGap + std::max(nameW, idW);
    float rowsW = rows.empty() ? 0 : labelW + 6 * z + valuesW;
    // L-300: a stored field can be longer than the old cap; the card takes the
    // width it needs, up to most of the screen, rather than cutting the row short.
    float contentW = std::min(std::max(headerW, rowsW), std::max(260.f * z, width * .6f));
    float boxW = contentW + 2 * padX;
    // A stored value can be longer than one line (a sign's four lines, an item
    // list): it wraps inside the card and the row grows by a line per line of
    // text, instead of the card cutting the rest away (L-300).
    std::vector<std::vector<std::string>> valueLines(rows.size());
    float wrapWidth = std::max(40.f * z, contentW - labelW - 6 * z + 2);
    auto measureText = [&](std::string_view part) { return ui::textWidthScaled(context, part, tz); };
    for (size_t i = 0; i < rows.size(); ++i) {
        bool plain = !rows[i].progress && !rowStack(rows[i]) && rows[i].before.empty();
        if (plain && measureText(values[i]) > wrapWidth)
            valueLines[i] = ui::wrapLabel(values[i], wrapWidth, 8, measureText);
        // One line otherwise, also when a first glyph wider than the card wraps to nothing.
        if (valueLines[i].empty()) valueLines[i] = {values[i]};
    }
    // The capacity counts lines, so a wrapped value takes the room of the rows after it.
    size_t const shown = rowsFitting(rows.size(), [&](size_t i) { return valueLines[i].size(); },
                                     static_cast<size_t>(capacity));
    rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(shown), rows.end());
    labels.resize(shown);
    values.resize(shown);
    valueLines.resize(shown);
    auto linesOf = [&](size_t i) { return std::max<size_t>(size_t{1}, valueLines[i].size()); };
    auto rowHeight = [&](size_t i) { return heightOf(rows[i]) + (linesOf(i) - 1) * lineH; };
    float rowsH = 0;
    for (size_t i = 0; i < rows.size(); ++i) rowsH += rowHeight(i);
    float boxH = headerH + (rows.empty() ? 0 : 3 * z + rowsH) + 2 * padY;
    auto placement = ui::placeElement(width, height, boxW, boxH, element);
    ui::hud_editor::Box finalBox{placement.x, placement.y, boxW, boxH};
    if (measureOnly) return finalBox;
    // Ease the card between targets; the content appears once it settles.
    auto identity = target.identifier + "|" + target.name;
    std::optional<ui::hud_editor::Box> background = finalBox;
    if (animate && card && ui::animationsOn(context.mClient)) {
        double now = ui::toastNow();
        if (identity != cardMorph.identity) {
            cardMorph.from = cardMorph.shown;
            cardMorph.start = now;
            cardMorph.identity = identity;
        }
        float t = cardMorph.from ? morphProgress(now - cardMorph.start) : 1.f;
        if (t < 1) {
            auto const& a = *cardMorph.from;
            background = ui::hud_editor::Box{a.x + (finalBox.x - a.x) * t, a.y + (finalBox.y - a.y) * t,
                                             a.w + (finalBox.w - a.w) * t, a.h + (finalBox.h - a.h) * t};
        } else cardMorph.from.reset();
        cardMorph.shown = background;
    }
    if (card) ui::card(context, background->x, background->y, background->w, background->h, cardOpacity);
    if (!cardContentFits(background->x, background->y, background->w, background->h, finalBox.x, finalBox.y,
                         finalBox.w, finalBox.h))
        return finalBox;
    float left = finalBox.x + padX, top = finalBox.y + padY;
    if (icon) {
        inspection::render::drawItemIcon(context, {stack, left, top + (headerH - iconSize) / 2, z, 0, 1.f, true}, 17);
    } else if (texture) {
        auto const& water = schematic::waterColor;
        ui::imageUv(context, target.icon.name, {left, top + (headerH - iconSize) / 2, iconSize, iconSize},
                    target.icon.u0, target.icon.v0, target.icon.u1, target.icon.v1, 1,
                    target.icon.tinted ? ui::Rgb{water.r, water.g, water.b} : ui::palette::white);
    }
    float textX = left + iconSize + iconGap, textW = contentW - iconSize - iconGap;
    float textTop = top + (headerH - headerTextH) / 2;
    // A ghost's name in the ghost's light blue: a block to place, not one that is there.
    ui::labelScaled(context, textX, textTop, textW + 2, target.name, tz,
                    target.ghost ? ui::palette::info : ui::palette::text, ui::Align::Left, element.shadow);
    if (settings.targetIdentifier)
        ui::labelScaled(context, textX, textTop + lineH, textW + 2, target.identifier, tz, ui::palette::faint,
                        ui::Align::Left, element.shadow);
    float y = top + headerH + 3 * z;
    float valueX = left + labelW + 6 * z;
    for (size_t i = 0; i < rows.size(); y += rowHeight(i), ++i) {
        auto const& row = rows[i];
        ui::labelScaled(context, left, y, labelW + 2, labels[i], tz, ui::palette::faint, ui::Align::Left, element.shadow);
        float x = valueX;
        if (row.progress && row.meter == Meter::Bar) {
            // Centered on the text line (as y + 3 at 100 %).
            float barH = 5 * z, barY = y + 5 * tz - barH / 2 + .5f * z, barW = barUnits * z;
            ui::fill(context, x, barY, barW, barH, ui::palette::white, .12f);
            bool health = row.label == "target.health";
            bool armor = row.label == "target.armor";
            ui::fill(context, x, barY, barW * std::clamp(*row.progress, 0.f, 1.f), barH,
                     health ? ui::palette::vanilla::heart : armor ? ui::palette::vanilla::armor : ui::palette::accent);
            x += barW + 4 * z;
        } else if (row.progress && row.meter == Meter::Hearts) {
            heartRows(context, x, y + 5 * tz - 4 * z, z, healthHearts(row.current, row.maximum));
            x += heartsWidth(row);
        } else if (row.progress && row.meter == Meter::Icons) {
            armorRow(context, x, y + 5 * tz - 4 * z, z, hearts(*row.progress));
            x += (10 * 8 + 1 + 4) * z;
        }
        if (auto const* stack = rowStack(row)) {
            if (!drawWaterIcon(context, *stack, std::round(x), std::round(y), rowIcon))
                inspection::render::drawItemIcon(context, {stack, std::round(x), std::round(y), rowIcon / 16}, 17);
            x += rowIcon + 2 * z;
        }
        // Schematic rows in the verifier's colors (the HUD and Check tab use the same).
        auto color = row.tone == Tone::Wrong ? ui::palette::mismatch : row.tone == Tone::State ? ui::palette::warning
            : row.tone == Tone::Missing ? ui::palette::info : row.tone == Tone::Ignored ? ui::palette::dim : ui::palette::text;
        if (!row.before.empty()) {
            float w = ui::textWidthScaled(context, row.before, tz);
            ui::labelScaled(context, x, y, w + 2, row.before, tz, color, ui::Align::Left, element.shadow);
            x += w + 3 * z;
            ui::changeArrow(context, x, y + (1.5f + ui::shapeTextDrop()) * tz, tz, color);
            x += (ui::changeArrowWidth + 3) * tz;
        }
        ui::labelScaled(context, x, y, left + contentW - x + 2, valueLines[i][0], tz, color, ui::Align::Left,
                        element.shadow);
        for (size_t line = 1; line < valueLines[i].size(); ++line)
            ui::labelScaled(context, valueX, y + static_cast<float>(line) * lineH, left + contentW - valueX + 2,
                            valueLines[i][line], tz, color, ui::Align::Left, element.shadow);
    }
    context.flushText(0, std::nullopt);
    return finalBox;
}
// ---- Debug view (BACKLOG L-54) ----
std::string debugHeader() {
    return std::format("Minecraft {} \u00b7 LeviLamina {} \u00b7 Lamium {}", runningGameVersion(), runningLoaderVersion(),
        lamiumVersion());
}
std::string onOffText(bool on) { return ui::translated(on ? "animations.on" : "animations.off"); }
std::string difficultyName(int difficulty) {
    constexpr std::string_view keys[]{"difficulty.peaceful", "difficulty.easy", "difficulty.normal", "difficulty.hard"};
    return ui::translated(keys[static_cast<size_t>(std::clamp(difficulty, 0, 3))]);
}
std::string localizedBiomeName(std::string const& identifier) {
    auto key = biomeTranslationKey(identifier);
    if (key.empty()) return identifier;
    auto name = getI18n().get(key, getI18n().getCurrentLanguage());
    if (!name.empty() && name != key) return name;
    name = ui::translated(key);
    return name == key ? identifier : name;
}
std::optional<std::string> localClock(bool includeDate) {
    std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &now)) return {};
#else
    if (!localtime_r(&now, &local)) return {};
#endif
    auto text = includeDate
        ? formatRealDateTime(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min)
        : formatRealTime(local.tm_hour, local.tm_min);
    return text.empty() ? std::nullopt : std::optional{std::move(text)};
}
BiomeDisplay biomeDisplay(Settings::Information const& settings) {
    if (!settings.biomeId) return BiomeDisplay::Name;
    return settings.biomeIdOnly ? BiomeDisplay::Id : BiomeDisplay::NameAndId;
}
DebugTarget describeTarget(TargetInfo const& info) {
    DebugTarget target;
    target.identifier = info.identifier;
    std::string java;
    for (auto const& detail : info.details) {
        if (detail.kind == DetailKind::Health) java = "Health: " + detail.value;
        else if (detail.kind == DetailKind::Armor)
            java += (java.empty() ? std::string() : " | ") + "Armor: " + detail.value;
    }
    if (java.empty() && !info.states.empty()) {
        java = info.identifier + "[";
        for (size_t i = 0; i < info.states.size(); ++i) java += (i ? ", " : "") + info.states[i];
        java += "]";
    }
    if (!java.empty()) target.javaLines.push_back(std::move(java));
    for (auto const& detail : info.details) {
        std::string line = ui::translated(detail.label) + ": ";
        line += detail.valueIsKey ? ui::translated(detail.value) : detail.value;
        target.gameLines.push_back(std::move(line));
    }
    if (target.gameLines.empty() && !info.states.empty()) {
        std::string line;
        for (size_t i = 0; i < info.states.size(); ++i) line += (i ? ", " : "") + info.states[i];
        target.gameLines.push_back(std::move(line));
    }
    return target;
}
void appendPart(std::string& line, std::string part, std::string_view separator) {
    if (part.empty()) return;
    if (!line.empty()) line += separator;
    line += part;
}
// FreeCamera's pose for readouts that follow the camera (L-124).
std::optional<CameraPose> cameraPose(IClientInstance& client) {
    auto pose = CameraSessions::instance().freeCameraPose(client);
    if (!pose) return {};
    return CameraPose{pose->x, pose->y, pose->z, pose->yaw, pose->pitch};
}
std::optional<DebugValues> collectDebugValues(IClientInstance& client, std::optional<ViewRay> const& ray) {
    auto* player = client.getLocalPlayer();
    if (!player) return std::nullopt;
    DebugValues value;
    value.header = debugHeader();
    value.timing = frameStatistics();
    value.ping = connectionPing(client);
    if (auto const server = serverPerformance::read(); server.state == serverPerformance::State::Values)
        value.server = {true, server.values.ticksPerSecond / 100., server.values.average / 100., server.values.longest / 100.};
    else if (server.state == serverPerformance::State::NoAnswer) value.server = {false};
    auto counts = clientCounters(client);
    value.entities = counts.entities;
    value.chunks = counts.chunks;
    value.particles = counts.particles;
    auto const& options = client.getOptions();
    value.renderDistance = options.getViewDistanceChunks();
    value.maxRenderDistance = options.getMaxViewDistanceChunksRaw();
    value.rayTracing = options.getRayTracing();
    value.vibrantVisuals = options.isVibrantVisualsUserEnabled();
    value.clouds = options.getRenderClouds();
    value.fancySkies = options.getFancySkies();
    value.fullscreen = options.getFullscreen();
    if (int maxFps = options.getDeferredTargetFrameRate(); maxFps > 0) value.maxFps = maxFps;
    auto info = collectPlayerInfo(client, {true, true, true, true, true, true, true, true}, cameraPose(client));
    if (info.present) {
        if (info.camera && info.bodyPosition && info.bodyYaw && info.bodyPitch)
            value.body = DebugValues::Body{info.bodyPosition->x, info.bodyPosition->y, info.bodyPosition->z,
                                           *info.bodyYaw, *info.bodyPitch};
        if (info.position) {
            value.x = info.position->x;
            value.y = info.position->y;
            value.z = info.position->z;
            if (info.dimensionId && slimeChunksIn(*info.dimensionId)) {
                auto chunk = chunkPosition(info.position->x, info.position->z);
                value.slimeChunk = isSlimeChunk(chunk.chunkX, chunk.chunkZ);
            }
        }
        if (info.yaw && info.pitch) {
            value.yaw = info.yaw;
            value.pitch = info.pitch;
        }
        value.dimension = info.dimension.value_or("");
        value.biome = info.biome.value_or("");
        if (info.light) {
            value.skyLight = info.light->sky;
            value.blockLight = info.light->block;
        }
        value.worldTime = info.worldTime;
        value.raining = info.raining;
    }
    if (int difficulty = static_cast<int>(player->getLevel().getDifficulty()); difficulty >= 0 && difficulty <= 3)
        value.difficulty = difficulty;
    if (auto target = collectTargetInfo(client, true, ray)) value.target = describeTarget(*target);
    value.memory = systemMemoryText();
    value.cpu = systemCpuText();
    value.gpu = systemGpuText();
    value.display = systemDisplayText();
    value.os = systemOsText();
    return value;
}
GameText debugGameText(DebugValues const& value) {
    GameText text;
    std::string perf;
    if (value.ping) perf = ui::translated("hudPing", std::format("{} ms", *value.ping));
    if (value.renderDistance) {
        std::string distance = std::format("{}", *value.renderDistance);
        if (value.maxRenderDistance) distance += std::format(" / {}", *value.maxRenderDistance);
        appendPart(perf, ui::translated("debugRenderDistance", distance), " | ");
    }
    text.perf = std::move(perf);
    if (auto const& s = value.server)
        text.server = ui::translated("debugServer", s->answers
            ? ui::translated("debugServerValues", s->ticksPerSecond, s->average, s->longest) : ui::translated("noAnswer"));
    if (value.entities) appendPart(text.counts, ui::translated("debugEntities", *value.entities), " | ");
    if (value.chunks) appendPart(text.counts, ui::translated("debugChunks", *value.chunks), " | ");
    if (value.particles) appendPart(text.counts, ui::translated("debugParticles", *value.particles), " | ");
    if (auto const& k = value.entityKinds)
        text.entityKinds = ui::translated("debugEntityKinds.line", (*k)[0], (*k)[1], (*k)[2], (*k)[3], (*k)[4]);
    if (auto const& types = value.entityTypes; types && !types->top.empty()) {
        text.entityTypes.push_back(ui::translated("debugEntityTypes.head"));
        for (auto const& type : types->top)
            text.entityTypes.push_back(std::format("{} {}", type.name.empty() ? std::string(shortIdentifier(type.id)) : type.name, type.count));
        if (types->moreTypes) text.entityTypes.push_back(ui::translated("debugEntityTypes.more", types->moreTypes, types->moreCount));
    }
    if (value.x && value.y && value.z) {
        text.coordinates = ui::translated("hudXYZ", *value.x, *value.y, *value.z);
        text.blockChunk = ui::translated("debugBlock", static_cast<int>(std::floor(*value.x)),
                             static_cast<int>(std::floor(*value.y)), static_cast<int>(std::floor(*value.z)))
            + " | " + ui::translated("hudChunk", formatChunk(chunkPosition(*value.x, *value.z)))
            + (value.slimeChunk.value_or(false) ? " | " + ui::translated("debugSlimeChunk") : std::string{});
    }
    auto facing = [](float yaw, float pitch) {
        auto key = facingKey(yaw);
        return ui::translated("hudFacing", key ? ui::translated(*key) : ui::translated("unavailable"))
            + " | " + ui::translated("hudRotation", formatRotation(yaw, pitch));
    };
    if (value.yaw && value.pitch) text.facing = facing(*value.yaw, *value.pitch);
    if (auto const& b = value.body) {
        auto camera = ui::translated("hudCameraTag") + " ", player = ui::translated("hudPlayerTag") + " ";
        if (!text.coordinates.empty()) text.coordinates = camera + text.coordinates;
        if (!text.facing.empty()) text.facing = camera + text.facing;
        text.bodyCoordinates = player + ui::translated("hudXYZ", b->x, b->y, b->z);
        text.bodyFacing = player + facing(b->yaw, b->pitch);
    }
    if (value.skyLight && value.blockLight)
        text.light = ui::translated("hudLight", ui::translated("hudLightValues", *value.skyLight, *value.blockLight));
    if (!value.biome.empty()) {
        std::string line = ui::translated("hudBiome", value.biome);
        if (value.difficulty)
            appendPart(line, ui::translated("debugDifficulty", difficultyName(*value.difficulty)), " | ");
        text.biome = std::move(line);
    }
    if (value.worldTime) {
        std::string line = ui::translated("hudTime", dayCount(*value.worldTime), formatClock(*value.worldTime));
        if (value.raining)
            appendPart(line, ui::translated("hudWeather",
                ui::translated(*value.raining ? "weatherRain" : "weatherClear")), " | ");
        appendPart(line, ui::translated("hudMoon", ui::translated(moonPhaseKey(moonPhase(*value.worldTime)))), " | ");
        text.time = std::move(line);
    }
    text.lookAt = ui::translated("debugLook");
    text.client = ui::translated("debugClient");
    text.system = ui::translated("debugSystem");
    if (!value.dimension.empty()) text.dimension = ui::translated("hudDimensionValue", value.dimension);
    if (value.renderDistance) {
        std::string distance = std::format("{}", *value.renderDistance);
        if (value.maxRenderDistance) distance += std::format(" / {}", *value.maxRenderDistance);
        text.renderDistance = ui::translated("debugRenderDistance", distance);
    }
    if (value.rayTracing)
        appendPart(text.visuals, ui::translated("debugRay", onOffText(*value.rayTracing)), " \u00b7 ");
    if (value.vibrantVisuals)
        appendPart(text.visuals, ui::translated("debugVibrantVisuals", onOffText(*value.vibrantVisuals)), " \u00b7 ");
    if (value.fullscreen)
        appendPart(text.screen, ui::translated("debugFullscreen", onOffText(*value.fullscreen)), " \u00b7 ");
    if (value.maxFps) appendPart(text.screen, ui::translated("debugMaxFps", *value.maxFps), " \u00b7 ");
    if (value.clouds) appendPart(text.screen, ui::translated("debugClouds", onOffText(*value.clouds)), " \u00b7 ");
    if (value.fancySkies) appendPart(text.screen, ui::translated("debugSkies", onOffText(*value.fancySkies)), " \u00b7 ");
    if (value.memory) text.memory = ui::translated("debugMemory", *value.memory);
    if (value.cpu) text.cpu = ui::translated("debugCpu", *value.cpu);
    if (value.gpu) text.gpu = ui::translated("debugGpu", *value.gpu);
    if (value.display) text.display = ui::translated("debugDisplay", *value.display);
    if (value.os) text.os = ui::translated("debugOs", *value.os);
    return text;
}
// Fixed to the screen edges like Java's debug screen: the left column hangs
// from the top-left, the right column from the top-right. The panel is not a
// HUD element and is never moved or styled by the layout editor.
void drawDebugColumns(MinecraftUIRenderContext& context, float width, float height,
    std::vector<DebugLine> const& left, std::vector<DebugLine> const& right, bool shadow, float rowHeight, bool band) {
    if (left.empty() && right.empty()) return;
    constexpr float gap = 12;
    float leftW = 0, rightW = 0;
    std::vector<float> leftWidths, rightWidths;
    for (auto const& line : left) leftW = std::max(leftW, leftWidths.emplace_back(ui::labelWidth(context, line.text, 1)));
    for (auto const& line : right) rightW = std::max(rightW, rightWidths.emplace_back(ui::labelWidth(context, line.text, 1)));
    float x = ui::hudInset, y = ui::hudInset;
    // Blank spacer lines get no background, like the empty rows they are.
    auto blank = [](std::string const& text) { return text.find_first_not_of(' ') == std::string::npos; };
    if (band) {
        for (size_t i = 0; i < left.size(); ++i) {
            if (blank(left[i].text)) continue;
            auto line = ui::lineBox(x, y + i * rowHeight, leftWidths[i], rowHeight, 1);
            ui::fill(context, line.x, line.y, line.width, line.height, ui::palette::panel, cardOpacity);
        }
    }
    for (size_t i = 0; i < left.size(); ++i)
        ui::labelScaled(context, x, ui::lineTextTop(y + i * rowHeight, rowHeight, 1, band), leftW + 2, left[i].text, 1,
                        ui::palette::text, ui::Align::Left, shadow);
    if (!right.empty()) {
        float rightX = width - ui::hudInset - rightW - 2;
        auto offset = rightColumnOffset(leftWidths, rightWidths, width - 2 * ui::hudInset - 2, gap);
        if (band) {
            // Right-aligned text ends at the column's right edge.
            for (size_t i = 0; i < right.size(); ++i) {
                if (blank(right[i].text)) continue;
                auto line = ui::lineBox(rightX + rightW + 2 - rightWidths[i], y + (i + offset) * rowHeight, rightWidths[i],
                    rowHeight, 1);
                ui::fill(context, line.x, line.y, line.width, line.height, ui::palette::panel, cardOpacity);
            }
        }
        for (size_t i = 0; i < right.size(); ++i)
            ui::labelScaled(context, rightX, ui::lineTextTop(y + (i + offset) * rowHeight, rowHeight, 1, band), rightW + 2,
                            right[i].text, 1, ui::palette::text, ui::Align::Right, shadow);
    }
    context.flushText(0, std::nullopt);
}
bool infoLineEnabled(Settings::Information const& settings, std::string_view id) {
    if (id == "coordinates") return settings.coordinates;
    if (id == "scaledCoordinates") return settings.scaledCoordinates;
    if (id == "dimension") return settings.dimension;
    if (id == "biome") return settings.biome;
    if (id == "difficulty") return settings.difficulty;
    if (id == "facing") return settings.facing;
    if (id == "yaw") return settings.yaw;
    if (id == "pitch") return settings.pitch;
    if (id == "sprinting") return settings.sprinting;
    if (id == "fps") return settings.fps;
    if (id == "frameTime") return settings.frameTime;
    if (id == "tps") return settings.tps;
    if (id == "mspt") return settings.mspt;
    if (id == "light") return settings.light;
    if (id == "ping") return settings.ping;
    if (id == "rotation") return settings.rotation;
    if (id == "block") return settings.block;
    if (id == "targetBlock") return settings.targetBlock;
    if (id == "chunk") return settings.chunk;
    if (id == "slimeChunk") return settings.slimeChunk;
    if (id == "speed") return settings.speed;
    if (id == "horizontalSpeed") return settings.horizontalSpeed;
    if (id == "verticalSpeed") return settings.verticalSpeed;
    if (id == "time") return settings.time;
    if (id == "realTime") return settings.realTime;
    if (id == "weather") return settings.weather;
    if (id == "moon") return settings.moon;
    return false;
}
// Lines that read the camera's place and angles during FreeCamera (L-124).
bool followsCamera(std::string_view id) {
    for (std::string_view line : {"coordinates", "scaledCoordinates", "block", "targetBlock", "chunk", "slimeChunk", "facing", "yaw",
                                  "pitch", "rotation", "biome", "light", "weather"})
        if (id == line) return true;
    return false;
}
std::optional<std::string> infoLineText(std::string_view id, PlayerInfo const& info,
                                        std::optional<FrameStatistics> timing, std::optional<std::int64_t> ping,
                                        serverPerformance::View const& server,
                                        std::optional<SpeedValues> speed, std::optional<std::string> const& realTime,
                                        BiomeDisplay biomeStyle, std::optional<TargetInfo::BlockPosition> targetBlock) {
    if (id == "coordinates") {
        if (info.position) {
            auto const& p = *info.position;
            return ui::translated("hudExactPosition", p.x, p.y, p.z);
        }
        return ui::translated("hudCoordinates", ui::translated("unavailable"));
    }
    if (id == "scaledCoordinates") {
        if (info.position && info.dimensionId) {
            auto const& p = *info.position;
            if (auto scaled = scaledPosition(p.x, p.y, p.z, *info.dimensionId)) {
                auto dimension = scaled->destination == ScaledDimension::Nether ? "dimension.nether" : "dimension.overworld";
                return ui::translated("hudScaledCoordinates", ui::translated(dimension), scaled->x, scaled->y, scaled->z);
            }
        }
        return ui::translated("hudScaledCoordinatesRow", ui::translated("unavailable"));
    }
    if (id == "dimension") {
        // Name display (L-445) names the dimension as it does the biome.
        if (!info.dimension) return ui::translated("hudDimensionValue", ui::translated("unavailable"));
        return ui::translated("hudDimensionValue", info.dimensionIdentifier ? formatBiomeValue(*info.dimension, *info.dimensionIdentifier, biomeStyle) : *info.dimension);
    }
    if (id == "biome") {
        if (!info.biome) return ui::translated("hudBiome", ui::translated("unavailable"));
        return ui::translated("hudBiome", formatBiomeValue(localizedBiomeName(*info.biome), *info.biome, biomeStyle));
    }
    if (id == "difficulty")
        return ui::translated("debugDifficulty", info.difficulty ? difficultyName(*info.difficulty)
                                                                  : ui::translated("unavailable"));
    if (id == "facing") {
        auto key = info.yaw ? facingKey(*info.yaw) : std::nullopt;
        return ui::translated("hudFacing", key ? ui::translated(*key) : ui::translated("unavailable"));
    }
    if (id == "yaw") return ui::translated("hudYaw", info.yaw ? formatAngle(*info.yaw) : ui::translated("unavailable"));
    if (id == "pitch") return ui::translated("hudPitch", info.pitch ? formatAngle(*info.pitch) : ui::translated("unavailable"));
    if (id == "sprinting") return info.sprinting && *info.sprinting ? std::optional{ui::translated("hudSprinting")} : std::nullopt;
    if (id == "fps")
        return ui::translated("hudFps", timing ? std::format("{:.0f}", timing->fps) : ui::translated("unavailable"));
    if (id == "frameTime")
        return ui::translated("hudFrameTime",
            timing ? std::format("{:.1f} ms", timing->milliseconds) : ui::translated("unavailable"));
    if (id == "tps" || id == "mspt") {
        bool const rate = id == "tps";
        auto const value = rate ? server.values.ticksPerSecond : server.values.average;
        return ui::translated(rate ? "hudTps" : "hudMspt",
            server.state == serverPerformance::State::Values ? std::format("{:.1f}", value / 100.)
                : ui::translated(server.state == serverPerformance::State::NoAnswer ? "noAnswer" : "unavailable"));
    }
    if (id == "light")
        return ui::translated("hudLight", info.light ? ui::translated("hudLightValues", info.light->sky, info.light->block)
                                                     : ui::translated("unavailable"));
    if (id == "ping") return ui::translated("hudPing", ping ? std::format("{} ms", *ping) : ui::translated("unavailable"));
    if (id == "rotation")
        return ui::translated("hudRotation", info.yaw && info.pitch ? formatRotation(*info.yaw, *info.pitch)
                                                                      : ui::translated("unavailable"));
    if (id == "block") {
        if (!info.position) {
            auto na = ui::translated("unavailable");
            return ui::translated("hudBlock", na, na, na);
        }
        auto const& p = *info.position;
        return ui::translated("hudBlock", static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)),
            static_cast<int>(std::floor(p.z)));
    }
    // Hidden with nothing aimed at, like Sprinting while walking (L-219).
    if (id == "targetBlock") {
        if (!targetBlock) return std::nullopt;
        return ui::translated("hudTargetBlock", targetBlock->x, targetBlock->y, targetBlock->z);
    }
    if (id == "chunk") {
        if (!info.position) return ui::translated("hudChunk", ui::translated("unavailable"));
        return ui::translated("hudChunk", formatChunk(chunkPosition(info.position->x, info.position->z)));
    }
    // Only the Overworld has slime chunks; the line goes elsewhere.
    if (id == "slimeChunk") {
        if (info.dimensionId && !slimeChunksIn(*info.dimensionId)) return std::nullopt;
        if (!info.position || !info.dimensionId) return ui::translated("hudSlimeChunk", ui::translated("unavailable"));
        auto chunk = chunkPosition(info.position->x, info.position->z);
        return ui::translated("hudSlimeChunk", ui::translated(isSlimeChunk(chunk.chunkX, chunk.chunkZ) ? "hudSlimeYes" : "hudSlimeNo"));
    }
    if (id == "speed")
        return ui::translated("hudSpeed", speed ? formatSpeed(speed->total) : ui::translated("unavailable"));
    if (id == "horizontalSpeed")
        return ui::translated("hudHorizontalSpeed", speed ? formatSpeed(speed->horizontal) : ui::translated("unavailable"));
    if (id == "verticalSpeed")
        return ui::translated("hudVerticalSpeed", speed ? formatSpeed(speed->vertical) : ui::translated("unavailable"));
    if (id == "time") {
        if (!info.worldTime) return ui::translated("hudTime", ui::translated("unavailable"), "");
        return ui::translated("hudTime", dayCount(*info.worldTime), formatClock(*info.worldTime));
    }
    if (id == "realTime")
        return ui::translated("hudRealTime", realTime.value_or(ui::translated("unavailable")));
    if (id == "weather") {
        if (!info.raining) return ui::translated("hudWeather", ui::translated("unavailable"));
        return ui::translated("hudWeather", ui::translated(*info.raining ? "weatherRain" : "weatherClear"));
    }
    if (id == "moon") {
        if (!info.worldTime) return ui::translated("hudMoon", ui::translated("unavailable"));
        return ui::translated("hudMoon", ui::translated(moonPhaseKey(moonPhase(*info.worldTime))));
    }
    return {};
}
}
// The durability bar and stack count over a slot icon, as in inventory slots.
void slotDecorations(MinecraftUIRenderContext& context, ItemStack const& stack, offhand::Box icon, float unit) {
    if (!stack.mItem) return;
    int maxDamage = static_cast<int>(stack.mItem->getMaxDamage());
    if (inspection::render::shouldShowDurabilityBar(stack.isDamageableItem(), stack.getDamageValue(), maxDamage)) {
        // Vanilla's bar geometry in icon units, scaled with the slot.
        float ratio = inspection::render::durabilityRatio(stack.getDamageValue(), maxDamage);
        auto back = inspection::render::durabilityBackground({0, 0, 16, 16});
        auto front = inspection::render::durabilityForeground(back, ratio);
        auto color = inspection::render::durabilityColor(ratio);
        ui::fill(context, icon.x + back.x0 * unit, icon.y + back.y0 * unit, back.width() * unit, back.height() * unit,
                 ui::palette::shade);
        if (front.width() > 0)
            ui::fill(context, icon.x + front.x0 * unit, icon.y + front.y0 * unit, front.width() * unit,
                     front.height() * unit, ui::Rgb{color.r, color.g, color.b});
    }
    if (stack.mCount > 1) slotCount(context, icon, unit, stack.mCount);
}
std::string biomeName(std::string const& identifier) { return localizedBiomeName(identifier); }
// ---- Inventory grid and used-slot counter (L-127, docs/demos/inventory-hud.html) ----
// Copies for this frame only: the renderer must not replay a pickup squash.
struct InventorySample {
    std::array<ItemStack, inventoryHud::slotCount> stacks;
    std::array<bool, inventoryHud::slotCount> occupied{};
    std::array<int, inventoryHud::slotCount> frames{};
};
std::optional<InventorySample> sampleInventory(IClientInstance& client, bool preview) {
    auto* player = client.getLocalPlayer();
    if (!player && !preview) return std::nullopt;
    InventorySample sample;
    if (player) {
        auto& inventory = player->getInventory();
        for (int slot = 0; slot < inventoryHud::slotCount; ++slot) {
            auto const& stack = inventory.getItem(slot);
            if (stack.isNull() || stack.mCount <= 0 || !stack.mItem) continue;
            auto i = static_cast<size_t>(slot);
            sample.stacks[i] = stack;
            sample.stacks[i].mShowPickUp = false;
            sample.stacks[i].mWasPickedUp = false;
            sample.occupied[i] = true;
            static std::array<KeptFrame, inventoryHud::slotCount> kept;
            sample.frames[i] = iconFrame(player, stack, player->mInventory && slot == player->mInventory->mSelected, kept[i]);
        }
    }
    if (preview && std::none_of(sample.occupied.begin(), sample.occupied.end(), [](bool b) { return b; })) {
        // The layout editor needs something to place with an empty inventory.
        std::pair<char const*, int> examples[]{{"minecraft:cobblestone", 64}, {"minecraft:oak_log", 23}, {"minecraft:torch", 40},
                                                {"minecraft:diamond_pickaxe", 1}, {"minecraft:bread", 9}};
        int slot = 9;
        for (auto [name, count] : examples) {
            auto i = static_cast<size_t>(slot);
            try { sample.stacks[i].reinit(name, count, 0); } catch (...) { continue; }
            sample.occupied[i] = !sample.stacks[i].isNull();
            slot += 4;
        }
    }
    return sample;
}
// The offhand item in a slot that looks like the hotbar's own (L-75). It starts
// beside the hotbar and is placed like any element (L-522).
std::optional<ui::hud_editor::Box> drawOffhandSlot(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, Settings::Information const& settings, bool preview) {
    auto* player = context.mClient.getLocalPlayer();
    if (!player && !preview) return std::nullopt;
    ItemStack const* source = player ? &player->getOffhandSlot() : nullptr;
    bool const holding = source && !source->isNull() && source->mCount > 0 && source->mItem;
    // The editor shows the empty frame too, or there would be nothing to place.
    if (!preview && !offhand::shown(settings.offhandSlot, holding, settings.offhandSlotEmpty)) return std::nullopt;
    bool const beside = element.anchor == ui::Anchor::BesideHotbar;
    auto const known = editorHotbar(width, height);
    offhand::Box hotbar{known.x, known.y, known.w, known.h};
    if (beside && !preview) {
        if (!hotbarNow.box) { logPlacement(hotbarNow, std::nullopt, {width, height}); return std::nullopt; }
        hotbar = *hotbarNow.box;
    }
    auto const placed = offhand::besideHotbar(element, hotbar, width, height);
    if (!placed) { if (!preview) logPlacement(hotbarNow, std::nullopt, {width, height}); return std::nullopt; }
    float const unit = offhand::hotbarUnit(hotbar) * elementZoom(element), side = offhand::slotUnits * unit;
    auto const at = ui::placeElement(width, height, side, side, *placed);
    offhand::Box const slot{at.x, at.y, side, side};
    if (beside && !preview) logPlacement(hotbarNow, slot, {width, height});
    // The hotbar's own pieces: a cap on each side of one slot image.
    ui::images(context, "textures/ui/hotbar_start_cap", {{slot.x, slot.y, unit, slot.h}}, .65f);
    ui::images(context, "textures/ui/hotbar_0", {{slot.x + unit, slot.y, 20 * unit, slot.h}});
    ui::images(context, "textures/ui/hotbar_end_cap", {{slot.x + 21 * unit, slot.y, unit, slot.h}}, .65f);
    ui::hud_editor::Box const drawn{slot.x, slot.y, slot.w, slot.h};
    if (!holding) return drawn;
    // A copy for this frame only: the renderer must not replay a pickup squash.
    ItemStack stack = *source;
    stack.mShowPickUp = false;
    stack.mWasPickedUp = false;
    // Beside the hotbar unrounded like the hotbar's own icons (see iconBox); elsewhere on whole
    // units, as layered icons show seams between them.
    auto icon = offhand::iconBox(slot);
    if (!beside) { icon.x = std::round(icon.x); icon.y = std::round(icon.y); }
    // Compasses and clocks pick their frame as in an inventory slot.
    int const frame = stack.mItem->getAnimationFrameFor(player, false, &stack, true);
    inspection::render::drawItemIcon(context, {&stack, icon.x, icon.y, unit, frame, 1.f, true}, 17);
    slotDecorations(context, stack, icon, unit);
    return drawn;
}
std::optional<ui::hud_editor::Box> drawInventoryGrid(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, InventorySample const& sample, bool hotbar) {
    namespace inv = inventoryHud;
    float z = elementZoom(element);
    bool card = element.background == ui::ElementBackground::Card;
    float pad = card ? 3 * z : 0;
    float cell = inv::slotSize * z;
    float gridW = 9 * cell, gridH = inv::gridHeight(hotbar, cell);
    float boxW = gridW + 2 * pad, boxH = gridH + 2 * pad;
    auto placement = ui::placeElement(width, height, boxW, boxH, element);
    auto rows = inv::gridRows(hotbar);
    if (card) ui::card(context, placement.x, placement.y, boxW, boxH, cardOpacity);
    // Whole GUI units, as in inventory slots: layered icons (dyed leather)
    // show seams between their layers at fractional positions.
    float left = std::round(placement.x + pad), top = std::round(placement.y + pad);
    std::vector<inspection::render::IconAt> icons;
    std::vector<std::pair<ItemStack const*, offhand::Box>> drawn;
    for (size_t row = 0; row < rows.size(); ++row)
        for (size_t column = 0; column < rows[row].size(); ++column) {
            auto i = static_cast<size_t>(rows[row][column]);
            float x = left + column * cell, y = top + inv::rowTop(static_cast<int>(row), cell);
            // Every slot has a faint frame around the whole cell, clear of the
            // icon; empty ones show only that (look D, 2026-10-11).
            ui::frame(context, x, y, cell, cell, ui::palette::text, .18f);
            if (!sample.occupied[i]) continue;
            float const inset = (inv::slotSize - 16) / 2 * z;
            offhand::Box icon{std::round(x + inset), std::round(y + inset), 16 * z, 16 * z};
            icons.push_back({&sample.stacks[i], icon.x, icon.y, z, sample.frames[i], 1.f, true});
            drawn.push_back({&sample.stacks[i], icon});
        }
    inspection::render::drawItemIcons(context, icons, 17);
    for (auto [stack, icon] : drawn) slotDecorations(context, *stack, icon, z);
    // How full a shulker box is and its only kind of item, as in the game's slots (L-514, L-494).
    auto const snapshot = Runtime::instance().snapshot();
    if (snapshot->inspection.containerPreviews && (snapshot->inspection.shulkerSlotItem || snapshot->inspection.shulkerFullness)) {
        bool const bar = snapshot->inspection.shulkerFullness;
        std::vector<inspection::slot_item::CornerItem> corners;
        for (auto [stack, icon] : drawn) {
            auto const inside = inspection::slot_item::contentsOf(*stack);
            if (snapshot->inspection.shulkerSlotItem && inside.only)
                corners.push_back({inside.only, bar ? inspection::slot_item::overBar(icon.x, icon.y, icon.w, icon.h, inspection::slot_item::pixelsPerUnit(context))
                                                    : inspection::slot_item::wholeCorner(icon.x, icon.y, icon.w, icon.h)});
            if (bar) inspection::slot_item::drawFullness(context, icon.x, icon.y, icon.w, inside);
        }
        inspection::slot_item::drawCorners(context, corners);
    }
    context.flushText(0, std::nullopt);
    return ui::hud_editor::Box{placement.x, placement.y, boxW, boxH};
}
std::optional<ui::hud_editor::Box> drawUsedSlots(MinecraftUIRenderContext& context, float width, float height,
    ui::HudElement const& element, InventorySample const& sample, bool hotbar) {
    auto usage = inventoryHud::usedSlots(sample.occupied, hotbar);
    bool full = usage.used >= usage.total;
    // One line: a row as tall as the text keeps the card's padding even.
    return drawElement(context, width, height, element,
                       {{std::format("{}/{}", usage.used, usage.total), std::nullopt, full ? ui::palette::warning : ui::palette::text}},
                       ui::lineGlyphHeight + 1);
}
// ---- Player list (L-128, docs/demos/player-list.html) ----
// Face, name, host crown, platform, dimension and distance in aligned columns:
// each list column is laid out once from its widest cells.
std::optional<ui::hud_editor::Box> drawPlayerList(MinecraftUIRenderContext& context, float width, float height,
                                                  ui::HudElement const& element, Settings::Information const& settings,
                                                  float rowUnits) {
    namespace list = playerList;
    auto rows = list::collect(context.mClient, settings.playerListPing);
    if (rows.empty()) return std::nullopt;
    float zoom = elementZoom(element);
    // Names and numbers keep the standard size or follow the scale (L-357); faces and marks follow the scale.
    float const tz = ui::hudTextZoom(ui::HudElementId::PlayerList, element);
    float rowHeight = std::max(rowUnits, 10.f) * std::max(zoom, tz), icon = 8 * zoom, gap = 3 * zoom, columnGap = 10 * zoom;
    bool card = element.background == ui::ElementBackground::Card, band = element.background == ui::ElementBackground::Line;
    float padX = card ? 5 * zoom : band ? ui::lineSidePadding * zoom : 0, padY = card ? 3 * zoom : 0;
    auto measure = [&](std::string const& text) { return ui::labelWidth(context, text, tz); };
    float platformWidth = 0, distanceWidth = 0, longestName = 0;
    for (auto const& row : rows) {
        longestName = std::max(longestName, measure(row.name));
        if (settings.playerListPlatform) platformWidth = std::max(platformWidth, measure(std::string(list::platformText(row.platform))));
        if (settings.playerListDistance && row.distance && !row.self)
            distanceWidth = std::max(distanceWidth, measure(list::distanceText(*row.distance)));
        else if (settings.playerListDistance && !row.self && !row.distance && row.dimensionCurrent)
            distanceWidth = std::max(distanceWidth, measure("-"));
    }
    if (settings.playerListDistance) distanceWidth = std::max(distanceWidth, measure("-"));
    bool const pings = std::ranges::any_of(rows, [](auto const& row) { return row.ping.has_value(); });
    auto columnWidth = [&](float nameWidth) {
        float w = icon + gap + nameWidth + gap + icon;
        if (settings.playerListPlatform) w += gap + platformWidth;
        if (settings.playerListDimension) w += gap + icon;
        if (settings.playerListDistance) w += gap + distanceWidth;
        if (pings) w += gap + list::pingWidth * zoom;
        return w;
    };
    // Names stop at about 16 characters; 10 when even one column does not fit.
    float available = std::max(0.f, width - 8 - 2 * padX);
    float nameWidth = std::min(longestName, 96 * tz);
    auto grid = list::plan(static_cast<int>(rows.size()), columnWidth(nameWidth), columnGap, available);
    if (grid.columns == 1 && columnWidth(nameWidth) > available) {
        nameWidth = std::min(longestName, 60 * tz);
        grid = list::plan(static_cast<int>(rows.size()), columnWidth(nameWidth), columnGap, available);
    }
    float colWidth = columnWidth(nameWidth);
    int firstColumnRows = std::min(grid.shown, grid.perColumn);
    bool more = grid.shown < static_cast<int>(rows.size());
    auto header = ui::translated("playerList.count", static_cast<int>(rows.size()));
    std::string status; // Left out with nothing to say
    if (settings.playerListStatus) {
        auto const ping = connectionPing(context.mClient);
        auto const server = serverPerformance::read();
        bool const known = server.state == serverPerformance::State::Values;
        status = list::statusLine(ping ? ui::translated("playerList.ping", *ping) : std::string(),
                                  known ? std::optional(server.values.ticksPerSecond / 100.) : std::nullopt,
                                  known ? std::optional(server.values.average / 100.) : std::nullopt);
    }
    float const statusGap = 5 * zoom; // As far under the rule as the rows end above it
    float contentWidth = std::max({grid.columns * colWidth + (grid.columns - 1) * columnGap, measure(header), measure(status)});
    float boxWidth = contentWidth + 2 * padX;
    float boxHeight = (1 + firstColumnRows + (more ? 1 : 0)) * rowHeight + (status.empty() ? 0 : statusGap + rowHeight) + 2 * padY;
    auto at = ui::placeElement(width, height, boxWidth, boxHeight, element);
    if (measureOnly) return ui::hud_editor::Box{at.x, at.y, boxWidth, boxHeight};
    if (card) ui::card(context, at.x, at.y, boxWidth, boxHeight, cardOpacity);
    float left = at.x + padX, top = at.y + padY;
    auto textTop = [&](float y) { return ui::lineTextTop(y, rowHeight, tz, band); };
    auto bandAt = [&](float x, float y, float w) {
        if (!band) return;
        auto line = ui::lineBox(x, y, w, rowHeight, zoom);
        ui::fill(context, line.x, line.y, line.width, line.height, ui::palette::panel, cardOpacity);
    };
    bandAt(left, top, measure(header));
    ui::labelScaled(context, left, textTop(top), measure(header) + 2, header, tz, ui::palette::dim, ui::Align::Left,
                    element.shadow);
    static char const* const dimensionBlocks[] = {"minecraft:grass_block", "minecraft:netherrack", "minecraft:end_stone"};
    for (int i = 0; i < grid.shown; ++i) {
        auto const& row = rows[static_cast<size_t>(i)];
        float x = left + (i / grid.perColumn) * (colWidth + columnGap);
        float y = top + (1 + i % grid.perColumn) * rowHeight;
        // Icons share the text's line (8 units tall), not the row's middle.
        float iconTop = textTop(y) + (8 * tz - icon) / 2;
        bandAt(x, y, colWidth);
        if (row.face >= 0) map::faces::draw(context, row.face, x + icon / 2, iconTop + icon / 2, icon, 1);
        x += icon + gap;
        auto name = list::fitName(row.name, nameWidth, measure);
        ui::labelScaled(context, x, textTop(y), nameWidth + 2, name, tz, row.self ? ui::palette::accent : ui::palette::text,
                        ui::Align::Left, element.shadow);
        x += nameWidth + gap;
        if (auto mark = list::permissionTexture(row.permission, settings.playerListMembers); !mark.empty())
            ui::images(context, mark, {{x, iconTop, icon, icon}});
        x += icon;
        if (settings.playerListPlatform) {
            x += gap;
            ui::labelScaled(context, x, textTop(y), platformWidth + 2, std::string(list::platformText(row.platform)), tz,
                            row.platform < 0 ? ui::palette::faint : ui::palette::dim, ui::Align::Left, element.shadow);
            x += platformWidth;
        }
        if (settings.playerListDimension) {
            x += gap;
            if (row.dimension && *row.dimension >= 0 && *row.dimension < 3) {
                ItemStack stack;
                try { stack.reinit(dimensionBlocks[*row.dimension], 1, 0); } catch (...) { stack = ItemStack(); }
                stack.mShowPickUp = false;
                stack.mWasPickedUp = false;
                // Faded: where they were last seen, not where they are now.
                if (!stack.isNull())
                    inspection::render::drawItemIcon(context, {&stack, x, iconTop, icon / 16, 0, row.dimensionCurrent ? 1.f : .4f}, 17);
            }
            x += icon;
        }
        if (settings.playerListDistance && !row.self) {
            x += gap;
            // Players in another dimension or unknown ones: no distance, a dash only in yours.
            std::string text = row.distance ? list::distanceText(*row.distance) : row.dimensionCurrent ? std::string("-") : std::string();
            if (!text.empty())
                ui::labelScaled(context, x, textTop(y), distanceWidth, text, tz,
                                row.distance ? ui::palette::dim : ui::palette::faint, ui::Align::Right, element.shadow);
        }
        if (row.ping) {
            int const lit = list::pingLit(*row.ping);
            auto const color = lit >= 4 ? ui::palette::accent : lit >= 2 ? ui::palette::warning : ui::palette::dangerEdge;
            float const end = left + (i / grid.perColumn) * (colWidth + columnGap) + colWidth - list::pingWidth * zoom;
            for (int step = 0; step < list::pingSteps; ++step) {
                auto const bar = list::pingStep(step);
                bool const on = step < lit;
                ui::fill(context, end + bar.x * zoom, iconTop + bar.y * zoom, zoom, bar.height * zoom, on ? color : ui::palette::faint,
                         on ? 1.f : .45f);
            }
        }
    }
    if (more) {
        auto rest = ui::translated("playerList.more", static_cast<int>(rows.size()) - grid.shown);
        float y = top + (1 + firstColumnRows) * rowHeight;
        bandAt(left, y, measure(rest));
        ui::labelScaled(context, left, textTop(y), measure(rest) + 2, rest, tz, ui::palette::dim, ui::Align::Left,
                        element.shadow);
    }
    if (!status.empty()) {
        float const line = top + (1 + firstColumnRows + (more ? 1 : 0)) * rowHeight, y = line + statusGap;
        float const w = measure(status), x = left + (contentWidth - w) / 2;
        if (card) ui::fill(context, left, line + zoom, contentWidth, zoom, ui::palette::white, ui::opacity::rule);
        bandAt(x, y, w);
        ui::labelScaled(context, x, textTop(y), w + 2, status, tz, ui::palette::dim, ui::Align::Left, element.shadow);
    }
    context.flushText(0, std::nullopt);
    return ui::hud_editor::Box{at.x, at.y, boxWidth, boxHeight};
}
#if defined(LAMIUM_HUD_EDITOR_TRACE) || defined(LAMIUM_FRAME_PROFILE)
// Time per part of drawHud: summed until the HUD editor's trace takes it, and
// given to the frame profile as its HUD parts.
namespace {
#ifdef LAMIUM_HUD_EDITOR_TRACE
std::array<double, hudTraceSections> traceMs{};
#endif
std::chrono::steady_clock::time_point traceAt;
int traceSection = 0;
void traceStep(int next) {
    auto now = std::chrono::steady_clock::now();
#ifdef LAMIUM_HUD_EDITOR_TRACE
    traceMs[static_cast<size_t>(traceSection)] += std::chrono::duration<double, std::milli>(now - traceAt).count();
#endif
#ifdef LAMIUM_FRAME_PROFILE
    stages::add(stages::hudPart(traceSection),
                static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now - traceAt).count()));
#endif
    traceAt = now;
    traceSection = next;
#ifdef LAMIUM_FRAME_PROFILE
    stages::hudPartNow = next;
#endif
}
}
#ifdef LAMIUM_HUD_EDITOR_TRACE
std::array<double, hudTraceSections> takeHudTrace() { return std::exchange(traceMs, {}); }
#endif
#define HUD_TRACE(n) traceStep(n)
#else
#define HUD_TRACE(n)
#endif
ui::hud_editor::Boxes drawHud(MinecraftUIRenderContext& context, float width, float height,
                              Settings::Information const& preferences, HudPreview const* preview) {
#if defined(LAMIUM_HUD_EDITOR_TRACE) || defined(LAMIUM_FRAME_PROFILE)
    traceAt = std::chrono::steady_clock::now();
    traceSection = 0;
#ifdef LAMIUM_FRAME_PROFILE
    stages::hudPartNow = 0;
    struct TraceEnd { ~TraceEnd() { traceStep(0); stages::hudPartNow = -1; } } traceEnd;
#else
    struct TraceEnd { ~TraceEnd() { traceStep(0); } } traceEnd;
#endif
#endif
    ui::hud_editor::Boxes boxes;
    auto box = [&](ui::HudElementId id) -> auto& { return boxes[static_cast<size_t>(id)]; };
    auto settings = preferences;
    auto const snapshot = Runtime::instance().snapshot();
    auto const& runtime = *snapshot;
    cardOpacity = static_cast<float>(runtime.ui.hudBackgroundOpacity) / 100.f;
    auto const& hud = preview ? preview->layout : runtime.hud;
    // Scoped to one element's draw call; false again when it returns.
    struct Measuring {
        Measuring(HudPreview const* preview, ui::HudElementId id) { measureOnly = preview && preview->outline[static_cast<size_t>(id)]; }
        ~Measuring() { measureOnly = false; }
    };
    struct Fading {
        std::optional<ui::DrawOpacity> scope;
        Fading(HudPreview const* preview, ui::HudElementId id) {
            if (float value = preview ? preview->opacity[static_cast<size_t>(id)] : 1; value < 1) scope.emplace(value);
        }
    };
    auto skipped = [&](ui::HudElementId id) { return preview && preview->hidden[static_cast<size_t>(id)]; };
    if (preview && !skipped(ui::HudElementId::Chat)) {
        Fading fading{preview, ui::HudElementId::Chat};
        box(ui::HudElementId::Chat) = chatPosition::preview(context, width, height, hud.chat);
    }
    if (preview && !skipped(ui::HudElementId::Scoreboard)) {
        Fading fading{preview, ui::HudElementId::Scoreboard};
        box(ui::HudElementId::Scoreboard) = scoreboardPosition::preview(context, width, height, hud.scoreboard,
            preview->outline[static_cast<size_t>(ui::HudElementId::Scoreboard)]);
    }
    if (preview && !skipped(ui::HudElementId::BossBars)) {
        Fading fading{preview, ui::HudElementId::BossBars};
        box(ui::HudElementId::BossBars) = bossBarPosition::preview(context, width, height, hud.bossBars,
            preview->outline[static_cast<size_t>(ui::HudElementId::BossBars)]);
    }
    // The game's paper doll (L-309): in play Lamium only says where its
    // control goes; the editor, where the game draws none, shows a stand-in.
    if (preview || settings.placesPaperDoll()) {
        float zoom = elementZoom(hud.paperDoll);
        float dollW = paperDoll::placedWidth * zoom, dollH = paperDoll::placedHeight * zoom;
        auto at = ui::placeElement(width, height, dollW, dollH, hud.paperDoll);
        ui::hud_editor::Box placed{at.x, at.y, dollW, dollH};
        if (!preview) debugVanilla::placeDoll(paperDoll::controlCenter(at.x, at.y, zoom), zoom);
        if (!skipped(ui::HudElementId::PaperDoll)) {
            box(ui::HudElementId::PaperDoll) = placed;
            if (preview) {
                Fading fading{preview, ui::HudElementId::PaperDoll};
                auto parts = paperDoll::figure({placed.x, placed.y, placed.w, placed.h});
                for (size_t i = 0; i < parts.size(); ++i)
                    ui::fill(context, parts[i].x, parts[i].y, parts[i].w, parts[i].h,
                             i == 0 ? ui::palette::text : i < 4 ? ui::palette::dim : ui::palette::faint, .7f);
            }
        }
    } else debugVanilla::placeDoll(std::nullopt);
    auto viewRay = [&](double reach) -> std::optional<ViewRay> {
        auto* player = context.mClient.getLocalPlayer();
        if (!player) return std::nullopt;
        auto const& height = player->getDimension().mHeightRange;
        auto inHeight = [&](double y, double dy) { return schematic::reachInHeight(y, dy, reach, height->mMin, height->mMax); };
        if (auto view = CameraSessions::instance().detachedViewRay(context.mClient))
            return ViewRay{view->x, view->y, view->z, view->dx, view->dy, view->dz, inHeight(view->y, view->dy), true};
        auto eye = playerEye(*player);
        auto direction = player->getViewVector();
        return ViewRay{eye.x, eye.y, eye.z, direction.x, direction.y, direction.z, inHeight(eye.y, direction.y)};
    };
    auto cardReach = [&] {
        return targetReach(settings.targetDistance, settings.targetFullRange, context.mClient.getOptions().getViewDistanceChunks());
    };
    // Vanilla Hide HUD (F1) hides every element; recording and death
    // tracking (playFrame) keep running (L-107).
    bool hidden = !preview && (context.mClient.getOptions().getHideHud() || camera::freeCameraHide::hudHidden());
    if (settings.debug && !hidden && !preview) {
        // No player, no panel: invented values would read as real ones.
        if (auto values = [&] { LAMIUM_STAGE(DebugRead); return collectDebugValues(context.mClient, viewRay(cardReach())); }()) {
            {
                LAMIUM_STAGE(DebugCounters);
                auto counts = clientCounters(context.mClient);
                if (settings.debugEntityKinds) values->entityKinds = counts.entityKinds;
                if (size_t limit = settings.debugEntityTypes == 2 ? 10 : settings.debugEntityTypes == 1 ? 5 : 0; limit)
                    values->entityTypes = summarizeTypes(counts.entityTypes, limit);
            }
            auto style = settings.debugLabels == 1 ? DebugLabel::JavaF3 : DebugLabel::GameStandard;
            auto columns = [&] { LAMIUM_STAGE(DebugBuild); return buildDebugColumns(*values, style, debugGameText(*values)); }();
            LAMIUM_STAGE(DebugDraw);
            drawDebugColumns(context, width, height, columns.left, columns.right, settings.debugShadow,
                             static_cast<float>(runtime.ui.hudRowHeight), settings.debugBackground == 1);
        }
    }
    // Under every HUD element: they point into the world. What else runs each
    // frame of play (recording, arrivals, notices) is playFrame's, before this.
    if (!preview) map::markers::draw(context, width, height, runtime.map);
    if (hidden) {
        cardMorph = {};
        return boxes;
    }
    // Drawn first so every other element sits on top of the map.
    HUD_TRACE(1);
    if (skipped(ui::HudElementId::Minimap)) {}
    else if (preview || (runtime.map.minimap && !(settings.debug && runtime.map.debugHide))) {
        Fading fading{preview, ui::HudElementId::Minimap};
        box(ui::HudElementId::Minimap) = map::drawMinimap(context, width, height, hud.minimap, runtime.map, preview != nullptr, cardOpacity);
    }
    else if (!runtime.map.minimap) map::drawMinimap(context, width, height, hud.minimap, runtime.map, false);
    HUD_TRACE(2);
    if (skipped(ui::HudElementId::Status)) {}
    // The element's switch hides all of it, the restriction lines included.
    else if (preview || runtime.ui.automationStatus) {
        std::vector<ElementLine> lines;
        if (runtime.ui.automationStatus) {
            // One line per switched-on button: "Auto Attack: Periodic", marked
            // when gameplay input is not Lamium's to drive right now.
            bool paused = interaction::periodic::paused(context.mClient);
            auto const& value = runtime.interaction;
            for (auto [on, mode, trigger, feature] : {
                     std::tuple{value.autoAttack, value.attackMode, value.attackHeldOnly, "feature.periodicAttack"},
                     std::tuple{value.autoUse, value.useMode, value.useHeldOnly, "feature.periodicUse"}}) {
                if (!on) continue;
                auto text = ui::translated(feature) + ": " + interaction::autoModeText(mode, trigger);
                if (paused) text += " " + ui::translated("autoPaused");
                lines.push_back({std::move(text), paused ? ui::palette::dim : ui::palette::accent});
            }
            if (interaction::sneak::active(context.mClient))
                lines.push_back({ui::translated("status.permanentSneak"), ui::palette::accent});
            if (interaction::sprint::active(context.mClient))
                lines.push_back({ui::translated("status.permanentSprint"), ui::palette::accent});
        }
        if ((runtime.interaction.breaking || runtime.interaction.placement) && context.mClient.getLocalPlayer()) {
            auto mode = runtime.interaction.restrictionShape;
            std::optional<interaction::RestrictionRegion> anchor;
            if (runtime.interaction.breaking) anchor = interaction::breaking::region();
            bool const placing = !anchor && runtime.interaction.placement && (anchor = interaction::placement::region());
            auto modeText = ui::translated("restrictionShape", ui::translated(interaction::restrictionLabels[static_cast<size_t>(mode)]));
            // Breaking and placement share the height (maintainer 2026-12-21).
            modeText += " | " + interaction::breaking::heightText(anchor ? anchor->mode : mode,
                anchor ? anchor->height : static_cast<int>(runtime.interaction.restrictionHeight));
            if (anchor) {
                auto axis = anchor->effectiveAxis();
                modeText += " | " + ui::translated("restrictionAxis",
                    axis == interaction::Axis::X ? "X" : axis == interaction::Axis::Y ? "Y" : "Z");
            }
            // The anchor line only while a press holds a region (L-15).
            if (anchor)
                lines.push_back({ui::translated(placing ? "placementAnchor" : "breakingAnchor",
                    std::format("{}, {}, {}", anchor->anchor.x, anchor->anchor.y, anchor->anchor.z)), ui::palette::warning});
            // Which restrictions are on, also before a press anchors one (maintainer 2026-12-21).
            std::string on;
            for (auto [active, label] : {std::pair{runtime.interaction.breaking, "breakingRestriction"},
                                         std::pair{runtime.interaction.placement, "placementRestriction"},
                                         std::pair{runtime.interaction.placement && runtime.interaction.placementFace, "placementFace"}}) {
                if (!active) continue;
                std::string const pattern = ui::translated(label);
                if (!on.empty()) on += " | ";
                on += pattern.substr(0, pattern.rfind(": "));
            }
            lines.push_back({std::move(on), ui::palette::warning});
            lines.push_back({std::move(modeText), ui::palette::warning});
        }
        if (preview && lines.empty()) lines.push_back({ui::translated("status.permanentSneak"), ui::palette::accent});
        Measuring measuring{preview, ui::HudElementId::Status};
        Fading fading{preview, ui::HudElementId::Status};
        box(ui::HudElementId::Status) = drawElement(context, width, height, hud.status, lines, runtime.ui.hudRowHeight);
    }
    // The player list shares the top center with the target card and is drawn
    // over everything (L-128); the card waits while the list is held.
    bool listHeld = !preview && playerList::held();
    HUD_TRACE(3);
    auto drawHeld = [&] {
        if (!skipped(ui::HudElementId::Container)) {
            Measuring measuring{preview, ui::HudElementId::Container};
            Fading fading{preview, ui::HudElementId::Container};
            if (preview) box(ui::HudElementId::Container) = containerLook::drawSample(context, width, height, hud.container, measureOnly);
            else if (containerLook::held())
                box(ui::HudElementId::Container) = containerLook::draw(context, width, height, hud.container,
                                                                       viewRay(common::farthestContainerReach));
        }
        Measuring measuring{preview, ui::HudElementId::PlayerList};
        Fading fading{preview, ui::HudElementId::PlayerList};
        if ((preview || listHeld) && !skipped(ui::HudElementId::PlayerList))
            box(ui::HudElementId::PlayerList) = drawPlayerList(context, width, height, hud.playerList, settings,
                                                               static_cast<float>(runtime.ui.hudRowHeight));
    };
    auto targetRay = viewRay(cardReach());
    std::optional<TargetInfo> cardTarget;
    // Wanted even in an editor pass that leaves the card out: the note
    // subscription below must not end and begin within one frame.
    bool const cardWanted = preview || (settings.target && !listHeld && !(settings.debug && settings.debugHideTarget));
    bool const cardRan = cardWanted && !skipped(ui::HudElementId::Target);
    // L-301: note pitches come from the level's sound events, heard while the
    // card shows block entity rows or the schematic check may compare a note
    // (L-303). Decided once a frame here: the target lookups run with other
    // options too, and ending the subscription in one of them forgot every
    // note each frame.
    bool const cardDetails = settings.targetBlockData;
    auto* noteLevel = (cardWanted && cardDetails) || runtime.schematic.enabled ? context.mClient.getLevel() : nullptr;
    if (auto* player = context.mClient.getLocalPlayer(); noteLevel && player)
        beginNoteSounds(*noteLevel, static_cast<int>(player->getDimensionId()));
    else endNoteSounds();
    if (cardRan) {
        Measuring measuring{preview, ui::HudElementId::Target};
        Fading fading{preview, ui::HudElementId::Target};
        // One distance for every viewpoint: the body normally, the camera
        // during Freelook and FreeCamera (it looks elsewhere than the body).
        {
            LAMIUM_STAGE(TargetRead);
            cardTarget = collectTargetInfo(context.mClient, true, targetRay, settings.targetSchematic, settings.targetLiquids,
                                           cardDetails);
        }
        if (!cardTarget && preview) {
            TargetInfo sample{ui::translated("feature.targetInfo"), "minecraft:grass_block"};
            sample.icon = {IconKind::Item, "minecraft:grass_block", 0};
            box(ui::HudElementId::Target) = drawTargetCard(context, width, height, hud.target, sample, settings, false);
        }
        if (cardTarget) box(ui::HudElementId::Target) = drawTargetCard(context, width, height, hud.target, *cardTarget, settings, !preview);
        else if (!preview) cardMorph = {};
    }
    HUD_TRACE(4);
    if (skipped(ui::HudElementId::Durability)) {}
    else if (preview || settings.durabilityHud) {
        Fading fading{preview, ui::HudElementId::Durability};
        box(ui::HudElementId::Durability) = drawDurability(context, width, height, hud.durability, settings, preview != nullptr);
    }
    if (skipped(ui::HudElementId::StatusEffects)) {}
    else if (preview || settings.effectsHud) {
        Fading fading{preview, ui::HudElementId::StatusEffects};
        box(ui::HudElementId::StatusEffects) = drawStatusEffects(context, width, height, hud.statusEffects, settings, preview != nullptr);
    }
    else statusEffects::covers(false);
    HUD_TRACE(5);
    if (preview || settings.inventoryHud || settings.usedSlots) {
        if (auto sample = sampleInventory(context.mClient, preview != nullptr)) {
            if ((preview || settings.inventoryHud) && !skipped(ui::HudElementId::Inventory)) {
                Fading fading{preview, ui::HudElementId::Inventory};
                box(ui::HudElementId::Inventory) = drawInventoryGrid(context, width, height, hud.inventory, *sample, settings.inventoryHotbar);
            }
            if ((preview || settings.usedSlots) && !skipped(ui::HudElementId::UsedSlots)) {
                Fading fading{preview, ui::HudElementId::UsedSlots};
                box(ui::HudElementId::UsedSlots) = drawUsedSlots(context, width, height, hud.usedSlots, *sample, settings.usedSlotsHotbar);
            }
        }
    }
    if ((preview || settings.offhandSlot) && !skipped(ui::HudElementId::OffhandSlot)) {
        Fading fading{preview, ui::HudElementId::OffhandSlot};
        box(ui::HudElementId::OffhandSlot) = drawOffhandSlot(context, width, height, hud.offhandSlot, settings, preview != nullptr);
    }
    HUD_TRACE(6);
    if (skipped(ui::HudElementId::Schematic)) {}
    else if (preview || (runtime.schematic.enabled && runtime.schematic.hud)) {
        Measuring measuring{preview, ui::HudElementId::Schematic};
        Fading fading{preview, ui::HudElementId::Schematic};
        box(ui::HudElementId::Schematic) = drawSchematicHud(context, width, height, hud.schematic, runtime.schematic, preview != nullptr);
    }
    HUD_TRACE(7);
    if (skipped(ui::HudElementId::Magnification)) {}
    else if (preview || runtime.camera.showMagnification) {
        Measuring measuring{preview, ui::HudElementId::Magnification};
        Fading fading{preview, ui::HudElementId::Magnification};
        auto level = CameraSessions::instance().magnification(context.mClient);
        if (!level && preview) level = runtime.camera.magnification;
        if (level)
            box(ui::HudElementId::Magnification) = drawElement(context, width, height, hud.magnification,
                {{std::format("\u00d7{:.1f}", *level), std::nullopt, ui::palette::dim}});
    }
    {
        if (!preview) ui::releaseHeldToast(ui::toastNow());
        auto toast = ui::currentToggleToast(ui::toastNow());
        if (!toast && preview) toast = ui::Toast::Visible{ui::translated("feature.toolSwitch"), true, 1.f};
        // The switch is for on/off notices; a message says what an action did (L-338).
        if (toast && !skipped(ui::HudElementId::Toast) && (preview || runtime.ui.toggleToasts || toast->plain || toast->warning)) {
            Fading fading{preview, ui::HudElementId::Toast};
            float zoom = elementZoom(hud.toast);
            // A message may hold several lines ("\n"), each centered in the box;
            // a line wider than most of the screen wraps.
            std::vector<std::string> parts;
            float widest = std::max(width * .6f, 120.f);
            auto measure = [&](std::string_view part) { return ui::textWidthScaled(context, part, zoom); };
            for (size_t start = 0;;) {
                auto end = toast->text.find('\n', start);
                auto line = toast->text.substr(start, end == std::string::npos ? std::string::npos : end - start);
                if (measure(line) <= widest) parts.push_back(std::move(line));
                else for (auto& wrapped : ui::wrapLabel(line, widest, 4, measure)) parts.push_back(std::move(wrapped));
                if (end == std::string::npos) break;
                start = end + 1;
            }
            // The other toggles of the same key press, a row and a switch each.
            std::vector<std::pair<size_t, bool>> switches{{0, toast->on}};
            for (auto const& row : toast->more) {
                switches.emplace_back(parts.size(), row.on);
                parts.push_back(row.text);
            }
            if (toast->dropped) parts.push_back(ui::translated("toast.more", toast->dropped));
            bool const stacked = !toast->more.empty();
            float textWidth = 0;
            for (auto const& part : parts) textWidth = std::max(textWidth, ui::textWidthScaled(context, part, zoom));
            bool card = hud.toast.background == ui::ElementBackground::Card;
            float padX = card ? 6 * zoom : 0, padY = card ? 3 * zoom : 0;
            float lead = toast->plain ? 0 : (ui::switchWidth + 6) * zoom;
            float total = lead + textWidth + 2 * padX, rows = 14 * zoom * static_cast<float>(parts.size());
            auto frame = ui::placeElement(width, height, total, rows + 2 * padY, hud.toast);
            bool const outlined = preview && preview->outline[static_cast<size_t>(ui::HudElementId::Toast)];
            if (card && !outlined) ui::card(context, frame.x, frame.y, total, rows + 2 * padY, cardOpacity * toast->opacity);
            box(ui::HudElementId::Toast) = ui::hud_editor::Box{frame.x, frame.y, total, rows + 2 * padY};
            ui::ElementPlacement placement{frame.x + padX, frame.y + padY};
            for (auto const& [row, on] : switches)
                if (!toast->plain && !outlined)
                    ui::toggleSwitch(context, placement.x, placement.y + 14 * zoom * static_cast<float>(row) + (14 * zoom - ui::switchHeight * zoom) / 2, on, zoom);
            for (size_t i = 0; !outlined && i < parts.size(); ++i)
                // Centered in its row like the switch beside it (at the row's top it read about two units high).
                ui::labelScaled(context, placement.x + lead,
                    ui::lineTextTop(placement.y + 14 * zoom * static_cast<float>(i), 14 * zoom, zoom, true) - ui::rowTextLift() * zoom, textWidth + 2,
                    parts[i], zoom, toast->opacity < 1 ? ui::palette::dim : toast->warning ? ui::palette::warning : ui::palette::text,
                    parts.size() > 1 && !stacked ? ui::Align::Center : ui::Align::Left, hud.toast.shadow);
            context.flushText(0, std::nullopt);
        }
    }
    HUD_TRACE(8);
    if (skipped(ui::HudElementId::Info) || (!preview && (!settings.hud || (settings.debug && settings.debugHideHud)))) { drawHeld(); return boxes; }
    PlayerInfoRequest request;
    request.coordinates = settings.coordinates || settings.scaledCoordinates || settings.block || settings.chunk
        || settings.slimeChunk || settings.speed || settings.horizontalSpeed || settings.verticalSpeed;
    request.dimension = settings.dimension || settings.scaledCoordinates || settings.slimeChunk;
    request.biome = settings.biome;
    request.facing = settings.facing || settings.yaw;
    request.light = settings.light;
    request.rotation = settings.rotation || settings.yaw || settings.pitch;
    request.time = settings.time || settings.moon;
    request.weather = settings.weather;
    request.difficulty = settings.difficulty;
    request.sprinting = settings.sprinting;
    auto info = [&] { LAMIUM_STAGE(InfoRead); return collectPlayerInfo(context.mClient, request, cameraPose(context.mClient)); }();
    if (!info.present) { drawHeld(); return boxes; }
    auto timing = (settings.fps || settings.frameTime) ? frameStatistics() : std::optional<FrameStatistics>{};
    auto ping = settings.ping ? connectionPing(context.mClient) : std::optional<std::int64_t>{};
    auto server = settings.tps || settings.mspt ? serverPerformance::read() : serverPerformance::View{};
    bool anySpeed = settings.speed || settings.horizontalSpeed || settings.verticalSpeed;
    // Speed stays the body's; during FreeCamera position is the camera's.
    if (anySpeed && info.bodyPosition)
        speedSampler.sample(info.bodyPosition->x, info.bodyPosition->y, info.bodyPosition->z, ui::toastNow());
    else if (!anySpeed)
        speedSampler.reset();
    auto speed = anySpeed ? speedSampler.read() : std::optional<SpeedValues>{};
    auto realTime = settings.realTime ? localClock(settings.realTimeDate) : std::optional<std::string>{};
    // The same ray as the target card; reuse its real block hit. A ghost target
    // or a hidden card still needs the cheap real-block query.
    std::optional<TargetInfo::BlockPosition> targetBlock;
    if (settings.targetBlock) {
        if (cardTarget && !cardTarget->ghost) targetBlock = cardTarget->blockPosition;
        else if (!cardRan || (cardTarget && cardTarget->ghost))
            if (auto target = collectTargetInfo(context.mClient, false, targetRay, false))
                targetBlock = target->blockPosition;
    }
    std::vector<ElementLine> lines;
    int capacity = std::max(1, static_cast<int>((height - 8) / (14 * elementZoom(hud.info))));
    for (auto const& id : settings.lineOrder) {
        if (static_cast<int>(lines.size()) >= capacity) break;
        if (!infoLineEnabled(settings, id)) continue;
        if (auto text = infoLineText(id, info, timing, ping, server, speed, realTime, biomeDisplay(settings), targetBlock)) {
            if (info.camera && followsCamera(id)) *text = ui::translated("hudCameraTag") + " " + *text;
            lines.push_back({std::move(*text), {}});
        }
    }
    if (preview && lines.empty()) lines.push_back({ui::translated("feature.infoHud"), {}});
    {
        Fading fading{preview, ui::HudElementId::Info};
        box(ui::HudElementId::Info) = drawElement(context, width, height, hud.info, lines, runtime.ui.hudRowHeight);
    }
    drawHeld();
    return boxes;
}
void forgetEffectRows() { shownEffects.clear(); }
bool drawWaterIcon(MinecraftUIRenderContext& context, ItemStack const& stack, float x, float y, float size) {
    if (stack.isNull() || !schematic::isWaterName(stack.getTypeName())) return false;
    auto icon = waterIcon();
    if (!icon.tinted) return false;
    auto const& water = schematic::waterColor;
    ui::imageUv(context, icon.name, {x, y, size, size}, icon.u0, icon.v0, icon.u1, icon.v1, 1,
                ui::Rgb{water.r, water.g, water.b});
    return true;
}
}
