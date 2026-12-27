# Placement assist

A schematic mode in which using a block on a ghost places the ghost's block
there in the ghost's state: facing, half, axis and the other states a
placement decides. For players building from a schematic by hand (GitHub
issue #85). Item: [L-265 Schematic placement assist: place the ghost's block in its state](backlog/done/L-265.md).
Built; not yet checked in game.

Settings: "Placement assist" under Schematics (off by default, needs
Schematics on). Keys: a toggle action, unbound by default, not in the
schematic menu (a settings row with an optional key, like the Check rules);
the schematic HUD shows "Placement assist on" while it is on.

## Behavior

Decided by the maintainer on 2026-11-28.

- **Packets.** A placement carries only what the player could send by hand,
  with four exceptions decided for this mode: the look sent for that one
  placement (where a state follows the player's facing), a click on a
  real neighbor's face the crosshair is not on, and, with Sneak placement
  on, the sneak state for a placement against a neighbor that opens when
  used (maintainer 2026-11-30; StartSneaking, then StopSneaking on the next
  auth input), and, while the player sneaks, one auth input that says
  standing before each use that finishes a state (maintainer 2026-12-28;
  the sneak starts again on the next). Any other change needs its own decision.
- **When it acts.** With the mode on, a use press whose view ray meets a
  ghost first (the ghost pick's ray, L-263: any shown placement's ghost)
  is the assist's; a real block in front of the ghost wins and stays vanilla.
  With the mode off, or no ghost first on the ray, the use input is
  vanilla. Whatever the hand holds, a tool or food too: it is used by
  looking off the ghost (maintainer 2026-11-28, replacing the block-only
  rule once ghosts could be shrunk).
- **Real blocks on the ray.** A real block stops the search only where
  the ray meets its outline: right against a fence post the eye shares the
  post's cell column (2026-11-28).
- **Reach.** The search ends at the game's reach (5.7 blocks in survival)
  even when the game's hit is farther (it can be a block 45-62 blocks off),
  and a candidate whose click point lies past that reach is not used: the
  server refused placements beyond about 7 blocks from the eye
  (2026-11-29 trace). A ghost with no click within reach is red and
  refused as "cannot be placed from here".
- **Target.** The ghost under the crosshair, the first on the ray (its
  drawn box), never one behind it (maintainer 2026-11-28, after the second
  run; built with the pre-press outline): one that cannot be placed, or
  that the player's body overlaps (a block without collision, such as
  redstone dust, goes there as in vanilla, L-503), is outlined red and refused. The ghost
  the eye is in is skipped: it is not drawn (maintainer 2026-11-28). The placement is sent as a click on a real neighbor's face
  at a click position, chosen so that the placed block matches the ghost.
  A neighbor that opens or toggles when used (a chest, a door, a lever) is
  clicked only while the player sneaks; the sneak key held in flight counts,
  where the game's own sneak flag stays off (L-503).
  A ghost cell holding a real block that cannot be built over is left
  alone; one that can (grass, flowers, snow layer) is placed over, as
  vanilla does.
- **State.** Where a state follows the player's facing (stairs, furnaces,
  ...), the auth input sent just before the placement carries the look
  that gives the ghost's state, with the move input turned with it so the
  movement stays the same; the next one carries the real look again.
  Where no neighbor, click and look give the ghost's state, nothing is
  placed. What counts (maintainer 2026-12-28, L-503): a state that differs
  refuses the ghost only when the block would have to be broken and placed
  again to get it (a hopper's facing, a slab's half, a log's axis). What the
  neighbors, a use, redstone, contents, growth or one more placement bring
  right never does: dust's and rails' shape, connections, a vine's other
  faces. The order a rail is laid in can matter; that is the player's.
  A state not known to be of that kind counts as the placement's.
- **Held block.** When the hand does not hold the ghost's block and the
  ghost can be placed (checked first, so the hand never switches where
  nothing places), it is brought into the hand with the ghost pick's step (hotbar slot, else
  from the inventory; in creative given when the creative inventory lists
  it). When it is not carried, nothing is placed. A block that came by a
  swap or a give is placed one auth input later (L-440). The block comes into the
  hand a tick after the press (`bringNow`), not inside the game's item use,
  where every swap sent no transaction (2026-11-28 trace); a swap that
  still sends none is refused with a toast (the client slot may then stay
  swapped until the server resends the inventory). An empty hand aimed far off reaches no
  hook (no item use); known gap. After a press taken through `useItem` the game's own item
  use in the air is not sent: the server answered it by resending the
  inventory, which undid a fresh swap (2026-11-28 traces).
