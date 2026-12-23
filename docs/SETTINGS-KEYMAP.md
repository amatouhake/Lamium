# Settings and keymap roles

Current contract, rewritten 2026-11-14; earlier records: `git show 10d58d01:docs/SETTINGS-KEYMAP.md`.

Where a feature's switch, options and keys sit in the settings screen, how
key bindings match and conflict, and the resets. The general rules (one
switch per feature with its toggle key, new actions unbound, key caps,
steppers, tips, resets need a second press) are in [DESIGN.md](DESIGN.md);
this document adds the detail.

The exact inventory is in the catalogs, not copied here: feature and action
rows in `src/client/ui/SettingsRows.h`, options in `src/client/settings/Options.h`,
append-only action ids and default keys in `src/client/input/Binding.h`.

## Behavior

### Categories and groups (L-340, L-392, decided 2026-11-22/23)

- Two levels. The sidebar lists the categories (View, HUD, World,
  Schematics, Items, Player, General); each holds groups named by green
  headings. Player holds Action helpers and Hands and equipment. A
  category's size is judged by its rows as the page opens (features and
  headings), kept within about 6 to 17. The table
  `groups` in `SettingsRows.h` places every feature in one group, in
  display order; a test fails for a feature no group lists.
- Every view (All, a category, search results, Hotkeys) heads its rows
  by group, in category order. A category of one group (Schematics,
  General) is headed by its own name. Group names are searched.
- Tab works per category. The categories show no count (an on/total
  count read as a riddle, L-392); the pinned Shapes, Waypoints and
  Schematics show how many they hold. The pinned Schematics shares the
  category's name: where it sits tells them apart (maintainer 2026-12-12).

### Rows (L-83, decided 2026-10-01)

| Row | Examples | Key on the parent row | Keys on child rows |
|---|---|---|---|
| 1. Feature with a saved switch | Night vision, Minimap, Sorting, Waypoints | Toggles that switch. **Always provided**, unbound by default | The feature's commands (row 4) |
| 2. Session feature (no saved state) | Zoom, Freelook, FreeCamera, permanent sneak | Starts/stops it (hold or toggle, per its Activation) | Commands such as speed |
| 3. Named command without a switch | Settings screen, Schematic menu | Runs that command | none |
| 4. Command inside a feature | Sort now, Add here, open its screen, hold-to-do (Enlarge the minimap, Flip the world display, Swap faces and dots while held) | never on the parent | one row per command; one that acts on a single row sits right under it |
| 5. Child switch or choice | Hide rain and snow, Breaking restriction, Show in the world, Cave view | none | on the same row: a switch's key toggles it, a choice's steps to its next value, wrapping (L-472); one that acts only while held is row 4 |
| 6. Heading only | Block restrictions | none | none |

- (Decided 2026-12-09, L-473) Which control: a switch for a thing that is
  on or off, also when it is drawn as "this instead of that" and the row
  is named for one side (Faces instead of dots); a stepper for named
  alternatives, two of equal weight included (Hold / Toggle, Player /
  World), and for names that happen to be numbers (a hotbar slot); a
  slider for an amount, with a word at an end that means none or no limit.
