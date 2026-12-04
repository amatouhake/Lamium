# Lamium features

How Lamium's screens and gestures are used, how features work and where
they stop. Every setting with its default key and state, in four languages,
is in the [settings list](settings/en.md); problems with a workaround are in
the README's [Known issues](../README.md#known-issues). Sections follow the
sidebar of Lamium Settings.

## Settings screen

Press `L` in a world or on the title screen, or click "Lamium <version>" in
the title screen's bottom right corner, to open Lamium Settings. Views made of
one world's data, such as waypoints, open only in a world. `L` closes it
again.

- A sidebar/table layout fitted to Bedrock, with search.
- English, Japanese, Simplified and Traditional Chinese text, following the game language.
- Changes are saved at once; there is no Save/Cancel step.
- Hotkeys, Shapes and HUD layout are views of the same screen.
- On a small window the whole screen shrinks to fit; long descriptions scroll
  in the footer.
- Every feature has one switch, which its key also toggles. "All", each
  category and Hotkeys can reset their settings to the defaults.
- Features marked Exp. (experimental) are still settling.

### Keys

Lamium owns its key bindings; they do not appear in Minecraft's keyboard
settings. Bindings are edited under each feature or in the Hotkeys view.

- Clear unbinds an action and Reset restores its default.
- The Settings action cannot be cleared, so the UI cannot be locked out.
- New actions start unbound.
- Default keys: `L` settings, `M` world map, `Tab` player list (hold), `C`
  zoom (hold), `F` offhand swap, `F3` Debug View,
  `F3+B` Hitboxes, `F3+G` Chunk Borders and right click for Fake Offhand's
  use, and `Alt+Wheel` to move the schematic target away/closer.
- Hotkeys warns where a binding takes one of the game's own keys there; the
  game's Ctrl + Alt and Alt keys (copy coordinates, command macros) still
  reach the game.

## View

### Zoom

Zoom up to 50x with a smooth wheel. Optional: a magnification readout, and a
wide-angle view where the wheel goes below 1x, and a reset to the set
magnification on every release. Hold or toggle.

### Freelook

Turn only the view while the body keeps its direction and movement. Rear
third person by default; your previous view comes back afterwards. Hold or
toggle.

### FreeCamera

Fly the view freely while the player stays in place. Hold or toggle.

- Toggle keeps its position through menus; death, dimension changes and
  leaving the world turn it off.
- Adjustable speed in steps of 5; the game's sprint key while moving
  forward doubles the horizontal speed until forward movement stops.
- A player- or world-fixed position.
- The camera's own position and facing in the Info HUD and Debug View.
- Waypoints are added where the camera is.
- Optionally leaves when your body is hit.
- The hand, the hotbar or the whole HUD can be hidden while it flies.
- Underground, the view keeps the cave drawing for a while after the camera
  leaves terrain: switching redraws the view, slower at a large render
  distance, while keeping it costs frame rate in open space. 0 s switches at
  once (lightest); Always keeps it for the whole flight.
- Other players still see your body where it stands. Moving only the camera
  does not make the game load new terrain.

### Night Vision

Brightens the view locally, without a status effect. Optionally lights
everything evenly, with no dark rings by light sources.

Works under Simple and Fancy graphics, Vibrant Visuals and ray tracing. The
Darkness and Blindness effects stay dark. A mod that draws the world itself
(a shader mod running its own pipeline) follows the play screen, which asks
the player for the real effect; while Night Vision is on that question is
answered with yes, for night vision on the local player only, so such a mod
brightens too. No effect is given and nothing is sent to a server.

### Hide Offhand Item

Hides the first-person offhand drawing, shields included. Equipment and use
are kept. On Minecraft 1.26.60.05 the arm that holds an offhand map stays drawn.

### Hide effects

Hides the selected visual effects; one main switch turns the selection on.
Sound and gameplay stay unchanged.

- Rain and snow, and particles.
- The nausea color and the Nether portal's purple screen.
- Underwater, lava and powder snow fog.
- The distance fog on land, in the Nether and in the End.

