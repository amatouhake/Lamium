# Lamium's server side (prototype)

An optional part of Lamium that runs where the world is simulated and tells
the client what it cannot know by itself. **Status: a prototype on the
branch `server-companion-prototype`, built only with
`--server_companion=y`; seen working in single player (2026-12-22), not
adopted and in no release.** What was checked: [VALIDATION.md](VALIDATION.md).

## Contract

- Optional both ways. Every packet is declared `Optional`, so a client or a
  server without Lamium connects as before; the client asks nothing until
  the server side has answered its hello.
- It only reads. It changes no block, item or entity and opens no container.
- The server side decides. The client's words are bounded and checked: the
  player is the one the connection belongs to, and the position, dimension
  and distance are read again on the server.
- What it reveals (a closed container's contents) is the choice of whoever
  runs the world: installing it is the consent. Lamium adds no rule about
  private chests or claims.

## Where the code is

| Folder | Runs | Holds |
|---|---|---|
| `src/common` | both ends | Messages, their bytes and limits (pure), the packets |
| `src/server` | the server thread | Answers; includes nothing from `src/client` |
| `src/client` | the client | Everything Lamium was before; asks and shows |

Today `src/server` is part of the client DLL only, so it answers for single
player and for a world this client hosts. A DLL for dedicated servers is not
built yet; it needs a server SDK package.

## Messages

The transport is LeviLamina's custom packets (`src/common/Packets.h`), each
one bounded string whose bytes `src/common/Messages.h` defines. A changed
message raises `PacketVersion`; a peer on another version then sees an
unknown packet, never misread bytes.

| Packet | To | Says |
|---|---|---|
| `lamium:hello_to_server` | server | Protocol number |
| `lamium:hello_to_client` | client | Protocol number, features it serves |
| `lamium:container_request` | server | Request id, dimension, position |
| `lamium:container_reply` | client | Request id, status, slots, filled slots' items |

## Container contents

Aiming at a chest, barrel or shulker box adds rows to the target card, under
the setting Block data: filled and total slots, then up to eight kinds of
item with their sums, the most first, and how many kinds are left out.

- The client asks when the aimed block changes and again each second; an
  answer older than three seconds is dropped, and so is one for another
  block or world (`ContentsQuery.h`).
- The server side answers within 8 blocks of the player's body, five
  requests a second with bursts of eight (`RequestLimits.h`).
- A container whose loot is not made yet says so. Reading it would have to
  decide the loot, which is a change to the world.
- An ender chest is left out: its items belong to a player.
- Out of reach reads "Unavailable". Without a server side there is no row.

## Open

- Whether it is adopted, and then whether it grows on main behind the build
  option or on a branch.
- Seen in game: a guest in a hosted world.
- Where the contents show (card rows now, or a grid of slots by the
  crosshair), and a setting of its own.
- Which containers follow: hoppers, furnaces, dispensers, entities.
- DESIGN.md's "Client-side only", which adoption would reword.
- A dedicated server's DLL, its settings file and its package.