- (Decided 2026-12-09, L-476) A row that belongs to another row of its
  feature, a setting that needs it or a key that acts on it, is declared
  once in `rowsUnder` (`SettingsRows.h`): the row, the row it is under,
  and a second row that makes it work too. The list is put together from
  that table (a row's dependents follow it in the table's order, wherever
  they stand in `Options.h`), and the step in, the dimming, the footer,
  the toast and a search hit's upper row read the same table. One level:
  a stepped-in row has none under it; a row that leans on two rows is a
  plain one and may (the restrictions' Height has its wheel press).
  A row under one of the two comes before the rows that lean on both, or
  it would read as the last one's child (seen 2026-12-21). The upper row is one that switches
  the thing on or off, or picks its kind (none declared so today); two
  attributes of one thing are peers even where an end value of one leaves
  the other idle (the ghost outline's width and range), and a row that
  another row overrides is no child. What was left undeclared and why:
  [L-476](backlog/done/L-476.md).
- (Decided 2026-12-09, L-474) A key that acts on one row only sits right
  under that row, the exception to
  "commands last": the held flip of Waypoints' "Show in the world" and of
  Radar's "Faces instead of dots", the minimap's zoom keys under "Width
  shown", FreeCamera's speed keys under "Flight speed". A held one is
  named short there ("Flip while held") and whole where its row is not
  right above (a conflict tip, a search). Rows
  about one thing stay together (Waypoints' three distances); each
  feature's order is pinned in `tests/SettingsRowsTests.cpp`.
- (Decided 2026-12-09, L-475) A row that needs the row above is drawn one
  step in, its guide line starting under that row; it dims as before. The
  list stays one level: no fold of its own, nothing new in the settings
  file (`belongsToRowAbove`, `markRowsUnder`). A key acting on one row is
  drawn the same way. A search hit on such a row lists the upper row with
  it; only where the view has no such row (Hotkeys lists no slider) is it
  a plain row. (Maintainer 2026-12-09, L-476) A row that leans on more
  than one row (Container previews' "Show empty ones") is a child of
  none: it stands after them, not stepped in and not dimmed by them
  (dimming says "the row above is off", `rowDims`); while all are off the
  footer and a keyed row's toast name them, and a search lists it alone.
  Info HUD's "Name display" and the restrictions' shape and height are
  the others.
- (Decided 2026-12-09, L-416) Order in a feature: what it shows, its look
  and tuning, its interplay with other features, commands last. A "Hide X
  while Y shows" row sits under Y as "Hide X while open" (Debug view has
  three). A row that works only while a sibling row is on sits right
  under that row and dims while it is off; the footer and a keyed row's toast name the row, or the main
  switch while that is off too. A feature that needs another's switch is
  that feature's rows (the minimap's text rows).
- A key that opens a screen belongs to the feature that owns the screen
  (row 4). Screens owned by no feature (Hotkeys, HUD layout) stay under
  General > Settings screen. The sidebar's pinned items open every screen
  with the mouse.
- (Decided 2026-12-09, L-472) Every switch and choice row takes a key,
  unbound by default; the player decides which to bind. A number row takes
  none, and a row whose key column shows a fixed press (Item transfer's 15
  gestures) keeps that one meaning and takes none either. About 40 rows
  keep the action their key had (ids and bindings stay); the others' key is
  bound to the row's option (`ui::takesRowKey`), saved under the option's
  id beside the actions' bindings. A press does what a press on the row's
  control does and acts in play; a dimmed row still changes, and its toast
  says what is off. On a switch row a press on the key cell edits the key;
  the state column toggles. No row is left out for what its key could do
  when hit by accident (a tool guard's override, a slot choice): the key
  exists only once the player binds it.
- A toggle key shows the toggle toast; a choice's key names the new value.
- Hotkeys lists every key, unbound ones included: the actions' and the
  rows' own.
- Moving an action to another row changes only presentation; ids and
  existing bindings stay.
- (Decided 2026-11-15, L-349) Steppers have one width on every row and end
  before the key column, keyed row or not, so a choice never runs into a key
  cell; a long name or value is cut with "...". A link row's value ("Edit
  in HUD layout >") starts at the key column, moving left only when it is
  longer than that column (2026-11-23). Sliders and links still span
  the state and key columns of a keyless row.

### Resetting settings

(Decided 2026-09-26, L-46.)

- No per-setting or per-feature reset (vanilla has none either). "All" has
  "Reset all" (every setting, key bindings and HUD layout; not Shapes), each
  category (View, HUD, ...) has "Reset category" (its features' settings
  and HUD placement; not key bindings), and Hotkeys has "Reset all keys".
  They sit on the column-heading line and need a second press. While a
  category's reset waits for it, the footer names the groups it resets
  (L-340); there is no reset per group.
  The HUD layout editor keeps its per-element and all-element resets.
- (Decided 2026-10-12, L-159) Hotkeys has "Find by key" on the same line,
  right next to the key column, with "Reset all keys" to its left (the
  destructive button further from the frequent one): press it, then a key,
  mouse button or combination (Ctrl+K starts it too; Reset all keys stays
  mouse-only, L-417); the list shows only actions whose binding
  uses every input pressed (Z finds Z and Ctrl+Z). The search field then
  has focus and shows "Key: Z" as one unit: Backspace clears it, typing
  starts a text search instead, Esc leaves the field keeping it, Down/Enter
  go to the results.
  Typed text search does not match key names (one letter would match too
  many names).
- (Decided 2026-10-12, L-159, [demos/binding-editor.html](demos/binding-editor.html)
  A) While a key is being assigned, Clear / Reset / Cancel sit on the edited
  row, ending just before its key cell; they take the place of that row's
  switch or stepper until the edit ends. The footer keeps the action's
  description and the "press, then release to assign | Esc: cancel" line.

### Keys

- Lamium owns its key bindings; Minecraft's keyboard settings do not list
  Lamium actions (L-23). Clear means explicitly Unbound; Reset returns to
  Lamium's default. The Settings action cannot be cleared.
- Default keys exist only where a convention exists or the action is used
  constantly; defaults are decided per feature, there is no general policy.
  Current defaults: `L` settings (L-01, replacing F8), `C` zoom, `R`, `U`,
  `A` and `W` for an item's recipes, uses, favorite and wanted on item
  screens and `Backspace` for back in the recipe view (L-359; Sort lost `R`),
  `Ctrl+F` the item list's search field (2026-11-21, L-377),
  `M` world map, `Tab` player list (hold), `F3` Debug view, `F3+B` Hitboxes,
  `F3+G` Chunk borders (Java's debug keys, 2026-09-27), right button Fake
  Offhand use, `F` swap with offhand (2026-10-06, Java's key; Bedrock has
  none), `Alt+Wheel` move the schematic target away/closer (2026-10-21).
  Record the date when one is added.
- Night vision is unbound: `J` had no mnemonic and `N` is Bedrock's
  notifications key. Saved bindings, explicit unbinds included, win over
  changed defaults; no saved binding or action id is rewritten.
- New action ids are appended, never reordered.
- The Settings key also closes (L-188): when the Settings binding is a
  single key, pressing it closes every Lamium screen at once, however deep (L-486). It does nothing special while text
  or a number is being edited, the search field has focus or a key is being
  captured; the radial menu, prompts, calculator and highlight list (the
  last three take text) keep their own keys. A binding on Backspace, Tab, Enter,
  Esc, Space or an arrow keeps the screen's meaning. Key repeats are
  ignored, including a key still held from opening the screen.

### Chord matching (L-32)

- A chord is stored in press order; its last input completes it. Actions
  activate only on that completing press, never while keys merely stay held.
  A screen that opens or closes lets go of every held key.
- The exception (maintainer 2026-12-23): when the last screen closes, a held
  key that only shows something acts if it is still down, also when it was
  pressed on that screen: Look into containers, Player list, the larger
  minimap, the flipped world display and the radar's faces
  (`input::resumesAfterScreen`). Zoom, Freelook, Fake offhand and the others
  wait for a new press, and so does every key held as the window lost focus.
- Ordinary chords are order-sensitive and a more specific completed chord
  suppresses an overlapping shorter one for that activation: with `B` and
  `F3+B`, F3 then B fires only `F3+B`; B first may fire B at once and is not
  delayed in case another key follows.
- Modifier-like actions (Zoom, Freelook) tolerate unrelated held gameplay
  inputs so they work while moving. Both kinds tolerate unrelated held
  inputs (walking with W still allows another toggle); ordinary chords
  differ by order and by yielding. Matching mode is an action property, not
  a user option; do not add a second advanced keybind system.
- The most specific completed chord wins for everyone, modifier-like actions
  included (Ctrl+C beats C when Ctrl is held). A chord that yielded stays
  silent until one of its keys is released: no late firing on key repeat.
- When a longer chord starts on top of an active ordinary one (B held, then
  B + click), the shorter one is released and does not resume. Active
  modifier-like actions (Zoom) keep running.
- Exact duplicate bindings are valid: all enabled actions on that chord fire
  together (grouped toggles), never silently prioritized or disabled. The UI
  warns about duplicates and subset/superset overlaps. Mouse, keyboard and
  wheel combinations follow the same rules; Press/Hold/Toggle is separate
  from matching.
- (Decided 2026-09-25) Keys that begin a longer chord act on release, like
  Java's F3. A Press/Toggle action whose chord leads another bound chord (F3
  with F3+B bound) does nothing on press and fires on release, unless a
  longer chord containing it fired while it was held. Unrelated keys do not
  cancel it; focus loss, menus and text input drop it silently. Derived from
  the bindings, not a user option. Actions without such a longer chord fire
  on press; Hold actions (Zoom, Freelook) always act on press.
- Settings files written before L-32 stored chords sorted by code. They load
  in the order modifiers, function keys, other keys, mouse, wheel (a saved
  F3+B stays F3 then B); new files carry `orderedBindings: true`.

### Where actions work (L-372)

- Each action declares the layers it works in (`input::whereActs`):
  gameplay, an item screen, a Lamium window over an item screen (the
  recipe view, the plan window, the bands' editor) and outside a world.
  Typing and Lamium's own screens are no layer: no binding acts there.
  An open window takes the item screen's place and lets through only the
  actions declared for it (the recipe keys, back and the search key).
- A condition may also have to hold (FreeCamera running for its speed
  keys; Recipes or the Plan on for their keys, which stay the game's
  otherwise). Conditions never keep bindings apart.
- Two bindings conflict only where their layers meet; the same test
  derives what fires and what is warned about. Back (window only) and
  Sort (item screen only) on one key are no conflict.
- (Decided 2026-11-27) A binding has one meaning per layer: what is under
  the pointer (an item in Lamium's lists, a game slot) never gives it a
  second one or keeps bindings apart. Fixed presses may still differ by
  target (Shift + click on a list and on a slot).
- (Decided 2026-11-27, L-412) Every display reads one list of what a
  chord meets where it works (`input::overlaps`): other bindings, fixed
  presses, the game's click and the game's keys. The caps are filled when
  something stops (the same chord, a fixed press taken whole, a game key's
  whole chord) and outlined when only part is shared (an overlap, a click,
  a game key inside a longer chord such as F3 + B); the tip counts all
  of them, lists the game's as lines, then bindings by relation and fixed
  presses in their own group; the capture line and the footer after
  binding say the game's line or the count with the first one met. Find
  by key does not name the game's use (maintainer 2026-11-27: the footer
  keeps its guidance; binding the key shows it). In play, pressing one of the
  game's Ctrl + Alt or Alt keys (coordinate copies, macros) with its
  modifiers held starts no binding without them, so the game gets it. A fixed row keeps
  its look; its tip lists the bindings that take it. The game's click is
  warned in play and on item screens; a Lamium window takes every key and
  click, so the game's are not warned there.
- (Decided 2026-12-01, L-417) On a row page (Highlight, Game language,
  Saved data, Enchantment order) the header's button reads "Back (Esc)"
  and goes back like Esc, as on Shapes, Waypoints and Schematics opened from the map and the
  calculator opened from its row. A page opened by its key keeps "Close
  (Esc)": Esc closes the screen there.
- (Decided 2026-11-27) Esc and the game's inventory key close one thing
  per press, the top first: typing in the search field or a count (the
  inventory key types there), the bands' editor, the recipe view, the
  plan window, then the game's screen.
- (Decided 2026-11-27) A binding on a key the game uses where the action
  works is warned about like a conflict: warning caps, and the tip names
  the game's action in the game's words. In play that is every key in the
  game's keyboard controls (movement, jump, sneak, chat, ...); on an item
  screen its inventory and drop keys and the hotbar numbers
  (`input::gameKeys`). A game key the game holds with modifiers (the
  coordinate copies with Ctrl + Alt, the command macros with Alt) counts
  only with them; Shift, Ctrl or Alt count only bound alone, not inside a
  longer chord. The menu keys and menu cancel are no play keys. The caps
  are filled like the same key, since the game's action stops there (the
  game's click stays an outline: both happen). The binding stays and
  Lamium takes the key first.
- The game's forward, back, left and right keys also reach the game when
  only an action off play uses them (the wanted key on W, the favorite key
  on A): a closed item screen is still counted for a moment, and a press
  taken then left the player standing until pressed again
  (`gameKeepsDirection`). Not jump, sneak or sprint. An open recipe view
  still keeps every key from the game.
  The footer line after binding goes when another row or page is chosen.
- (Decided 2026-11-23) Hotkeys has a place column before the key column:
  short names (Play, Screen, Window, Outside) for every action. The
  footer names the places in full, with on what and the condition.
- Fixed presses (`input::fixedPresses`: Item transfer's gestures, the
  recipe lists' clicks, wheel and Esc) show read-only keys: faint unfilled
  caps, a hover tip when cut, a press does nothing; Find by key finds
  them. On the settings screen a gesture's row is named by its effect and
  keeps its switch, its keys read-only in the key column; the recipe
  presses are read-only child rows of Recipes. The restrictions' height by
  wheel is one too, under the Height row (number rows have no key
  cell): its first cap is the shape key as bound, or its name while unbound
  or bound to the wheel, which cannot be held.
- (Decided 2026-11-23) Hotkeys draws the settings tree, always open and
  without chevrons: the feature row carries its toggle key, its children
  are child actions, keyed options and rows with a key of their own (by
  the option's name) and fixed presses. A search or key hit on a child shows it under its parent
  without its siblings; a feature-name hit shows all its children, and
  pressing a parent while searching shows them too. Hotkeys changes keys
  only, never a setting's value.
- (Decided 2026-11-23) Mouse buttons 1-3 are named by what they are
  (Left click, Right click, Middle click) wherever a key is named; the
  side buttons keep "Mouse 4", "Mouse 5" (the game passes no others).
  The game font's mouse glyphs (U+E070-E072) were tried and dropped: they
  stand taller than the caps and the text lines. Fixed presses say "Left
  drag", "Right drag", "Wheel" (either direction) and the key the game
  has for dropping (its keymap's "key.drop"; the words "Drop key" when
  unread), which Find by key matches too.
- Key names: ALT, CTRL and SHIFT short in every language; the word the
  game adds after a key's name in Japanese ("C キー") is dropped. A key
  the game only calls "Button" and its code (the JIS ろ key, "Button226")
  takes Windows' name for it in the current layout (`\`); without the
  Shift character, which would read as a second key (2026-11-23). The key
  column grows with the table, 28 % of it between 88 and 150 units (70
  below a 380-unit table).
- An action named alone (the conflict tip's list, the capture line) is
  composed from the tree like a toggle toast (`ui::targetTitle`): the
  feature for its toggle key, "Feature > option" for a keyed option or a
  row's own key, "Feature > child" for a child action. Toggle keys, keyed
  options and rows' keys have no name of their own in the translations.
- The mark and note that a lone mouse button is also the game's attack,
  use or pick block show only for actions that work in play; on an item
  screen that button is a slot's.

### Conflict display

- (Decided 2026-09-25, [demos/hotkey-conflicts.html](demos/hotkey-conflicts.html))
  Every key cell (Hotkeys and feature rows) draws related bindings with
  warning caps (DESIGN). No text badge beside the keys (it looked like
  another key cap). The tip lists every related binding grouped as same key /
  starts with this key / longer chords containing it / shorter chords inside
  it / same keys in another order, plus "fires on release" when that
  applies; overflow ends in "N more". Each listed binding is followed, in
  faint text, by where the two meet ("On item screens", L-372), and its
  caps are filled under "same key", outlined under the others; the tip
  widens so names and places fit on one line where the screen allows. Keyboard selection shows the same tip
  (keyboard users are not told to use the mouse); moving the mouse returns
  to hover. The footer keeps the description and, for a binding on the
  game's click or keys, that note.
- (Decided 2026-10-06, L-97) Colliding settings: when one option's value
  defeats another (a fetch slot equal to Fake offhand's target slot), every
  row involved draws its stepper frame and value in the warning color, and
  selecting one shows the reason in the warning color in the footer.
- (Decided 2026-11-01, L-293 follow-up) A stepper value cut with "..." shows
  whole in a tip right under the stepper (above when there is no room), on
  hover and for the keyboard-selected row; a value that fits shows no tip.
  Chosen over a footer line because the tip is where the eye already is.

## Code

- `src/client/input/Binding.h` (actions, defaults, matching kind; `Target`, an
  action or a row's option, and `Slots`, the bound row keys after the
  actions),
  `src/client/input/ToggleAction.h`, `src/client/input/Actions.cpp`,
  `src/client/input/CustomInput.cpp` (queues actions to the client thread).
- `src/client/ui/SettingsRows.h`, `src/client/settings/Options.h`,
  `src/client/settings/SettingsStore.cpp` (`orderedBindings`).

## Limits

- Coverage of binding edits and remapped keys: [VALIDATION.md](VALIDATION.md)
  row "Settings screen, search, layout B (L-50, L-52, L-81)".
