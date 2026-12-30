# Placement and breaking restrictions

Current contract, rewritten 2026-11-14; earlier records: `git show 10d58d01:docs/RESTRICTIONS.md`.

Breaking Restriction keeps mining inside a region anchored where the attack
press starts, so ground can be leveled and tunnels dug without breaking past
a chosen level or line. Placement restriction keeps a held placement inside
a region anchored by the press's first block, placing where the view points
instead of following Bedrock's one-line lock. Edge guard stops walking off
block edges without sneaking. The breaking mining session is shared with
Tool protection and Tool switch.

Settings and keys under the "Block restrictions" heading: Breaking
restriction (`breakingrestriction` toggle), Placement restriction
(`interaction.placement`, `placementrestriction` toggle), Restriction shape
(`interaction.restrictionShape`, shared; the shape key `cyclebreakingmode`
steps it), Height (`interaction.restrictionHeight`, -15 to +15 rows beyond
the first block's, default 0, shared), Keep to the first face
(`interaction.placementFace`, `placementface` toggle, placement only, under
Placement restriction) and Show region (`interaction.restrictionFaces`,
`restrictionfaces` toggle) with its opacity (`interaction.restrictionFacesOpacity`,
10-100%, default 50); the shape and Height rows work while either
restriction is on. Edge guard switch
(`edgeguard` toggle) with "Stop inside the edge by"
(`interaction.edgeMargin`). All keys unbound by default. Decisions:
[L-15 Breaking and placement restrictions](backlog/done/L-15.md).

## Behavior

### Regions

The shared region predicate (`RestrictionRegion.h`) defines three shapes,
anchored on the first block of the press. The direction is the horizontal
view when the press anchors, snapped to X or Z (`viewAxis`); the clicked face
plays no part.

- Line: the anchor's row along the direction faced, with Height rows above
  it (below when negative); +1 from foot height is a walking tunnel, 0 a
  bridge.
- Wall: the upright plane through the anchor, across the direction faced,
  Height blocks thicker away from the player (toward them when negative;
  `viewSign`).
- Layer: the anchor's row with Height rows above it (below when negative).
  0 is a flat layer.

Shapes step in that order, smallest first (maintainer 2026-12-21); Layer is
the default. Breaking and placement share the shape and the Height
(maintainer 2026-12-21: placement goes where the player aims, so a taller
region no longer fills the near rows first). Height reads by direction, not
by sign (maintainer 2026-12-21): "1 up", "2 down" or "anchor row only" on
the row, and for a Wall the toast and the status say its depth instead
("1 farther", "1 nearer", "anchor column only"; `heightWords`). Shapes are saved by name, append only. A
file from before has `breakingMode` instead and loads once
(`legacyRestrictionMode`): Column as Line, Height band as Layer with
`breakingBand` as its rows (Height one less), Layer and Plane as Layer with
one row; saving drops the old keys. Plane was the default and always saved,
so most files have it unchosen, and on a top face it was a level floor
(maintainer 2026-12-22). The preview radius is bounded to 0-16 cells; it bounds rendering
work, not the allowed region. No Minecraft pointers are stored.

### Press-anchored lifetime

- `PressAnchor` (pure, tested) holds a region for one press: of the attack
  button for breaking, of the use button for placement. The first block
  mined, or placed, in a press anchors it (shape and rows from the settings,
  direction from the view); a release or a new press ends it. Restrictions
  are never tied to speed: Swift mining and Swift placement neither need nor
  switch one. The button states come from vanilla's own button handlers
  through the Auto attack/use adapter (`periodic::attackButton()`,
  `periodic::useButton()`), so Auto attack/use's synthetic presses count too.
  A call made without a held press does not anchor and is allowed.
- Toggling, changing the shape or the height (and, for placement, Keep to
  the first face), world exit and dimension change clear the anchor. The next
  block mined or placed in the same press anchors a new one.
- With Show region on, the world overlay draws thin white faces
  (`RegionMark.h`) over the region's surface around where the player aims, at
  13% in Fancy graphics, without a grid. That is the opacity setting's 50%, its
  default; 100% is twice as strong (maintainer 2026-12-31, so that who lowered
  the stronger faces before still sees them). A file from 0.12.0 or before has
  `restrictionFacesOpacity`, where 100 was the default and always saved: it
  loads once as 50, any other value with its number; saving writes
  `restrictionOpacity` and drops the old key. They are whole
  within two and a half blocks and gone at five and a half, along the ways the
  region goes on, so it reads as going on past what is drawn (maintainer
  2026-12-21, kept 2026-12-31).
  - For placement only where there is room: a face shows while a cell behind
    it, through the region, can still take a block, so what is built looks as
    it is. Breaking shows the whole region: faces only over what was not dug
    yet hid its shape, more so with a Height (maintainer 2026-12-31).
  - From outside only the sides toward the eye; inside, as in a tunnel, every
    side. The far side behind the near one doubled the white before.
  - The center stays while the aim is within two blocks and with nothing in
    reach aimed at, then follows only as far as needed (`markCenter`).
  - With a Height, the first block's own rows (a Wall's depth) are framed at
    70%; the frame stays where the press began.
  - Before (maintainer 2026-12-31): the faces at 28% on both sides with
    a grid stood out too much; a frame around the next block's place with
    lines from it moved with every block and did not tell the height.
