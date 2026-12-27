# Architecture

## Goals

- Custom engine for flexibility (combat feel, arena streaming, hot reload).
- Clear split: **engine** (reusable) vs **game** (Nine Under–specific).
- Windows / MSVC first; platform code isolated under `platform/`.

## Module dependency graph

```
game → engine
         ├── core
         ├── math
         ├── platform  → core
         ├── render    → core, platform, math
         ├── assets    → core, render
         ├── scene     → core, math
         ├── physics   → core, math, scene
         ├── audio     → core
         └── ui        → core, render, platform
```

`engine` must never depend on `game`.

| Module | Responsibility |
|--------|----------------|
| `core` | Types, asserts, logging, time, memory, jobs |
| `platform` | Window, input, filesystem (SDL3) |
| `render` | Vulkan device, swapchain, pipelines, materials |
| `assets` | Handles, glTF, textures, shader cache |
| `scene` | ECS (EnTT), transforms |
| `physics` | Jolt wrappers |
| `audio` | miniaudio wrappers |
| `ui` | Dear ImGui (debug) |
| `math` | glm config + helpers |
| `game` | Player, combat, enemies, arenas, run loop |

## Main loop

Fixed simulation at **60 Hz**, variable render with interpolation:

```
while running:
  wait until the GPU can take a frame   # first, so input and clock are fresh
  pump input / events
  accumulate wall time
  while accumulator >= dt:
    fixedUpdate(dt)   # physics, gameplay
    accumulator -= dt
  alpha = accumulator / dt
  variableUpdate(frameDt)
  render(alpha)
  present
```

## Rendering

`engine/render/src/renderer.cpp`, shaders in `shaders/mesh.slang` and `shaders/post.slang`.

- Vulkan 1.3: dynamic rendering, synchronization2.
- Forward shading into an HDR target with 4x MSAA, then ambient occlusion, bloom and an ACES / grade composite.
- One directional light with a single shadow map; up to 64 point lights in view; rim light; height fog.
- PBR metallic-roughness (glTF 2.0). Static and skinned meshes. Opaque, masked, alpha and additive
  pipelines (`nu::BlendMode`). Masked draws drop pixels in the shader (the vale and all it hides), so they skip the depth
  pre-pass and are shaded near to far, after the opaque ones.

### Performance

A frame, in order. Each step can be switched off with `--render-off <name>,...` to measure it or to compare pictures.

| Step | What it does | Name |
|------|--------------|------|
| Culling (`culling.hpp`, `mesh.hpp`) | Big meshes are split into chunks of up to 4096 triangles at load. Chunks, props and characters outside the view are skipped; characters use bounds that follow their joints. Static scenery past `RenderScene::drawDistance` (the fog has it) or a few pixels small is left out. | `cull` |
| Detail levels (`appendLods`, `DrawList::build`) | At load every mesh of 300 triangles or more gets coarser versions, each with about a third of the last one's triangles; big meshes get them per chunk too. A draw takes the coarsest one that strays less than about a pixel on screen, more in the haze, and one draw then replaces all its chunks. Shadows take the one that strays less than a texel, wherever the camera is. Double-sided sheets (grass, cloth) are never simplified. | `lod` |
| Batching (`draw_list.hpp`) | Equal mesh + material = one instanced draw. Per-draw data is in a storage buffer, not push constants. | `batch` |
| Shadows | Casters marked `DrawItem::isStatic` are drawn once into a kept map; each frame restores and redraws only the patches moving casters touch. | `shadowcache` |
| Lights (`light_clusters.hpp`) | The view is cut into 24 x 14 x 24 cells; a pixel only looks at the lights that reach its cell. | `lights` |
| Depth pre-pass | Opaque depth first, from a positions-only vertex stream, so covered surfaces are never shaded. | `prepass` |
| Material pipelines | One pipeline per kind of material (`ShaderClass`) instead of one shader that branches. | `shaders` |

Keep in mind when adding things:

- Triangles far away cost next to nothing now; close by they all count. Load many or big meshes with
  `MeshFactory::createAll`, which works out their detail levels side by side.
- Meshes over 10 m keep their rims at every level, because tiles must meet there.
- Set `isStatic` on anything that never moves, and never on something that does: the whole kept shadow map
  would be redrawn every frame.
- The colour pass only shades where its depth equals the pre-pass's to the last bit. All vertex positions go through
  `transform()` in `mesh.slang`; a second way of computing them gives holes.
- Surfaces in exactly the same place are decided by submission order: the first one wins.
- Nothing on the game thread may wait for the GPU or open files during play. Sounds that start in play are
  preloaded, UI glyphs upload inside the frame, log lines are written by a thread of their own.

