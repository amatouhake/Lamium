# Lamium's server side

An optional part of Lamium that runs where the world is simulated and tells
the client what it cannot know by itself. Every build of Lamium holds it (no
build option, maintainer 2026-12-23), for single player and hosted worlds;
Lamium Server brings it to dedicated servers. **Status: seen working in single
player and on a local dedicated server (2026-12-23), in no release yet.** What
was checked: [VALIDATION.md](VALIDATION.md). The first audience is a small
server of friends (maintainer, 2026-12-23); the whole plan, sharing what
players hold included, is L-500 in the backlog.

## Contract

- Optional both ways. Every packet is declared `Optional`, so a client or a
  server without Lamium connects as before; the client asks nothing until
  the server side has answered its hello.
- It changes no block, item or entity and opens no container: it reads, and
  keeps lists of Lamium's own (shared waypoints, shapes and schematics, the shared map).
- The server side decides. The client's words are bounded and checked: the
  player is the one the connection belongs to, and the position, dimension
  and distance are read again on the server.
- What it reveals (a closed container's contents) is the choice of whoever
  runs the world. On a dedicated server installing Lamium Server is the
  consent; a world a Lamium player hosts answers its guests from the start
  (maintainer 2026-12-23: they could open the same container), and
  `/lamium containers see off` stops it. Lamium adds no rule about private
  chests or claims.

## Where the code is

| Folder | Runs | Holds |
|---|---|---|
| `src/common` | both ends | Messages, their bytes and limits (pure), the packets |
| `src/server` | the server thread | Answers; includes nothing from `src/client` |
| `src/client` | the client | Everything Lamium was before; asks and shows |

`src/server` goes into two DLLs: the client's, where it answers for single
player and for a world this client hosts, and Lamium Server for dedicated
servers, which adds only `src/server/app` (its entry).

## On the settings screen

A feature that needs the server side is never hidden and never dimmed: its
key and options can be set anywhere (maintainer 2026-12-23,
[mockup](demos/server-side-rows.html)).

- A grey "Server side" mark beside its name, in every place, so that it is no
  surprise on a server without it (`FeatureInfo::serverSide`).
- Where it does not work, " (unavailable)" after the name, as " (paused)" is,
  and the reason first in the footer: no Lamium Server, switched off there,
  for operators only, or another version. Outside a world and while the server side is still
  asked nothing is said (`ServerSupport.h`).
- One row of a feature that works without it is marked the same way: the Info
  HUD's TPS and MSPT, the player list's Ping steps, the World map's "Shared map", the Waypoints', Shape
  rendering's and Schematics' "Shared ones" and "My own" (`optionServerSide`).
- The toast of such a switch, turned on by its key where it does not work,
  carries the same word, as the paused one does.

## Lamium Server

For Bedrock Dedicated Server 1.26.60.6 with LeviLamina 26.60.7. It is a
project of its own, since the two SDKs cannot be configured together:

```bash
cd server
xmake f -P . -a x64 -m release -p windows -y
xmake build -P . LamiumServer      # -> server/bin/LamiumServer/
```

Copy that folder into the server's `mods/`.

## The settings of the server side

The same on a dedicated server and in a world a client hosts (maintainer
2026-12-23); the settings screen has nothing for them. Only the console and
where they are kept differ: `mods/LamiumServer/config/config.json`, written at
the first start, or `lamium/server.json` in the world's own folder, written
once a setting is changed, so that it stays with the world. Both are read as
the world starts (`src/server/Management.cpp`).

| Key | Command | Default | Values |
|---|---|---|---|
| `containers.see` | `/lamium containers see <who>` | everyone | off, operators, everyone |
| `containers.reach` | `/lamium containers reach <blocks>` | 8 | 1 to 64 blocks from the player's body |
| `performance.see` | `/lamium performance see <who>` | everyone | off, operators, everyone |
| `ping.see` | `/lamium ping see <who>` | everyone | off, operators, everyone; every player's ping |
| `waypoints.see` | `/lamium waypoints see <who>` | everyone | off, operators, everyone |
| `waypoints.change` | `/lamium waypoints change <who>` | everyone | off, operators, everyone; add, change and delete, also another player's |
| `waypoints.forget` | `/lamium waypoints forget <who>` | operators | off, operators, everyone; delete for good what was deleted; only who may also change |
| `shapes.see`, `.change`, `.forget` | `/lamium shapes see <who>`, ... | as for waypoints | the same for shapes |
| `schematics.see`, `.change`, `.forget` | `/lamium schematics see <who>`, ... | as for waypoints | the same for schematic placements |
| `map.see` | `/lamium map see <who>` | everyone | off, operators, everyone |
| `map.change` | `/lamium map change <who>` | everyone | off, operators, everyone; share one's own map; taking back one's own needs only `map.see` |
| `requestsPerSecond` | `/lamium requests <number>` | 5 | 4 to 20 for each player |

- A setting that says who may do something names one action, and its value
  means the same everywhere: nobody, operators or everyone (maintainer
  2026-12-23). A feature has one for each action; who may not see something
  may not change it either. No lists of players and no groups.
- A feature's settings stand under its name (`containers see`, `containers
  reach`); one for the whole server side stands alone (`requests` counts
  every message of a player, whichever feature it is for).
- `/lamium` is for operators and the console, without cheats. Alone it lists
  the settings, and a setting without a value shows the one it has; a change
  holds at once and is saved.
- A client that said hello is told again when what its player may use changes,
  also within a second of becoming an operator or stopping to be one.
- A value out of range is refused by the command and moved into the range
  when read from the file. A file that cannot be read, an empty one too, is
  left as it is and reported in the log, and nobody is offered anything until it is mended: its
  owner may have meant to keep something back.

With the defaults, every player with Lamium can see what is in a closed
container within reach, the server's TPS and MSPT and every player's ping, and share
waypoints, shapes, schematic placements and the map they recorded.

## Messages

The transport is LeviLamina's custom packets (`src/common/Packets.h`), each
one bounded string whose bytes `src/common/Messages.h` defines. A changed
message raises the `PacketVersion` its question and answer share; a peer on
another version then sees an unknown packet, never misread bytes.

| Packet | To | Says |
|---|---|---|
| `lamium:hello_to_server` | server | Protocol number |
| `lamium:hello_to_client` | client | Protocol number, features this player may use, and which only operators may; again when that changes |
| `lamium:container_request` | server | Request id, dimension, position |
| `lamium:container_reply` | client | Request id, status, slots, the filled slots' numbers and items, a large chest's other half |
| `lamium:waypoint_request` | server | Request id and up to 64 changes; without any, the entry after which the list is asked for |
| `lamium:waypoint_reply` | client | Request id (0: what someone changed just now), what came of each change, entries, whether more follow |
| `lamium:shape_request`, `lamium:shape_reply` | server, client | The same for shapes |
| `lamium:schematic_request`, `lamium:schematic_reply` | server, client | The same for schematic placements |
| `lamium:schematic_file_request`, `lamium:schematic_file_reply` | server, client | One part of a schematic file, put or asked for |
| `lamium:map_request`, `lamium:map_reply` | server, client | The shared map: chunks put, regions listed, a region's chunks asked for, one's own taken back |
| `lamium:performance_request` | server | Request id |
| `lamium:performance_reply` | client | Request id, TPS, the average and the longest tick in milliseconds, all in hundredths |
| `lamium:pings_request` | server | Request id |
| `lamium:pings_reply` | client | Request id, up to 1,000 players' ids with their ping in milliseconds; who has none measured is left out |

## Container contents

"Look into containers" (L-501): while its key is held, the chest, barrel or
shulker box under the crosshair shows its contents in the look of the
game's own chest window, each item in its slot
([mockup](demos/container-look.html)). It is looked at on purpose, so it is
no part of the always visible target card, and it is faster than opening the
container.

- A key and no switch, as the player list has; the key starts unbound. Still
  held as a screen closes, it shows the contents at once
  ([SETTINGS-KEYMAP.md](SETTINGS-KEYMAP.md) "Chord matching").
- A HUD layout element, on the right of the crosshair at 100 %. Until it is
  moved its left edge keeps 12 units to the crosshair at any size
  (`Anchor::BesideCrosshair`); a drop gives it an ordinary anchor. It has no
  Look or Contents: it is the game's window.
- Title: the block's name, "Large Chest" for both halves of one. A name given
  to the container is not shown.
- A container whose loot is not made yet, and one out of reach, say so in one
  line in place of the slots.
- An item the client does not know has a frame in place of its picture. An
  item told apart by its data alone has its plain picture (an ominous banner
  the white one): the reply carries no item data.
- Where the server has no Lamium Server, a press on a container shows a
  notice, once a press.
- The client asks when the aimed block changes and again each second; an
  answer older than three seconds is dropped, and so is one for another
  block or world (`ContentsQuery.h`).
- A large chest's halves are two blocks with one answer: the reply says where
  the other half lies, so crossing between them keeps the window. No shape
  fills the narrow space between them, so a ray through it is taken for the
  chest when the reply says the two are one (`ChestGap.h`).
- The server side answers within 8 blocks of the player's body, five
  requests a second with bursts of eight (`RequestLimits.h`); an operator can
  change both.
- Loot that is not made yet is not read: that would have to decide it, which
  is a change to the world.
- An ender chest is left out: its items belong to a player.

## TPS and MSPT

How fast the world really ticks (L-505), which tells a lagging server from a
lagging PC: two Info HUD lines, off at first, and one line in Debug view, "Server:
20.0 TPS, 12.3 MSPT (max 31.0)". No color, no key, no element of its own.

- **MSPT** is the game's own time of a tick, averaged over the last 20; "max"
  is the longest of them. Network handling is not in it.
- **TPS** covers the last five seconds (`TickMeter.h`): over 20 ticks it would
  flicker by about 0.3. It is not capped, so a server catching up shows more
  than 20.
- A paused world does not tick, and its server cannot tell that from a stall. In
  a client's own world a gap of half a second or more is therefore left out
  of TPS, a real stall as well; on a dedicated server every gap counts.
- The client asks once a second, only while a line that shows it is on the
  screen. After three seconds without an answer the lines say "No answer",
  since a frozen 20.0 would mislead (`PerformanceQuery.h`).
- Where the server side does not tell them, the Info HUD lines say
  "Unavailable" and Debug view leaves its line out.

## Ping in the player list

The player list (L-521, [mockup](demos/player-list-ping.html)) shows each
player's ping and, under it, one line such as "Ping 24 ms   20.0 TPS   12.3
MSPT". Both are on at first (maintainer 2026-12-31) and have their own switch.

- **Ping steps**: five at the right of each row, all lit under 80 ms and one
  less from 80, 150, 250 and 400 ms; green for five and four, yellow for
  three and two, red for one (`pingLit`). No number: one's own is in the line.
- One's own ping is the client connection's, without the server side, and
  there is none in one's own world. Others' come from the server side
  (`Player::getNetworkStatus`), asked for as TPS and MSPT are, only while the list is
  held; without an answer they have no steps, and with nobody's known
  the column is left out.
- **The line** leaves out what is not known, itself too when nothing is.

## Shared waypoints, shapes and schematics

One list of each for everyone in the world:
[SHARED-WAYPOINTS.md](SHARED-WAYPOINTS.md), [SHARED-SHAPES.md](SHARED-SHAPES.md),
[SHARED-SCHEMATICS.md](SHARED-SCHEMATICS.md). The recorded map: [SHARED-MAP.md](SHARED-MAP.md).

## Open

- Seen in game: a guest in a hosted world.
- Whether the reply also carries the data that tells such items apart.
- Which containers follow: hoppers, furnaces, dispensers, entities.
- Lamium Server's release package. CI builds it and keeps the build of each
  run; the release holds only the client yet.
