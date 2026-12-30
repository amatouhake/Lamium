# Lamium backlog

Work the maintainer has decided to pursue. Ideas are discussed first and
enter this file only once they are to be worked on; each gets the next free
`L-` number, a kind and its open questions. A task with an open user-visible
choice is **Design**, whoever writes it down.

Each task has a **kind**, which decides who should pick it up:

| Kind | Meaning | Who |
|---|---|---|
| **Ready** | Spec is complete; mostly pure logic + tests + small glue | Any agent, including cheap models |
| **Design** | A user-visible choice is open. Output is a spec (often a web demo) that turns into Ready tasks | Maintainer + strong model |
| **Research** | Needs native reverse engineering, trace builds or runtime-driven debugging | Strong model; cheap models may only collect traces |
| **Refactor** | Preserves behavior while changing internal structure | Follow the item's model and validation requirements |

Ready tasks marked **(strong model)** are fully specified but visual or
cross-cutting enough that a strong model should implement them.

A large or open-ended feature (Map, placement and breaking features,
Schematic) starts with a conversation with the maintainer about what it
should be - purpose, scope, what is left out - before any spec, spike or
mockup (decided 2026-09-28).

**Bugs** (something that ships behaves wrongly) come in two weights
(maintainer 2026-12-02). A serious bug - a crash, lost or damaged data,
input or game state left stuck, a wrong game result - or one a player
reported goes in the Bugs section and is fixed before new features. Any
other bug (a drawing glitch, one not reproduced, one that needs a large
investigation) goes under Feature work and research and is chosen by its
worth like a feature; when one round of research finds no way forward, it
is parked. Each bug still has a kind that decides who picks it up.

### How items are kept (decided 2026-11-14)

This file is the index: policy, execution order and one line per open item.
Each item is its own file, `backlog/L-<n>.md`; read the index, then only the
item you work on. Finished, closed and parked items move to `backlog/done/`
([BACKLOG-DONE.md](BACKLOG-DONE.md) links their lists by kind). An `L-` number that is not
in `backlog/` is in `backlog/done/`; `git grep -n "L-166" docs/backlog`
finds either.

An item file says what is true now, not how it got there. Rewrite it when
something changes; do not append a dated round. What was built goes in the
commit message, what was seen in game in VALIDATION-LOG.md, and long
contracts in the feature document (MAP.md, SCHEMATIC.md, ...). The old text
stays in `git log -p` of the file. Shape (keep it under about 60 lines):

```markdown
# L-<n> <title>

Kind: Ready | Design | Research | Refactor (Bug: ...) (strong model)
Status: <one line: Open / Waiting for the maintainer / Built, not checked in game / ...>

<Goal: what the player gets, or what is wrong, in a few lines.>

## Decided
<The rules agreed so far, current wording only.>

## Open
<Choices still to agree, questions to research.>

## Next
<The next concrete step, and what it waits on.>

## Known (optional)
<Facts found in the game or SDK that the work relies on.>

## Tried (optional)
<Approaches that failed, one line each with why, so nobody repeats them.>

## Links
<Feature document, mockup, VALIDATION row.>
```

`scripts/Check-Backlog.ps1` (CI) checks that the index and the files agree
and that this file and each item stay short. Each index line is generated
from its item's title, Kind and Status: after changing an item, run
`Check-Backlog.ps1 -Update`. A Ready item has no Open section; an open
choice makes it Design until the maintainer answers.

## Release policy (decided 2026-09-28)

Lamium is developed at the maintainer's pace, for their own use first, and
published for whoever wants it. There is no "first release" gate.

