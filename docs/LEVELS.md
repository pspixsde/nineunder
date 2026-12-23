# Levels

Arena I uses the in-game map editor and [arena_i.json](../assets/maps/arena_i.json).
The map stores terrain pieces, props, enemies, waves, spawn and exit positions.
`game/src/arena_greybox.cpp` builds the island and places the environment kit.

## Editing Arena I

Launch `.\scripts\run.ps1 --start editor --nav 1` from the repository root.
Use WASD and Q/E to move, right mouse to look, and left mouse to drag. **Show where enemies
can walk** draws the navigation grid. Move a prop and release the mouse. Its old footprint
should open and its new footprint should block travel. Rotation, scale and variant changes
also refresh the grid. **Save** and **Back to Menu** write the map. In dev this edits the
source JSON, so review the map diff before committing.

## Scale contract

The protagonist, Scoriath, is **2.3 m** tall (capsule radius 0.5 m, `game/include/player_body.hpp`).
The world is sized so that neither he nor the arena looks small:

| Kind | Size | Why |
|------|------|-----|
| Former humans (Imps, the Hunter) | 1.7–1.8 m | he towers over them |
| Human-scale details | real-world: steps 0.18 m, urns 0.9 m, brazier bowls 1.1 m, cages 2.3 m | these are what make his size readable |
| Architecture | monumental: columns about 7.5 m (1 m shaft), arches 6 m, wall 8–10 m, gate about 6.8 m | he stays small against the ruins |
| Arena I footprint | about 97 × 82 m walkable (was 73 × 73 up to v0.20); outskirts and Inkin run on into the fog | no visible world edge |
| Terrain heights | terraces 1.8–3 m, the high ledge 4 m, sunken court 1.6 m deep; stair risers about 0.32 m; ramps 13–23° | Scoriath steps 0.4 m and walks slopes up to 50°; Imps step 0.45 m |

Arena I is authored in v1 units and scaled by `kArenaScaleV2 = 1.3` at the end of the build
(`game/src/arena_greybox.cpp`). Map JSON is in world units and carries `"version": 4`; maps
without a version are scaled by 1.3 (x / z and pool radii) on load (`game/src/map_data.cpp`). Props (`game/src/props.cpp`)
are authored directly at final scale and are not scaled again.

### Terrain pieces (introduced in map v3)

Height comes from terrain pieces in the map, placed in the map editor (`game/src/terrain.cpp`):

| Piece | What it is | `pos.y` / `size` |
|-------|------------|------------------|
| `terrace` | Raised block with a paved top | `pos` is the centre of its footprint and the height it stands on; `size` = width, height, length |
| `ramp` | Slope rising toward its local +Z | low end at `pos.y`; `size.y` = rise, `size.z` = run |
| `stairs` | Steps of about 0.32 m rising toward local +Z; variant 1 is broken | as the ramp |
| `basin` | Sunken court cut into the ground (always at ground level) | `size.y` = depth |

`yaw` turns a piece about +Y. Ramps and stairs that end at a terrace or basin rim open
the rim. Everything else (Imps, pools, props) stands on the surface under it: its `pos.y`
is the surface height, which the editor sets. The nav grid is baked from the pieces and
props; check it with **Show where enemies can walk**.

The camera sits near eye level behind his shoulder (pitch −12°, 6 m, FOV 55°). A higher,
steeper camera makes the whole arena read as a diorama: keep it low when tuning.

### The shape of Arena I

A rounded rectangle, cut straight by the gate wall in the north and by the den in the east. `kIslandRadiusX/Z`, `kIslandPower`
and `IslandShape::center` in `arena_greybox.hpp` are the shape. Paving, litter, the ink's rise, the nav grid and collision all
follow it. The wall line (`kIslandWallZ`) stays where it is: gate, path, vale and both cutscenes hang on it.

Run the game with `--start play --probe 1` after changing the shape or the map. It logs holes in the ground, leaks around the
edge, ways into the den, and places enemies can't walk between.

### The Wardens' den

The bosses' hiding place, a guard post cut into a bluff on the east edge (`buildDen` in `arena_greybox.cpp`, kit group `den`,
model in `assets/source/env/kit_den.py`). It stands outside the island's outline and faces west, away from the sun.

