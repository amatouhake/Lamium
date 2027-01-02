# HUD

Current contract, rewritten 2026-11-14; earlier records: `git show 10d58d01:docs/HUD.md`.

Everything Lamium shows during play is a **HUD element**, placed and styled
the same way in the HUD layout editor. Menus are polished; the HUD is
minimal; debug views may be dense. Mockups:
[demos/hud-editor.html](demos/hud-editor.html),
[demos/hud-layout-v2.html](demos/hud-layout-v2.html),
[demos/hud-hide-v2.html](demos/hud-hide-v2.html); where a mockup and this
text differ, this text wins.

Elements: **Info lines**, **Target**, **Status**, **Toast**, **Zoom magnification**, **Durability**, **Minimap**,
**Schematic HUD**, **Player list**, **Inventory**, **Used slots HUD**, **Offhand slot**, **Status effects** and **Look into
containers** ([SERVER.md](SERVER.md)) are Lamium's; **Chat**, **Paper doll**, **Scoreboard** and **Boss bars** are the game's
own parts, in the editor only while Game HUD places them. Feature documents describe the contents of the latter elements.
The **Debug** panel is fixed to the screen edges and is not an element.

## Placement (every element)

- Stored as an anchor (9 presets) plus an offset in GUI units, but the user
  never picks an anchor. Where an element is dropped decides it: on each
  axis the nearer screen edge gives the anchor, so the element grows away
  from that edge (info lines placed bottom-left grow upward); it is centered
  on an axis only when its gaps to both edges are within a sixth of the screen of each other.
- Elements can sit flush against the screen edge. Dragging snaps at the
  edge, at a 4-unit inset from it and to the center lines, never to other
  elements. Defaults and the 3x3 "snap to" buttons use the inset. Why: flush
  must be possible, but a small gap reads better and aligns layouts easily.
