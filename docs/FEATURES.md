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
- Every switch and every choice in the settings has a key cell of its own,
  unbound until you bind it: in play the key toggles the switch or steps
  the choice to its next value, and a toast names the row and its new
  state. Number rows take no key; Item transfer's gestures show the press
  that does them instead.
- Hotkeys warns where a binding takes one of the game's own keys there; the
  game's Ctrl + Alt and Alt keys (copy coordinates, command macros) still
  reach the game.

## View

### FreeCamera

- The speed keys change the speed in steps of 5; the game's sprint key while
  moving forward doubles the horizontal speed until forward movement stops.
- The camera's own position and facing show in the Info HUD and Debug view.
- Waypoints are added where the camera is.
- Underground, the view keeps the cave drawing for a while after the camera
  leaves terrain: switching redraws the view, slower at a large render
  distance, while keeping it costs frame rate in open space. 0 s switches at
  once; Always keeps it for the whole flight. "No underground view" never
  switches: the lightest, but underground only some caves near the camera
  are drawn.
- Other players still see your body where it stands. Moving only the camera
  does not make the game load new terrain.

### Smooth camera

- The view follows the mouse late and smoothly, for recording: the body's
  view, Freelook and FreeCamera alike. Turn smoothness sets how late, and
  a fast flick catches up over the next frames.
- FreeCamera's movement eases in and out with its own Flight smoothness
  (up to about 3 seconds), so a recording has no sudden starts or stops.
- Zoom eases too while Smooth camera is on, with Smooth camera's own Zoom
  smoothness. Zoom's own Zoom smoothness (off by default) does the same
  for everyday use; Smooth camera wins while it is on.
- A menu, focus loss, world exit and dimension change drop the turn still
  to come. Turning is smoothed for the mouse only; controller and touch
  turning are left as they are.
- FreeCamera may redraw when it enters or leaves terrain; FreeCamera's
  Keep underground view "Always" avoids it at a frame-rate cost.

### Night vision

Works under Simple and Fancy graphics, Vibrant Visuals and ray tracing. The
Darkness and Blindness effects stay dark. A mod that draws the world itself
(a shader mod running its own pipeline) follows the play screen, which asks
the player for the real effect; while Night vision is on that question is
answered with yes, for night vision on the local player only, so such a mod
brightens too. No effect is given and nothing is sent to a server.

### Hide offhand item

Shields are hidden too. On Minecraft 1.26.60.05 the arm that holds an
offhand map stays drawn.

### Hide effects

Under Vibrant Visuals the distance fog stays. The carved pumpkin overlay and
the spyglass frame cannot be hidden.

### Connected textures

Only glass, glass panes, bookshelves and sandstone connect. Glass,
bookshelves and sandstone keep the texture's own scale; joined glass panes
stretch their glass by one texel at the joins. The flat-notch corner texel is
kept whenever Connected textures is on.

## HUD

### HUD layout

A live HUD layout editor places and scales Lamium's HUD elements (25-400 %; Alt held while
dragging lets an element go past the screen edge), switches them on or off from a check on their name tag (a switched-off element
is drawn faint and hatched) and shows where the game's hotbar is. The Offhand slot starts beside the hotbar and can be moved and scaled like the rest.
"Settings" on a selected element's toolbar, or a right click on the element,
lists what changes how it is drawn: its looks, background and text, and what
it shows.

### Game HUD

The parts switched to placed are moved and resized in the HUD layout editor;
the chat starts at the bottom left, as on Java Edition. Their text,
backgrounds and fading stay vanilla. The position and days played lines are
hidden even where a server's world shows them.

### Paper doll always shown

Keeps the game's paper doll shown the whole time in play, not only for a
while after sneaking, sprinting, swimming or flying. Hiding it (Debug view,
the Info HUD over it, Game HUD, F1) still wins.

### Target info

A card for the block or mob you aim at: icon, name, hearts in real health
units (one heart per 2 HP), armor and bars such as growth. "States and details" adds
the block's own states and a mob's further details; "Block entity data" adds
what its block entity stores: a sign's text, a note block's pitch and
instrument, a lectern's book and page, a banner's patterns. "Distance"
adds how far the target is from your eye; a field inside another reads
"Field > Part", and a container's contents are never among them (the game keeps
only the copy the world loaded with). Each of these rows has a key that
switches it. A mob shows whether it is a baby and an adult animal whether
feeding put it in love; a breeding cooldown cannot be told apart, and the
time to grow up or breed again is not known to the client. "Liquids" shows
the water or lava you aim at instead of looking through it; a schematic's
water shows either way. The card looks for a target up to its Range,
or as far as the game draws with "Up to the render distance", which costs more
while you look across open ground.

