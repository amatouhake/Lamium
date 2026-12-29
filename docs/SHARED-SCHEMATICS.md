# Shared schematics

Where Lamium's server side offers it ([SERVER.md](SERVER.md); maintainer
2026-12-29, L-506, [mockup](demos/schematic-sharing.html)), a placement is kept in
one of two places, as a waypoint is: "Mine", or "Shared", one copy on the server
that everyone there sees and may change. What is the same for every kind, the
words, the headings with their switches, "Recently deleted", the glow, how a change
is sent, is in [SHARED-WAYPOINTS.md](SHARED-WAYPOINTS.md); this is what differs.

**Status: built and seen in single player (2026-12-29), not with a second player** ([VALIDATION.md](VALIDATION.md)).

## Product

- A placement is shared, not a file. Its file goes along by itself and is not in
  the receivers' Files tab. "Copy to mine" makes an own placement at the same
  place and puts the file in `schematics/`.
- Shared by all: name, file, dimension, position, rotation, mirror. Each player's
  own: shown, layers, extra blocks, entities, ignored differences, which one is
  selected. Progress, Check and Materials are each player's own count.
- "Share" and "Copy to mine" stand at the bottom left of the Placed tab, on the
  world map's side panel too. Sharing moves the placement; one's own file stays.
  Until the server has it, it cannot be moved, and the footer says how far it is.
- **Lock position** (position, rotation, mirror), the first row of a shared one's
  details, is on at first, so that a slip of Alt + wheel moves nothing for
  everyone. The rows it holds are faint, and a key or the wheel says how to turn
  it off. It is each player's own and on again after entering the world anew.
- What another player shares shows at once. While its file is on the way the list
  has a bar in place of the distance, the details say how much is here, and the
  maps already show its place, from the size the server tells.
- In the world a shared one looks as any other. In the list, the selection and on
  both maps its footprint has the glow.
- The switches in the headings are the settings `schematic.shared` and `schematic.mine`.

## Limits

- The server keeps 64 placements, and up to 100 deleted ones for 30 days.
- A file is at most 4 MB packed (zlib) and 256 MB unpacked, the client's own
  limit. The server keeps 256 MB of files together.
- A shared file's tags may take 512 MB of memory while it is read (its bytes and
  the structure made from them come on top for that moment), and all shared
  structures 1 GB together: a small file can hold tags that take forty times its
  bytes once read, and it is read without a player asking for it. One over either
  limit shows as unreadable; one that found no room is read again when another
  goes. A share that would go over the 1 GB is refused, and the placement stays one's own.
- A file holds what the sharer's client knew, container contents too where it
  knew them (Area save, SCHEMATIC.md): sharing passes that on.

## How it is kept and sent

- On the server in the world's folder: `lamium/shared/schematics.json`, and the
  files in `schematics/` beside it, each named by its content (SHA-256; on disk by its first half,
  as a world's path is long already), so the same one is sent and kept once. One nothing stands for goes after a while (`SharedFiles::sweep`). The
  server never unpacks them.
- A file goes in parts of 24 KiB, 4 on their way at a time (`Transfer.h`), with a
  request budget of its own beside `requestsPerSecond`. The placement is added
  once its file is there. When seeing them is turned off meanwhile, one whose file was still on its way
  stays the player's own; of one already asked for the list says what became of it once it is shown again.
- A receiver keeps files in `mods/Lamium/shared-schematics`, up to 512 MB, the
  oldest go first; one still shared is received again. The content is checked
  against the name, and unpacking and reading are bounded and off the frame. A bad
  file shows as an unreadable one does; one that did not arrive is asked for again
  after 30 seconds.
- A move is a run of single steps: it is sent once it has rested half a second.
- How a player sees the shared ones is in that player's own placement file
  (`sharedViews`, `selectedShared`), which older builds ignore.

## Code

- Both ends: `src/common/SharedSchematics.h` over `Shared.h`; `Transfer.h`, `ContentName.h`.
- Server side: `SchematicBook` (`SharedBook.h`), `SharedFiles.cpp`, `SharedKeeper.cpp`.
- Client: `features/sharing/FileQueue.h` (parts, pure), `FileLink.cpp`;
  `features/schematic/SharedPlacements.h` (`merged`, `splitChange`, pure),
  `SharedSchematicFiles.cpp` (the folder), `SchematicSession.cpp` (one's own and the
  shared ones together), `SchematicsView.cpp`.
- Tests: `tests/SharedSchematicTests.cpp`, `tests/TransferTests.cpp`.