Measuring: `--perf <csv>` logs CPU time, GPU time per pass, draws and triangles for every frame and prints a summary;
`list_ms`, `record_ms` and `ui_ms` are the renderer's share of `render_ms`; the rest builds the scene.
`--perf-after <s>` and `--perf-for <s>` pick the stretch. `--fullscreen 1` measures at the monitor's size. `--vsync 0` lifts the frame cap. `--fixedstep 1` makes
runs repeatable, for picture comparisons. Time the `release` preset; `dev` spends a little more CPU per frame.
`--validate 1` turns on the Vulkan validation layer: use it after every renderer change, and never while timing
(it costs about 10 ms of CPU per frame, which is why it is off otherwise).

Pipelines are compiled side by side at the first start and kept in `pipeline_cache.bin` beside the exe.

## Assets

- Source: `assets/` (Git LFS). The game reads staged data under `build/<preset>/game/data/`.
- Formats: glTF 2.0 / GLB, KTX2 where available, Slang → SPIR-V.
- Handles: generational IDs. Hot reload for shaders (and textures when wired) in `dev`.

## Physics

- Jolt Physics.
- Player: `CharacterVirtual` capsule, keyboard/mouse or gamepad.
  He steps up only onto what `setFoothold` allows (`isFoothold` in `surface.hpp`: the ground, stairs, pool rims); every placed prop
  is a wall to him, however low. `setVelocityFilter` changes the way he wants to go before the world stops it.
- Enemies have no physics bodies. What he walks into when he walks into one is worked out in `body_contact.cpp`: Brutes and
  Wardens are solid and he slides round them, Imps and Hellhounds are shouldered aside, a dash goes through all of them.
- Four object layers (`engine/physics/src/layers.hpp`): solid bodies, bodies only raycasts find, debris, and the character.
  Debris (`addDebris`: loose convex pieces) falls on solids and on itself; he walks through it and raycasts miss it.
- Static bodies: boxes, upright cylinders (column shafts) and triangle meshes, which bodies can share
  (`CollisionMeshPtr`). Raycasts hit triangles from the front only, as they are drawn.
- Each body can carry a `uint64` of user data; the game stores the surface it is made of and what
  it stops (`game/include/surface.hpp`), and `raycast` takes a filter on it.
- Scenery collides twice. Shots hit the drawn triangles (`EnvArt::addShotBodies`, not solid); walking and the
  camera use plain shapes (`prop_shapes.cpp`, `terrain.cpp`, the wall in `arena_greybox.cpp`). New scenery needs
  `addShotBodies` next to its draw. Check with `--shotview <file.ppm>`: it paints what shots hit from the camera.

## Threading (initial)

- Main thread: input, simulation, submit.
- Log thread: writes the log lines.
- Optional worker pool in `core` for asset decode / cooking (expand later).
- Tracy zones on hot paths.

## Game layout (`game/`)

`GameApp` is one class whose members are spread over files by system (v0.8):

