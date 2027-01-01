# Game updates: dependencies and playbook

What Lamium relies on in Minecraft Bedrock and LeviLamina, and what to do
when either updates (BACKLOG L-137). The inventory below is checked against
the code by `scripts/Check-GameInventory.ps1` (CI runs it): every file with a
hook is listed with exactly its hooks, so a new hook cannot land without an
entry here.

## What breaks on an update

- **Caught by a rebuild.** Hooks name game functions through the SDK, and
  member layouts come from the SDK headers, regenerated for each game
  version. Rebuilding against the new SDK follows moved members; removed or
  retyped functions and members fail to compile. An old Lamium on a new game
  does not load: `lip.toml` pins LeviLamina to the 26.60 series, and LeviLamina is
  tied to one game version.
- **Not caught by a rebuild.** A member or field whose *meaning* changed
  (vertex streams, light texture fields, fog values, packet contents), a
  different render or input order, material and texture names looked up as
  strings, SDK header mistakes, and a different game executable under the
  same loader. These are listed as **Meaning** below and checked in game.

Only one place hard-codes a layout outside the SDK: `StackClassifier.cpp`
compares an item's first pointer with `ShulkerBoxBlockItem`'s exported
vtable (the MSVC object layout; checked in game when sorting).

## Version-sensitive capabilities (gates)

A path that writes game memory or relies on a meaning a rebuild cannot check
asks `versionSensitiveAllowed(capabilities::Id::...)` (`app/Versions.h`).
`app/Capabilities.h` owns the typed definitions, feature/partial-loss mapping,
compatibility policy, runtime stage and reason. All native adapters use one
loader policy: series 26.60, minimum patch 4; later patches do not need an
allowlist edit. This is not a promise that a patch cannot break an ABI: each
adapter retains its target, ownership and contract checks.

`lip.toml` depends on `>=26.60.8 <26.61.0`: the series, from 26.60.8, the first
LeviLamina that is a lip.toml package (its client build is in the default
variant; the default variant of 26.60.7 and older is the server build). So
LeviLauncher installs need 26.60.8, above the minimum patch; a manual install
still runs from the minimum, which the README states. `Check-Capabilities.ps1`
requires the range to stay in the series and start no lower than the minimum.
On a patch below the minimum gated capabilities stay vanilla, and whether the
DLL loads there at all is unchecked.

The minimum may stay below the SDK the DLL is built against only while every
LeviLamina symbol Lamium imports exists in that older loader:
`scripts/Check-LoaderImports.ps1 -Loader <LeviLamina.dll> ...` compares
them, and `Check-Capabilities.ps1` requires the record below for the current
SDK and minimum. The check covers symbol names, not the layout of
LeviLamina's own types.

- 2026-10-26: SDK 26.51.8 imports checked against loader 26.51.5, and
  26.51.7 (official client release DLLs; 68 imports, none missing).
- 2026-11-04: SDK 26.60.0 and minimum loader 26.60.0 are the same version,
  so no import check is needed.
- 2026-11-06: SDK 26.60.3 and minimum loader 26.60.3 are the same version. The
  minimum rose because book paste links through bedrock-runtime-data
  v26.60.5-client.9 and was only seen working there (L-259).