Under Vibrant Visuals the distance fog stays. The carved pumpkin overlay and
the spyglass frame cannot be hidden.

### Connected Textures

Glass, glass panes, bookshelves and sandstone next to the same block draw as
one surface, without seams. Glass, bookshelves and sandstone keep the
texture's own scale. Stained glass joins only the same color.

Two child switches are off by default. "Edges at inside corners" keeps the
border where glass block walls turn a corner, on the inside of the turn;
"Edges at glass pane corners" adds an edge on the outside of an L-shaped
pane. The flat-notch corner texel is kept whenever Connected Textures is on.

Only these four kinds connect. Joined glass panes stretch their glass by one
texel at the joins instead of keeping the texture's own scale.

## HUD

### HUD layout and toggle toasts

A live HUD layout editor places and scales Lamium's HUD elements (25-400 %; Alt held while
dragging lets an element go past the screen edge), switches them on or off from a check on their name tag (a switched-off element
is drawn faint and hatched) and shows where the game's hotbar is. Toggle toasts give a short notice when a key turns a
feature on or off.

### Game HUD placement

Off by default. Lets the HUD layout editor move and resize four parts of
the game's own HUD, each with its own switch: the chat (at the bottom left
by default, as on Java Edition), the paper doll, the scoreboard and the boss bars. Each
can also be hidden while placed. Their text, backgrounds and fading stay vanilla.
Two more switches hide the game's position and days played lines, even where
a server's world shows them.

### Info HUD

Ordered information lines, among them coordinates (also scaled), biome
names and ids, difficulty, yaw/pitch, sprinting, horizontal and vertical
speed, real time and whether you stand in a slime chunk. Their order and position are set in the HUD layout.

### Target Info

A card for the block or mob you aim at: icon, name, hearts in real health
units (one heart per 2 HP), armor and bars such as growth. "States and details" adds
the block's own states and a mob's further details; "Block entity data" adds
what its block entity stores: a sign's text, a note block's pitch and
instrument, a lectern's book and page, a banner's patterns. "Distance"
adds how far the target is from your eye; a field inside another reads
"Field > Part", and a container's contents are never shown (the game keeps
only the copy the world loaded with). Each of these rows has a key that
switches it. A mob shows whether it is a baby and an adult animal whether
feeding put it in love; a breeding cooldown cannot be told apart, and the
time to grow up or breed again is not known to the client. "Liquids" shows
the water or lava you aim at instead of looking through it; a schematic's
water shows either way. The card looks for a target up to its Range,
or as far as the game draws with "Up to the render distance", which costs more
while you look across open ground.

### Player list

While `Tab` is held: the players with their faces, platform, dimension,
distance and permission marks. Where a player is is known only while they
share your dimension: elsewhere the list shows the dimension they were last
seen in, faded, without a distance.

### Debug View

A panel like Java Edition's F3 screen: game, world, look-at and PC details,
entity counts by kind and the most common entity types. The game's own
position line and paper doll are hidden while it is open, and where the Info
HUD covers them. Info HUD and Target keep their own settings; entity, chunk
and particle counts are what the client sees. It says whether you stand in a slime chunk. What the client
cannot know (server TPS, mob caps, local difficulty) is not shown.

### Durability HUD

Durability of the held item (its own switch, on by default), and
optionally the offhand and armor. Arrows
and fireworks are counted beside bow, crossbow and elytra durability. Items look as
they do in a slot: a loaded crossbow shows its arrow or firework.

### Inventory HUD and Used slots HUD

Your inventory as a 9x3 grid during play, and a counter of used slots such
as 13/36. Each works without the other.

### Offhand slot

The offhand item in a slot beside the hotbar, with its count and durability
bar.

### Saturation

Gold outlines on the hunger bar as far as your saturation reaches, from the
values the game already has; nothing shows while the hunger bar is hidden.
Holding food previews what eating it would add.

### Status effects HUD

Active effects with icons, numeric levels and remaining time. The game's own
effect icons are hidden while it shows.