- **Holding use.** Holding the use button keeps placing on the ghost under
  the crosshair. The game repeats its build call only while its hit is in
  reach (2026-11-28 trace), so after a press it took the assist aims again
  every second auth input (100 ms) itself, every auth input while Swift
  placement is on (L-59), until `stopBuildBlock` (the release; the game also
  calls it every tick while nothing is held). A press the assist took stays its
  own until the button is let go: where no ghost is aimed meanwhile,
  nothing is placed (vanilla's held placement had put blocks the schematic
  does not have). A press it hands to vanilla (no ghost, a ghost with
  nothing to place by hand such as water or fire, or a real block in the
  ghost's cell) leaves the hold vanilla's until the assist takes one of
  its repeated build calls on a placeable ghost (maintainer 2026-11-29: a
  water or fire ghost counts as no ghost). A refusal is said again only after 1 s while the button stays held. Placements that need a faked
  look need no slower rate (the fifth trace showed none at 0.1 s).
- **Before the press** (maintainer 2026-11-28, assist-preview A): while
  the mode is on, the ghost a press would place gets a white outline of
  the ghost's own light-blue box (its mesh's bounds, so short grass and a
  turtle egg's eggs too; the block's outline only while its section is
  not built) and as wide as the ghost outline setting, game lines when that is none or 1 px
  (maintainer 2026-11-29: one step wider read far too thick), red
  where a press would not place it (no way, not carried, a second half);
  why is left to the toast. Worked out each auth input by the same plan as
  the press (`planFor`), drawn by `drawAssistAim`; nothing with the mode
  off, the target card unchanged.
- **Finishing the state** (L-437, maintainer 2026-11-30). The press that
  places the block also brings it to the ghost's state by hand's means:
  using it (a repeater's delay, a comparator's mode, open on doors,
  trapdoors and gates; not iron, a daylight detector's inversion) or
  placing more of the item into the cell
  (the other slab, candles, sea pickles, turtle eggs, snow layers).
  A ghost saved in a block's on form (a powered repeater, a lit lamp, an
  inverted daylight detector: the Check's Lit name pairs in
  `CheckRules.h`) is placed in its off form and left to power, or used
  once for the daylight detector (L-496).
  `placesFirst` lets the placement start such a ghost, `nextFinish` names
  each next step from the block now in the cell; each waits until the block
  is seen to change (8 auth inputs at most, 10 steps). A block already in
  the cell is never used, so a door or repeater is not switched by
  accident; one short of items (a candle, one slab) takes more on a later
  press. A press places what is carried and says "Not enough" for the
  rest. A use while the player sneaks would place instead, so it is sent
  standing (`Finishing::stand`, L-503): one auth input without the sneak,
  the use, then the sneak again, for each use.
  Every step passes Sneak placement untouched (`sneakPlacement::bypass`):
  it held uses and a candle added onto a candle (2026-11-30 runs).
- **Feedback.** When the assist places nothing, a short Lamium toast says
  why, one text per reason: not carried, no block beside it to click, too
  far, it cannot stand here (something to click, but the block would not
  stay), not in this state from here, the player in the way, placed with
  its other half, could not bring it into the hand. "Not
  enough: <block> 1/3" counts the cell against the ghost; a step the game
  did not take ends with "Could not finish its state: <block>". Placing
  leaves the HUD's counts to the Check as usual.
- **Lifecycle.** A held placement waits only for its pick and its one
  faked auth input, a few ticks at most; focus loss, world exit, dimension
  change and switching the mode off drop it, and the next auth input
  carries the real look (a LIFECYCLE.md line when built).
- **Version.** The faked look, the hit result written for the call and the
  placement itself ask `versionSensitiveAllowed()` (a new capability);
  without it the mode stays off and its row and toggle toast say so, as
  for the other gated features.

## Code

- `src/client/features/schematic/AssistPlan.h` (pure, `tests/AssistPlanTests.cpp`):
  the candidates for a cell (the clickable neighbors below, beside, above;
  side faces clicked at a quarter and three quarters high, top and bottom
  in the middle) under thirteen looks (the player's own, then the four
  facings level, looking down and looking up), unfaked ones first;
  `placesAs`, the ghost match that treats the Check's Lit on/off name
  pairs as one block (`sameBlockKind`) and leaves derived states (a
  stair's corner, wall connections, open, powered, signal, crafting,
  contents and fill, growth) to the neighbors, the world and later use,
  while facing, axis, half, hinge and counts stay the placement's;
  `turnedMove`/`keysOf`/`viewOf` for the faked auth input.
