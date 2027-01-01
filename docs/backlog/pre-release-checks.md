# Pre-release checks

The [Release policy](../BACKLOG.md#release-policy-decided-2026-09-28) requires a smoke
check of the actual release build: load, settings and changed features.
The next release's gates are the first section; the rest are known gaps,
and a full regression and every server case are not release gates. [VALIDATION.md](../VALIDATION.md) owns
current per-feature coverage; VALIDATION-LOG.md owns build/hash evidence.
Do not infer game success from a build or unit-test result.

## For the next release

Not decided yet (BACKLOG "Current execution order" 9).

- The release notes say that a hosted world lets guests with Lamium see into
  its containers, and how to stop it (`/lamium containers see off`); that a
  dedicated server needs Lamium Server, and where to get it.
- The first release with a `.mcmod`: the draft carries three assets, and the
  file imports into an instance without Lamium and loads (LeviLauncher 1.1.0,
  the current 1.2.0 beta if convenient). Try it in an instance whose data may
  be lost ([DISTRIBUTION.md](../DISTRIBUTION.md#distribution-channels)).

Only what the release needs and can be brought about locally is checked in
game before a release (maintainer 2026-11-27); servers, Realms, a second
account and unverified game builds stay follow-up coverage below.

Left from 0.12.0 (published 2026-12-22): the published ZIP itself, and
levimc.org and LeviLauncher offering it.
Left from 0.11.0 (published 2026-12-10): the published ZIP itself, and
levimc.org and LeviLauncher offering it.
Left from 0.10.4 (published 2026-12-04): the published ZIP itself, and
levimc.org and LeviLauncher offering it.
Left from 0.10.3 (published 2026-12-03): the published ZIP itself, and
levimc.org and LeviLauncher offering it.
Left from 0.10.2 (published 2026-12-01): the published ZIP itself, and
levimc.org and LeviLauncher offering it.
Left from 0.10.1 and 0.10.0 (published 2026-11-30): the levimc.org page
(DISTRIBUTION.md); 0.10.1's ZIP was offered, installed and loaded by
LeviLauncher on 2026-12-01, 0.10.0's ZIP was not looked at.
Left from 0.9.0 (published 2026-11-27) and 0.8.0 (2026-11-23): the same.

## Follow-up coverage (not release gates)

What follows lists cases not seen in earlier work; it does not hold a
release. Look at an entry when its feature misbehaves or is changed.

### Since 0.12.0

- Placement assist ([L-503](done/L-503.md)): vines and lichens started with
  some of the ghost's faces; on a server, finishing a repeater's delay while
  sneaking and walking (pull-backs).
- Look into containers (L-501; an own world and a local dedicated server seen
  in Japanese 2026-12-23, `073a9c08`), not seen: a guest in a hosted world, two
  players at once, the window's line for loot not made yet, a large chest
  across a chunk border at the edge of the loaded area.

### Left from 0.12.0

- Breaking and placement restrictions (L-15; seen through `f7340f1d`
  2026-12-21 in Japanese, the rows in English on `19c0fd7d`; basic cases on
  a server 2026-12-22), not seen: servers beyond that, Chinese.
- Game HUD settings link (L-488; the idle panel's footer link with nothing
  selected, with Game HUD off, the way back and a short screen seen in
  Japanese 2026-12-18, `d1a76ffd`), not seen: the other languages, Pocket UI
  and other GUI scales, servers.
- Beacon range key (L-173; the aimed and the nearest beacon, the second
  press, Shape rendering off seen in Japanese 2026-12-16, `7db016d4`,
  `e1ca4c39`; a hidden shape shown again and a changed level 2026-12-22,
  `19c0fd7d`), not seen: the other languages, servers.
- Ender Dragon part hitboxes (L-30; the eight boxes following it smoothly
  in flight seen 2026-12-16, `ca37463a`; perching and the edge of the hitbox
  distance 2026-12-22, `19c0fd7d`), not seen: servers.
- Screens' small differences (L-418; names saved as typed, the one-press
  Remove, the switch labels and Sort's feature-off toast seen in Japanese
  2026-12-16, `7db016d4`, `303ac08f`; Add waypoint, the minimap's enlarge key
  and the elytra key with their feature off and Fake offhand's silent right
  click 2026-12-22, `19c0fd7d`), not seen: Mass craft's held key with its
  feature off, the labels in the other languages, the
  failed-save report, the idle-panel click capture.
- Teleport and Move to feet (L-484, L-485; the screens staying open, the
  message, the panel's two rows and FreeCamera's feet seen in Japanese
  2026-12-16, `7db016d4`; the second press that confirms Move to feet on all
  three screens and a narrow window 2026-12-22, `19c0fd7d`), not seen:
  Chinese, docked widths, servers.
- Waypoint light beam in Vibrant Visuals (L-483): sometimes turns stronger or
  fainter all at once (seen 2026-12-22, `19c0fd7d`; minor, cause not known).

### Left from 0.11.0

- Icon-only status effects HUD (L-481; the content choices, compact icons,
  flashing, warning switch, beacon and infinite effects checked locally
  2026-12-12, `4117109d`; the flash with animations off on `e008b942`),
  not seen: servers, Pocket UI, other GUI scales and languages.
- Borrowed effect icons (L-482; Saturation's drumstick, Instant Health's
  heart and Instant Damage's outline at one unit per pixel seen locally
  2026-12-12, `567c19ef`), not seen: other GUI scales, resource packs.
- The panels' opacity (L-470; the editor's slider, its reset and the row's
  removal seen 2026-12-10, `841a43cd`; the link's name `9f60a7ba`), not
  seen: the Items category's reset putting the opacity back to 50 %.
- The panel editor's switched-off pages (L-478; the wrapped lines, the
  drop beside an off page, the Favorites chip's press and the way back
  seen 2026-12-10, `4dcda983`; the chips were replaced by L-479's line),
  not seen: the line between two panels with an off page between them.
- The panel editor's own panel, tidied (L-479; the short lines, the off
  line with its button and the way back, the tray's line while a panel is
  held, the drop without the chip's flash, the groups set apart seen
  2026-12-10, `68a0ec7b` to `0d33039b`), not seen: Recipes off (two names
  on the off line, Recipes' heading as the landing row), the wide window,
  the other languages.
- The key help button (L-477; the press and Esc back on the inventory and
  a chest, the recipe book closed, an item on the cursor, an open window
  seen 2026-12-10, `9f60a7ba`), not seen: a server, a "make" or a mass
  craft running when the press lands, the other ways out of the settings
  opened over a container (the world map, the HUD layout editor, the
  tools' views).
- Row order (L-474; the orders and the keys under their row seen
  2026-12-09, `daf44ae2`), not seen: a conflict tip names a held key whole
  ("Waypoints > Flip the world display while held").
- Row keys (L-472; binding, toasts, conflicts, Hotkeys and restart seen
  2026-12-09): Hotkeys' "Reset all keys" removes a row's key; Item
  transfer's gesture rows and the number rows offer no key; a key on Night
  vision's "Even brightness" changes the light at once (not told from the
  code).
- Badges (L-465, the map features' badges seen gone on `1a91038e`): Minimap, Map
  marks, Radar, Waypoints, World map, Inventory transfer and Enchantment order
  show no purple Experimental badge in the settings; the
  nine that keep it still do (Recipes, Schematics ...); no feature's
  switch changed on a fresh settings file.
- Number rows (L-469, looked through as a whole on `1a91038e`): Auto
  attack's "Periodic interval" is a slider whose whole value shows (its
  track is short in Japanese: is it usable?), drags over 1 to 20, by 5 to
  100, by 100 to 1200, and keeps a typed 37 (`+`
  then gives 40); a click on a value types in a box at the row's right
  end; Waypoints' "Show up to" ends in "Unlimited" at the right and an
  old file's 0 arrives there; "Remove temporary ones within" says "Never"
  at the left; Fake offhand's "Target slot" says "Hotbar 9"; a settings
  file loses `placementMode` on the next save.
- Held keys (L-471, looked through as a whole on `1a91038e`): a settings
  file saved with "Show in the world" at Always arrives on, at the other
  two values off; the key bound before to that row now sits on the
  row "Flip while held" under it and hides the markers while the switch is
  on, shows them while it is off; Radar's "Swap while held" does what the
  row's key did.
- Settings rows (L-468, looked through as a whole on `1a91038e`): Tool
  switch's "Fetch into" dims while "Fetch from inventory" is off and its
  footer names that row; Info HUD's "Name display" stays lit while
  Dimension or Biome is on; Minimap lists the map's text rows and dims them
  with its switch; "Hide the minimap while open" is under Debug view; "Sort
  now", "Swap now" and "Fake offhand activation" are the last rows of
  their features; Game HUD's parts read chat, paper doll, scoreboard, boss
  bars.
- Settings help (L-467, looked through as a whole on `1a91038e`): in Japanese,
  the footer under Debug view's "Row name style", Target info's "Health"
  and Sneak placement's "Method" shows the row's own help and fits its two
  lines; Game HUD's "Chat" help says 移動 and ゲームのまま; Auto attack's
  mode help reads in です・ます with ティック.
- Settings names (L-466, looked through as a whole on `1a91038e`): the
  renamed rows read right in Japanese and in one Chinese (Game HUD and
  its values, Used slots HUD, Death layout restore, the Map marks rows,
  Zoom's Smoothness, the distance rows); the Info HUD's day line reads
  日数と時刻: N日目 HH:MM and has 时间: in Chinese; the Auto attack click
  row shows "Clicks per tick".
- One box for a bundle's contents (L-448, passed on `0617ed70`,
  `767f7540` and `9a4a9bad` for choosing, taking out, the order and the
  look against the game's panel): a full bundle (the full bar and its
  text), an empty one with "Show empty ones" on, and choosing with a
  controller or by touch.
- Shulker box contents in the tooltip (L-463, passed on `1d2c9597`,
  `86526a5a` and `767f7540` for the grid, its step with the frame, empty
  boxes and a screen edge): a box name the game wraps gets no grid over
  the text (the anvil's longest name did not wrap; a name from a command
  or another source may).
- World map area image (L-462, passed on `a0ba2a32` to `86526a5a` for the
  rectangle, its plate and Save button, saves, Open folder and quitting
  mid-save): over the limit the plate warns and its button is greyed
  (record a span of about 8-10k blocks, e.g. an elytra flight, so the map
  zooms out to 1/32, then Shift + drag across more than 8192 x 8192
  blocks).
- Smooth camera (L-435, passed on `66938118` for turning, flight, both
  Zoom smoothness rows and the body's view): turning in Freelook, servers.
- Paper doll always shown (L-447, passed on `ace0b807`): other languages,
  Pocket UI, servers.
- Entity highlight (L-449, passed through `b4b08a8c`; the review's name
  toast and zh-TW wording after it): the aim key's toast naming the type
  on a named mob or another player, the End, Pocket UI.

### Left from 0.10.4

- Recipes: an add-on whose creative entries share one id (L-363's few
  tags path is tests only), and how the game writes a string tag's SNBT.
- Night vision (L-444): a mod asking for the effect by itself, servers;
  Vibrant Visuals and ray tracing outside a local Overworld.

### Left from 0.10.3

- Direction keys right after an item screen closes (passed on `23082faf`
  for W with Plan on): A with Recipes on.
- The plain wheel over a bundle left to the game (passed on `1a985049`):
  an empty bundle, Ctrl + wheel over a bundle.
- The recipe worker's crash fix was seen with one behavior pack (8Crafter's
  Server Utilities BP, `37488b34`); the review of `v0.10.2..7c5e5976` did
  not read the two research probes (L-299, L-442), which a default build
  does not compile.

### Left from 0.10.0

- Enchantment Order (L-443, passed on `995d7e75` for the plan's cell, a plan
  kept on reopening and a finished plan giving way): a row or the goal
  changed midway and an item joined in another order plan again from the
  item's state; armor worn and the off hand count as at hand; another item
  of the kind is not the plan's; a kind's plan takes an item of its kind put
  in the slot; the view over the anvil says "(in the anvil)"; "(not at
  hand)" in the warning colour.
- Enchantment Order (L-419): the one-line detail's hover split (perhaps
  only beside the anvil), Esc clearing the book-limit warning, a press just
  after the anvil closes, a plain held book joined with a wanted one.
