# Distribution and managed updates

This document defines Lamium's packaging and update contract.

## Current status

Lamium is a Windows x64 package for the client. Lamium Server, for dedicated
servers ([SERVER.md](SERVER.md)), is built by CI and in no release yet. The repository carries a LIP
format 4 `lip.toml` (it replaced the LIP v3 `tooth.json` after 0.10.0), and
levimc.org/mods lists Lamium. In LeviLauncher an
update (0.1.2 -> 0.1.3) kept user settings, and uninstall removed the package
files but left `config/`, `logs/` and empty directories such as `licenses/`
(VALIDATION-LOG.md, 2026-09-28). LIP CLI is not checked.

How packages get listed (sources read 2026-11-30):

- levimc.org/mods reads every registered repository's semver `v*` tags and the
  manifest at each tag, `lip.toml` or `tooth.json`
  (`levimc.org/api/v4/mods/<id>/index.json` names the file per version).
  Authors have no registration step; Lamium is registered. Prerelease semver
  tags count; the GitHub pre-release flag is not consulted.
- The old registry `lipr.levimc.org` (`LiteLDev/lipr`) is now built from
  levimc.org and keeps only `tooth.json` versions: its indexes stop at
  LeviLamina 26.60.7 and Lamium 0.9.0.
- LeviLauncher reads the LeviLamina dependency range to judge compatibility
  with the instance and resolves it with lip, so the range in `lip.toml`
  gates installs, not only display. LeviLamina 26.60.8 and later are
  `lip.toml` packages without a `client` variant (the client build is in the
  default variant), and lip treats `LeviLamina#client` and `LeviLamina` as
  two builds of one package. Seen 2026-11-30: an installed BarelyEnoughItems
  beta requiring `LeviLamina#client 26.60.*` (its files already gone) made
  the update from 26.60.5 to 26.60.10 fail; with that record removed by hand
  from `.lip/state.json` it went through, and Lamium 0.9.0 (also
  `LeviLamina#client 26.60.*`) then installed on 26.60.10, so lip falls back
  from `#client` to the bare package for a new install. On 2026-12-01 the
  update from 26.60.10 to 26.60.12 went through with Lamium 0.9.0
  installed, and LeviLauncher then updated it to 0.10.1, kept as
  `Lamium#client` (settings kept). `lip.toml` depends on the bare
  LeviLamina from 26.60.8 on, as LeviLamina's own manifest asks, and has a
  `client` variant identical to the default one so that installs made as
  `Lamium#client` keep updating.
- The listing icon is `lip.toml` `info.logo`: the raw GitHub URL of
  `assets/icon/lamium-icon-512.png` on main (L-72). The index reads the
  manifest from a tag, so a new icon URL shows after the next tag. The
  PNG comes from the SVG master through `scripts/Export-Icon.ps1`; re-run it
  and commit both when the SVG changes. The release ZIP carries no icon.
- LeviLauncher installs, updates and uninstalls packages through the
  LIP daemon (`internal/mcservice/lip_package.go`), not by overwriting the
  mod folder.

## Distribution channels

Recommended order (L-65, 2026-09-28):

1. **LeviLauncher / levimc.org** — recommended discovery and install/update path.
2. **LIP CLI** — not a client path: lip 0.40 refuses a workspace whose state
   records the client side (seen 2026-11-30); it manages servers only.
3. **GitHub Releases ZIP** — manual install and recovery fallback.
4. **GitHub Releases `.mcmod`** — the same files for LeviLauncher's mod
   import, for an instance without Lamium only (below).

These channels must publish the same Lamium build for a given version.

What importing the `.mcmod` does (LeviLauncher source read 2026-12-24, not
tried in the launcher):

- 1.1.0's import button lists `*.mcmod` first and a ZIP only under "All
  files"; the 1.2.0 betas list both. A `.mcmod` is a ZIP with the mod's
  `manifest.json` at its root (lip-package(7), "Local paths"). A `lip.toml`
  there would make it a LIP package, which failed in LeviLauncher before
  1.2.0-beta.7, so it holds none.
- 1.1.0 unpacks it into `mods/Lamium/` without a LIP record, so it gets no
  updates. When the folder exists it asks, and "Overwrite" replaces the whole
  folder: `config/`, `logs/` and `schematics/` are deleted. The ZIP imported
  there does the same. The READMEs therefore offer the import for a first
  install only.