## World

### Chunk Borders, Hitboxes and Light Level Overlay

- Chunk Borders: Java-style chunk edges and 16-block layers (`F3+G`).
- Hitboxes: nearby entity bounds with eye and look markers (`F3+B`).
- Light Level Overlay: light level on nearby floors. Red: monsters can spawn
  at any time; yellow: only at night. A large range fills in over a moment.

### Shapes

Boxes, cones, pyramids, ellipsoids, domes and more drawn in the world, saved
per world and per server (under the same saved data as its waypoints).
Create and edit them from Shapes in the sidebar.
A shape can follow the player, to judge its size while moving.

### Block highlight

The block types you pick glow in rainbow colors flowing across the world, so
they stand out far away and in the dark, up to the render distance. Aim at a
block and press the key to add its type, or remove it if it is listed. Only
faces open to the air (or water and other see-through blocks) glow, so a block
buried on every side never shows. Through walls (off by default) also shows
those faces behind terrain, fainter. Color picks the rainbow (default) or one
still color (cyan, yellow, pink, white), which is also lighter to draw;
Strength (default 50 %) sets how strongly the faces are colored, and at 0 %
only the edges show. Blocks of any shape glow as their whole cell, chests
and shulker boxes included. A list, opened from the
settings row, shows the listed types with a count of those nearby, removes
them, and adds any block type by searching its name or ID. Matching uses the
block name only, so deepslate ores are their own types. With many blocks in view, only the nearest glow.
Some servers may treat Through walls as unfair.

### Map (experimental)

The minimap and the world map are off by default. Waypoints and the death
point also show in the world while both maps are off.

#### Minimap

A HUD element colored from your block textures, built from the chunks your
game has loaded; areas not loaded yet stay dark and nothing is asked of the
server.

- Size, range, north or heading up, round or square.
- Compass, coordinates and biome lines.
- Hold a key to enlarge it.
- While FreeCamera flies it follows the camera, with a green arrow showing
  where the camera looks.
- Cave view: under a roof and in the Nether it shows the floors around your
  height. The Cave view row, or its key, fixes the surface or cave view, or
  returns to switching on its own. A Nether view row, with a key of its
  own, can choose another view for the Nether alone.

#### Map marks