- Placement assist (L-265, L-437, L-438): furnaces, grass-block ghosts
  over water, a barrel ghost saved open; one candle of three carried, a
  later press adding the rest; snow layers and sea pickles; a dedicated
  server.
- Sneak placement (`cd1d5aa4`): armor stands, boats, minecarts and end
  crystals as placing items (a painting seen).
- A placed schematic saved over with a smaller area (L-439; a larger one
  seen).
- Mouse bindings while typing (L-415): a count field and the level beside
  the anvil (the item list's search seen).
- Schematic ghosts (L-426, L-186; 2026-11-30), not seen: the block-change
  listener on a server (hashing covers what is not told); Lamium disabled
  from LeviLauncher and the game started again; a 32-block cube whose
  opaque faces pass the 120000-vertex limit; a resource pack reload with
  joined meshes; rain and name tags behind a translucent ghost. Seen once
  and left: a change not told of right after the render distance was
  lowered (found by hashing, the old pace for a minute).

### Left from 0.9.0

- Not seen on a server: taking items out in creative (L-360), radar faces
  (L-330), Target info's row keys and Sneak placement's "Send only" door
  fix (L-410).

### Left from 0.8.0

- Accepted for 0.8.0 as not checkable here: a Realm and a friend's world
  (a second account), a key the game calls "ButtonNNN", add-on items, an
  unverified game build, a real server's latency or refusals (a refused
  take in "make" or Mass craft, L-390 1-7); an unreadable `servers.json`
  (can be brought about by breaking the file, rare).
