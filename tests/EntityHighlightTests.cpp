#include "features/visuals/EntityHighlight.h"
#include "settings/SettingsStore.h"
#include <string>
#include <vector>
void check(bool, char const*);
void entityHighlightTests() {
    using namespace lamium::visuals::entity_highlight;
    std::vector<std::string> list;
    check(toggle(list, "minecraft:cow") == Change::Added && listed(list, "minecraft:cow"), "an aimed type is added");
    check(toggle(list, "minecraft:cow") == Change::Removed && list.empty(), "the same type again removes it");
    check(toggle(list, "") == Change::Invalid && list.empty(), "an entity without a type is refused");
    for (size_t i = 0; i < maxTypes; ++i) toggle(list, "test:" + std::to_string(i));
    check(toggle(list, "minecraft:pig") == Change::Full && list.size() == maxTypes, "a full list refuses another type");
    std::vector<std::string> saved{"minecraft:cow", "", "minecraft:cow", "minecraft:pig"};
    normalize(saved);
    check(saved == std::vector<std::string>{"minecraft:cow", "minecraft:pig"}, "loading drops empty and repeated types");
    std::vector<Seen> seen;
    for (int i = 0; i < 5; ++i) seen.push_back({{}, {}, static_cast<double>(5 - i)});
    check(!keepNearest(seen, 5) && seen.size() == 5, "boxes within the limit are all kept");
    check(keepNearest(seen, 2) && seen.size() == 2
              && ((seen[0].distanceSquared == 1 && seen[1].distanceSquared == 2) || (seen[0].distanceSquared == 2 && seen[1].distanceSquared == 1)),
          "over the limit the nearest boxes are kept");
    auto loaded = lamium::decodeSettings(R"({"visuals":{"entityHighlight":true,"highlightEntities":["minecraft:cow",3,"minecraft:cow"],"entityHighlightColor":"pink"}})");
    check(loaded.visuals.entityHighlight && loaded.visuals.highlightEntities == std::vector<std::string>{"minecraft:cow"}
              && loaded.visuals.entityHighlightColor == lamium::visuals::highlight::Look::Pink && loaded.visuals.entityThroughWalls,
          "the saved list and look load; through walls defaults on");
    check(nameKey("minecraft:villager_v2") == "entity.villager_v2.name" && nameKey("addon:golem") == "entity.addon:golem.name",
          "vanilla name keys leave out the namespace, add-on keys keep it");
    bool suggestionsNamed = true;
    for (auto name : suggestedNames) suggestionsNamed = suggestionsNamed && name.starts_with("minecraft:");
    check(suggestionsNamed && std::size(suggestedNames) <= maxTypes, "the suggested entity types are full identifiers");
    check(rainbowSteps >= 48, "the rainbow changes color at least 16 times a second over its 3 s turn");
    CapNotice caps;
    check(!caps.update(100, 128) && caps.update(129, 128), "the limit is told when it starts leaving boxes out");
    check(!caps.update(130, 128) && !caps.update(120, 128) && !caps.update(129, 128), "no repeat while the count stays near the limit");
    check(!caps.update(96, 128) && caps.update(129, 128), "told again after the count fell well below the limit");
    auto fresh = lamium::decodeSettings("{}");
    check(!fresh.visuals.entityHighlight && fresh.visuals.highlightEntities.empty(), "entity highlight starts off with nothing listed");
}
