# Shared waypoints

Where Lamium's server side offers it ([SERVER.md](SERVER.md); maintainer 2026-12-28, L-502, [mockup](demos/waypoint-sharing.html)),
a waypoint is kept in one of two places: "Mine", or "Shared", one copy on the
server that everyone there sees and may change.

**Status: built and seen in single player (2026-12-29), not with a second player** ([VALIDATION.md](VALIDATION.md)).

## Product

- "Share" on one's own moves it there with one press, so a place never has two
  marks; the add prompt has it as a switch under "Temporary", off every time.
  There is no "stop sharing": a shared one offers "Copy to mine" and "Delete"
  (second press "Confirm for all", also for several rows with a shared one
  among them, of any kind; where the button is too narrow for it, the line under
  the count says it). Share is a button, not a switch beside
  "Show" (maintainer 2026-12-29): it moves the waypoint for everyone, where
  Show changes one's own screen. Both sit left of Delete in the Waypoints
  screen and under "Move to feet" on the world map. No notice of what others share.
- A temporary one can be shared (maintainer 2026-12-29): "meet here", "we go
  there". Arriving hides it on that player's own screen (its Show goes off, so
  it stays in the list, faint) with a toast, since others may still be on their
  way. A day after it was shared, made temporary or put back it goes for
  everyone, not into "Recently deleted". Deleting it asks as for any shared one.
- A death's is shared only by hand and keeps its cross.
- Shared: name, color, place. One's own: whether it shows. The details say who
  changed it last.
- Mark: its color glows around the black edge, strong beside it and weaker
  outwards in three rings of the edge's width, along the outline of a diamond or
  a death's cross, everywhere it is drawn (`sharedFade`, `drawSharedHalo`;
  maintainer 2026-12-29, [mockup](demos/waypoint-sharing-2.html)). A shared one
  has the black edge in the Waypoints screen too. Its labels start 2 units lower.
- Lists: headings "Shared", "Mine" and in the Waypoints screen "Recently
  deleted" (folded at first), nearest first under each; white over a thin line, as
  on the world map (green read as the settings' look, not as easily). In the map panel they
  stand in the list of waypoints alone; its All has one heading for each kind, shared
  and own mixed, nearest first, without side switches (maintainer 2026-12-29,
  [mockup](demos/map-list-headings.html)). They always stand where the
  server side offers shared waypoints, also with nothing under them: headings
  that came and went bothered (maintainer 2026-12-29). Without it the lists are
  as before.
- The switch in a heading hides that side on the minimap, the world map and in
  the world, each waypoint's own Show left alone. It is a setting
  (`waypointsShared`, `waypointsMine`), so it is remembered and takes a key; it
  counts only while the headings are there.
- "Recently deleted" keeps one for 30 days: who deleted it and when, "Put back",
  and "Delete for good" (two presses, "Confirm, no undo"). The latter is for
  operators to begin with, nobody being able to take it back
  (`waypoints.forget`); for others it is dim and the footer says why.
- Where it cannot be shared "Share" is dim; the Waypoints screen's footer and
  the prompt say why, the world map when it is pressed.

## How it is kept and sent

- Kept in the world's folder, `lamium/shared/waypoints.json`, on both kinds
  of server, so it follows the world and its backups. Adding, deleting and
  putting back is written at once, an edit within two seconds, everything as the
  world closes. A file that cannot be read is left as it is, reported in
  the log, and nothing is shared until it is mended.
- An entry holds the name, color, place, dimension, whether it marks a death,
  since when it is temporary, and the name of who changed it last; no account id. At most 1,000 are
  there; a deleted one is kept 30 days (at most 1,000, the oldest go first).
- The client names a new one with an id of the time and a random part, so a request sent again after a
  lost answer changes nothing twice (`SharedBook.h`). Of two changes at the
  same time the later one holds.
- The list is asked for once, in parts, when the server side has answered the
  hello; from then on every change is told to every client that asked.
- The client sends one request at a time and repeats it, since the request
  limit drops silently (`SharedList.h`). The player's own change shows at once
  and goes back, with the reason, when it is refused or never answered. One
  being shared stays among the player's own until the server has it. When seeing them is turned off
  meanwhile, the list says what became of it once it is shown again.

## Code

Every shared kind ([shapes](SHARED-SHAPES.md) and [schematics](SHARED-SCHEMATICS.md) too) uses the same parts:

- Both ends: `src/common/Shared.h` (messages, plain names); `SharedWaypoints.h` says
  what a waypoint holds and its limits.
- Server side: `SharedBook.h` (the list, pure), `SharedKeeper.cpp` (file,
  answers, telling the others).
- Client: `features/sharing/SharedList.h` (its copy and the changes on their way,
  pure), `SharedLink.cpp` (sends and receives), `SidedLines.h` (a list under the
  headings); for waypoints `WaypointSession.cpp` (`current`
  gives one's own and the shared ones together, `change` splits what was
  changed), `Waypoints.h` (`splitChange`, `sideShown`, `waypointLines`).
- Tests: `tests/SharedWaypointTests.cpp`.