- Craft runs on one planner (L-388, `f7fd1d78`): seen in a local world;
  on a server not seen: a plan's step given back, crafting onto the pointer
  showing a moment later and its Shift take fall-back.
- Taking items out in creative (L-360): seen in a local world, the refresh
  path and the low window's key hints on `6632e781`; not seen: a server.
- Not seen when their items closed: tracing "any" with a picked log kind and
  gather from a breakdown step (L-386); Enchantment order's heldUnknown
  line (an item whose anvil cost is not 2^n - 1, L-170).

### Left from 0.7.0

The tag (VALIDATION-LOG 2026-11-16; release published the same day): the
published ZIP in game and the listings (LIP registry, Bedrinth,
LeviLauncher) are not checked. The smoke used the commit's CI package
(`b9d35a5f`). What follows was written before the release; what it calls
not seen was still not seen in 0.7.0.

- Night work of 2026-11-17 (VALIDATION-LOG, `7ddc0df7`): the other lit
  pairs and the inverted daylight detector (L-352); a toast held while the
  settings are open, such as the death layout restore's (L-339); a friend's
  world's shapes and deleting a local world's data, which now deletes its
  shapes (L-356); the old minimap text size conversion and the schematic
  HUD, durability, status effects and player list with standard-size text
  (L-357); servers for all of them.

