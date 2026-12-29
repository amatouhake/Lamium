# The shared map

The recorded map everyone on a server puts together through Lamium's server side
([SERVER.md](SERVER.md); maintainer 2026-12-29, L-508,
[mockup](demos/map-sharing.html)). What the player sees and presses is decided in
[L-508](backlog/done/L-508.md); this says how it is kept and sent.

**Status: built (2026-12-30) and seen in game in single player; not yet with two players**
([VALIDATION.md](VALIDATION.md)).

## What stands where

- The unit is a chunk of one layer (a dimension's surface, or one of its cave
  layers), with whose it is, when it was recorded and the column revision
  ([MAP-FORMAT.md](MAP-FORMAT.md)). Its bytes are the clients' own: the server never
  unpacks them.
- Where two players shared one chunk, the higher column revision stands, and with the
  same one the newer record. The one that gives way is not kept.
- No player's clock is trusted: a client says how many seconds ago it was, and the
  server counts back from its own time. A record of unknown age gives way to any other
  of its revision.
- **Taking back** removes everything one player shared, in every layer, and nobody else's
  part can be removed (maintainer 2026-12-30); the server works
  through its files and says when it is done, which is once they are written. Each wish has a number of
  the client's own: asked again under it nothing new goes, so what that player shares meanwhile, from
  another device say, stays. A file that cannot be read holds up neither the others nor the saving. It
  is allowed also while `map.change` keeps the player from sharing. A place where an
  older record of someone else had given way stays empty until it is shared again.
- Whoever runs the world removes the whole shared map by deleting `lamium/shared/map`
  while the server is stopped.

## Limits

- 256 MB of files together, each counted as 4 KB at least (`SharedMap::mostBytes`);
  past that, sharing is refused and what is there stays, as for schematic files.
- A chunk is at most 8 KB packed.
- 40 messages a second for each player, about 1 MB, beside `requestsPerSecond`
  (`RequestLimits.h`). A client sends its own at 8 a second at most, about 220 KB.
- A client keeps 64 MB of what others shared, as packed, and lets go of what it wanted longest
  ago. It keeps nothing on its disk: each visit asks again for what is shown.
- Of the block states only other players know, a client takes 8,192 until the game closes.

Measured on the maintainer's maps (2026-12-30): a chunk is 120 to 160 bytes with colors alone (110,000
chunks) and 326 with blocks (6,500 chunks of one world), at most 1,665. A region explored in full is then
about 83 KB, three times its own file, and 256 MB hold some 3,200 of them. At the speed above, 1,600
such regions take about ten minutes. Packing takes 0.02 ms a chunk, unpacking 0.004.

## How it is kept and sent

- `lamium/shared/map` in the world's folder: a folder for each layer (`0`, `0y-4`), a
  file for each region of 256x256 blocks (`-3.12.lsm`). It names each player who shared
  something there by name and by the game's id, which finds the player's own after a
  change of name; the id is not sent to clients.
- A thread of its own lists and writes the files, a region once for about five seconds
  of changes, so the world does not wait for the disk. The map is offered once it is
  listed. With 128 regions unwritten the server answers "busy". A damaged file is put
  aside as `.damaged`.
- Every chunk put or taken back gets a new, higher change number, made from the time, so
  that none stands for something else after a crash.
- `Put` sends chunks of one region. `List` asks for the regions changed after a number;
  who asked is then told once a second which regions changed. `Get` asks for a region's
  chunks changed after a number, so only what is new is sent; an empty one was taken back.
  `TakeBack` is asked again until the answer is "done".
- A region with nothing left keeps its file, for the clients that have it, until the world opens again.

## A chunk's bytes

Format 1 (`SharedChunk.h`): one byte 1, then one zstd frame that says its size, at most 64 KiB
unpacked. In it, little-endian: u8 palette size less one; u16 count of block states, each as u16 length and the
game's description of it; the palette's planes (recorded, r, g, b, the state's number from 1 as low and high
byte, the multiplier's r, g, b); 256 palette indices; the heights as in a region's file, 16 to a row, as low and
high plane. A chunk too large with its blocks goes with its colors alone.

It comes from another player: it is bounded before anything is allocated, and a state this client
does not know is taken only when it has the shape of the game's own (`soundState`), since the
game reads it to find the block's look. A dictionary for the states was tried: 25 % less with one of every state in
that world, 8 % with a short one, so there is none.

## What shows

- Others' land lies under one's own record, column by column, in the looks of the viewer's own packs: on the
  world map, on the minimap where the client has nothing loaded (as with one's own, only while "Record" is
  on), and in an area saved as an image as far as it has come. It is never written into one's own files
  and never shared on.
- "Shared map" (`map.sharedMap`, on; Settings > Map > World map, and first in the Information panel) hides it on
  both maps; then nothing is asked from the server.
- Asked for is what a map shows now, the nearest to its middle first; when 64 MB are full, regions not begun
  stay out. The world map can be zoomed out to all that anyone shared.
- The bottom bar says whose it is and how many days old where one's own record has nothing. A region of one's
  own far away is read first, once the pointer has rested there a moment.
- "Share" and what belongs to it are drawn only where the server side shares the map. Where this player may not
  share, the switch and "Share this area" are dim, and a press says why. The pointer over the switch says what
  is going on: how much of the old record is left, removing, the server's map full.
- "Share this area" takes the layer shown, not every layer.
- The old record is read once the map's store runs: with "Record" off, when the world map is opened.

## What a client sends

- While "Share" is on: each chunk whose record changes, once it has rested five seconds with its region's others,
  and the old record behind it, the surface before the caves.
- The choice is kept in `sharing.json` in the world's map folder, with the time up to which the
  server has everything: after a crash or a visit without the server side the rest is found by the chunks' times.
  A chunk recorded again in the same colors keeps its time, so in a region saved since, all that this build
  recorded goes once more.
  An old record that did not go through in one visit starts over; the server keeps what it has.
- An area takes every chunk it touches, whole.
- Turning it off drops what still waits. With "remove", taking back is asked for again on the next
  visit until the server says it is done.
- Clearing one's own map does not turn sharing off and takes nothing back: `sharing.json` stays. After it, and
  after other data was merged into this world's map, the whole record is looked through again.
- One world's record never goes to another: the store hands it out only for the join it was recorded in.

## Code

- Both ends: `src/common/SharedMap.h` (messages).
- Server side: `SharedMap.cpp` (rules and files, no game types), `SharedMapKeeper.cpp`
  (the world's one, its thread, telling the others).
- Client: `features/sharing/MapExchange.h` (messages, what others shared, pure),
  `features/map/SharedChunk.h` (a chunk's bytes, pure), `features/map/SharePlan.h` (what goes when, pure),
  `features/map/SharedView.h` (what the maps show, pure), `features/map/SharedMapSession.cpp` (the joined world, its
  thread), `MapStore.h` (`snapshot`, `takeRecorded`, `sharedChanged`; its images lay the shared land under),
  `WorldMap.cpp` (the switch, its box, the area's button).
- Tests: `tests/SharedMapTests.cpp`, `tests/MapExchangeTests.cpp` (two clients and the server side, with
  answers lost).
