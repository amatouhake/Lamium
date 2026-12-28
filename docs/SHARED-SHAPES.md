# Shared shapes

Where Lamium's server side offers it ([SERVER.md](SERVER.md); maintainer
2026-12-29, L-507, [mockup](demos/shape-sharing.html)), a shape is kept in one of
two places, as a waypoint is: "Mine", or "Shared", one copy on the server that
everyone there sees and may change. What is the same for both, the words, the
headings with their switches, "Recently deleted", the glow, how a change is sent,
is in [SHARED-WAYPOINTS.md](SHARED-WAYPOINTS.md); this is what differs.

**Status: built and seen in single player (2026-12-29), not with a second player** ([VALIDATION.md](VALIDATION.md)).

## Product

- Shared: name, type, size, place, dimension, color, style. One's own: whether it
  shows.
- One that follows the player cannot be shared, as it would be at another place
  for each player: "Share" is faint and the footer says to turn "Follow the
  player" off first. On a shared one that row is faint and cannot be pressed.
- The Shapes screen's buttons, in one row: one's own has Share, Duplicate and
  Delete; a shared one "Copy to mine" and Delete, the copy being its duplicate.
  Share and "Copy to mine" stand at the bottom left as on the other screens. On a
  narrow pane Delete narrows and asks with the short "Confirm".
- "Last changed by" stands where the preview's hint does. Under each heading the
  list keeps the order the shapes were made in.
- The glow follows the type glyph's outline and leaves what it encloses empty
  (`glyphGlow`, two rings in a list); on the maps it goes around the outline
  (`ellipseBand`, `drawPolygonOutline`). In the world a shared shape looks as any other.
- The switches in the headings are the settings `shapesShared` and `shapesMine`.

## Limits

- The server keeps 32 shapes, and up to 100 deleted ones for 30 days. The sizes are
  the editor's (512 blocks, 250,000 blocks of a plane), checked at both ends
  (`common::sound`), since a large one costs every client.
- A client draws 4,000,000 lines of all shapes together. One's own come first; a
  shared one that does not fit beside them is listed, with the reason in the
  footer, has its rough place on the maps and is not drawn. It is tried again when
  there is more room (`SharedShapeSet`).
- One shared shape is made in a frame, so that a list that just arrived does not
  stop the game.

## How it is kept

- On the server in the world's folder, `lamium/shared/shapes.json`.
- Which shared ones a player hides is in that player's own shape file,
  `hiddenShared`, which older builds ignore.

## Code

- Both ends: `src/common/SharedShapes.h` over `Shared.h`.
- Server side: `ShapeBook` (`SharedBook.h`), `SharedKeeper.cpp`.
- Client: `overlay/SharedShapes.h` (the shared ones as drawn, pure),
  `overlay/ShapeSession.cpp` (one's own and the shared ones together),
  `overlay/ShapeDrawing.h` (what the renderer reads), `ui/ShapesView.cpp`.
- Tests: `tests/SharedShapeTests.cpp`.
