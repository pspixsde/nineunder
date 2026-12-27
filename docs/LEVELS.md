# Levels

Arena I uses the in-game map editor and [arena_i.json](../assets/maps/arena_i.json). Arena II is [grown by scripts](#arena-ii-velmoras-comb).
The map stores terrain pieces, props, enemies, waves, spawn and exit positions.
`game/src/level_ground.cpp` builds the ground from it and `game/src/arena_greybox.cpp` places the environment kit.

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
| Architecture | monumental: columns about 7.5 m (1 m shaft), arches 6 m, gate wall 14–18 m, gate about 6.8 m | he stays small against the ruins |
| Arena I footprint | about 165 × 270 m, of it 13,000 m² walkable; the court before the gate is 97 × 59 m; crags and Inkin run on into the fog | no visible world edge |
| Terrain heights | terraces 1.8–3 m, the high ledge 4 m, sunken court 1.6 m deep; stair risers about 0.32 m; ramps 13–23° | Scoriath steps 0.4 m and walks slopes up to 50°; Imps step 0.45 m |

Arena I is authored in v1 units and scaled by `kArenaScaleV2 = 1.3` at the end of the build
(`game/src/arena_greybox.cpp`). Map JSON is in world units and carries `"version": 5`; maps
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

A way of about 300 m from the shore in the south (z 240) to the gate wall in the north (z −32). The hub forks: both wings must be
done, in either order, before the bridge comes down.

```text
                     the wall · THE GATE · the den (east)
                            The Threshold            sunken court, two waves, then the Wardens
                            The Pilgrims' Stair      first sight of the wall, then down to it
                          ══ drawbridge ══           up until both toll chains are broken
 The Long Wait ─────────── The Weighing Court ─────────── The Collectors' Yard
 husks, rib cage, spit     the great scales, pylons       coffins, carts, terrace
 [anchor 1]                                               [anchor 2]
                            The Drowned Colonnade    flooded nave, ambush
                          ── stone bridge ──
                            The Tally Road           first fight
                            The Ferryman's Landing   nobody here: look around
```

The map (`"version": 5`) says all of it; code only dresses it.

- **`ground`**: `room`, `path` and `bridge` shapes with a height. `level_ground.cpp` joins them into one floor. `side` is how high the land
  beside them stands: positive for crags, negative for a shore. Beside a `bridge` it is always a drop. `side` shapes change it locally. `sink` breaks that land away into a hole: its size is
  the hole, its height the ink at the bottom. It is out of reach, so keep it off the ground shapes. The edge along the wall and the
  den's mouth is always cut straight: gate, path, vale and cutscenes hang on it. The editor cannot change `ground` or `places`; edit the JSON.
- **`places`**: a box with a name, a line shown on first entry, and waves. Enemies placed or come out inside belong to it. They notice
  him only there and give up when he is well out of it. Its waves come out of its own husks and crevices once it is quiet, or when its anchor breaks
  (`onAnchor`). The `last` place brings the Wardens. Whoever was left behind on the way stays there.
- **`anchor`, `pylon`, `bridge`**: each anchor's chain runs over the nearest pylon to the raised leaf (`bridge` variant 0; variant 1 is the stone
  bridge). All anchors broken: it falls. Only his hands break an anchor. He stands 2.0 m from its middle at one of its four sides, so keep level ground
  free there, and room beside him for the camera (`startTollBreak` takes the best side there is).
  Land and rocks under a hanging chain stay low by themselves (`IslandShape::headroom`); props don't, so look at the `toll chain` lines of the probe after moving one.
  The nav grid always counts it as down; `IslandShape::bars` keeps everyone off it until then.
- **Room for more.** Dead ends, terraces and the side room east of the colonnade are there for loot and secrets.

**Where waves come from** (`game_encounter.cpp`; `nu_tests` checks the shipped map against these rules)

| Enemy | Out of | In the map |
|-------|--------|------------|
| Imp | a full husk: it cracks, shakes and bursts | `husk`, variant 1 (0 is empty). A place needs at least as many as its waves have Imps, and some empty ones among them |
| Hellhound | a crevice: two eyes, a growl a second before, then it runs out | `crevice`, variant 0 (cleft) or 1 (under a slab), opening toward local +Z. At least one where a wave has hounds, two are better |
| Scavenger Brute | the Wardens' den, last place only | Elsewhere place him: he roams up to 13 m around his spot, inside his place, and looks for urns, bones, coffins and empty husks there: give him some. Placed, he is neutral until provoked; out of the den he hunts at once. He walks out under the den's chains |