- 1.2.0-beta.7 records it as `levimc.internal/mcmod/Lamium`, apart from
  `github.com/amatouhake/Lamium`: no updates from LeviMC Mods, and either one
  is refused while the other owns the files. It also takes over a
  `mods/Lamium/` no package owns (a hand-made copy, or 1.1.0's import) with
  every file then in it, `config/` included, so a later import or uninstall
  deletes those files.

## Package ownership

Package-owned files are files shipped by the release archive and managed by the
installer. Runtime-owned files are created or changed after installation and
must not be replaced by an ordinary update.

Package-owned examples:

- `Lamium.dll`
- `manifest.json`
- `COPYING`, `COPYING.LESSER`
- `THIRD_PARTY_NOTICES.md` and bundled license texts
- static resources intentionally shipped with Lamium

Runtime-owned examples:

- `config/`, including `config/settings.json`
- `logs/`
- `schematics/`, the user-created/imported structure library
- per-server waypoint, map and schematic-placement data under `config/`
- local-world `lamium/` sidecars (shapes, waypoints, placements and map data),
  outside the installed package directory

Feature storage contracts are in [OVERLAYS.md](OVERLAYS.md), [MAP.md](MAP.md)
and [SCHEMATIC.md](SCHEMATIC.md). These remain user data unless a feature
explicitly defines a migration owned by Lamium.

Release archives must not contain runtime-owned state. The package check already
rejects `config/` and `logs/`.

Prefer leaving runtime-created files outside package ownership. Use explicit
preservation metadata only if managed-update validation proves that the normal
ownership model is insufficient.

Current LIP (`futrime/lip`, source read 2026-09-28) records each file it
places. An update uninstalls the old version and installs the new one, and
uninstall deletes only the recorded files, so runtime-created `config/` and
`logs/` survive by design. `preserve_files` only exempts package-placed files
from that deletion and is matched against the file name, not the path; it is
not a way to protect runtime-created settings. LeviLauncher's own LIP daemon
behaved this way in the 2026-09-28 update and uninstall checks.

## Other mods

Lamium is not a base for other mods (maintainer 2026-11-30):

- No code API, and Lamium does not host other mods' settings or keys; each
  mod keeps its own settings screen.
- When a feature could take input from other mods, start with nothing. On a
  real request, first check whether the game can carry it (a tag the other
  mod sets on its own block or item), else read a data file the other mod
  drops in.
- `config/settings.json` is Lamium's own storage, not an interface: other
  mods may read it, but its keys may change in any version.

## Version and asset contract

A release is valid only when these agree:

- Lamium version in `xmake.lua` and in `server/xmake.lua`
- `lip.toml` version
- Git tag `v<version>`
- release asset `Lamium-<version>-client-windows-x64.zip`
- import asset `Lamium-<version>-client-windows-x64.mcmod`
- symbols asset `Lamium-<version>-client-windows-x64.pdb.zip`
- the version shown by the built mod

The archive contains a top-level `Lamium/` directory that installs to
`mods/Lamium/`. From 0.2.0 it holds no `Lamium.pdb` (L-135, decided
2026-10-11): the symbols were about 90% of the archive and only matter for
crash addresses, so LIP, LeviLauncher and a manual install get the DLL alone,
and `Lamium.pdb` is released beside it, compressed, in the symbols asset. To
read a crash address, unzip it next to the DLL of the same version.

The `.mcmod` (after 0.12.0) holds the same files without the top-level
`Lamium/` directory. `lip.toml` keeps pointing at the ZIP.

`lip.toml` declares Lamium as a Windows x64, client-only package and pins
the supported LeviLamina Client range. Compatibility changes must update the
manifest and user-facing support text together.

`scripts/New-ReleaseArchive.ps1` checks these (the tag only when CI runs on a
tag push), checks the `lip.toml` variants (the default and its identical
`client` copy), asset URL and placement, and builds the
release asset into `bin/release/` with `/` entry separators, the top-level
`Lamium/` directory, no runtime state and no PDB. It builds the `.mcmod` the
same way and checks that both hold the same files. It then checks that the
package's `Lamium.pdb` belongs to the DLL inside the archive (the same debug
GUID and age, `scripts/PdbIdentity.ps1`) and writes the symbols asset beside
it. CI runs it on every push, so drift fails before or at the tag.
`scripts/Check-Package.ps1` checks the same for the package folder.

