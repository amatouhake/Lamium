# The shared map

The recorded map everyone on a server puts together through Lamium's server side
([SERVER.md](SERVER.md); maintainer 2026-12-29, L-508,
[mockup](demos/map-sharing.html)). What the player sees and presses is decided in
[L-508](backlog/L-508.md); this says how it is kept and sent.

**Status: the server side is built and tested without a client (2026-12-30). No client asks for it
yet**, so there is nothing to see in game.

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
- **Taking back** removes everything one player shared, in every layer; the server works
  through its files and says when it is done. What that player shares meanwhile stays. It
  is allowed also while `map.change` keeps the player from sharing. A place where an
  older record of someone else had given way stays empty until it is shared again.
- Whoever runs the world removes the whole shared map by deleting `lamium/shared/map`
  while the server is stopped.

## Limits

- 256 MB of files together, each counted as 4 KB at least (`SharedMap::mostBytes`);
  past that, sharing is refused and what is there stays. Proposed, as for schematic files.
- A chunk is at most 8 KB packed.
- 40 messages a second for each player, about 1 MB, beside `requestsPerSecond`
  (`RequestLimits.h`). How fast a client sends old records is the client's to decide.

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

## Code

- Both ends: `src/common/SharedMap.h` (messages).
- Server side: `SharedMap.cpp` (rules and files, no game types), `SharedMapKeeper.cpp`
  (the world's one, its thread, telling the others).
- Tests: `tests/SharedMapTests.cpp`.
