<p align="center">
  <img src="assets/icon/lamium-icon.svg" alt="Lamium icon" width="120">
</p>

<h1 align="center">Lamium</h1>

<p align="center">
  Client-side quality-of-life tools for Minecraft Bedrock and LeviLamina Client.<br>
  No server plugin is required; a few features use an optional server side.
</p>

<p align="center">
  English · <a href="README.ja.md">日本語</a> · <a href="README.zh-CN.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a>
</p>

> [!NOTE]
> Not an official LeviMC product. Not approved by LeviMC and not associated
> with LeviMC. NOT AN OFFICIAL MINECRAFT PRODUCT. NOT APPROVED BY OR
> ASSOCIATED WITH MOJANG OR MICROSOFT. Lamium is an independent community project, published and
> maintained by amatouhake, who is responsible for it. Contact:
> [GitHub issues](https://github.com/amatouhake/Lamium/issues), or a private
> report from the repository's Security tab.

## Status

Lamium 0.12.0 is an early (0.x) release. The main settings, hotkey, HUD,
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
Night vision's light, Edge guard, Connected textures, ghost blocks) stay
vanilla; the settings screen, toggle toasts and a toast on joining a world
say which features are paused.

On servers: nearly all of Lamium runs on your client alone and needs nothing
on the server. Whether a server allows automation such as automatic clicking
or input assists is between the server and you. Check the server's rules
before using them there.

After 0.12.0, a few features also need Lamium where the world runs
([server side](docs/SERVER.md)): Look into containers, shared waypoints,
shapes and schematics, the shared map, other players' ping in the player list,
and the server's TPS and MSPT. Lamium brings that part to your own worlds and
to those you host. A dedicated server needs Lamium Server, which is not in a
release yet. While you host a world, guests with Lamium can see into its
containers too; `/lamium containers see off` stops that.

## Install

**LeviLauncher (recommended).**

1. Make an instance of Minecraft 1.26.60.05 with LeviLamina Client 26.60.8
   or later the current instance.
2. On LeviLauncher's home page, open **LeviMC Mods** under Content Download.
3. Search for `Lamium` and open it.
4. Press **Install**. The Versions tab lists earlier versions.
5. Start Minecraft, enter a world and press `L` to open Lamium Settings.

Updates and uninstalling also go through LeviLauncher; updates keep your
settings.

Lamium is the LIP package `github.com/amatouhake/Lamium`. The LIP CLI
manages server folders only (lip 0.40 refuses a client instance), so a client
installs it through LeviLauncher.

**A mod in the way of a LeviLamina update.** If LeviLauncher refuses to
update LeviLamina past 26.60.7 because an installed mod requires
`LeviLamina#client`, uninstall that mod (your Lamium settings stay in
`mods/Lamium/config/`), update LeviLamina, then install it again.

**Importing a file in LeviLauncher (first install only).** Releases after
0.12.0 also carry `Lamium-<version>-client-windows-x64.mcmod`, the ZIP's files
in the format LeviLauncher's Mods page imports. It is for an instance without
Lamium, with LeviLamina Client installed as below; LeviLauncher offers no
updates for a mod added this way. Do not import it over an installed Lamium:
"Overwrite" in LeviLauncher 1.1.0 replaces the whole `mods/Lamium/` folder, so
your settings, server waypoints and maps, and schematics are lost. To update,
extract the ZIP over the folder as below.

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

Do not mix these with an install from LeviMC Mods: a manual copy into that
Lamium folder leaves LIP's file records out of date.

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
at once. *Exp.* marks an experimental feature, still settling.

- Every setting with its default key and state, in the game's own words:
  [English](docs/settings/en.md) · [日本語](docs/settings/ja.md) ·
  [简体中文](docs/settings/zh-CN.md) · [繁體中文](docs/settings/zh-TW.md)
- How each feature is used, and its limits: [Features](docs/FEATURES.md)

Lamium's keys are its own and do not appear in Minecraft's keyboard
settings. Change them under each feature or in the Hotkeys view; new
actions start unbound.

## Known issues

Problems a player can run into, with what helps. How each feature works and
its limits are in [Features](docs/FEATURES.md); what has been checked in
game, and where, is in [validation status](docs/VALIDATION.md). Reports,
questions and translation fixes are welcome as GitHub issues; see
[Contributing](CONTRIBUTING.md) for what helps in a report and how pull
requests are handled.

**Minecraft 1.26.60.05**

- **The game does not start (`ERR_LAUNCH_GAME`):** this can happen without Lamium
  on an instance that was started once before LeviLamina was installed, because
  the loader and the launcher then patch the game in the wrong order. Installing
  LeviLamina before the first start should avoid it. To repair an instance: with
  the game closed, copy `Minecraft.Windows.exe.orig` over `Minecraft.Windows.exe`,
  run `PeEditor.exe -mb --exe Minecraft.Windows.exe --inplace` in the instance
  folder, then start it from LeviLauncher. Keep a copy of the old file.
- **Hide Offhand:** with a map in the off hand, the map is hidden but the arm
  that holds it stays drawn.
- **Schematics:** the target card shows no instrument for a ghost note block, and
  the check does not compare a note block's instrument. Real note blocks show
  theirs, and the note is still compared.

**View and HUD**

- **FreeCamera:** started while your head is inside a block, the camera keeps
  the inside-a-block view while it flies; step out of the block first. Flown
  past the edge of the loaded area, the game draws no terrain at all while
  the camera is over a chunk it has not loaded, only the sky and mobs; fly
  back in to see it again. Large terrain
  gaps after a dimension change or teleport were reported once; walking near
  reloads them.
- **Game HUD:** the boss bars' default place does not follow the
  extra padding some layouts add above them. A paper doll placed over another
  HUD element may not be shown; place it apart.
- **Item icons:** enchanted shields show no glint in Lamium's item icons
  (offhand slot, Shulker/Bundle previews, the inventory HUD).

**World**

- Some servers may treat seeing mobs and players through walls (Radar, Entity
  highlight, Block highlight's "Through walls") as unfair.
- **Waypoint light beams:** under Vibrant Visuals a beam sometimes turns
  stronger or fainter all at once.
- Map areas recorded before 0.7.0 keep their old colors for add-on blocks
  until they are scanned again.
- Radar mob faces: a saved setting from before keeps dots; switch "Faces
  instead of dots" on under Radar to see them.

**Schematics**

- Under Vibrant Visuals ghosts lose their light-blue tint and the honey
  ghost is black.
- A ghost face next to real glass or a beacon can disappear from some angles,
  leaving the shared plane empty.
- In the 3D previews parts behind some cut-out blocks (seagrass, a spawner)
  can be missing, and grass and leaves take the biome you stand in.
- **Placement assist:** a door's top or a bed's head is refused: aim at the
  half placed first. A block only in your inventory sometimes goes back after
  placing, or the first press places nothing; press again. Flying in Creative
  with the button held can skip a ghost whose neighbor is not placed yet.

**Items**

- **A slot that will not move:** when the game and the server fall out of
  step (fast play, lag), an item can refuse to move. Holding that item and
  using it in the air, or placing any block, brings the server's inventory
  back.
- **Recipes and Mass craft:** a server that refuses a craft may make "Make"
  count rounds that were not made.

**Player**

- **Swift mining and Swift placement:** a server that limits fast breaking or
  placing may put blocks back; switch them off there.
- **Sneak placement:** if a server pulls you back, choose "Crouch briefly".
- **Death layout restore:** with instant respawn the inventory may be read as
  kept and nothing is restored. In use it sometimes restored after a death you
  did not expect, or in a layout that looked wrong; a layout now ends once the
  dropped items must be gone, and whether that stops it is being watched.

**General**

- **Game language:** changing the game language inside a world many times in
  a row froze the game once (the title screen does not); Lamium allows one
  change per 10 seconds in a world. The cause is unknown.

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
