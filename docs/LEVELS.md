# Levels — Blender as level editor

Arena layout is authored in Blender and exported to glTF. Graybox code in
`game/src/arena_greybox.cpp` remains the fallback until a level GLB is present.

## Conventions

| Item | Rule |
|------|------|
| File | `assets/levels/arena_01.blend` → export `assets/levels/arena_01.glb` |
| Units | metres, Y-up on export |
| Grid | 1 m; wall modules 4 m |
| Ground | mesh named `ENV_ground` (static collision from mesh or `COL_*`) |
| Collision | empties / meshes named `COL_box`, `COL_capsule`, `COL_mesh` |
| Prefab spawns | empty named `SPAWN_<asset_id>` e.g. `SPAWN_prop_ink_urn` |

Custom properties (exported as glTF `extras`):

- `nu_asset` on a mesh or empty → spawn that runtime model ID at the node transform.
- `nu_collision` = `box` \| `capsule` \| `mesh` on `COL_*` nodes.

## Scale contract

The protagonist, Scoriath, is **2.3 m** tall (capsule radius 0.5 m, `game/include/player_body.hpp`).
The world is sized so that neither he nor the arena looks small:

| Kind | Size | Why |
|------|------|-----|
| Former humans (Imps, the Hunter) | 1.7–1.8 m | he towers over them |
| Human-scale details | real-world: steps 0.18 m, urns 0.9 m, brazier bowls 1.1 m, cages 2.3 m | these are what make his size readable |
| Architecture | monumental: columns about 7.5 m (1 m shaft), arches 6 m, wall 8–10 m, gate about 6.8 m | he stays small against the ruins |
| Arena I footprint | about 55 × 57 m walkable; outskirts and Inkin run on into the fog | no visible world edge |

Arena I is authored in v1 units and scaled by `kArenaScaleV2 = 1.3` at the end of the build
(`game/src/arena_greybox.cpp`). Map JSON carries `"version": 2`; maps without it are scaled by
1.3 (x / z and pool radii) on load (`game/src/map_data.cpp`). Props (`game/src/props.cpp`)
are authored directly at final scale and are not scaled again.

The camera sits near eye level behind his shoulder (pitch −12°, 6 m, FOV 55°). A higher,
steeper camera makes the whole arena read as a diorama: keep it low when tuning.

## Authoring loop

1. Build modular kit pieces (`env_arena01_*`) by hand on the grid.
2. Place kit + AI organic props in the arena `.blend`.
3. Add `SPAWN_` empties for repeated prefabs.
4. Export:

```powershell
# From tools/content (with Blender on PATH / NU_BLENDER set)
blender --background assets/levels/arena_01.blend --python tools/content/blender/export.py -- assets/levels/arena_01.blend assets/levels/arena_01.glb arena_01
```

Or use `nu-content` once level manifests are added (same export script).

5. Engine loads the level GLB, draws embedded meshes, spawns `SPAWN_*` via
   `ModelAsset` registry, and creates Jolt shapes from `COL_*`.

## Hot reload

In dev builds the game watches `data/models/**/*.glb` and reloads changed
props (see `AssetHotReload`). Level GLB hot-reload can follow the same pattern.
