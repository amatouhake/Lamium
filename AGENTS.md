# Lamium agent guide

Lamium is a client-side quality-of-life mod for Minecraft Bedrock on
LeviLamina Client (Windows x64, C++20, clang-cl, xmake), with an optional
server side (docs/SERVER.md). This file is the
working manual for any coding agent. Read it fully before changing code.

## Where things are

- Pick work: BACKLOG.md (the index: policy, execution order, one line per
  item), then only that item's file `docs/backlog/L-<n>.md` and the feature
  document it links. The item file wins if a summary drifts.
- Document roles and the feature documents: [docs/README.md](docs/README.md).
- Shared product and UI rules: [docs/DESIGN.md](docs/DESIGN.md) (short; one
  feature's decisions are in that feature's document).
- UI mockups: [docs/demos/README.md](docs/demos/README.md) "Making a
  mockup" (start from today's screen with the kit in `docs/demos/kit/`).
- What was checked in game: [docs/VALIDATION.md](docs/VALIDATION.md).
- Machine-specific paths: `AGENTS.local.md` if present (gitignored; never
  copy it into tracked files).

A decision made in chat that affects implementation goes into the repository:
a shared rule into DESIGN.md, one feature's into its document, task choices
into the item file. Documents say what is true now: rewrite the passage that
changed, never append a dated round (shapes: BACKLOG.md "How items are
kept", docs/README.md "Feature document shape"). What was built goes in the
commit message, what was seen in game in VALIDATION-LOG.md; older text is in
git. Finished items (`docs/backlog/done/`) and VALIDATION-LOG.md are the only
records: search them (`git grep -n "L-66" docs/backlog`), never read them all.

## Talking to the user

- Reply in the user's language. Code, comments, commit messages and repo
  docs are English.
- The user tests in Minecraft; you cannot. A change to game behavior ends with
  a short in-game checklist and the build tested (commit, DLL SHA-256).
- "Builds and tests pass" is not "works in game". Do not claim runtime
  behavior nobody has seen.
- Name a backlog item with its title, never the number alone: "L-183
  Disregard selected schematic check mismatches", not "L-183". In a list
  the title may be shortened, but keep enough to tell what it is.

## Build, test, deploy

```bash
xmake f -a x64 -m release -p windows --target_type=client -y   # once
xmake build Lamium            # DLL -> bin/Lamium/Lamium.dll (+ .pdb, manifest.json)
xmake build LamiumTests && xmake run LamiumTests               # pure tests
xmake build LamiumNativeTests && xmake run LamiumNativeTests   # SDK-type tests
```

- A change in `src/common` or `src/server` also builds Lamium Server, a
  project of its own in `server/` (docs/SERVER.md); CI builds both.
- Run `LamiumTests` after every change; it must print no failures. Before
  every push run `pwsh -File scripts/Check-All.ps1`: every check CI runs
  that needs no build (game inventory, capabilities, backlog, docs, UI
  tokens, includes, lifecycle, game reads, start pages, demos, test calls), all of them
  even when one fails; push only when it passes. A change to the README's Status or Install updates the start
  pages (`README.ja.md`, `README.zh-CN.md`, `README.zh-TW.md`) with it. A change to a
  color, size, settings row or string also regenerates the mockup data
  (`xmake build LamiumDemoData && xmake run LamiumDemoData`) and the
  settings list (`xmake build LamiumSettingsDocs && xmake run LamiumSettingsDocs`).
- Deploy only when the user wants to test, with Minecraft closed: copy
  `bin/Lamium/Lamium.dll`, `Lamium.pdb`, `manifest.json` into
  `<instance>/mods/Lamium/` and report the SHA-256 of both copies. Log:
  `<instance>/mods/Lamium/logs/lamium.log`.
- Trace builds are xmake options (`--camera_trace=y`, see `xmake.lua`); never
  deploy or commit with one left on unless asked.
- Search with `git grep` or within `src tests docs`; `build/` holds SDK
  copies and a recursive grep over it takes minutes.
- Game types: SDK headers in the xmake package cache
  (`%LOCALAPPDATA%/.xmake/packages/l/levilamina-client-sdk/*/*/include/mc/`).
  Search there before guessing a name.
- Windows: use `python`, not `python3`. Files are UTF-8 (Japanese and Chinese
  in `src/client/ui/Translations*.h`); prefer the edit tool to shell rewrites.

## Architecture and rules

```
src/common           Messages between client and server side (docs/SERVER.md)
src/server           The server side: reads the world, includes nothing of the client
src/client/app       Runtime (feature lifecycle, logging, settings access)
src/client/settings  Settings struct, option catalog (Options.h), JSON store
src/client/input     Actions and default keys (Binding.h), dispatch (Actions.cpp)
src/client/ui        Settings screen and its own parts, shared widgets, layout math, translations
src/client/overlay   World-space geometry (pure) and rendering (WorldOverlay.cpp)
src/client/features  One folder per area; hooks and the area's screens live here
tests                Pure unit tests (no game types). tests-native: SDK-type tests
```

1. **Pure logic in headers, game glue in .cpp.** Layout, geometry, planning
   and state machines live in `*.h` without Minecraft types, tested in
   `tests/`. First ask "which part can be a pure function with a test?".
2. **No game pointers kept across frames**, except the client instance,
   which outlives a world: a feature may keep it while it runs and clears it
   when it stops. A pointer kept only to compare with one read this frame,
   never dereferenced, is an identity, not a kept pointer (the block source
   the schematic listener is on). Key and mouse events, focus loss and disable run on the
   client thread but between ticks (seen 2026-11-26, L-353): reading there
   is safe; never change game state there, queue the action
   (`input/CustomInput.cpp`).
3. **Every feature restores vanilla behavior** when disabled, on world exit
   and dimension change; one that holds input or changes game state also on
   focus loss, so nothing stays stuck. Draw-only changes (HUD placement and
   hiding) are decided per draw and kept while the window is unfocused. A
   lock the player switched on (Permanent sneak and sprint, Auto attack/use)
   stays on through focus loss, and an automatic item move that holds no
   input and ends by itself may finish. Each feature's answer is a line in
   docs/LIFECYCLE.md. A feature's `stop()` is idempotent and safe without a
   `start()`: Runtime stops every row, also one skipped at start.
4. **Settings**: field in `Settings.h`, entry in `Options.h`, load/save in
   `SettingsStore.cpp` (tolerate missing keys), row in `SettingsRows.h`,
   strings in all four languages. The tests catch most omissions.
5. **Actions**: append to `enum Action` and `actions` in `Binding.h` (never
   reorder; ids are saved), toggles in `ToggleAction.h`, presses in
   `Actions.cpp`. Press/Hold/Toggle is decided by the action. An action that
   does more than flip or step a setting calls a function of its feature;
   `Actions.cpp` routes. Reactions to a settings change go in
   `Runtime::save()`, per-frame play work in `app/PlayFrame.cpp`.
6. **Translations**: English, Japanese, `zh_CN` and `zh_TW` for every key;
   the Chinese files keep `Translations.h`'s order (the build checks it).
   Keep `Name: {}` labels with an ASCII ": ". See docs/TRANSLATING.md.
7. **UI** draws only rectangles and text through `src/client/ui/Widgets.h` (read
   its header comment). A control the shared files (`Widgets.h`,
   `ListViewWidgets.h`) lack goes into them, never into the screen's file or
   copied from another screen; no color literals (`Check-UiTokens.ps1`). A
   control that must look or behave unlike the shared one (another button
   look, color meaning, Esc or focus rule) is a Design question: stop and
   ask.
8. **Game dependencies**: a new hook gets an entry in
   [docs/GAME-UPDATES.md](docs/GAME-UPDATES.md) (CI checks it). A path that
   writes game memory or relies on an unverifiable meaning asks
   `versionSensitiveAllowed()` (`app/Versions.h`). Version moves follow the
   playbook there; the verified game version changes last.
9. **Engineering behavior** (DESIGN.md has the wording): bound expensive work
   per frame/tick, discard stale async results by world/dimension
   generation, confirm gameplay changes from authoritative state, and fail
   open to vanilla when a version-sensitive path cannot be verified.
10. **No identifier lists for kinds of things.** Add-ons, servers and new
    versions add items, blocks, entities and dimensions, so decide by what
    the game says about a thing: entity type families and `ActorType`
    categories, item tags and components, block states, values such as
    attack damage. Assuming only the three vanilla dimensions showed a
    custom one as Overworld and saved its placements as End ones (L-445);
    Weapon switch tells boats and minecarts by family (L-495). Where only
    identifiers can tell, keep them as one named vanilla default list, a
    setting players can edit where they may want their own (the highlight
    lists), with a comment on why no property serves. Something unknown gets
    vanilla behavior, never a guess. An exact identifier is fine where that
    one thing is the point (the ender dragon's bar, a sample, a renamed id).

## Code style

- Terse, few comments, comments explain *why*. Match the surrounding style;
  UI controls still come from the shared widgets (rule 7).
- C++20, no exceptions across hook boundaries (`noexcept` handlers catch).
  A new `catch (...)` on a path that moves items, holds input or changes
  game state logs a bounded number of times (a `TraceBudget`,
  `app/TraceLog.h`) instead of being empty.
- Tests use `check(bool, "what must hold")` in `tests/*Tests.cpp`, declared
  and called from `main` in `tests/CameraTests.cpp` (`Check-TestCalls.ps1`).
- Never copy code, strings, assets or distinctive constants from other mods.
  [docs/PROVENANCE.md](docs/PROVENANCE.md) lists reference-only projects
  (do not open their source) and where another mod may be named at all.
  Specs describe Lamium in its own terms, not "like mod X".

## Git

- Follow the user's branch and push preferences (`AGENTS.local.md`);
  otherwise work on a branch and do not push unasked.
- One logical change per commit. Subject: English, imperative, sentence case,
  no prefix, ~70 chars. Body only when the why is not obvious.
- Commit only when build + LamiumTests pass. Check `git diff --stat` first.
- After a push, look at its CI run in the background (`gh run watch`, or
  `gh run list -b main` later). A red main is fixed before anything else
  is pushed: each push to a red main sends the maintainer another failure
  email. A run that is still going holds nothing: push, deploy and report
  without waiting for it (a newer push cancels the older run, so only the
  newest run's result counts). A night or other branch is merged only
  while its CI is green. Pushes build only main and tags: a branch without
  a pull request builds with `gh workflow run build.yml --ref <branch>`. A
  pull request that changes only documents runs the no-build checks instead
  of the build.
- To check several pull requests in game at once, give them the `playtest`
  label (`gh pr edit <n> --add-label playtest`; `--remove-label` takes one
  out). CI rebuilds the throwaway branch `playtest` (main plus every
  labelled PR, oldest first) whenever one of them or main moves, and starts
  Build and test on it, whose artifact is the DLL.
  - What it holds: `git log --oneline --merges origin/main..origin/playtest`.
    A PR left out for a conflict is named in the summary of the latest
    Playtest branch run (`gh run list -w playtest.yml`). A conflict with
    main is fixed on the PR's own branch (merge main into it); one with an
    earlier labelled PR waits until that PR is merged.
  - Local build (a trace build too): in a separate detached worktree, so a
    shared checkout keeps its branch. `git fetch origin playtest`, then
    `git worktree add --detach ../lamium-playtest origin/playtest` once
    (later `git -C ../lamium-playtest switch --detach origin/playtest`);
    configure, build and deploy there as usual. Never commit there or base
    work on `playtest`.
  - The game result in VALIDATION-LOG.md names the playtest commit and its
    PRs. After the check, fast-forward main to it (`git push origin
    playtest:main`, only while main has not moved) or merge the PRs one by
    one.
- Other sessions may share this checkout: stage only your own files and
  hunks (never `git add -A`), and before a deploy make sure no other
  session deployed minutes ago, so one build does not overwrite another's.
- Update the relevant docs in the same or next commit, as the current state.
  A game result goes on top of VALIDATION-LOG.md (build, hash, what was and
  was not seen) and overwrites the feature's VALIDATION.md row. A finished item's file moves to
  `docs/backlog/done/` (and its line to the top of its kind's list, linked
  from BACKLOG-DONE.md); what is left for
  the release goes to `docs/backlog/pre-release-checks.md`.

## When to stop and escalate

Stop, write down what you found, and hand back to the user when:

- The task is **Design** or **Research** in BACKLOG.md, or leaves a
  user-visible choice open. Do not decide product/UX questions.
- A game function is not in the SDK headers, or one hook approach failed
  twice at runtime.
- A fix would change the settings format, action ids, or delete user data.
- Two build/test attempts in a row fail for reasons you do not understand.
- The change touches more than ~5 files outside the task's listed files.

Hand-back note: goal, commits, what you observed, the open question, your
best next guess.