- L-327: the "restore ended" toast was confirmed on `786424c4`; the help
  text naming 32 blocks was not looked at.
- L-323 boss bar placement: Pocket UI (touch padding above the bars), other
  GUI scales and servers are not checked; nor are names whole at 95 %, 105 %
  and 150 %, still centered over their bars.
- L-334 showing and hiding HUD elements: switching a Lamium element from the
  editor's tag switch was not itemized; a settings file from before with Hide
  boss bars on is covered by unit tests only; Pocket UI, other GUI scales and
  servers are not checked.
- Fixes from the 2026-11-14 code review (`d4e36406`..`5359af0c`): four passed
  in game on `5359af0c` (VALIDATION-LOG 2026-11-14: category reset of the
  game parts' placement, faded icons and counts, Map size 50, the schematic
  menu click). Not looked at: an older file's death point with a full waypoint list; a hidden chat,
  scoreboard or boss bar under a clipping panel (needs a resource pack whose
  HUD clips them). The Status element's switch hiding the block restriction
  lines passed on `5fa24a6b` (VALIDATION-LOG 2026-11-14).
- Four decisions of 2026-11-14 (L-338) passed in game on `e92d2398`
  (VALIDATION-LOG 2026-11-14): Toggle toasts' switch, Esc returning to where
  a page was opened from, the anvil setting, Item details unchanged. Not looked at: Item details on an unverified game
  version (cannot be brought about on the verified one).