- From the front a full husk looks like an empty one. The back gives it away: open or only a seam. Now and then a full one near him twitches.
- Breaking a full husk lets its Imp out at any time before the Wardens come.
- **Setting a crevice.** The rock (`kit_crevice.py`) reaches 3.5 to 4 m to each side of the mouth and 5.5 m back; it stands in the land behind and goes on
  1.6 m under it. Keep props out of that and 3 m in front clear. The land steps down under the pocket by itself (`underCrevices`), and loose rocks keep
  out of the opening (`buildEdgeRocks`).
- **A crevice is a hole.** A blind pocket cut 3 m into solid rock: only the opening shows it, and the kit build fails if it can be seen into from anywhere else.
  Its walls darken with the open sky each spot still sees, so no dark is painted on the outside. The back is pure black, which the mist leaves alone near him
  (`mesh.slang`), and a body of `Surface::Dark` 1.7 m inside swallows shots (`updateProjectiles`). Anything else painted pure black looks like a hole too.
  Its boxes (`kCleft`, `kTrench` in `prop_shapes.cpp`) follow the rock's outline; a test measures them against the model.
- The editor saves the map when you leave it, heights included. Check the diff.

Run the game with `--start play --probe 1` after changing the shape or the map. It logs holes in the ground, leaks around the
edge, ways into the den, and places enemies can't walk between. Then it walks him over the whole arena with his own controller
(`game_probe.cpp`, about 1.5 minutes in a release build) and logs:

| Line | Means |
|------|-------|
| `he can't get out around` | **A trap.** Close the gap or make it 1.5 m wide |
| `enemies can't get out around`, `props push enemies off their way` | A pit or a jam for enemies |
| `toll chain … comes within` | Something, a brazier's flame included, is less than 0.5 m from a hanging toll chain |
| `he can stand where no enemy follows` | A nook too narrow for enemies' paths. They come as near as they can. Up to about ten cells (0.5 m each) is fine |

### Curse bowls

Five stone bowls always hold a curse. They are not map objects: their places are `sites` in `assets/data/curses.json`, set down on the nearest walkable ground, so
moving props or terrain there needs a look at them.

### The Wardens' den

The bosses' hiding place, a guard post cut into a bluff on the east edge (`buildDen` in `arena_greybox.cpp`, kit group `den`,
model in `assets/source/env/kit_den.py`). It stands outside the walkable ground and faces west, away from the sun.

| Item | Where |
|------|-------|
| Position, facing, footprint | `kDen*` in `level_ground.hpp`; `inDen()` keeps scenery out of it |
| Mouth | 8.12 m wide, about 6 m high under the lintel after `kDenScale`, for two Wardens abreast |
| The way the Wardens take | `emergeSpot` in `den_chains.cpp`; the hunt starts from `ArenaGreybox::den.outside` after the fade: there they have changed places, so that their trailing axes point away from each other |
| Chains across the mouth | Two, from the top rings, their underside 2.95 m up, so that a Brute (2.8 m) walks under them. `DenChains` (`den_chains.cpp`) works them out link by link; the kit has only the link (`den_link`) |

- **Nobody gets in.** One solid block fills the mouth for bodies and the camera. Shots fly on and are swallowed further in.
- **Nothing shows inside.** The throat is painted black, and six black sheets thicken toward the back, so no fire lights it.
- **Keep the yard clear.** Braziers and clutter stand to both sides of the mouth, nothing in front of it.
- `keepEnemyOnGround` pushes enemies back onto the island, so an enemy can't simply spawn inside. Brutes on their way out move along `Enemy::wayOut` until `riseTimer` ends.
- The cage beside the mouth hangs from its gibbet (`cage`, variant 2: `pos.y` is its floor). It swings when hit and can be broken.
- Clearing the last place starts a skippable scene. The Wardens stop at the chains, hook them over their axes, haul until
  they break and come out, then hunt from the yard. Skipping places both on the same marks, with the chains down. Both must die for the gate to move.
- After a change to the mouth, the chains or the `emerge` clip, check that axes and lanterns still clear the stone: `test_den_chains.cpp` does it roughly.
- Use `--start play --wardens 2` to go straight to the entrance after two seconds. The editor shows the pair at their marks.

### The way out of Arena I

Built in code (`buildGateSlot` and `buildExitPath` in `game/src/arena_dressing.cpp`), fixed to these numbers:

| Item | Where | Keep in step with |
|------|-------|-------------------|
| Length, position of the ink fall | `kIslandPathLength`, `kInkFallSetback` in `level_ground.hpp` | `nextLevel` in the map |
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
| `window_up_*`, `bay_up_*`, `pilaster_up_*`, `gatewall_up` | same as below them | the second storey: tall windows, the wheel window over the gate, the parapet |

- **Nobody sees over it.** What is beyond shows only through windows and breaches. A new opening needs its entry in
  `arena.openings` (at most `kMaxVeilOpenings`).
- The upper storey throws no shadow: the sun stands low behind the wall, and the court would lie in the dark.

- **Breaches are real holes.** The breach list of a bay in `kit.py` shapes the stone, the ledge and the rubble together.
  Shots fly through them; walking and the camera are still stopped by a plain box along the whole wall.

### Crags and edges

`arena_dressing.cpp` shapes the land beyond the ground (`outskirtsHeight`) and lays rock on it (`buildEdgeRocks`):

- `bedAt` beds every rock at the lowest land under it. Without it, rocks on a slope hang in the air.
- `rock_*` are for up to 2.4 m, `crag_*` (kit group `details`) for more: a small rock blown up shows its facets.
- Only the group `ruins` and the pieces named `crag_*` can be scattered. For any other piece `EnvArt::merge` does nothing.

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
| `assets/source/env/kit.py [groups…]` (+ `kit_lib.py`, `kit_journey.py`, `kit_toll.py`, `kit_details.py`) | `assets/models/env/arena_*.glb` | headless Blender 4.2 |

## Arena II: Velmora's Comb

Not made in the map editor. Scripts grow it from one description, and the game loads what they write. Coordinates in the scripts are
metres from the middle of the hall; in the game the whole Comb stands 1000 m east of Arena I (`kCombAt` in `comb.hpp`).

| Script in `assets/source/env/` | What it decides | Writes |
|--------|-----------------|--------|
| `comb_field.py` | The layout (rooms, ways, their widths, heights and zones), the shape of the flesh, the floor | nothing; the others read it |
| `comb_shell.py` | Walls, ceiling and floor as meshes; where he can walk; how open the air is | `models/env/comb_shell.glb`, `maps/arena_ii.ground`, `maps/arena_ii.air` |
| `comb_kit.py [names…]` (+ `comb_mesh.py`) | The pieces: columns of flesh, lumps, sacs, root skirts, ribs, vents, ice, shrines. Each has a coarse `_far` twin | `models/env/arena_comb.glb` |
| `comb_place.py` | What stands where, lamps, vents, drips, haze in the tunnel mouths, the landing, what blocks the way to Velmora; the places with their husks and creatures, the nests, the souls before her (`people()`) | `maps/arena_ii.json` |

Run them with plain Python (NumPy and Pillow, no Blender), each in under half a minute; `comb_place.py` takes about two. After a change to `comb_field.py` run
`comb_shell.py`, then `comb_place.py`. Then build: that copies the results beside the exe.

- **Keep the ways free.** `LANES` in `comb_place.py` holds the middle of every way and a ring round the drop; nothing solid is put there.
- **Walls and floor are solid, props are not by themselves.** One stops him only if it has a `post` (radius, height) or a `box` in `arena_ii.json`.
- **No steps in the shape.** A sudden jump in `comb_field.py` shows as a hard fin in the wall. Blend with `smooth`, never switch.
- **Nothing glows orange.** Fire in the Comb is dull crimson, so that Scoriath stays the brightest thing there.
- Weather, storm, lights and what is drawn: `game/src/comb.cpp` and `shaders/comb.slang`. Going in and out: `game/src/game_comb.cpp`.
- **The way through it.** Each branch ends at a nest. With all three destroyed the way out of the hall opens (`updateCombWay`), closes behind him in her chamber, and opens again when she is dead. Then the
  storm is still, the fence round the drop is gone, and a jump ends the run (`updateDrop`, `endRun`). Dev: `nests@t` in `--autoability` destroys all of them.
- To look at it: `--start comb` (standing) or `--start combwake` (as the ink fall leaves him) or `--start velmora` (before her chamber, nests destroyed), with `--at x,z,yaw,pitch` or `--cam`, in world coordinates.
  `--walk "x,z;x,z,1;…"` walks him from point to point with the real controller and logs where he gets stuck (`,1` takes a picture there, `,2` puts him there).
- After moving anything solid: `--start comb --probe 1`. It walks him over the whole Comb and logs every spot he can't get out of again.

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