- They fade in
  over 0.15 s from the anchoring press, with no wait, so a tap shows them
  faintly instead of flashing (maintainer 2026-12-21: waiting 0.3 s made
  them hard to follow), show for 1.2 seconds, fading over the last half
  second in eight steps; a release fades them over a quarter second
  (`facesOpacity`, `FacesTimer`). A new press over the same cells while they
  still show carries them on instead of fading in anew (`sameCells`,
  maintainer 2026-12-21).
- The Status element names the restrictions that are on (breaking,
  placement, the kept face) and shows the shape and the height (and the axis
  while anchored) whenever one is on, and
  the breaking or placement anchor while a press holds one. Switching the
  element off (Automation status, or Hidden in HUD layout) hides these lines
  too (decided 2026-11-14: Hidden means nothing is drawn); the toggle toast
  still names the restriction.
- The old capture and reset actions are retired: their ids stay in
  `enum Action` (saved bindings) but they are not listed or dispatched.

### Breaking

- Rejected blocks never end the physical hold: back on an allowed block,
  breaking continues, in survival and in creative. A rejected block is
  silent (no sound, no toast).

### Placement

- The press's first placement is vanilla's own (`startBuildBlock`); it
  anchors the region on the cell the block goes into (the clicked block when
  it can be built over, otherwise the cell on the clicked face, unless the
  block merged into the clicked one, as a slab on a slab, which changes the
  clicked block and leaves that cell empty). It also notes the clicked face
  and which half of its cell the block took (`upperHalf`: a top face places
  low, a bottom face high, a side by the height it was hit). A press on
  an interactive block without sneaking uses the block and anchors nothing.
- A held press without a region (it began in the air or on an interactive
  block, or the shape or height changed meanwhile) places at the game's own
  target, or not at all, and that block anchors. With no such target
  (bridging into the air) vanilla places, and the block on the face it was
  given anchors if it changed.
  Placement assist hooks the same call first: a press it takes for a ghost
  anchors nothing.
- While use is held, vanilla's held repeat (`continueBuildBlock`) is aimed
  where the player aims (maintainer 2026-12-21, after nearest-first filled
  the way to the aimed spot): the game's own target, the cell on the face
  its hit test reports (which knows slabs and other shapes), when that cell
  is in the region and free; otherwise the free cell in the region along the
  view, before the aimed point (or within reach), nearest that point, with a
  solid, non-interactive neighbor to click (`placementTarget`, pure,
  tested). An interactive block hit without sneaking gives no own target.
- The game runs a tick's held calls together, up to eight seen, all with the
  hit result from before the first (seen 2026-12-21). Each may place, so Swift
  placement fills several free cells a tick (maintainer 2026-12-21: one a tick
  was too slow); a block that counts its pieces goes in once a tick, the
  press's own placement included, or the later calls would add to it. Adding
  to one keeps vanilla's delay under Swift placement (AUTOMATION.md).
- A held slab never merges into another, inside the region either; a press
  does, as vanilla (maintainer 2026-12-21: the crosshair rests on the slab
  just placed, and a floor of slabs doubled).
- Every click is checked for where the held block lands. A block of the held
  kind takes it into its own cell: a slab of the kind through its open face
  (a bottom half's top, a top half's bottom, read from its vertical half; the
  double slab is another kind), or a block of the kind with a vanilla state
  that counts its pieces (`turtle_egg_count`, `cluster_count`, `candles`,
  `growth`, `height`, `multi_face_direction_bits`: eggs, sea pickles,
  candles, petals and leaf litter, snow layers, lichen), when clicked itself.
  A counting block takes one only while its count is below the value listed
  with its state's name; a full one sends the new one onto the clicked face.
  Lichen's room is not read, so a click on it may land in either (`landing`).
  A
  click counts only when every cell it may go into is in the region and not
  the player's own, so nothing outside it changes (L-437); the fallback also
  needs the click to fill the cell it chose, so a slab's open top below a
  gap is not used to fill the gap. The game
  tells this nowhere else: `Item::calculatePlacePos` gave the face's cell
  either way (seen in game 2026-12-21), hence the one named list of state
  names. Glass panes, fences and other blocks of the kind without such a
  state stay ordinary supports.