| File | Holds |
|------|-------|
| `game_app.cpp` | Init / shutdown, asset loading, hot reload, settings + controls apply, screen transitions, intro, fixed / variable update |
| `game_abilities.cpp` | Fire, Q (the lava wave and its hits), the sprint-dash (steering, `moveOverride_`), barrier, ultimate, reload; cooldowns; reads the input actions; `--autoability` |
| `sludge_fx.cpp` | `SludgeFx`: the black sludge Imps spit. The shot (a ray-marched rope with a gut wound into it), drool, drops, bits of gut, splats that run down walls and dry. Looks only, no damage. Material flag `kMapSludge`, `sludgeBody` in `mesh.slang` |
| `ability_fx.cpp` | `AbilityFx`: everything Scoriath's fire leaves in the world. Shots and their wakes, impacts, the dash's torn track, the eruption, round scorches. Looks only, no damage. Burnt ground goes to `scene.burns` (`nu::BurnMark`): the stone's own material chars, cracks and glows, so marks follow steps and ramps (`burnSurface` in `mesh.slang`; the newest 128 count) |
| `barrier_fx.cpp` | The barrier's part of `AbilityFx`: the shell's two halves (sorted in front of and behind him), its states in time, sparks and splinters. The look is `shadeBarrier` in `mesh.slang` |
| `steel_fx.cpp` | The Wardens' part of `AbilityFx`, without fire: the air a fast blade cuts (one skinned ribbon, a joint per row, evenly spaced in time; `slashShape` in `mesh.slang`), and iron on stone (chips, slabs, dust) |
| `body_fire.cpp`, `fissures.cpp` | The flames, embers and drops on Scoriath's body; the cracks they come out of |
| `game_breakables.cpp`, `breakables.cpp` | Props that break: strikes, bodies per state, flying pieces, cages that come down as loose iron, the hanging cage that swings; the rules and shard motion (no GPU code, tested) |
| `game_xp.cpp`, `xp_trails.cpp` | XP on its way to him: where it seeps out of a body or debris and when, how it is drawn; how each bit sinks, crawls over the ground and climbs him, and how many and how bright for how much (`xpLook`; no GPU code, tested). Only looks: `addXp` has counted it already |
| `game_bodies.cpp`, `body_contact.cpp` | Body against body: who is in his way (`walkAmongEnemies`), who gives way to him (`enemiesGiveWay`), a passage one of them plugs, a dash that would end inside one; the rules (no GPU code, tested). `--autoability hug8` / `orbit8` press against the nearest enemy or circle it |
| `game_combat.cpp` | Damage, hit feel, projectiles (swept against the world and bodies), impacts, scorch / burn ticks, VFX, damage numbers, crosshair aim |
| `camera_feel.cpp` | What blows do to the picture and never to the aim: shake, dips, the widening view, how much a hit weighs in rapid fire; the camera over stairs and past walls (no GPU code, tested). `--camlog file.csv` with `--autoaim 1 --autofire 40` records a fight frame by frame (`--autoaim 2` also aims at body height) |
| `ink_fx.cpp`, `skin_mesh.hpp` | `InkFx`: what the ink does when something goes into it. The plunge of a shot (a thin film, spray, a slim jet, ripples, glow under a crust, steam), the wash and cords round his legs. Looks only, no damage. The skinned surface it draws them with. Every liquid is coloured by `inkSurface` in `mesh.slang`: pools, Inkin, the fall, splashes, sludge |
| `impact_fx.cpp` | `ImpactFx`: what the Brute's coffin throws up where it lands: dust, grit and stones that bounce. Looks only, no damage |
| `player_footing.cpp` | How deep the ink has him, whether he is falling and how hard he lands (no GPU code, tested) |
| `navigation.cpp` | The walkable grid and the way through it, ledges to jump down from included (`navDrop`, `leapArc`; no GPU code, tested). `--probe 1` checks and times every way |
| `game_probe.cpp` | `--probe 1`, second half: walks him everywhere and finds the spots he or an enemy can't leave (`docs/LEVELS.md`) |
| `clip_file.cpp` | Loads `<model>_<name>.glb`: clips that lie beside a model. They win over the model's own |
| `cloth_sim.cpp` | The cloth round Scoriath's hips (in `NineUnderLogic`, tested) |
| `game_death.cpp` | His death: the fall (steps, thuds, the slope he lies on), his fire going out, the slow camera, when the death screen comes up and skipping it |
| `game_finisher.cpp`, `finisher.cpp` | The finisher on a weak Imp or Hellhound (a `FinisherMove` each): picking it, the charge, the blow, the slam, the camera, the fire he draws out of it; the rules, healing and timing (`finisher.hpp`, no GPU code, tested) |
| `game_toll_break.cpp` | Breaking a toll stone by hand: the prompt, the walk up to it, the beats of his clip, the heat in the stone, the burst, the camera; the rules and how the pieces fly (`toll_break.hpp`, no GPU code, tested). `strikeProp` leaves toll stones alone: whatever breaks one calls `breakAnchor` |
| `game_enemies.cpp` | Enemy spawning from the map, wind-up, spit, death |
| `encounter.cpp` | Ink groups; the Wardens' axe timing and reach, when one twin may strike and where the other goes, what a raised lantern draws in, the surviving twin; the gate condition (no GPU code, tested) |
| `game_enemy_ai.cpp` | Enemy decisions and movement: roam, chase along nav paths, jump down ledges (`updateLeap`), separation; Imps check their spit arc and reposition for a clear shot; Hellhounds flank, wind up and lunge; the Brute steps in and slams (`slamDown`); `--aidebug` overlay |
| `game_scavenger.cpp` | The Scavenger Brute left alone and shot at: what provokes him, the props he breaks, his coffin as a shield. Rules: `scavenger.hpp` |
| `game_walking_sludge.cpp`, `walking_sludge.cpp` | The Walking Sludge: striking from the ceiling, fleeing, falling on him, its blows on the ground; how it finds a hold and crawls over whatever is there (`walking_sludge.hpp`, no GPU code, tested) |
| `sludge_rig.cpp`, `bile_fx.cpp` | Its body on top of the clips (pads, the stretching tentacle, hanging slime, wobble); the bile it drips and leaves (looks only) |
| `game_velmora.cpp`, `velmora.cpp` | Velmora: whom she hits and where, her eyes, the lightning, the souls she drinks, her death; what she does next and how an arm reaches a mark (`velmora.hpp`, no GPU code, tested) |
| `velmora_rig.cpp` | Her body on top of the clips: scythes brought to bear, her head, burst eyes, and where her parts are for shots and blows |
| `game_wardens.cpp` | The Unbound Wardens: who presses him and who circles, blows and kick (`updateAxe`, `tryKick`), the lantern (`updateLantern`, `drawIntoLantern`, `looseFlame`, `steerFlame`), the survivor's rage (`updateWardenRoar`), knocking the player onto his back (`knockPlayerDown`, `updateKnockdown`; its beats are in `knockdown.hpp`, no GPU code, tested), the fire in the lantern, the slash behind the axe |
| `swarm.cpp`, `nest_holes.cpp`, `game_swarm.cpp` | Swarmers and their nest. `swarm.cpp`: how they fly, circle, take turns to dive, fall and crawl, and when the nest wakes, pours and sleeps (`swarm.hpp`, no GPU code, tested). `game_swarm.cpp`: the same in the world, with walls, bites, sounds and the nest's collider. `nest_holes.cpp` is written by the nest's export |
| `hive_fx.cpp` | `HiveFx`: bile and bits of flesh out of nests and swarmers. Looks only, no damage |
| `game_snare.cpp`, `game_snare_fx.cpp` | The Wardens' chain snare: when they throw, its flight and what it hits, Scoriath bound and breaking out; then how it looks, every link drawn on its own (kit group `snare`). Beats, aim and the rules between the twins are in `snare.hpp` (no GPU code, tested). Dev: `snare@t` and `bind@t` in `--autoability` |
| `game_journey.cpp` | The way through a level: its places, who belongs to them, when their waves start; the toll chains and the drawbridge (`--place N` starts with the places before N cleared) |
| `bridge_chain.cpp` | The two toll chains, link by link: how they hang from anchor over drum to leaf, run out, fall and come to rest (no GPU code, tested). Dev: `tolls@t`, `toll0@t`, `toll1@t` in `--autoability` break them |
| `level_ground.cpp` | The ground a level is made of (`GroundShape` in the map): one grid of heights and distances to its edge, bars that shut a bridge (no GPU code, tested) |
| `game_encounter.cpp` | Waves coming out of husks, crevices and the den, the Wardens and gate, keeping bodies on the island and on walkable ground (`moveEnemy`), how far the lava wave rolls (`groundReach`) |
| `den_chains.cpp` | The two chains across the den's mouth, link by link: how they hang, go taut over the twins' axes, break and fall; and the twins' way out (no GPU code, tested) |
| `game_comb.cpp` | Going into Arena II and out again. Both levels stay built; `swapLevel` exchanges what the rest of the game calls the map (`LevelWorld`), `inComb()` says which one it is. What opens the way to Velmora, the jump into the drop and the end of the run |
| `comb.cpp` | `Comb`: Arena II itself. Loads its files on a thread of their own at start-up, builds it on the first visit; weather per zone, storm, lamps, vents, drips. How it is made: `docs/LEVELS.md` |
| `game_cutscene.cpp`, `cutscene.cpp` | The bridge, den, gate and Vale cutscenes (`AppScreen::Cutscene`): start, skip, end, his walk, titles; camera, cuts and how the vale goes over time (no GPU code, tested) |
| `game_skills.cpp` | The hub on `Tab`: the skill tree (pan, zoom, the card beside a node), buying a node, his passive's card, `refreshSkills` (effective tuning). A node's `icon`, `mark` and `gain` are in `skill_tree.json`, their names in `skill_tree.hpp` (pictures: `assets/source/ui/skills.py`). Dev: `--skills`, `--skillview` |
| `curses.cpp` | Curses, the rules: what a found one can become (`curseDeal`), taking it for good, what burning pays, what drops (no GPU code, tested). Names, texts, `stats` (the hub's table), runes and places: `assets/data/curses.json`, hot-reloaded in dev |
| `game_curses.cpp`, `game_curse_fx.cpp`, `game_curse_screen.cpp`, `ui/curse_art.cpp` | Curses in play (`CursePlay`): stones on the ground, `F`, and all their effects; how they look in the world; HUD slots, the card at his feet, their panel and details in the hub; the drawn stone (pictures: `assets/source/ui/curses.py`). `--curseview n` pins the details of place n. Dev: `--items id:rank,…`, `--itemseed n`, and `curse1@t`, `stone<id>:rank@t`, `take@t`, `burn@t`, `hub@t`, `nox6@t`, `click0.5:0.3@t`, `downF@t` / `upF@t` in `--autoability` |
| `game_menus.cpp` | Menus, Settings (incl. rebinding capture), HUD model, menu camera. Dev: `--gui 1.5` (interface scale), `--window 1280x720` |
| `ui/hud.cpp` | `Hud`: draws the `HudModel` and keeps its own motion (melting bars, reheating slots, flying Nox, the call to spend it). Knows nothing of the game. When to call is `skillCall` in `skill_tree.cpp` (tested); pictures are `ui::Art`, loaded by `GameApp::loadUiArt` |
| `game_editor.cpp` | Map editor, terrain previews and navigation refresh after prop edits |
| `arena_greybox.cpp`, `arena_dressing.cpp` | The island, wall, gate, path, outskirts and Inkin; paving and puddles |
| `props.cpp`, `prop_shapes.cpp` | Prop draws; their kit pieces, movement colliders and pool rims (no GPU code, tested) |
| `vale.cpp` | Sun-Glint Vale: its ground and grass (`docs/LEVELS.md` → *Sun-Glint Vale*) |
| `arena_terrain.cpp` | The ground grid mesh (render + physics) and terrain piece meshes |
| `env_art.cpp`, `mesh_builder.cpp` | The environment surfaces (`EnvMat`), the art kit and its merging into scene meshes; bevelled, chipped blocks and slabs |
| `arena_fx.cpp`, `ambient_fx.cpp` | Sky, mist, flames, window light, eyes in the crevices, exit sigils; ash and sparks |
| `game_render.cpp` | Frame render and scene draws |
| `game_player.cpp`, `game_audio.cpp` | Scoriath's model / glow; sound wiring |

Data the game is built around:

- **`tuning.hpp` / `assets/data/tuning.json`** — every gameplay number. Dev builds read the
  source file and reload it on save. `BALANCE.md` mirrors it (`scripts/sync_balance.ps1`;
  a test fails on drift).
- **`enemy.hpp`** — `Enemy` plus an `EnemyArchetype` per type (stats, ranges, attack kind,
  sounds). New enemy = new `EnemyType`, archetype row, `tuning.json` block.
- **`input_actions.hpp`** — named actions with one binding each (`nu::InputBinding`);
  gameplay never reads raw keys. Saved in `settings.ini`.
- **`terrain.hpp`** — `TerrainPiece` (terrace, ramp, stairs, basin) from the map; `Terrain`
  answers surface height, raycasts and gives physics boxes; `NavGrid` / `bakeNavGrid` mark
  where an enemy can stand and step (0.5 m cells). Rebuilt with the map (`rebuildWorld`).
- **`navigation.hpp`** — `NavPathfinder` (A* on the nav grid, no corner cutting, falls back
  to the closest reachable cell), `walkableLine`, `smoothPath`, `nearestWalkable`; `ShotArc`
  / `launchArc` / `arcBlocked`: the spit's flight, used both to fire it and to ask "do I
  have a shot?" (v0.10).
- **`run_state.hpp`** — `RunState`: what a run carries (HP, level, XP, Nox, owned skill ids,
  wave). Reset on death; the thing a save file will hold.
- **`progression.hpp`** — the XP curve and level rewards (`xpToNextLevel`, `addXp`), from
  `economy.*` in `tuning.json` (v0.12).
- **`skill_tree.hpp` / `assets/data/skill_tree.json`** — the skill tree as data (nodes with their prices,
  links, effects, the character's passive, descriptions with `{tuning.key}` placeholders), hot-reloaded in dev.
  `applySkillEffects` turns the file's tuning plus the owned nodes into the tuning that
  plays; majors are `SkillFlag`s the game code checks (`GameApp::hasSkill`) (v0.12).

`NineUnderLogic` (static library: tuning, input actions, map data, terrain + nav grid, navigation, kit math, progression, skill tree, prop shapes) has no GPU / window code and is
linked by both the game and `nu_tests`.

## Naming & includes

- Public headers: `engine/<module>/include/nu/<module>/...`
- Implementation: `engine/<module>/src/...`
- Include as `#include "nu/core/log.hpp"`.

## Build presets

| Preset | Optimizations | Asserts | Validation | ASan |
|--------|---------------|---------|------------|------|
| debug  | Off           | On      | `--validate 1` | On |
| dev    | On            | On      | `--validate 1` | Off |
| release| On            | Off     | Off        | Off  |