- The death layout's time limit (L-338): the end after 5 minutes and the
  pause while away and the count over a rejoin passed on `5c8ddb07`.
- Durability HUD's glint on enchanted items passed on `fc83b806`
  (VALIDATION-LOG 2026-11-14), also faint on a hidden element.
- Durability HUD and Inventory HUD draw an item with the frame a slot would
  use: the crossbow's states passed on `df963770`, and a second crossbow
  in the inventory keeping its look while the held one is drawn on
  `761b612e` (VALIDATION-LOG 2026-11-14); a compass's needle, a recovery
  compass and a clock's time on `bf9585e6`'s build (VALIDATION-LOG
  2026-11-17). Not looked at: a bow's pull, a lodestone compass.
- Server data names (L-343): a server joined before the change still shows
  its map and waypoints, the log names the key and `config/servers.json`
  is written (passed, VALIDATION-LOG 2026-11-14). Not
  checked: a friend's world keeping its data over a rejoin (none was
  available).
- Saved data page (L-343 part 3): the list, switching at once and back,
  the choice over a rejoin, the first map unchanged after exploring under
  another data, Delete and none for the data in use, and the data of
  servers and local worlds joined before all passed (VALIDATION-LOG
  2026-11-14), and so did the Open button and child rows, the any-port
  switch releasing other ports with one port given other data afterwards,
  the marks naming the reason and same-named rows told apart (`16330f1f`).
  The notice of fuller data passed on `f5f0dc78` and `9b709e81`
  (VALIDATION-LOG 2026-11-14): the Waypoints screen, the Schematics
  screen's Placements, Verify and Materials tabs and the world map, whole
  words and all three buttons, "Do not show again" over a rejoin. Not
  looked at: docked panels. The map picture on the Saved data page passed
  on `5970a399`, and on `03c2248d` the page staying open when the window
  loses focus, the "Used by" lines, the any-port switch as reworked, rows
  named by their own data and the data in use listed (VALIDATION-LOG
  2026-11-14). The notice in docked panels passed too. Left for when one
  is available (maintainer 2026-11-14): a friend's world keeping its data
  over a rejoin; a Realm.
- Realm ids and worlds behind one key (L-358, L-365, L-343): servers,
  friends' worlds and every world question answer passed on a local BDS
  (VALIDATION-LOG 2026-11-19). A Realm and a server whose port changes
  between visits cannot be checked by the maintainer: left to user
  reports.
- Work of 2026-11-15 and 16 passed in game (VALIDATION-LOG 2026-11-15/16):
  Game HUD's position and days played switches (L-348), the
  minimap's Text size and Nether view rows and the Map size row's removal
  (L-337, L-317), Zoom's Reset on release (L-325), Durability HUD's Main
  hand and Contents switches (L-336), English Search for enchanted books
  (L-344), list selection panes and Ctrl + click map marks (L-190), the
  hidden HUD elements' hatching. Not seen: add-on map colors (L-324), the
  L-339 fixes, L-319's small fixes, other Contents popovers than
  Durability's, sliders' typed value box, a hidden element larger than the
  four HUDs.
- Schematic check ignores (L-183): old schematic files whose state names
  differ from the game's (a rule made in advance may only apply once the
  item differs); servers.
- Shared scroll bar drag (DESIGN "Scrollbars"): the panels beside the anvil
  (no tried item overflowed them) and a long Saved data list.
- Block highlight lost its Experimental badge (2026-11-16): the row and the
  help text without it passed on `c32b623b` (VALIDATION-LOG 2026-11-16);
  its open cases are in VALIDATION.md.
