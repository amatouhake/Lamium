# Feature lifecycle: world exit, dimension change, focus loss

AGENTS.md rule 3: every feature restores vanilla when disabled, on world
exit and dimension change, and one that holds input or changes game state
also on focus loss. This table says, for each row of the feature table in
`src/client/app/Runtime.cpp`, who handles each event. `scripts/Check-Lifecycle.ps1`
(CI) fails when a feature row has no line here or a line names no row.

The check proves that a feature's answer is written down, not that the code
does it; a line changes with the code it describes. Rows whose name ends in
"diagnostics" or "probe" only start and stop with their build option and
are not listed.

Disable and a failed start stop the rows from last to first
(`app/StopEach.h`): a `stop()` that throws is logged and the rest still
stop. Every row is stopped, also one skipped at start (its switch, its
capability or a skip build), so each `stop()` is idempotent and safe
without a `start()`.

Words: **own** (the feature's listener or hook), **CustomInput** (handled
by name in `input/CustomInput.cpp`: its exit listener, `invalidate()` on
focus loss, held keys released through `releaseStates()`), **polled** (the
feature notices the change itself each tick), **n/a** (nothing to restore,
with why), **open** (a finding not settled, named in its backlog item).

| Feature | Exit | Dimension | Focus |
|---|---|---|---|
| Client tasks | n/a: a queue | n/a: a queue | n/a: a queue |
| Camera | own | own | own; keys also CustomInput |
| Lighting | n/a: render only | n/a: render only | n/a: render only |
| Inspection | own | n/a: per frame, screen-bound | n/a: draw-only (the bundle panel hidden for one draw at a time) |
| Locked trades | own | n/a: the trade screen closes | n/a: draw-only |
| English search | own | n/a: filters per call | n/a: filters per call |
| Inventory | own (Sort, Transfer, Hand restock) | polled (Transfer, Hand restock); Sort ends with its screen | own (Hand restock), CustomInput (Transfer); Sort: n/a, an item move that ends itself |
| Repeated trading | own | polled | CustomInput |
| Enchantment order | own | n/a: the anvil closes | CustomInput |
| Settings screen | own | n/a: UI only | CustomInput |
| Custom input | own | n/a: keys stay physically held | own |
| World overlay | own | polled | n/a: draw-only |
| Offhand visibility | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| FreeCamera hiding | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| Connected textures | n/a: chunks rebuild | n/a: chunks rebuild | n/a: render only |
| Block highlight | n/a: marks re-checked | n/a: marks kept per dimension | n/a: draw-only |
| Server resource packs | n/a: decided per join | n/a: join only | n/a: join only |
| Tool switch | own | polled | n/a: per mining call |
| Weapon switch | n/a: per attack, no state | n/a: per attack | n/a: per attack |
| Death layout | polled (world change) | polled | n/a: an item move that ends itself |
| Fake offhand | CustomInput | own | CustomInput |
| Frame timing | n/a: measures only | n/a: measures only | n/a: measures only |
| Target icons | own | polled | n/a: draw-only |
| Server side | n/a: answers per request, keeps only request rates and what each client was told; the shared map's thread ends and saves as the world stops | n/a: checked per request | n/a: reads only |
| Server link | own | n/a: one server for all | n/a: a hello only |
| Server performance | own | n/a: one server for all | n/a: asks and shows only |
| Server contents | own | polled (the asked block names its dimension) | CustomInput (held key) |
| Minimap | own | n/a: per frame | CustomInput (held keys) |
| Shared waypoints, shapes and schematics | own: the lists, changes and files on their way are dropped | n/a: one list for every dimension | n/a: holds no input |
| Waypoints | own | n/a: arrival per frame | n/a: holds no input |
| Shared map | own: what is on its way is dropped and found again in the record, its thread ends | n/a: one map for every dimension | n/a: holds no input |
| World map store | own | polled: an area image being saved is dropped (L-462); regions are per dimension | n/a: holds no input |
| Waypoint markers | n/a: draw-only | n/a: per frame | CustomInput (held key) |
| Schematic ghosts | own | polled | n/a: draw-only |
| Schematic pick block | n/a: one pick | n/a: one pick | n/a: one pick |
| Placement assist | own | own: a placement for another dimension is dropped | own: the focus hook drops a waiting placement |
| Schematic adjust key | polled | polled | CustomInput (held key) |
| Schematic plan targets | n/a: no state | n/a: no state | n/a: no state |
| Breaking Restriction | own (also the held shape key) | own (also the held shape key) | CustomInput (the attack press it follows; the shape key released) |
| Edge guard | n/a: decided per call | n/a: decided per call | n/a: decided per call |
| Sneak placement | own | n/a: the pulse ends itself | n/a: the pulse ends itself |
| Tool protection | own | n/a: per call | n/a: an item move that ends itself |
| Mining session | n/a: reset on the next start | n/a: reset on the next start | n/a: reset on the next start |
| Swift placement | n/a: vanilla scale decided per call; the press noted as stacked is only a number | n/a: vanilla scale decided per call | n/a: holds no input |
| Placement restriction | own | own | CustomInput (the use press it follows) |
| Auto elytra | own | polled | n/a: an item move that ends itself |
| Recipe table | own | n/a: per world | n/a: data only |
| Recipe notes | own | n/a: per world | n/a: data only |
| Item list | own | n/a: closes with its screen | CustomInput |
| Mass craft | own; the key's release | n/a: ends with the key | CustomInput (held key) |
| Carried bundles | n/a: read per frame | polled | n/a: read only |
| Sneak | CustomInput (Sneak); Sprint: n/a, a saved switch kept on (L-441) | own (Sneak); Sprint: n/a, kept on | n/a: a lock the player set (rule 3) |
| Effect visibility | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| Debug view vanilla HUD | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| Chat position | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| Scoreboard position | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| Boss bar position | n/a: draw-only | n/a: draw-only | n/a: draw-only |
| Status effects vanilla icons | own | n/a: draw-only | n/a: draw-only |
| Book paste | n/a: ends with the book screen | n/a: ends with the book screen | n/a: one paste |
| Periodic input | CustomInput | own | CustomInput (presses); the switch stays on, a lock the player set (rule 3) |

Periodic input is started in `Runtime::load()`, outside the table. Swift
mining rides on it: the re-press is a release, then a press once the
release has spanned two tick boundaries (a pair inside one input update
never reaches the game, measured 2026-12-19). The pair only runs while
the button is held and ends pressed, so nothing stays held; a pending or
owed re-press is forgotten with the rest on interrupt.