### Look into containers

Hold its key (unbound at first) while aiming at a chest, barrel or shulker box
to see what is inside without opening it. It works in your own worlds and in
worlds opened by a player with Lamium. A dedicated server needs Lamium Server,
which is not in a release yet; the settings screen says where it does not work.

While you host a world, guests with Lamium can see into its containers too.
`/lamium containers see off` stops that, `operators` leaves it to operators.
How it works: [SERVER.md](SERVER.md).

### Player list

Where a player is is known only while they
share your dimension: elsewhere the list shows the dimension they were last
seen in, faded, without a distance.

Five steps at the right show each player's ping, and a line under the list your
own ping with the server's TPS and MSPT. Others' ping, and on a server TPS and
MSPT too, need Lamium there; `/lamium ping see` decides who may see the pings.

### Debug view

A panel like Java Edition's F3 screen: game, world, look-at and PC details,
entity counts by kind and the most common entity types. The game's own
position line and paper doll are hidden while it is open, and where the Info
HUD covers them. Info HUD and Target keep their own settings; entity, chunk
and particle counts are what the client sees. It says whether you stand in a slime chunk. What the client
cannot know (mob caps, local difficulty) is not shown.

The server's TPS and MSPT, here and as two Info HUD lines, tell a lagging
server from a lagging PC. They work in your own worlds and where the server or
host has Lamium; `/lamium performance see` decides who may see them.

### Durability HUD

Items look as they do in a slot: a loaded crossbow shows its arrow or
firework.

### Saturation

Gold outlines on the hunger bar as far as your saturation reaches, from the
values the game already has; nothing shows while the hunger bar is hidden.
Holding food previews what eating it would add.

### Status effects HUD

Rows can show an effect's name, level and time, only its level and time, or
only its icon. In the icons-only form with the warning on, an icon flashes as
it runs out, like the game's own display; the flash is the warning itself, so
it stays on while animations are off. Saturation, Instant Health and Instant
Damage, which have no icon in the game, show the drumstick, a heart and a heart
outline. The game's own effect icons are hidden
while it shows.

## World

### Simulated chunks

The edge of the chunks the game simulates around you (where mobs, crops and
redstone run), as lines that do not follow the terrain: upright at its chunk
corners, and the edge itself every 16 blocks up the world. It uses the
simulation distance the game reports, and draws nothing when the game
reports none. "Other players too"
adds the areas around the other players the game sends positions for (those
nearby), merged with yours. It does not need Chunk borders on.

### Light level overlay

Red: monsters can spawn at any time; yellow: only at night. A large range
fills in over a moment.

### Redstone power overlay

The power (0-15) of nearby redstone dust as a number on the dust; unpowered
dust shows a faint 0. Only dust is numbered, not repeaters or comparators.

### Shapes

Shapes are saved per world and per server (under the same saved data as its
waypoints). Create and edit them from Shapes in the sidebar.

### Block highlight

The block types you pick glow in rainbow colors flowing across the world, so
they stand out far away and in the dark, up to the render distance. Aim at a
block and press the key to add its type, or remove it if it is listed. Only
faces open to the air (or water and other see-through blocks) glow, so a block
buried on every side never shows. Through walls also shows
those faces behind terrain, fainter. One still color is lighter to draw than
the rainbow; at 0 % Strength only the edges show. Blocks of any shape glow as their whole cell, chests
and shulker boxes included. A list, opened from the
settings row, shows the listed types with a count of those nearby, removes
them, and adds any block type by searching its name or ID. Matching uses the
block name only, so deepslate ores are their own types. With many blocks in view, only the nearest glow.
Some servers may treat Through walls as unfair.

### Entity highlight

Experimental. The entity types you pick get a box, up to the render
distance and through walls, so they are easy to find. Aim at an entity and
press the key to add its type, or remove it if it is listed. A list, opened
from the settings row, shows the listed types with a count of those nearby,
removes them, and adds any entity type by searching its name or ID.