## Managed update requirements

A normal managed update must:

- replace package-owned files with the new release;
- preserve runtime-owned settings and user data;
- not restore removed defaults over explicit user choices;
- not require moving Lamium settings to a nonstandard location merely to make
  updates safe;
- fail clearly rather than partially replacing the package.

Configuration migration remains Lamium's responsibility when the settings
schema itself changes. Package management preserving a file does not make an
old schema valid.

## Validation matrix

Run this in a dedicated LeviLauncher instance, never the development instance,
with two versions already in the registry. It passed for LeviLauncher on
2026-09-28 (0.1.2 -> 0.1.3, VALIDATION-LOG.md); repeat it when packaging, installer
behavior or compatibility metadata changes.

Minimum validation:

1. Clean managed install.
2. Launch Minecraft and open Lamium Settings.
3. Change at least one saved setting and one key binding.
4. Close Minecraft normally.
5. Update to a newer Lamium package through the same managed path.
6. Confirm `config/settings.json` is still present and the changed values load.
7. Confirm the new Lamium DLL/version is active.
8. Confirm package notices and static files match the new release.
9. Confirm uninstall behavior is understood and does not accidentally promise
   preservation or deletion of user data that the package manager does not
   actually provide.

Run the install/update check through LeviLauncher.

Also keep the manual ZIP path usable as a fallback.

## Release flow (L-298, from 0.4.0)

Release assets are built by CI from the tag, not on a local machine:

1. Smoke-test the commit to be released in game with its CI development
   package (`Lamium-windows-x64-<sha>` on the commit's Actions run), not a
   local build.
2. Tag that commit `v<version>` and push the tag.
3. The tag's `Build and test` run builds, tests and checks the package, runs
   `New-ReleaseArchive.ps1`, and its `draft-release` job creates a draft
   release "Lamium <version>" with the ZIP, the `.mcmod` and the symbols ZIP
   attached. The draft body starts with the one-line description and the
   notices; a hidden comment gives the commit, the run and the three assets'
   SHA-256, and the run summary the SHA-256.
4. Write the release notes under the notice and publish the draft. Re-running
   the job replaces the assets of a draft but refuses a published release.

The tag's build is a fresh build of the tested commit, so its DLL bytes may
differ from the development package that was smoke-tested. If that matters
for a release, install the draft's ZIP before publishing. The tag is public
once pushed (the mod index picks it up), so publish the draft promptly.

## Release checklist integration

Before publishing a managed release:

- build and tests pass;
- `scripts/Check-Package.ps1` passes;
- `scripts/New-ReleaseArchive.ps1` passes, and the ZIP, the `.mcmod` and the
  symbols ZIP it writes to `bin/release/` are the three assets attached to the
  GitHub release; from 0.4.0 the tag's CI run attaches them (Release flow above).
  Do not zip by hand: hand-made Windows archives, 0.1.1-0.1.3, stored `\`
  separators;
- the pushed tag is `v<version>`, and its CI run passes;
- release notes call out settings-schema migrations when one exists;
- release notes start with the one-line description, then the
  independent-project notice from the README as a quote, then the supported
  versions (maintainer, 2026-11-01: the notice must be prominent, not first)
  ("Not an official LeviMC product. Not approved by LeviMC and not associated
  with LeviMC. NOT AN OFFICIAL MINECRAFT PRODUCT. NOT APPROVED BY OR
  ASSOCIATED WITH MOJANG OR MICROSOFT."), as LeviLamina's and Minecraft's
  usage guidelines ask for every listing and description; `lip.toml`'s
  description carries both for levimc.org and LeviLauncher;
- the release's VALIDATION-LOG entry names the tag's CI run and the assets'
  SHA-256, since THIRD_PARTY_NOTICES tells users a release is built from its
  tag. Releases up to 0.3.1 were attached by hand and did not record where
  they were built;
- a managed-update smoke test is repeated when packaging, installer behavior or
  compatibility metadata changes.

Runtime Minecraft checks remain separate from package validation. A package can
install correctly and still contain a gameplay regression.