- Changed since 0.6.0 with open cases listed in VALIDATION.md or their
  items: Enchantment order (L-170: Survival, the 40-level refusal, an unbound
  key, servers), Item details (L-319), death waypoints (L-328, L-332), shared
  toasts, Fake offhand's own key (L-322), Connected textures panes (L-331),
  and the features that lost the Experimental badge.
- Fixes from the 2026-11-16 pre-release review (from `b8cd9142`): the
  shared input paths and the directly opened pages passed on `cd5dce83`
  (VALIDATION-LOG 2026-11-16). Still to see:
  - Rows and columns off the scroll bar: the settings table, Waypoints,
    Shapes, Schematics (Files, Placed) and Game language passed on
    `4c06ac92`, the world map list and calculator cards on `b8beb187`.
    The tighter press zone and gutter passed on `5c8ddb07`. Not seen: the Check item buttons; Block highlight, Saved data, Enchantment
    order and the HUD layout contents popover with a bar.
  - Schematics: an untouched Layer field keeps All layers, and a number
    typed then Esc returns to it; an armed Delete after "Use this data";
    Ignore looked place right after selecting another placement; a rule
    covering more than 2000 cells leaves the wrong blocks listed; a rule
    on signs or note blocks clears their marks after one pass, without a
    hitch walking by; the list's tooltip.
  - Game HUD: Alt+Tab with chat, scoreboard and boss bars placed or hidden
    moves nothing; hidden position and days lines over a settings change.
  - Inventory: Fake offhand's own key held while scrolling to another
    slot; a finished enchantment plan after Change; an enchanted book
    without enchantments as the planned item; Tool switch, Auto elytra and
    the player list after leaving and joining a world again.
  - Map and saved data: the world map's right edge after closing a long
    waypoint list; a click where "Use this data" was right after the
    terrain panel opens; deleting data right after switching away from
    it; a docked Waypoints or Schematics panel at about 270 units of
    height with the notice of fuller data (the editor stays, no notice).
  - Tooltips, with an add-on item only: a section sign or a very long name
    in an ID or a tag.
  - Only on an unverified game build (`--unverified_game=y`): the paused
    notice names Item details for its lines and the work penalty, English
    Search for enchanted books, and the minimap or the world map for
    add-on block colors, each only while switched on, and never
    Enchantment order unless its anvil list is on; Creative search does
    not find enchanted books by enchantment name; Saved data's Delete is
    grey and says why.

### Left from 0.6.0

The tag (VALIDATION-LOG 2026-11-12; release published the same day): the published ZIP, copied by hand,
loads and passed a short smoke; Bedrinth and LeviLauncher list 0.6.0
(VALIDATION-LOG 2026-11-12). An install through LeviLauncher or LIP is not checked.

Passed on `bb1cc4be` (VALIDATION-LOG): load, settings, Block highlight (L-320),
the HUD layout editor (L-321), Tool switch's drop priority (L-318), a clean
exit on LeviLamina 26.60.4. Not checked: a settings file from 0.5.1 with only
Chat position on, which the release notes describe from the code; a label
with a zero-wide character aligned right or centered. Other open gaps are in
VALIDATION.md and the table below.

### Left from 0.5.1

The tag (VALIDATION-LOG 2026-11-07): the published ZIP loads through LeviLauncher, and
the LIP registry, Bedrinth and LeviLauncher offer it. The smoke used the commit's CI
package, not this ZIP.

Passed on `406707d4` (VALIDATION-LOG): L-308, L-311 and L-313's map key, Record switch
and settings row. Their server cases are not covered.

From 2026-11-06 (VALIDATION-LOG):

- Book paste (L-259) and the minimum LeviLamina 26.60.3 shipped in 0.5.1. Worth a look:
  a server, a replaced selection, the 50-page refusal's toast.
- Target distance (L-308): frame times are not measured. The worst case is FreeCamera
  at the full range, looking where nothing is hit.
- L-307's bad-zlib and size-limit paths through the
  real inflater stay unchecked.

Left from the 0.5.0 tag (L-305, VALIDATION-LOG 2026-11-04):

