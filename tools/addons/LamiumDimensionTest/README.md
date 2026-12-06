# Lamium dimension test

A behavior pack that adds three add-on dimensions, for checking Lamium's
handling of dimensions with id 3 and up ([L-445](../../../docs/backlog/L-445.md)).
It is not part of the mod and is not released.

- `lamiumtest:workshop`: registered by script only (void, the game's default height).
- `lamiumtest:sky_islands`: `dimensions/sky_islands.json`, y 0 to 255, floating islands.
- `lamiumtest:deep_caves`: `dimensions/deep_caves.json`, y -256 to 255, a roofed room at y -201.

Copy the folder into `development_behavior_packs`, add it to a world (cheats
on helps), then sneak and use a compass for the travel menu, or run
`/scriptevent lamiumtest:go <workshop|sky_islands|deep_caves|back>`. Each
place is built the first time it is visited; "back" returns where you left.
