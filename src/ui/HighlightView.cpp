#include "ui/HighlightView.h"
#include "ui/HighlightLayout.h"
#include "ui/ListViewWidgets.h"
#include "ui/Localization.h"
#include "ui/ScreenParts.h"
#include "ui/SearchQuery.h"
#include "ui/SettingsRows.h"
#include "ui/SettingsTableView.h"
#include "ui/Widgets.h"
#include "app/Capabilities.h"
#include "app/Runtime.h"
#include "features/information/EntityIcon.h"
#include "features/inspection/render/ItemIcon.h"
#include "features/visuals/BlockHighlight.h"
#include "features/visuals/BlockHighlightHooks.h"
#include "features/visuals/EntityHighlight.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/locale/I18n.h"
#include "mc/locale/Localization.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorDefinitionIdentifier.h"
#include "mc/world/actor/ActorFactory.h"
#include "mc/world/actor/ActorFactoryData.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/registry/BlockTypeRegistry.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lamium::ui::highlight_view {
namespace {
using Zone = HighlightLayout::Zone;
namespace hl = visuals::highlight;
namespace eh = visuals::entity_highlight;
Kind kind = Kind::Blocks;
bool entities() { return kind == Kind::Entities; }
// Every registered block or entity type, read once per opening: its name and
// its display name in the current language.
struct Choice { std::string name, display; };
std::vector<Choice> catalog;
std::unordered_map<std::string, size_t> catalogIndex;
std::vector<size_t> results; // indices into `catalog`
bool open = false;
SearchQuery query;
// Esc ends typing and keeps the text; typing or a click on the field resumes it (L-417).
bool typing = true;
int listedFirst = 0, resultFirst = 0, selected = -1;
std::string armed;   // a listed name whose Remove was pressed once
HighlightLayout last;
glm::vec2 lastPointer{};
// Item stacks for icons, made from each type's default block; they point at
// the world's items, so they are dropped with the view (SchematicItems.h).
std::map<std::string, ItemStack, std::less<>> stacks;
// Nearby counts from the recorded marks, refreshed while open.
std::map<std::string, size_t, std::less<>> nearby;
// A pass over the marks reads the world, so it runs a slice per frame and
// replaces `nearby` only when it finishes.
std::vector<hl::Mark> marks;
std::uint64_t markRevision = 0;
double countedAt = -1;
bool countCapped = false;
std::map<std::string, size_t, std::less<>> counting;
size_t countNext = 0, countEnd = 0;
bool countingCapped = false, countPass = false;
constexpr size_t maxCountedMarks = 200000;
constexpr size_t countsPerFrame = 20000;

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::vector<std::string> listed() {
    auto const& visuals = Runtime::instance().preferences().visuals;
    if (entities()) return visuals.highlightEntities;
    std::vector<std::string> names;
    for (auto const& e : visuals.highlightBlocks) names.push_back(e.name);
    return names;
}
bool isListed(std::vector<std::string> const& list, std::string_view name) {
    return std::find(list.begin(), list.end(), name) != list.end();
}
char const* text(char const* blockKey, char const* entityKey) { return entities() ? entityKey : blockKey; }
std::string displayOf(std::string const& name) {
    auto found = catalogIndex.find(name);
    return found != catalogIndex.end() && !catalog[found->second].display.empty() ? catalog[found->second].display
        : std::string(hl::shortName(name));
}
std::string entityDisplay(std::string const& name) {
    auto key = eh::nameKey(name);
    try {
        auto shown = getI18n().get(key, getI18n().getCurrentLanguage());
        if (!shown.empty() && shown != key) return shown;
    } catch (...) {}
    return {};
}
// The level's actor factory names every type the world knows (add-ons
// included, aliases left out); the entities around and the listed names are
// added, so a type stays findable when the factory cannot be read.
void buildEntityCatalog() {
    std::vector<std::string> names;
    auto* client = screen::client();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (player) {
        try {
            for (auto const& [key, data] : player->getLevel().getActorFactory().mFactoryFunctions.get()) {
                if (data.mIsAlias) continue;
                std::string name = data.mIdentifier->mCanonicalName->getString();
                names.push_back(name.empty() ? key : std::move(name));
            }
        } catch (...) {}
        try {
            for (auto* actor : player->getLevel().getRuntimeActorList())
                if (actor) names.push_back(actor->getTypeName());
        } catch (...) {}
    }
    for (auto& name : listed()) names.push_back(std::move(name));
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    for (auto& name : names)
        if (!name.empty()) { auto display = entityDisplay(name); catalog.push_back({std::move(name), std::move(display)}); }
}
void buildCatalog() {
    catalog.clear(); catalogIndex.clear();
    if (entities()) buildEntityCatalog();
    else try {
        for (auto const& [key, type] : *BlockTypeRegistry::get().mBlockLookupMap) {
            if (!type) continue;
            std::string name = key.getString();
            if (name.empty()) continue;
            std::string display;
            try { if (Block const* block = type->mDefaultState; block) display = block->buildDescriptionName(); } catch (...) {}
            catalog.push_back({std::move(name), std::move(display)});
        }
    } catch (...) { catalog.clear(); }
    std::sort(catalog.begin(), catalog.end(), [](Choice const& a, Choice const& b) { return hl::shortName(a.name) < hl::shortName(b.name); });
    for (size_t i = 0; i < catalog.size(); ++i) catalogIndex.emplace(catalog[i].name, i);
}
void search() {
    results.clear();
    if (query.value().find_first_not_of(' ') == std::string::npos) {
        auto offer = [&](auto const& names) {
            for (auto name : names)
                if (auto found = catalogIndex.find(std::string(name)); found != catalogIndex.end()) results.push_back(found->second);
        };
        if (entities()) offer(eh::suggestedNames);
        else offer(hl::suggestedNames);
    } else {
        for (size_t i = 0; i < catalog.size(); ++i)
            if (hl::queryMatches(query.value(), catalog[i].name, catalog[i].display)) results.push_back(i);
    }
    resultFirst = 0;
    selected = results.empty() ? -1 : 0;
}
ItemStack const* stackFor(std::string const& name) {
    auto found = stacks.find(name);
    if (found == stacks.end()) {
        ItemStack stack;
        if (entities()) {
            // A spawn egg or an item of the same kind, as on the target card.
            auto* client = screen::client();
            std::string item = client ? information::entityIconItem(*client, name) : std::string{};
            if (!item.empty()) try { stack.reinit(item, 1, 0); } catch (...) { stack = ItemStack(); }
        } else try {
            if (auto const* type = BlockTypeRegistry::get().lookupByName(HashedString{name}); type) {
                Block const* block = type->mDefaultState;
                if (block) stack.reinit(*block, 1);
            }
        } catch (...) { stack = ItemStack(); }
        stack.mShowPickUp = false;
        stack.mWasPickedUp = false;
        found = stacks.emplace(name, std::move(stack)).first;
    }
    return found->second.isNull() ? nullptr : &found->second;
}
void drawIcon(MinecraftUIRenderContext& context, std::string const& name, float x, float y) {
    auto const* stack = stackFor(name);
    if (!stack) return;
    float s = drawScale(); // icons draw in GUI units, outside the widgets' scale
    inspection::render::drawItemIcon(context, {stack, std::round(x * s), std::round(y * s), 10 * s / 16}, 17);
}
bool highlightOn() {
    if (entities()) return Runtime::instance().preferences().visuals.entityHighlight;
    return Runtime::instance().preferences().visuals.blockHighlight
        && capabilities::registry().status(capabilities::Id::BlockHighlight).available();
}
// The client's entities of each listed type in this dimension, within the
// render distance: one pass over the actor list, twice a second.
void countEntities(IClientInstance& client, LocalPlayer& player) {
    double t = now();
    if (t - countedAt < .5) return;
    countedAt = t;
    std::map<std::string, size_t, std::less<>> counts;
    for (auto const& name : listed()) counts[name] = 0;
    double range = std::max(1, client.getOptions().getViewDistanceChunks()) * 16.0;
    auto const here = player.getPosition();
    try {
        auto const& dimension = player.getDimension();
        for (auto* actor : player.getLevel().getRuntimeActorList()) {
            if (!actor || actor == &player || &actor->getDimension() != &dimension) continue;
            auto found = counts.find(actor->getTypeName());
            if (found == counts.end()) continue;
            auto const at = actor->getPosition();
            double dx = at.x - here.x, dz = at.z - here.z;
            if (dx * dx + dz * dz <= range * range) ++found->second;
        }
    } catch (...) { return; }
    nearby = std::move(counts);
    countCapped = false;
}
// The marks name cells only; the type comes from the block there now.
void refreshCounts() {
    if (!highlightOn()) { nearby.clear(); countPass = false; return; }
    auto* client = screen::client();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player) return;
    if (entities()) { countEntities(*client, *player); return; }
    if (!countPass) {
        double t = now();
        if (t - countedAt < .5) return;
        countedAt = t;
        if (!hl::marks(static_cast<int>(player->getDimensionId()), markRevision, marks)) return;
        counting.clear();
        for (auto const& name : listed()) counting[name] = 0;
        countingCapped = marks.size() > maxCountedMarks;
        countNext = 0;
        countEnd = std::min(marks.size(), maxCountedMarks);
        countPass = true;
    }
    auto& region = player->getDimensionBlockSource();
    size_t stop = std::min(countEnd, countNext + countsPerFrame);
    try {
        for (; countNext < stop; ++countNext) {
            auto const& cell = marks[countNext].cell;
            BlockPos at{cell.x, cell.y, cell.z};
            if (!region.getChunkAt(at)) continue;
            auto found = counting.find(region.getBlock(at).getTypeName());
            if (found != counting.end()) ++found->second;
        }
    } catch (...) { countNext = countEnd; }
    if (countNext < countEnd) return;
    nearby = std::move(counting);
    counting.clear();
    countCapped = countingCapped;
    countPass = false;
}
void forceRecount() { countedAt = -1; markRevision = 0; countPass = false; }
void toggle(std::string const& name) {
    auto& runtime = Runtime::instance();
    auto value = runtime.preferences();
    bool added = false;
    if (entities()) {
        auto change = eh::toggle(value.visuals.highlightEntities, name);
        if (change == eh::Change::Invalid) return;
        if (change == eh::Change::Full) { screen::setMessage(translated("highlight.full")); return; }
        added = change == eh::Change::Added;
    } else {
        auto change = hl::toggle(value.visuals.highlightBlocks, name);
        if (change == hl::Change::Invalid) return;
        if (change == hl::Change::Full) { screen::setMessage(translated("highlight.full")); return; }
        added = change == hl::Change::Added;
    }
    // Adding a type means wanting to see it, as with the key.
    if (added) (entities() ? value.visuals.entityHighlight : value.visuals.blockHighlight) = true;
    if (!runtime.save(value)) { screen::setMessage(translated("saveError")); return; }
    screen::clearMessage();
    armed.clear();
    forceRecount();
}
void back() { screen::endDirectTool(); reset(); table_view::rebuild(true); }
void revealSelected() {
    if (selected < 0) return;
    resultFirst = SettingsTable::reveal(resultFirst, selected, last.results.listVisible);
    resultFirst = SettingsTable::clampFirst(resultFirst, static_cast<int>(results.size()), last.results.listVisible);
}
void moveSelection(int delta) {
    if (results.empty()) return;
    selected = std::clamp(selected < 0 ? 0 : selected + delta, 0, static_cast<int>(results.size()) - 1);
    revealSelected();
}
}
void choose(Kind next) {
    if (kind != next) reset();
    kind = next;
}
bool begin() {
    reset();
    auto* client = screen::client();
    if (!client || !client->getLocalPlayer()) { screen::setMessage(translated("worldOnly")); return false; }
    table_view::endSearch();
    screen::finishEditing();
    buildCatalog();
    if (catalog.empty()) { screen::setMessage(translated(text("highlight.noCatalog", "entityHighlight.noCatalog"))); return false; }
    open = true;
    search();
    return true;
}
bool opened() { return open; }
void calm() { armed.clear(); }
void reset() {
    open = false;
    catalog.clear(); catalogIndex.clear(); results.clear(); stacks.clear(); nearby.clear(); marks.clear();
    query.clear();
    typing = true;
    listedFirst = resultFirst = 0; selected = -1;
    armed.clear();
    last = {};
    forceRecount();
}
TextEdit& field() { return query; }
void focusField() { typing = true; }
void edited() { typing = true; armed.clear(); search(); }
void type(std::string const& text) { typing = true; if (query.type(text)) edited(); }
bool click(float x, float y, bool right) {
    if (!last.usable() || x < last.left || x >= last.left + last.width || y < last.headTop || y >= last.footerTop) return false;
    if (right) return true;
    if (screen::pressScrollbar(last.listed, listedFirst, x, y) || screen::pressScrollbar(last.results, resultFirst, x, y)) return true;
    auto hit = last.hit(x, y);
    auto list = listed();
    switch (hit.zone) {
    case Zone::Back: back(); return true;
    case Zone::Search: typing = true; armed.clear(); return true;
    case Zone::Remove:
        if (hit.index >= 0 && hit.index < static_cast<int>(list.size())) {
            auto const& name = list[static_cast<size_t>(hit.index)];
            if (armed == name) toggle(name);
            else armed = name;
        }
        return true;
    case Zone::Result:
        if (hit.index >= 0 && hit.index < static_cast<int>(results.size())) {
            selected = hit.index;
            toggle(catalog[results[static_cast<size_t>(hit.index)]].name);
        }
        return true;
    default: armed.clear(); return true;
    }
}
void key(int key) {
    switch (key) {
    case 0x1b:
        if (typing) typing = false;
        else if (!screen::leaveDirectTool()) back();
        return;
    case 0x26: moveSelection(-1); return;
    case 0x28: moveSelection(1); return;
    case 0x21: moveSelection(-std::max(1, last.results.listVisible - 1)); return;
    case 0x22: moveSelection(std::max(1, last.results.listVisible - 1)); return;
    case 0x0d:
        if (selected >= 0 && selected < static_cast<int>(results.size())) toggle(catalog[results[static_cast<size_t>(selected)]].name);
        return;
    }
}
void wheel(int amount) {
    if (lastPointer.x < last.dividerX) listedFirst = SettingsTable::clampFirst(listedFirst + amount, last.listed.listCount, last.listed.listVisible);
    else resultFirst = SettingsTable::clampFirst(resultFirst + amount, static_cast<int>(results.size()), last.results.listVisible);
}
void release() {}
void renderContent(MinecraftUIRenderContext& context, SettingsTable const& t, glm::vec2 pointer) {
    lastPointer = pointer;
    refreshCounts();
    auto list = listed();
    if (!armed.empty() && !isListed(list, armed)) armed.clear();
    last = HighlightLayout::fit(t, static_cast<int>(list.size()), listedFirst, static_cast<int>(results.size()), resultFirst);
    if (!last.usable()) return;
    listedFirst = last.listed.listFirst = SettingsTable::clampFirst(last.listed.listFirst, last.listed.listCount, last.listed.listVisible);
    resultFirst = last.results.listFirst = SettingsTable::clampFirst(last.results.listFirst, last.results.listCount, last.results.listVisible);
    auto hover = last.hit(pointer.x, pointer.y);
    float pad = SettingsTable::pad;
    bool on = highlightOn();

    // Heading row: where this list belongs, and the way back to it.
    drawPageHeading(context, t, featureSection(entities() ? "entityHighlight" : "blockHighlight"),
        text("feature.blockHighlight", "feature.entityHighlight"), last.backX, hover.zone == Zone::Back);
    fill(context, last.dividerX, t.rowsTop, 1, last.footerTop - t.rowsTop, palette::white, .14f);

    // Left: the listed types, in the order added.
    auto const& lc = last.listed;
    float countRight = last.removeX() - 4;
    label(context, lc.listLeft + pad, last.bodyTop + 2, lc.listWidth - 2 * pad,
        translated("highlight.listed", list.size(), entities() ? eh::maxTypes : hl::maxEntries), palette::faint);
    if (on && !list.empty()) label(context, lc.listLeft + pad, last.bodyTop + 2, countRight - lc.listLeft - pad, translated("highlight.nearby"), palette::faint, Align::Right);
    if (list.empty())
        paragraph(context, lc.listLeft + pad, lc.rowsTop + 3, lc.listWidth - 2 * pad, translated(text("highlight.empty", "entityHighlight.empty")), 6, palette::faint);
    for (int i = lc.listFirst; i < lc.listFirst + lc.listVisible && i < lc.listCount; ++i) {
        auto const& name = list[static_cast<size_t>(i)];
        float y = lc.listRowY(i);
        bool rowHover = (hover.zone == Zone::Listed || hover.zone == Zone::Remove) && hover.index == i;
        rowBackground(context, lc.listLeft + 1, y, lc.rowWidth(), ShapesLayout::rowHeight, false, rowHover);
        drawIcon(context, name, lc.listLeft + pad, y + 2);
        float nameLeft = lc.listLeft + pad + 14;
        std::string count;
        if (on) if (auto found = nearby.find(name); found != nearby.end())
            count = std::to_string(found->second) + (countCapped ? "+" : "");
        float countWidth = count.empty() ? 0 : textWidth(context, count) + 4;
        label(context, nameLeft, y + 3, countRight - countWidth - nameLeft, displayOf(name));
        if (!count.empty()) label(context, countRight - countWidth, y + 3, countWidth, count, count == "0" ? palette::faint : palette::dim, Align::Right);
        if (rowHover || armed == name) {
            bool isArmed = armed == name;
            drawDangerButton(context, last.removeX(), y + 1, HighlightLayout::removeWidth, 12,
                armedLabel(context, translated("highlight.remove"), translated("confirm.short"), isArmed, HighlightLayout::removeWidth), hover.zone == Zone::Remove && hover.index == i, isArmed);
        }
    }
    drawListScrollbar(context, lc, screen::scrollHeld(&listedFirst) || lc.onScrollbar(pointer.x, pointer.y));

    // Right: the search field, then the results.
    float fx = last.searchX(), fw = last.searchWidth();
    drawTextField(context, fx, last.searchY, fw, HighlightLayout::fieldHeight, typing, &query, query.value(), translated(text("highlight.searchPlaceholder", "entityHighlight.searchPlaceholder")));
    auto const& rc = last.results;
    bool searching = query.value().find_first_not_of(' ') != std::string::npos;
    label(context, rc.listLeft + pad, rc.rowsTop - HighlightLayout::titleHeight + 2, rc.listWidth - 2 * pad,
        searching ? translated("highlight.found", results.size()) : translated(text("highlight.suggested", "entityHighlight.suggested")), palette::faint);
    if (searching && results.empty())
        label(context, rc.listLeft + pad, rc.rowsTop + 3, rc.listWidth - 2 * pad, translated(text("highlight.noMatch", "entityHighlight.noMatch")), palette::faint);
    float tagLeft = last.addX();
    // The ID column takes a share of what is left beside the tag, so it
    // stays readable at the narrowest window.
    float idLeft = rc.listLeft + pad + 14 + (tagLeft - rc.listLeft - pad - 14) * .55f;
    for (int i = rc.listFirst; i < rc.listFirst + rc.listVisible && i < rc.listCount; ++i) {
        auto const& choice = catalog[results[static_cast<size_t>(i)]];
        float y = rc.listRowY(i);
        bool rowHover = hover.zone == Zone::Result && hover.index == i;
        bool listedNow = isListed(list, choice.name);
        rowBackground(context, rc.listLeft + 1, y, rc.rowWidth(), ShapesLayout::rowHeight, selected == i, rowHover);
        drawIcon(context, choice.name, rc.listLeft + pad, y + 2);
        float nameLeft = rc.listLeft + pad + 14;
        label(context, nameLeft, y + 3, idLeft - nameLeft - 4, choice.display.empty() ? std::string(hl::shortName(choice.name)) : choice.display,
            listedNow ? palette::accent : palette::text);
        label(context, idLeft, y + 3, tagLeft - idLeft - 4, std::string(hl::shortName(choice.name)), palette::faint);
        if (listedNow) label(context, tagLeft, y + 3, HighlightLayout::addWidth, translated("highlight.tagListed"), palette::accent, Align::Center);
        else if (rowHover) label(context, tagLeft, y + 3, HighlightLayout::addWidth, translated("highlight.add"), palette::dim, Align::Center);
    }
    drawListScrollbar(context, rc, screen::scrollHeld(&resultFirst) || rc.onScrollbar(pointer.x, pointer.y));

    // Footer, as in the table: status first, then what the list is, then keys.
    fill(context, t.left, t.footerTop, t.width, 1, palette::white, .14f);
    float textLeft = t.left + SettingsTable::pad, footWidth = t.width - 2 * SettingsTable::pad;
    std::string status = screen::message();
    Rgb statusColor = screen::messageColor();
    if (status.empty() && !on) { status = translated(text("highlight.offNote", "entityHighlight.offNote")); statusColor = palette::warning; }
    if (status.empty()) {
        statusColor = palette::text;
        std::string hovered = hover.zone == Zone::Result && hover.index >= 0 ? catalog[results[static_cast<size_t>(hover.index)]].name
            : (hover.zone == Zone::Listed || hover.zone == Zone::Remove) && hover.index >= 0 && hover.index < static_cast<int>(list.size())
                ? list[static_cast<size_t>(hover.index)] : std::string{};
        status = hovered.empty() ? translated(text("highlight.nearbyHelp", "entityHighlight.nearbyHelp")) : displayOf(hovered) + "  " + hovered;
    }
    label(context, textLeft, t.footerTop + 3, footWidth, status, statusColor);
    label(context, textLeft, t.footerTop + 16, footWidth, translated(text("help.highlightList", "help.entityHighlightList")), palette::dim);
    label(context, textLeft, t.footerTop + 30, footWidth, translated("highlight.hint"), palette::faint);
    context.flushText(0, std::nullopt);
}
}