- With Alt held, a drag or an arrow takes an element past the screen edge
  and nothing snaps; 8 units of it stay on the screen, so it can be grabbed
  back (L-384). Alt pressed once during a drag holds until the button is
  released, so letting go of Alt first does not pull the element back.
  Scaled larger than the screen, an element (the game's chat too) is still
  placed and runs off the far edge. The game's elements keep no scale range
  of their own; saved offsets are bounded only against nonsense (4096). An offset pointing out past the held edge is kept on any
  screen; an inward one is clamped inside as before, so a smaller window
  still brings elements in. Why: placing past the edge is rare, and flush
  edges must stay easy without a key.
- Look: scale 25-400 % (below 50 % text needs "standard size"), background none / card (per line where offered),
  text shadow. Text color is not a per-element option. The game's own elements take position and scale only.
- Card look: Bedrock popup style, a dark translucent fill with corners
  stepped by one GUI pixel, no border, no accent stripe. One "Background
  opacity" setting (default 60 %) sets every HUD card and line band.
- Two elements start beside something instead: Look into containers beside the crosshair, the Offhand slot (L-522) left of
  the game's hotbar, as tall and on its line wherever the game puts it; scaled there, it grows away from the hotbar, and it
  is not drawn while the game shows no hotbar. A move or a snap makes either an ordinary element; Reset puts it back.
  The slot has the hotbar's look, and its 100 % is the hotbar's size anywhere.

## HUD layout editor

- Entry: the pinned "HUD layout" item in the settings sidebar, an unbound
  "Open HUD layout" action under General, and a "Placement and look" link row
  on each HUD feature that opens the editor with that element selected. The settings list has no placement or look rows of its own.
- The editor shows the live HUD (sample content for empty elements). The
  HUD is hidden while the settings screen is open; the editor shows it on purpose.
- Click selects, drag moves, arrows nudge (Shift: 10; Alt: past the edge,
  shown on the idle panel), Esc deselects then leaves. A click on the
  selected element's place selects the element below it; the selected element
  can be dragged even under another. A dashed guide joins the anchor point and the selected element.
- The selected (or dragged) element is drawn last, on top, with a darker
  ground where it lies on another element; in play the draw order is
  unchanged. Overlap matters only in the editor, so there are no overlap
  warnings, no automatic avoidance and, for now, no element list.
- Selecting an element opens a small toolbar next to it (below, or above
  when there is no room): snap-to 3x3, scale, a "Settings" popover (below), then a divider and Reset.
- A right click on an element selects it and opens the same popover, never another screen (L-523). On a stepper it
  steps down; on other controls and on empty ground it does nothing.
- With nothing selected, the idle panel links "Game HUD settings >" to the
  Game HUD feature's row; Esc and the header button return with nothing selected (L-488).
- Settings (L-523): one list of everything that changes how the element is drawn; what changes how a feature behaves
  (a distance, a key, what it looks for) stays in the settings table. Each row is the settings row's own option with its
  control (same saved field; the settings rows stay): the name on the left, the switch or stepper at the right end, the
  Info lines' arrows before the switch. The last row, "More settings >" (L-487), goes to the element's row in the
  table, and Esc there comes back. An element with nothing to choose (the game's own, Look into containers) has that row alone.
- Its first group, "Appearance", has the element's own looks: the minimap's width, turning and shape; Target's health, armor
  and growth meters; Status effects' content and the warning before one runs out; Durability's look; the Info HUD's
  biome name and date. Then background, text shadow and, for an element with graphics beside its text (minimap, durability,
  status effects, target, schematic HUD, player list), "Standard text size" (L-357): on, its text stays as at 100 %
  whatever the element's scale; off, it follows the scale. Text drawn on graphics (a slot's count) always follows the
  scale; text-only elements keep their scale as their text. It is off unless chosen: new installs, an element's Reset and
  layouts saved without it follow the scale (maintainer 2026-11-30); a new or reset minimap alone starts on (L-457).
- A scale handle follows the box drawn at the scale being tried, so an element whose text keeps its size still grows under the pointer.
- Scale: - and + step 5 %, a click on the value types any whole percent, and
  square handles drag in 5 % steps. The anchor point stays put, so handles
  sit only on the corners away from it: one for a corner anchor, two for an
  edge, four for the center.
- Its second group, "Contents" (L-336), has a switch per thing the element shows. Info lines: every line, switch plus
  up/down, the only list that reorders. Target: icon, ID, states and details, block entity data, position, distance.
  Durability: main hand (on by default, L-349), offhand, armor, elytra, ammo. Inventory and Used slots HUD: the hotbar.
  Offhand slot: the empty frame. Minimap: compass, coordinates, scaled coordinates, chunk coordinates, biome (#80). Player list:
  platform, dimension, distance, members, ping, the line under it. Schematic HUD: check counts, materials.
- The popovers (snap-to, settings) never cover the toolbar. Settings opens under it, beside it where more rows fit, or
  above it, off the element where it can be, and scrolls when there is not enough room. It and the toolbar
  stay put while the element changes its size, unless it grows over them. Why: what was just pressed stays under the pointer.
- With nothing aimed at, the target card's sample has a row for each meter, a state, the position and the distance, so those choices can be seen.
- Resets (decided 2026-11-11): the selected element's Reset applies at once,
  like a binding row's Reset (the Info HUD's also restores its line order);
  "Reset layout" (every element and the info-line order) is destructive: the
  first press arms it in red, the second resets. "Done (Esc)" is a primary (green) button.
  Both sit in a small titled panel (title, one hint line, a legend) above the crosshair,
  shown only while nothing is selected. Only its controls take a click; passive parts let it reach an element behind them.

### Showing, hiding and names (L-334, decided 2026-11-14)

- Every element with a switch can be shown or hidden from the editor. For
  Lamium's elements it is the feature's own switch (Info HUD, Target info,
  Status, toggle toasts, magnification, Durability, minimap, Schematic HUD,
  inventory, used slots, status effects); the player list and look into containers have none (a held
  key). A game part offers it only while Placed or Hidden.
- The switch is the settings screen's switch, joined to the selected
  element's name tag: the name keeps the end at the element's corner and the
  switch takes the end toward the element's middle, only while selected. The
  toolbar keeps clear of the tag and switch. No toolbar switch (toolbars are
  already long).
- Looks:
  - Shown: contents and a frame.
  - Shows by situation (target, automation status, toast, magnification,
    schematic, player list, look into containers, scoreboard, boss bars): contents at half opacity
    and a dashed frame.
  - Hidden: no contents, a dark veil (like a disabled settings row), gray
    diagonal dots, a quieter frame and its name on a darker gray tag;
    contents at 30 % only while selected. It can still be moved and scaled.
  - Pointed at or selected, an element is drawn in full (a hidden one faint)
    and named. Otherwise only a hidden element carries its name: where the
    contents show, they say what the element is.
- The frame's color says who draws the element, its line the state: white
  for Lamium's, light blue (`info`) for the game's own; solid when shown,
  dashed when it shows by situation, over the gray hatching when hidden.
- The idle panel's legend: a dashed swatch "Shown by situation", a hatched
  swatch "Hidden", and below them a light blue swatch "The game's HUD".
- Names carry no state (no "(hidden)": it changed the tag's width). Tags hang
  from the element's anchored side, keep clear of other tags and of elements
  drawn in full, and with no free place outside go inside the element's top
  or bottom edge, then stack further out above or below, never onto another
  tag. A tag near the screen edge is moved onto the screen rather than sent
  to the other corner. No other name lies on the selected element, and the
  pointer over the selected element counts as pointing at it. The toolbar
  opens below a tag that hangs under its element.
- Cost: hidden and situational elements are drawn in the same pass as the
  others with an opacity per element; the dots are bounded per element.

## Contents

- **Info lines**: providers with an id, a label and a value; unavailable
  values say so. Each line has a switch and a place in a user-ordered list.
  Defaults on: exact position, facing, biome, FPS. Names follow the game's
  own position line (L-223): "Position" / 位置 is the whole-number block
  position, as Show Coordinates prints it; "Exact position" / 正確な位置 has
  decimals; the target card's row is "Position" too; Debug view keeps "XYZ"
  and "Block". Default order, also the settings rows' order (L-219):
  position (exact position, position, target block, scaled coordinates,
  chunk, dimension, biome), view (facing, rotation, yaw, pitch), movement
  (speed, horizontal, vertical, sprinting), surroundings (light, weather,
  time, moon, difficulty), FPS, frame interval, TPS and MSPT
  ([SERVER.md](SERVER.md)), ping, real time. A saved order is kept; a line added later goes after its default neighbor.
  The HUD order changes only in the editor's Contents list.
- **Target** (look-at card): icon, name, identifier line, then rows chosen
  by independent settings rows. Settings order (L-396): first what the card
  targets (Range, Up to the render distance, Show schematic information,
  Target water and lava), then what it shows in the card's own order: Icon,
  Identifier, health (hearts / bar / number), armor (icons / bar / number),
  growth (bar / number), States and details (states and mob rows), Block
  entity data (L-395), Position, Distance. A row that shows a part is named
  by the part alone, no "Show". Each row's key toggles its switch, as every
  switch row's key does. The
  element's background decides whether it has a card; there is no separate
  style. When the target changes, the card background eases to its new size
  and place in 0.1 s; the content is always drawn at once.
  - An item frame's contents and a dropped item are drawn from the stack's
    own data, as the detail rows and container previews are (L-393); a
    banner with its saved patterns (L-394).
  - Block entity data (L-300, L-395): every saved field is a row, a field
    inside a compound labelled "Parent > Field"; `id`, the position, the
    two per-actor flags and `BlockEntityVersion` are left out. A text value
    wraps past 120 text units, up to 8 lines, so a long value makes the card
    taller rather than wider; the card never takes more than 60 % of the
    screen. Mobs use their spawn
    egg as icon. Armor uses the vanilla armor-bar
    sprites; the bar mode uses the `armor` palette color. Bedrock exposes no
    armor toughness, so points only.
  - Hearts (L-88, decided 2026-10-02): one full heart is 2 HP and the number
    of heart slots follows the target's maximum health; current health fills
    those slots, half hearts included. Ten per line, top line first, up to
    five lines (100 HP); a target with more shows the bar instead, with the
    exact number beside it as always.
  - One "Range" (2-64 blocks, default 6) for every viewpoint: along the
    body's view normally, along the rendered camera's forward during
    Freelook and FreeCamera (nearest block or entity box, water and lava
    excluded). "Full range" (`targetFullRange`, off; L-308) reaches to the
    render distance instead. Why: one mental model; the game's own reach was not a usable
    distance, and 6 is close to survival reach.
    Distance on the game's own hit is the length of the game's pick ray (its
    start to its hit). Lamium's own rays start at the shared player eye
    (`app/PlayerEye.h`, L-446), never at `getEyePos()`.
  - Schematics (decided 2026-10-15): one card with the ordinary layout, no
    second section or column. "Show schematic information" (on by default);
    off, the card neither picks ghosts nor shows differences. A ghost hit
    before a real block is the target: its icon, name (in the ghost's light
    blue), ID, coordinates and states, plus "Schematic: Not placed yet"; the
    placement name is not shown. A real block that differs from the selected
    placement at that cell gets rows in the check's colors: "Schematic: Wrong
    block / Extra block / Wrong state", then "Should be: <icon> <block>"
    (red; air for an extra block), or one row per differing state, current ->
    expected with the drawn arrow (yellow), in place of that state's ordinary
    row. Schematic rows come first, right under the header.
- **Status**: automation (periodic attack/use, permanent sneak) and
  breaking/placement restriction lines in one element, each with a colored
  marker (accent for automation, warning color for restrictions).
- **Toast**: when a hotkey switches a feature, the feature name with its
  toggle switch for 1.5 s, dimming over the last 0.3 s; default above the
  hotbar (bottom center). One at a time; a new one replaces the old. The
  toggles of one key press (keys bound alike) share one toast: a row and a
  switch each, four rows at most, then a count (L-319). A child switch is
  named "Feature > Child" (ASCII sign: others change the font in English and
  sit low in Japanese) with the settings screen's child label; no toast-only
  names, no `[switch]` marker text. Card background by default, fading with
  the toast. Fires only after the new state is saved. Changes made inside
  the settings screen do not toast. The toggle toasts' switch hides on/off
  notices only; a message saying what an action did (waypoint added,
  schematic saved, restore ended) and a warning show either way.
- **Line height and per-line backgrounds** (L-98): the Info HUD, Status and
  Debug view share one "HUD line height", 9-16 GUI units (default 12). Info,
  Status and the player list add "Per line" to their Background choice; the
  Debug view has the switch "Background per line". Each line gets a band of its
  text width plus 1 unit each side, rows touch, text centered in the band; on
  an element anchored to the right the bands and text line up on the right
  edge. Defaults: Info HUD per line, Status on a card, Debug view per line.
  Debug view keeps its look rows in the settings: a full-screen view, not an element (L-416).
- **Debug** (L-54): a two-column panel modeled on Java's F3 screen, off by
  default, toggled by F3. Not a HUD element: the left column hangs from the
  top-left inset and the right column from the top-right (moved down only as
  far as a long left line beside it needs), both plain with shadow; the
  editor neither shows nor edits it. Left: versions (Minecraft, LeviLamina,
  Lamium), fps/frame/ping, the server's TPS and MSPT, position, block and chunk, facing with yaw/pitch,
  light, biome with difficulty, day/clock/weather/moon, then the look-at
  target. Right: client settings (dimension, render distance, ray tracing
  and Vibrant Visuals, clouds and skies, fullscreen, max frame rate) and
  local PC information (memory, CPU, GPU, display, OS); a line the machine
  cannot provide disappears. It draws independently of Info lines and
  Target. "Row name style" switches line names between the game language
  (default) and Java F3 abbreviations; FPS and Ping read the same in both.
  Two child options (on by default) hide the Info HUD and the Target card
  while Debug is open; a third turns the panel's text shadow off. The game's
  position line and paper doll are always hidden while it is open (no
  setting since L-348), and wherever the Info HUD covers them (L-145).

## Paper doll always shown (L-447)

A default-off switch of its own (unbound key), beside Game HUD
and independent of it: the game's paper doll stays shown the whole time in
play instead of only for a while after sneaking, sprinting, swimming or
flying. Hiding wins: Debug view, the Info HUD over the doll, Game HUD
placement's Hidden and F1. Where the doll is and how large stays Game HUD
placement's.

- The game fades the doll by a time its renderer keeps (`mRenderTime`, 1
  while an action shows it, counted down to 0 in the renderer's update; read
  in game 2026-12-08). The doll's draw hook sets it to 1 before each draw
  (gated); the draw is called every frame whether the doll shows or not.
- Off, the game's count resumes from 1, so the doll fades out as after an
  action. Draw-only: nothing to restore on focus loss or world exit.

## Game HUD (L-321, L-309, L-323, L-334)

What HUD layout places of the game's own HUD is one feature with a saved,
default-off main switch and a row per part (chat, paper doll, scoreboard,
boss bars). Each row is Standard (the game's own), Placed (moved and scaled
by the layout) or Hidden (not drawn), saved as the part switch and a show
value. The chat starts Standard, the other parts Placed, so switching the
feature on moves nothing (L-349). Each part has one unbound key that steps Standard,
Placed, Hidden like Tool switch's drop priority; with the main switch off it
changes the choice only and says so. The boss bars' key is the old Hide boss
bars key. The main switch off leaves every part the game's and keeps the
choices. The hotbar is not part of it.

- Hiding skips the part's draw; the game's layout and state stay. The chat
  hides only the HUD messages; the chat screen stays vanilla.
- Placement and hiding are decided per draw and are the same for every part
  while the window is unfocused: nothing jumps back on Alt+Tab.
- A part left Standard (or every part with the feature off) is not in the
  editor: moving it would change nothing. The feature's "Placement and look"
  link opens the editor at its first part in the editor, or with nothing
  selected.
- The game's look and when a part shows stay vanilla; its elements have no
  look controls.
- **Chat**: starts Standard (L-349): its default place is not the game's,
  so a Placed default would move it the moment the feature is switched on,
  unlike every other part. Choosing Placed puts it at the default place,
  lower left, flush left, bottom 44 units up (decided 2026-11-11). A saved
  chat choice stays as it is. Why not the game's place: the game has no fixed
  chat place (it is the last item of a stack whose height changes with what
  shows), a fixed default would imitate one state and sit on the default
  Info HUD, and the lower left keeps clear of Lamium's HUD and matches Java
  Edition. Details: [CHAT-POSITION.md](CHAT-POSITION.md).
- **Paper doll**: default the game's desktop place and size, so switching it
  on changes nothing until dragged or scaled.
- **Scoreboard**: default the game's place, the middle of the right edge, at
  the game's size. It shows only where a world or server displays an
  objective, so the editor treats it as situational.
- **Boss bars**: default the game's desktop place, top center 2 units down,
  at the game's size. The element is the box the shown bars fill (182 x 20
  per bar, as the game lays them out), so the anchor the drop chose stays
  put as bars come and go: at the top they grow downward, dropped at the
  bottom upward (chosen by the implementer from these rules at the
  maintainer's request). Hidden boss bars stay hidden wherever placed.
  Situational, with sample bars from the game's bar textures.
- **Position line** and **days played line** (L-348): two switches, default
  off, hide the game's own lines ("Show Coordinates", "Show Days Played")
  wherever they are, also on a server whose world turns them on; the world's
  options are not changed. They follow the main switch like the parts, are
  not moved (Info HUD shows the same values anywhere) and are not in the
  editor.
- Settings from before L-334 keep what they showed: boss bars hidden only
  where Hide effects and its boss choice were both on, with the group on for
  the boss bars alone if it was off.

## Related rules

- **Animations** (General): one Lamium-wide setting, "Follow Minecraft"
  (Video > Screen Animations, default), On or Off, for every Lamium UI motion
  (screens, HUD). The Status Effects HUD's expiring-icon flash is excepted:
  in icons-only it is the warning itself rather than decoration, so it follows
  the warning switch even while animations are off (maintainer 2026-12-12).
  World drawings follow their own feature's look (Block highlight: a still
  color stops the rainbow; decided 2026-11-09).
- **General** has three headings: "Settings screen" (its key, animations,
  the Hotkeys and HUD layout openers), "Toggle toasts" (the switch, then the
  toast's layout link) and "HUD text" (line height, background opacity). The
  last two have no key of their own, so their switch, if any, is the first
  row.
- **Esc returns to where a page was opened from** (decided 2026-11-14): a
  tool page opened by its key returns to the game, one opened from the anvil
  to the anvil, one opened from the settings to the settings table. This
  holds for the calculator, the world map, HUD layout, the block highlight
  list, Enchantment order and the tool views opened from the world map
  (L-486); the schematic menu only opens over the game. A page's Back button always goes to the settings table.
- Dedicated actions that open Hotkeys, Shapes or HUD layout do not replace
  the Settings action's remembered page by being opened; manual sidebar
  navigation from a dedicated view does.
- There is no gameplay key-hint overlay; "Open Hotkeys" replaces it.
- A number row of the settings is a slider styled like the Bedrock switch
  (L-469; DESIGN.md "Controls"): green filled track, a light square knob
  with a bottom bevel, the value to the right. Click or drag the track;
  Left/Right step; clicking the value types a number. The Periodic interval
  stops on a list. Numbers on other screens (shape coordinates) keep the
  arrows and number entry.

## Code

- HUD elements draw only in the gameplay HUD view, so a translucent card is
  not composited again by other screens; the settings screen hides the HUD,
  the HUD layout editor shows it.

- `src/client/ui/HudElement.h` (pure): anchor/offset model, drop-to-anchor, snap,
  scale steps (`clampHudScale`), default placements. `HudEditorLayout.h`
  (pure): editor geometry. `HudEditor.cpp/.h`: the editor screen.
  `HudSettings.h` (pure): which settings each element's Settings popover
  lists, where it opens and its row layout, drawn by `drawSettingsPopover`
  (`ListViewWidgets.h`). `HudLines.h` (pure): line height and per-line bands.
  `Toast.h`: toast timing and grouping.
- `src/client/features/information/`: `InfoLines.h` / `InfoHud.cpp` (Info lines),
  `TargetCard.h`, `TargetRows.h`, `TargetPick.h`, `TargetInfo.cpp`,
  `SchematicTarget.h` (Target), `DebugLines.h` / `DebugVanillaHud.cpp`
  (Debug), `ChatPosition.cpp`, `ScoreboardPosition.cpp`,
  `BossBarPosition.cpp` (Game HUD).
- Settings: `Settings.h` `information` and `ui` groups (`targetDistance`,
  `hudBackgroundOpacity`, the Game HUD part switches).

## Tried

- Anchoring to the center when an element lay in the middle third of the
  screen: a tall Info HUD near the top anchored to the middle and moved when
  lines were added or the line height changed.
- Snapping to other elements (mockup): caught too often.
- A name inside a frame's top left: ran into other elements' text. A name on
  a dark plate in the middle: looked out of place, and overlapping frames put
  their plates on each other.
- One corner button whose meaning changed with the selection, for resets:
  every corner holds an element by default.
- Hiding the target card's content while the card eased: blanked the card
  while the view moved.
- Stacked or side-by-side schematic sections in the target card: hard to read.
- Earlier hidden-element looks hid too much or said more for a hidden
  element than for a situational one.

## Limits

- Coverage: [VALIDATION.md "Information and overlays"](VALIDATION.md#information-and-overlays).
- Open work:
  [L-336 HUD layout: choose each element's contents in the editor](backlog/done/L-336.md),
  [L-184 Inspect ghost block data and schematic container contents](backlog/L-184.md).