- Release when a meaningful set of changes has landed and main builds, passes
  the tests and has no known crash. Before tagging, smoke-test the release
  build (the mod loads, settings open, the changed features work) and update
  the README's Known issues and [FEATURES.md](FEATURES.md); the version in
  the README's Status changes in the three start pages too (Check-StartPages).
  A full regression is not required. From 0.4.0 the smoke test uses the
  commit's CI package and the tag's CI run attaches the assets to a draft
  release ([DISTRIBUTION.md](DISTRIBUTION.md#release-flow-l-298-from-040)).
- From 0.1.4 on, releases are ordinary GitHub releases, not marked
  pre-release: the 0.x version, the README status and the Experimental badges
  say what is unfinished.
- Pushing a `v<version>` tag is public distribution. The mod index picks up
  every semver `v*` tag, including `-rc.N` style prerelease tags, whatever the
  GitHub pre-release flag says, and LeviLauncher offers it. A build meant only
  for testing is shared as a CI artifact or branch build without a tag, not as
  a GitHub pre-release.
- The version is set in `xmake.lua` and `lip.toml`. The asset is
  `Lamium-<version>-client-windows-x64.zip`, built by
  `scripts/New-ReleaseArchive.ps1` (never by hand); the folder inside stays
  `Lamium/`, and release notes name the asset the same way. The script also
  writes the same files as `.mcmod` for LeviLauncher's import. The mod index
  (levimc.org/mods) reads `lip.toml` at each `v*` tag, so LeviLauncher picks
  up a release without a registration step. Package rules and the release
  checklist: [DISTRIBUTION.md](DISTRIBUTION.md).
- Fixes and small changes go out as a patch (0.x.y+1), also when they add
  a setting old files load without; a minor (0.x+1.0) carries new features
  (maintainer 2026-12-01, for 0.10.2).
- The Experimental badge comes off a feature when all three hold (decided
  2026-11-13): it has been in two or more releases, no bug item is open
  against it, and no change to how it behaves is planned. The maintainer
  decides per feature; meeting the three is what makes it a candidate.
- Large features may start at any time. They land on main in steps, default
  off and with the Experimental badge, so main stays releasable while they
  grow. A step that is not usable yet stays out of the settings screen (or
  behind a build option) instead of being shown half-working.

Experimental badge, as it stands (the `experimental` flag in
`SettingsRows.h` is the source):

- Carry it: Death layout restore (L-240), Schematics, Schematic HUD and
  Placement assist (open bugs; the look is open), Recipes, Plan, Stores and
  Mass craft (first released in 0.8.0, still changing) and Entity highlight
  (first released in 0.11.0); each off by default.
- Settled without it: everything else. The five Map features, Inventory
  transfer (still off for new installs) and Enchantment order lost it on
  2026-12-09 (L-465). Remaining limits stay in the
  README's known issues (Edge guard: rare drops under heavy lag or a very
  small margin). Block highlight lost it on 2026-11-16 (maintainer, ahead of
  its second release).

## Current execution order

Keep this section short: it orders the work and says nothing else. Kind
and status are in each item's file and on its index line below (generated
from the file); never restate them here.

1. **Serious bugs first**, in the order of the Bugs list below. Parked bugs (L-194
   save corner marks, L-123 elytra pose, L-244 FreeCamera started inside
   a block, L-245 ghost face beside real glass and L-442 ghosts drawn over
   real glass under Later / parked; L-91 shield glint, L-132 inventory-screen
   movement, L-287 minimap arrow look) wait for their item's resume
   condition. What waits for more game symbols is collected in L-315.
2. **Player requests** (maintainer 2026-12-04): each release takes one or
   two of the asked-for items: L-414 redstone power (being built);
   L-436 target card ignore list is parked; L-483 waypoint light beam,
   L-435 smooth camera turning, L-447
   paper doll always visible, L-449 entity highlight, L-448 bundle
   contents, L-484 waypoint teleport button and L-485 Move to feet
   confirmation are done. Agree open choices before building. Feedback
   of 2026-12-18 added L-493 fastest breaking, L-494 a shulker box's item in
   its slot corner, L-495 weapon switch for boats and minecarts (done) and a vote
   for L-59 held placement. Discord on 2026-12-29 and 30 added L-513 the Nether's
   surface on the maps, L-511 Impaling in Weapon switch, L-514 how full a
   shulker box is and L-517 placement restriction from the first press.
