<p align="center">
  <img src="assets/icon/lamium-icon.svg" alt="Lamium icon" width="120">
</p>

<h1 align="center">Lamium</h1>

<p align="center">
  Client-side quality-of-life tools for Minecraft Bedrock and LeviLamina Client.<br>
  No server plugin or companion protocol is required.
</p>

> [!NOTE]
> Not an official LeviMC product. Not approved by LeviMC and not associated
> with LeviMC. NOT AN OFFICIAL MINECRAFT PRODUCT. NOT APPROVED BY OR
> ASSOCIATED WITH MOJANG OR MICROSOFT. Lamium is an independent community project, published and
> maintained by amatouhake, who is responsible for it. Contact:
> [GitHub issues](https://github.com/amatouhake/Lamium/issues), or a private
> report from the repository's Security tab.

## Status

Lamium 0.10.3 is an early (0.x) release. The main settings, hotkey, HUD,
target card, camera and overlay flows have been exercised in Minecraft on a
local single-player setup. Map features also have external BDS checks;
server coverage for other features, controllers and broad resource-pack/graphics
coverage remains incomplete. Features marked
experimental in the settings are still settling (see
[Known issues](#known-issues)). Runtime evidence and
remaining gaps are tracked in [validation status](docs/VALIDATION.md).

Supported: Minecraft Bedrock 1.26.60.05, LeviLamina Client 26.60.4 or later
(26.60 series; LeviLauncher installs need 26.60.8 or later), Windows x64. Android support is not currently planned: it
would be a separate ARM64 port, not a repackaged build. On a game version
Lamium has not been checked on, the parts that depend on it (for example
Night Vision's light, Edge Guard, Connected Textures, ghost blocks) stay
vanilla; the settings screen, toggle toasts and a toast on joining a world
say which features are paused.

## Install

**LeviLauncher (recommended).** In an instance with LeviLamina Client 26.60.8
or later for Minecraft 1.26.60.05, find Lamium in LeviLauncher's mod browser
and install it. Update and uninstall it the same way. Updates keep
your settings. Start Minecraft, enter a world and press `L` to open Lamium
Settings.

Lamium is the LIP package `github.com/amatouhake/Lamium`. The LIP CLI
manages server folders only (lip 0.40 refuses a client instance), so a client
installs it through LeviLauncher.

**A mod in the way of a LeviLamina update.** If LeviLauncher refuses to
update LeviLamina past 26.60.7 because an installed mod requires
`LeviLamina#client`, uninstall that mod (your Lamium settings stay in
`mods/Lamium/config/`), update LeviLamina, then install it again.

**Manual ZIP (fallback).**

1. Install LeviLamina Client 26.60.4 or later for Minecraft 1.26.60.05.
2. Download `Lamium-<version>-client-windows-x64.zip` from the
   [Releases](https://github.com/amatouhake/Lamium/releases) page.
3. Extract it so that `Lamium.dll` and `manifest.json` end up in
   `<instance>/mods/Lamium/`. Extracting over an older install keeps
   `config/`; do not delete the folder first. From 0.2.0 the ZIP holds no
   `Lamium.pdb`; the symbols are a separate asset
   (`Lamium-<version>-client-windows-x64.pdb.zip`), only needed to read a
   crash address.
4. Start Minecraft, enter a world and press `L` to open Lamium Settings.

Do not mix the two: a manual copy into a LeviLauncher-managed Lamium folder
leaves LIP's file records out of date.

**Moving from an older game version.** Each LeviLauncher instance keeps its own
Lamium data, and a new instance starts with default settings. To keep them, copy
`mods/Lamium/config/` (settings, server waypoints and maps) and
`mods/Lamium/schematics/` from the old instance while the game is closed. Settings
were checked this way; maps and waypoints were not.

**If the game does not start.** See "Minecraft 1.26.60.05" under
[Known issues](#known-issues).

Settings are stored in `mods/Lamium/config/` and the log is written to
`mods/Lamium/logs/lamium.log`. For a manual install, deleting the whole
`mods/Lamium/` folder also deletes those runtime-created settings and logs.
Uninstalling from LeviLauncher removes Lamium's files but keeps `config/` and
`logs/`, so a later reinstall picks the settings up again; delete
`mods/Lamium/` afterwards to remove them too.
The managed-update ownership and preservation contract is documented in
[Distribution](docs/DISTRIBUTION.md).

## Features

Press `L` in a world or on the title screen to open Lamium Settings. Every
feature has one switch there, which its key also toggles; changes are saved
at once. *Exp.* marks an experimental feature, still settling. **Key** is
the default key ("—": unbound until you bind one). **Default** is the state
after a fresh install ("—": a key or screen without a switch). What each
feature does in detail: [Features](docs/FEATURES.md).

### View

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Zoom | Zoom up to 50x with the wheel; optional wide angle below 1x | `C` (hold) | — |
| Freelook | Look around while moving straight on | — | — |
| FreeCamera | Fly the view while the player stays in place | — | — |
| Night Vision | Brighten the view locally, optionally without dark rings | — | Off |
| Hide Offhand Item | Hide the offhand item (shields too) in first person | — | Off |
| Hide effects | Hide rain, particles, nausea, fogs, the portal screen | — | Off |
| Connected Textures | Glass, panes, bookshelves and sandstone without seams | — | Off |

### HUD

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Toggle toasts | A notice when a key turns a feature on or off | — | On |
| Game HUD placement | Move and resize the game's own chat, paper doll, scoreboard and boss bars in HUD layout, or hide each of them, and hide its position and days played lines; the chat goes to the bottom left by default, as on Java Edition | — | Off |
| Info HUD | Coordinates, biome, speed, time and other lines | — | Off |
| Target Info | A card for the block or mob you aim at | — | Off |
| Player list | Players with faces, platform, dimension and distance | `Tab` (hold) | — |
| Debug View | A Java F3-style panel | `F3` | Off |
| Durability HUD | Held item, offhand and armor durability; arrows and fireworks | — | Off |
| Inventory HUD | Your inventory as a 9x3 grid during play | — | Off |
| Used slots HUD | Used inventory slots, such as 13/36 | — | Off |
| Offhand slot | The offhand item beside the hotbar | — | Off |
| Saturation | Saturation as gold outlines on the hunger bar | — | On |
| Status effects HUD | Effects with levels and remaining time | — | Off |

The HUD layout view moves and styles Lamium's HUD elements, scaled 25-400 %;
holding Alt while dragging lets an element go past the screen edge.

### World

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Chunk Borders | Java-style chunk edges | `F3+G` | Off |
| Hitboxes | Entity bounds with eye and look markers | `F3+B` | Off |
| Light Level Overlay | Where monsters can spawn | — | Off |
| Shapes | Boxes, cones, domes and more in the world, saved per world and server | — | On |
| Block highlight | Make block types you pick glow in rainbow colors, where they are visible | — | Off |
| Minimap *Exp.* | A minimap colored from your block textures, with a cave view | — | Off |
| Map marks *Exp.* | Waypoints, schematic placements and shapes on the maps | — | On |
| Radar *Exp.* | Players, mobs and items on the minimap or the world map | — | On |
| Slime chunks | Slime chunks shaded green on the maps | — | Off |
| Waypoints *Exp.* | Waypoints, with one added where you die, on the maps and in the world | — | On |
| World map *Exp.* | A full-screen map of the areas you have visited | `M` | Recording off |

Map marks, Radar and Slime chunks each choose the maps they show on.
Lists of shapes, waypoints and placements select several rows with Ctrl + click
or Shift + click to show, hide or delete them together.

Waypoints also show in the world, with both maps off.

### Schematics *Exp.*

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Schematics | Place `.mcstructure` files as ghost blocks (tint, size, opacity and outlines of your choice), check the build (ignore chosen differences), count materials, also of a file before placing it, save an area | — | Off |
| Placement assist | Using a block on a ghost places the ghost's block in its state, brought into your hand first | unbound | Off |
| Schematic menu | A radial menu with every schematic operation; each can also get its own key | — | — |
| Move schematic target | Move the placement, corner or area away/closer | Alt+Wheel | — |
| Schematic HUD | Check counts and materials left for the selected placement | — | Off |

### Items

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Container previews | Shulker Box and Bundle contents in the tooltip | — | On |
| Item details | Lines added to an item's tooltip, a switch for each: durability, the anvil work penalty and its anvil uses, a suspicious stew's effect, what a food restores, values the game does not print (enchantability, small stacks, cooldown, use time, fuel) and the ID; tags and NBT are off until asked for | — | On |
| Search English names too | Recipe and creative search by English name or ID | — | On |
| Inventory sorting | Sort the inventory or an open container | — | On |
| Inventory transfer *Exp.* | Move items with the wheel, modified clicks and drags | — | Off |
| All trader levels | Every trade level in the trade screen | — | On |
| Repeated trades | Shift + right click repeats a trade | — | On |
| Enchantment order *Exp.* | Plan the cheapest order of anvil uses for the enchantments you want, and follow it beside the anvil | — | — |
| Paste across book pages | A long paste into a book continues on new pages | — | On |
| Recipes *Exp.* | List and search every item beside item screens, show recipes and uses, keep favorites, take items out in creative; arrange the panels in an editor | `R` recipes, `U` uses, `A` favorite, `Backspace` back, middle click take | Off |
| Plan *Exp.* | A list of wanted items with what to gather and what to make for them | `W` wanted | Off |
| Stores *Exp.* | Count marked containers and the ender chest as held, for the plan and the schematic | — | Off |
| Mass Craft *Exp.* | While a key is held over an item on a crafting screen: craft its recipe again and again and throw the products out | unbound | Off |

### Player

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Block Restrictions | Limit breaking to a region you start in | — | Off |
| Permanent Sneak | Toggle sneaking with a key | — | Off |
| Permanent Sprint | Toggle sprinting with a key; stays on, also after a restart, until switched off | — | Off |
| Edge Guard | Stop at block edges without sneaking | — | Off |
| Sneak placement | Place or use a held item on chests, doors and levers as if sneaking | — | Off |
| Auto Attack / Auto Use | Click for you: periodic, while held, or fast | — | Off |
| Tool Switch | Pick the right tool when mining; optionally prefer Fortune or Silk Touch | — | Off |
| Weapon Switch | Pick the strongest weapon when attacking | — | Off |
| Hand Restock | Refill the held slot when it runs low; refill a used totem | — | Off |
| Fake Offhand | Use a hotbar block or item as if it were in the offhand | Right click | Off |
| Offhand swap | Swap the held item with the offhand | `F` | On |
| Death layout restore *Exp.* | Put picked-up items back where they were when you died | — | Off |
| Tool Protection | Swap or stop before a tool or elytra breaks | — | On |
| Auto Elytra | Put an elytra on for a flight, the chestplate back after | — | Off |

### General

| Feature | What it does | Key | Default |
| --- | --- | --- | --- |
| Game language | Change Minecraft's language without leaving the world | — | — |
| Saved data | See what is kept for each world and server, and give a server whose address changed its earlier data | — | — |
| Skip server resource packs | Show a server's world without its resource packs | — | Off |
| Calculator | A calculator with stack, chest and shulker box units | — | — |

Lamium's keys are its own and do not appear in Minecraft's keyboard
settings. Change them under each feature or in the Hotkeys view; new
actions start unbound. Hotkeys warns where a binding takes one of the
game's own keys; the game's Ctrl + Alt and Alt keys (copy coordinates,
command macros) still reach the game.

## Known issues

Reports, questions and translation fixes are welcome as GitHub issues; see
[Contributing](CONTRIBUTING.md) for what helps in a report and how pull
requests are handled. What has been checked in game, per feature, is in
[validation status](docs/VALIDATION.md).

**Minecraft 1.26.60.05**

- **The game does not start (`ERR_LAUNCH_GAME`):** this can happen without Lamium
  on an instance that was started once before LeviLamina was installed, because
  the loader and the launcher then patch the game in the wrong order. Installing
  LeviLamina before the first start should avoid it. To repair an instance: with
  the game closed, copy `Minecraft.Windows.exe.orig` over `Minecraft.Windows.exe`,
  run `PeEditor.exe -mb --exe Minecraft.Windows.exe --inplace` in the instance
  folder, then start it from LeviLauncher. Keep a copy of the old file. Repairing
  was checked on one instance.
- **Hide Offhand:** with a map in the off hand, the map is hidden but the arm
  that holds it stays drawn.
- **Schematics:** the target card shows no instrument for a ghost note block, and
  the check does not compare a note block's instrument. Real note blocks show
  theirs, and the note is still compared.

**View**

- **FreeCamera:** underground terrain drawing is checked in a local world and
  on BDS; Hold/Toggle operation, menus, focus loss and dimension travel are
  also checked. Other players still see the body, and it works on servers
  (maintainer use). Controllers and broader graphics/resource configurations
  remain untested. Started while your head is inside a block, the camera
  keeps the inside-a-block view while it flies; step out of the block
  first. Moving only the camera does not make the game generate new terrain.
  Flown past the edge of the loaded area, the camera can show only the sky
  (L-227). Large terrain gaps after dimension changes or teleports were
  reported once and did not recur in A/B tests; walking near reloads them
  (L-243).
- **Hide effects:** cannot hide the carved pumpkin overlay or the spyglass
  frame yet. Water, lava and powder snow fog hiding is checked with the
  vanilla resources in Fancy graphics; other packs and graphics modes are
  unverified. Under Vibrant Visuals the distance fog stays vanilla (in 0.1.8
  hiding it turned the world magenta and flickering there). Night Vision
  under Vibrant Visuals and with ray tracing is checked in a local Overworld
  only; a shader mod that draws the world itself follows it through the
  "Count as the Night Vision effect" option, and the Darkness and Blindness effects stay
  dark in every graphics mode.
- **Connected Textures:** checked in local worlds with the vanilla resources
  in Fancy graphics; Vibrant Visuals, resource packs (other border widths)
  and servers are unverified. Only glass, glass panes, bookshelves and
  sandstone connect. Joined glass panes stretch their glass by one texel at
  the joins instead of keeping the texture's own scale (drawn that way,
  panes shaded dark on one half).

**HUD**

- **Game HUD placement:** checked in a local world at the desktop GUI scale;
  Pocket UI, other GUI scales and servers' own sidebars are untested. The
  boss bars' default place does not follow the extra padding some layouts
  add above them. A paper doll placed over another HUD element may not be
  shown.

- **Player list:** knows where other players are only while they share your
  dimension: elsewhere it shows the dimension they were last seen in, faded,
  without a distance. Checked locally, on BDS and in a LAN world.
- **Item icons:** enchanted shields show no glint in Lamium's item icons
  (offhand slot, Shulker/Bundle previews, the inventory HUD); enchanted
  golden apples and other flat icons do.

**World**

- **Block highlight:** checked in a local world in Fancy graphics; Vibrant
  Visuals and servers are unverified. A block that is not a full cube glows
  as its whole cell, not along its shape. The rainbow costs frame rate when
  many blocks are listed (a single color is cheaper). Some servers may treat
  "Through walls" as unfair.
- Minimap, radar and world map have local and external BDS checks with a
  large explored area. Waypoint storage per server, distant players on
  dedicated servers, and the latest section-request/teleport changes on
  servers remain unverified.
- Map areas recorded before 0.7.0 keep their old colors for add-on blocks
  until they are scanned again.
- Slime chunks are checked against the game's spawn rule in a local world;
  servers are untested (the rule does not depend on the world).
- Some servers may treat seeing mobs and players through walls as unfair.
- **Saved data:** a server's map, waypoints and placements follow its
  address and port; when a server is reached under another address, Saved
  data gives it its earlier data. A friend's world over a rejoin and Realms
  are untested.
- Radar mob faces are drawn from the game's own models; armor stands stay
  dots. Other resource packs' models and skins with custom head models are
  untested. A saved setting from before keeps dots; switch "Players and
  mobs as faces" on under Radar to see them.

**Schematics**

- Checked in local worlds only; servers, other dimensions and very large
  files are not verified.
- Under Vibrant Visuals ghosts lose their light-blue tint and the honey
  ghost is black.
- A ghost face next to real glass or a beacon can disappear from some angles,
  leaving the shared plane empty (L-245).
- Entity models stay in their rest pose (a wolf's tail, zombie arms) with the
  default skin, sheep wool is not drawn, and entities without a model show
  as a dashed frame. Entities are checked by type near their spot and saved
  only by type, position and facing.
- In the 3D previews parts behind some cut-out blocks (seagrass, a spawner)
  can be missing, and grass and leaves take the biome you stand in.
- **Placement assist:** checked in a local world only; servers are untested.
  A door's top or a bed's head is refused: aim at the half placed first. A
  block only in your inventory sometimes goes back after placing,
  or the first press places nothing. Flying in Creative with the button
  held can skip a ghost whose neighbor is not placed yet.

**Items**

- **All trader levels:** the locked trades are checked only in local worlds.
- **Inventory transfer:** bulk and leave-one moves are checked in chest,
  furnace, brewing stand and beacon screens, locally and on a test BDS.
  The stonecutter, the furnace and the crafting table's sides are checked in a
  local world. Other screen families, other servers and rejected moves on
  laggy servers are untested. The held-stack Shift + click and drop gestures are checked in
  a chest screen in a local world only.
- **A slot that will not move:** when the game and the server fall out of
  step (fast play, lag), an item can refuse to move. Holding that item and
  using it in the air, or placing any block, brings the server's inventory
  back.
- **Enchantment order:** checked in a local Creative world with swords, a pickaxe, a mace and
  books. Survival (the 40-level refusal and the level warning), servers and other GUI scales are
  untested. It plans with fresh books only and does not merge two books of one enchantment into a
  higher level. The cost rules were read from the anvil of 1.26.60; on another game version the
  planner says it is not checked and stays closed.
- **Paste across book pages:** checked in a local world. Servers, replacing a
  selection and the message when 50 pages are not enough are untested.
- **Recipes, Plan, Stores and Mass Craft:** checked in local worlds and on a
  local dedicated server; servers with real latency are untested, and a
  server that refuses a craft may make "Make" count rounds that were not
  made. Enchanted books, rockets and the ominous banner are listed one by
  one; other items that differ only in their data (a filled map) are one
  item in the lists. The search field takes no pasted text.

**Player**

- **Edge Guard:** checked in local worlds, on a test BDS (including server
  position corrections) and in server use. It keeps you on the edge in
  normal play; in rare cases, such as heavy lag or a very small edge margin,
  you can still drop. Other servers' anti-cheat is untested.
- **Block Restrictions:** the breaking modes will be redesigned.
- **Sneak placement:** checked in a local world and on a test BDS with both
  methods. Other servers are untested; if one pulls you back, choose
  "Crouch briefly". A tool or food in hand opens the block. Whether a
  repeater, door or sign fits where you click is not known, so they always
  sneak (a repeater clicked on a repeater does not switch it).
- **Auto Attack/Use:** whether several clicks per tick land on servers is not
  verified.
- **Hand Restock:** checked in local worlds and in everyday server use; server timing and very fast use
  or ambiguous inventory changes may skip a refill. It does not refill tools
  (Tool Protection swaps a tool before it breaks).
- **Death layout restore:** checked in local worlds; with instant respawn the
  inventory may be read as kept and nothing is restored. In use it sometimes
  restored after a death you did not expect, or in a layout that looked
  wrong; a layout now ends once the dropped items must be gone, and whether
  that stops it is being watched. On a server other players can keep the
  place loaded while you are away, so the items can be gone before the
  layout ends. Servers with latency are untested.

**General**

- **Game language:** changing the game language inside a world many times in
  a row froze the game once (the title screen does not); Lamium allows one
  change per 10 seconds in a world. The cause is unknown.
- **Skip server resource packs:** checked on a test BDS with a cosmetic pack.
  Servers whose packs add blocks, items, entities or menus will show those
  wrong. On a server that requires its packs, the game itself turns off your
  global resource packs, so the look is vanilla, not your own packs.

## Development

The repository is the source of truth for development:

- [Documentation guide](docs/README.md) indexes the docs and explains their roles.
- [Design](docs/DESIGN.md) defines accepted product and UI behavior.
- [Backlog](docs/BACKLOG.md) defines current work, ordering and model class.
- [Validation](docs/VALIDATION.md) separates compiled/tested behavior from
  behavior actually checked in Minecraft.
- [Distribution](docs/DISTRIBUTION.md) defines packaging, managed updates and
  settings-preservation requirements.
- [Agent guide](AGENTS.md) is the working manual for coding agents.
- [Contributing](CONTRIBUTING.md) covers issues and pull requests from
  outside contributors.
- [Provenance](docs/PROVENANCE.md) separates dependencies, incorporated source
  and reference-only research.

Features own their transient state and restore vanilla behavior when
disabled, leaving a world or losing input focus. Inventory actions use
ordinary game operations and verify the resulting slot contents before
continuing.

## Build

Target: Windows x64, Minecraft 1.26.60.05, LeviLamina Client v26.60.4.
Install Visual Studio Build Tools with the Windows SDK and C++ toolchain, LLVM
(clang-cl), Git and xmake. Dependencies are resolved by xmake; no sibling
project or machine-specific configuration is required.

```powershell
xmake f -a x64 -m release -p windows --target_type=client -y
xmake build Lamium
xmake build LamiumTests
xmake run LamiumTests
xmake build LamiumNativeTests
xmake run LamiumNativeTests
./scripts/Check-Package.ps1
```

Use PowerShell 7 for the package check. `xmake-requires.lock` records the
package versions and repository revisions used for Windows x64. Keep it when
cloning; review changes from `xmake require --upgrade` before committing them.

The project includes a client SDK recipe that downloads the matching
LeviLamina source headers and official release DLL with SHA-256 verification,
then generates an import library using Visual Studio's `dumpbin` and `lib`.
It does not install or bundle that runtime. See
[SDK build notes](packages/README.md).

GitHub Actions builds on Windows, runs the pure and native tests plus package
checks, and uploads a development artifact. Current main CI is exercised, but
Minecraft runtime checks still require a local installation and cannot be
proved by CI.

Use a separate launcher instance for development. Do not enable another mod
that changes the same camera or inventory behavior while testing Lamium.

## License

Copyright (C) 2026 amatouhake.

Lamium is licensed under the GNU Lesser General Public License, version 3 only
(`LGPL-3.0-only`); see [COPYING.LESSER](COPYING.LESSER) and [COPYING](COPYING).
Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