### Map

Waypoints and the death point also show in the world while both maps are
off.

#### Minimap

A HUD element colored from your block textures, built from the chunks your
game has loaded; areas not loaded yet stay dark and nothing is asked of the
server.

- While FreeCamera flies it follows the camera, with a green arrow showing
  where the camera looks.
- Cave view: under a roof and in the Nether it shows the floors around your
  height; on the Nether's bedrock roof both maps show the surface. The Cave view row, or its key, fixes the surface or cave view, or
  returns to switching on its own. A Nether view row, with a key of its
  own, can choose another view for the Nether alone. The world map opens in
  the same view.

#### Map marks

Each layer's switch is the same as in the world map's top bar. Turning Map
marks off hides them from both maps; the world drawing is unchanged.

#### Radar

Nearby players, mobs and dropped items on the minimap: mobs as faces drawn
from the game's own models and players as their skins' heads, or as dots. "Shown on" also puts them on the world
map, where mobs and items appear once zoomed in far enough. Dots: light blue
players (minimap heads twice a mob face; names while the minimap is enlarged
or always with a switch; those beyond the minimap on its edge), red hostile
mobs, white passive and neutral mobs, yellow items; mobs 8 or more blocks
above or below are fainter. Armor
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
  distance (0 keeps them) and are deleted with one
  click. One you are already near counts once you have moved away.
- "Light beam" (off by default, under "Show in the world") raises a faint
  column of light in the waypoint's color from each waypoint shown in the
  world up to the build limit, so you can find it from far away; a faint
  copy shows through blocks. It follows the diamonds: the same range, held
  key and converted display. Death points and temporary ones are fainter.

#### World map

A full-screen map (`M`) of the areas you have visited, recorded per world.
It opens whether or not Record is on; off only stops recording. While Record
is on, the terrain around you is recorded even with the minimap hidden; the
switch at the bottom of the map is the same setting. Saved per local world,
or per server address and port.

- Zooms out until everything explored fits on the screen.
- A dimension an add-on adds gets a tab of its own once part of it is recorded.
- A side panel lists waypoints, placed schematics and shapes, one kind or all
  three under headings that fold. Names of all three can be changed there.
- Right-click a place or a waypoint to add a waypoint, teleport (where
  allowed) or copy its coordinates; on the ground also copy the seed or
  open the place in an outside seed map, ChunkBase or WKD World Explorer.
- Schematic placements and shapes show on the map; a click selects one, and
  its menu shows or hides it or opens it in its own screen.
- The map's top bar holds the Map marks switches and an Information panel
  for slime chunks and the radar; they are the same settings as in Lamium
  Settings.
- Names show when the pointer is over a mark; an option shows them all.
- Shift + drag chooses an area; its plate's button saves it as a PNG in
  `mods/Lamium/map-images/`, one pixel per block of the terrain shown
  (surface or cave), without marks, unrecorded parts transparent, at most
  8192 x 8192 pixels in all. The marks inside join the list's selection.

## Schematics

Place `.mcstructure` files from `mods/Lamium/schematics/` as ghost blocks and
build them.

- **Place:** move, turn and mirror placements; moves follow the way you
  look. At 0% tint only the outline tells ghosts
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
  switched, and one short of items gets more.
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
  adjustment with the wheel; "Repeat every menu step" also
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

Inside the game's item tooltip. With Item details off the tooltip is the game's own and
its switches keep their values; a Shulker Box's contents grid still shows then. Container
previews has five switches: Shulker Box previews, Bundle previews, one "Show empty
ones" for both, a Shulker Box's only item in its slot, and how full it is.

- A Shulker Box's contents inside the game's tooltip, under its text, as the box's 3 x 9
  grid in place of the game's list.
- A Shulker Box that holds one kind of item shows that item small in the bottom-right
  corner of its slot, so it reads without hovering: in the hotbar, the game's inventory
  and container screens, and the Inventory HUD. An empty box, or one with two kinds or
  more, shows nothing there. On a game version Lamium has not checked, only the
  Inventory HUD shows it.
- Off by default: in the same places, a bar at the bottom of a Shulker Box's slot shows how many of its
  27 slots are in use. An empty box has no bar; the bar goes from red to lime as
  the box fills, and is green and full length only when every slot holds a full stack.
  The small item is larger and just above the middle of the box while the bar is on.