- The published ZIP loads through LeviLauncher on a fresh instance with LeviLamina
  installed first, and LIP offers it there (the manifest's range changed).

Left from the move to `lip.toml` (first released in 0.10.1):

- In LeviLauncher on LeviLamina 26.60.8 or later: a fresh install of that
  version; and the levimc.org page shows it with its description. (The
  update from `Lamium#client@0.9.0` on 26.60.12, settings kept, was seen
  2026-12-01.)

Carried from 0.4.0:

- Schematic check of block entity data (L-303): a smoke of the release
  build (a changed sign or note block is a wrong state with a yellow mark;
  "Ignore block entities" clears it). Unchecked so far: "Ignore sign text"
  on its own; banners, beds and pot sherds changed by hand; a lectern page
  turned by another player; scan time with many block entities; servers.

Left from the 0.4.0 tag (VALIDATION-LOG 2026-11-01):

- Listings (L-196): the levimc.org and LeviLauncher pages show `lip.toml`'s
  description with both the LeviMC and the Minecraft notices.

### Gaps carried from released builds

These are follow-up coverage, not unfinished implementations or release
gates for versions already published. Full old release/smoke/regression
checkpoints are retained in BACKLOG-DONE.md, under "Archived release and
validation checkpoints" (snapshot 2026-10-20).

| Area | Remaining targeted checks |
|---|---|
| Maps, L-205/L-206/L-210/L-211/L-215/L-225/L-226/L-228 | Frame times with recording off/on at 32/64/96 chunks and minimap off/on; nearby edits and movement during a wide pass; cave/Nether frame times and per-band coverage if the footprint difference recurs; broader servers. Only client-received terrain can be recorded. |
| LMR2 regions, L-216 | Older-build fill-only merges, refusal without overwrite, damaged-file recovery, 10 s failed-save retry, measured frame times, broader servers; a focused live check of the review follow-ups (save batching, legacy warnings, cave provisional tint). |
| Map storage on servers, L-241 (c) | A server without map storage keeps its map while moving far and back, and the temporary folder is gone after leaving. |
| FreeCamera, L-207/L-213/L-214 | Frame times per underground-hold choice, servers, broader graphics/resource/lifecycle cases. The sky-only view past the loaded edge is a known issue (L-227). |
| Connected textures corners, L-208 | Resource packs, live resource reload, servers. |
| Target/HUD/settings, L-217 to L-224 | Remaining language, size, input and server gaps in VALIDATION.md. |
| Item Transfer, L-169 | Held-stack/drop gestures passed the local chest checklist; try inventory and slot-role screens, servers and a rebound drop key. Full gesture/screen matrix, cursor/hotbar/keep-one/re-entry/saved-switch cases, controlled rejection/timeouts, world/dimension interruption, unverified-game fallback and packs remain. See ITEM-TRANSFER.md. |
| Shared capability migration, L-198 to L-202 | Server/server-pack smoke. A separately requested forced-unverified build should check vanilla fallback and matching UI/notices while independent paths work. Injected hook/cleanup failures and partial-loss/restart UI remain unverified in game. |
| Settings/help and map layers, L-197/L-146 | Broader sizes, languages and editing states; narrow-window two-row map bar. Use current DESIGN and VALIDATION, not superseded footer-expansion checkpoints. |
| HUD layout editor rework, L-321 | Each element at 50 % and 200 % (text, icons, minimap), the toolbar's Reset and shadow button, saved 75-150 % layouts, Pocket UI, other GUI scales, text fit in other languages. |
| Game HUD as one feature, L-321 | A settings file with only Chat position on or off, fresh settings, the keys and their toasts, paused notices, other languages. |
| Scoreboard position and scale, chat scale, L-321 | Names, scores and title whole at 95 %, 105 % and 150 %, in English and in Japanese or Chinese, and as before at 100 %; Pocket UI, other GUI scales, long lists, servers and their custom sidebars; chat at 200 %, fading and many messages at a scale. |
| Paper doll position, L-309 | Pocket UI (the game's place there is 15, 25, Lamium's default the desktop 15, 15), other GUI scales, servers, the doll hidden under the Info HUD at its placed box. Known limit: overlapping another element it may not be shown or is not drawn behind it. |
| Chat position, L-174/L-203 | Fresh settings, GUI scales/Pocket UI, packs, world/dimension/focus and servers beyond the recorded local checks. See CHAT-POSITION.md. |
| Edge guard, L-162 | Longer play, other servers, slippery blocks; correction that already puts feet off support remains a limit. Preserve environment/build/log if a fall recurs. |
| Repeated trading, L-166 part 1 | Real RTT/loss and other servers, price changes, forced exit with a pending response, timeout/dimension cancellation isolated from earlier stops; controlled MC_SERVER delays do not establish network behavior. |
| Effects/ammo HUD, L-147/L-150 | Beacon effects, server updates/counts, Pocket UI, layout sample, F1/inventory interplay. |
| In-world language/server packs, L-167 | English Search and schematic ghosts after a change, broader servers/packs, rapid switching/hang risk and the 5 s interval (L-310). Cosmetic BDS evidence does not establish all pack types. See LANGUAGE.md. |
| Camera and visual effects | FreeCamera world-exit/death/controller/body-view and hold-input cases, speed restart persistence; Hide effects restart/keys/master, ambient layers, packs, graphics modes and lifecycle. Detailed coverage is in VALIDATION.md, CAMERA.md and VISUAL-EFFECTS.md. |
| Schematic ghost pick in creative, L-263 | A block not carried is given into the hotbar (empty selected slot, another empty slot, full hotbar), unlisted items (water, lava, structure block) do nothing, carried and survival picks unchanged; also on a server. |
| Recipes window and panels, L-382 | The bottom row with a panel arranged below the game's window, on a narrow screen and in Pocket UI; the store button beside other containers' close buttons (barrel, shulker box, ender chest) and at other GUI scales. |
| Map names, minimap size and text defaults, L-457 | Seen at 1080p on a saved layout (2026-12-07). Players' names in white on a plate on both maps, a new install (288 px, 96 blocks, standard text), an untouched older file taking the new defaults, other GUI scales and resolutions remain. |
| Map faces and rims on whole GUI units, L-456 | Seen at 1080p, UI zoom 75 % and 100 %. Other resolutions, GUI scales 5 and 6, and marks low on the screen remain. |
| Custom dimensions, L-445 | Placements, waypoints, the world map and caves seen with the test pack (2026-12-06). Holobuild, a server, Night vision in a custom dimension and the redesigned top bar remain. |
| TPS and MSPT, L-505 | On a dedicated server with Lamium Server: the lines, "No answer" when it stops answering, `/lamium performance see` for operators and off. |
| Shared waypoints, L-502 | On a dedicated server with two players: what one shares, changes, deletes and puts back reaches the other at once; `/lamium waypoints see`, `change` and `forget` for operators and off; a shared temporary one, hidden only for the player who arrived and gone for both after a day; the list after a server restart. |
| Shared shapes, L-507 | On a dedicated server with two players: what one shares, changes, deletes and puts back reaches the other at once; `/lamium shapes see`, `change` and `forget` for operators and off; a shared shape too large to draw beside one's own; the list after a server restart. |
| Shared schematics, L-506 | On a dedicated server with two players: what one shares arrives with its file and shows at once; moving with the lock off, deleting and putting back reach the other; two sharing at once; `/lamium schematics see`, `change` and `forget` for operators and off; the list and files after a server restart; a slow or distant line. |
| Shared map, L-508 | Alone: shared land on the minimap and in a saved image where one's own record has nothing. On a dedicated server with two players: what one records shows on the other's world map and minimap while it is open, with the name and age; `/lamium map see` and `change` for operators and off; removing what one shared. |
| Shulker box bar, L-514 | Seen at GUI scale 3. The item over the bar at other GUI scales (its size steps with the screen pixels) and at other Inventory HUD sizes. |
| Distribution listings | 0.1.4–0.1.8 registry pickup is recorded; LeviLauncher 0.2.0 was seen; 0.5.1 is offered by the LIP registry, Bedrinth and LeviLauncher (VALIDATION-LOG 2026-11-07). Verify the version being released using DISTRIBUTION.md rather than reopening old release gates. |