3. **Material plan** (Recipes and the plan) runs beside this list, at its
   own pace: L-370 the plan's look, L-362 by-products, L-368 the game's
   recipe book, L-408 enchanted book search and L-450 review questions.
4. **Settings made consistent** (L-416's decisions, maintainer
   2026-12-09): names, help, rows, held keys, number rows, badges and
   defaults, a key on every switch and choice row and the checks (L-464
   to L-469, L-471, L-472) and the control each kind of value takes (L-473) and each feature's
   row order (L-474) and the step in of a row that belongs to the row
   above (L-475) and which rows are a row's children (L-476) and the
   panels' opacity in the Panel layout editor (L-470) are done; so is the
   key help button's press (L-477), the panel editor's switched-off
   pages (L-478) and its own panel tidied (L-479).
5. **Other small and medium work** (before large features, maintainer
   2026-10-10): L-249 simulation distance is done
   (2026-12-18); L-168 trade finder and L-169 transfer extensions wait for
   the maintainer to choose what to build.
6. **Schematic follow-ups:** choose among L-114 3D previews, L-115 entity
   ghosts as models, L-184 inspect ghost data, L-185 instant load, L-186
   ghost legibility and the remaining L-117 schematic name tags.
7. **Placement/breaking:** both of L-59 held placement's steps are merged and
   seen in game (Swift placement, L-15's placement restriction); its open
   question is a Java-like style outside a restriction.
8. **Research when convenient:** L-79 pumpkin/spyglass frames, L-71 glide
   initiation, L-105 profiling.
   L-105's measured costs in Lamium: L-429 map recording, L-428 Debug
   View, L-433 HUD; left of L-426's ghost draws: L-431 far translucent
   sections, L-432 smaller stages.
   L-151 body in first person, L-152 held map preview, L-153 last pressed
   movement key and the previously parked work remain later.
9. **Before the next release:** what the next release takes is not decided
   yet. Then changed-feature smoke and the relevant
   [pre-release checks](backlog/pre-release-checks.md). Latest release:
   0.12.0, 2026-12-22 (`v0.12.0`). A full regression is not a release gate.

Task-picking rule: serious bugs first, then this order; follow each item's model,
dependencies and validation requirements. Cheap models skip Design,
Research and strong-model work. A finished item's file moves to `backlog/done/`;
remaining runtime gaps go to the pre-release checks and VALIDATION.md.

## Pre-release checks

Known gaps to pick release checks from: [backlog/pre-release-checks.md](backlog/pre-release-checks.md).

## Bugs

- [L-299](backlog/L-299.md) Screenless inventory moves can leave a slot stuck when client and server desync (Research): Parked (maintainer 2026-12-02): no recovery in code; the player's in-game recovery is in the README. No release target.
- [L-240](backlog/L-240.md) Death layout restore sometimes restores unexpectedly or wrongly (Bug / Research): Open; waiting to see whether L-338's time limit stops the unexpected restores
- [L-512](backlog/L-512.md) Sneak placement places two blocks when the player sneaks (Bug / Research): Open; reported on 0.12.0 and `8e2388ec` (2026-12-30), the cause not found by reading
- [L-510](backlog/L-510.md) Tool protection's swap ends held mining (Research): Built (2026-12-30), not checked in game; a player report
- [L-515](backlog/L-515.md) Auto elytra puts on a chestplate the player only carries (Design): Open; the maintainer chooses the rule
- [L-516](backlog/L-516.md) "Show ID" disturbs an event server's screen (Bug / Research): Open; cause seen in the report's picture, the way to fix it waits for the maintainer

## Feature work and research

- [L-500](backlog/L-500.md) Lamium's server side: read what only the server knows, share what players hold (Design): Open; for small servers of friends first (maintainer 2026-12-23); scope and order proposed, not agreed
- [L-513](backlog/L-513.md) The Nether's surface on both maps (Design): Open; the proposal below waits for the maintainer
- [L-511](backlog/L-511.md) Weapon switch: an Impaling trident against what is in water (Ready): Built (2026-12-30), not checked in game
- [L-514](backlog/L-514.md) Tell how full a shulker box is from its slot (Design): Open, not started; needs a mockup
- [L-517](backlog/L-517.md) Placement restriction from the first press, without a face to aim at (Design): Open, not started; a player request
- [L-362](backlog/L-362.md) What a recipe gives back (Design): Open, not started
- [L-368](backlog/L-368.md) The game's recipe book: its button and its state beside Lamium (Research): Taken and called in game (2026-12-08): swallowing a press leaves the window as it was; calling the handler changes the saved layout but not the open window; the maintainer chooses how the setting behaves
- [L-370](backlog/L-370.md) The plan: what it is for and how it shows (Design): The agreed tabs, tables and panel are built and seen in game (2026-11-22); the held column's real count and the stores tab are open
- [L-450](backlog/L-450.md) Recipes and the plan: questions left from the 0.8.0 review (Design): Three choices open; the Plan-only paused notice is fixed in code, not seen in game
- [L-315](backlog/L-315.md) Finish what waits for more game symbols (Blocked on a symbol request): Parked until the maintainer files one request to `LiteLDev/mcapi-requests` (not now, 2026-11-06: keep requests to LiteLDev infrequent). Nothing here is urgent.
- [L-421](backlog/L-421.md) Schematic ghost look and aiming by what is drawn (Design): On hold (saved looks undecided); L-423's menu-to-keys work, better translucent ghosts (L-186) and the look settings (L-424) landed
- [L-414](backlog/L-414.md) Redstone power level overlay (Ready): Built and seen in game, the grey 0 included (2026-12-08); a server check left; a player request (BACKLOG order 2)
- [L-470](backlog/done/L-470.md) The panels' background opacity in the Panel layout editor (Ready): Built (2026-12-10), not seen in game
- [L-420](backlog/L-420.md) Shared code for repeated drawing and placement (Refactor): Open, in progress (from L-342, rechecked in code 2026-11-28)
- [L-480](backlog/L-480.md) Findings of the 2026-12-12 architecture review (Refactor): Built and seen in game 2026-12-12; only the per-world storage split is left, waiting for its trigger
- [L-233](backlog/L-233.md) Make inventory transfer gestures rebindable (Design): Open, not urgent; nothing is blocked today
- [L-184](backlog/L-184.md) Inspect ghost block data and schematic container contents (Design / Research): Partly done: target card and saved block entity rows shipped; file-only data (containers, comparator signal) open.
- [L-185](backlog/L-185.md) Instantly load a schematic into the world when cheats allow it (Design): Open, not approved for implementation or release
- [L-186](backlog/L-186.md) Improve schematic ghost legibility and reconsider translucency (Design / Research): Open: tint, outline widths and opacity shipped; blended ghosts on the game's block blend material, seen (2026-11-30); left: light-blue entity feet changing shade, low priority
- [L-169](backlog/L-169.md) Item Transfer: remaining gesture and screen extensions (Design): Waiting for the maintainer to choose any extension; none approved
- [L-168](backlog/L-168.md) Trade finder: reroll a villager until a wanted trade appears (Design): Waiting for the maintainer's choices below; not chosen for building, no release.
- [L-165](backlog/L-165.md) Mass craft: craft a recipe many times at once (Design): Released in 0.8.0, experimental and off by default; runs seen to the end in a local world and on a local BDS (2026-11-23); choices below open
- [L-132](backlog/L-132.md) Move while the inventory screen is open (Research): Parked 2026-10-10 after eight trial rounds without smooth movement; resume from Next
- [L-498](backlog/L-498.md) Sneak placement can still open interactive blocks or pull the player back (Bug / Research): Open; seen in passing during the PR #126 check (2026-12-20), exact steps not isolated
- [L-499](backlog/L-499.md) Placement restriction's fallback clicks faces turned away from the player (Research): Open; found in the 0.12.0 code review (2026-12-22), no harm seen
- [L-59](backlog/L-59.md) Held placement style: vanilla, Java-like or fast (Design): First step (Swift placement: one switch, a placement every tick, default off) merged in PR #126 and checked in game; the second step, L-15's placement restriction, merged in PR #125 and checked in game
- [L-91](backlog/L-91.md) Shield glint missing in Lamium's item icons (Research): Parked 2026-11-17 (maintainer): only the shield glint is left. Known issue
- [L-79](backlog/L-79.md) Carved pumpkin and spyglass frame draw path (Research): The pumpkin frame comes from textures/misc/pumpkinblur (a transparent test pack hid it, 2026-12-08); the spyglass and a hide path are open
- [L-71](backlog/L-71.md) Start an elytra glide from the mod (Research): Open; a vanilla glide start traced on the client (2026-12-08); the swap case not traced
- [L-114](backlog/L-114.md) 3D previews in the schematic screen (Research): Partly done: Files and Check tab previews shipped (0.1.8); the Check tab's mistake look, see-through emphasis and moving the zoomed view are open
- [L-115](backlog/L-115.md) Entity ghosts drawn as models (Research): A compromise version shipped in 0.1.8; the limits below are open
- [L-105](backlog/L-105.md) Performance: find the real bottleneck before optimizing (Research): Open; measured 2026-11-29: Lamium's own costs are L-428, L-429 and L-433 (L-426 and L-427 done); the game's side (render distance, mob drawing) is not taken up
- [L-428](backlog/L-428.md) Debug view: lower its cost per frame (Research): Split measured 2026-12-08: drawing the panel's text is nearly all of it; the cut waits for the maintainer
- [L-429](backlog/L-429.md) Map recording: its cost per frame standing still (Research): Measured 2026-12-08: at 64 chunks the scan spends its whole budget every frame on partial chunks; the rule waits for the maintainer
- [L-433](backlog/L-433.md) HUD: its cost per frame without Debug view (Research): Split measured at a light place 2026-12-08 (text drawing leads); the schematic part and the cut are open
- [L-431](backlog/L-431.md) Schematic ghosts: draw the far translucent sections in groups (Research): Open, not started (left from L-426, 2026-11-30)
- [L-432](backlog/L-432.md) Schematic ghosts: the smaller stages left each frame (Research): Open, not started (left from L-426, 2026-11-30); each is small, the maintainer chooses
- [L-408](backlog/L-408.md) Recipes: find enchanted books by their enchantments in English (Design): Open; to start from a design conversation (maintainer 2026-11-25)
- [L-181](backlog/L-181.md) FreeCamera draws the held trident the wrong way round (Bug / Research): Open, not reproduced; drawing only, harmless (maintainer 2026-10-15)
- [L-117](backlog/L-117.md) Schematic entity name tags render badly in Japanese (Bug): Partly fixed (`47534d7`, colored fringes gone); dark gray Japanese text accepted for now, item kept open
- [L-452](backlog/L-452.md) Getting started inside the game (Design): Open, not started (recorded by the maintainer 2026-12-04)
- [L-458](backlog/L-458.md) Radar marks baked at screen pixels (Ready): Built and seen in game on both maps (2026-12-07); notes left

## Later / parked

- [L-436](backlog/L-436.md) Target card: an ignore list (Design): Parked (maintainer 2026-12-08): the use is too narrow for now (requested on Discord 2026-11-24)
- [L-455](backlog/L-455.md) Keep a full copy of an item to give back in Creative (Design): Parked (maintainer 2026-12-08): not started while it means changing state on the integrated server (asked for on Discord 2026-12-04)
- [L-461](backlog/L-461.md) Entity highlight: a model outline or glow (Research): Parked (maintainer 2026-12-08): Entity highlight keeps its box; reopen with a new way to draw the model flat or outlined
- [L-166](backlog/L-166.md) Villager trade helpers: favorites and assisted trading (Design): Part 1 (Shift + right-click repeated trading) shipped in 0.2.1; part 2 parked (maintainer 2026-12-04), not approved to build
- [L-167](backlog/L-167.md) Change the language and resource packs from inside a world (Research): Partly done: Game language and Skip server resource packs shipped in 0.2.1; the global pack work parked (maintainer 2026-12-04)
- [L-163](backlog/L-163.md) A Lamium-drawn inventory screen (Research): Parked (maintainer 2026-12-04), not started; recorded for later
- [L-442](backlog/L-442.md) Blended ghosts behind real see-through blocks are drawn over them (Bug / Research): Parked (maintainer 2026-12-02) with option 1 until a hookable point where the game sorts translucent sub-chunks turns up
- [L-245](backlog/L-245.md) Ghost face disappears next to real glass or a beacon from some angles (Bug / Research): Parked (maintainer 2026-12-02) until blended ghosts can be drawn in order with the world's translucent blocks.
- [L-244](backlog/L-244.md) FreeCamera keeps the inside-a-block view after starting in a block (Bug): Parked (maintainer 2026-10-27) until a path to the renderer that draws the effect is found; left vanilla
- [L-123](backlog/L-123.md) FreeCamera stretches the worn elytra on the inventory player model (Bug): Parked 2026-10-10 (maintainer) after two culling rounds; resume from the ideas in Next
- [L-194](backlog/L-194.md) Save corner marks over real glass or water change with the camera (Bug / Research): Parked 2026-10-15 after three tries; resume with one of the ideas in Next
- [L-397](backlog/L-397.md) Lay recipes in with the game's own recipe-book request (Research): Parked (maintainer 2026-11-23): no symbol request for it; the calls do not link and a book cell exists only in the book's view
- [L-329](backlog/L-329.md) Health a food would give back, beside its food values (idea): Parked; not pursued unless the maintainer takes it up
- [L-151](backlog/L-151.md) Show the player's body in first person (Research): Open, not started; no runtime evidence
- [L-152](backlog/L-152.md) Preview held map items in inventory (Design): Open, no implementation commitment
- [L-153](backlog/L-153.md) Prefer the last pressed opposing movement key (Design): Pure model built and tested; no input hook, setting or action; release behavior and default not chosen
- [L-282](backlog/L-282.md) Toggle Vibrant Visuals with a key (Research): Open, not started; low priority, no release target
- [L-283](backlog/L-283.md) Stronger block outline and a crosshair face highlight (Design): Open, not started; no release target selected
- [L-284](backlog/L-284.md) Custom crosshair (Design): Open, nothing decided; low priority, no release target
- [L-287](backlog/L-287.md) Make the minimap arrows legible at every map size (Design): Parked (2026-10-31), no release target; reopen with a new marker idea or if the Map Size 18 % distortion matters

### Previously parked work

- L-19 Freelook in multiplayer, riding, dimension change, controller: runtime
  checks only, no code expected.
- L-25 Detached-camera interaction options (parked, after L-18; agreed
  2026-09-24, implement only once FreeCamera proves viable). While detached,
  attack/use are fully blocked and clicks still swing the arm. Desired shape:
  per-feature detail settings, FreeCamera x {attack, use/place/interact,
  break} and Freelook x {attack, use/place/interact, break} (6 toggles,
  all default off). Aim follows the body, never the detached view; state
  this in the help text. Movement freeze (FreeCamera) and movement keep
  (Freelook) stay non-optional. Swing suppression (no arm swing while
  detached) is a separate Research item: find the swing trigger first.
- L-29 Hide the hotbar while detached (parked, after L-18). Requested
  2026-09-24: an option to hide the hotbar while FreeCamera is active
  (looking-only flight needs no hotbar). Find the vanilla hotbar render entry
  first; Freelook is out of scope unless trivially shared.
- L-86 Radar faces follow-up (after L-85; noted 2026-10-02): mobs without
  a "head" part (silverfish, tadpole) could use the whole model seen from
  the front; rotated head bones (camel, hoglin) need the bone rotation in
  the front view; check the remaining mob kinds (only about 25 of 80+ were
  seen); decide whether faces become the default once they hold up.
- L-21 Shape color picker or more colors: only if the four colors prove
  insufficient.
- Mass craft became L-165 (2026-10-12). (Schematic became L-93; Fast
  Attack/Use became L-34; Scroll Transfer became L-41.)
