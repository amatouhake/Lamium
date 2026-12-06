// Lamium dimension test: three add-on dimensions to check Lamium's handling
// of dimensions with id 3 and up (L-445). Not part of the mod.
//   lamiumtest:workshop     registered by script only (void, default height)
//   lamiumtest:sky_islands  dimensions/sky_islands.json, y 0..255
//   lamiumtest:deep_caves   dimensions/deep_caves.json, y -256..255, a roofed room
// Travel: sneak and use a compass, or /scriptevent lamiumtest:go <workshop|sky_islands|deep_caves|back>.
import { BlockVolume, system, world } from "@minecraft/server";
import { ActionFormData } from "@minecraft/server-ui";

const NS = "lamiumtest";
const PLACES = [
  { key: "workshop", label: "Workshop (script, default height)", spawn: { x: 0.5, y: 65, z: 0.5 }, build: buildWorkshop },
  { key: "sky_islands", label: "Sky Islands (JSON, y 0..255)", spawn: { x: 0.5, y: 101, z: 0.5 }, build: buildIslands },
  { key: "deep_caves", label: "Deep Caves (JSON, y -256..255, roofed)", spawn: { x: 0.5, y: -201, z: 0.5 }, build: buildCaves },
];
const idOf = (place) => `${NS}:${place.key}`;

system.beforeEvents.startup.subscribe((event) => {
  // The JSON ones are defined by their files; registering them too keeps them
  // when the files are not read (the game then warns and uses the JSON).
  for (const place of PLACES) {
    try { event.dimensionRegistry.registerCustomDimension(idOf(place)); }
    catch (error) { console.warn(`[lamiumtest] ${idOf(place)}: ${error}`); }
  }
});

function fill(dim, from, to, block) {
  dim.fillBlocks(new BlockVolume(from, to), block, { ignoreChunkBoundErrors: true });
}
function set(dim, x, y, z, block) {
  dim.getBlock({ x, y, z })?.setType(block);
}
function buildWorkshop(dim) {
  fill(dim, { x: -24, y: 64, z: -24 }, { x: 23, y: 64, z: 23 }, "minecraft:smooth_stone");
  for (let i = -24; i < 24; i += 8) {
    fill(dim, { x: i, y: 64, z: -24 }, { x: i, y: 64, z: 23 }, "minecraft:cyan_concrete");
    fill(dim, { x: -24, y: 64, z: i }, { x: 23, y: 64, z: i }, "minecraft:cyan_concrete");
  }
  fill(dim, { x: 4, y: 65, z: 4 }, { x: 6, y: 67, z: 6 }, "minecraft:oak_planks");
  set(dim, 2, 65, 0, "minecraft:crafting_table");
}
function island(dim, cx, cy, cz, r) {
  for (let x = -r; x <= r; x++)
    for (let z = -r; z <= r; z++) {
      const d = Math.hypot(x, z);
      if (d > r + 0.3) continue;
      set(dim, cx + x, cy, cz + z, "minecraft:grass_block");
      for (let y = 1; y <= Math.max(1, Math.round((r - d) * 0.8)); y++) set(dim, cx + x, cy - y, cz + z, "minecraft:dirt");
    }
}
function buildIslands(dim) {
  island(dim, 0, 100, 0, 6);
  island(dim, 22, 110, 6, 5);
  island(dim, -16, 94, 18, 4);
  set(dim, 2, 101, 2, "minecraft:cherry_sapling");
}
function buildCaves(dim) {
  // A room under a roof: Lamium's map switches to its cave view here.
  fill(dim, { x: -20, y: -202, z: -20 }, { x: 20, y: -188, z: 20 }, "minecraft:deepslate");
  fill(dim, { x: -19, y: -201, z: -19 }, { x: 19, y: -189, z: 19 }, "minecraft:air");
  for (let x = -16; x <= 16; x += 8)
    for (let z = -16; z <= 16; z += 8) set(dim, x, -189, z, "minecraft:glowstone");
  fill(dim, { x: 8, y: -202, z: -14 }, { x: 14, y: -202, z: -8 }, "minecraft:lava");
  fill(dim, { x: -12, y: -201, z: 6 }, { x: -10, y: -189, z: 8 }, "minecraft:stone_bricks");
  // A roof top with grass, for the surface view.
  fill(dim, { x: -20, y: -187, z: -20 }, { x: 20, y: -187, z: 20 }, "minecraft:grass_block");
}

async function loaded(dim, at, id) {
  const area = `${NS}_${id.replace(/[^a-z0-9_]/g, "_")}`;
  const manager = world.tickingAreaManager;
  if (manager.hasTickingArea(area)) manager.removeTickingArea(area);
  await manager.createTickingArea(area, {
    dimension: dim,
    from: { x: Math.floor(at.x) - 24, y: Math.floor(at.y) - 8, z: Math.floor(at.z) - 24 },
    to: { x: Math.floor(at.x) + 24, y: Math.floor(at.y) + 8, z: Math.floor(at.z) + 24 },
  });
  return () => manager.removeTickingArea(area);
}
async function go(player, key) {
  try {
    if (key === "back") {
      const saved = player.getDynamicProperty(`${NS}:back`);
      const back = typeof saved === "string" ? JSON.parse(saved) : null;
      const dim = world.getDimension(back?.dimension ?? "minecraft:overworld");
      const at = back ?? world.getDefaultSpawnLocation();
      if (!back) at.y = 100;
      const release = await loaded(dim, at, "back");
      player.teleport({ x: at.x, y: at.y, z: at.z }, { dimension: dim });
      release();
      return;
    }
    const place = PLACES.find((p) => p.key === key);
    if (!place) { player.sendMessage(`§c[lamiumtest] unknown place: ${key}`); return; }
    if (!player.dimension.id.startsWith(`${NS}:`)) {
      const l = player.location;
      player.setDynamicProperty(`${NS}:back`, JSON.stringify({ x: l.x, y: l.y, z: l.z, dimension: player.dimension.id }));
    }
    const dim = world.getDimension(idOf(place));
    const release = await loaded(dim, place.spawn, place.key);
    const builtKey = `${NS}:built:${place.key}`;
    if (!world.getDynamicProperty(builtKey)) {
      place.build(dim);
      world.setDynamicProperty(builtKey, true);
    }
    player.teleport(place.spawn, { dimension: dim });
    release();
    player.sendMessage(`[lamiumtest] ${idOf(place)}`);
  } catch (error) {
    player.sendMessage(`§c[lamiumtest] ${error}`);
    console.warn(`[lamiumtest] ${error}`);
  }
}
function menu(player) {
  const form = new ActionFormData().title("Lamium dimension test");
  for (const place of PLACES) form.button(place.label);
  form.button("Back (where you left)");
  form.show(player).then((response) => {
    if (response.canceled || response.selection === undefined) return;
    go(player, response.selection < PLACES.length ? PLACES[response.selection].key : "back");
  });
}
world.afterEvents.itemUse.subscribe(({ source, itemStack }) => {
  if (itemStack.typeId === "minecraft:compass" && source.isSneaking) menu(source);
});
system.afterEvents.scriptEventReceive.subscribe((event) => {
  if (event.id === `${NS}:go` && event.sourceEntity?.typeId === "minecraft:player") go(event.sourceEntity, event.message.trim());
});
world.afterEvents.playerSpawn.subscribe(({ player, initialSpawn }) => {
  if (initialSpawn) player.sendMessage("[lamiumtest] Sneak and use a compass to visit the test dimensions.");
});