Waypoints, schematic placements and shapes on the maps.
Each has its own switch (the same as in the world map's top bar), and "Shown
on" picks the minimap, the world map or both. Turning Map marks off hides
them from both maps; the world drawing is unchanged.

#### Radar

Nearby players, mobs and dropped items on the minimap: mobs as faces drawn
from the game's own models and players as their skins' heads, or as dots. "Shown on" also puts them on the world
map, where mobs and items appear once zoomed in far enough. Dots: light blue
players with their names, red hostile mobs, white passive and neutral mobs,
yellow items; those 8 or more blocks above or below are fainter. Armor
stands stay dots. Some servers may treat seeing mobs and players through
walls as unfair.

#### Slime chunks

Slime chunks shaded green on the maps, in the Overworld (on the world map at
first). On Bedrock they depend only on the chunk, so the same rule holds in
every world and on servers. Slimes spawn there below Y 40 (on a block at Y 38 or
lower) at any light level. The Info HUD's slime chunk line is its own setting.

#### Waypoints

Waypoints, with one added where you die, shown on the maps and in the world,
edited in a Waypoints screen. The key adds one where you stand: type a name,
pick a color, Enter adds it. Saved per local world, or per server address and
port. With Waypoints off nothing is shown, no death point
is recorded and reached temporary waypoints stay; saved waypoints are kept. To hide
only the markers, use "Show in the world" and the Map marks layer.

- Dying adds a waypoint named "Death point" with the date and time, drawn
  as a cross. It is
  temporary by default (removed when reached); "Temporary death point" off
  makes it a normal one. It is edited and deleted like any waypoint; each
  death adds its own.
- Temporary waypoints (a switch in the add prompt, which remembers the
  last choice) are drawn hollow, disappear when you get within a set
  distance (6 blocks by default; 0 keeps them) and are deleted with one
  click. One you are already near counts once you have moved away.

#### World map

A full-screen map (`M`) of the areas you have visited, recorded per world.
It opens whether or not Record is on; off only stops recording. While Record
is on, the terrain around you is recorded even with the minimap hidden; the
switch at the bottom of the map is the same setting. Saved per local world,
or per server address and port.

- Zooms out until everything explored fits on the screen.
- A side panel lists waypoints, placed schematics and shapes, with a link
  that opens the same place in ChunkBase's seed map.
- Schematic placements and shapes show on the map; a click selects one, and
  its menu shows or hides it or opens it in its own screen.
- The map's top bar holds the Map marks switches and an Information panel
  for slime chunks and the radar; they are the same settings as in Lamium
  Settings.
- Names show when the pointer is over a mark; an option shows them all.

## Schematics (experimental, off by default)

Place `.mcstructure` files from `mods/Lamium/schematics/` as ghost blocks and
build them.

- **Place:** move, turn and mirror placements; moves follow the way you
  look. Ghosts at the tint, size, opacity and outline width of your choice
  (80% size and opacity by default). At 0% tint only the outline tells ghosts
  apart. A smaller ghost is aimed at only where it is drawn, so you can aim
  between ghosts at inner ones. Outlines of 1 px are a game line, one pixel at
  any distance; a fraction is a bar that part of a block wide, thicker up
  close and a little more costly with large placements; None leaves only
  the mistakes' outlines. Outlines past a set distance are not drawn.
- **Layers:** show one layer of a placement, or everything up to it from
  either side, cut along the schematic's own X, Y or Z, so turning or
  mirroring the placement keeps the cut on the same blocks. Moving the cut
  while showing "All" goes back to the view you last adjusted.
- **Check:** see what is missing, wrong or in the wrong state in the world,
  in a Check list and a HUD. The target card names the ghost you aim at (not
  placed yet) with the expected block and what to change; a real block that
  differs says what is wrong first. Block entity data is compared too (a note
  block's note, a lectern's page, a flower pot's plant, a sign's text and more),
  unless "Ignore block entities" is on; with it off, block entities are
  compared for the selected placement only, the others by blocks and states.
  A container's contents are never compared. On Minecraft 1.26.60.05 a note block's
  instrument is neither compared nor shown for a ghost. The Check list filters
  by kind (all, wrong block, wrong state, not placed).
- **Ignore:** leave a place out of the counts (a key, the radial menu or the
  Check list, ghosts too), or ignore one difference on every such block of a
  placement ("Hinge" on every door), before it even differs, from Ignore
  settings in the Check tab. Kept with the placement; undo one or all.
- **Placement assist:** with "Placement assist" on, using a block on a
  ghost places the ghost's block there in its state (facing, half, axis),
  also on a ghost with only air behind it. The block comes into your hand
  first; when you do not carry it, a message says so. Where the state
  follows your facing, Lamium tells the server you look the needed way for
  that one placement. Whatever you hold is put away for it; look off the
  ghost to use a tool or food. With a smaller ghost size you reach inner
  ghosts between others, and aiming beside a ghost places a block of your
  own. The same press sets a repeater's delay, a comparator's mode and an
  open door, trapdoor or gate, and places the other slab or more candles,
  sea pickles, eggs or snow layers; a block already there is never
  switched, and one short of items gets more. Off by default, with an
  optional key.
- **Materials:** a file's blocks show as slots in the Files tab before you
  place it. Count the materials left against what you carry, Shulker
  Boxes included, in chests and stacks. A switch shows them as raw materials
  instead: what to gather, from the game's recipes. Another puts what is
  left among the wanted items of Recipes, which also shows what to make.
- **Save:** save an area of the world as a schematic, also larger than the
  render distance, by walking along it. Saved files use the game's current
  format and load in a structure block.
- **Controls:** a radial schematic menu (Move, Placement, Layers, Show and
  check, Area, Screen) holds every schematic operation; use the menu, keys or
  both. Every operation is reachable from either path (the "Move … →"
  entries use the target-cycle key). The key settings use the menu's groups,
  and the menu shows the keys you bound. Only Alt + wheel (move the target
  away or closer) is bound by default. Another key repeats the last menu
  adjustment with the wheel; "Repeat every menu step" (off by default) also
  covers the layer axis, mode and keep side. The menu opens small in the
  lower right by default.
- **Missing files:** a placement whose file is missing or cannot be read is
  reported once per world with a yellow notice, marked in the Placed list
  and named in the HUD. Its layer fields say the view is unavailable until
  the file loads. A file another program held open loads once it is released.
- **Drawing:** ghosts draw doors, beds, honey, water and lava, block entities
  with their saved data and entities as their models. The Files and Check
  tabs have a turnable 3D preview, the Check tab's turned and mirrored as
  placed; Shift + wheel slices it from the top, one level at a time.
  Entities keep their rest pose (a wolf's tail, zombie arms) with the default
  skin, sheep wool is not drawn, and an entity without a model shows as a
  dashed frame. Entities are checked by type near their spot and saved only
  by type, position and facing.
- **Map:** placements show on the minimap and world map, and can be selected,
  shown or hidden there.
- **Several at once:** Ctrl + click and Shift + click select several rows in
  the Placed, Shapes, Waypoints and Check lists and the map's side panel
  (Ctrl + click on map marks too) to show, hide, delete or ignore them
  together.

## Items

### Container previews and Item details

Inside the game's item tooltip. Container previews is a feature with its own switch. Item
details has a main switch and one switch per kind of line: Durability numbers, Work penalty,
Suspicious stew effect, Food values, Property values, Show ID, Show tags and Show NBT. The
first six are on by default. With the main switch off the tooltip is the game's own and the
other switches keep their values; Container previews' "Hide shulker box contents text"
still applies then. Every row has a toggle key (unbound).

- Shulker Box and Bundle contents, in a box right above the game's tooltip (for a
  Bundle, its contents tooltip below the pointer). With the pointer on the left of a
  Bundle's slot the box can cover part of that slot's icon; accepted by the maintainer
  2026-11-14.
- Remaining durability.
- What food restores: hunger and saturation as hunger-bar icons.
- The anvil work penalty ("Work penalty: +3 (2 anvil uses)"): the levels the item adds
  to any anvil use and how many times it has been through an anvil. An item that has
  never been through one shows nothing; a surcharge that no number of anvil uses
  gives (set by a command, say) is shown without the count. It does not predict what
  an operation will cost: that depends on the other item too.
- Above the food icons, a suspicious stew's effect outside Creative, in the game's
  words and colors.
- Property values, the values of the item's kind that the game knows and does not print,
  each only where the item has one, under the food icons: enchantability; a stack limit below 64 (above 1); the cooldown and the time the
  item takes to use, in seconds; how many items it smelts as fuel.
- Darker, its ID (with "#N" for a data value other than 0). Two more, off by default:
  "Show tags" lists its item tags, and "Show NBT" its NBT, one line per
  top-level entry, a compound or list as its whole text on that line, cut at 60
  characters; past 24 entries the rest is
  counted. Armor values and attack damage are the game's own lines and are not
  repeated. Enchantability is the number an enchanting table works from: the higher,
  the better the enchantments it offers.

### Search English names too

The recipe book and creative search find English names and IDs in any game
language. Creative search also finds enchanted books by their enchantments'
English names, on a game version Lamium was checked on.

### Inventory sorting

Merges and sorts inventory or container slots (in a container; its key is
unbound by default). Sorting
uses ordinary game operations, waits for matching responses between
operations and revalidates the affected region before continuing. Rejection,
missing responses or a changed screen stops the plan.

### Inventory transfer (experimental, off by default)

Moves items between your inventory and every item screen: chests, furnaces,
brewing stands, hoppers, beacons and more. The inventory screen and the
crafting table move between the main inventory and the hotbar (up is the
main inventory, down the hotbar). Furnace, brewing and beacon slots get
only what they accept; slot roles follow Minecraft. The wheel over a stack
on the destination side fills that slot unless it is full. Moving
everything keeps the hotbar. Each gesture has its own switch.

| Gesture | Moves |
| --- | --- |
| Wheel, Shift + wheel, drags | One item or a stack |
| Ctrl + wheel, Alt + click | Every item of a kind |
| Ctrl + Shift + wheel, Shift + Alt + click | Everything (the hotbar only when you start over it) |
| Shift + right drag | Leaves one in each slot |

With a stack on the cursor (only these two; every other gesture needs an
empty cursor):

| Gesture | Does |
| --- | --- |
| Shift + click on an empty slot | Puts the stack there and gathers the matching items from the other side |
| Shift + click outside the window | Drops the stack and the matching items on the side it came from |

With an empty cursor and the drop key held, drags drop instead of moving:

| Gesture | Drops from each slot you pass |
| --- | --- |
| Ctrl + left drag | One item |
| Shift + right drag | All but one |
| Shift + left drag | The whole stack |

Ctrl + Shift + the drop key over an item drops every item of its kind on
that side (the storage's, or your inventory's with the hotbar).

### Trades

- All trader levels: the trade screen lists every level. Locked trades are
  shown dimmed, with their items' names on hover.
- Repeated trades: Shift + right click on a trade row repeats it until it
  sells out, the inputs run out or the output no longer fits.

### Enchantment order (experimental)

Opened from its Open button or an unbound key. Choose what to enchant: a kind of item
(sword, pickaxe, ... or enchanted books to merge into one), or an item as it is: the
lighter cells after the kinds are the plan's item, then the item in your main hand. Turn on the enchantments you want; `-` and `+` change a
level, and `-` at the lowest level turns one off. Enchantments that exclude each other
are grey with the reason. "All highest" turns on everything at its highest level
without curses, taking the most common one of a group that excludes each other; "Last
choice" brings back what was chosen for that kind before.

The right side is the plan: the goal, the total with your level beside it and how many
of the materials (the item and the books) you have, the levels needed at once (the
dearest step) and the work penalty the finished item will carry, then the anvil uses
in order, each with its level cost and the prior-work part of it. A name in yellow is
something you do not have yet, a faint step is done, and a white bar marks the next
step; the last line says what to do next or what is still missing. The goal switches
between the fewest levels and the least prior work left on the result (later changes
then cost less). An order with a step of 40 levels or more is left out, as the anvil
refuses it; in Creative there is no limit.

With the main-hand item chosen, what it carries stays and its earlier anvil uses are
charged; a carried level can be raised, which costs only the difference. Books are
always counted as fresh, and two books of one enchantment are not merged into a higher
level. A plain book is not offered as an item to plan from, although the anvil does
enchant one from an enchanted book: the result is that book again with one more anvil
use on it, and the step list could not tell it from the other books afterwards.

The same plan is shown right of the anvil screen ("List the steps beside the anvil",
off until you turn it on), with the step whose two items lie in the slots highlighted and the
last line speaking of that pair (it matches a step, the game's cost differs, an item
is not part of the plan). The slots themselves are tinted: in the inventory the stack
to put left in cyan and the one to put right in pink, with the same colors on the
anvil's two slots while they wait; a slot holding the wrong thing in red; and the
result slot green when the pair is a step at the planned cost, yellow when the game's
cost differs, red when it is no step. Left of the anvil screen the same choices as in the
planner are shown ("Choose enchantments beside the anvil", on by default), so a plan
is made and changed with the anvil open: the kinds, the main-hand item's cell and
after it a cell for the item in the anvil's left slot, the set buttons and the
enchantment rows, with the wheel scrolling the rows; the goal is switched on the right
as in the planner. With that setting off, or without room on both sides,
only the steps are listed, with a "Change" button that opens the planner. Both step
aside for the game's item tooltip and close with the anvil; a finished plan is cleared
when the anvil closes (its enchantments stay under "Last choice"). An unfinished plan
opens as it was left, whatever is in the main hand or the slot. The plan lasts for the
session.

The cost rules were read from the anvil of Minecraft 1.26.60; on another game version
the planner says it is not checked and stays closed.

### Paste across book pages

On by default. A paste into a book that does not fit the page starts at the caret
and continues on new pages inserted after it, instead of being cut off; later pages
move back, and the text that followed the caret ends the last new page. The book
stays on the pasted page, with the caret at the end of the part that landed there,
so a second paste goes in before the rest of the first. If 50 pages would not be
enough, nothing is pasted and the pages needed are shown when the book closes.

### Recipes (experimental)

Lists every item beside the inventory and other item screens (not the
anvil), each creative entry apart: every enchanted book and rocket, and an
add-on's items that share one id. Click an item for its recipes, right click for what it is used in;
`R` and `U` do the same for the item under the pointer, also in the game's
own slots. A search field at the bottom narrows the list, as does "Can be
made". Items that differ only in their data (a filled map) are one item in
the lists, and the search field takes no pasted text. `A` keeps an item as a favorite, on the left. In creative the middle
button takes one of the item under the pointer, Shift + it a stack. The panels' layout is
arranged in an editor over the inventory ("Panel layout" in the
settings). Off by default;
details and what is still to come in [RECIPES.md](RECIPES.md).

### Plan (experimental)

`W` puts the item under the pointer on the list of wanted items, on the
left of item screens; the plan's window shows what to gather and what to
make for them, also in the Notes window. Works with Recipes off; what counts
as held is what you carry, and the stores while they are on. Off by default; details in
[PLAN.md](PLAN.md).

### Stores (experimental)

Containers you mark as stores, and your ender chest, count as held with
what they held when last opened: for the plan and for the schematic's
materials and HUD. While a container is open its switch is on the left;
optional outlines show the stores in the world. The Notes window lists them
with what you carry and the ender chest. Off by default; details in
[PLAN.md](PLAN.md).

### Mass Craft (experimental)

On the inventory and the crafting table, hold its key (unbound by default)
with the pointer over an item, in Lamium's lists or a slot of the game:
that item's recipe is laid in as many times as divide evenly, crafted and
the products thrown out, again and again for as long as the key is held.
Over the output slot it is the recipe lying in the grid. The key acts
after it was held for 0.3 s (0 to 1 s). When the
inventory is full and an ingredient is missing, stacks of the other
ingredients beyond the recipe's share are thrown out too. Off by default;
a server may limit how fast requests come. Details in
[RECIPES.md](RECIPES.md).

## Player

Two groups: action helpers (the first five below) and hands and equipment.

### Block Restrictions

Breaking modes anchored where you start breaking, including a height band.
The breaking modes are to be redesigned.

### Permanent Sneak and Permanent Sprint

Toggle sneaking or sprinting with a key. Permanent Sneak ends on death,
a dimension change or leaving the world; Permanent Sprint stays on, also
after a restart, until you switch it off. The game still decides when you
can sprint (moving forward, enough food), and an open menu pauses it.

### Edge Guard

Stops at block edges without sneaking, slowing down or crouching, with an
adjustable margin; drops up to about half a block stay walkable. Also works
on servers. In rare cases, such as heavy lag or a very small margin, you can
still drop.

### Sneak placement

Off by default. Using a held item on a chest, furnace, door, lever or another
interactive block acts as if you were sneaking: the item is placed or used
instead of opening or toggling the block. A hand with nothing to place (empty,
a tool, food) still opens, as does a block that cannot go where you click
(repeaters, doors and signs are not checked: their block is not known from
the item), and an
option turns it around so that sneaking opens. The default method only tells
the server you sneak just before the use, which delays it by about a
twentieth of a second and may slow you for an instant while walking;
"Crouch briefly" is for servers that pull you back or object.

### Auto Attack and Auto Use

Clicks for you in Periodic, Hold or Fast click mode. Your own clicks take
priority and it resumes when you let go; menus pause it, and leaving the
world switches it off. Servers may treat very fast input as cheating.

### Tool Switch and Weapon Switch

Picks the hotbar tool when mining, or the weapon that deals the most damage
to what you hit. Optionally fetches one from the inventory, into the
selected slot or a fixed one.

A drop priority, cycled with a key, decides between tools where the
enchantment changes what a block drops (read from the block's own drops):
Speed (default), Fortune (the highest-level Fortune tool that harvests the
block) or Silk Touch (a Silk Touch tool, even when slower). A block that
drops nothing without Silk Touch, such as glass or ice, always takes a Silk
Touch tool. Between equally good tools, the one used last wins. A tool is
fetched from the inventory only when the hotbar has none that fits; under
Fortune, also when the inventory holds a higher Fortune level.

### Hand Restock

Tops up consumed items in the same hand slot from the inventory or hotbar,
with a threshold and a source order. Swaps container remainders (bowls,
bottles, empty buckets) and refills an offhand totem after it saves you.
It does not refill tools (Tool Protection swaps a tool before it breaks).
Server timing, very fast use or an unclear inventory change can skip a refill.

### Fake Offhand

Uses a hotbar block or item as if it were in the offhand, also when the item
in your hand has nothing to do where you aim: places its blocks and switches
back, and when the main hand cannot act, throws projectiles, uses buckets
and launches fireworks (while gliding or at a block). Food, charged items
and use on entities are not supported from the target slot; containers
open as usual, and sneaking uses the item on them. Under Sneak placement its key
places on chests and other interactive blocks too.

### Offhand swap

Swaps the held item with the offhand (`F`, as in Java Edition).

### Death layout restore (experimental)

Picking up your dropped items puts the hotbar, armor and offhand, optionally
the whole inventory, back the way they were when you died. It works within 32
blocks of where you died and ends at the next death, when you walk away after
picking items up, or once you have spent 5 minutes in total within 48 blocks of
the place (dropped items are gone by then; time away does not count). Items
picked up since stay in the inventory and nothing is dropped; nothing happens
when the inventory was kept. On a server other players can keep the place
loaded while you are away, so the items can be gone before the layout ends.

### Tool Protection

On by default. At 1 durability a tool or worn elytra is swapped for a spare,
or mining stops.

### Auto Elytra

A key, a firework jump or a Riptide trident launch puts an elytra on; a
Riptide launch waits until you are in the air out of the water. The chestplate
returns a few seconds after landing, and landing in water counts. The jump
counts firework rockets in Fake Offhand's target slot too, while that feature
is on.

## General

### Game language

Changes Minecraft's display language without leaving the world, once per
10 seconds in a world (many changes in a row froze the game once).

### Saved data

A page under General listing what Lamium keeps for each world and server:
waypoints, schematic placements, the map (with a picture of it) and the
death layout, with their sizes. When a server's address changed, the server
you are in can be given the data saved under another name, for that port or
any port of the address; choosing deletes nothing. Data not in use can be
deleted, except on a game version Lamium was not checked on. The tool
screens say when other data holds more than the data in use; a docked panel
too short for that notice and its editor leaves the notice out.

### Skip server resource packs

A server's packs are accepted as it asks but not shown: the world looks
vanilla. Your own global packs stay off there too, as the game turns them
off for servers that require packs. Custom blocks, items or menus from the
server may look wrong. Local worlds keep their packs. Applies from the next
join.

### Calculator

A calculator over the game, with units for stacks, chests and shulker boxes,
history and copy buttons. Nothing is sent to chat.

Text fields in Lamium have a caret, paste and click placement.

### Game version check

On a game version Lamium has not been checked on, the parts that depend on
it (for example Night Vision's light, Edge Guard, Connected Textures, ghost
blocks) stay vanilla. The settings screen, toggle toasts and a toast on
joining a world say which features are paused.

## Diagnostics

Lamium writes diagnostics to `mods/Lamium/logs/lamium.log`, flushing
informational messages immediately so failures can be inspected while the
game is running. Logs rotate by size and date and keep at most seven
archives.