- With Keep to the first face on, only faces pointing the same way as the
  first click's are clicked, the game's own target included: top faces for
  a floor, sides along a wall, or with Line and the top face the row on top
  of a wall the player stands on (maintainer 2026-12-21: an independent
  switch, combined with the shapes, rather than a shape of its own).
- A held block with halves (slabs, stairs, trapdoors, by their half state) is
  never placed by a face that gives the other half: no top faces when the
  first took the upper half, no bottom faces for the lower (`givesHalf`).
- A click on a side face is moved to the first block's half (0.25 or 0.75 of
  the face's height), so slabs and stairs placed from the side keep to the
  half the first one took (maintainer 2026-12-21: slabs came out in either
  half from a side face's middle).
- For that one call the level's hit result and the build context read as a
  fresh click on that neighbor's face, then are put back, as Placement
  assist does: no direction lock applies. With no such cell the call places
  nothing.
- The restriction owns no timer: the pace is vanilla's call, shortened by
  Swift placement when it is on (its hook runs inside this one).
- Only the client's own player, the main hand, a held block item (or block
  planter) and gameplay input; anything else is vanilla.

### Shape key

- The shape key (`cyclebreakingmode`, shown on the Restriction shape row)
  steps the shape when it is released alone and says the new shape in a
  toast. While it is held the wheel changes Height instead (up for more),
  with a toast naming the shape and the height, and the notch does not reach
  the hotbar; a release after the wheel steps
  nothing (`ShapeKey`, pure, tested).
- A chord ending in the wheel, or one that fires at its release because it
  leads a longer chord, steps the shape at once: there is no hold to turn the
  wheel in.
- World exit, dimension change and stopping the feature clear the held key;
  focus loss releases it through CustomInput like any held key, which steps
  once if the wheel was not used.

### Mining session (L-73 B)

`MiningSession.cpp` owns the GameMode start/continue/stop hooks for the
client's own player and asks Breaking Restriction, Tool protection and Tool
Switch in that order (`MiningSession.h`, pure and tested). The first answer
other than Proceed is applied and later features are not asked:

- End: a start returns false; a continue returns false, ending vanilla's
  session (a held button never restarts it).
