# Lamium's server side (prototype)

An optional part of Lamium that runs where the world is simulated and tells
the client what it cannot know by itself. **Status: a prototype on the
branch `server-companion-prototype`, built only with
`--server_companion=y`; seen working in single player and on a local
dedicated server (2026-12-23), not adopted and in no release.**
The prototype is finished (maintainer, 2026-12-23): seeing a container's
contents looks well worth a server side; what is under Open is decided when it
is built for real. What was checked: [VALIDATION.md](VALIDATION.md).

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

Aiming at a chest, barrel or shulker box adds its contents to the target
card: a row with the filled and total slots, and under it each kind of item
as its picture with the sum, the most first, nine to a line
([mockup](demos/container-contents.html), A). Why sums by kind: what is in it
and how much is the question, and it stays small enough to keep clear of the
crosshair, where the real slots of a large chest would not.

- "Container contents" under Target info, on by default, with a key of its
  own. Off, the server side is not asked. The contents are part of the card:
  with Target info off there are none.
- Sums are whole numbers, also past 999 (a full large chest is 3456), the
  four digits drawn smaller. Items that differ only by a given name add up,
  since a picture shows no name.
- Kinds that do not fit the screen under the card's other rows are counted
  in the last place ("+7"). An item the client does not know has a frame in
  place of its picture.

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
- Whether the contents belong in the target card at all (maintainer,
  2026-12-23: good as a prototype, to be thought over again before it is
  adopted). The card is always on the screen, so it must stay small and out of
  the way. Looked at only while a key is held, the contents could stand large
  near the crosshair and take the place of opening the container: a faster
  way to find an item. That makes it a feature of its own, and drops the
  reason sums were chosen over the real slots. To decide: held or toggled and
  its default key, slots or sums, its place, whether the card keeps anything,
  and its name beside the item tooltips' "Container previews". Real slots need
  each item's slot in the reply, which lists only the filled ones in order.
- The settings row shows also in a build without `--server_companion=y`, and
  says nothing where the server has no Lamium Server. FEATURES.md, which says
  contents are never shown, changes with the adoption.
- Which containers follow: hoppers, furnaces, dispensers, entities.
- DESIGN.md's "Client-side only", which adoption would reword.
- Lamium Server's release package, its CI build and its place in the game
  update playbook.