| Item | Where |
|------|-------|
| Position, facing, footprint | `kDen*` in `arena_greybox.hpp`; `inDen()` keeps scenery out of it |
| Mouth | 8.12 m wide, about 6 m high under the lintel after `kDenScale`, for two Wardens abreast |
| Where the Wardens start and stop | `ArenaGreybox::den`: `inside[2]`, `outside[2]`, `yaw` |
| Chains across the mouth | `den.chains`, drawn apart from the rest so that they can fall |

- **Nobody gets in.** One solid block fills the mouth for bodies and the camera. Shots fly on and are swallowed further in.
- **Nothing shows inside.** The throat is painted black, and six black sheets thicken toward the back, so no fire lights it.
- **Keep the yard clear.** Braziers and clutter stand to both sides of the mouth, nothing in front of it.
- `keepEnemyOnGround` pushes enemies back onto the island, so an enemy can't simply spawn at `inside`.
- Clearing the final wave starts a skippable scene. Each Warden follows his track out of the den, then
  starts hunting from the yard. Skipping places both on the same marks. Both must die for the gate to move.
- Use `--start play --wardens 2` to go straight to the entrance after two seconds. The editor shows the pair at their marks.

### The way out of Arena I

Built in code (`buildGateSlot` and `buildExitPath` in `game/src/arena_dressing.cpp`), fixed to these numbers:

| Item | Where | Keep in step with |
|------|-------|-------------------|
| Length, position of the ink fall | `kIslandPathLength`, `kInkFallSetback` in `arena_greybox.hpp` | `nextLevel` in the map |
| Piers beside the path | `kPathPiers` in `arena_dressing.hpp` | the arch, pillars and cage standing on them in the map |
| How far the gate sinks | `kGateTravel` in `arena_greybox.hpp` | the depth of the slot |

The slot is only drawn: the floor above it stays solid, so nobody falls in.

### The gate wall

`buildArenaOneGreybox` in `game/src/arena_greybox.cpp` places kit pieces from `kit.py` bay by bay (7.54 m each) to both sides of
the gate. Which piece stands where depends on how far it is from the gate:

| Piece | Kit group (GLB) | Where |
|-------|-----------------|-------|
| `window_0/1` | `windows` | the bays nearest the gate, with iron bars |
| `bay_0/1` | `wall` | the bays after that |
| `pilaster_0/1/2` | `piers` | between those bays, right through the wall |
| `bay_far_0/1`, `pier_far` | `piers` | everything further out, half lost in the mist: plain masonry, few triangles |

- **Breaches are real holes.** The breach list of a bay in `kit.py` shapes the stone, the ledge and the rubble together.
  Shots fly through them; walking and the camera are still stopped by a plain box along the whole wall.

### Sun-Glint Vale

Two worlds lie north of the wall in the same place: the vale and what is really there (the *truth*: path, piers, crags, ink fall).
`EncounterState::valeLeft` says how much of the vale stands, 1 to 0. Only the vale scene lowers it; the menu shows the vale, the
map editor the truth.

- **The vale is geometry** (`game/src/vale.cpp`: ground, hills, grass blades near the camera; look in `shaders/vale.slang`).
  `valeHeight` is flat where he walks, at the height of the real ground: his feet always stand on the truth.
- **Who gives way:** `shaders/veil.slang` decides for every pixel beyond the wall's north face. `veilOrder` is the order in which
  it goes: path, plain, hills, sky. Both worlds use the same function, so there is never a hole between them.
- Light, shadows and fog follow it. Things in the truth throw no shadow on grass (`kValeShadowsGone`), and shots do not
  hit them, while the vale stands.
- To look at it: `--vale 0..1` holds it at one stage; `--start gate` and `--start vale` play the two cutscenes.

### Environment art kit

Two scripts write everything Arena I is dressed with. Edit them, not their output:

| Script | Writes | Run with |
|--------|--------|----------|
| `assets/source/env/textures.py [names…]` | `assets/textures/env/*` (tiling albedo, normal, ORM) | Python with numpy + Pillow |
| `assets/source/env/kit.py [groups…]` (+ `kit_lib.py`) | `assets/models/env/arena_*.glb` | headless Blender 4.2 |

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