- A Bundle: one box in the place of the game's bundle panel, as it looks (name line,
  cells, fullness bar and the chosen item's name above), with every stack, newest first.
  The wheel still chooses the stack the next right click takes out, among the stacks the
  game's panel would show; the rest are dimmed. Bundle previews off, or on a game version
  Lamium has not checked, the game's panel shows instead.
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
- Darker, its ID (with "#N" for a data value other than 0). Two more:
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

Sorting uses ordinary game operations, waits for matching responses between
operations and revalidates the affected region before continuing. Rejection,
missing responses or a changed screen stops the plan.

### Inventory transfer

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

### Enchantment order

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

The same plan is shown right of the anvil screen ("List the steps beside the anvil"), with the step whose two items lie in the slots highlighted and the
last line speaking of that pair (it matches a step, the game's cost differs, an item
is not part of the plan). The slots themselves are tinted: in the inventory the stack
to put left in cyan and the one to put right in pink, with the same colors on the
anvil's two slots while they wait; a slot holding the wrong thing in red; and the
result slot green when the pair is a step at the planned cost, yellow when the game's
cost differs, red when it is no step. Left of the anvil screen the same choices as in the
planner are shown ("Choose enchantments beside the anvil"), so a plan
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

A paste into a book that does not fit the page starts at the caret
and continues on new pages inserted after it, instead of being cut off; later pages
move back, and the text that followed the caret ends the last new page. The book
stays on the pasted page, with the caret at the end of the part that landed there,
so a second paste goes in before the rest of the first. If 50 pages would not be
enough, nothing is pasted and the pages needed are shown when the book closes.

### Recipes

Lists every item beside the inventory and other item screens (not the
anvil), each creative entry apart: every enchanted book and rocket, and an
add-on's items that share one id. Click an item for its recipes, right click for what it is used in;
`R` and `U` do the same for the item under the pointer, also in the game's
own slots. A search field at the bottom narrows the list, as does "Can be
made". Items that differ only in their data (a filled map) are one item in
the lists, and the search field takes no pasted text. `A` keeps an item as a favorite, on the left. In creative the middle
button takes one of the item under the pointer, Shift + it a stack. The panels' layout is
arranged in an editor over the inventory ("Panel layout and look" in the
settings and on the button left of the search field). Details and what is still to come in [RECIPES.md](RECIPES.md).

### Plan

`W` puts the item under the pointer on the list of wanted items, on the
left of item screens; the plan's window shows what to gather and what to
make for them, also in the Notes window. Works with Recipes off; what counts
as held is what you carry, and the stores while they are on. Details in
[PLAN.md](PLAN.md).

### Stores

Containers you mark as stores, and your ender chest, count as held with
what they held when last opened: for the plan and for the schematic's
materials and HUD. While a container is open its switch is on the left;
optional outlines show the stores in the world. The Notes window lists them
with what you carry and the ender chest. Details in
[PLAN.md](PLAN.md).

### Mass craft

On the inventory and the crafting table, hold its key with the pointer over an item, in Lamium's lists or a slot of the game:
that item's recipe is laid in as many times as divide evenly, crafted and
the products thrown out, again and again for as long as the key is held.
Over the output slot it is the recipe lying in the grid. When the
inventory is full and an ingredient is missing, stacks of the other
ingredients beyond the recipe's share are thrown out too. A server may limit how fast requests come. Details in
[RECIPES.md](RECIPES.md).

## Player

Two groups: action helpers (the first five below) and hands and equipment.

### Block restrictions

Breaking and placement stay inside a layer, a line or a wall, set by the
first block of the press and the direction you face, kept until you release
the button. Held placement goes where you look inside it, so a floor can be
laid by sweeping the view in one press. One key steps the shape; hold it and
turn the wheel to change the height in rows.

### Permanent sneak and Permanent sprint

Toggle sneaking or sprinting with a key. Permanent sneak ends on death,
a dimension change or leaving the world; Permanent sprint stays on, also
after a restart, until you switch it off. The game still decides when you
can sprint (moving forward, enough food), and an open menu pauses it.

### Edge guard

