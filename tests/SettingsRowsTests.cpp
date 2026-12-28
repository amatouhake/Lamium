#include "features/recipes/BandEditor.h"
#include "app/PausedFeatures.h"
#include "features/map/MapCave.h"
#include "ui/SettingsRows.h"
#include "features/schematic/MenuModel.h"
#include "ui/KeyLabel.h"
#include "ui/HudEditorLayout.h"
#include "ui/SettingsNavigation.h"
#include "ui/Translations.h"
#include <format>
#include <set>
void check(bool, char const*);
void settingsRowsTests() {
    using namespace lamium;
    using ui::RowKind;
    {
        ui::SettingsNavigation navigation;
        navigation.select(2);
        navigation.select(7, true);
        navigation.reopenNormal();
        check(navigation.current == 2, "a dedicated screen does not replace the normal settings destination");
        navigation.select(7, true);
        navigation.select(4);
        navigation.reopenNormal();
        check(navigation.current == 4, "manual navigation from a dedicated screen becomes the normal destination");
    }
    auto translate = [](std::string_view key) { return std::string(ui::translations::find(key, "en_US")); };
    check(translate(ui::mouseNameKey(1)) == "Left click" && translate(ui::mouseNameKey(3)) == "Middle click"
          && ui::mouseNameKey(4).empty() && ui::mouseNameKey(5).empty(),
          "mouse buttons 1-3 are named by what they are; the side buttons keep their number (L-372)");
    check(ui::keyLabel(0x10, "SHIFT キー") == "SHIFT" && ui::keyLabel(0x43, "C キー") == "C" && ui::keyLabel(0x51, "Q") == "Q"
          && ui::keyLabel(0x20, "キー") == "キー", "Shift is short and the game's key word is dropped (L-372)");
    check(ui::unnamedByGame("Button226") && !ui::unnamedByGame("BACKSLASH") && !ui::unnamedByGame("Button")
          && !ui::unnamedByGame("Button2x"), "a key the game calls Button and its code has no name of the game's");
    {
        auto const& drop = *std::ranges::find_if(input::fixedPresses, [](auto const& p) { return p.option == "inventory.transferDropAll"; });
        std::vector<int> q{0x51};
        check(input::fixedUses(drop, {{input::Device::Key, 0x51}}, {q}) && !input::fixedUses(drop, {{input::Device::Key, 0x51}})
              && input::fixedUses(drop, {{input::Device::Key, 0x10}, {input::Device::Key, 0x51}}, {q}),
              "find by key finds a drop gesture by the game's drop key");
    }
    check(ui::actionTitle(input::Action::Zoom, translate) == "Zoom"
          && ui::actionTitle(input::Action::HideWeather, translate) == "Hide effects > Rain and snow"
          && ui::actionTitle(input::Action::FreeCameraSpeedUp, translate) == "FreeCamera > Increase speed"
          && ui::actionTitle(input::Action::Sort, translate) == "Inventory sorting > Sort now",
          "an action named alone is composed from the tree like a toast (L-372)");
    {
        // The two levels (L-340): every feature in exactly one group, every group in a category, and a group
        // named apart from its category unless it is the category's only one.
        bool placed = true;
        for (auto const& feature : ui::features) {
            int found = 0;
            for (auto const& group : ui::groups) found += static_cast<int>(std::ranges::count(group.features, feature.id));
            placed = placed && found == 1;
        }
        check(placed, "every feature is listed in exactly one group");
        check(std::ranges::all_of(settings::options, [](settings::Option const& option) { return ui::featureGroup(option.feature); }),
              "every option's feature has a group, so a category reset reaches it");
        bool known = true, named = true;
        for (auto const& group : ui::groups) {
            known = known && std::ranges::find(ui::sections, group.section) != ui::sections.end()
                && std::ranges::all_of(group.features, [](std::string_view id) { return !ui::featureNameKey(id).empty(); });
            named = named && ((group.key == group.section) == (ui::groupCount(group.section) == 1));
        }
        check(known, "every group lies in a category and lists known features");
        check(named, "a group takes its category's name only when it is the category's only group");
        bool contiguous = true;
        for (size_t i = 1; i < ui::groups.size(); ++i)
            if (ui::groups[i].section != ui::groups[i-1].section)
                for (size_t j = 0; j < i; ++j) contiguous = contiguous && ui::groups[j].section != ui::groups[i].section;
        check(contiguous, "a category's groups stand together, so All lists them in sidebar order");
        check(ui::featureSection("blockHighlight") == "section.world" && ui::featureSection("massCraft") == "section.items"
            && ui::featureSection("toasts") == "section.hud" && ui::featureGroup("toolGuard")->key == "group.handsEquipment",
            "the agreed moves");
    }
    {
        auto rows = ui::buildSettingsRows(false, "section.hud", {}, {"targetInfo"}, translate);
        auto found = std::ranges::find_if(rows, [](auto const& row) {
            return row.option && row.option->id == "information.targetSchematic";
        });
        check(found != rows.end() && found->kind == RowKind::Option && found->feature->id == "targetInfo",
              "schematic display is a child option of Target Info in the settings row catalog");
    }
    {
        auto rows = ui::buildSettingsRows(false, "section.hud", {}, {"infoHud"}, translate);
        std::vector<std::string_view> ids;
        for (auto const& row : rows)
            if (row.option && row.feature->id == "infoHud") ids.push_back(row.option->id);
        auto at = [&](std::string_view id) { return std::ranges::find(ids, id) - ids.begin(); };
        check(at("information.coordinates") == 0 && at("information.block") == 1 && at("information.targetBlock") == 2
              && at("information.biomeDisplay") == at("information.biome") + 1
              && at("information.facing") > at("information.biome") && at("information.realTime") > at("information.ping"),
              "Info HUD rows keep the grouped catalog order, whatever the HUD's line order");
        check(at("information.tps") == at("information.frameTime") + 1 && at("information.mspt") == at("information.tps") + 1
              && ui::optionServerSide("information.tps") && ui::optionServerSide("information.mspt") && !ui::optionServerSide("information.ping"),
              "TPS and MSPT follow Frame interval and need the server side");
    }
    check(translate(ui::actionTranslationKey(input::Action::FreeCameraSpeedUp,true)) == "Increase speed"
          && translate(ui::actionTranslationKey(input::Action::FreeCameraSpeedDown,true)) == "Decrease speed"
          && translate(ui::actionTranslationKey(input::Action::FreeCameraSpeedUp)) == "Increase FreeCamera speed",
          "speed actions use concise detail labels and identify FreeCamera in Hotkeys");
    check(ui::translations::find(ui::actionTranslationKey(input::Action::FreeCameraSpeedUp,true),"ja_JP") == "速度を上げる"
          && ui::translations::find(ui::actionTranslationKey(input::Action::FreeCameraSpeedDown,true),"ja_JP") == "速度を下げる",
          "Japanese detail speed action labels are natural commands");
    {
        using input::Device;
        input::Chord z{{Device::Key, 0x5A}}, ctrlZ{{Device::Key, 0x11}, {Device::Key, 0x5A}};
        check(input::chordUses(ctrlZ, z) && input::chordUses(ctrlZ, {{Device::Key, 0x5A}, {Device::Key, 0x11}})
              && !input::chordUses(z, ctrlZ) && !input::chordUses(z, {}), "find by key matches bindings using every pressed input");
        ui::KeyFilter keys{z, {}};
        keys.bindings[static_cast<size_t>(input::Action::Zoom)] = z;
        keys.bindings[static_cast<size_t>(input::Action::Hitboxes)] = ctrlZ;
        auto found = ui::buildSettingsRows(true, {}, ui::SearchQuery{}, {}, translate, {}, &keys);
        std::vector<input::Action> listed;
        for (auto const& row : found) if (auto action = ui::rowAction(row)) listed.push_back(*action);
        check(listed.size() == 2 && std::ranges::count(listed, input::Action::Zoom) && std::ranges::count(listed, input::Action::Hitboxes),
              "Hotkeys found by key lists exactly the actions whose binding uses the key");
        keys.pressed = {{Device::Key, 0x72}, {Device::Key, 0x47}}; // F3+G, Chunk Borders' default
        found = ui::buildSettingsRows(true, {}, ui::SearchQuery{}, {}, translate, {}, &keys);
        check(std::ranges::any_of(found, [](auto const& row) { return ui::rowAction(row) == input::Action::ChunkBorders; }),
              "find by key sees default bindings");
        // Fixed presses (L-372): listed read-only under their feature, found by their inputs.
        keys.pressed = {{Device::Key, 0x10}, {Device::Wheel, -1}}; // Shift and the wheel down
        found = ui::buildSettingsRows(true, {}, ui::SearchQuery{}, {}, translate, {}, &keys);
        std::set<std::string_view> fixedFound;
        for (auto const& row : found)
            if (row.kind == RowKind::Fixed) fixedFound.insert(input::fixedPresses[static_cast<size_t>(row.press)].option);
        check(fixedFound == std::set<std::string_view>{"inventory.transferWheelStack", "inventory.transferWheelAll"},
              "find by key finds the fixed presses that use every input pressed, a wheel in either direction");
    }
    {
        auto all = ui::buildSettingsRows(true, {}, ui::SearchQuery{}, {}, translate);
        size_t fixedRows = 0;
        bool afterActions = true;
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].kind != RowKind::Fixed) continue;
            ++fixedRows;
            auto const& press = input::fixedPresses[static_cast<size_t>(all[i].press)];
            if (ui::rowUnder(press.name)) { afterActions = afterActions && all[i].feature->id == press.feature; continue; }
            afterActions = afterActions && all[i].feature->id == press.feature
                && (i + 1 == all.size() || all[i+1].kind == RowKind::Fixed || all[i+1].feature != all[i].feature);
        }
        check(fixedRows == input::fixedPresses.size() && afterActions, "every fixed press is a Hotkeys row after its feature's bindings, or under the row it is declared under");
        auto settingsRows = ui::buildSettingsRows(false, {}, ui::SearchQuery{}, {"transfer", "recipes"}, translate);
        size_t settingsFixed = 0, gestureKeys = 0;
        for (auto const& row : settingsRows) {
            settingsFixed += row.kind == RowKind::Fixed;
            gestureKeys += row.option && ui::fixedPressOf(row.option->id) != nullptr;
        }
        check(settingsFixed == 7 && gestureKeys == 15,
              "the settings screen shows the recipe lists' presses as rows and each gesture's keys on its switch's row");
        // One tree (L-372): Hotkeys shows every feature always open, its children in grey under it.
        bool open = true, children = true;
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].kind == RowKind::Feature) open = open && all[i].expanded;
            if (all[i].kind == RowKind::Option || all[i].kind == RowKind::Action || all[i].kind == RowKind::Fixed)
                children = children && i > 0 && all[i].child() && all[i].feature == all[i-1].feature;
        }
        check(open && children, "Hotkeys is the settings tree, always open");
        ui::SearchQuery speed;
        speed.append("Increase speed");
        auto hit = ui::buildSettingsRows(true, {}, speed, {}, translate);
        check(hit.size() == 3 && hit[1].kind == RowKind::Feature && hit[1].feature->id == "freecamera" && !hit[1].expanded
            && hit[2].action == input::Action::FreeCameraSpeedUp,
            "a child hit shows under its parent without its siblings");
        hit = ui::buildSettingsRows(true, {}, speed, {"freecamera"}, translate);
        check(hit.size() > 3 && hit[1].expanded, "a parent pressed while searching shows all its children");
        bool known = true;
        for (auto const& press : input::fixedPresses) {
            known = known && !ui::featureNameKey(press.feature).empty() && input::fixedCapCount(press) > 0 && press.where != 0;
            if (!press.option.empty()) {
                auto option = settings::find(press.option);
                known = known && option && option->feature == press.feature;
            }
        }
        check(known, "every fixed press names a known feature, its own switch and at least one cap");
    }
    // Every choice an option offers survives normalization: the Durability
    // HUD offered "Per line" while normalize still reset it to the default.
    for (auto const& option : settings::options) {
        Settings value;
        if (!std::holds_alternative<settings::ChoiceValue>(option.read(value))) continue;
        for (int step = 0; step < 8; ++step) {
            option.adjust(value, 1);
            auto chosen = std::get<settings::ChoiceValue>(option.read(value)).label;
            value.normalize();
            check(std::get<settings::ChoiceValue>(option.read(value)).label == chosen,
                  std::format("option {} keeps {} after normalization", option.id, chosen).c_str());
        }
    }
    // L-464 check 1: a number's default and maximum are reachable by its steps, on the
    // slider's positions and by + from the left end (the Recipes backdrop's step of 4
    // could not come back to its 50 %). The right end is the maximum, or the 0 that
    // means no limit (L-469).
    int numbers = 0;
    for (auto const& option : settings::options) {
        if (!option.numeric) continue;
        ++numbers;
        auto const& range = *option.numeric;
        auto const steps = range.steps();
        int const count = settings::stepCount(steps);
        auto same = [](float a, float b) { return std::abs(a - b) <= 1e-4f * std::max(1.f, std::abs(b)); };
        Settings value;
        float const initial = std::get<float>(option.read(value));
        check(initial >= range.minimum && initial <= range.maximum,
              std::format("option {} starts within its range", option.id).c_str());
        check(range.step > 0 && count > 1, std::format("option {} is a slider with steps (L-469)", option.id).c_str());
        check(!ui::optionAction(option.id) && !ui::fixedPressOf(option.id),
              std::format("number row {} has no key cell for its slider to run into", option.id).c_str());
        auto onStep = [&](float v) { return same(settings::stepValue(steps, settings::nearestStep(steps, v)), v); };
        check(onStep(initial) && onStep(range.maximum) && onStep(range.minimum),
              std::format("option {}'s default and ends lie on its slider's positions", option.id).c_str());
        float const left = settings::stepValue(steps, 0), right = settings::stepValue(steps, count - 1);
        check(same(right, range.zeroLast ? 0 : range.maximum) && same(left, range.zeroLast ? range.step : range.minimum),
              std::format("option {}'s slider runs from its smallest value to its maximum or to no limit", option.id).c_str());
        range.write(value, left);
        value.normalize();
        bool reachedDefault = same(std::get<float>(option.read(value)), initial), reachedMaximum = false, reachedRight = count == 1;
        for (int press = 0; press < 5000 && !reachedRight; ++press) {
            float const before = std::get<float>(option.read(value));
            option.adjust(value, 1);
            float const after = std::get<float>(option.read(value));
            if (after == before) break;
            check(same(after, settings::stepValue(steps, press + 1)),
                  std::format("option {}'s + goes to the slider's next position ({} after {})", option.id, after, before).c_str());
            reachedDefault = reachedDefault || same(after, initial);
            reachedMaximum = reachedMaximum || same(after, range.maximum);
            reachedRight = same(after, right);
        }
        check(reachedDefault && reachedMaximum && reachedRight,
              std::format("option {}'s + reaches its default, its maximum and the right end from the left end", option.id).c_str());
        option.adjust(value, -1);
        check(same(std::get<float>(option.read(value)), settings::stepValue(steps, count - 2)),
              std::format("option {}'s - comes back from the right end", option.id).c_str());
    }
    check(numbers == 51, "51 number rows, every one a slider");
    // L-469: positions over a stop list and back, and where a typed value between two stops goes.
    {
        using namespace settings;
        auto const& stops = intervalSteps;
        check(stepCount(stops) == 47 && stepValue(stops, 0) == 1 && stepValue(stops, 19) == 20 && stepValue(stops, 20) == 25
              && stepValue(stops, 35) == 100 && stepValue(stops, 36) == 200 && stepValue(stops, 46) == 1200,
              "the interval stops every tick to 20, every 5 to 100 and every 100 to 1200");
        bool back = true;
        for (int i = 0; i < stepCount(stops); ++i)
            back = back && nearestStep(stops, stepValue(stops, i)) == i
                && stepAt(stops, stepFraction(stops, stepValue(stops, i))) == stepValue(stops, i);
        check(back && stepAt(stops, 0) == 1 && stepAt(stops, 1) == 1200 && stepAt(stops, .5f) == stepValue(stops, 23),
              "a place on the track gives a stop, and a stop gives its place back");
        check(nearestStep(stops, 37) == 22 && stepValue(stops, 22) == 35 && nextStep(stops, 37, 1) == 40 && nextStep(stops, 37, -1) == 35
              && nextStep(stops, 40, 1) == 45 && nextStep(stops, 20, 1) == 25 && nextStep(stops, 100, 1) == 200
              && nextStep(stops, 150, -1) == 100 && nextStep(stops, 1, -1) == 1 && nextStep(stops, 1200, 1) == 1200,
              "a typed 37 sits at the nearest stop, and - and + take it to the next stops");
        auto* interval = find("interaction.attackTicks");
        Settings typed;
        interval->numeric->write(typed, 37);
        typed.normalize();
        bool kept = typed.interaction.attackTicks == 37;
        interval->adjust(typed, 1);
        check(kept && typed.interaction.attackTicks == 40, "a typed interval between stops is kept as typed until it is stepped");
        // "No limit" is the right end: 100 ... 10000, then the saved 0.
        auto const& far = waypointDistanceSteps;
        check(stepCount(far) == 101 && stepValue(far, 0) == 100 && stepValue(far, 99) == 10000 && stepValue(far, 100) == 0
              && nearestStep(far, 0) == 100 && stepFraction(far, 0) == 1 && stepFraction(far, 100) == 0 && stepAt(far, 1) == 0
              && nextStep(far, 10000, 1) == 0 && nextStep(far, 0, 1) == 0 && nextStep(far, 0, -1) == 10000
              && nextStep(far, 100, -1) == 100 && nextStep(far, 50, 1) == 100 && nextStep(far, 50, -1) == 50,
              "no limit comes after the maximum, and the smallest value is one step");
        // A small typed distance stays a distance: only an exact 0 is no limit.
        Settings small;
        small.map.waypointDistance = 40; small.schematic.outlineDistance = 7;
        small.normalize();
        Settings none;
        none.map.waypointDistance = 0; none.schematic.outlineDistance = 0;
        none.normalize();
        Settings beyond;
        beyond.map.waypointDistance = 20000; beyond.schematic.outlineDistance = 100;
        beyond.normalize();
        check(small.map.waypointDistance == 100 && small.schematic.outlineDistance == 16 && none.map.waypointDistance == 0
              && none.schematic.outlineDistance == 0 && beyond.map.waypointDistance == 10000 && beyond.schematic.outlineDistance == 96,
              "a typed 40 or 7 becomes one step, not no limit");
        check(stepCount(outlineDistanceSteps) == 13 && stepValue(outlineDistanceSteps, 0) == 16 && stepValue(outlineDistanceSteps, 12) == 0,
              "the ghost outline distance runs from 16 to 192, then no limit");
        NumberSteps const even{.02f, .3f, .01f};
        check(stepCount(even) == 29 && std::abs(stepValue(even, 28) - .3f) < 1e-5f && nearestStep(even, .1f) == 8
              && std::abs(nextStep(even, .1f, 1) - .11f) < 1e-5f && std::abs(nextStep(even, .1f, -1) - .09f) < 1e-5f
              && stepFraction(even, 9) == 1 && stepFraction(even, std::numeric_limits<float>::quiet_NaN()) == 0,
              "even steps count from the minimum and clamp at the ends");
    }
    // L-464 check 2: every percent steps by 5, and a number whose smallest value is 0 says what
    // that 0 is: no limit (the right end, a word), does nothing (a word), or a quantity.
    {
        constexpr std::array<std::string_view, 9> quantity{"inventory.restockThreshold", "visuals.highlightStrength",
            "interaction.elytraReturnSeconds", "camera.flightSmoothness", "camera.zoomSmoothness", "camera.smoothness",
            "camera.smoothCameraZoom", "inventory.recipesBackdrop", "inventory.massCraftDelay"};
        constexpr std::array<std::string_view, 3> moreQuantity{"interface.hudBackgroundOpacity", "schematic.ghostTint", "schematic.ghostLineWidth"};
        // L-473: the control fits the value. Two values with one of them "not" are a switch; lists of amounts are sliders
        // and so take no key; named alternatives of equal weight stay steppers with a key.
        {
            auto kind = [](std::string_view id) {
                auto const& option = *settings::find(id);
                return option.numeric ? 2 : std::holds_alternative<bool>(option.read(Settings{})) ? 0 : 1;
            };
            check(kind("information.debugBackground") == 0 && kind("information.realTimeDisplay") == 0,
                  "Debug view's line background and the Info HUD's date are switches");
            check(kind("camera.freeCameraUndergroundHold") == 2 && kind("map.zoom") == 2
                  && !ui::takesRowKey(*settings::find("camera.freeCameraUndergroundHold")) && !ui::takesRowKey(*settings::find("map.zoom")),
                  "the underground hold and the minimap's width are sliders without a key");
            check(ui::typesNumber(*settings::find("map.zoom")) && !ui::typesNumber(*settings::find("camera.freeCameraUndergroundHold"))
                  && !ui::typesNumber(*settings::find("schematic.ghostLineWidth")) && !ui::typesNumber(*settings::find("camera.freecameraActivation")),
                  "a width in blocks is typed; a slider of words and a stepper are not");
            check(kind("camera.freecameraActivation") == 1 && kind("camera.freeCameraWorldFixed") == 1 && kind("inventory.toolSwitchSlot") == 1
                  && ui::takesRowKey(*settings::find("information.debugBackground")) && ui::takesRowKey(*settings::find("information.realTimeDisplay")),
                  "two named alternatives and a slot's name stay steppers; the new switches keep their key");
        }
        auto listed = [&](std::string_view id) {
            return std::ranges::find(quantity, id) != quantity.end() || std::ranges::find(moreQuantity, id) != moreQuantity.end();
        };
        auto english = [&](settings::Option const& option, float v) {
            return ui::optionValueText(option, settings::OptionValue{v}, translate);
        };
        auto percentBy5 = [](settings::NumericOption const& range) { return range.step == 5 && range.stops.empty(); };
        // 0 for "not declared", else which of the three the row's 0 is.
        enum { Undeclared, NoLimit, DoesNothing, Quantity, NoZero };
        auto zeroKind = [&](std::string_view id, settings::NumericOption const& range) {
            // A range across 0 may name its middle (the restriction height's anchor row).
            if (range.minimum != 0) return !range.zeroLast && (range.zero.empty() || range.minimum < 0) ? NoZero : Undeclared;
            if (range.zeroLast) return range.zero.empty() ? Undeclared : NoLimit;
            if (!range.zero.empty()) return DoesNothing;
            return listed(id) ? Quantity : Undeclared;
        };
        // A number carries its unit: its value is never digits alone. The HUD line height counts the HUD's own
        // units, which have no name on screen.
        auto bare = [](std::string_view text) {
            return !text.empty() && text.find_first_not_of("0123456789.,- ") == std::string_view::npos;
        };
        int percents = 0, unlimited = 0, never = 0;
        for (auto const& option : settings::options) {
            if (!option.numeric) continue;
            auto const& range = *option.numeric;
            check(option.id == "interface.hudRowHeight" || (!bare(english(option, range.maximum)) && !bare(english(option, range.smallest()))),
                  std::format("number {} shows its unit", option.id).c_str());
            if (translate(option.label).find('%') != std::string::npos) {
                ++percents;
                check(percentBy5(range), std::format("percent {} steps by 5", option.id).c_str());
            }
            auto const kind = zeroKind(option.id, range);
            check(kind != Undeclared, std::format("{}'s 0 is declared: no limit, does nothing, or a quantity (L-464 check 2)", option.id).c_str());
            if (kind == NoLimit) {
                ++unlimited;
                check(english(option, 0) == "Unlimited" && english(option, range.maximum) != "Unlimited",
                      std::format("{}'s no limit shows a word at the right end", option.id).c_str());
            } else if (kind == DoesNothing) {
                ++never;
                check(english(option, 0) == "Never", std::format("{}'s 0 says the row does nothing", option.id).c_str());
            }
        }
        // Every slider's value column fits each value it can show, so the track never moves under a drag.
        for (auto const& option : settings::options) {
            if (!option.numeric) continue;
            for (auto locale : {"en_US", "ja_JP", "zh_CN", "zh_TW"}) {
                auto length = [&](float v) {
                    auto const text = ui::optionValueText(option, settings::OptionValue{v}, [&](std::string_view key) { return std::string(ui::translations::find(key, locale)); });
                    return std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
                };
                decltype(length(0)) room = 0, longest = 0;
                for (float v : settings::widestValues(*option.numeric)) room = std::max(room, length(v));
                auto const steps = option.numeric->steps();
                for (int i = 0; i < settings::stepCount(steps); ++i) longest = std::max(longest, length(settings::stepValue(steps, i)));
                check(longest <= room, std::format("{}'s value column fits its longest value ({})", option.id, locale).c_str());
            }
        }
        // The check bites: the old 4 % step, a new row from 0 nobody classified, and a no limit without its word.
        check(bare("12") && bare("0.5") && !bare("12 blocks") && !bare("50%") && !bare("Unlimited") && !bare(""),
              "a value of digits alone is caught");
        check(!percentBy5({0, 100, nullptr, 4}) && zeroKind("made.upRange", {0, 64, nullptr, 1}) == Undeclared
              && zeroKind("made.upRange", {0, 64, nullptr, 1, 0, nullptr, {}, true}) == Undeclared
              && zeroKind("made.upRange", {4, 64, nullptr, 1, 0, nullptr, {}, false, "number.never"}) == Undeclared
              && zeroKind("made.upRange", {4, 64, nullptr, 1}) == NoZero,
              "check 2 fails a 4 % step, an unclassified 0 and a word on a row that never shows 0");
        {
            auto const& height = *settings::find("interaction.restrictionHeight");
            check(english(height, 0) == "anchor row only" && english(height, 2) == "2 up" && english(height, -3) == "3 down",
                  "the restriction height reads by direction, not by sign");
        }
        check(percents == 29 && unlimited == 2 && never == 1, "29 percent rows, two that end in no limit and one whose 0 keeps");
        check(ui::translations::find("number.unlimited", "ja_JP") == "無制限" && ui::translations::find("number.never", "ja_JP") == "消さない"
              && ui::translations::find("number.unlimited", "zh_CN") == "无限制" && ui::translations::find("number.unlimited", "zh_TW") == "無限制"
              && ui::translations::find("number.never", "zh_CN") == "不移除",
              "the end words as decided");
        auto slot = settings::find("inventory.fakeOffhandSlot");
        check(slot && !slot->numeric && ui::optionValueText(*slot, slot->read(Settings{}), translate) == "Hotbar 9"
              && ui::translations::find("hotbarSlot.9", "ja_JP") == "ホットバーの 9",
              "Fake offhand's slot is named as a hotbar slot, not a bare number");
    }
    // L-464 check 4: an Experimental feature is off until the player turns it on (DESIGN.md).
    // Check 12 (L-465): the features that start on are named here, so a new one that starts on
    // fails until it is added, a choice made knowingly (DESIGN.md "Product" has the criterion).
    {
        // Eleven the criterion gives, the map layers Map marks and Radar (their feature's content) and
        // the two kept against it: Waypoints and Tool protection.
        std::set<std::string_view> const startOn{"previews", "itemDetails", "lockedTrades", "repeatTrades", "englishSearch",
            "sorting", "offhandSwap", "toolGuard", "saturation", "shapes", "mapMarks", "radar", "waypoints",
            "automationStatus", "bookPaste"};
        auto differs = [](std::set<std::string_view> const& listed, bool wantUnlisted) {
            std::string names;
            for (auto const& feature : ui::features) {
                if (feature.toggle.empty()) continue;
                auto found = settings::find(feature.toggle);
                bool const on = found && std::get<bool>(found->read(Settings{}));
                if (on != listed.contains(feature.id) && on == wantUnlisted) names += std::string(feature.id) + " ";
            }
            return names;
        };
        for (auto const& feature : ui::features) {
            if (feature.toggle.empty()) continue;
            auto found = settings::find(feature.toggle);
            check(found && !(feature.experimental && std::get<bool>(found->read(Settings{}))),
                  std::format("Experimental {} is off by default", feature.id).c_str());
        }
        check(differs(startOn, true).empty(), ("features that start on without being listed (L-464 check 12): " + differs(startOn, true)).c_str());
        check(differs(startOn, false).empty(), ("listed as starting on but off: " + differs(startOn, false)).c_str());
        auto without = startOn, extra = startOn;
        without.erase("saturation");
        extra.insert("edgeGuard");
        check(differs(without, true) == "saturation " && differs(extra, false) == "edgeGuard ",
              "check 12 names a feature that starts on unlisted, and one listed that starts off");
        for (auto id : startOn)
            check(std::ranges::any_of(ui::features, [&](auto const& feature) { return feature.id == id; }),
                  std::format("{} in the start-on list is a feature", id).c_str());
    }
    // L-464 check 11: an English feature name capitalizes its first word only, but for
    // proper names and abbreviations (L-416 rule 8).
    {
        auto sentenceCase = [](std::string_view name) {
            static constexpr std::string_view kept[]{"HUD", "NBT", "FreeCamera", "Freelook", "English"};
            bool first = true;
            for (size_t at = 0; at < name.size();) {
                auto end = name.find(' ', at);
                if (end == std::string_view::npos) end = name.size();
                auto word = name.substr(at, end - at);
                if (!first && !word.empty() && word[0] >= 'A' && word[0] <= 'Z'
                    && std::ranges::find(kept, word) == std::end(kept)) return false;
                first = false;
                at = end + 1;
            }
            return true;
        };
        check(!sentenceCase("Night Vision") && !sentenceCase("Hide Offhand Item") && sentenceCase("Night vision")
              && sentenceCase("Info HUD") && sentenceCase("FreeCamera") && sentenceCase("Search English names too"),
              "the feature name check tells title case from sentence case");
        for (auto const& feature : ui::features)
            check(sentenceCase(translate(feature.name)),
                  std::format("feature {}'s English name capitalizes only its first word", feature.id).c_str());
    }
    // L-468: a row that needs another row of its feature (L-416 rule 3).
    {
        auto english = [&](std::string_view key) { return translate(key); };
        auto japanese = [](std::string_view key) { return std::string(ui::translations::find(key, "ja_JP")); };
        Settings value;
        value.inventory.toolSwitch = true;
        value.inventory.toolSwitchInventory = false;
        check(ui::rowPause("toolSwitch", "inventory.toolSwitchSlot", value) == ui::RowPause::NeededRow
              && ui::rowPause("toolSwitch", "inventory.toolSwitchDrop", value) == ui::RowPause::None,
              "a row dims while the row it needs is off; its siblings do not");
        value.inventory.toolSwitchInventory = true;
        check(ui::rowPause("toolSwitch", "inventory.toolSwitchSlot", value) == ui::RowPause::None, "the needed row on: the row works");
        value.inventory.toolSwitch = false;
        value.inventory.toolSwitchInventory = false;
        check(ui::rowPause("toolSwitch", "inventory.toolSwitchSlot", value) == ui::RowPause::MainSwitch,
              "the main switch speaks first: turning the needed row on would not help yet");
        Settings lines;
        lines.information.hud = true;
        lines.information.dimension = false;
        lines.information.biome = true;
        check(ui::rowPause("infoHud", "information.biomeDisplay", lines) == ui::RowPause::None, "one of two needed rows is enough");
        lines.information.biome = false;
        check(ui::rowPause("infoHud", "information.biomeDisplay", lines) == ui::RowPause::NeededRow, "both needed rows off: the row does nothing");
        check(!ui::rowDims("infoHud", "information.biomeDisplay", lines), "a row that leans on two rows is not dimmed by them");
        lines.information.hud = false;
        check(ui::rowDims("infoHud", "information.biomeDisplay", lines), "the main switch dims it like any row");
        lines.information.hud = true;
        check(ui::rowNeedNote(*ui::rowNeed("inventory.toolSwitchSlot"), false, english) == "\"Fetch from inventory\" is off"
              && ui::rowNeedNote(*ui::rowNeed("information.biomeDisplay"), false, japanese) == "「ディメンション」と「バイオーム」がオフ"
              && ui::rowNeedNote(*ui::rowNeed("information.realTimeDisplay"), true, japanese)
                  == "「現実時刻」がオフ: この設定は保たれますが、オンにするまで働きません。",
              "the note names the rows that are off, short for a toast and whole for the footer");
        // The one table of rows under a row (L-476): what it names exists, in one feature, one level deep.
        int needCount = 0, keyCount = 0;
        for (auto const& entry : ui::rowsUnder) {
            auto const what = [&](char const* text) { return std::format("{} {}", entry.row, text); };
            auto const* upper = settings::find(entry.under);
            check(upper && (!ui::rowUnder(entry.under) || !ui::rowUnder(entry.under)->also.empty()) && &entry == ui::rowUnder(entry.row), what("is declared once, under a row that is drawn under none").c_str());
            if (ui::declaresKey(entry)) {
                ++keyCount;
                auto action = std::ranges::find_if(input::actions, [&](auto const& a) { return a.id == entry.row; });
                auto fixed = std::ranges::find_if(input::fixedPresses, [&](auto const& p) { return p.name == entry.row; });
                auto const feature = action != input::actions.end() ? action->feature : fixed != input::fixedPresses.end() ? fixed->feature : std::string_view{};
                check(feature == upper->feature && entry.also.empty() && !ui::rowNeed(entry.row),
                      what("is a key of the row's feature and needs nothing").c_str());
                continue;
            }
            ++needCount;
            auto const* row = settings::find(entry.row);
            auto need = ui::rowNeed(entry.row);
            check(row && need && row->feature == upper->feature, what("is a setting of the row's feature").c_str());
            for (auto id : need->needs) {
                auto needed = id.empty() ? nullptr : settings::find(id);
                check(id.empty() || (needed && needed->feature == row->feature && std::holds_alternative<bool>(needed->read(Settings{}))),
                      what("needs a switch of its own feature").c_str());
            }
        }
        // L-476 A: the rows found leaning on a sibling switch.
        {
            Settings off;
            off.map.radar = off.map.radarPlayers = false;
            Settings players = off;
            players.map.radar = true;
            check(ui::rowPause("radar", "map.radarNames", players) == ui::RowPause::NeededRow
                  && ui::rowPause("radar", "map.radarEdge", players) == ui::RowPause::NeededRow
                  && ui::rowPause("radar", "map.radarNames", off) == ui::RowPause::MainSwitch
                  && ui::rowPause("radar", "map.radarHostile", players) == ui::RowPause::None
                  && ui::rowPause("radar", "map.radarKindOutline", players) == ui::RowPause::None,
                  "Radar's two player rows pause while Players is off; the outline row does not (the held key draws faces)");
            Settings previews;
            previews.inspection.shulkerPreviews = previews.inspection.bundlePreviews = false;
            bool const both = ui::rowPause("previews", "inspection.emptyPreviews", previews) == ui::RowPause::NeededRow
                && !ui::rowDims("previews", "inspection.emptyPreviews", previews);
            previews.inspection.shulkerPreviews = true;
            check(both && ui::rowPause("previews", "inspection.emptyPreviews", previews) == ui::RowPause::None,
                  "Show empty ones pauses only while both previews are off");
            Settings plain;
            plain.map.seedLink = false;
            plain.interaction.breaking = plain.interaction.placement = false;
            check(ui::rowDims("worldMap", "map.seedSite", plain) && !ui::rowDims("worldMap", "map.seedLink", plain),
                  "a row under one row dims while that row is off");
            bool const neither = ui::rowPause("restrictions", "interaction.restrictionShape", plain) == ui::RowPause::NeededRow;
            plain.interaction.placement = true;
            check(neither && ui::rowPause("restrictions", "interaction.restrictionShape", plain) == ui::RowPause::None
                  && ui::rowPause("restrictions", "interaction.restrictionHeight", plain) == ui::RowPause::None,
                  "the shape and its height work while breaking or placement restriction is on (L-15)");
            check(ui::rowPause("worldMap", "map.seedSite", plain) == ui::RowPause::NeededRow, "Seed map pauses without the seed link");
            check(ui::rowNeedNote(*ui::rowNeed("inspection.emptyPreviews"), false, english) == "\"Shulker box previews\" and \"Bundle previews\" are off",
                  "the note names the two rows in the screen's order");
        }
        for (auto const& option : settings::options) check(option.id.find('.') != std::string_view::npos && !option.id.starts_with("fixed."), "an option's id has a dot and is no fixed press's name");
        for (auto const& action : input::actions) check(action.id.find('.') == std::string_view::npos, "an action's id has none");
        // L-471: a key that acts only while held has a row of its own; it sits right under the row it flips (L-474).
        {
            std::set<std::string_view> open{"waypoints", "radar"};
            auto map = ui::buildSettingsRows(false, "section.world", {}, open, translate);
            auto keyUnder = [&](std::string_view option) {
                std::optional<input::Action> next;
                for (size_t i = 0; i + 1 < map.size(); ++i)
                    if (map[i].option && map[i].option->id == option && map[i + 1].kind == RowKind::Action) next = map[i + 1].action;
                return next;
            };
            check(keyUnder("map.waypointsWorld") == input::Action::HideWaypoints && keyUnder("map.radarFaces") == input::Action::RadarFaces
                  && !ui::optionAction("map.waypointsWorld") && !ui::optionAction("map.radarFaces")
                  && input::actions[static_cast<size_t>(input::Action::HideWaypoints)].behavior == input::Behavior::Hold
                  && input::actions[static_cast<size_t>(input::Action::RadarFaces)].behavior == input::Behavior::Hold
                  && std::holds_alternative<bool>(settings::find("map.waypointsWorld")->read(Settings{})),
                  "the two held keys have a row under the switch they flip, and Show in the world is a switch without them");
            check(translate(ui::actionTranslationKey(input::Action::HideWaypoints)) == "Flip the world display while held"
                  && ui::translations::find(ui::actionTranslationKey(input::Action::RadarFaces), "ja_JP") == "押している間、顔と点を入れ替える",
                  "the command rows are named after what the key does while held");
        }
        // L-464 checks 5 and 9 on the whole table, every feature open.
        std::set<std::string_view> all;
        for (auto const& feature : ui::features) all.insert(feature.id);
        auto table = ui::buildSettingsRows(false, {}, {}, all, translate);
        int dependent = 0;
        for (size_t i = 0; i < table.size(); ++i) {
            if (ui::rowNeed(ui::declaredId(table[i]))) ++dependent;
            check(ui::underItsRow(table, i), std::format("{} sits right under the row it needs",
                  table[i].option ? table[i].option->id : std::string_view{}).c_str());
        }
        check(dependent == needCount, "every row that declares a need is on the settings screen");
        check(ui::settingsBeforeCommands(table), "command rows come after a feature's setting rows");
        check(ui::settingsBeforeCommands(ui::buildSettingsRows(true, {}, {}, all, translate)), "Hotkeys lists them in the same order");
        // The checks bite: a dependent row moved away from its row, and a command above a setting.
        auto at = [&](std::string_view id) {
            return std::find_if(table.begin(), table.end(), [&](auto const& row) { return row.option && row.option->id == id; });
        };
        std::vector<ui::SettingsRow> moved{*at("inventory.toolSwitchInventory"), *at("inventory.toolSwitchDrop"), *at("inventory.toolSwitchSlot")};
        std::vector<ui::SettingsRow> anvil{*at("inventory.enchantOrderAnvil"), *at("inventory.enchantOrderAnvilChoose"), *at("inventory.enchantOrderAnvilMarks")};
        check(!ui::underItsRow(moved, 2) && ui::underItsRow(anvil, 2) && ui::underItsRow(anvil, 1),
              "a row between breaks it, but for one that needs the same row");
        auto command = std::find_if(table.begin(), table.end(), [](auto const& row) { return row.action == input::Action::Sort; });
        std::vector<ui::SettingsRow> mixed{*command, *at("inventory.sortContainers")};
        check(command != table.end() && !ui::settingsBeforeCommands(mixed), "a command above a setting row is found");
        // L-474: a key that acts on one row only sits right under it, the one exception to "commands last".
        {
            auto ids = [&](std::string_view feature) {
                std::vector<std::string> out;
                for (auto const& row : table) {
                    if (!row.child() || !row.feature || row.feature->id != feature) continue;
                    if (row.kind == ui::RowKind::Option) out.emplace_back(row.option->id);
                    else if (row.kind == ui::RowKind::Action) out.emplace_back(input::actions[static_cast<size_t>(*row.action)].id);
                }
                return out;
            };
            using Order = std::vector<std::string>;
            int under = 0;
            for (size_t i = 0; i < table.size(); ++i) {
                if (auto const* entry = ui::rowUnder(ui::declaredId(table[i])); entry && ui::declaresKey(*entry)) ++under;
                check(ui::underItsRow(table, i), "a key that acts on one row sits right under that row");
            }
            check(under == keyCount, "every key declared under a row is on the settings screen");
            auto key = [&](input::Action action) {
                return std::find_if(table.begin(), table.end(), [&](auto const& row) { return row.kind == ui::RowKind::Action && row.action == action; });
            };
            std::vector<ui::SettingsRow> apart{*at("map.waypointsWorld"), *at("map.waypointMeasure"), *key(input::Action::HideWaypoints)};
            std::vector<ui::SettingsRow> pair{*at("map.zoom"), *key(input::Action::MinimapZoomIn), *key(input::Action::MinimapZoomOut)};
            check(!ui::underItsRow(apart, 2) && ui::underItsRow(pair, 1) && ui::underItsRow(pair, 2),
                  "a row between breaks it, but for the same row's other key");
            // The orders read through with the maintainer (2026-12-09).
            check(ids("waypoints") == Order{"map.waypointsWorld", "hidewaypoints", "map.waypointBeam", "map.waypointsShared", "map.waypointsMine", "map.waypointMeasure", "map.waypointDistance", "map.waypointArrival",
                      "map.waypointsCrossScale", "map.waypointsDeath", "map.waypointsDeathTemporary", "addwaypoint", "openwaypoints"},
                  "Waypoints: the world display, its key and its light beam, the shared ones and one's own, the three distances, the converted display, the death points, the commands");
            check(ids("freecamera") == Order{"camera.freecameraActivation", "camera.freeCameraLeaveOnHit", "camera.freeCameraWorldFixed",
                      "camera.freeCameraSpeed", "freecameraspeedup", "freecameraspeeddown", "camera.freeCameraHide", "camera.freeCameraUndergroundHold"},
                  "FreeCamera: how it starts and ends, how it moves, what is drawn");
            check(ids("debugView") == Order{"information.debugEntityKinds", "information.debugEntityTypes", "information.debugLabels",
                      "information.debugShadow", "information.debugBackground", "information.debugHideHud", "information.debugHideTarget", "map.debugHide"},
                  "Debug view: what it shows, its look, what it hides while open");
            check(ids("zoom") == Order{"camera.zoomActivation", "camera.magnification", "camera.zoomResetOnRelease", "camera.zoomWideAngle",
                      "camera.zoomSmoothness", "camera.showMagnification"}, "Zoom: the reset under the magnification, the readout last");
            check(ids("handRestock") == Order{"inventory.restockOffhand", "inventory.restockShulkerBoxes", "inventory.restockBuckets",
                      "inventory.restockThreshold", "inventory.restockFromHotbar", "inventory.restockOrder"}, "Hand restock: what, when, from where");
            check(ids("lightOverlay") == Order{"overlays.lightValue", "overlays.lightFacing", "overlays.lightRange"}, "Light overlay: the numbers' rows together");
            auto radar = ids("radar");
            auto place = [&](std::string_view id) { return std::ranges::find(radar, id) - radar.begin(); };
            check(place("map.radarItems") + 1 == place("map.radarInvisible") && place("map.radarFaces") + 1 == place("radarfaces"),
                  "Radar: the invisible ones after the kinds, the held swap under the faces row");
            auto minimap = ids("minimap");
            check(minimap.size() > 3 && minimap[0] == "map.zoom" && minimap[1] == "minimapzoomin" && minimap[2] == "minimapzoomout"
                  && minimap.back() == "minimapenlarge", "Minimap: the zoom keys under the width, the held enlarge last");
            auto english = [&](std::string_view k) { return translate(k); };
            check(ui::actionTitle(input::Action::HideWaypoints, english) == "Waypoints > Flip the world display while held"
                  && translate(ui::actionTranslationKey(input::Action::HideWaypoints, true)) == "Flip while held",
                  "a held key is named short under its row and whole when named alone");
            auto const flip = static_cast<size_t>(key(input::Action::HideWaypoints) - table.begin());
            std::vector<ui::SettingsRow> alone{*key(input::Action::AddWaypoint), *key(input::Action::HideWaypoints)};
            ui::SearchQuery flipQuery;
            flipQuery.set("flip the world");
            auto found = ui::buildSettingsRows(false, {}, flipQuery, all, translate);
            auto hit = std::find_if(found.begin(), found.end(), [](auto const& row) { return row.action == input::Action::HideWaypoints; });
            check(translate(ui::actionRowNameKey(table, flip)) == "Flip while held"
                  && translate(ui::actionRowNameKey(alone, 1)) == "Flip the world display while held"
                  && translate(ui::actionRowNameKey(alone, 0)) == translate(ui::actionTranslationKey(input::Action::AddWaypoint, true))
                  && hit != found.end()
                  && (translate(ui::actionRowNameKey(found, static_cast<size_t>(hit - found.begin()))) == "Flip while held")
                         == ui::underItsRow(found, static_cast<size_t>(hit - found.begin())),
                  "a search that lists the held key without its row names it whole");
            // L-475: a row that belongs to the row above is drawn one step in; the list stays flat.
            int marked = 0;
            for (size_t i = 0; i < table.size(); ++i) {
                auto const& row = table[i];
                if (!row.child()) { check(!row.under && !row.guidePasses, "only a feature's rows are under a row"); continue; }
                bool later = false, nextUnder = i + 1 < table.size() && table[i + 1].child() && table[i + 1].under;
                for (size_t j = i + 1; j < table.size() && table[j].child(); ++j) later = later || !table[j].under;
                if (row.under) {
                    ++marked;
                    check(i > 0 && table[i - 1].child() && row.guidePasses == later && row.lastChild == !nextUnder,
                          "a row under a row follows a row of its feature; its guide ends with the rows under that one");
                } else
                    check(row.lastChild == !later && !row.guidePasses, "a feature's guide ends at its last row that is not under another");
            }
            int twoRows = 0;
            for (auto const& entry : ui::rowsUnder) twoRows += !entry.also.empty();
            check(twoRows == 4 && !at("inspection.emptyPreviews")->under && at("inspection.emptyPreviews") == at("inspection.bundlePreviews") + 1
                  && at("interaction.restrictionHeight") == at("interaction.restrictionShape") + 1
                  && !at("interaction.restrictionShape")->under && at("interaction.restrictionShape") == at("interaction.placement") + 2,
                  "a row that needs one of two rows stands after them as a plain row");
            {
                // The restrictions (maintainer 2026-12-21): each stepped-in row right under the row it belongs to.
                auto const face = at("interaction.placementFace");
                auto const wheel = at("interaction.restrictionHeight") + 1;
                check(face == at("interaction.placement") + 1 && face->under && face->lastChild && face->guidePasses
                      && wheel->kind == RowKind::Fixed && wheel->under && wheel->lastChild && !at("interaction.restrictionHeight")->under
                      && !at("interaction.restrictionFaces")->under && at("interaction.restrictionFaces") == wheel + 1
                      && at("interaction.restrictionFacesOpacity")->under,
                      "the restrictions: the face under placement, the wheel under the height, the opacity under the region");
            }
            check(marked == needCount + keyCount - twoRows,
                  "every row that needs a row and every key under a row is drawn one step in");
            check(!at("information.biomeDisplay")->under && !at("information.biome")->under && !at("information.dimension")->under
                  && at("inventory.enchantOrderAnvilChoose")->under && at("inventory.enchantOrderAnvilMarks")->under
                  && !at("inventory.enchantOrderAnvilChoose")->lastChild && at("inventory.enchantOrderAnvilMarks")->lastChild
                  && key(input::Action::HideWaypoints)->under && !key(input::Action::HideWaypoints)->lastChild
                  && key(input::Action::HideWaypoints)->guidePasses && !key(input::Action::AddWaypoint)->under
                  && at("map.waypointBeam")->under && at("map.waypointBeam")->lastChild
                  && key(input::Action::MinimapZoomIn)->under && !key(input::Action::MinimapZoomIn)->lastChild
                  && key(input::Action::MinimapZoomOut)->lastChild,
                  "the row under two rows, two rows under one, a key under its row, two keys under one");
            std::vector<ui::SettingsRow> last{*at("map.waypointMeasure"), *at("map.waypointsDeath"), *at("map.waypointsDeathTemporary")};
            for (auto& row : last) row.lastChild = row.under = row.guidePasses = false;
            ui::markRowsUnder(last);
            check(!last[0].lastChild && last[1].lastChild && last[2].under && last[2].lastChild && !last[2].guidePasses,
                  "a feature that ends in a row under a row ends its own guide at the row above");
            std::vector<ui::SettingsRow> without{*at("map.waypointMeasure"), *at("map.waypointsDeathTemporary"), *key(input::Action::HideWaypoints)};
            ui::markRowsUnder(without);
            check(!without[1].under && !without[2].under && without[2].lastChild && !without[1].lastChild,
                  "a row listed without the row it belongs to is a plain row");
            check(hit->under == ui::underItsRow(found, static_cast<size_t>(hit - found.begin())), "a search hit too");
            // A hit on a row that belongs to a row lists that row too, so it never reads as a plain row there.
            auto search = [&](char const* text, bool hotkeysView) {
                ui::SearchQuery q;
                q.set(text);
                return ui::buildSettingsRows(hotkeysView, {}, q, all, translate);
            };
            auto optionAt = [](std::vector<ui::SettingsRow> const& list, std::string_view id) {
                return std::find_if(list.begin(), list.end(), [&](auto const& row) { return row.option && row.option->id == id; });
            };
            check(hit->under && hit != found.begin() && (hit - 1)->option && (hit - 1)->option->id == "map.waypointsWorld"
                  && translate(ui::actionRowNameKey(found, static_cast<size_t>(hit - found.begin()))) == "Flip while held",
                  "a search for the held key lists the row it flips above it");
            auto death = search("temporary death", false);
            auto temporary = optionAt(death, "map.waypointsDeathTemporary");
            check(temporary != death.end() && temporary->under && (temporary - 1)->option->id == "map.waypointsDeath"
                  && optionAt(death, "map.waypointMeasure") == death.end(), "a search for a row that needs a row lists that row, not its other siblings");
            auto named = search("name display", false);
            check(optionAt(named, "information.biomeDisplay") != named.end() && !optionAt(named, "information.biomeDisplay")->under
                  && optionAt(named, "information.dimension") == named.end() && optionAt(named, "information.biome") == named.end(),
                  "a row that needs one of two rows is found alone, as a plain row");
            auto zoomKey = search("zoom the minimap in", true);
            auto zoomIn = std::find_if(zoomKey.begin(), zoomKey.end(), [](auto const& row) { return row.action == input::Action::MinimapZoomIn; });
            check(zoomIn != zoomKey.end() && !zoomIn->under && optionAt(zoomKey, "map.zoom") == zoomKey.end(),
                  "Hotkeys has no row for a slider: its keys stay plain rows there");
        }
        // Where the moved rows are (L-416 rules 2 and 3).
        check(at("map.compass")->feature->id == "minimap" && at("map.biome")->feature->id == "minimap"
              && at("map.debugHide")->feature->id == "debugView" && at("map.debugHide") == at("information.debugHideTarget") + 1,
              "Map text's rows are Minimap's, and the minimap's Debug view row sits with the other two");
        check(at("information.paperDollPosition") == at("information.chatPosition") + 1
              && at("information.scoreboardPosition") == at("information.paperDollPosition") + 1
              && at("information.bossBarPosition") == at("information.scoreboardPosition") + 1,
              "Game HUD's parts follow the editor's order");
    }
    // L-464 check 3: a row without its own help shows its feature's help, so the gap
    // is not seen. Counted but for a feature's own switch, whose help that is; the
    // count only goes down (lower it here when a row gets its help). An editor's options are not rows.
    {
        constexpr int rowsWithoutHelp = 21;
        auto ownHelp = [](std::string_view id) {
            return !ui::translations::find("help." + std::string(id), "en_US").empty();
        };
        check(ownHelp("map.round") && !ownHelp("map.noSuchRow"), "the help check tells a row with its own help from one without");
        int missing = 0;
        for (auto const& option : settings::options) {
            bool featureSwitch = std::ranges::any_of(ui::features, [&](auto const& feature) { return feature.toggle == option.id; });
            if (!featureSwitch && !ui::editorOnly(option) && !ownHelp(option.id)) ++missing;
        }
        check(missing == rowsWithoutHelp, std::format("{} rows have no help of their own, not {}", missing, rowsWithoutHelp).c_str());
    }
    // L-464 check 10: the game's own parts are "the game's" in every language (L-416 rule 8).
    {
        auto borrowed = [](std::string_view text) {
            for (std::string_view word : {"vanilla", "Vanilla", "バニラ", "原版"})
                if (text.find(word) != std::string_view::npos) return true;
            return false;
        };
        check(borrowed("stays vanilla") && borrowed("バニラの動作") && borrowed("保持原版行为") && !borrowed("stays the game's"),
              "the word check finds vanilla in each language");
        for (std::size_t i = 0; i < ui::translations::entries.size(); ++i)
            for (auto locale : ui::translations::locales)
                check(!borrowed(ui::translations::text(i, locale)),
                      std::format("{} says vanilla instead of the game's", ui::translations::entries[i].key).c_str());
    }
    // Every name the UI resolves from the catalogs exists in every language
    // (L-158): checked from the catalogs, not the tables.
    for (auto locale : {"en_US", "ja_JP", "zh_CN", "zh_TW"}) {
        auto has = [&](std::string_view key, std::string_view what) {
            check(!key.empty() && !ui::translations::find(key, locale).empty(),
                  std::format("{} has a {} label ({})", what, locale, key).c_str());
        };
        for (auto section : ui::sections) has(section, section);
        for (auto const& press : input::fixedPresses) {
            if (!press.name.empty()) has(press.name, press.name);
            for (int i = 0; i < input::fixedCapCount(press); ++i)
                if (!press.caps[i].text.empty()) has(press.caps[i].text, press.name);
        }
        for (auto key : {"where.short.gameplay", "where.short.itemScreen", "where.short.window", "where.short.outsideWorld",
                 "where.line", "where.withNote", "where.join", "where.target.lamiumList", "where.target.gameSlot",
                 "where.cond.freeCamera", "where.cond.recipes", "where.cond.plan", "fixed.help", "fixed.helpSwitch", "fixed.helpShapeKey"})
            has(key, key);
        for (auto const& group : ui::groups) has(group.key, group.key);
        for (auto const& feature : ui::features) {
            has(feature.name, feature.id);
            has(feature.description, feature.id);
        }
        for (size_t i = 0; i < static_cast<size_t>(input::Action::Count); ++i) {
            auto action = static_cast<input::Action>(i);
            if (input::retired(action)) continue;
            // A toggle key or a keyed option is named by the tree alone (L-372).
            if (!ui::namedByTree(action)) {
                has(ui::actionTranslationKey(action), input::actions[i].id);
                has(ui::actionTranslationKey(action, true), input::actions[i].id);
            }
            check(!ui::actionTitle(action, [&](std::string_view key) { return std::string(ui::translations::find(key, locale)); }).empty(), "every action has a composed name");
            if (input::actions[i].behavior == input::Behavior::Toggle) has(ui::toggleToastKey(action), input::actions[i].id);
        }
        for (auto feature : paused::gatedFeatures) has(ui::featureNameKey(feature), feature);
        // Search finds an action row by the child label it shows.
        auto local = [&](std::string_view key) { return std::string(ui::translations::find(key, locale)); };
        ui::SearchQuery shown;
        shown.append(local(ui::actionTranslationKey(input::Action::FreeCameraSpeedUp, true)));
        auto found = ui::buildSettingsRows(false, {}, shown, {}, local);
        check(std::any_of(found.begin(), found.end(), [](auto const& row) { return row.action == input::Action::FreeCameraSpeedUp; }),
              std::format("search finds the {} child action label", locale).c_str());
        Settings value;
        for (auto const& option : settings::options) {
            if (!std::holds_alternative<settings::ChoiceValue>(option.read(value))) continue;
            Settings cycled;
            for (int step = 0; step < 32; ++step, option.adjust(cycled, 1))
                has(std::get<settings::ChoiceValue>(option.read(cycled)).label, option.id);
        }
    }
    ui::SearchQuery query;
    std::set<std::string_view> expanded;
    for (auto const& feature : ui::features) expanded.insert(feature.id);
    std::set<std::string_view> const sessions{
        "zoom", "freelook", "freecamera", "permanentSneak", "permanentSprint"};
    for (auto const& feature : ui::features)
        if (auto primary = ui::primaryAction(feature))
            check(input::actions[static_cast<size_t>(*primary)].feature == feature.id
                && (!feature.toggle.empty() || sessions.contains(feature.id) || feature.id == "settings"
                    || feature.id == "schematicMenu" || feature.id == "schematicRepeat"
                    || feature.id == "playerList" || feature.id == "lookInside" || feature.id == "worldMap"
                    || feature.id == "calculator" || feature.id == "enchantOrder" || feature.id == "savedData"
                    || feature.id == "gameLanguage"), // Named commands: a key without a switch.
                "a parent key belongs to the feature's own state or screen opener");
    for (auto id : {"restrictions"}) {
        auto found = std::find_if(ui::features.begin(), ui::features.end(),
            [=](auto const& feature) { return feature.id == id; });
        check(found != ui::features.end() && !ui::primaryAction(*found),
            "a keyless parent does not borrow a child command's binding");
    }
    // SETTINGS-KEYMAP rule 1: every saved switch has a toggle on its parent
    // row; commands such as Sort now or Add a waypoint stay on child rows.
    for (auto const& feature : ui::features) {
        if (feature.toggle.empty()) continue;
        auto primary = ui::primaryAction(feature);
        check(primary && input::actions[static_cast<size_t>(*primary)].behavior == input::Behavior::Toggle,
            "a saved switch is toggled by its parent row's key");
    }

    // Fully expanded "All": every setting and binding is reachable exactly once,
    // each feature's toggle is its row state rather than a duplicate child.
    auto rows = ui::buildSettingsRows(false, {}, query, expanded, translate);
    auto effectGroup = std::find_if(rows.begin(), rows.end(), [](auto const& row) {
        return row.heading() && row.feature->id == "hideEffects";
    });
    check(effectGroup != rows.end() && effectGroup->feature->toggle == "visuals.hideEffects"
          && effectGroup->feature->primary == input::Action::ToggleHideEffects && effectGroup->children == 8,
          "Hide effects has a master switch with its toggle key and eight independent child switches (boss bars moved to Game HUD placement, L-334)");
    Settings effectSettings;
    check(ui::effectsPaused("hideEffects",effectSettings), "the master effect switch defaults off");
    {
        Settings off;
        off.information.hud = false; off.inspection.containerPreviews = false; off.map.waypoints = false;
        check(ui::effectsPaused("infoHud",off) && ui::effectsPaused("previews",off) && !ui::effectsPaused("previews",Settings{})
              && ui::effectsPaused("waypoints",off) && !ui::effectsPaused("restrictions",off),
              "every switched-off feature dims its child settings, a heading without a switch none (L-319)");
    }
    {
        // L-418: a key that only acts while its feature is on names the feature when it is off.
        Settings off;
        off.inventory.sorting = false; off.map.waypoints = false; off.map.minimap = false; off.interaction.elytraSwap = false;
        off.information.gameHud = false; off.overlays.shapes = false;
        check(ui::offFeatureOfKey(input::Action::Sort, off) == "feature.sorting"
              && ui::offFeatureOfKey(input::Action::AddWaypoint, off) == "feature.waypoints"
              && ui::offFeatureOfKey(input::Action::MinimapZoomIn, off) == "feature.minimap"
              && ui::offFeatureOfKey(input::Action::ElytraSwapKey, off) == "feature.elytraSwap",
              "a press key of a switched-off feature says the feature is off");
        check(ui::offFeatureOfKey(input::Action::Sort, Settings{}).empty()
              && ui::offFeatureOfKey(input::Action::ToggleSorting, off).empty()
              && ui::offFeatureOfKey(input::Action::OpenWaypoints, off).empty()
              && ui::offFeatureOfKey(input::Action::ToggleChatPosition, off).empty()
              && ui::offFeatureOfKey(input::Action::CycleAttackMode, off).empty()
              && ui::offFeatureOfKey(input::Action::HighlightAimedBlock, Settings{}).empty()
              && ui::offFeatureOfKey(input::Action::BeaconRange, off).empty()
              && ui::offFeatureOfKey(input::Action::FakeOffhandUse, Settings{}).empty()
              && ui::offFeatureOfKey(input::Action::Zoom, off).empty(),
              "the switch's own key, a screen's key, a key that steps a setting or switches its feature on, a lone click and a feature"
              " without a switch act as before");
        auto sortOn = [&](int button) {
            Settings bound = off;
            bound.bindings[static_cast<size_t>(input::Action::Sort)] = input::Chord{{input::Device::Mouse, button}};
            return ui::offFeatureOfKey(input::Action::Sort, bound);
        };
        check(sortOn(1).empty() && sortOn(2).empty() && sortOn(3).empty()
              && sortOn(4) == "feature.sorting" && sortOn(5) == "feature.sorting",
              "only a lone button the game uses stays silent; a side button says the feature is off");
    }
    effectSettings.visuals.hideEffects = true;
    check(!ui::effectsPaused("hideEffects",effectSettings) && !ui::effectsPaused("freecamera",effectSettings),
          "children show no paused state once the master is on");
    effectSettings.visuals.hideEffects = false;
    check(ui::effectsPaused("hideEffects",effectSettings) && !ui::effectsPaused("freecamera",effectSettings),
          "only Hide effects children display the paused state when their master is off");
    check(ui::dimsWhenPaused(RowKind::Option) && !ui::dimsWhenPaused(RowKind::Layout) && !ui::dimsWhenPaused(RowKind::Action)
              && !ui::dimsWhenPaused(RowKind::SavedData) && !ui::dimsWhenPaused(RowKind::MapCache)
              && !ui::dimsWhenPaused(RowKind::Feature) && !ui::dimsWhenPaused(RowKind::Section)
              && ui::pausedRowOpacity > 0 && ui::pausedRowOpacity < 1,
          "a switched-off feature dims its setting rows whole; command rows, the HUD layout link included, stay (L-335)");
    for (auto id : {"visuals.hideWeather", "visuals.hideParticles", "visuals.hideNausea",
                    "visuals.hideWater", "visuals.hideLava", "visuals.hidePowderSnow", "visuals.hideDistanceFog",
                    "visuals.hidePortal"}) {
        auto child = std::find_if(rows.begin(), rows.end(), [=](auto const& row) {
            return row.option && row.option->id == id;
        });
        check(child != rows.end() && child->feature->id == "hideEffects" && ui::optionAction(id).has_value(),
              "each effect has a switch and key on the same child row");
    }
    for (auto id : {"inventory.restockFromHotbar", "inventory.restockShulkerBoxes", "inventory.restockBuckets"}) {
        auto child = std::find_if(rows.begin(), rows.end(), [=](auto const& row) {
            return row.option && row.option->id == id;
        });
        check(child != rows.end() && child->child() && child->feature->id == "handRestock" && !child->action,
              "hotbar sourcing, shulker boxes and buckets are Hand Restock children without extra keys");
    }
    std::set<std::string_view> options, features, sectionsSeen, groupsSeen;
    std::set<input::Action> actions;
    std::set<ui::HudElementId> layouts;
    ui::FeatureInfo const* parent = nullptr;
    std::string_view section;
    for (size_t i = 0; i < rows.size(); ++i) {
        auto const& row = rows[i];
        if (row.kind == RowKind::Section) {
            check(groupsSeen.insert(row.group).second, "each group heading appears once");
            check(translate(row.group) != row.group, "group name is localized");
            sectionsSeen.insert(row.section);
            section = row.section;
            check(i + 1 < rows.size() && rows[i+1].heading(), "a section heading is followed by a feature");
            continue;
        }
        check(row.section == section && ui::featureSection(row.feature->id) == section, "rows stay in their section");
        check(!translate(row.feature->name).empty() && !translate(row.feature->description).empty(), "feature metadata resolves");
        if (row.heading()) {
            parent = row.feature;
            check(features.insert(row.feature->id).second, "one heading per feature");
            if (auto primary = ui::primaryAction(*row.feature)) check(actions.insert(*primary).second, "primary binding shown once");
            if (!row.feature->toggle.empty()) check(options.insert(row.feature->toggle).second, "toggle shown as feature state");
            check(row.expanded == (row.children > 0), "expanded features open when they have content");
            continue;
        }
        check(row.child() && row.feature == parent, "children stay under their feature");
        // The last child of its level: rows under a row (L-475) have a guide of their own.
        auto inFeature = [&](size_t j) { return j < rows.size() && rows[j].child() && rows[j].feature == parent; };
        bool last = !inFeature(i + 1) || (row.under && !rows[i+1].under);
        if (!row.under && !last) {
            last = true;
            for (size_t j = i + 1; inFeature(j); ++j) last = last && rows[j].under;
        }
        check(row.lastChild == last, "the last child ends the tree guide");
        if (row.option) check(options.insert(row.option->id).second, "option appears exactly once");
        if (row.layout) check(layouts.insert(*row.layout).second, "each HUD element has one layout link");
        if (row.action) check(actions.insert(*row.action).second, "binding appears exactly once");
        // A keyed option row also carries its action's binding.
        if (row.option)
            if (auto linked = ui::optionAction(row.option->id))
                check(actions.insert(*linked).second && row.feature->id == input::actions[static_cast<size_t>(*linked)].feature,
                      "a keyed option carries its own feature's binding exactly once");
    }
    check(sectionsSeen.size() == ui::sections.size() && groupsSeen.size() == ui::groups.size(), "every category and group is represented");
    check(features.size() == ui::features.size(), "every feature is listed");
    // HUD look options are edited in the layout editor, reached through the links.
    size_t listed = 0;
    // Placement mode is saved but left out until something reads it (L-338).
    for (auto const& option : settings::options)
        if (!ui::editorOnly(option)) ++listed;
    {
        // L-478: every switch the panel editor's off line leads to is a row the settings can land on.
        namespace be = lamium::recipes::band::editor;
        using lamium::recipes::band::Page;
        bool found = true;
        for (auto const& to : {be::switchOf(Page::Items, false), be::switchOf(Page::Favorites, true), be::switchOf(Page::Favorites, false), be::switchOf(Page::Plan, true)}) {
            found = found && std::any_of(ui::features.begin(), ui::features.end(), [&](ui::FeatureInfo const& feature) { return feature.id == to.feature; });
            if (!to.option.empty()) {
                auto const* option = settings::find(to.option);
                found = found && option && option->feature == to.feature && !ui::editorOnly(*option);
            }
        }
        check(found, "the panel editor's off line leads to a feature's heading or to an option listed under it");
    }
    check(ui::editorOnly(*settings::find("inventory.recipesBackdrop")) && ui::editorOnly(*settings::find("hud.info.background"))
              && !ui::editorOnly(*settings::find("interface.hudBackgroundOpacity")),
          "a HUD element's look and the panels' opacity are set in their editors, the HUD's opacity in the list (L-470)");
    check(settings::find("inventory.recipesBackdrop")->label == "band.backdrop"
              && ui::splitLabel(ui::translations::find("band.backdrop", "en_US")).name == "Panels' background opacity",
          "the panels' opacity has a name of its own (L-470)");
    check(!settings::find("interaction.placementMode"), "the placement mode nothing read is gone (L-469)");
    size_t live = 0;
    for (size_t i = 0; i < input::actions.size(); ++i) if (!input::retired(static_cast<input::Action>(i))) ++live;
    check(options.size() == listed && actions.size() == live, "all settings and actions are reachable");
    check(input::retired(input::Action::CaptureBreaking) && input::retired(input::Action::ResetBreaking)
          && !input::retired(input::Action::CycleBreakingMode), "only the L-15 capture and reset actions are retired");
    bool openersOpen = input::opensMenu(input::Action::AddWaypoint) && input::opensMenu(input::Action::Settings);
    for (size_t i = 0; i < input::actions.size(); ++i)
        if (input::actions[i].id.starts_with("open") && !input::opensMenu(static_cast<input::Action>(i))) openersOpen = false;
    check(openersOpen && !input::opensMenu(input::Action::Zoom), "every screen-opening action takes the input from held keys (L-339)");
    // Game HUD placement has one link, which opens the editor at the chat; the
    // paper doll and the scoreboard are placed from there too (L-321).
    std::set<ui::HudElementId> linked(ui::hud_editor::drawOrder.begin(), ui::hud_editor::drawOrder.end());
    linked.erase(ui::HudElementId::PaperDoll);
    linked.erase(ui::HudElementId::Scoreboard);
    linked.erase(ui::HudElementId::BossBars);
    check(layouts == linked, "every HUD element is reachable from the settings list");
    {
        auto sort = std::find_if(rows.begin(), rows.end(), [](auto const& row) {
            return row.heading() && row.feature->id == "sorting";
        });
        auto sortNow = std::find_if(rows.begin(), rows.end(), [](auto const& row) { return row.action == input::Action::Sort; });
        check(sort != rows.end() && sort + 1 != rows.end() && (sort + 1)->kind == RowKind::Option
            && sortNow != rows.end() && sortNow > sort + 1 && sortNow->feature == sort->feature
            && input::defaultChord(input::Action::Sort).empty(),
            "Sort now follows the sorting switch's setting rows, without a key of its own (L-468)");
        auto breaking = std::find_if(rows.begin(), rows.end(), [](auto const& row) {
            return row.option && row.option->id == "interaction.breaking";
        });
        check(breaking != rows.end() && ui::optionAction(breaking->option->id) == input::Action::BreakingRestriction,
            "breaking restriction key appears beside its own switch");
        auto minimap = std::find_if(rows.begin(), rows.end(), [](auto const& row) {
            return row.heading() && row.feature->id == "minimap";
        });
        std::vector<std::string_view> minimapOptions;
        if (minimap != rows.end())
            for (auto it = minimap + 1; it != rows.end() && it->child() && it->feature == minimap->feature; ++it)
                if (it->option) minimapOptions.push_back(it->option->id);
        auto optionAt = [&](std::string_view id) { return std::ranges::find(minimapOptions, id) - minimapOptions.begin(); };
        check(minimap != rows.end() && ui::optionAction("map.caveView") == input::Action::MinimapView
              && optionAt("map.caveView") == optionAt("map.round") + 1
              && optionAt("map.netherView") == optionAt("map.caveView") + 1
              && optionAt("map.compass") == optionAt("map.netherView") + 1,
              "the cave and Nether view choices follow Round, precede the map's text rows, and the first carries the view key");
        // L-317: the Nether view row has its own key, stepping the row as its stepper does.
        Settings keyed;
        auto const* netherRow = settings::find("map.netherView");
        for (int i = 0; i < 4; ++i) {
            int before = keyed.map.netherView;
            netherRow->adjust(keyed, 1);
            check(keyed.map.netherView == map::nextNetherView(before), "the Nether view key and the row's stepper agree");
        }
        check(ui::optionAction("map.netherView") == input::Action::MinimapNetherView
              && input::defaultChord(input::Action::MinimapNetherView).empty()
              && input::actions[static_cast<size_t>(input::Action::MinimapNetherView)].behavior == input::Behavior::Press
              && ui::shownOnOption(input::Action::MinimapNetherView),
              "the Nether view row shows its own unbound press key; the Cave view row keeps the view key");
    }
    for (auto id : {"inventory.transferWheelOne", "inventory.transferWheelStack",
                    "inventory.transferDragStack", "inventory.transferDragOne", "inventory.transferWheelMatching",
                    "inventory.transferWheelAll", "inventory.transferClickMatching", "inventory.transferClickAll",
                    "inventory.transferDragKeepOne", "inventory.transferCursorMatching", "inventory.transferDropOne",
                    "inventory.transferDropKeepOne", "inventory.transferDropAll", "inventory.transferDropMatching",
                    "inventory.transferDropHovered"})
        check(options.contains(id), "transfer gesture switches appear under Inventory Transfer");
    {
        Settings changed;
        changed.camera.zoomToggle = true;
        changed.camera.magnification = 20;
        changed.camera.freelookToggle = true;
        changed.camera.freelookStartPerspective = 2;
        changed.camera.freeCameraToggle = false;
        changed.hud.magnification.dy = 90;
        changed.inventory.sorting = !Settings{}.inventory.sorting;
        changed.bindings[static_cast<size_t>(input::Action::Zoom)] = input::Chord{};
        ui::resetSection(changed, "section.view");
        Settings defaults;
        check(changed.camera.zoomToggle == defaults.camera.zoomToggle && changed.camera.magnification == defaults.camera.magnification
            && changed.camera.freelookToggle == defaults.camera.freelookToggle
            && changed.camera.freelookStartPerspective == defaults.camera.freelookStartPerspective
            && changed.camera.freeCameraToggle == defaults.camera.freeCameraToggle
            && changed.hud.magnification.dy == defaults.hud.magnification.dy,
            "a category reset restores its switches, numbers, choices and HUD placement");
        check(changed.inventory.sorting != defaults.inventory.sorting && changed.bindings[static_cast<size_t>(input::Action::Zoom)].has_value(),
            "a category reset leaves other categories and key bindings alone");
    }
    {
        Settings changed, defaults;
        for (auto id : {ui::HudElementId::Chat, ui::HudElementId::PaperDoll, ui::HudElementId::Scoreboard, ui::HudElementId::BossBars})
            settings::hudElement(changed, id).dy += 30;
        ui::resetSection(changed, ui::featureSection("gameHud"));
        bool restored = true;
        for (auto id : {ui::HudElementId::Chat, ui::HudElementId::PaperDoll, ui::HudElementId::Scoreboard, ui::HudElementId::BossBars})
            restored = restored && settings::hudElement(changed, id).dy == settings::hudElement(defaults, id).dy;
        check(restored, "a category reset restores every game part's placement, not only the chat's");
    }

    // Collapsed: only headings and features; child counts remain visible.
    expanded.clear();
    rows = ui::buildSettingsRows(false, {}, query, expanded, translate);
    check(rows.size() == ui::features.size() + ui::groups.size(), "collapsed view exposes only group headings and features");
    for (auto const& row : rows) check(!row.child() && !row.expanded, "collapsed features have no visible children");

    // A category shows only its features, headed by its groups when it has several.
    rows = ui::buildSettingsRows(false, "section.view", query, expanded, translate);
    check(rows.size() == 10 && rows[0].kind == RowKind::Section && rows[0].group == "group.camera"
        && rows[5].kind == RowKind::Section && rows[5].group == "group.look", "a category of several groups heads each");
    for (auto const& row : rows) check(row.section == "section.view", "category filters features");
    rows = ui::buildSettingsRows(false, "section.interface", query, expanded, translate);
    check(rows.size() > 1 && rows[0].kind == RowKind::Section && rows[0].group == "section.interface"
        && std::all_of(rows.begin() + 1, rows.end(), [](auto const& row) { return row.heading(); }),
        "a category of one group is headed by its own name");

    // Search spans all categories and opens features whose settings match.
    query.append("magnification");
    rows = ui::buildSettingsRows(false, "section.items", query, expanded, translate);
    check(rows.size() == 5 && rows[0].kind == RowKind::Section && rows[1].feature->id == "zoom" && rows[1].expanded
        && rows[2].option->id == "camera.magnification" && rows[3].option->id == "camera.showMagnification"
        && rows[4].layout == ui::HudElementId::Magnification && rows[4].lastChild,
        "search reveals matching settings in any category");
    {
        std::set<std::string_view> collapsed = {"zoom"};
        auto folded = ui::buildSettingsRows(false, {}, query, expanded, translate, collapsed);
        check(folded.size() == 2 && folded[1].feature->id == "zoom" && !folded[1].expanded,
              "a setting match can be collapsed while searching");
        collapsed.clear();
        query.clear(); query.append("zoom");
        auto byName = ui::buildSettingsRows(false, {}, query, expanded, translate);
        auto heading = std::find_if(byName.begin(), byName.end(), [](auto const& row) {
            return row.heading() && row.feature->id == "zoom";
        });
        check(heading != byName.end() && !heading->expanded,
              "a feature name match starts collapsed when it was collapsed before search");
        expanded.insert("zoom");
        byName = ui::buildSettingsRows(false, {}, query, expanded, translate);
        heading = std::find_if(byName.begin(), byName.end(), [](auto const& row) {
            return row.heading() && row.feature->id == "zoom";
        });
        check(heading != byName.end() && heading->expanded && heading->children > 0
              && std::any_of(byName.begin(), byName.end(), [](auto const& row) {
                  return row.feature && row.feature->id == "zoom" && row.option
                      && row.option->id == "camera.zoomActivation";
              }), "clicking a feature name match reveals its settings");
        expanded.erase("zoom");
    }
    query.clear(); query.append("Hands and equipment");
    rows = ui::buildSettingsRows(false, {}, query, expanded, translate);
    check(!rows.empty(), "a group's name is searched");
    for (auto const& row : rows)
        check(row.kind == RowKind::Section ? row.group == "group.handsEquipment" : ui::featureGroup(row.feature->id)->key == "group.handsEquipment",
              "group search stays in matching group");
    query.clear(); query.append("ズーム");
    rows = ui::buildSettingsRows(false, {}, query, expanded, [](std::string_view key) { return std::string(ui::translations::find(key, "ja_JP")); });
    check(rows.size() >= 2 && rows[1].feature->id == "zoom" && !rows[1].expanded, "Japanese feature search keeps a matched feature collapsed");
    query.clear(); query.append("Shape rendering");
    rows = ui::buildSettingsRows(false, {}, query, expanded, translate);
    check(rows.size() >= 2 && rows[1].heading() && rows[1].feature->id == "shapes" && rows[1].children == 4,
        "shape rendering has its two shared sides, and keeps the key that opens its screen and the beacon range key (SETTINGS-KEYMAP: openers sit with their feature, L-173)");
    query.clear(); query.append("shapes");
    auto hotkeyRows = ui::buildSettingsRows(true, {}, query, expanded, translate);
    size_t shapeKeys = 0;
    for (auto const& row : hotkeyRows) {
        auto action = ui::rowAction(row);
        if (action == input::Action::ToggleShapes || action == input::Action::OpenShapes || action == input::Action::BeaconRange) ++shapeKeys;
        // Map marks has a Shapes switch, so its rows match too (L-297).
        else check(!action || row.feature->id == "mapMarks", "shape search lists only shape keys");
    }
    check(shapeKeys == 3, "the three shape keys are listed in Hotkeys (the beacon range key since L-173)");
    query.clear(); query.append("not-a-real-setting");
    check(ui::buildSettingsRows(false, {}, query, expanded, translate).empty(), "unmatched query is empty");
    query.clear();

    // Hotkeys lists every action regardless of expansion, grouped by section.
    rows = ui::buildSettingsRows(true, {}, query, expanded, translate);
    size_t actionRows = 0;
    for (auto const& row : rows) {
        check(row.kind == RowKind::Section || row.kind == RowKind::Feature || (row.kind == RowKind::Action && row.action)
              || (row.kind == RowKind::Option && (ui::optionAction(row.option->id) || ui::takesRowKey(*row.option)))
              || (row.kind == RowKind::Fixed && row.press >= 0),
              "Hotkeys contains only features, bindings and fixed presses");
        if (auto action = ui::rowAction(row); action && !input::retired(*action)) ++actionRows;
    }
    check(actionRows == live, "Hotkeys includes every action that is not retired");
    query.clear();
    {
        std::set<std::string_view> open = {"settings", "automationStatus", "toasts", "hudText"};
        auto view = ui::buildSettingsRows(false, "section.interface", query, open, translate);
        auto hud = ui::buildSettingsRows(false, "section.hud", query, open, translate);
        size_t heading = view.size(), toasts = hud.size(), text = hud.size();
        for (size_t i = 0; i < view.size(); ++i)
            if (view[i].heading() && view[i].feature->id == "settings") heading = i;
        for (size_t i = 0; i < hud.size(); ++i) {
            if (!hud[i].heading()) continue;
            if (hud[i].feature->id == "toasts") toasts = i;
            if (hud[i].feature->id == "hudText") text = i;
        }
        check(heading + 3 < view.size(), "settings feature lists its rows");
        check(view[heading+1].option && view[heading+1].option->id == "interface.animations",
            "the settings screen heading starts with its animations");
        check(toasts < hud.size() && hud[toasts+1].option && hud[toasts+1].option->id == "interface.toggleToasts"
            && std::any_of(hud.begin() + toasts + 1, hud.end(), [](auto const& row) { return row.kind == RowKind::Layout; }),
            "toggle toasts is its own heading with the switch first and the toast's layout link (L-98)");
        check(text < hud.size() && hud[text+1].option && hud[text+1].option->id == "interface.hudRowHeight",
            "HUD text heading holds the line height");
        std::vector<input::Action> openerKeys;
        for (size_t i = heading + 1; i < view.size() && view[i].child(); ++i)
            if (view[i].action) openerKeys.push_back(*view[i].action);
        check(openerKeys.size() == 2 && openerKeys[0] == input::Action::OpenHotkeys
            && openerKeys[1] == input::Action::OpenHudLayout,
            "General keeps only the openers of screens no feature owns: Hotkeys, HUD layout");
    }
    {
        auto hotkeys = ui::buildSettingsRows(true, {}, query, expanded, translate);
        size_t section = hotkeys.size();
        for (size_t i = 0; i < hotkeys.size(); ++i)
            if (hotkeys[i].kind == RowKind::Section && hotkeys[i].group == "section.interface") section = i;
        // The feature's rows with a key of their own come first (L-472), then its openers.
        std::vector<input::Action> openers;
        for (size_t i = section + 2; i < hotkeys.size() && hotkeys[i].child(); ++i)
            if (hotkeys[i].action) openers.push_back(*hotkeys[i].action);
        check(section + 3 < hotkeys.size() && ui::rowAction(hotkeys[section+1]) == input::Action::Settings
            && openers == std::vector{input::Action::OpenHotkeys, input::Action::OpenHudLayout},
            "Hotkeys lists General's openers in sidebar order");
    }
    {
        // Info line rows list the lines in the default (grouped) order, whatever
        // order the HUD keeps (L-219).
        std::vector<std::string> order;
        for (auto id : information::defaultLineOrder()) {
            order.emplace_back(id);
            if (id == "biome") order.emplace_back("biomeDisplay");
            if (id == "realTime") order.emplace_back("realTimeDisplay");
        }
        std::set<std::string_view> open = {"infoHud"};
        auto view = ui::buildSettingsRows(false, "section.hud", query, open, translate);
        std::vector<std::string> seen;
        bool underInfo = false;
        for (auto const& row : view) {
            if (row.heading()) underInfo = row.feature->id == "infoHud";
            else if (underInfo && row.option && row.option->id.starts_with("information."))
                seen.emplace_back(row.option->id.substr(std::string_view{"information."}.size()));
        }
        check(seen == order, "settings rows list info lines in the default order");
    }

    // Every option label splits into a column name and a formattable value.
    for (auto locale : {"en_US", "ja_JP", "zh_CN", "zh_TW"}) {
        for (auto const& option : settings::options) {
            auto parts = ui::splitLabel(ui::translations::find(option.label, locale));
            check(!parts.name.empty() && parts.name.find('{') == std::string::npos, "option name has no placeholder");
            check(parts.value.find('{') != std::string::npos, "option value keeps its placeholder");
            float number = 2.5f;
            check(!std::vformat(parts.value, std::make_format_args(number, number, number)).empty(), "value pattern formats");
        }
    }
    check(ui::splitLabel("Magnification: {}x").name == "Magnification" && ui::splitLabel("Magnification: {}x").value == "{}x",
        "label splits at the separator before the value");
    check(ui::splitLabel("Wheel: one item: {}").name == "Wheel: one item" && ui::splitLabel("Wheel: one item: {}").value == "{}",
        "a name with a colon of its own stays whole (L-339)");
    check(ui::actionName("Lamium: Hold to zoom") == "Hold to zoom" && ui::actionName("Toggle Periodic Use") == "Toggle Periodic Use",
        "action names drop the controls-screen prefix only");
    // Open buttons (L-231): the main opener of each tool, not its tab
    // variants or plain toggles.
    for (auto action : {input::Action::OpenShapes, input::Action::OpenWaypoints, input::Action::OpenSchematics,
                        input::Action::OpenHotkeys, input::Action::OpenHudLayout, input::Action::OpenWorldMap,
                        input::Action::OpenCalculator, input::Action::SchematicMenu})
        check(ui::opensTool(action), "a tool's main opener row gets an Open button");
    for (auto action : {input::Action::OpenSchematicFiles, input::Action::OpenSchematicCheck, input::Action::ToggleShapes,
                        input::Action::ToggleWorldMap, input::Action::Settings})
        check(!ui::opensTool(action), "tab variants and toggles get no Open button");
    {
        // L-423: a middle click on a menu item finds its key row after
        // expanding keyFeature in that feature's section.
        bool found = true;
        for (auto const& category : schematic::menu::categories)
            for (auto const& item : category.items)
                for (auto action : {item.key, item.keyBack}) {
                    if (action == schematic::menu::noKey) continue;
                    auto feature = ui::keyFeature(action);
                    auto rows = ui::buildSettingsRows(false, ui::featureSection(feature), {}, {feature}, translate);
                    found = found && std::ranges::any_of(rows, [&](auto const& row) { return ui::rowAction(row) == action; });
                }
        check(found, "every schematic menu key has a row in its feature's settings (L-423)");
    }
    {
        // L-464 check 13 (L-472): every switch and choice row has a key or a fixed press; no number row has
        // either. Read from the rows the screen builds, every feature open.
        std::set<std::string_view> open;
        for (auto const& feature : ui::features) open.insert(feature.id);
        auto const settingsRows = ui::buildSettingsRows(false, {}, {}, open, translate);
        auto const hotkeyRows = ui::buildSettingsRows(true, {}, {}, {}, translate);
        // What a row offers in its key column: 1 a key (an action's or its own), 2 a fixed press, 0 nothing.
        auto keyColumn = [](ui::SettingsRow const& row) {
            return ui::rowTarget(row) ? 1 : row.option && ui::fixedPressOf(row.option->id) ? 2 : 0;
        };
        auto wrong = [](bool number, int column) { return number ? column != 0 : column == 0; };
        std::string bad;
        int ownSwitch = 0, ownChoice = 0, actionKeyed = 0, gesture = 0, numbers = 0;
        for (auto const& row : settingsRows) {
            if (row.kind != RowKind::Option) continue;
            int const column = keyColumn(row);
            if (wrong(row.option->numeric.has_value(), column)) bad += std::string(row.option->id) + " ";
            auto const target = ui::rowTarget(row);
            if (row.option->numeric) ++numbers;
            else if (column == 2) ++gesture;
            else if (target && !target->isRow()) ++actionKeyed;
            else if (ui::rowKeyBehavior(*row.option) == input::Behavior::Toggle) ++ownSwitch;
            else ++ownChoice;
            // A row's own key names its option by the catalog's id, the one the bindings are kept by.
            if (target && target->isRow())
                check(target->row.data() == row.option->id.data() && ui::takesRowKey(*row.option), "a row's own key is its option's");
        }
        check(bad.empty(), ("rows against check 13 (a switch or choice without a key, a number with one): " + bad).c_str());
        check(wrong(false, 0) && wrong(true, 1) && wrong(true, 2) && !wrong(false, 1) && !wrong(false, 2) && !wrong(true, 0),
              "check 13 names a switch without a key and a number row with a key or a fixed press");
        std::printf("row keys: %d switch rows and %d choice rows of their own, %d with an action's key, %d gestures, %d numbers\n",
                    ownSwitch, ownChoice, actionKeyed, gesture, numbers);
        // The exception is the 15 gestures and nothing else (maintainer 2026-12-09); the other counts grow with the rows.
        check(gesture == 15 && ownSwitch > 100 && ownChoice > 20 && numbers > 30, "only Item transfer's 15 gesture rows keep a fixed press");
        // Hotkeys lists every key, bound or not: the rows' own beside the actions'.
        int listedOwn = 0, listed = 0;
        for (auto const& row : hotkeyRows) {
            auto const target = ui::rowTarget(row);
            listed += target.has_value();
            listedOwn += target && target->isRow();
        }
        check(listedOwn == ownSwitch + ownChoice, "Hotkeys lists every row that has a key of its own");
        std::printf("Hotkeys lists %d keys, %d of them rows' own\n", listed, listedOwn);

        auto option = [](std::string_view id) -> settings::Option const& { return *settings::find(id); };
        check(ui::takesRowKey(option("map.waypointsWorld")) && ui::takesRowKey(option("map.radarFaces"))
              && ui::takesRowKey(option("interaction.sneakPlacementPacket")),
              "Show in the world, Faces instead of dots and a choice row take a key (L-471, L-472)");
        check(!ui::takesRowKey(option("inventory.transferWheelOne")) && !ui::takesRowKey(option("visuals.hideWeather"))
              && !ui::takesRowKey(option("interaction.attackTicks")) && !ui::takesRowKey(option("map.waypoints"))
              && !ui::takesRowKey(option("hud.info.shadow")),
              "a gesture's switch, a row with an action's key, a number row, a feature's switch and a layout option take none");
        check(ui::rowKeyBehavior(option("map.waypointsWorld")) == input::Behavior::Toggle
              && ui::rowKeyBehavior(option("interaction.sneakPlacementPacket")) == input::Behavior::Press,
              "a switch row's key toggles and a choice row's steps");
        check(ui::targetTitle(input::Target("map.waypointsWorld"), translate) == "Waypoints > Show in the world"
              && ui::targetTitle(input::Action::ToggleWaypoints, translate) == "Waypoints",
              "a row's own key is named as a keyed option's: the feature, then the row");
        // The key steps as a press on the row does: a switch back in two, a choice through every value and around.
        std::string stuck;
        for (auto const& candidate : settings::options) {
            if (!ui::takesRowKey(candidate)) continue;
            Settings value{};
            auto const start = candidate.read(value);
            int steps = 0;
            do { candidate.adjust(value, 1); ++steps; } while (candidate.read(value) != start && steps < 64);
            bool const toggles = std::holds_alternative<bool>(start);
            if (candidate.read(value) != start || steps < 2 || (toggles && steps != 2)) stuck += std::string(candidate.id) + " ";
        }
        check(stuck.empty(), ("a row key steps around to where it began: " + stuck).c_str());
        // Find by key finds a row by its own key.
        ui::KeyFilter filter{input::Chord{{input::Device::Key, 'K'}}, {}};
        input::setBinding(filter.bindings, input::Target("map.radarFaces"), input::Chord{{input::Device::Key, 0xA2}, {input::Device::Key, 'K'}});
        auto const found = ui::buildSettingsRows(true, {}, {}, {}, translate, {}, &filter);
        check(std::ranges::count_if(found, [](auto const& row) { return row.kind == RowKind::Option; }) == 1
              && std::ranges::any_of(found, [](auto const& row) { return row.option && row.option->id == "map.radarFaces"; }),
              "Find by key finds the row whose own key uses the input");
    }
}