- `src/client/features/schematic/PlacementAssist.cpp` (game glue, the `Placement
  assist` feature row): `takePress` (from the build hooks and from
  `useItem` with no block hit) finds the ghost with the ghost pick's ray
  (`ghosts::aimedGhost`), leaves a cell holding a block that cannot be
  built over to vanilla, refuses a second half (a door's top, a bed's head:
  `describe(...).perBlock == 0`),
  asks the ghost item's block `getPlacementBlock` for each candidate (local
  rotation set for faked looks; the player's own look is the one last
  sent) and keeps the first that `placesAs` the ghost, then brings the
  item into the hand (`inventory::bringToHand`, in creative
  `giveToHand`). A refusal (and a placement read back as not the ghost's)
  is kept for that cell for a second (not cleared by
  `PlacementAssistStopBuild`, which runs every tick while nothing is built), so a held button does not
  ask again every tick; the log names the first state that differed, or
  the six neighbors when none can be clicked. `ghostAlong` takes an
  `accept` test, so the search walks past ghosts with no clickable
  neighbor. `placeNow` runs
  queued: `buildBlock` on the chosen neighbor and face with the hit result
  and build context set (`AsClicked`: no build direction, the initial click
  at the chosen point, no liquid hit) and the rotation set (`AsLook`).
  `PlacementAssistSend` fakes every auth input until the Place
  transaction leaves (at most three) and corrects a differing click; each
  placed block is compared with the ghost ten auth inputs later and logged
  when it does not count as placed.
- Hooks run at the highest priority, so the assist decides before
  CameraInteraction, EdgeGuard and Sneak placement; its own `buildBlock`
  call passes through them (`placing`). A placement sent sneaking runs the
  client's own call sneaking too (`AsSneak`: the actor flag and, through
  `interaction/SneakInput.h`, the move input, which that call follows). They act on the client thread
  only: in a local world the integrated server calls the same game mode
  and packet functions on its thread, which pass straight to the game (as
  Edge guard, L-406). The aim shown each auth input remembers a ghost no
  candidate places for 250 ms (`noWayMemo`) instead of asking every
  candidate each tick; a press always asks.
- Settings field `schematic.placementAssist`, option, store, row
  (`schematicAssist`), action `TogglePlacementAssist`, capability
  `PlacementAssist`, HUD line in `InfoHud.cpp`, strings in four languages.

## Known

From the five L-265 traces of 2026-11-28 (VALIDATION-LOG), local world,
1.26.60.05:

- A placement is its own `InventoryTransactionPacket`; the transaction
  carries no rotation. The local server places with the rotation of the
  auth input sent just before it (the fakes changed `mRot`, `mYHeadRot`,
  `mInteractRotation` and `mCameraOrientation` together).
- One auth input with yaw + 180 followed by the placement placed the stair
  turned on both sides. With the move vectors and direction flags turned
  with the look, faked placements one after another (down to one every
  0.1 s, walking and sprinting) moved the player no differently. Without
  turning them, two fakes close together pulled the player back, and once
  a sprint slowed five ticks after a fake.
- `GameMode::buildBlock(neighbor, face)` sends the placement for any cell
  and a face the crosshair is not on is accepted. On a fresh press it takes
  the click from `Level::getHitResult` (set for the call, the sent click is
  the chosen one); while the button is held it took another click in 33 of
  77 placements (relative to another cell), so the held case needs a click
  source that does not depend on the build in progress.
- `BlockType::getPlacementBlock(player, cell, face, click, aux)`, with the
  click relative to the clicked block, matched the placed block in all 189
  client placements tried (dirt, logs, stairs, furnace, door, trapdoor,
  slab).
- Stairs: facing from yaw, upside down from the click height on a side
  face; slabs: half from the click height; logs: axis from the face.
- A use press that meets no block still reaches `GameMode::useItem` (hit
  type NoHit): the trigger for a ghost with air behind, in survival too
  (seen by the maintainer; `SurvivalMode` overrides `useItem` but reaches
  the base). The game's hit may
  also be a block or an entity past reach with no outline (2026-11-28),
  taken the same way (`meetsNoBlock`; blocks seen placing).
- Not shown yet: a pick followed by a placement; data-driven blocks.

## Tried

- Replaying the held placement as a use press: the crosshair moves on
  while walking and the replay lands elsewhere or is dropped.

## Limits

- Not checked: everything in game (VALIDATION row to come); a dedicated
  server; data-driven blocks whose placement may not go through
  `getPlacementBlock`; the turned move input at quarter turns (the traces
  turned only by 180 degrees).
- The second half of a two-cell block (a door's top, a bed's head) is not
  placed ("Cannot be placed in this state from here"); aim at a door's
  lower half.
- A trapdoor's facing: the faked look did not change what the game
  predicted (2026-11-30); the head rotation is now turned too, not checked.
- Seen 2026-11-30, not explained: an upside-down slab with a pickaxe held
  sometimes placed nothing and said nothing (the log: air two seconds
  after; a swap may be involved, as the known inventory-only misses).
- A block that needs support (a door, a torch) is placed only where the
  game says it may stand (`BlockType::mayPlace` with the clicked face, after
  the state matches); elsewhere it is red and refused (L-438; a door seen,
  2026-11-30).
- States no placement makes (a stair's corner shape, fence connections,
  `minecraft:connection_*` since 2026-11-28, redstone dust's `redstone_*`
  sides and `rail_direction` since L-503) follow the neighbors as in
  vanilla.