Stops at block edges without sneaking, slowing down or crouching, with an
adjustable margin; drops up to about half a block stay walkable. Also works
on servers. In rare cases, such as heavy lag or a very small margin, you can
still drop.

### Sneak placement

Using a held item on a chest, furnace, door, lever or another
interactive block acts as if you were sneaking: the item is placed or used
instead of opening or toggling the block. A hand with nothing to place (empty,
a tool, food) still opens, as does a block that cannot go where you click
(repeaters, doors and signs are not checked: their block is not known from
the item), and an
option turns it around so that sneaking opens. The default method only tells
the server you sneak just before the use, which delays it by about a
twentieth of a second and may slow you for an instant while walking;
"Crouch briefly" is for servers that pull you back or object.

### Auto attack and Auto use

Clicks for you in Periodic, Hold or Fast click mode. Your own clicks take
priority and it resumes when you let go; menus pause it, and leaving the
world switches it off.

### Swift mining

Holding attack breaks blocks at the fastest pace the game allows: each
broken block is followed by one release and re-press, skipping the pause
the game puts after a break. Works in survival and creative.

### Swift placement

Holding use with a block places without the game's delay. Bedrock's own
rules stay: after the second block the line is locked to one direction and
bridging works as usual. Aimed at a chest, door or other interactive block,
or adding to a block of the same kind (slabs, turtle eggs), held use keeps
the game's pace; once a block was added to one of its kind, it does so until
you let go. A brief press can place two blocks.

### Tool switch and Weapon switch

A drop priority, cycled with a key, decides between tools where the
enchantment changes what a block drops (read from the block's own drops):
Speed (default), Fortune (the highest-level Fortune tool that harvests the
block) or Silk Touch (a Silk Touch tool, even when slower). A block that
drops nothing without Silk Touch, such as glass or ice, always takes a Silk
Touch tool. Between equally good tools, the one used last wins. A tool is
fetched from the inventory only when the hotbar has none that fits; under
Fortune, also when the inventory holds a higher Fortune level.

### Hand restock

Swaps container remainders (bowls,
bottles, empty buckets) and refills an offhand totem after it saves you.
It does not refill tools (Tool protection swaps a tool before it breaks).
Server timing, very fast use or an unclear inventory change can skip a refill.

### Fake offhand

Uses a hotbar block or item as if it were in the offhand, also when the item
in your hand has nothing to do where you aim: places its blocks and switches
back, and when the main hand cannot act, throws projectiles, uses buckets
and launches fireworks (while gliding or at a block). Food, charged items
and use on entities are not supported from the target slot; containers
open as usual, and sneaking uses the item on them. Under Sneak placement its key
places on chests and other interactive blocks too.

### Death layout restore

Picking up your dropped items puts the hotbar, armor and offhand, optionally
the whole inventory, back the way they were when you died. It works within 32
blocks of where you died and ends at the next death, when you walk away after
picking items up, or once you have spent 5 minutes in total within 48 blocks of
the place (dropped items are gone by then; time away does not count). Items
picked up since stay in the inventory and nothing is dropped; nothing happens
when the inventory was kept. On a server other players can keep the place
loaded while you are away, so the items can be gone before the layout ends.

### Tool protection

At 1 durability a tool or worn elytra is swapped for a spare,
or mining stops.

### Auto elytra

A key, a firework jump or a Riptide trident launch puts an elytra on; a
Riptide launch waits until you are in the air out of the water. The chestplate
it replaced returns a few seconds after landing, and landing in water counts;
an elytra you put on yourself stays on. The jump counts firework rockets in Fake offhand's target slot too, while that feature
is on.

## General

### Game language

In a world the language changes at most once per 10 seconds (many changes in
a row froze the game once).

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

Units for stacks, chests and shulker boxes, history and copy buttons.
Nothing is sent to chat.

Text fields in Lamium have a caret, paste and click placement.

### Game version check

On a game version Lamium has not been checked on, the parts that depend on
it (for example Night vision's light, Edge guard, Connected textures, ghost
blocks) stay vanilla. The settings screen, toggle toasts and a toast on
joining a world say which features are paused.

## Diagnostics

Lamium writes diagnostics to `mods/Lamium/logs/lamium.log`, flushing
informational messages immediately so failures can be inspected while the
game is running. Logs rotate by size and date and keep at most seven
archives.