- 2026-11-07: SDK 26.60.4 and minimum loader 26.60.4 are the same version. The
  minimum rose because 26.60.4 fixes the crash log at exit (L-314,
  LeviLamina#1869), so the README no longer lists it; bedrock-runtime-data is
  v26.60.5-client.11.

The shared verified Minecraft executable is 1.26.60.05, checked in game on
2026-11-04 (L-305). An unverified
executable or unsupported loader prevents probing and use of sensitive paths.
The catalog can name a separately reviewed executable build per capability,
without widening the others. No such exception is currently enabled.
`--unverified_game=y` forces all game-sensitive capabilities to stay vanilla,
including reviewed exceptions; version-independent paths remain available.

Settings are intent, not availability. Runtime stages are Waiting (first
applicable context), Ready, Stopped and Failed, with typed reasons. Hook-based
adapters publish readiness after attachment; lazy adapters such as FreeCamera
terrain wait for their native check. Direct SDK paths do not invent an extra
render prerequisite. Missing world/player/target data merely skips that call;
it does not create a permanent failure. Failure latches until an explicit
restart, and failed hook cleanup requires a process restart. The registry
describes adapter availability, not the outcome of every operation: a failed
language-change request, an unreadable texture or a failed individual draw
keeps its existing local result/fallback and does not permanently disable a
valid adapter. Durable hook/target/contract failures do.
The registry
keeps only owned atomic values, no game pointers; successful hot-path checks
do not log, allocate strings or take a mutex.
Night vision, repeated trading, Connected textures and server-pack skipping
can roll back a partial start behind their shared gate: a startup failure
leaves those adapters unavailable while Lamium and its settings UI continue.
Failures of critical input/render foundations retain the existing full
startup rollback; this catalog does not make an unsafe partial foundation
usable.

Execution and UI read this same registry. `PausedFeatures.h` derives its
feature list and loss level from the catalog; it only projects selected
settings for notices. Settings suffixes/header, full description help and
version tooltips reflect real failures even on the verified game. Waiting
appears as waiting in help, not as a paused warning. World-entry and new
runtime-failure notices explain requested affected features, without repeating
unchanged results. Every production capability needs a translated name/reason
and a row below. `scripts/Check-Capabilities.ps1` checks this inventory and
the package/SDK loader-policy alignment in CI.

| Capability (log name) | Where | Stays vanilla | Still works |
|---|---|---|---|
| FreeCamera terrain (native culler request) | `FreeCameraCulling.cpp` | underground terrain hidden as vanilla culls it | FreeCamera itself |
| Connected textures (chunk mesh vertices) | `ConnectedTexturesHooks.cpp`, `ConnectedSprites.cpp` | glass with borders | the setting (no effect) |
| Block highlight (chunk section marks) | `BlockHighlightHooks.cpp` | no glow | the key, list and setting (no effect) |
| Night vision (light texture data) | `NightVision.cpp` (also the vision description under Vibrant Visuals and the play screen's effect question) | vanilla light | the key and setting (no effect) |
| Edge guard (movement request) | `EdgeGuard.cpp` (movement request and move vector), `EdgeGuardHistory.cpp` (replay input capture) | vanilla movement and history capture | the setting (no effect) |
| Edge guard (replay capture) | `EdgeGuardHistory.cpp` | vanilla replay capture | ordinary movement guarding |
| Repeated trades (trade row handlers) | `RepeatTrades.cpp` | vanilla single trading | the setting and key |
| Item Transfer (native slot routes) | `TransferRoutes.cpp`, `TransferSession.cpp` | no new gestures, drops or additional screens; no native hover/route filtering | the original four gestures in ordinary storage and inventory screens |
| Hide effects (fog and camera medium) | `HideEffects.cpp` `MediumFogVisibility` | water/lava/powder snow fog, distance fog | the other hide effects |
| Hide effects (weather densities) | `HideEffects.cpp` `WeatherVisibility` | rain and snow drawn | the other hide effects |
| Hide effects (portal screen) | `HideEffects.cpp` `PortalScreenVisibility` | the purple Nether portal screen | the other hide effects |
| Hide nausea (overlay mesh) | `HideEffects.cpp` nausea hooks | nausea swirl drawn | the effect icon and the rest |
| Schematic ghost blocks (block tessellation) | `GhostRenderer.cpp`, `Preview.cpp` | no ghost blocks, block actors or 3D preview, no in-world mistake outlines (built with the sections) | frames, the Check list, materials, saving, map marks |
| Schematic piston ghosts (piston actor state) | `GhostActors.cpp` (`PistonBlockActor` progress and state) | piston ghosts as loaded from the file | the rest of the ghosts |
| Schematic check (shulker box facing) | `GhostVerify.cpp` (`ShulkerBoxBlockActor::mFacing`) | a shulker box judged by its block alone | the rest of the check |
| Schematic entity models (actor renderers) | `GhostMarks.cpp`, `Preview.cpp` | missing entities as dashed frames, no preview entity models | everything else |
| Game language (native apply) | `GameLanguage.cpp` | no in-world language list; vanilla title-screen Settings > Language | everything else |
| Skip server resource packs (pack stack packet) | `ServerPacks.cpp` | server packs applied as vanilla | the setting and key (no effect) |
| FreeCamera hide (hotbar control) | `FreeCameraHide.cpp` `FreeCameraHud` (the hotbar control's visibility, restored after the draw) | the hotbar stays drawn in FreeCamera | hiding the hand and the whole HUD |
| Fake offhand (item use targets) | `FakeOffhand.cpp` `targetUse` (planter component by name, copper fields, `canBeFertilized`, `isRailBlock`) | the primary item keeps priority on blocks as before L-189 | air checks, the rest of Fake offhand |
| Chat position (HUD control positions) | `ChatPosition.cpp` | vanilla chat position | the setting, key and layout preview; the other parts of Game HUD |
| Scoreboard position (HUD control positions) | `ScoreboardPosition.cpp` | vanilla scoreboard position | the setting, key and layout preview; the other parts of Game HUD |
| Boss bar position (HUD control positions) | `BossBarPosition.cpp` | vanilla boss bar position | the setting, key and layout preview; Hide boss bars; the other parts of Game HUD |
| Paper doll position (HUD control position) | `DebugVanillaHud.cpp` `DollPlacement` (the `hud_player` control's cached position and size, restored after the draw) | the doll where the game puts it | the setting, key and layout preview; hiding the doll; the other parts of Game HUD |
| Paper doll always shown (doll renderer fade time) | `DebugVanillaHud.cpp` `dollAlways` (`HudPlayerRenderer::mRenderTime` set to 1 before the draw) | the doll fades as vanilla | the setting and key (no effect); placing and hiding the doll |
| FreeCamera hide (hand pass) | `FreeCameraHide.cpp` | hand drawn | FreeCamera and independent HUD paths |
| FreeCamera hide (HUD pass) | `FreeCameraHide.cpp` | whole HUD drawn | FreeCamera and hand hiding |
| Hide effects (particle passes) | `HideEffects.cpp` | particles drawn | independent hide selections |
| Hide boss bars (boss bar passes) | `HideEffects.cpp` `BossBarPosition.cpp` | boss bars drawn | Hide effects; boss bar placement; the other parts of Game HUD |
| Schematic ghosts (blended pass) | `GhostRenderer.cpp` (below 100% opacity also skinless entity faces in its sorted mesh, with a white concrete quad's vertex streams) | no blended ghost pass; entity ghosts in the ghost pass | ordinary ghosts and checking |
| Schematic ghosts (actor lighting) | `GhostActors.cpp` | vanilla ghost actor lighting | ghost rendering and checking |
| Schematic pick (creative inventory give) | `GhostPick.cpp`, `InventoryMove.cpp` (`giveCreative`) | a creative ghost pick of a block not carried does nothing | picks of carried blocks, survival picks |
| Sneak placement (use gate and sneak state) | `SneakPlacement.cpp` | every use goes through the game's own sneak state | the setting and key (no effect) |
| Schematic placement assist (faked look, hit result and placement) | `PlacementAssist.cpp` | using a block on a ghost is vanilla | the setting, key and HUD line (no effect) |
| Note block pitch (level sound events) | `NoteSounds.cpp` | a note block's pitch on the target card stays at the note the world loaded with | the instrument and every other block entity row |
| Ghost note block instrument (block instrument component) | `TargetInfo.cpp` `appendGhostInstrument` (`BlockInstrumentComponent`: [0] for a note block under the block, [1] for one on it; held back by L-305, also in the check's comparison) | a ghost note block shows no instrument row | real note blocks, every other row |
| Paste across book pages (page model and caret) | `BookPaste.cpp` (`PageContent::mText`, `TextEditContext::mCaret` and `mSelection`) | a paste works as in vanilla | everything else |
| Enchantment order (enchantment costs and anvil screen) | `EnchantOrderGame.cpp` (`Enchant::mFrequency` as the cost class, `AnvilContainerManagerController::mCost`, the `anvil_screen` name, its `root_panel` box and the `anvil_input_items` / `anvil_material_items` collections) | the planner screen says it is not checked on this game, and nothing is drawn beside the anvil | everything else |
| Bundle box (the game's bundle panel hidden) | `Inspection.cpp` `BundlePanelHide` (the `bundle_cursor_tooltip` control's visibility, restored after the draw; `ActiveBundleData`'s selected index and cached layout read as the panel's cells) | the game's bundle panel alone, no Lamium box | shulker box grids, the other previews |
| Hitboxes (Ender Dragon parts) | `WorldOverlay.cpp` `dragonParts` (`EnderDragon::mHead`, `mNeck`, `mBody`, `mTail1`..`mTail3`, `mWing1`, `mWing2`, world-space boxes, L-30) | the dragon drawn as one white box with an eye and look line | every other hitbox |
| Beacon range (a beacon's pyramid level) | `BeaconRange.cpp` (`BeaconBlockActor::mNumLevels`; the nearest one from `BlockSource::fetchBlockEntities`, L-173) | the Beacon range key makes no shape and says the level can't be read | Shapes, every other key |
| Swift mining (post-break cooldown) | `MiningSession.cpp` `destroyCooldownImposed` (`GameMode::mNoDestroyUntil` read as the post-break cooldown, L-493) | breaking stays at the game's pace, Swift mining does nothing | the destroy calls themselves (Tool switch, Tool protection, Breaking restriction) |
| Swift placement (held build delay scale) | `SwiftPlacement.cpp` `SwiftPlacementContinue` (`GameMode::$continueBuildBlock`'s `buildDelayScale` shortened; `mLastBuildTime` read for the log, L-59) | placing stays at the game's pace, Swift placement does nothing | single placements, every other held build rule |
| Placement restriction (hit result and build context of a held placement) | `PlacementRestriction.cpp` `PlacementRestrictionContinue` (the level's `HitResult` and `GameMode::mBuildContext` set to the chosen neighbor face for one `continueBuildBlock` call and put back, as Placement assist's `AsClicked`; a block's slab kind, `minecraft:vertical_half` and count states read from its serialized states to tell where a click lands, L-15) | held placement is vanilla, the restriction does nothing | Breaking restriction, the shape key and wheel |
| Shulker box item in its slot (slot item renderers) | `ShulkerSlotItem.cpp` `ShulkerSlotCorner` (`InventoryItemRenderer::mItemInstance` as the drawn item's kind; the owner `UIControl`'s `mCachedPosition`, `mSize`, `findAllCollectionIndices` and `findCollectionIndex`; the real stack from `ContainerManagerController::getItemStack` or the player's inventory, L-494) | no corner icon and no fullness bar (L-514) in the game's slots | the Inventory HUD's, every preview |
| Lines in the game's tooltip (its text and box) | `Inspection.cpp` `DrawnText` (`HoverTextRenderer::mContent`, `mFormattedContent`, `mBoxDimensions`, `mOffset` and `mLayer`'s size and quads, written for the draw only and restored, L-516) | the game's own tooltip: none of Lamium's lines, a shulker box's own contents list | tips Lamium draws itself, every other preview |
| Item details (item data reads) | `Inspection.cpp` (`Item::mTags`, `ItemStackBase::mUserData`, `Item::mMaxUseDuration`, burn and use times in the item's components, `getCooldownDuration`, the suspicious stew's effect) | the tooltip has no stew effect, property values, ID, tags or NBT lines | the game's tooltip, durability numbers, food values; the work penalty line has its own row |
| Map colors of add-on blocks (block material instances) | `Minimap.cpp` `topMaterial` (the game's `type_id<void, BlockMaterialInstancesComponent>` id, resolved by name with `SymbolView`, `BlockComponentStorage::_findComponentBase` on the state then the type, `mMaterials` "up"/"*" and their `mTextureName` and `mTintMethod`, resolved with `BlockGraphics::getTextureUVCoordinateSet`) | an add-on block whose `BlockGraphics` texture is missing is drawn in the game's map color | every other map color, vanilla blocks |
| English Search (enchanted books' enchantments) | `EnglishSearch.cpp` `storedEnchantNames` (`constructItemEnchantsFromUserData`, `Enchant::mEnchants`, `mEnchantType`, `mDescription`, `mStringId`) | Creative search does not find an enchanted book by its enchantments' names | English names and IDs of items, the book's own name |
| Work penalty line (an item's anvil uses) | `Inspection.cpp` (`ItemStackBase::getBaseRepairCost` read as the anvil surcharge) | item tooltips carry no work penalty line | the game's tooltip, Item details' other lines |
| World map colors of add-on blocks (block material instances) | `Minimap.cpp` `topMaterial`: the read of the row above, named for the world map's recording | as the row above | as the row above |
| Recipes and the plan (the client's recipe table) | `recipes/RecipeSnapshot.cpp` (`Level::getRecipes`, `Recipes::mRecipes`, each `Recipe`'s `mMyIngredients`, `mResults`, `mPriority`, `mWidth`, `mHeight`, `isShapeless` and `isMultiRecipe`, an ingredient through `ItemDescriptor::mImpl`'s `getType`, `getItem`, `getFullName` and `forEachItemUntil`), asked for by `recipes/RecipeService.cpp` when the item list, a recipe view or Mass craft wants the table | the item list, recipe view, plan and stores do not open beside item screens, and Mass craft does not start | the schematic Materials tab and its hand-over to the plan, every other feature |
| Counted places (an open container's position and its paired chest) | `recipes/RecipePlaces.cpp` (the screens named `small_chest_screen`, `large_chest_screen`, `barrel_screen`, `shulker_box_screen` and `ender_chest_screen`; `ContainerScreenController::mBlockPos` and `mEntityUniqueID`, class-layout reads; the collection `container_items`; for a double chest `ChestBlockActor::mLargeChestPaired` and `mLargeChestPairedPosition`, else the one neighbour of the same block; to drop a store whose block is gone, `LevelChunk::mLoadState` and the block's type name). What a bundle holds is read outside this capability, as the bundle preview reads it (`BundleHelper::getItemStackFromBundle` in `schematic/SchematicItems.cpp`) | no container is noted or offered as a store, and none is dropped; what was noted before still counts | the plan, the lists and the recipe view |
| Search highlight (the screen's slot controls) | `recipes/SlotHighlight.cpp` (the visual tree's controls from `VisualTree::mRootControl`, for a small square control `UIControl::findAllCollectionIndices` for its collection's name and `findCollectionIndex` for its cell (the index the first passes its callback is not the cell's, the removed `slot_trace` build 2026-11-21); the stack through `ContainerManagerController::getItemStack`) | no slot is darkened | the search, the list and the button |
| Taking items out in creative (the creative list's cells) | `recipes/CreativeTake.cpp` (the crafting screens' `creative_output_items` and `recipe_search` collections, a cell's stack through `ContainerScreenController::_getVisualItemStack`, the virtual `ContainerModel::refreshContainer(true)` on `recipe_search`'s model (`ContainerController::mContainerModel`), which fills it with every creative entry the game's own search lets through, and `_handleTakeAmount` / `_handleAutoPlace` on that cell, which the server sees as `CraftCreative`; the removed `creative_trace` build 2026-11-24) | Shift + a press in "All" and the favorites shows the recipes or places, and the take keys do nothing | everything else of the item list |

## Playbook for a new Minecraft or LeviLamina version

1. **SDK bump.** Update `packages/levilamina-client-sdk.lua` and the
   `add_requires` version in `xmake.lua`, `lip.toml`'s LeviLamina range
   and the game versions in README.md ("Supported: Minecraft Bedrock" with
   the full build number, install steps, Target); refresh
   `xmake-requires.lock`. Lamium Server moves with it:
   `packages/levilamina-server-sdk.lua`, `server/xmake.lua`, its lock, and
   the versions in SERVER.md.
2. **Build.** `xmake f ... -y`, `xmake build Lamium`, `LamiumTests`,
   `LamiumNativeTests`. Fix compile errors: they are the removed or retyped
   functions and members. Run `scripts/Check-GameInventory.ps1` and
   `scripts/Check-Capabilities.ps1`. Update the shared loader series/minimum
   together with the SDK and package, never a feature-local patch list; to
   keep an older minimum, run `scripts/Check-LoaderImports.ps1` against that
   loader's DLL and record the result under the gates above. Build Lamium
   Server too (SERVER.md).
3. **Fail-open first.** Before widening anything, run the new game with the
   normal build: every gated capability must log "stays vanilla" and the
   game must not crash. Smoke-test the features without gates (the inventory
   below) in a local world.
4. **Check the meanings.** For each **Meaning** entry below, do its in-game
   check on the new version (VALIDATION.md names the cases). Record results
   in VALIDATION-LOG.md with the game version.
5. **Widen the verified version** (`verifiedGame` in `app/Versions.cpp`)
   only after the gated capabilities' checks pass; if one fails, keep the
   old version, or record a separately reviewed `verifiedBuild` for the passing
   capabilities in the shared catalog. Until then `scripts/New-ReleaseArchive.ps1` warns on every build
   and refuses a tagged release: the SDK's game version (LeviLamina
   `26.51.x` targets Minecraft `1.26.51`) and README's full supported version
   must match it.
6. **Release** as usual (DISTRIBUTION.md); the release notes name the game
   version.

Since 26.60 most game functions in the SDK are marked `MCNAPI`: declared but
not linkable. A link error names them; `LiteLDev/mcapi-requests` is where a mod
asks for them, with the mangled names from the linker. A granted function turns
`MCAPI` in a later SDK's headers and links through prelink's
`bedrock_runtime_api.lib`, not `LeviLamina.dll`'s export table, so check it by
linking. `LAMIUM_MCAPI_PENDING` in `xmake.lua` holds back what still waits for
one (L-305).

Trace options are not built in CI, and some do not link: with the kept
`research_trace`, `restock_trace` and `edge_trace` on, 16 game symbols the
SDK does not export were unresolved (2026-11-26; `edge_trace` left with
L-406). Build the one you need
before relying on it. A trace leaves with its item (decided 2026-11-26,
L-403): when an L-item closes, its build option, its Trace or Probe files,
its `#if` guards and its inventory entries below are deleted in the same
commit; git keeps them, and a later item that needs one restores it from
there. `unverified_game` and `feature_skip` are standing tools, not traces.
`spawn_area_trace` (issue #32, built on 26.60 2026-11-13) has no hook and so
no inventory entry: it reads `LevelChunk::mSpawningAreas` and the storages of
`LevelChunkVolumeData::mDataRegistry` for the chunks around the player, on the
client and on a local world's built-in server, and logs the counts. The
members' places are not checked by a rebuild; counts too large to be real are
left out. Its result is in VALIDATION-LOG (2026-11-13).
`recipe_trace` (L-116, 2026-11-17) has no hook either: it reads
`Recipes::mRecipes` and `mFurnaceResults` from the client level, each
recipe's ingredients and results through `ItemDescriptor::mImpl`'s virtual
functions, and writes the table to `logs/recipe-table-*.txt`. It loads
nothing; sizes too large to be real stop the walk. Potion mixes are not
read as such (the SDK gives `PotionBrewing::Mix` no layout): for L-361 it
asks `PotionBrewing::isPotionIngredient` of every registered item and
`PotionBrewing::mix` for each on every potion kind by aux, and writes
what changes to `logs/brewing-*.txt`. The shipped build does the same in
`features/recipes/RecipeSnapshot.cpp` (L-361), a few dozen asks a tick
after the recipe table, with gunpowder and dragon's breath added, behind
the recipe table's capability; placing at the brewing stand moves into
`brewing_input_item` and `brewing_result_items` (`ContainerType::BrewingStand`). Its result is in
VALIDATION-LOG (2026-11-17). The same build fills the
recipe index (`features/recipes/RecipeSnapshot.cpp`, L-359) from that table
and logs sample plans; the shipped build fills the index the same way
without the samples.
`item_screen_probe` (L-359, 2026-11-18) has no hook: on a container screen
it reads the screen's name, `root_panel`'s box and the controls from the
top of the visual tree (`UIControl::mChildren`, `mName`, `mCachedPosition`,
`mSize`, `mVisible`), draws 300 icons beside the window to time them, and
lets Lamium's scene open over any game screen.
The item list (`features/recipes/ItemList.cpp`, L-359, the Recipes setting)
has no hook and asks the RecipeTable capability: it draws after a container
screen, takes the hovered slot from the item hover hooks, finds
the window by the control names `root_panel`, `content_stack_panel`,
`screen_stack_panel` (`player_inventory` inside the second), and takes the
items from `CreativeItemRegistry::mCreativeItems`. Its recipe view lays a
recipe out by `Recipe::mWidth`, `mHeight` and `isShapeless`, which
`RecipeSnapshot.cpp` reads with the table, as it does each product's
`getAuxValue` and each ingredient's `mAuxValue` (32767: any); the list
keys items by name and aux. The left band stays clear of the game's
recipe book by the control `recipe_book` and its `mVisible`; the search
field claims the platform keyboard (`KeyboardManager`) while focused and
takes its text from the `UIScene::handleTextChar` hook; the game's
inventory key is read from the keymapping `key.inventory`. Hotkeys reads every keyboard control by
its keymapping name (`input::gameKeys`, L-372/L-412), the modifiers the game holds with some of
them (coordinate copies Ctrl + Alt, command macros Alt; 1.26.60's controls screen) and the game's
names for them through I18n; recheck that table on a version move. A shape that does not fit the
ingredient count is ignored, and the log says how many did. The item held
on the pointer is drawn again over the bands and the windows as beside the
anvil (`inspection/render/HeldItem.cpp`: the container manager's
`cursor_items`, the controls `selected_item_icon` and
`selected_stack_size_text`); a screen without those controls shows nothing. The bands' editor
(L-375), asked for from the settings, opens the inventory by calling
`LocalPlayer::openInventory` once the `hud_screen` has the focus; if no item
screen follows within a few seconds the request is dropped.
Schematic ghosts' block changes (`features/schematic/BlockChanges.cpp`,
L-426) have no hook: a `BlockSourceListener` of Lamium's own is added to the
player's block source with `BlockSource::addListener` (gated with ghost
blocks). When Lamium is disabled it is taken off with `removeListener` if
that source is the player's then; with Schematics switched off in the
settings it stays and keeps nothing; a source left behind (a world exit, no
source was seen to report its end) keeps it, and the next is listened on
anew. Meaning: the listener's virtual order (source created, destroyed,
area changed, block changed, brightness, block entity, entity, block
event); that the client's source calls it on the frame's thread for every
block change and for block entities (probe `block_change_probe`, 26.60.5,
a local world). Terrain arriving after a world entry is not told of, and
areas a chunk wide come at the edge of the loaded chunks, on arriving or
leaving not known: a section is left to the listener only once whole and
some seconds old. What it is not told is found by hashing, which then
takes over for a minute; a server was not seen. `features/schematic/BlockChangeProbe.cpp` logs the
calls of a second such listener.
"Place" (`features/recipes/RecipePlace.cpp`, L-165) has no hook either and
asks the TransferRoutes capability: on the screens named `inventory_screen`
and `crafting_screen` it reads the collections `hotbar_items`,
`inventory_items`, `crafting_input_items` and `cursor_items`, calls
`_evacuateCraftingGrid`, `_handleTakeAmount`, `_handlePlaceAll` and
`_handleAutoPlace` (on `crafting_output_items`, which reads empty while a
product shows), lays cells in with the manager's virtual `handlePlaceAmount`
from a slot to a cell (L-381), takes the output onto the pointer with
`_handleTakeAmount` (seen to craft, L-379). At a station (L-380) it tells
the furnace, blast furnace, smoker, stonecutter and smithing table by
`ContainerManagerController::getContainerType`, moves into
`furnace_ingredient_items`, `stonecutter_input_items` and the smithing
table's `_template_items`, `_input_items` and `_material_items` with
`handlePlaceAmount`, and empties a slot with `_handleAutoPlace`. After laying the stonecutter's input in it reads `mHoveredSlotData` for a press on the screen's result list `stones` and draws a notice over the control `stone_book_panel`. It reads `CraftingContainerManagerController::mCraftingRecipe`
(a class-layout read) to tell that the grid makes something. Mass craft
(the same file) also reads `ContainerScreenController::mHoveredSlotData`
and the hover tracker for the output slot and throws slots out with the
slot routes' `drop`, `dropAmount` and `dropCursor`, after `pressAsPlainClick`
on the output when the inventory is full. After a game update: lay a chest in
with something on the pointer, Shift-place a stack of logs, Ctrl + press
planks, place glass at a furnace and a netherite upgrade at the smithing
table, and hold the Mass craft key over the output.

## Inventory

Per file with hooks: the hooks (checked by the script), and what it relies
on that a rebuild cannot catch (**Meaning**), or **Rebuild** when the SDK
signatures are all it relies on. *Trace* files compile only with a trace
or probe build option (`xmake.lua`) and never ship in a release.

### `src/client/app/ClientTasks.cpp`
Hooks: `ClientTasksMenuUpdate`
Meaning: `MinecraftGame::update` runs on the client thread every frame, also
before a world is joined, where LeviLamina's client thread executor does not
run (L-175, 2026-10-14).

### The player's eye (`PlayerEye.h`, no hooks)
Meaning: the game's pick ray starts at the player's position less
`VanillaOffsetComponent::mCurrentOffset` in height (0 standing, 0.35
sneaking); `Actor::getEyePos()` is 0.1 further on x and z. Fails open to
`getEyePos()`'s height when the two heights differ by more than 0.12.
Re-check with a trace of `HitResult::mStartPos` against both (L-446).

### `src/client/app/FrameStages.cpp`
Hooks: `ProfileGameUpdate`, `ProfileTick`, `ProfileLevelTick`, `ProfileRenderFrame`, `ProfilePreRender`, `ProfileRenderLevel`, `ProfileQueueEntities`, `ProfileBlockEntities`, `ProfileEntityEffects`, `ProfileChunkTick`, `ProfileUi`
Trace (`frame_profile`, L-105): timing only, each calls the original unchanged.

### `src/client/features/camera/CameraInteraction.cpp`
Hooks: `LookStartBreak`, `LookContinueBreak`, `LookFinishBreak`, `LookStartBuild`, `LookContinueBuild`, `LookBuild`, `LookUse`, `LookUseAttack`, `LookUseOn`, `LookInteract`, `LookAttack`, `SurvivalStartBreak`, `SurvivalFinishBreak`, `SurvivalStartBuild`, `SurvivalBuild`, `SurvivalUse`, `SurvivalUseAttack`, `SurvivalUseOn`, `SurvivalInteract`, `SurvivalAttack`, `BodyHit`
Meaning: Freelook and FreeCamera redirect interactions to the body's view;
relies on GameMode and SurvivalMode calling these in the same order and on
the entity event id for being hit (FreeCamera "leave on hit").

### `src/client/features/camera/CameraSessions.cpp`
Hooks: `FovHook`, `FreeCameraSetupHook`, `FreeCameraInterpolatedPosition`, `TurnHook`, `DimensionHook`, `FocusHook`, `PerspectiveLockHook`, `ExtractFreeCameraInput`
Meaning: the camera matrices `setupCamera` produces, the interpolated actor
position used for rendering, turn deltas in degrees (pitch, yaw; Smooth
camera's speed cap counts on it), the input extraction order (movement read
before the player moves). Smooth camera reads the client's input mode to
leave controller and touch turning alone. Checked by Zoom, Freelook and
FreeCamera smoke tests.

### `src/client/features/camera/CameraTrace.cpp`
Hooks: `CameraDependenciesTraceHook`, `CameraTraceHook`
Trace.

### `src/client/features/camera/FreeCameraCulling.cpp`
Hooks: `TerrainCullerRequest`, `TerrainPreRender`
Meaning: the native culler type values (3 requested, 5 retained) and the
virtual slot of `updateLevelCullerType`. Gated (FreeCamera terrain); also
uses the common loader policy and checks that the slot points into game code.

### `src/client/features/camera/FreeCameraHide.cpp`
Hooks: `FreeCameraHand`, `FreeCameraHud`
Meaning: the first-person hand pass (`ItemInHandRenderer::renderFirstPerson`)
and the HUD screen's draw (`ScreenView::render`, the `.hud_screen` root
name, the hotbar control names `desktop_hotbar`, `pocket_hotbar`,
`hotbar_panel` and their `mVisible` flag, set back after the draw). The
hotbar part is gated (FreeCamera hide).

### `src/client/features/information/DebugVanillaHud.cpp`
Hooks: `DebugPositionSprite`, `DebugPositionText`, `DebugPaperDoll`
Meaning: the vanilla HUD's position panel is named `player_position` (label
`player_position_text`), the days played panel beside it
`number_of_days_played` (label `number_of_days_played_text`; both in the
vanilla `ui.brarchive` of 1.26.60, hidden by the same two hooks, L-348), and
the HUD paper doll is drawn by
`HudPlayerRenderer`, its control named `hud_player` (where the Info HUD
covers it, L-145, or Game HUD hides it, L-334). A renamed control only stops the hiding. With Paper
doll position on (gated, L-309) the same hook draws the doll where the HUD
layout puts it: `HudPlayerRenderer` centers the doll in `hud_player` and
sizes it by the control, so the control's cached position and, for a scale
other than 100 %, its size are set for the one call and restored at once; a dirty cached position, a
renamed control or bad geometry leaves the doll vanilla. With Paper doll
always shown (gated, L-447) the hook sets `HudPlayerRenderer::mRenderTime`
to 1 before the draw: the fade the doll is drawn with, 1 while an action
shows it and counted down to 0 by the renderer's (unlinkable) `update`; the
draw runs every frame whether the doll shows or not (read in game
2026-12-08). If the field moves, the doll keeps fading as vanilla or, at
worst, a float in the renderer is overwritten each frame.

### `src/client/features/information/StatusEffectsVanilla.cpp`
Hooks: `VanillaEffectIcons`
Meaning: `HudMobEffectsRenderer` draws the HUD's effect icons on the right
(the hud screen's `mob_effects_renderer`). Skipped only while the Status
Effects HUD read the effects that frame; a change only stops the hiding or
hides those icons with the HUD showing the same effects (L-147).

### `src/client/features/information/BossBarPosition.cpp`
Hooks: `BossBarHudRender`, `BossBarTextRender`, `BossBarSpriteRender`
Meaning: the HUD stacks the boss bars in a grid named `boss_health_grid`
(`hud.boss_health_grid`: 182 wide, 30 % of the screen tall, top middle,
offset 2 under `boss_hud_panel`), one 182x20 item per bar holding the name
label and the progress bar images (the filled one clipped by its ratio). The
items are named after the template `boss_health_panel`, which is also the
outer full-screen panel, so a part is recognized by the grid within 16
controls. The first part drawn in a frame measures the box from the grid's
top to its lowest shown item; every part is translated (and scaled) for its
one draw from that box as for the scoreboard, then restored. A name's label is
as wide as its text, so it gets the scoreboard labels' room too. Gated (Boss bar
position); a renamed grid, a clipping panel on the way or invalid geometry
leaves it vanilla. Hidden boss bars (L-334) are skipped here as well as by
`HideEffects.cpp`. Hide boss bars skips the same draws whatever the hook
order. The first measured box is logged once. Built 2026-11-14 (L-323);
what was seen in game is in VALIDATION.md.

### `src/client/features/information/ScoreboardPosition.cpp`
Hooks: `ScoreboardHudRender`, `ScoreboardTextRender`, `ScoreboardBackgroundRender`
Meaning: the HUD has the scoreboard as a panel named `sidebar`
(`scoreboard.scoreboard_sidebar`, anchored to the middle of the right edge,
sized by its content) whose parts are plain images and labels with generic
names, so a part is recognized by that ancestor within 16 controls. As for
the chat, the screen hook establishes the render scope and each part's cached
position is translated for its one draw from the sidebar's measured box, then
restored; a scale other than 100 % sets the control's size and a text's font
scale and line height for that draw as the chat does. The labels are as wide as
their text (`"default"` in `scoreboards.json`) and the game measures text in
whole units, so for a scaled draw a label that fits gets the width of the next
whole scale (`labelSpan`), or the game cuts its end to "..."; one at its
`mMaxSize` is only rounded up. Gated (Scoreboard position); a renamed sidebar, a clipping panel on
the way (logged once when it is the sidebar itself) or invalid geometry
leaves it vanilla. Checked locally on `f90e1f61` (L-321). A part hidden from Game HUD (L-334) is recognized the same way
and its draw is skipped instead of moved.

### `src/client/features/information/ChatPosition.cpp`
Hooks: `ChatHudRender`, `ChatTextRender`, `ChatBackgroundRender`
Meaning: the HUD has `chat_panel` immediately under an unclipped
`chat_stack`, with native `chat_text`/`chat_background` components. The
screen hook establishes the render scope; each component uses the panel's
current measured size after native layout, translates only its cached
position while drawing, then restores it without invalidating the tree.
For a scale other than 100 % the same hooks also set the control's size
and, for a text, `TextComponent::mFontScaleFactor` and `mLineHeight` for the
one draw and restore them: the layout's line breaks and spacing carry over
(checked with the removed `chat_scale_trace` build, L-321).
Gated (Chat position); renamed controls, clipping, invalid geometry or an
ancestor walk beyond 16 controls leave it vanilla. A part hidden from Game HUD (L-334) is recognized the same way
and its draw is skipped instead of moved.
Basic scope and the
message-expiry/long-message regression passed on `b28a40d` (L-174);
broader coverage remains in VALIDATION.

### `src/client/features/information/FrameTiming.cpp`
Hooks: `FrameCompleted`
Rebuild.

### `src/client/features/inspection/EnglishSearch.cpp`
Hooks: `SearchHook`
Meaning: the crafting screen filters by the text passed to `_filterByText`.
Enchanted books (L-344) read `ItemStackBase::constructItemEnchantsFromUserData`,
`Enchant::mEnchants`, `mEnchantType`, `mDescription` (en_US key, with or
without the `enchantment.` prefix) and `mStringId`. These reads ask their
own capability (English Search): on an unverified game a book is found by
its own name and ID only.

### `src/client/features/inspection/hover/HoverTracker.cpp`
Hooks: `ContainerSlotHoveredHook`, `CraftingSlotHoveredHook`, `ContainerSlotUnhoveredHook`, `ContainerScreenLeaveHook`
Meaning: hover events arrive per slot with the container's collection names.

### `src/client/features/inspection/ShulkerSlotItem.cpp`
Hooks: `ShulkerSlotCorner`
Meaning: every item in a game slot (the HUD's hotbar, inventory and
container screens) is drawn by an `InventoryItemRenderer`, in its owner
control's cached box, a shulker box in pass 0 of one; its `mItemInstance`
names the item but carries no user data (seen 2026-12-19). After the
game's call, a slot drawing a shulker box records that box with the
collection and index its control or a parent knows; Inspection's last
after-render listener reads the real stack there and draws the corners.
The box's `Items` tags are read as the container previews read them
(`Name`, `Damage`).

### `src/client/features/inspection/Inspection.cpp`
Hooks: `ShulkerContentsText`, `DurabilityHovertext`, `TooltipFontDraw`, `TooltipPainter`, `BundlePanelHide`
Meaning: the hover text's line layout and the placeholder glyph line the
painter covers with hunger-bar icons; fonts' sheet scales. A shulker box's
grid goes on its rows of placeholders at the text's corner plus 10 units a
line break, and only while `mBoxDimensions` is as tall as those lines (a
wrapped line would move it); its rows stay within `HoverTextRenderer::mMaxWidth`,
learned from a block the game wrapped. The item's own hover text stays the
game's (servers build screens from it, L-516): `DrawnText` puts the text with
Lamium's lines, the box and the frame's nine quads into the renderer while it
draws and restores them; the frame is taken to be as large as
`mBoxDimensions`, else nothing is added. `TooltipPainter`
takes the tooltip's box from `HoverTextRenderer::mCursorPosition`, `mOffset`
and `mBoxDimensions`; the bundle's own tooltip is the panel named
`bundle_cursor_tooltip`. While the recipe list shows, `TooltipPainter`
skips the game's call and makes it again with the same renderer, control
and pass from the last after-render listener of that screen: a later call
in the same frame is taken to draw the same tooltip; so does it while a
shulker box's slot item waits to be drawn after the screen (L-494). `BundlePanelHide`
makes `bundle_cursor_tooltip` invisible for a container screen's
`ScreenView::render` and restores it; Lamium's box in its place reads
`ActiveBundleData::mSelectedCollectionIndex` as a cell of the panel's grid
(`mCachedBundleTooltipLayoutData` rows x columns, filled from the end, a
"+n" cell last), the stacks newest first, and the weight from
`StorageItemUtility::getItemWeightInStorageItem` over 64; the textures
`highlight_slot`, `focus_border_white`, `container_weight_bar_fill`,
`container_weight_bar_full` and `empty_stack_progress_bar` by path.
Item details (L-319) read, under the Item details capability (decided 2026-11-14, L-338): `Item::mTags`, `ItemStackBase::mUserData`, `Item::mMaxUseDuration`,
`FurnaceBlockActor::getItemBurnDuration` and, where that is 0, `FuelItemComponent::mFuelDuration` (seconds),
`Item::getCooldownDuration`, the `minecraft:use_modifiers` component's `UseModifiersItemComponent::mUseDuration`
(seconds) where `mMaxUseDuration` is 0, and for a suspicious stew `Item::buildEffectDescriptionName` with the effect found by its translated name
(`MobEffect::getNameById` 1..38, `mDescriptionId`, `mIsHarmful`, `mAttributeModifiers`). The game asks for a slot's
hover text when the pointer reaches it and keeps it, so a setting changed meanwhile shows at the next hover.

### `src/client/features/inspection/LockedTrades.cpp`
Hooks: `TierVisibleHook`, `OfferHook`
Meaning: the trade screen's binding names and the trade offer packet's NBT
(tiers, locked flags).

### `src/client/features/inspection/render/IconTrace.cpp`
Hooks: `SlotRenderHook`, `RenderTypeHook`, `ChunkHook`, `NewHook`, `BlitHook`, `EntityConstantsHook`, `ScreenGlintHook`
Trace.

### `src/client/features/interaction/AutomationTrace.cpp`
Hooks: `Down`, `Up`
Trace.

### `src/client/features/interaction/BreakingRestriction.cpp`
Hooks: `FinishBreak`, `StopBreak`, `ChangeDimension`
Meaning: breaking goes through `GameMode::destroyBlock` once per block.

### `src/client/features/interaction/EdgeGuard.cpp`
Hooks: `EdgeGuardHook`, `EdgeGuardInputHook`, `EdgeGuardSendHook`, `EdgeGuardPlaceHook`, `EdgeGuardSurvivalPlaceHook`, `EdgeGuardBuildHook`, `EdgeGuardSurvivalBuildHook`, `EdgeGuardStartBuildHook`, `EdgeGuardSurvivalStartBuildHook`
Meaning: the movement request's fields and collision shapes in
`fetchCollisionShapes`; `PlayerMovement::calculateMoveVector` giving the move
vector the client both simulates and sends (move x positive to the left), called
with the local player's own input states; `startBuildBlock`, `buildBlock` and
`useItemOn` (base and survival) before a slab is placed, with the clicked block
and face (the held item read from the building hand). Gated (Edge guard).
L-162 history mutations are removed: guarding only `ActorHistory::addFrame`
did not prevent full physical keys reappearing during replay, and persisting
processed horizontal input in `mRawInputState` broke normal WASD operation.
The live input guard remains as before these experiments. The actual capture
copy candidate is isolated in `EdgeGuardHistory.cpp`; live physical input
and the prepared entity snapshot are never substituted.
The outgoing `PlayerAuthInputPacket` raw move vector is aligned with guarded
analog input at `LoopbackPacketSender::send`, before the send diagnostic.
Require the client thread, matching sender subclient, enabled/gated walking
player, no direction keys, no jump/teleport/vehicle exit, and finite packet
move/analog values matching the exact live component calculation. Only the
packet's raw vector changes; device/component input, packet position, flags,
look and placement transactions remain untouched. The analog vector is used
unscaled (sneak movement is already scaled separately). BDS `e8b0a52`
verifies matching outgoing raw/analog, normal controls and slab bridging,
with twelve correction windows and no fall dump. The server's internal use
of the raw field is not established; incoming corrections are not clamped
and already unsupported positions are not recovered (L-162).
Trace-only (L-162): `ActorHistory::addFrame`,
`ActorHistory::prepareEntityForRewindFromCapture`,
`ClientPlayerRewindSystem::applyHistoryChangesToLiveEntity` and
`EntitySystems::tickMovementCorrectionReplay`. Observe the local player's
history frame, captured/live/rewind inputs, boxes and motion, and the result
applied to live state. All use exported SDK methods; reads are gated and
restricted to the client thread. No history pointers or replay writes.
The selected-input diagnostic also observes exported
`ReplayStateComponent::getCurrentCapturedInput`. For the exact local
component it binds read-only capture/preApply/postApply diagnostics to the
selected input's implementation. Slots are decoded from bounded local
compiler-generated SDK call thunks (measured clang-cl load-then-jump forms),
not assumed from declaration order; native tests exercise the actual SDK
thunks. Table entries must be readable game data and targets executable
game code; unsupported forms, changed implementations or attachment failure
are logged and left alone. Only function addresses persist, no input/entity
pointers. Capture records local processed/raw inputs; application records
the actual replay entity before and after vanilla applies stored input.

### `src/client/features/interaction/EdgeGuardHistory.cpp`
Hooks: `EdgeGuardCaptureHook`
Meaning: the actual selected `IReplayableActorInput::capture` copies the
local player's `MoveInputComponent` for later correction replay. Under the
Edge guard capability, exact local component, client-thread and walking
checks, pass an owned component copy whose raw horizontal flags and analog
vector agree with its already processed input. Jumping stays vanilla;
non-horizontal flags, look and other component fields are preserved. Live
input is never written. This avoids the rejected persistent-input feedback.
Resolve the selected implementation through `getCurrentCapturedInput`,
using the same bounded compiler-thunk decoder and readable/executable game
page checks as the diagnostics. Unsupported or changed targets and hook
failures leave capture vanilla. Only code addresses persist. The capture
must own the supplied values rather than retain a component reference;
two BDS correction replays verify that guarded raw/processed values survive
preApply, calculation and postApply (`4fe7b29`, L-162). This does not guard
against a correction that already moves the feet off support: a fall while
slab bridging is recorded despite preserved input; L-162 closed on 2026-10-13
with that limit.

### `src/client/features/interaction/InventoryMoveTrace.cpp`
Hooks: `InventoryMoveExtract`, `InventoryMoveClear`, `InventoryMoveLocks`, `InventoryMoveCalc`, `InventoryMoveUpdate`, `InventoryMoveSend`, `InventoryMoveCorrection`, `InventoryMoveAbsorb`, `InventoryMoveMapping`
Trace.

### `src/client/features/interaction/MiningSession.cpp`
Hooks: `SessionStart`, `SessionContinue`, `SessionStop`
Meaning: the start, continue and stop order of block breaking.

### `src/client/features/interaction/SwiftPlacement.cpp`
Hooks: `SwiftPlacementGameModeStart`, `SwiftPlacementSurvivalModeStart`, `SwiftPlacementContinue`
Meaning: `continueBuildBlock`'s `buildDelayScale` scales the held build
delay (`mLastBuildTime`); a press's own block is in the client's world when
`startBuildBlock` returns (whether it went into its kind), L-59.

### `src/client/features/interaction/PlacementRestriction.cpp`
Hooks: `PlacementRestrictionGameModeStart`, `PlacementRestrictionSurvivalModeStart`, `PlacementRestrictionContinue`, `PlacementRestrictionDimension`
Meaning: a use press's first block goes through `startBuildBlock` (on the
clicked block and face); while held, `continueBuildBlock` repeats it at the
game's pace and places on the face it is given when the hit result and build
context say a fresh click there (L-15, as Placement assist's L-265 traces).

### `src/client/features/interaction/PeriodicInput.cpp`
Hooks: `RegisterDown`, `RegisterUp`, `DestroyOwner`, `Update`, `ChangeDimension`
Meaning: the button handler names Lamium presses through
(`button.destroy_or_attack`, `button.build_or_interact`) and
`InputHandler::tick` running once per client tick.

### `src/client/features/interaction/PermanentSneak.cpp`
Hooks: `ExtractSneakInput`, `SneakDimensionChange`
Meaning: the sneak bit in the extracted input.

### `src/client/features/interaction/PlacementTrace.cpp`
Hooks: `Calculate`, `PlacementTraceGameModeUseOn`, `PlacementTraceSurvivalModeUseOn`, `PlacementTraceSend`, `PlacementTraceUseItem`
Trace (`placement_trace`), read only. L-265 lines: both sides of
`useItemOn` (client and local server) with the actor's rotation and the
blocks before and after, `BlockType::getPlacementBlock`'s answer beside
each client use, `GameMode::useItem` presses with the hit type, and the
sent `PlayerAuthInputPacket` rotations and `InventoryTransactionPacket` item
use fields around a use.

### `src/client/features/inventory/FakeOffhand.cpp`
Hooks: `BuildAction`, `ReportUse`, `ReportOn`, `EquipmentEcho`, `HotbarEcho`, `ChangeDimension`
Meaning: the build action tick, the order of the server's equipment and
hotbar echoes after a slot change, and their packet fields.

### `src/client/features/inventory/FakeOffhandTrace.cpp`
Hooks: `TickBuild`, `HandleBuild`, `PressButton`, `ResetBai`, `ClearBai`
Trace.

### `src/client/features/inventory/game/InventoryMove.cpp`
Hooks: `MoveAddAction`
Meaning: inventory transactions are built from `addAction` calls the
server validates (Lamium only sends what vanilla could).

### `src/client/features/inventory/game/LegacyFlowTrace.cpp`
Hooks: `UpdateTransactions`, `PopulateLegacy`, `AddAction`, `SetItem`, `SetItemForceBalance`, `PickBlock`, `SwapSlots`, `SelectSlot`, `SendComplex`, `SendInventory`, `ItemStackResponse`, `LegacySlotUpdate`, `LegacyContentUpdate`
Trace.

### `src/client/features/inventory/game/RequestTracker.cpp`
Hooks: `ResponseHook`
Meaning: item stack responses report a request's id and result.

### `src/client/features/inventory/RepeatTrades.cpp`
Hooks: `RepeatTradeRow`, `RepeatTradeInput`, `RepeatTradeTick`, `RepeatTradeLeave`, `RepeatTradeRefresh`
Meaning: the global Shift + right-click button ID, remapped to the row's own
right-click mapping only on components that map it to the trade-row event;
Trade2 row event IDs and collection indexes, ingredient preparation,
the native auto-trade callback, and predicted offer uses reconciled against
successful owned request responses and resulting inventory. Gated (Repeated
trades); unknown routes stay vanilla. No transaction is constructed by Lamium.

### `src/client/features/inventory/game/RestockTrace.cpp`
Hooks: `CreateHud`
Trace.

### `src/client/features/inventory/game/ScreenTracker.cpp`
Hooks: `ContainerScreenLeaveHook`
Rebuild.

### `src/client/features/inventory/game/TransferRoutes.cpp`
Hooks: `TransferAutoPlaceOrder`, `TransferAutoPlaceStackOrder`, `TransferAutoPlaceOutputsOrder`, `TransferDropSelected`
Meaning: a Shift + left press outside every slot reaches no control (global
button 1485818800), so with items held `pressAsPlainClick` sends the view the
plain left button (3024615655, focus 2; traced on 1.26.60.05) and vanilla
decides what is under the pointer. The screen's registered collection/slot-role
order and native hover slot. Native orders were observed in the L-169 e3f9276 diagnostic checkpoint;
the additional-screen hover-field mapping awaits the new-gesture smoke test.
Only the manager
call inside Lamium's synchronous auto-place invocation gets a filtered
order; vanilla input is unchanged. Gated at discovery/invocation; SDK
layouts and method signatures rebuild. Verify amount, role restrictions,
request IDs and authoritative slot counts after a game update.
Drops (L-169): `_handleDropItem` and `_handleDropSelectedItem` take
ItemTransferAmount, whose fields the SDK does not name; Lamium passes the
bytes traced on 1.26.51.01 and again on 1.26.60.05 (`dropAmountBytes`: take type 1, then 2 for one
item or 0 for the stack) by address, as the 12-byte argument is passed.
`TransferDropSelected` observes the drop of the cursor's items (a click
outside the window) and only reads the cursor first. Re-trace with
`transfer_trace` after a game update: the drop key and Ctrl + drop key
over a slot, left and right click outside with items held.

### `src/client/features/inventory/game/TransferTrace.cpp`
Hooks: `TransferTakeAllTrace`, `TransferPlaceAllTrace`, `TransferAutoPlaceTrace`, `TransferAddAllTrace`, `TransferTakeAmountTrace`, `TransferTakePlaceTrace`, `TransferPlaceOneTrace`, `TransferTakeHalfTrace`, `TransferButtonTrace`, `TransferDropItemTrace`, `TransferDropSelectedTrace`, `TransferManagerDropTrace`, `TransferResponseTrace`
Trace (`transfer_trace`): read-only L-169 input, cursor, collection and native
auto-place order observations; screen button ids, cursor handlers, the
open request and unsent batch size, and item stack responses with times. Protected by the game-version gate. The
after-handler snapshot is prediction, not authoritative completion.

### `src/client/features/inventory/game/TextInputTracker.cpp`
Hooks: `TextEditSelectedHook`
Rebuild.

### `src/client/features/inventory/HandRestock.cpp`
Hooks: `CaptureHud`, `Use`, `UseOn`, `StartUse`, `CompleteUse`, `FocusLost`, `ComplexSend`, `Drop`, `SlotUpdate`, `ContentUpdate`, `EntityEvent`
Meaning: the HUD container controller (`CaptureHud` reads
`HudScreenController::mHudScreenManagerController` after its constructor; the
model's factory left the SDK in 26.60), the order of use, consume and the
server's slot updates, and the entity event for a totem pop. Restocks are
confirmed from the inventory, not from these events alone.

### `src/client/features/interaction/SneakPlacement.cpp`
Hooks: `SneakPlacementInput`, `SneakPlacementSend`, `SneakPlacementContinue`, `SneakPlacementGameModeBuild`, `SneakPlacementGameModeStartBuild`, `SneakPlacementGameModeUseOn`, `SneakPlacementSurvivalModeBuild`, `SneakPlacementSurvivalModeStartBuild`, `SneakPlacementSurvivalModeUseOn`
Meaning (L-293): `SneakPlacementSend` (`LoopbackPacketSender::$send`) reads
the `Sneaking` bit of each sent `PlayerAuthInputPacket`; the local server
decides a use with the sneak state of the auth inputs that arrived before its
`InventoryTransactionPacket` (VALIDATION-LOG 2026-11-01). The macro hooks
(`buildBlock`, `startBuildBlock`, `useItemOn` of `GameMode` and
`SurvivalMode`) hold back a local use on an interactive block until that state
has been sent; a press held back is made again by `SneakPlacementContinue`
(`continueBuildBlock` calling `startBuildBlock`) while the button is down, as
the held build's pace starts with it (L-512). `SneakPlacementInput` (`extractRawHIDInput`) feeds `SneakDown`
into a transient copy of the move input meanwhile. The experimental send-only
method edits the auth input's sneak bits instead, and for the length of the
client's own `useItemOn` writes the local player's `ActorFlags::Sneaking` bit
in its `ActorDataFlagComponent` and the move input's `Sneaking` and
`SneakDown` flags to the state sent, then puts them back (L-410; only when
`isSneaking()` reads that bit back). The move input's are what the client's
use follows (seen 2026-11-27). `SneakPlacement` is the macro that makes
the six build hooks. Protected by the
`SneakPlacement` capability; a use is never held without it.

### The server side (`src/server`, no hooks)

Runs in the client's own server and in Lamium Server. Reads
`BlockType::mBlockEntityType`, `ChestBlockActor::mLargeChestPaired` and
`mLootTable`, `getContainer` and the item stacks. No gate: it reads typed
members once the block entity says its own type, as `RecipePlaces.cpp` does,
and changes nothing. It says who asked by
`ServerNetworkHandler::_getServerPlayer`; uses LeviLamina's custom packets,
its command registrar and config files. A hosted world's settings are in the
folder `LevelStorage::getFullPath` names.
TPS counts LeviLamina's `ServerLevelTickEvent`; MSPT reads the last 20 samples of
`ServerPerformanceData::mServerLevelTickTime` (nanoseconds) from
`ServerInstance::mServerPerformanceData`; a player's ping is
`Player::getNetworkStatus`'s `mCurrentPing` in milliseconds, negative when not
measured (`Performance.cpp`).
The client's `ContainerLook.cpp` reads its own chest's `mLargeChestPaired` and
`mLargeChestPairedPosition`, to tell a large chest from a container behind it.
Meaning: barrels and shulker boxes are `ChestBlockActor`s; one half of a
large chest answers for both; a loot table that is not empty means loot not
made yet. After an update, on a local world and on a dedicated server: look
into a chest, a large chest from both halves, a barrel, a shulker box and an
unopened structure chest (it must stay unmade), then `/lamium containers see
off` and back.
TPS reads 20 in a quiet world, and MSPT rises with load.

### Saved data per world (`WaypointSession.cpp`, no hooks)
L-343. At a join, reads `Social::GameConnectionInfo` (`mUnresolvedUrl`, `mHostIpAddress`, `mPort`), `Level::getLevelId`,
`LevelData::mLevelName` and the worlds folder (`FilePathManager::mWorlds`) to name where the world's waypoints, map,
placements and death layout are kept. A wrong value names the wrong folder: new data starts there and nothing is
overwritten. Deleting could remove another world's folder, so the Saved data page's Delete is off while
`verifiedGameExecutable()` is false; looking and "Use this data" stay. The `server_trace` option logs these and the
connection's other ids. L-365 also reads `Level::getLevelSeed64`, `getDefaultGameType` and `isHardcore` to tell the
worlds behind one key apart; a wrong value only asks or starts new data, never overwrites.

L-358, `RealmCookie.cpp`, capability `RealmIdentity`: at a join, `IMinecraftGame::isInRealm()` and the reconnect cookie
through `INetworkGameConnector::getReconnectionCookie()`. Neither the getter nor the alternatives' destructors are
exported, so the cookie is taken as bytes through the virtual call (vtable slot of the SDK's declaration order) and
never destroyed. Meaning a rebuild cannot check: MSVC's `std::optional<std::variant<...>>` layout (index byte after
the alternatives' union, the optional's flag 8 bytes later), the union being as large as `GameConnectionInfoEx` or
`Social::MultiplayerGameInfo` (the experience request and `Realms::RealmId` are opaque, at most 120 and 8 bytes), and
`Realms::RealmId` being one int64. A flag other than 0 or 1 takes nothing. The cookie is read only when the game says
it is in a Realm; every remote join logs that answer, and a Realm join the kind and id read; with the capability off a
Realm's data goes by its level id. On a version move, check that the game's alternatives are no larger than the SDK's
`sizeof` (the getter writes the whole optional through the hidden return pointer; a larger one overruns the stack).

### `src/client/features/inventory/EnchantOrderGame.cpp`
Hooks: `EnchantOrderTooltipPainter`
L-170. A hook on `InventoryItemRenderer::$render` to paint the list before the slots was tried and removed
(2026-11-12): drawing there turned the list and enchanted items white. Reads the enchantments from `Enchant::mEnchants()` (`mEnchantType`, `mFrequency`, `mIsDisabled`,
`getMaxLevel`, `isCompatibleWith`), names from `EnchantUtils::getEnchantNameAndLevel`, what goes on an item from
`EnchantUtils::canEnchant` on one item per enchant slot (`Item::getEnchantSlot`), and the main-hand item's enchantments
(`constructItemEnchantsFromUserData`) and anvil uses (`getBaseRepairCost`). Kind names are the game's
`itemGroup.name.*` texts through `getI18n()`, `mPrimarySlots`/`mSecondarySlots` say how many kinds an enchantment goes
on, and the list beside the anvil reads the player's level (`Player::LEVEL()`) and the 36 carried slots
(`hotbar_items`, `inventory_items`, `cursor_items`), the armor worn and the off hand (`Actor::getArmor`, `getOffhandSlot`). The slot marks take their boxes from the controls
`hotbar_grid`, `inventory_grid`, `input_item_slot`, `material_item_slot`, `result_item_slot` and
`inventory_selected_icon_button`, and the panels fade with the window's `UIControl::mAlpha`. Meaning a rebuild cannot check: the
frequency values 30, 10, 3, 1 as the anvil's per-level cost (read in game 2026-11-12), the 40-level limit, and on the
anvil screen its name, the `root_panel` control as the window, the two slot collections and
`AnvilContainerManagerController::mCost` (a class-layout read, compared with the plan and shown when it differs).
The list is painted from `EnchantOrderTooltipPainter` right before the game's tooltip draws (inside the anvil
screen's own drawing, between its `BeforeUIRenderEvent` and `AfterUIRenderEvent`), so it is above the screen's dark
layer and under the tooltip; in a frame without a tooltip it is painted after the screen. Relies on the tooltip
being drawn after the screen's other controls. The item held on the pointer is drawn again over the list in the
box of the control `selected_item_icon` (name and 21-unit size read from the log 2026-11-12), with its count
label from `selected_stack_size_text` (12x10 units, read from the log 2026-11-12).
Gated (Enchantment order). After a game update: read a few costs from the anvil again and open the planner beside it.

### `src/client/features/inventory/BookPaste.cpp`
Hooks: `BookScreenTick`, `BookScreenValid`, `PageBoxFocus`, `TextTrySet`, `ContextText`
Meaning (L-259): `ContextText` is `TextEditContext::feedText`, where a paste
arrives after `feedAction(Paste)`. A paste into the page box of an editable book
and quill that does not fit is split; the detour inserts only the part that fits
through the game's own `origin`, and everything else is done on the book's next
frame. Nothing writes the page model inside `feedText`: `_setPageText`/`_addPageAt`
there rebuilt the page UI and invalidated the text edit context being edited, which
crashed the game on the 2026-10-27 merged build.

The paste leaves the page's text through three writes the game does not expect
from a mod, and these are what the `BookPastePages` capability guards. Inside
`feedText`, when text followed the caret, `_setText` and the box's `trySetText` cut
the page down to its first part; then `mCaret` goes to the end of that part and
`mSelection` to 0:0, because the calls before it left the caret wandering. On the
next frame `PageContent::mText` of the pasted page is written directly and parsed
with `_parsePageText`: the box's new text does not reach the page model by itself,
and leaving the page then sent the old text to the server and loaded it back.

`BookScreenTick` (`$preFrameTick`) names the screen and applies that frame's work
from owned strings only. A different controller address, or 250 ms without a
frame, is a new screen: a new generation, no remembered boxes, no plan. The head
write needs the same screen and a page at the index. The new pages also need the
book still editable and room under the 50-page limit, and go in through `_addPageAt`
after the pasted page, which the game sends as one `BookEditPacket(add)` per page
and moves later pages back; each is parsed and `mForceUIRefresh` and
`mShouldRefreshText` make the screen show them. The book stays on the pasted page:
writing `mCurrentPage` turned the shown spread but left the box holding this page's
text, which the game saved over the target page. `BookScreenValid` (`$_isStillValid`)
drops the remembered screen and its plan when the book closes.

It only intercepts while the book is editable, the view is Viewing, and these
readings hold, each of which a rebuild cannot check; every other text field, and any
gate that fails, goes to the game untouched:
- The text edit context's limit is at least the page's 256 characters. It is a
  lower bound because the game raises a page context's limit to the text's bytes
  when it refocuses a page holding more than 256 bytes (seen: 258, 394). The title
  and author take 512 but live in the Signing view.
- A remembered 256-character constrained page box has `mSelected`. `PageBoxFocus`
  (`handleFocusSet`) and `TextTrySet` (`trySetText`) only remember the spread's two
  boxes; focus follows the mouse over the other half, so it does not pick one.
- `mPageHasCursor` (the green caret) names the half of the spread `mCurrentPage`
  counts, which gives the page. The page model's text confirms nothing: it lags the
  box until the player leaves the page, and repeated text makes other pages hold
  the same words.
- The context's caret and selection are within its own text, counted in characters.

`feedText` is taken to be a paste: the detour cannot tell it from other text that
arrives there, so a game update that sends more through it would split that too.
The page's size test is the game's own (`_textFitsInControl` plus the 256-character
limit), so a game update that changes page wrapping or the page length shows up as
wrong page breaks. Verify after an update by pasting a short text (vanilla refuses
nothing), a text longer than one page from the middle of a page (new pages after
the current one, later pages moved back, the page's text kept after leaving it and
reopening the book, the caret at the end of the page's paste), on the right half of
a later spread with the mouse over the left half, a page holding more than 256 bytes
after reopening the book, Japanese text (whole characters, no split sequences), a
selection replaced by a paste, and a paste one frame after typing. Type into a full
page too: nothing happens and no page is added.

### `src/client/features/inventory/WeaponSwitch.cpp`
Hooks: `WeaponAttack`, `WeaponSurvivalAttack`
Meaning: an attack runs `GameMode::attack` before the swing reaches the server.

### `src/client/features/lighting/NightVision.cpp`
Hooks: `BaseLightHook`, `NetherLightHook`, `VisionInsert`, `VisionPreRender`, `EffectAnswer`, `EffectScreen`
Meaning: `BaseLightData`'s night vision fields. Gated (Night vision).
Under Vibrant Visuals (L-444): the frame builder is given the player's vision
each frame as `RenderPlayerVisionDescription` (alternative 3 of the variant
of the fifth declared `_insert` overload, a 16-byte variant passed by address,
the reference first); night vision enabled with scale 1 there is what the
vanilla effect sends. `FrameBuilder` has no symbols: `VisionInsert` hooks the
implementation in the virtual slot `getVtableIndex` gives (108 of 107 to 112
on 1.26.60.05), bound from `VisionPreRender`, and passes a copy; nothing of
the game's is written. It refuses (logged, vanilla light there) when the six
overloads are not between `_getTextureResourceService` and `_initiateTDR`
or two share an implementation; it changes nothing until 60 frames brought
one or two vision-shaped descriptions (`VisionCheck.h`). Check after a game update: the log line
"Night vision under Vibrant Visuals: bound at virtual slot", then Night vision
in a dark place under Vibrant Visuals. Graphics modes Advanced and RayTraced
are changed.
The play screen's effect question (L-444): `EffectAnswer` hooks
`Actor::getEffect(uint)`, installed from `VisionPreRender` the first time
Night vision is on. Meaning: effect id 16 is night
vision; a null answer means the actor has none. For the local player a kept
`MobEffectInstance` of one hour is returned then; a real effect is passed on.
The game asks in three places, each twice (is it there, then what it holds):
under `InGamePlayScreen::render` (what a mod drawing the world itself
follows), under the fog setup (the Nether's and the End's sky under Fancy
follow it) and for the light texture data. Answered are the askers while
`EffectScreen` (a hook on that render) is on the stack; the rest get the
real answer. Check after a game update: with Night vision on, a shader mod drawing the
world itself (it follows the play screen's question) brightens, the End's
sky under Fancy stays black, and no effect icon appears.

### `src/client/features/map/Minimap.cpp`
Hooks: `FrameAlphaHook`, `CommandListHook`
Meaning: the available commands packet lists `tp` or `teleport` when the
player may use it (world map teleport). Block colors (L-324): the top
texture `BlockGraphics` names is `textures/blocks/missing_tile` when it has
none (add-on blocks); an add-on block's `BlockMaterialInstancesComponent`
(found by the game's own component id, as `Block::tryGetComponent` would;
that template is not in the symbol data) maps a face ("up", "*") to a
`BlockMaterialInstance` whose `mTextureName` is a `terrain_texture.json`
key. Re-check with the test packs in
[tests/packs/map-color](../tests/packs/map-color/README.md).

### `src/client/features/map/PlayerLocationTrace.cpp`
Hooks: `UpdateHook`, `HideHook`
Trace.

### `src/client/features/map/WaypointMarkers.cpp`
Hooks: `CameraCopyHook`, `CameraPositionHook`
Meaning: the camera copied from `setupCamera` is the one the world is drawn
with this frame.

### `src/client/features/research/LanguageTrace.cpp`
Hooks: `LanguageSettingsTick`, `LanguageSelected`, `LanguageChosen`, `LanguageGameChanged`, `LanguageFontChanged`, `LanguagePacksChanged`, `LanguagePackStack`, `LanguageServerPacks`, `LanguageServerStack`
Trace. L-167 observations; read-only except the research-only `server_pack_skip` option, which empties the server stack's resource packs before the client applies it.

### `src/client/features/research/ResearchTrace.cpp`
Hooks: `FovSampleHook`
Trace.

### `src/client/features/research/WorldProbe.cpp`
Hooks: `ProbeHook`, `ProbePanelText`, `ProbePanelSprite`, `ProbeBundleHide`, `ProbeMoveHook`, `ProbeOverlayHook`, `ProbeSetupHook`, `ProbeSetupA`, `ProbeSetupD`, `ProbeBookHook`
Trace (`world_probe`). Read-only: the client level's chunk tick range (L-249), nearby
actors' `AgeableComponent`/`BreedableComponent` (L-33) and the eight `EnderDragon` part
boxes (L-30, a class-layout read); once per run the `Enchant::mEnchants()` registry and
`EnchantUtils::canEnchant` on the held item (L-170); on the anvil screen its control boxes,
slot contents and `AnvilContainerManagerController::mCost` (L-170, a class-layout read). Not read-only for L-448: every other
3 s `ProbeBundleHide` makes the `bundle_cursor_tooltip` control invisible for one
`ScreenView::render` and restores it; `TextComponent::$render` and `SpriteComponent::render`
log the panel's texts (`mLabel`) and sprites (`mResourceLocation`) with its visible controls.
`ProbeMoveHook` logs `PlayerMovement::calculateMoveVector`'s direction flags and result
(L-153); `ProbeOverlayHook`, `ProbeSetupHook`, `ProbeSetupA` and `ProbeSetupD` count calls
of `ActorShaderManager::$_getOverlayColor` and the `setupShaderParameters` overloads per
actor type (L-449); `ScreenController::$handleEvent` (`ProbeBookHook`) logs the recipe book
toggle and, for L-368, swallows its first press and calls its handler.

### `src/client/features/research/CraftTrace.cpp`
Hooks: `CraftSlotHovered`, `CraftAutoPlace`, `CraftTakePlace`, `CraftPlaceOne`, `CraftEvacuate`, `CraftServerAction`, `CraftTick`, `CraftResponse`, `BookScreenSelect`, `BookManagerSelect`, `BookAutoCraft`, `StoneHovered`, `StoneTakeAmount`
Trace (L-359 and L-165; `craft_trace`). Its F7, F8 and F9 move items on a crafting screen through `_handleTakeAmount`, `_handlePlaceAll`, `_handleAutoPlace` and `_evacuateCraftingGrid`; The `Book` hooks (L-397) sit on the recipe book's `CraftingScreenController::_handleRecipeSelect` and the manager's `handleRecipeSelect` and `autoCraftItem`, which the SDK declares `MCNAPI`: each is looked up by its mangled name with `ll::memory::SymbolView` at start, logged as found or not, and hooked only when found. It logs the book's cells (each `recipe_` collection's size and shown items through `_getVisualItemStack`) whenever they change; F6 also logs the cells showing the item under the pointer in Lamium's lists, then calls the last screen select again (Ctrl: at the `mRecipes` index of the recipe in use for the item under the pointer in Lamium's lists), Shift + F6 the last auto craft, F10 the last manager select. It also logs an opened container's `mBlockPos`, `mEntityUniqueID`, type and `container_items` (L-359 step 8). On a stonecutter screen (L-380) it logs `ContainerScreenController::$_onContainerSlotHovered` and `_handleTakeAmount` and, every frame, the screen's collections when they change; F6 and F9 call the virtual `_onContainerSlotPressed` on the result list `stones` (the cell hovered last, or the next), to find how the result is chosen.

### `src/client/features/research/RepeatTradeTrace.cpp`
Hooks: `RepeatOffer`, `RepeatButton`, `RepeatSlotPressed`, `RepeatTick`, `RepeatLeave`, `RepeatRequestBatch`, `RepeatResponse`, `RepeatInventorySlot`, `RepeatInventoryContent`, `RepeatNotify`, `RepeatActorEvent`, `RepeatAutoPlace`, `RepeatViewButton`, `RepeatComponentButton`, `RepeatPressedMapping`
Trace (L-166, read-only; `repeat_trade_trace`).

### `src/client/features/schematic/GhostActors.cpp`
Hooks: `GhostActorShader`, `GhostActorLightPair`
Meaning: block actor renderers set their light through these two
overloads (the position overload gained `BlockLightingFlags` in 26.60). Used only for ghost block actors (gated with ghost blocks).

### `src/client/features/inventory/game/DesyncProbe.cpp`
Hooks: `ProbeUseItem`, `ProbeSend`, `ProbeToServer`, `ProbeContent`, `ProbeSlot`, `ProbeResponse`
Trace (`desync_probe`, L-299): logs inventory packets both ways and slot differences; F8 (held slot) or F9 (two slots beside it) arms one client-only hotbar swap inside the item use, made through the inventory setters (no item is created).

### `src/client/features/schematic/BlendQueueProbe.cpp`
Hooks: `ProbeRender`, `ProbeAlpha`, `ProbePre`
Trace (`blend_queue_probe`, L-442): reads the view's and the camera's own chunk queues (also right after `preRenderUpdate`) and terrain layer ids, writes nothing.

### `src/client/features/schematic/GhostProbe.cpp`
Hooks: `EffectsPassHook`
Trace (ghost probe).

### `src/client/features/schematic/PlacementAssistTrace.cpp`
Hooks: `AssistTraceSlot`, `AssistTraceContent`, `AssistTraceBlock`, `AssistTraceToServer`, `AssistTraceResponse`
Trace (`assist_trace`): the server's slot, container and block updates
after the assist's placements and swaps.

### `src/client/features/schematic/PlacementAssist.cpp`
Hooks: `PlacementAssistSend`, `PlacementAssistGameModeBuild`, `PlacementAssistGameModeStartBuild`, `PlacementAssistSurvivalModeBuild`, `PlacementAssistSurvivalModeStartBuild`, `PlacementAssistUseItem`, `PlacementAssistStopBuild`
Meaning (L-265, docs/PLACEMENT-ASSIST.md "Known"): the build hooks and
`GameMode::useItem` (a press that meets no block, hit type `NoHit`) are where
a use press on a ghost is taken; `GameMode::stopBuildBlock` ends the press.
`BlockType::getPlacementBlock(player, cell,
face, click, aux)` with the click relative to the clicked block says what a
placement makes (matched the placed block in 189 placements); it is asked
with the local player's `ActorRotationComponent::mRot` set to each look for
the call. The placement is `GameMode::buildBlock(neighbor, face)` with
`Level::getHitResult` set to the chosen face and click (no liquid hit) and the game mode's
`BuildContext` cleared of its build direction for the call (both put back).
The local server places with the rotation of the auth input sent before the
placement, so `PlacementAssistSend` writes the look into `mRot`,
`mYHeadRot`, `mInteractRotation` and `mCameraOrientation` of each auth input
until the Place transaction leaves, with the move vectors and direction
flags turned to keep the movement; a Place transaction whose click differs
from the chosen one gets the chosen click. Protected by the
`PlacementAssist` capability; without it nothing is taken. Every hook acts
on the client thread only; the integrated server's calls pass through.

### `src/client/features/schematic/GhostPick.cpp`
Hooks: `GhostPickHook`
Meaning: `LocalPlayer::pickBlock` is the client's pick block input, called
on the client thread with the game's own hit (start, direction, position),
and asks the server for the block at the hit; Lamium handles a ghost in
front of the hit itself through `movePair` (L-263). In creative mode a
block not carried is given through a legacy transaction with
`InventorySourceType::CreativeInventory` actions (slot 1 create, slot 0
delete), only for items `CreativeItemRegistry` lists (gated: Schematic
pick, creative inventory give).

### `src/client/features/schematic/GhostRenderer.cpp`
Hooks: `GhostBlendPass`, `GhostPass`
Meaning: the block tessellator's private fields Lamium sets on its own
tessellator (render layer, shape set, region; and, from `GhostBlocks.cpp`
`PotPlant`, its `mBlockExtraDataMap` pot table, which a flower pot's
tessellation reads for its plant, L-302), the mesh data streams
(positions, colors, light UVs) it edits, the vertex streams, bounds and
count it fills directly (the sorted blended mesh, joined face meshes; outlines after their
first primitive), the alpha pass order,
the moving block renderer's blend material (taken to cull back faces and
write depth; `beacon_beam_transparent` without it) and the material name
`holo_hand_pointer`. Gated
(Schematic ghost blocks; entity models in `GhostMarks.cpp`).

### `src/client/features/visuals/BlockHighlightHooks.cpp`
Hooks: `HighlightBlock`, `HighlightShape`, `HighlightSection`, `HighlightRebuild`
Meaning: the vertices a designated cube adds to the chunk mesh (none added
means the block is hidden); `tessellateInWorld` as the dispatcher every
shape other than a full cube goes through, calling `tessellateBlockInWorld`
for its cube parts on the same thread, and called for blocks drawn as block
entities too (chests), which add no vertices; `RenderChunkBuilder::build` as
one 16-block section build, named by the first block tessellated in it;
`BlockType::mIsOpaqueFullBlock` as covering a neighbour's face; and when
chunks rebuild. The tessellator's `faces` argument is not the drawn faces
(it read all six for blocks that added no quad).
Gated (Block highlight). The list screen (`src/client/ui/HighlightView.cpp`, no
hooks) reads every type from `BlockTypeRegistry::mBlockLookupMap`, its
`mDefaultState` for the display name and the icon (`ItemStack::reinit`
from a block), and counts the recorded marks by the block now at each
cell. Its Entity highlight list (L-449) reads every type from the level's
`ActorFactory::mFactoryFunctions` (`ActorFactoryData::mIsAlias`, the
identifier's `mCanonicalName`), adds the runtime actors' type names, so a
failed read leaves only those, and names them by `entity.<id>.name`.

### `src/client/features/visuals/ConnectedSprites.cpp`
Hooks: `SpriteAtlas`, `SpritePackIndex`, `SpritePackLoad`
Meaning (`SpritePackIndex` sits on `ResourcePackLoader` since 26.60): the terrain atlas's `texture_data` entries (`texture_name`
"atlas.terrain"), the resource pack lookup (`getPackStackIndexOfResource`:
-1 makes the atlas skip an image; the string is the matched extension) and
the pair overload of `load` the atlas reads images through; the sprite
places from `BlockGraphics::getTextureUVCoordinateSet`. Gated (Connected
Textures): on an unverified game nothing is added.

### `src/client/features/visuals/ConnectedTexturesHooks.cpp`
Hooks: `ConnectedBlock`, `ConnectedDown`, `ConnectedUp`, `ConnectedNorth`, `ConnectedSouth`, `ConnectedWest`, `ConnectedEast`, `ConnectedPane`, `ConnectedPaneGlass`, `ConnectedRebuild`
Meaning: the chunk mesh's vertex positions and UVs for glass and panes,
`BlockGraphics` texture slots, and when chunks rebuild. Gated (Connected
Textures). The six face hooks come from one macro and are on
`BlockTessellator::tessellateFaceDown`, `tessellateFaceUp`, `tessellateNorth`,
`tessellateSouth`, `tessellateWest` and `tessellateEast`.

### `src/client/features/visuals/HideEffects.cpp`
Hooks: `EffectLocalScreen`, `NauseaMeshVisibility`, `NauseaMetadataVisibility`, `BossBarSpriteVisibility`, `BossBarTextVisibility`, `LegacyParticleVisibility`, `DataParticleVisibility`, `RainParticleVisibility`, `RainEffectMapping`, `RainEmitterVisibility`, `MediumFogVisibility`, `WeatherVisibility`, `PortalScreenVisibility`
Meaning: the local player's portal effect time (`mPortalEffectTime`, 0 to 1 in
a portal; the purple screen follows it); the nausea overlay's material and texture, the boss bar's control
names, particle effect names, the camera medium flags and fog values that
`setupFog` reads, and the weather density fields. Gated: fog and camera
medium, weather densities, the nausea mesh.

### `src/client/features/visuals/HideOffhand.cpp`
Hooks: `OffhandFirstPerson`, `OffhandItem`, `OffhandVisibility`, `OffhandAttachable`, `OffhandAttachableNoChecks`, `OffhandMap`
Meaning: the off hand is drawn through these calls in first person.
Since 26.60 the first-person pass draws the main hand through `renderItem` and
a flat offhand item straight through `renderObject`; `OffhandVisibility` skips a
`renderObject` outside `renderItem` during `renderFirstPerson`. A map in the
off hand is drawn by `_renderPhotoMapItem` with `isMainHand` false; `OffhandMap`
skips that call (`_renderMiniMapHand` runs after it and does not draw the map).

### `src/client/features/visuals/ServerPacks.cpp`
Hooks: `ServerPacksJoin`, `ServerPacksStack`
Meaning: `onStartJoinGame`'s first argument says whether the join is a local
world; `ResourcePackStackPacket` arrives after the download/acceptance
handshake, and its `mTexturePackIdsAndVersions` is the resource stack the
client applies (emptying it leaves vanilla textures, checked on BDS
2026-10-14). Gated: the packet change.

### `src/client/input/CustomInput.cpp`
Hooks: `CustomInputFocusLost`
Rebuild.

### `src/client/overlay/WorldOverlay.cpp`
Hooks: `WorldLines`
Meaning: the overlay materials `debug`, `lightning`, `holo_hand_pointer`
and `selection_box` (LineColor.h), and that `renderEntityEffects` runs once
per frame with the world matrix stack set up, and that `minecraft:redstone_wire`'s
`VanillaStates::RedstoneSignal` follows the server on the client (seen
2026-12-08, L-414; the redstone overlay reads it), and that the Ender
Dragon's eight part members hold world-space boxes on the client (L-30),
and that the client level's `getChunkTickRange()` gives the simulation
distance and `BlockSource::getHeightmapPos` the surface (L-249, simulated
chunks).

### `src/client/ui/SettingsScreen.cpp`
Hooks: `SettingsSceneRender`, `SettingsWorldBackground`, `SettingsSceneExit`, `SettingsSceneEntrance`, `SettingsSearchText`
Meaning: the common dialog screen owns focus and the cursor while Lamium
draws over it, and text arrives through `handleTextChar`.