- Pause: keep the session without progress; progress already made is aborted
  through vanilla's stop, and the next allowed call restarts through vanilla's
  start so the server gets a start action again.
  At a start (Breaking Restriction refusing a block during play), the start
  reports success without running vanilla's start or sending an action, and
  the next allowed call starts afresh: a refused start made vanilla stop and
  never call start or continue again for the held button, which creative,
  where every block goes through a start, hit at once (seen and re-checked
  in game 2026-12-20, PR #125).
- Restart: Tool switch fetched a tool; start afresh on this block.

A restart the session makes is not a new press for Tool protection, and the
pause's own stop is not a stop for Tool switch. The integrated server's
player in a local world is left to vanilla. `destroyBlock` is still gated by
Breaking Restriction directly (creative instant breaks go through it).

### Placement boundary

Placement restriction chooses where vanilla's own held call places; it does
not gate other placements. Rules any further placement gate must meet:

- Validate the actual destination cell through vanilla placement semantics;
  clicked block plus face offset is wrong for replaceable blocks and special
  placements.
- Reject the whole placement before its first mutation when any required
  destination violates the region. Undoing client block writes after the
  server submission is not enough.
- A rejected operation does not change player position, inventory or block
  state and sends no placement/break packet.
- Do not cancel unrelated item use or container interaction because the hit
  block is out of range.

### Edge guard

(Decided 2026-10-12, L-160/L-161.)

- Stops walking off edges like sneaking, without sneaking, also on servers:
  the move input the server reads is guarded, not only the client's motion.
  While FreeCamera owns the movement input those axes move the camera, not
  the body, so the input guard leaves them unchanged; the body's collision
  guard still applies.
- Stops with the box at least a margin over the block, also while sneaking
  (a box that only touches an edge is no support on a server, and a server's
  position can drift a few hundredths further out than the client's). The
  margin is "Stop inside the edge by", 0.02 to 0.30 block in 0.01 steps,
  default 0.10: smaller reaches further for placing blocks, larger is safer
  on servers (maintainer, 2026-10-12). Reconfirmed 2026-10-13 (L-162): keep
  the default and range; one successful BDS check at 0.02 does not establish
  the smaller margin's safety for all server corrections.
- A slab that would merge with the slab the player stands on and push them
  out sideways (their center beside that cell) is not placed; with the
  center over the cell the merge lifts the player and is allowed.

## Code

- `features/interaction/RestrictionRegion.h` (pure: shapes, `viewAxis`,
  `nearest`, `PressAnchor`, `facesOpacity`, `lookDirection`,
  `upperHalf`, `atHalf`, `landing`, `placementTarget`, `ShapeKey`), `RestrictionMode.h`
  (saved names, labels, `heightWords`, the old modes' mapping),
  `RegionMark.h` (pure: what Show region draws), `BreakingRestriction.*` (gates, the mark's timing,
  the shape key and its wheel listener), `HeldBlock.*` (how
  a held block goes into its own kind, shared with Swift placement),
  `PlacementRestriction.*` (the
  anchoring and held-call hooks, the mark's timing and next cell).
- `features/interaction/MiningSession.*`, `MiningSessionHooks.h`.
- `features/interaction/EdgeGuard.*`, `EdgeGuardPlan.h` and the other
  `EdgeGuard*` plan headers (pure); capability notes in
  [GAME-UPDATES.md](GAME-UPDATES.md).
- The mark is drawn in `overlay/WorldOverlay.cpp` (`drawRegionMark`).
- Tests cover both view axes and directions, negative coordinates,
  unbounded predicate behavior, signed heights
  and a wall's thickness, the old modes' loading, integer edges, the press
  anchor, the mark's timing (fade in, release fade), cell and strips,
  the placement target (the game's target, the fallback nearest the aimed
  point, reach, the clicked face, the kept face, the first block's half,
  where a click may land),
  the height's words, the shape key and the mining session steps. They do not prove hook or placement behavior.
- `xmake f --placement_trace=y` (then `xmake`; reset with `=n`): "L-15"
  lines name each held call's own target, how the blocks there take the held
  one, where it may land and the click chosen, once per change or placement;
  `features/interaction/PlacementTrace.cpp` logs entry/exit positions and
  return values of `Item::calculatePlacePos` for the local player only, at
  most 200 calls per enable, with increasing IDs that pair entries and exits
  and show nesting (`_sendTryPlaceBlockEvent` is no longer exported on
  26.60). L-265 lines are written by the same option. The hooks call vanilla once and return its result. Normal builds
  do not install them; never distribute a trace build.

## Known

Placement paths in the SDK (26.51.3, read from headers and the LeviLamina
v26.51.3 event source for API semantics only):

- `Item::calculatePlacePos` and `BlockItem::_calculatePlacePos` take mutable
  face/position arguments. Chalkboard, hanging sign, sign, skull, frog spawn,
  water lily, redstone dust and other items have their own calculation;
  `BedItem` and `DoorItem` have their own use-on paths. A face-offset
  resolver or a `BlockItem`-only hook does not cover placement in general.
- `PlayerPlacingBlockEvent` is emitted from a block-permission check scoped
  to use-on processing; its position is the permission-check argument, not
  necessarily every final destination. Cancelling it rejects that check and
  could affect non-placement uses of the same permission API.
  `PlayerPlacedBlockEvent` is not cancellable and is wired to a try-place
  gameplay event; its name does not prove the placement has completed.
- Other candidates: `Item::_sendTryPlaceBlockEvent` (actor, block, source,
  position, `CoordinatorResult`) and `BlockType::tryToPlace` (source,
  position, block, optional sync message; no player argument). Headers alone
  prove neither pre-mutation ordering, special-item coverage nor atomic
  rejection of multi-cell placements.
- Lamium already has cancellable `GameMode::buildBlock` /
  `SurvivalMode::buildBlock` hooks in the detached-camera interaction guard
  (the placement restriction uses `continueBuildBlock` instead, L-15).

## Tried

- The capture/reset breaking design (explicit capture and reset keys):
  replaced by the press anchor; it occasionally stopped a held attack
  without explanation.

## Limits

- Placement restriction aims only vanilla's held repeat; the press's first
  placement and every other placement path are vanilla. Fake offhand's own
  key replays use without the use button state the restriction follows, so
  a hold on that key is not restricted. Whether vanilla's
  held call places on the face it is given with the build context cleared is
  read from Placement assist's L-265 traces, not yet seen for this path; a
  trace line ("Placement restriction: placed toward ...", or "no placement
  for 1 s") in the log says which.
- Do not claim packet suppression or complete enforcement from tests or
  local checks. Breaking and placement on servers are unchecked.
- Edge guard: slippery blocks slide further than the guard expects.
- PR #125 in game (maintainer 2026-12-21; VALIDATION-LOG.md): `40d367a`
  passed; `30d26e9` passed Keep to the first face, Height for placement and
  its words; `3e7c443c` traced the slab and egg faults, their fixes passed
  at `ef850154` and `eeaad523`.
- Coverage: [VALIDATION.md](VALIDATION.md) rows "Breaking and placement
  restrictions, view-based shapes (L-15)" and "Edge guard (L-40,
  L-160..L-162)".
