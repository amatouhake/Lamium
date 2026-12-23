#include "input/Binding.h"
#include "input/Overlaps.h"
#include <cstdio>
#include <string>
#include "input/BindingCapture.h"
#include "input/ToggleAction.h"
#include "settings/Options.h"
#include "input/Actions.h"
#include "ui/SettingsNavigation.h"
#include "ui/KeyLabel.h"
void check(bool, char const*);
void bindingTests() {
    using namespace lamium::input;
    for (size_t i=0; i<actions.size(); ++i) {
        lamium::Settings value;
        auto action = static_cast<Action>(i);
        bool changed = toggleAction(value,action);
        // Permanent Sneak toggles runtime intent, not a saved preference
        // (Permanent Sprint is saved, L-441).
        // FreeCamera toggles a detached-camera session, not a saved preference.
        bool persistentToggle = actions[i].behavior == Behavior::Toggle && action != Action::PermanentSneak
            && action != Action::FreeCamera;
        check(changed == persistentToggle, "every persistent toggle action has one shared implementation");
        size_t count = 0;
        for (auto const& option : lamium::settings::options) {
            if (option.read(value) == option.read(lamium::Settings{})) continue;
            ++count;
            check(option.feature == actions[i].feature, "toggle changes only its owning feature");
        }
        check(count == (changed ? 1u : 0u), "press and hold actions cannot modify toggle settings");
        toggleAction(value,action);
        for (auto const& option : lamium::settings::options)
            check(option.read(value) == option.read(lamium::Settings{}), "second toggle restores original settings");
        check(actions[i].defaultKey >= 0 && actions[i].defaultKey <= 255, "native defaults use valid key codes or unbound");
    }
    check(actions[static_cast<size_t>(Action::Settings)].defaultKey == 0x4C
        && actions[static_cast<size_t>(Action::Zoom)].defaultKey == 0x43
        && actions[static_cast<size_t>(Action::NightVision)].defaultKey == 0
        && actions[static_cast<size_t>(Action::DebugView)].defaultKey == 0x72
        && actions[static_cast<size_t>(Action::Sort)].defaultKey == 0,
        "single-key defaults follow the chosen keymap");
    check(defaultChord(Action::Settings) == Chord{Token{Device::Key, 0x4C}}
        && defaultChord(Action::NightVision).empty()
        && defaultChord(Action::DebugView) == Chord{Token{Device::Key, 0x72}}
        && defaultChord(Action::ChunkBorders) == Chord{{Device::Key, 0x72}, {Device::Key, 0x47}}
        && defaultChord(Action::Hitboxes) == Chord{{Device::Key, 0x72}, {Device::Key, 0x42}}
        && defaultChord(Action::Transfer).empty(),
        "Java-style debug defaults and unbound NightVision resolve correctly");
    check(sharedLayers(Action::Transfer, Action::Sort) == layer::itemScreen
        && sharedLayers(Action::Transfer, Action::Zoom) == layer::gameplay
        && !sharedLayers(Action::Sort, Action::Zoom),
        "transfer toggle meets item-screen and gameplay bindings, sort and zoom never meet");
    check(actionAllowed(Action::Transfer, true, false) && actionAllowed(Action::Transfer, false, true)
        && !actionAllowed(Action::Transfer, false, false)
        && actionAllowed(Action::Sort, false, true) && !actionAllowed(Action::Sort, true, false),
        "transfer toggle works in gameplay and containers while sort remains container-only");
    check(actionAllowed(Action::ShowRecipes, false, true) && !actionAllowed(Action::ShowUses, true, false)
        && sharedLayers(Action::ShowRecipes, Action::Sort) && !sharedLayers(Action::ShowRecipes, Action::Zoom)
        && defaultChord(Action::ShowRecipes) == Chord{Token{Device::Key, 0x52}} && defaultChord(Action::ShowUses) == Chord{Token{Device::Key, 0x55}}
        && actionAllowed(Action::ToggleRecipes, true, false),
        "the recipe keys are R and U on item screens only, where they meet Sort");
    {
        InputState screen{currentLayers(false, true, false, false)}, window{currentLayers(false, true, true, false)};
        InputState off = screen, offWindow = window;
        off.recipes = false; offWindow.recipes = false;
        check(defaultChord(Action::RecipeBack) == Chord{Token{Device::Key, 0x08}}
            && actionAllowed(Action::ShowRecipes, screen) && actionAllowed(Action::ShowRecipes, window)
            && !actionAllowed(Action::RecipeBack, screen) && actionAllowed(Action::RecipeBack, window)
            && !actionAllowed(Action::ShowUses, off) && !actionAllowed(Action::RecipeBack, offWindow)
            && actionAllowed(Action::Sort, screen) && !actionAllowed(Action::Sort, window)
            && !actionAllowed(Action::MassCraft, window) && !actionAllowed(Action::Transfer, window),
            "back is a key only while a window is open, which lets no other action through; off, the recipe keys are the game's");
        check(!sharedLayers(Action::RecipeBack, Action::Sort) && sharedLayers(Action::RecipeBack, Action::ShowRecipes) == layer::window
            && currentLayers(false, false, true, false) == 0,
            "back and sort never fire in the same place, so one key for both is no conflict (L-372)");
        InputState noPlan = window;
        noPlan.plan = false;
        check(defaultChord(Action::RecipeFavorite) == Chord{Token{Device::Key, 0x41}} && defaultChord(Action::RecipeWanted) == Chord{Token{Device::Key, 0x57}}
            && actionAllowed(Action::RecipeFavorite, false, true) && !actionAllowed(Action::RecipeWanted, true, false)
            && actionAllowed(Action::RecipeFavorite, window) && !actionAllowed(Action::RecipeWanted, noPlan)
            && actionAllowed(Action::RecipeWanted, off),
            "A and W over an item, on item screens and in the open view: A while Recipes is on, W while the Plan is (L-373)");
    }
    {
        // A conflict is shown exactly where both bindings could fire: in some state the input can be in, built as
        // the listener builds it (one screen on top, a window open or not, each condition either way), both are allowed.
        bool agree = true;
        std::vector<InputState> states;
        for (int screen = 0; screen < 4; ++screen)
            for (bool window : {false, true})
                for (int conditions = 0; conditions < 8; ++conditions)
                    states.push_back({currentLayers(screen == 1, screen == 2, window, screen == 3),
                                      (conditions & 1) != 0, (conditions & 2) != 0, (conditions & 4) != 0});
        for (size_t i = 0; i < actions.size(); ++i)
            for (size_t j = 0; j < actions.size(); ++j) {
                auto a = static_cast<Action>(i), b = static_cast<Action>(j);
                if (retired(a) || retired(b)) continue;
                bool both = std::any_of(states.begin(), states.end(), [&](InputState const& s) { return actionAllowed(a, s) && actionAllowed(b, s); });
                agree = agree && both == (sharedLayers(a, b) != 0);
            }
        check(agree, "bindings conflict exactly where both actions can fire");
        check(sharedLayers(Action::Sort, Action::MassCraft) && sharedLayers(Action::ShowRecipes, Action::RecipeBack)
              && sharedLayers(Action::Transfer, Action::Sort) && sharedLayers(Action::Settings, Action::FreeCameraSpeedUp)
              && !sharedLayers(Action::Sort, Action::RecipeBack) && !sharedLayers(Action::Sort, Action::Settings)
              && !sharedLayers(Action::RecipeBack, Action::Transfer),
              "named pairs: two item screen keys and two window keys conflict; back and Sort, Sort and Settings do not (L-372)");
        Bindings bindings{};
        bindings[static_cast<size_t>(Action::Sort)] = Chord{Token{Device::Key, 0x08}};
        auto backConflicts = bindingConflicts(bindings, Action::RecipeBack);
        check(std::none_of(backConflicts.begin(), backConflicts.end(), [](Conflict c) { return c.action == Action::Sort; }),
              "Sort on Backspace is not reported against back in the recipe view");
        bindings[static_cast<size_t>(Action::Sort)] = Chord{Token{Device::Key, 0x52}};
        auto rConflicts = bindingConflicts(bindings, Action::ShowRecipes);
        check(rConflicts.size() == 1 && rConflicts[0].action == Action::Sort && rConflicts[0].where == layer::itemScreen,
              "a conflict names where the two bindings meet");
    }
    check(actionAllowed(Action::Settings, false, false, false, true) && !actionAllowed(Action::Zoom, false, false, false, true)
        && !actionAllowed(Action::Settings, false, false), "outside a world only the settings key opens (L-175)");
    check(lamium::outsideWorldMenu("ui://./hbui/index.html", false) && !lamium::outsideWorldMenu("ui://./hbui/index.html", true)
        && lamium::outsideWorldMenu("start_screen", false)
        && !lamium::outsideWorldMenu("world_loading_progress_screen - local_world_load", false)
        && !lamium::outsideWorldMenu("hud_screen", false), "the title screen's menus count, loading screens and play do not");
    check(lamium::ui::nav::needsWorld(lamium::ui::nav::waypoints) && lamium::ui::nav::needsWorld(lamium::ui::nav::hud)
        && !lamium::ui::nav::needsWorld(0) && !lamium::ui::nav::needsWorld(lamium::ui::nav::hotkeys), "settings lists and keys work outside a world; world views do not");
    {
        namespace nav = lamium::ui::nav;
        check(nav::next(nav::hotkeys, false, false) == 0 && nav::next(0, true, false) == nav::hotkeys
            && nav::next(nav::hotkeys, false, true) == nav::shapes && nav::next(nav::schematics, false, true) == 0
            && nav::next(0, true, true) == nav::schematics, "Tab skips world views outside a world and never stops at the map or HUD (L-417)");
        check(nav::headerButtonKey(true, false) == "backButton" && nav::headerButtonKey(false, false) == "closeButton"
            && nav::headerButtonKey(false, true) == "worldMap.back",
            "the header button says Back where Esc goes back, Close where it closes (L-417)");
    }
    Bindings fresh;
    check(effectiveChord(fresh, Action::Settings) == Chord{Token{Device::Key, 0x4C}}
        && effectiveChord(fresh, Action::ChunkBorders) == defaultChord(Action::ChunkBorders)
        && effectiveChord(fresh, Action::NightVision).empty(), "absent bindings use Lamium defaults");
    fresh[static_cast<size_t>(Action::Settings)] = Chord{Token{Device::Key, 0x46}};
    fresh[static_cast<size_t>(Action::ChunkBorders)] = Chord{};
    fresh[static_cast<size_t>(Action::NightVision)] = Chord{Token{Device::Key, 0x4a}};
    check(effectiveChord(fresh, Action::Settings) == Chord{Token{Device::Key, 0x46}},
        "an override beats the default");
    check(effectiveChord(fresh, Action::ChunkBorders).empty()
        && effectiveChord(fresh, Action::NightVision) == Chord{Token{Device::Key, 0x4a}}
        && effectiveChord(fresh, Action::Zoom) == Chord{Token{Device::Key, 0x43}},
        "explicit unbind and old custom J stay while other defaults apply");
    check(!canClear(Action::Settings) && canClear(Action::Zoom) && canClear(Action::ChunkBorders),
        "only the settings action refuses Clear");
    Chord const lKey{Token{Device::Key, 0x4c}};
    check(completesMenuBinding(Chord{Token{Device::Mouse, 5}}, Chord{Token{Device::Mouse, 5}}, Token{Device::Mouse, 5})
        && completesMenuBinding(lKey, lKey, Token{Device::Key, 0x4c}),
        "menu close matches keyboard and side-button completing presses");
    check(!completesMenuBinding(Chord{Token{Device::Mouse, 2}}, Chord{Token{Device::Mouse, 2}}, Token{Device::Mouse, 2})
        && !completesMenuBinding(Chord{Token{Device::Mouse, 1}}, Chord{Token{Device::Mouse, 1}}, Token{Device::Mouse, 1})
        && completesMenuBinding(Chord{Token{Device::Key, 0x11}, Token{Device::Mouse, 2}},
            Chord{Token{Device::Key, 0x11}, Token{Device::Mouse, 2}}, Token{Device::Mouse, 2}),
        "a lone left/right click stays a menu click; a modified one still closes");
    Chord mouseChord{Token{Device::Key, 0x11}, Token{Device::Mouse, 5}};
    check(completesMenuBinding(mouseChord, mouseChord, mouseChord.back())
        && !completesMenuBinding(mouseChord, Chord{mouseChord.back()}, mouseChord.back())
        && !completesMenuBinding(mouseChord, Chord{mouseChord.back(), mouseChord.front()}, mouseChord.back())
        && !completesMenuBinding({}, mouseChord, mouseChord.back()),
        "menu close requires all chord inputs in order and its completing token");
    check(closesSettings(lKey, 0x4c) && !closesSettings(lKey, 0x4d)
              && !closesSettings(Chord{Token{Device::Key, 0x11}, Token{Device::Key, 0x4c}}, 0x4c)
              && !closesSettings(Chord{Token{Device::Mouse, 3}}, 3) && !closesSettings(Chord{Token{Device::Key, 0x0d}}, 0x0d)
              && !closesSettings(Chord{Token{Device::Key, 0x28}}, 0x28),
          "the single Settings key closes the screen, unless the screen uses that key");
    Token z{Device::Key, 0x5a}, three{Device::Key, 0x33};
    auto chord = canonicalChord({z, three, z}, Behavior::Hold);
    check(chord == Chord{z, three} && canonicalChord({three, z}, Behavior::Hold) == Chord{three, z},
        "chords keep press order and drop repeated inputs");
    Token shift{Device::Key, 0x10}, ctrl{Device::Key, 0x11}, alt{Device::Key, 0x12}, f3{Device::Key, 0x72},
        b{Device::Key, 0x42}, c{Device::Key, 0x43}, w{Device::Key, 0x57}, space{Device::Key, 0x20},
        wheel{Device::Wheel, 1}, left{Device::Mouse, 1}, middle{Device::Mouse, 3}, back{Device::Mouse, 4};
    check(canonicalChord({wheel, shift}, Behavior::Press) == Chord{shift, wheel}, "a wheel impulse always completes a chord");
    check(legacyChordOrder({b, f3}) == Chord{f3, b} && legacyChordOrder({z, shift}) == Chord{shift, z}
        && legacyChordOrder({wheel, back, z, ctrl}) == Chord{ctrl, z, back, wheel}
        && legacyChordOrder({three, z}) == Chord{three, z},
        "legacy sorted chords regain modifier-first press order");

    // Event-sequence harness: every input goes through HeldInputs and then the
    // dispatcher, as CustomInput does.
    struct Keys {
        ChordSet chords;
        HeldInputs held;
        ChordDispatch dispatch;
        void bind(Action action, Chord value) {
            chords[static_cast<size_t>(action)] = canonicalChord(std::move(value), actions[static_cast<size_t>(action)].behavior);
        }
        Dispatch press(Token token, bool accepted = true) {
            bool fresh = held.observe(token, true, accepted);
            return dispatch.update(chords, held.value(), accepted ? std::optional<Token>(token) : std::nullopt, fresh);
        }
        Dispatch release(Token token) {
            held.observe(token, false, false);
            return dispatch.update(chords, held.value());
        }
        void focusLost() { held.focusLost(); }
        // A screen opens or closes: what runs is let go of, and what is down waits for a new press.
        std::vector<Transition> screenChanged() { held.invalidate(); return dispatch.reset(); }
        Dispatch screenGone() {
            Dispatch result{dispatch.resume(chords, held.down())};
            for (auto [slot, pressed] : result.transitions) held.take(chords[slot]);
            return result;
        }
    };
    auto only = [](Dispatch const& result, std::vector<Transition> expected) { return result.transitions == expected; };
    auto on = [](Action action) { return Transition{static_cast<size_t>(action), true}; };
    auto off = [](Action action) { return Transition{static_cast<size_t>(action), false}; };
    auto const shortA = Action::NightVision, longA = Action::ChunkBorders, longestA = Action::Hitboxes;

    {
        Keys keys;
        keys.bind(shortA, {b});
        keys.bind(longA, {f3, b});
        check(only(keys.press(f3), {}), "F3 alone fires nothing");
        auto completed = keys.press(b);
        check(only(completed, {on(longA)}) && completed.consumed, "F3 then B fires only F3+B and consumes B");
        auto repeat = keys.press(b);
        check(only(repeat, {}) && repeat.consumed, "B repeats stay with F3+B and never fire B");
        check(only(keys.release(f3), {off(longA)}), "releasing F3 ends F3+B without starting B");
        check(only(keys.press(b), {}), "B repeats after F3 is up cannot fire B late");
        check(only(keys.release(b), {}), "the latched B releases silently");
        check(only(keys.press(b), {on(shortA)}), "a fresh B fires B");
        auto late = keys.press(f3);
        check(only(late, {}) && !late.consumed, "B then F3 does not complete F3+B and leaves F3 to the game");
        check(only(keys.release(f3), {}) && only(keys.release(b), {off(shortA)}), "B releases once");
        keys.press(f3);
        check(only(keys.press(b), {on(longA)}), "F3+B repeats after a full release");
        keys.release(b);
        check(only(keys.press(b), {on(longA)}), "re-pressing B while F3 stays held repeats F3+B");
    }
    {
        Keys keys;
        keys.bind(shortA, {b});
        keys.bind(longA, {b});
        check(only(keys.press(b), {on(shortA), on(longA)}), "identical chords fire together");
        check(only(keys.press(b), {}), "identical chords fire once per press");
        check(only(keys.release(b), {off(shortA), off(longA)}), "identical chords release together");
    }
    {
        Keys keys;
        keys.bind(shortA, {b});
        keys.bind(longA, {shift, b});
        keys.bind(longestA, {ctrl, shift, b});
        keys.press(ctrl); keys.press(shift);
        check(only(keys.press(b), {on(longestA)}), "Ctrl+Shift+B fires only the three-key action");
        keys.release(b); keys.release(ctrl);
        check(only(keys.press(b), {on(longA)}), "Shift+B fires only the two-key action");
        keys.release(b); keys.release(shift);
        check(only(keys.press(b), {on(shortA)}), "B alone fires the single-key action");
        keys.release(b);
        keys.press(shift); keys.press(ctrl);
        check(only(keys.press(b), {on(longA)}), "Shift, Ctrl, B is not Ctrl+Shift+B; Shift+B wins");
    }
    {
        Keys keys;
        keys.bind(Action::Zoom, {c});
        keys.press(w); keys.press(space); keys.press(shift);
        check(only(keys.press(c), {on(Action::Zoom)}), "modifier-like zoom starts while moving, jumping and sneaking");
        check(only(keys.release(w), {}) && only(keys.press(w), {}) && only(keys.release(space), {}),
            "movement keys never break a modifier-like hold");
        check(only(keys.release(c), {off(Action::Zoom)}), "zoom ends with its key");
        keys.release(shift); keys.release(w);
        keys.bind(shortA, {c});
        keys.press(w);
        check(only(keys.press(c), {on(Action::Zoom), on(shortA)}), "ordinary chords also tolerate unrelated held keys");
    }
    {
        Keys keys;
        keys.bind(Action::Zoom, {c});
        keys.bind(longA, {c, left});
        check(only(keys.press(c), {on(Action::Zoom)}), "zoom starts");
        check(only(keys.press(left), {on(longA)}), "a longer chord fires on top of zoom");
        check(keys.dispatch.isActive(Action::Zoom), "zoom keeps running under the longer chord");
        check(only(keys.release(c), {off(Action::Zoom), off(longA)}), "releasing the shared key ends both");
    }
    {
        Keys keys;
        keys.bind(shortA, {b});
        keys.bind(longA, {shift, b, left});
        keys.press(b);
        check(only(keys.press(shift), {}), "Shift after B completes nothing");
        keys.release(b);
        check(only(keys.press(b), {on(shortA)}), "ordinary B activates with Shift held");
        check(only(keys.press(left), {off(shortA), on(longA)}), "a longer ordinary chord takes over from an active shorter one");
        check(only(keys.release(left), {off(longA)}) && !keys.dispatch.isActive(shortA),
            "the shorter ordinary chord does not resume when the longer one ends");
        check(only(keys.release(b), {}) && only(keys.press(b), {on(shortA)}), "it activates again on a fresh press");
    }
    {
        // Java's F3: a key that begins a longer chord acts on release unless
        // the longer chord was used while it was held.
        Keys keys;
        auto const debug = Action::DebugView;
        keys.bind(debug, {f3});
        keys.bind(longA, {f3, b});
        keys.bind(shortA, {Token{Device::Key, 0x4a}});
        auto pressed = keys.press(f3);
        check(only(pressed, {}) && pressed.consumed, "F3 does nothing on press but belongs to Lamium");
        check(only(keys.press(f3), {}), "F3 repeats keep waiting");
        check(only(keys.release(f3), {on(debug)}), "F3 alone fires on release");
        keys.press(f3);
        check(only(keys.press(b), {on(longA)}), "F3+B fires on B's press");
        check(only(keys.release(b), {off(longA)}) && only(keys.press(b), {on(longA)}), "F3+B repeats while F3 stays held");
        keys.release(b);
        check(only(keys.release(f3), {}), "F3 is silent after F3+B was used");
        keys.press(f3);
        keys.press(w);
        check(only(keys.press(Token{Device::Key, 0x4a}), {on(shortA)}), "an unrelated action still fires while F3 is held");
        keys.release(w);
        keys.release(Token{Device::Key, 0x4a});
        check(only(keys.release(f3), {on(debug)}), "walking or other actions do not cancel F3");
        keys.press(f3);
        keys.focusLost();
        check(keys.dispatch.reset().empty() && only(keys.release(f3), {}), "focus loss drops a waiting F3");
        keys.press(f3);
        auto elsewhere = keys.chords;
        keys.chords = {};
        check(only(keys.release(f3), {}), "a waiting F3 does not fire once its action is no longer allowed");
        keys.chords = elsewhere;
        keys.bind(longA, {});
        check(only(keys.press(f3), {on(debug)}), "without a longer chord F3 fires on press");
        keys.release(f3);
        keys.bind(Action::Zoom, {f3});
        keys.bind(longA, {f3, b});
        check(only(keys.press(f3), {on(Action::Zoom)}), "a hold action leading a longer chord still acts on press");
    }
    {
        Keys keys;
        for (size_t i = 0; i < actions.size(); ++i)
            keys.bind(static_cast<Action>(i), defaultChord(static_cast<Action>(i)));
        Token g{Device::Key, 0x47};
        check(only(keys.press(f3), {}) && only(keys.release(f3), {on(Action::DebugView)}),
            "default F3 toggles Debug View on release");
        keys.press(f3);
        check(only(keys.press(b), {on(Action::Hitboxes)}), "default F3+B toggles Hitboxes");
        check(only(keys.release(b), {off(Action::Hitboxes)}) && only(keys.release(f3), {}),
            "default F3+B does not also toggle Debug View");
        keys.press(f3);
        check(only(keys.press(g), {on(Action::ChunkBorders)}), "default F3+G toggles Chunk Borders");
        check(only(keys.release(g), {off(Action::ChunkBorders)}) && only(keys.release(f3), {}),
            "default F3+G does not also toggle Debug View");
    }
    {
        Bindings bindings;
        bindings[static_cast<size_t>(Action::DebugView)] = Chord{f3};
        bindings[static_cast<size_t>(Action::ChunkBorders)] = Chord{f3, b};
        bindings[static_cast<size_t>(Action::Zoom)] = Chord{f3};
        bindings[static_cast<size_t>(Action::NightVision)] = Chord{b};
        bindings[static_cast<size_t>(Action::Sort)] = Chord{Token{Device::Key, 0x4a}};
        bindings[static_cast<size_t>(Action::Hitboxes)] = Chord{{Device::Key, 0x4a}, b};
        check(firesOnRelease(bindings, Action::DebugView) == Action::ChunkBorders
            && !firesOnRelease(bindings, Action::ChunkBorders) && !firesOnRelease(bindings, Action::Zoom)
            && !firesOnRelease(bindings, Action::NightVision) && !firesOnRelease(bindings, Action::Sort),
            "the Hotkeys list names release-triggered actions; hold, trailing and container-only keys stay on press");
    }
    {
        Keys keys;
        keys.bind(shortA, {back});
        keys.bind(longA, {shift, back});
        keys.press(shift);
        check(only(keys.press(back), {on(longA)}), "Shift + mouse button beats the bare mouse button");
        keys.release(back); keys.release(shift);
        check(only(keys.press(back), {on(shortA)}), "the bare mouse button still works alone");
    }
    {
        Keys keys;
        keys.bind(shortA, {wheel});
        keys.bind(longA, {shift, wheel});
        check(only(keys.press(wheel), {on(shortA)}), "a bare wheel impulse fires");
        keys.press(shift);
        auto first = keys.press(wheel);
        check(only(first, {on(longA)}) && first.consumed, "Shift + wheel beats the bare wheel");
        check(only(keys.press(wheel), {on(longA)}), "each wheel impulse fires while Shift stays held");
        check(only(keys.press(Token{Device::Wheel, -1}), {}), "wheel direction matters");
        check(only(keys.release(shift), {}), "wheel chords have no release edge");
        keys.press(shift);
        keys.focusLost();
        keys.dispatch.reset();
        keys.press(shift);
        check(only(keys.press(wheel), {on(shortA)}), "a modifier held across focus loss cannot back a wheel chord");
        keys.release(shift); keys.press(shift);
        check(only(keys.press(wheel), {on(longA)}), "a fresh modifier re-arms the wheel chord");
    }
    {
        Keys keys;
        keys.bind(shortA, {z, three});
        keys.press(z);
        check(only(keys.press(three), {on(shortA)}), "chord fires on its last input");
        keys.focusLost();
        check(keys.dispatch.reset() == std::vector<Transition>{off(shortA)} && keys.dispatch.reset().empty(), "focus reset releases exactly once");
        check(only(keys.press(z), {}) && only(keys.press(three), {}), "held repeats cannot reactivate after focus loss");
        keys.release(three);
        check(only(keys.press(three), {}), "a stale first input cannot back a fresh last input");
        keys.release(z); keys.release(three);
        keys.press(z);
        check(only(keys.press(three), {on(shortA)}), "fresh presses after release re-arm the chord");
        keys.held.observe(z, false, false);
        check(only(keys.dispatch.update(keys.chords, keys.held.value()), {off(shortA)}), "cancelled key-up still releases");
    }
    {
        Keys keys;
        keys.bind(shortA, {z});
        check(only(keys.press(z, false), {}) && only(keys.press(z), {}), "key pressed in a text field cannot activate on repeat after it closes");
        keys.release(z);
        check(only(keys.press(z), {on(shortA)}), "text-field key re-arms after its release");
        keys.release(z);
        keys.press(z, false);
        keys.chords = {};
        check(only(keys.dispatch.update(keys.chords, keys.held.value()), {}), "unbound actions never fire");
    }
    {
        // A key still down when the last screen closes: it acts where it only shows something.
        auto const look = Action::LookInside, list = Action::PlayerList;
        Keys keys;
        keys.bind(look, {b});
        keys.bind(Action::Zoom, {b});
        keys.bind(shortA, {b});
        keys.press(b);
        check(keys.screenChanged() == std::vector<Transition>{off(Action::Zoom), off(shortA), off(look)},
            "a screen opening lets go of a held key");
        check(only(keys.press(b), {}), "a key held on a screen does nothing there");
        keys.screenChanged();
        check(only(keys.screenGone(), {on(look)}), "still down as the screen closes, only the key that shows something acts");
        check(only(keys.screenGone(), {}) && only(keys.press(b), {}), "it acts once, not again on key repeat");
        check(only(keys.release(b), {off(look)}), "it ends as the key is let go");
        check(only(keys.screenGone(), {}), "a key let go before the close does nothing");
        check(only(keys.press(b), {on(Action::Zoom), on(shortA), on(look)}), "the next press starts them all again");
        keys.release(b);
        keys.press(b, false);
        check(only(keys.screenGone(), {on(look)}), "a key pressed while the screen had the input counts too");
        keys.release(b);

        keys.press(b);
        keys.focusLost();
        keys.dispatch.reset();
        keys.press(b);
        check(only(keys.screenGone(), {}), "a key held as the window lost focus does not act, also behind a screen");
        keys.release(b);

        keys.bind(Action::Zoom, {});
        keys.bind(shortA, {ctrl, b});
        keys.bind(list, {shift, b});
        keys.press(ctrl); keys.press(b);
        keys.screenChanged();
        check(only(keys.screenGone(), {}), "a longer chord that is down takes the key, as on a press");
        keys.release(ctrl); keys.release(b);
        keys.press(b); keys.press(shift);
        keys.screenChanged();
        check(only(keys.screenGone(), {on(look)}), "a chord down in another order is not that chord");
        keys.release(shift); keys.release(b);
        keys.press(shift, false); keys.press(b, false);
        check(only(keys.screenGone(), {on(list)}) && only(keys.release(shift), {off(list)}),
            "a chord resumes as a whole and ends with any of its keys");
        keys.release(b);
        size_t resumed = 0;
        for (size_t i = 0; i < actions.size(); ++i)
            if (resumesAfterScreen(static_cast<Action>(i))) {
                ++resumed;
                check(actions[i].behavior == Behavior::Hold && actions[i].matching == Matching::Ordinary, "only held keys resume");
            }
        check(resumed == 5 && !resumesAfterScreen(Action::Zoom) && !resumesAfterScreen(Action::FakeOffhandUse)
            && !resumesAfterScreen(Action::AdjustSchematic), "keys that change how play works wait for a new press");
    }
    {
        // Every press order of a mixed-device chord: the ordinary binding fires
        // only in its own order, the modifier-like one in any order.
        Chord mixed{alt, z, middle};
        auto order = mixed;
        std::sort(order.begin(), order.end());
        do {
            Keys keys;
            keys.bind(shortA, mixed);
            keys.bind(Action::Freelook, mixed);
            for (size_t index = 0; index < order.size(); ++index) {
                auto result = keys.press(order[index]);
                bool last = index + 1 == order.size();
                std::vector<Transition> expected;
                if (last && order == mixed) expected.push_back(on(shortA));
                if (last) expected.push_back(on(Action::Freelook));
                std::sort(expected.begin(), expected.end(), [](Transition l, Transition r) { return l.action < r.action; });
                check(only(result, expected), "ordinary chords follow press order, modifier-like chords do not");
            }
            for (auto released : mixed) {
                bool wasActive = keys.dispatch.isActive(Action::Freelook);
                auto result = keys.release(released);
                check(!wasActive || std::find(result.transitions.begin(), result.transitions.end(), off(Action::Freelook))
                    != result.transitions.end(), "any member ends a mixed-device hold");
            }
        } while (std::next_permutation(order.begin(), order.end()));
    }
    {
        Token const left{Device::Mouse, 1}, right{Device::Mouse, 2}, middle{Device::Mouse, 3}, side{Device::Mouse, 4};
        check(gameClick({left}) == GameClick::Attack && gameClick({right}) == GameClick::Use && gameClick({middle}) == GameClick::Pick,
              "a mouse button alone is the game's own click");
        check(gameClick({side}) == GameClick::None && gameClick({Token{Device::Key, 0x12}, left}) == GameClick::None
              && gameClick({b}) == GameClick::None && gameClick({}) == GameClick::None,
              "side buttons, chords with a modifier and keys are not the game's click");
        check(gameClick(Action::Zoom, {middle}) == GameClick::Pick && gameClick(Action::Sort, {middle}) == GameClick::None
              && gameClick(Action::Transfer, {right}) == GameClick::Use,
              "only an action that works in play is told it shares the game's click");
        auto index = [](std::string_view name) {
            return static_cast<size_t>(std::find_if(gameKeys.begin(), gameKeys.end(), [&](GameKey k) { return k.name == name; }) - gameKeys.begin());
        };
        GameKeyCodes game{};
        game[index("key.inventory")] = {'E'};
        game[index("key.drop")] = {'Q'};
        game[index("key.hotbar.3")] = {'3'};
        game[index("key.sneak")] = {0x10};
        game[index("key.chat")] = {'T', 0x0D};
        Token const e{Device::Key, 'E'}, q{Device::Key, 'Q'}, three{Device::Key, '3'}, t{Device::Key, 'T'},
            lshift{Device::Key, 0xA0}, ctrl{Device::Key, 0x11}, f{Device::Key, 'F'};
        auto uses = [&](Action action, Chord const& chord, std::string_view name) {
            auto use = gameKeyUse(action, chord, game);
            return use && gameKeys[use->key].name == name;
        };
        check(uses(Action::Sort, {e}, "key.inventory") && uses(Action::Sort, {lshift, q}, "key.drop")
              && uses(Action::Sort, {three}, "key.hotbar.3") && !gameKeyUse(Action::RecipeBack, {three}, game),
              "an item-screen binding on the game's inventory, drop or hotbar key is marked; a window takes every key");
        check(uses(Action::Zoom, {e}, "key.inventory") && uses(Action::Zoom, {t}, "key.chat")
              && gameKeyUse(Action::Zoom, {e}, game)->where == layer::gameplay,
              "a play binding on a key the game uses in play is marked, in play");
        check(uses(Action::Zoom, {lshift}, "key.sneak") && !gameKeyUse(Action::Zoom, {lshift, f}, game)
              && !gameKeyUse(Action::Zoom, {ctrl, f}, game),
              "a modifier counts bound alone, not inside a longer chord");
        game[index("key.copyCoordinates")] = {'C'};
        game[index("key.commandmacro.1")] = {'K'};
        Token const c{Device::Key, 'C'}, k{Device::Key, 'K'}, alt{Device::Key, 0xA4};
        check(!gameKeyUse(Action::Zoom, {c}, game) && !gameKeyUse(Action::Zoom, {alt, c}, game)
              && uses(Action::Zoom, {ctrl, alt, c}, "key.copyCoordinates"),
              "the coordinate copy is taken only with the Ctrl + Alt the game holds for it");
        check(!gameKeyUse(Action::Zoom, {k}, game) && uses(Action::Zoom, {alt, k}, "key.commandmacro.1"),
              "a command macro is taken only with Alt");
        {
            // The game's default keyboard controls (1.26.60): what a default binding may meet.
            GameKeyCodes defaults{};
            auto set = [&](std::string_view name, std::vector<int> codes) { defaults[*gameKeyIndex(name)] = std::move(codes); };
            set("key.inventory", {'E'}); set("key.drop", {'Q'});
            for (char n = '1'; n <= '9'; ++n) set(std::string{"key.hotbar."} + n, {n});
            set("key.forward", {'W'}); set("key.back", {'S'}); set("key.left", {'A'}); set("key.right", {'D'});
            set("key.jump", {0x20}); set("key.sneak", {0x10}); set("key.sprint", {0x11}); set("key.togglePerspective", {0x74});
            set("key.mobEffects", {'Z'}); set("key.chat", {'T', 0x0D}); set("key.command", {0xBF}); set("key.copyCoordinates", {'C'});
            set("key.copyFacingCoordinates", {'X'}); set("key.emote", {'B'}); set("key.screenshot", {0x71}); set("key.socialDrawer", {0x73});
            set("key.interactwithtoast", {'N'});
            Bindings const none{};
            std::string found;
            for (size_t i = 0; i < actions.size(); ++i)
                for (auto const& entry : overlaps(none, static_cast<Action>(i), defaults))
                    if (entry.source != OverlapSource::Binding) { found += std::string(actions[i].id) + " "; break; }
            std::printf("defaults meeting a fixed press or the game: %s\n", found.c_str());
            check(found == "hitboxes fakeoffhanduse takeone ",
                  "by default only Hitboxes' F3 + B (the game's emote), Fake Offhand's right click and Take One's middle click meet the game");
            auto const fixedRow = static_cast<size_t>(std::ranges::find_if(fixedPresses, [](auto const& p) {
                return p.option == "inventory.transferWheelMatching"; }) - fixedPresses.begin());
            Bindings sortOnCtrlWheel{};
            sortOnCtrlWheel[static_cast<size_t>(Action::Sort)] = Chord{{Device::Key, 0xA2}, {Device::Wheel, -1}};
            auto const sort = overlaps(sortOnCtrlWheel, Action::Sort, defaults);
            check(std::ranges::any_of(sort, [&](Overlap const& o) {
                      return o.source == OverlapSource::Fixed && o.index == fixedRow && o.relation == Relation::Shared && !o.both; })
                  && std::ranges::any_of(fixedOverlaps(fixedRow, sortOnCtrlWheel, defaults), [](Overlap const& o) { return o.action == Action::Sort; }),
                  "Sort on Ctrl + Wheel takes Item transfer's Ctrl + Wheel, and both rows say so");
            {
                auto const heightRow = static_cast<size_t>(std::ranges::find_if(fixedPresses, [](auto const& p) {
                    return p.name == "fixed.restrictionHeight"; }) - fixedPresses.begin());
                auto meets = [&](std::vector<Overlap> const& list) {
                    return std::ranges::any_of(list, [&](Overlap const& o) { return o.source == OverlapSource::Fixed && o.index == heightRow; });
                };
                Bindings shape{};
                Chord const j{{Device::Key, 'J'}}, jWheel{{Device::Key, 'J'}, {Device::Wheel, 1}};
                check(!fixedChord(fixedPresses[heightRow], defaults, shape) && !fixedUses(fixedPresses[heightRow], j, {{}, {}, &shape}),
                      "the height's wheel meets nothing while the shape key is unbound");
                shape[static_cast<size_t>(Action::CycleBreakingMode)] = j;
                check(fixedChord(fixedPresses[heightRow], defaults, shape) == jWheel && fixedUses(fixedPresses[heightRow], j, {{}, {}, &shape})
                      && !meets(overlaps(shape, Action::CycleBreakingMode, defaults)) && fixedOverlaps(heightRow, shape, defaults).empty(),
                      "it follows the shape key as bound, which is part of it and no conflict");
                shape[static_cast<size_t>(Action::MinimapZoomIn)] = jWheel;
                check(meets(overlaps(shape, Action::MinimapZoomIn, defaults)) && fixedOverlaps(heightRow, shape, defaults).size() == 1,
                      "another binding on the shape key and the wheel meets it, and both rows say so");
                shape[static_cast<size_t>(Action::CycleBreakingMode)] = Chord{{Device::Wheel, 1}};
                check(!fixedChord(fixedPresses[heightRow], defaults, shape) && heldKeys(shape, Action::CycleBreakingMode).empty(),
                      "a shape key on the wheel cannot be held, so it gives no height press");
            }
            Bindings recipesOnLeft{};
            recipesOnLeft[static_cast<size_t>(Action::ShowRecipes)] = Chord{Token{Device::Mouse, 1}};
            auto const left = overlaps(recipesOnLeft, Action::ShowRecipes, defaults);
            check(std::ranges::any_of(left, [](Overlap const& o) { return o.source == OverlapSource::Fixed && o.both; })
                  && std::ranges::any_of(left, [](Overlap const& o) { return o.source == OverlapSource::GameClick && o.where == layer::itemScreen; })
                  && strongest(left) == Relation::Overlap,
                  "a lone click on an item screen shares the slot's and the list's click; both happen");
            auto const clickRow = static_cast<size_t>(std::ranges::find_if(fixedPresses, [](auto const& p) {
                return p.name == "fixed.recipesClick"; }) - fixedPresses.begin());
            check(std::ranges::any_of(fixedOverlaps(clickRow, recipesOnLeft, defaults), [](Overlap const& o) {
                      return o.action == Action::ShowRecipes && o.both; }),
                  "the list's click row says too that a lone click binding lets it happen");
            check(!std::ranges::any_of(overlaps(Bindings{}, Action::RecipeBack, defaults), [](Overlap const& o) { return o.source == OverlapSource::GameKey; })
                  && std::ranges::any_of(overlaps(layer::window, Chord{{Device::Key, 'E'}}, Bindings{}, defaults), [](Overlap const& o) {
                         return o.source == OverlapSource::Fixed && fixedPresses[o.index].name == "fixed.recipesCloseInventory"; }),
                  "in the recipe view E is Lamium's close, not the game's inventory key");
            Bindings hitboxesDefault{};
            auto const f3b = overlaps(hitboxesDefault, Action::Hitboxes, defaults);
            Bindings zoomOnE{};
            zoomOnE[static_cast<size_t>(Action::Zoom)] = Chord{{Device::Key, 'E'}};
            check(strongest(f3b) == Relation::Overlap && strongest(overlaps(zoomOnE, Action::Zoom, defaults)) == Relation::Shared,
                  "a game key inside a longer chord is an overlap; the game's whole chord is the same key");
            // The game's Ctrl + Alt + C passes; Zoom on C does not start on it.
            Token const zc{Device::Key, 'C'}, zctrl{Device::Key, 0xA2}, zalt{Device::Key, 0xA4};
            auto pressWithPass = [&](Keys& keys, Token token) {
                bool fresh = keys.held.observe(token, true, true);
                auto chords = keys.chords;
                passGameChords(chords, keys.dispatch, keys.held.value(), token, defaults);
                return keys.dispatch.update(chords, keys.held.value(), token, fresh);
            };
            {
                Keys keys;
                keys.bind(Action::Zoom, {zc});
                pressWithPass(keys, zctrl);
                pressWithPass(keys, zalt);
                auto result = pressWithPass(keys, zc);
                check(result.transitions.empty() && !result.consumed, "Ctrl + Alt + C goes to the game, not to Zoom on C");
            }
            {
                Keys keys;
                keys.bind(Action::Zoom, {zc});
                check(only(pressWithPass(keys, zc), {on(Action::Zoom)}), "C alone still zooms");
                pressWithPass(keys, zctrl);
                pressWithPass(keys, zalt);
                check(keys.dispatch.isActive(Action::Zoom), "a zoom already held stays on when Ctrl + Alt join it");
            }
            {
                Keys keys;
                keys.bind(Action::DebugView, {zctrl, zalt, zc});
                pressWithPass(keys, zctrl);
                pressWithPass(keys, zalt);
                check(only(pressWithPass(keys, zc), {on(Action::DebugView)}), "a binding on Ctrl + Alt + C itself still fires");
            }
            // The game's direction keys reach the game where only an off-play action has them.
            {
                auto allowedIn = [](unsigned layers, Bindings const& bindings = {}) {
                    ChordSet allowed;
                    for (size_t i = 0; i < allowed.size(); ++i)
                        if (actionAllowed(static_cast<Action>(i), InputState{layers})) allowed[i] = effectiveChord(bindings, static_cast<Action>(i));
                    return allowed;
                };
                Token const w{Device::Key, 'W'}, a{Device::Key, 'A'}, r{Device::Key, 'R'}, space{Device::Key, 0x20};
                auto const screen = allowedIn(layer::itemScreen);
                check(contains(screen[static_cast<size_t>(Action::RecipeWanted)], w) && gameKeepsDirection(w, screen, defaults)
                      && gameKeepsDirection(a, screen, defaults),
                      "on an item screen the wanted key W and the favorite key A also reach the game");
                check(!gameKeepsDirection(r, screen, defaults) && !gameKeepsDirection(space, screen, defaults)
                      && !gameKeepsDirection(Token{Device::Mouse, 'W'}, screen, defaults) && !gameKeepsDirection(w, screen, GameKeyCodes{}),
                      "other keys, jump, a mouse button and unread game keys stay taken");
                check(gameKeepsDirection(w, allowedIn(layer::gameplay | layer::itemScreen), defaults) && gameKeepsDirection(w, allowedIn(layer::window), defaults),
                      "also while a closing screen is still counted beside play, and under a Lamium window");
                Bindings zoomOnW{};
                zoomOnW[static_cast<size_t>(Action::Zoom)] = Chord{w};
                check(!gameKeepsDirection(w, allowedIn(layer::gameplay, zoomOnW), defaults)
                      && !gameKeepsDirection(w, allowedIn(layer::gameplay | layer::itemScreen, zoomOnW), defaults)
                      && gameKeepsDirection(w, allowedIn(layer::itemScreen, zoomOnW), defaults),
                      "a play action on W still takes it in play; on an item screen it does not act and W passes");
            }
        }
        check(!gameKeyUse(Action::Sort, {t}, game) && !gameKeyUse(Action::Sort, {Token{Device::Key, 'R'}}, game)
              && !gameKeyUse(Action::Sort, {Token{Device::Mouse, 'E'}}, game) && !gameKeyUse(Action::Sort, {e}, GameKeyCodes{}),
              "play-only game keys on item screens, other keys, mouse buttons and unread game keys are not marked");
        Keys keys;
        keys.bind(shortA, {right});
        keys.bind(Action::DebugView, {alt, right});
        check(only(keys.press(right), {on(shortA)}) && !keys.dispatch.takes(keys.chords, right),
              "a mouse button bound alone leaves its click to the game");
        keys.release(right);
        keys.press(alt);
        check(only(keys.press(right), {on(Action::DebugView)}) && keys.dispatch.takes(keys.chords, right)
              && !keys.dispatch.takes(keys.chords, left), "a chord with a modifier takes its click");
        keys.release(right);
        keys.bind(longA, {alt, right, b});
        auto waiting = keys.press(right);
        check(only(waiting, {}) && waiting.consumed && keys.dispatch.takes(keys.chords, right),
              "a chord waiting for its release takes its click too");
        keys.dispatch.reset();
        check(!keys.dispatch.takes(keys.chords, right), "a reset dispatcher owns nothing");
    }
    {
        Bindings bindings;
        bindings[static_cast<size_t>(Action::NightVision)] = Chord{b};
        bindings[static_cast<size_t>(Action::Hitboxes)] = Chord{b};
        bindings[static_cast<size_t>(Action::ChunkBorders)] = Chord{f3, b};
        bindings[static_cast<size_t>(Action::DebugView)] = Chord{b, f3};
        bindings[static_cast<size_t>(Action::Sort)] = Chord{b};
        check(bindingRelation({b}, {b}) == Relation::Shared && bindingRelation({f3, b}, {b}) == Relation::Overlap
            && bindingRelation({f3, b}, {b, f3}) == Relation::Overlap && bindingRelation({b}, {c}) == Relation::None
            && bindingRelation({}, {}) == Relation::None, "binding relations classify shared and overlapping chords");
        auto conflicts = bindingConflicts(bindings, Action::NightVision);
        auto has = [&](Action action, Relation relation) {
            return std::any_of(conflicts.begin(), conflicts.end(), [&](Conflict x) { return x.action == action && x.relation == relation; });
        };
        check(has(Action::Hitboxes, Relation::Shared) && has(Action::ChunkBorders, Relation::Overlap)
            && has(Action::DebugView, Relation::Overlap) && !has(Action::Sort, Relation::Shared),
            "the hotkeys list reports shared and overlapping bindings, not container-only ones");
        check(std::none_of(conflicts.begin(), conflicts.end(), [](Conflict x) { return x.action == Action::Zoom; }),
            "unrelated default keys are not reported");
        auto links = [](std::vector<Conflict> const& list) {
            std::vector<std::pair<Action, Link>> result;
            for (auto x : list) result.emplace_back(x.action, x.link);
            return result;
        };
        check(links(conflicts) == std::vector<std::pair<Action, Link>>{{Action::Hitboxes, Link::Same},
            {Action::DebugView, Link::StartsWithThis}, {Action::ChunkBorders, Link::ContainsThis}},
            "the tooltip groups same, leading and containing chords in that order");
        check(links(bindingConflicts(bindings, Action::ChunkBorders)) == std::vector<std::pair<Action, Link>>{
            {Action::NightVision, Link::InsideThis}, {Action::Hitboxes, Link::InsideThis}, {Action::DebugView, Link::Reordered}},
            "shorter chords inside this one and reordered chords are grouped last");
    }
    Chord scroll{shift, wheel};
    for (auto invalid : {Chord{{Device::Key, 0}}, Chord{{Device::Mouse, 6}},
                         Chord{{Device::Wheel, 0}}, Chord{{Device::Wheel, 1}, {Device::Wheel, -1}}}) {
        bool rejected = false;
        try { (void)canonicalChord(invalid, Behavior::Press); } catch (...) { rejected = true; }
        check(rejected, "invalid bindings rejected");
    }
    bool rejected = false;
    try { (void)canonicalChord(scroll, Behavior::Hold); } catch (...) { rejected = true; }
    check(rejected, "hold actions cannot use a wheel impulse");
    BindingCapture capture;
    capture.begin({Token{Device::Key, 13}});
    check(!capture.observe({Device::Key, 13}, true, Behavior::Hold), "opening Enter repeat ignored");
    check(!capture.observe({Device::Key, 13}, false, Behavior::Hold), "opening Enter release ignored");
    check(!capture.observe(z, true, Behavior::Hold), "capture waits for release");
    check(!capture.observe(three, true, Behavior::Hold), "capture accumulates simultaneous keys");
    check(capture.observe(z, false, Behavior::Hold) == chord, "capture completes arbitrary chord on release");
    capture.clear();
    capture.observe(shift, true, Behavior::Press);
    check(capture.observe(wheel, true, Behavior::Press) == canonicalChord(scroll, Behavior::Press),
          "capture completes modified wheel immediately");
    capture.begin({Token{Device::Mouse, 3}});
    check(!capture.observe({Device::Mouse, 3}, false, Behavior::Press), "the opening middle click's release is ignored (L-423)");
    capture.observe({Device::Mouse, 3}, true, Behavior::Press);
    check(capture.observe({Device::Mouse, 3}, false, Behavior::Press) == Chord{{Device::Mouse, 3}},
          "a fresh middle click after it still binds");
    capture.clear();
    capture.observe({Device::Mouse, 5}, true, Behavior::Press);
    check(capture.observe({Device::Mouse, 5}, false, Behavior::Press) == Chord{{Device::Mouse, 5}},
          "capture supports extra mouse buttons");
    capture.begin({Token{Device::Key, 0xa2}, Token{Device::Key, 0x4b}});
    check(!capture.observe({Device::Key, 0x4b}, true, Behavior::Press) && !capture.observe({Device::Key, 0x4b}, false, Behavior::Press)
              && !capture.observe({Device::Key, 0xa2}, false, Behavior::Press) && capture.value().empty(),
          "the Ctrl+K that starts Find by key, repeated and released, is not found (L-417)");
    capture.observe(z, true, Behavior::Press);
    check(capture.observe(z, false, Behavior::Press) == Chord{z}, "the key pressed after it is");
    check(lamium::ui::keyLabel(0x12, "ALTERNATIVE") == "ALT" && lamium::ui::keyLabel(0xA4, "ALTERNATIVE") == "ALT"
              && lamium::ui::keyLabel(0xA5, "ALTERNATIVE") == "ALT",
          "the long Alt name is shortened for the generic and both side codes");
    check(lamium::ui::keyLabel(0x11, "CONTROL") == "CTRL" && lamium::ui::keyLabel(0xA2, "CONTROL") == "CTRL"
              && lamium::ui::keyLabel(0xA3, "CONTROL") == "CTRL",
          "the long Ctrl name is shortened for the generic and both side codes");
    check(lamium::ui::keyLabel(0x10, "SHIFT") == "SHIFT" && lamium::ui::keyLabel(0x52, "R") == "R",
          "short names and ordinary keys keep the game's name");
    {
        // L-472: a settings row's own key is bound to the row's option and matched in the slots after the actions.
        constexpr std::string_view world = "map.waypointsWorld", faces = "map.radarFaces";
        Token const k{Device::Key, 'K'}, g{Device::Key, 'G'}, f3{Device::Key, 0x72}, ctrl{Device::Key, 0xA2};
        auto const night = static_cast<size_t>(Action::NightVision);
        Bindings bindings{};
        check(effectiveChord(bindings, Target(world)).empty() && slotsOf(bindings).chords.size() == actions.size()
              && ChordSet{}.size() == actions.size() && !slotsOf(bindings).slot(Target(world)),
              "a row has no key until one is bound, and no slot; a chord set never has fewer slots than actions");
        setBinding(bindings, Target(world), Chord{k});
        setBinding(bindings, Action::NightVision, Chord{k});
        auto const slots = slotsOf(bindings);
        auto const slot = slots.slot(Target(world));
        check(effectiveChord(bindings, Target(world)) == Chord{k} && bindings[night] == Chord{k} && slot == actions.size()
              && slots.target(*slot) == Target(world) && slots.target(night) == Action::NightVision && !slots.slot(Target(faces))
              && slotLayers(*slot) == layer::gameplay && slotMatching(*slot) == Matching::Ordinary
              && whereActs(Target(world)).layers == layer::gameplay,
              "a bound row gets the slot after the actions and acts in play");
        struct RowKeysHarness {
            HeldInputs held;
            ChordDispatch dispatch;
            Dispatch press(ChordSet const& chords, Token token) {
                bool const fresh = held.observe(token, true, true);
                return dispatch.update(chords, held.value(), token, fresh);
            }
            Dispatch release(ChordSet const& chords, Token token) {
                held.observe(token, false, false);
                return dispatch.update(chords, held.value());
            }
        };
        auto has = [](Dispatch const& result, size_t index, bool pressed) {
            return std::ranges::count(result.transitions, Transition{index, pressed}) == 1;
        };
        {
            RowKeysHarness keys;
            auto const pressed = keys.press(slots.chords, k);
            check(has(pressed, *slot, true) && has(pressed, night, true) && pressed.consumed && keys.dispatch.active(*slot),
                  "a key bound to a row and to an action fires both");
            auto const released = keys.release(slots.chords, k);
            check(has(released, *slot, false) && keys.dispatch.idle(*slot), "its release ends the row's press");
        }
        {
            Bindings specific{};
            setBinding(specific, Action::NightVision, Chord{k});
            setBinding(specific, Target(world), Chord{ctrl, k});
            auto const chords = slotsOf(specific).chords;
            RowKeysHarness keys;
            keys.press(chords, ctrl);
            auto const pressed = keys.press(chords, k);
            check(has(pressed, actions.size(), true) && !has(pressed, night, true),
                  "a row's longer chord wins over an action's shorter one, as between two actions");
            // The row key goes: the set shrinks under a dispatcher the host has reset.
            keys.dispatch.reset();
            setBinding(specific, Target(world), std::nullopt);
            RowKeysHarness after;
            after.dispatch = keys.dispatch;
            check(specific.rows.empty() && has(after.press(slotsOf(specific).chords, k), night, true),
                  "an unbound row leaves no slot behind");
        }
        // What a chord meets covers both kinds, in both directions.
        GameKeyCodes const noGame{};
        auto const fromAction = overlaps(bindings, Action::NightVision, noGame);
        auto const fromRow = overlaps(bindings, Target(world), noGame);
        check(std::ranges::any_of(fromAction, [&](Overlap const& o) {
                  return o.source == OverlapSource::Binding && o.row == world && o.relation == Relation::Shared && o.target() == Target(world); })
              && std::ranges::any_of(fromRow, [](Overlap const& o) {
                  return o.source == OverlapSource::Binding && o.action == Action::NightVision && o.row.empty() && o.target() == Action::NightVision; })
              && std::ranges::none_of(fromRow, [&](Overlap const& o) { return o.row == world; })
              && strongest(fromRow) == Relation::Shared,
              "an action's key lists the row that shares it, the row's key lists the action, and neither lists itself");
        setBinding(bindings, Target(faces), Chord{k, g});
        check(std::ranges::any_of(overlaps(bindings, Target(world), noGame), [&](Overlap const& o) {
                  return o.row == faces && o.link == Link::StartsWithThis; }),
              "two rows' keys meet each other too");
        Bindings sortOnK{};
        setBinding(sortOnK, Target(world), Chord{k});
        sortOnK[static_cast<size_t>(Action::Sort)] = Chord{k};
        check(std::ranges::none_of(overlaps(sortOnK, Action::Sort, noGame), [](Overlap const& o) { return !o.row.empty(); })
              && std::ranges::none_of(overlaps(sortOnK, Target(world), noGame), [](Overlap const& o) { return o.action == Action::Sort; }),
              "a row's key acts in play, so it never meets a key of the item screens");
        // Waiting for the release (Java's F3): rows lead and are led like actions.
        Bindings leading{};
        setBinding(leading, Target(world), Chord{f3});
        setBinding(leading, Action::NightVision, Chord{k});
        setBinding(leading, Target(faces), Chord{k, g});
        check(firesOnRelease(leading, Target(world)) == Action::ChunkBorders && firesOnRelease(leading, Action::NightVision) == Target(faces)
              && !firesOnRelease(leading, Target(faces)) && !firesOnRelease(Bindings{}, Target(world)),
              "a row on F3 waits for its release under F3 + G; an action under a row's longer chord waits too");
        {
            auto const chords = slotsOf(leading).chords;
            auto const facesSlot = *slotsOf(leading).slot(Target(faces));
            RowKeysHarness keys;
            auto const down = keys.press(chords, k);
            check(down.transitions.empty() && down.consumed, "the led action does not fire on the press");
            auto const longer = keys.press(chords, g);
            check(has(longer, facesSlot, true) && !has(longer, night, true), "the row's longer chord fires alone");
        }
        setBinding(bindings, Target(world), Chord{});
        setBinding(bindings, Target(faces), std::nullopt);
        check(bindings.rows.empty() && bindings[night] == Chord{k}, "Clear and Reset both unbind a row; the actions keep theirs");
        check(Bindings{} == Bindings{} && !(bindings == Bindings{}), "bindings compare with their row keys");
    }
}
