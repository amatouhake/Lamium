# Lamium's server side (prototype)

An optional part of Lamium that runs where the world is simulated and tells
the client what it cannot know by itself. **Status: a prototype on the
branch `server-companion-prototype`, built only with
`--server_companion=y`; seen working in single player and on a local
dedicated server (2026-12-23), not adopted and in no release.** What was checked: [VALIDATION.md](VALIDATION.md).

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

`src/server` goes into two DLLs: the client's, where it answers for single
player and for a world this client hosts, and Lamium Server for dedicated
servers, which adds only `src/server/app` (its entry and config file).

## Lamium Server

For Bedrock Dedicated Server 1.26.60.6 with LeviLamina 26.60.7. It is a
project of its own, since the two SDKs cannot be configured together:

```bash
cd server
xmake f -P . -a x64 -m release -p windows -y
xmake build -P . LamiumServer      # -> server/bin/LamiumServer/
```

Copy that folder into the server's `mods/`. The first start writes
`mods/LamiumServer/config/config.json`; a change needs a restart:

| Key | Default | Range |
|---|---|---|
| `containerContents` | true | Off: the feature is not offered to clients |
| `containerReach` | 8 | 1 to 64 blocks from the player's body |
| `requestsPerSecond` | 5 | 1 to 20 for each player |

A value out of range is moved into it. A file that cannot be read is left as
it is, reported in the log, and the defaults are used. With it installed,
every player with Lamium can see what is in a closed container within reach.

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
  requests a second with bursts of eight (`RequestLimits.h`); a dedicated
  server's owner can change both.
- A container whose loot is not made yet says so. Reading it would have to
  decide the loot, which is a change to the world.
- An ender chest is left out: its items belong to a player.
- Out of reach reads "Unavailable". Without a server side there is no row.

## Open

- Whether it is adopted, and then whether it grows on main behind the build
  option or on a branch.
- Seen in game: a guest in a hosted world.
- Where the contents show (card rows now, pictures or slots in the card, or a
  box by the crosshair), and a setting of its own:
  [mockup](demos/container-contents.html). Slots in their real places need the
  position in the reply, which lists only the filled ones in order. The help
  of Block entity data still says a container's contents are never shown.
- Which containers follow: hoppers, furnaces, dispensers, entities.
- DESIGN.md's "Client-side only", which adoption would reword.
- Lamium Server's release package, its CI build and its place in the game
  update playbook.
