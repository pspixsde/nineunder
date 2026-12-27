# Development State — Nine Under

High-level snapshot of where the project is. Update this when a version ships
or when the tech / content footprint changes in a meaningful way.

| Field | Value |
|-------|--------|
| **Game version** | `v0.25.0` |
| **Codename / slice** | Worth the price · Arena I complete, from the shore to the ink fall; Arena II behind it, from the landing to Velmora and the jump into the drop |
| **Last updated** | 2026-12-27 |
| **Primary platform** | Windows (MSVC / x64) |
| **Engine** | Custom C++20 + Vulkan 1.3 (`nu_engine`) |
| **Genre / camera** | Action-roguelite, third person |
| **Setting** | The Dread Pit (see `LORE.md`) |

Related docs: [`README.md`](README.md) (build), [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md),
[`CHANGELOG.md`](CHANGELOG.md), [`LORE.md`](LORE.md), [`PLAYTEST.md`](PLAYTEST.md) (what comes next),
[`BALANCE.md`](BALANCE.md).

---

## Current build

Arena I is playable from Scoriath's awakening along the way to the gate (eight places, two toll chains, a drawbridge), the Unbound Wardens, the gate opening and the
walk into Sun-Glint Vale. The ink fall drops him into Arena II, Velmora's Comb: three nests, one in each branch, open the way
to her chamber; her death stills the storm, and his jump into the drop ends the run at the main menu. The owner
playtested the combined Arena I content before the editor patch. [Focused checks](PLAYTEST.md#session-log) remain.

## What works today

### Engine / tooling

- CMake presets + vcpkg; latched key presses; character move-speed multiplier.
- GUI scale (ImGui font global scale + menu/HUD sizing).
- Free-cam look with RMB when cursor is visible (map editor).
- Settings persist (`%APPDATA%/NineUnder/NineUnder/settings.ini`); borderless fullscreen (F11);
  `PhysicsWorld::raycast` with a body filter (crosshair aim, shots, camera collision);
  static mesh and cylinder bodies; per-body user data (the surface a shot hits).
- Input: full keyboard + 5 mouse buttons, `nu::InputBinding`, latched mouse presses, press
  capture for rebinding. Gameplay reads named actions (`input_actions.hpp`); Settings →
  Controls rebinds them (saved, conflicts marked).
- Gameplay numbers in `assets/data/tuning.json` (`tuning.hpp`), hot-reloaded in `dev`;
  `BALANCE.md` synced by `scripts/sync_balance.ps1` and checked by `nu_tests`.
- `GameApp` split by system (`docs/ARCHITECTURE.md` → Game layout); `NineUnderLogic` library
  (tuning, input actions) shared with the tests; `nlohmann-json` via vcpkg.
- Dark-gothic UI theme (`game/src/ui/`: theme, HUD,
  menus) with OFL fonts; screenshot capture (F12, `--screenshot`); `--start <state>` dev flag.
  Before/after shots in `docs/screenshots/`.
- Render foundation: HDR target → bloom → ACES /
  grade composite; directional shadow map; 64 point lights (clustered); rim light; height fog; additive /
  alpha pipelines (`nu::BlendMode`); Slang-only shaders built by CMake. Game sets the mood in
  `GameApp::applySceneMood`. Shots in `docs/screenshots/stage_b/`.
- Tiling PBR environment textures with mipmaps, 4x MSAA, ambient occlusion, wet ground and
  puddles, a cloud sky, and soft sprites for flames, mist and sparks (`shaders/mesh.slang`).

### Gameplay / content

- Curses: two active and four passive slots, twelve to find, three ranks, fused with Nox, permanent for the run. See [the lore](LORE.md#curses), [the numbers](BALANCE.md#curses) and `game_curses.cpp`.
- Arena I; map data in `assets/maps/arena_i.json` (map v5: ground shapes, and places with
  their own waves of Imps, Hellhounds and Brutes). See [its shape](docs/LEVELS.md#the-shape-of-arena-i).
- Arena II, Velmora's Comb: a hall round a storm and three branches of snow, sand and ash, grown by scripts, with Imps, swarmers, sludges, three nests and Velmora. See [how it is made](docs/LEVELS.md#arena-ii-velmoras-comb).
- Terrain (`terrain.hpp`): Terrace, Ramp, Stairs and Basin pieces from the map give an
  analytic surface height, a terrain raycast and physics boxes; `arena_terrain.cpp` builds
  the ground as a 0.5 m grid mesh (render + Jolt mesh) with basins cut in, plus the piece
  meshes. A nav grid (0.5 m cells, step 0.45 m) is baked from terrain and props on load and
  on editor changes; enemies move through it (`moveEnemy`) and find A* paths over it
  (`navigation.hpp`, `game_enemy_ai.cpp`). Camera collision keeps the camera in front of walls.
- Enemy AI (`game_enemy_ai.cpp`): chase along paths, push apart. Imps check the real spit
  arc against the physics world ~5×/s, wind up only with a clear shot, and after 0.5 s
  without one walk to a vantage spot (clear arc, reachable, prefers high ground, avoids
  spots other enemies hold). Hellhounds flank while far, wind up (direction locks at 70 %),
  lunge 5 m and bite once, then recover. The Brute is neutral until he is hurt or a prop breaks near him, unless he comes out of the den; then he walks up, behind his coffin if he is shot at from afar, keeps his distance, heaves his coffin over his head
  (same lock) and slams a 3.1 m strip in front of him. `--aidebug 1` shows paths, has-shot markers and
  vantage spots. `--wave N` starts at wave N and `--wardens 0` starts at the boss entrance.
- Shots sweep against the world each tick (`updateProjectiles`); impacts spawn embers or
  ink, a fading mark, a light flash and a sound by surface (`surface.hpp`).
- Arena I stands on the ground its map describes (`level_ground.cpp`), dressed in code
  (`arena_greybox.cpp`: cliffs, crags, edge fence, wall with windows, gate, path, ink fall)
  with an art kit (`env_art.cpp`, `props.cpp`; `models/env/arena_*.glb`; override a prop with
  `models/env/<kind>.glb`), sky / mist / flames / ink (`arena_fx.cpp`), ash / ember
  motes (`ambient_fx.cpp`) and an encounter loop (`game_journey.cpp`, `game_encounter.cpp`): enemies belong to a place and hunt
  only there; its waves come out of its own husks and crevices, in the last place also out of the den. The gate sinks after both Wardens fall. Skippable scenes show
  the Wardens emerging, the gate opening and the walk into Sun-Glint Vale (see `docs/LEVELS.md`).
- Audio: `nu::AudioEngine` has cached one-shots, spatial
  sound, looping handles with fades, Sfx / Ambience / Music / UI buses and OGG Vorbis;
  `SoundBank` (`game/src/sound_bank.cpp`) maps events and loops to files with variants and
  placeholders; wiring in `game_audio.cpp`. File naming and sources: `docs/AUDIO.md`.
- GPU skinning: `gltf_loader.cpp` reads the first skin,
  its clips and JOINTS_0 / WEIGHTS_0 (bone-parented meshes become single-joint skins; static
  files load as before); `skinning.cpp` samples, blends and builds the palette; the renderer
  has skinned mesh / shadow pipelines (`skinned*.vert.spv`) and a per-frame joint buffer
  (set 0 binding 2, offset in `MaterialGpu::emissive.w`).
- Scoriath uses `chr_scoriath.glb` and a separate walk clip for the exit. See
  [character builds](docs/CHARACTERS.md) for his rig and clips. `BodyFire` anchors flames to
  the cracks in his rock plates. `PlayerAnimator` turns his body into the run, twists his
  spine toward the target and animates the cloth. Each planted foot triggers the `step_heavy`
  mix, an ash puff and a camera dip.
- Map Editor: place / drag Imps, Hellhounds, Brutes, ink pools, props and terrain pieces (size, height, yaw,
  broken variant, snap). Terrain previews update live. Prop collision and navigation refresh
  after edits. Spawn + Next Level
  (non-deletable); per place and wave: Imp, Hellhound and Brute counts.
- Play: spawn from map, ink that slows him and draws him down, next-level → main menu.
- [Progression](BALANCE.md#progression-v0120-playtest-18) covers XP per kill, the level curve
  and Nox rewards for clearing the waves and defeating the Wardens. XP bar with "LV n",
  level-up toast, embers and sound. `--level N`.
- Skill tree (TAB, pauses; `skill_tree.hpp`, data in `assets/data/skill_tree.json`,
  hot-reloaded): 28 nodes in four branches (Pyre, Magma, Ash, Ward) plus bridges, each with
  its own price in Nox or Pure Nox; minors
  change tuning numbers (effective tuning = file + owned effects), majors switch on
  behaviours: Kindling, Pyroclasm, Molten Wake, Twin Flow, Momentum, Cinder Rush, Barrier
  Nova, Returning Fire. Full-screen constellation with an emblem per major and a sign, a mark and a number per minor: pan, zoom toward the cursor, a card per node
  with live before → after numbers and what they mean in a fight. A card shows Scoriath's
  passive, the finisher. The SKILLS hint glows when the Nox in hand pays for
  any minor next to him (gold for a major). `--skills id,id`, `--skillview`.
- Damage alerts enemies, and a broken prop the Brute. The Imp spits, the Hellhound lunges and the Scavenger Brute slams.
  The two [Unbound Wardens](docs/CHARACTERS.md#unbound-warden-chr_warden-chr_warden_twin--the-gaoler-and-his-mirror-image)
  share one archetype and have separate mirrored rigs. One presses while the other circles behind him
  (`game_wardens.cpp`): chops, lunging sweeps, a kick, a chain snare for whoever stays away (`game_snare.cpp`), and a lantern that swallows shots and spills them as homing flames.
  `EnemyAnimator` samples combat clips from simulation timers and plays locomotion at ground speed.
  Corpses fall, hold and sink (`feel.corpseHold / corpseSink`).
  Imp spit leaves the animated jaw. Missing models fall back to the old capsule / box draws.
- `RunState` (`run_state.hpp`): HP, level, XP, Nox, Pure Nox, owned skill ids, wave — reset
  on a new run or retry.
- Finisher (`game_finisher.cpp`, right mouse) kills a weak Imp or Hellhound up close and restores HP, from a Hellhound hardly any.
- Scoriath fires molten rock with LMB. Q sends a Lava Wave over the terrain and interrupts attacks.
  Shift steers a slide that leaves scorched ground. E raises a barrier of molten glass.
  R reloads in place or on the move. Space triggers the ultimate. See [balance](BALANCE.md)
  for timing, range and damage. `--autoability` scripts these actions for checks.
- Stat model (`BALANCE.md`): D = a fireball (34); enemy HP = fireballs to kill (Imp 4,
  Hellhound 6, Brute 12); enemy damage = share of his 620 HP (spit 7.4 %, bite 13.5 %, slam 22.6 %). `nu_tests`
  checks the hits-to-kill targets against the shipped `tuning.json`.

### Lore / design docs

- World notes in `LORE.md`; `BALANCE.md` for numeric tuning proposals.

---

## Setup (developer machine)

See `README.md`. Short path: VS Developer shell → `cmake --preset dev` →
`cmake --build --preset dev` → `.\build\dev\game\NineUnder.exe`.

---

## Known gaps and limitations

### Content checks

- **Scoriath.** The isolated rebuild matches the rig, all clips and skin weights. The UV layout,
  textures and some vertex positions differ. Keep the playtested model until a visual review
  of a replacement. See [the export check](docs/CHARACTERS.md#rebuilding-characters).
- **Scavenger Brute.** Checked in scripted runs (rise, chase, slam, coffin return, shield, Q, scavenging, provoking, death); the feel of all of it, several Brutes at once, how strong his shield should be, and the difficulty of
  the Weighing Court and the last waves are not yet checked by hand. His sounds are placeholders, with no footsteps or coffin drag. Open on the model:
  finger and toe nails, a small pit in the skin of his upper back, a rough strap patch beside it.
- **Walking Sludge.** Checked in tests, scripted fights on its testing ground and in an unfinished version of Velmora's Comb (hanging, striking, fleeing, leaping off a wall, falling on him, blows on the
  ground, death). Not yet checked by hand: how it feels to fight, its damage and timing, several at once, together with other enemies. Q and the ground abilities do not reach it while it hangs. Its sounds are placeholders.
- **Wardens.** The twins reuse Brute sounds. Kick, lantern, flames, chain snare, pair play and rage are checked in scripted runs only: feel, fairness and the difficulty after buying skills are not yet checked by hand.
- **Swarmers and nest.** See [putting a nest into an arena](docs/CHARACTERS.md#swarmer-and-nest-chr_swarmer-chr_nest--what-lives-in-the-comb). Checked in tests and
  scripted runs: waking, the burst, circling, bites, shots, Q, the nest's death, the last crawlers, one nest among Arena I's columns, a long wall between them and him, his death with the swarm out, flying home
  into the holes, rising again. Not seen: two nests at once, curses and most skills on them. The sounds were never listened to by a person. Feel, difficulty, XP and how readable a full swarm is are not yet checked by hand.
- **Body collision.** Checked in tests and scripted fights (pressing, circling, dashes, a swarm, a corner, a plugged gap): how solid
  Brutes and Wardens feel, the pull of a swarm on his speed and the harder fights up close are not yet checked by hand.
- **Curses.** The rules are tested. Seen in scripted runs: all four active ones (The Stopped Count on a Brute and on both Wardens), The Held Breath, The Fifth Stroke, The Endless Hunt's count,
  The River's Crust, The Unfinished Sentence, The Collector's Grip; all five bowls taken from (the one in the Long Wait not seen up close); taking, fusing, burning, being full, a Brute's drop, a restart emptying
  the slots; `F` and `1` as real key presses; the hub's panel and details at interface scale 1.5 and 1. Not seen: the chain The Toll Link draws (its damage is), how much The Sinner's Thirst adds, how much faster The Endless Hunt feels, drops from coffins, Hellhounds and Imps, rebinding
  the new keys. A gamepad has no buttons for curses. Balance, how often stones turn up and how it all feels are not yet checked by hand. They have no sounds of their own; they borrow existing ones.
- **Arena II.** Checked in scripted runs: the walk through the ink fall, every way walked end to end without getting stuck, both shrine stairs, death and new runs from inside it, Vulkan validation;
  the whole chain from the open gate over the ink fall, and from the last nest over Velmora's death and the jump to the main menu and a second run. Each nest was also destroyed
  with fireballs, on its own; nobody has walked the whole arena and fought all of it in one go. Not yet checked by hand: how it feels to move and fight there, the camera close to walls and roots, how readable the dark corners are, how hard its creatures are for one who
  comes out of Arena I, whether it is clear that the nests are what to look for. It has no sounds or music of its own: the storm borrows the roar of the ink fall, and Arena I's music slot goes on.
- **Velmora.** Checked in tests and scripted runs: every one of her moves seen or logged, her scythes land within 0.11 m of their marks from the middle, the far edge and a corner of her chamber, standing
  still anywhere there is deadly, eyes burst by fireballs, those on her flanks each from its own side, a kill by fireballs (from 6 % of her HP), the souls drunk, dying to her, a second run. Not yet checked by hand: the whole fight, its difficulty and length,
  how readable her blows are, hitting the eyes on her flanks, the camera when she is right above him, curses and most skills on her. Her sounds are borrowed from Brutes, nests and the barrier.
- **Audio.** Review the Imp's Zapsplat wind-up and death sounds alongside the new models.
  Other mixes reuse them, so check [audio dependencies](docs/AUDIO.md) before replacing files.

### Gameplay and rendering

- Enemies steer independently. Hellhounds can wait below a terrace if there is no nearby ramp;
  they only jump down. The Wardens do not jump at all (`dropHeight` 0, no clips). Verify shot volumes against the rebuilt bodies, especially
  above the Imp's head and near the Hellhound's head and tail.
- Without foot IK or root motion, feet can slide at extreme speeds or float on steps and slopes.
- Flat impact marks can lift off curved surfaces. The renderer culls outside the view and uses
  a depth prepass. It has no mesh LODs or object-level occlusion culling.
- Dynamic music, sounds for Arena II and Velmora, and saving between sessions are on the [roadmap](PLAYTEST.md#roadmap).
  The menu and arena music slots are empty.

---

## Version history (state snapshots)

| Version | State summary |
|---------|----------------|
| **v0.1** | Foundation graybox Arena I. |
| **v0.1.1** | Menu, Imp stub, urns. |
| **v0.2** | Ranged combat kickoff + pause/death. |
| **v0.3** | Imp AI spit + melee + HUD polish. |
| **v0.4** | Full ability kit + settings + vignette / burn / scorch. |
| **v0.5** | Telegraph, hit feel, input reliability, HUD/economy stubs. |
| **v0.6** | Map editor, skill effects, ink slow, expanded arena. |
| **v0.7.0** | HDR/fog look, Arena I encounter loop (waves, gate), audio, GPU skinning, Scoriath, intro. |
| **v0.7.1** | Spawn on a landing slab, reliable intro skip, crosshair-true aim, fullscreen + saved settings, menu sounds / fonts, version label. |
| **v0.8.0** | Rebindable controls; tuning.json with dev hot reload; game code split by system; general enemy archetypes; RunState. Plays like v0.7.1. |
| **v0.9.0** | Arena I ~1.7× bigger with terraces, high ledge, stairs, ramps, sunken court (editor terrain pieces, map v3); shots hit the world with embers / ink, marks, flashes and material sounds; nav grid; camera collision. |
| **v0.10.0** | Enemies path over the nav grid and spread out; Imps reposition for a clear spit arc (around cover, onto high ground); the Hellhound (fast melee lunge, 26 m aggro); mixed waves (map v4); Hellhound lore. |
| **v0.11.0** | Q is a lava wave (rolls 9 m over the terrain, hits a line, breaks attacks); Shift is a steerable sprint-dash (no blink); stat pass: one model for damage, enemy HP and enemy hits (Imp 4 fireballs, Hellhound 6). |
| **v0.12.0** | Kills give XP, levels give Nox (Pure Nox every 3rd level); 28-node skill tree as a pannable constellation with six new majors (Kindling, Pyroclasm, Molten Wake, Twin Flow, Cinder Rush, Returning Fire); SKILLS hint glows when a node is in reach. |
| **v0.13.0** | Scoriath reforged: a top-heavy rock body with lava seams (new reference, same rig and clips); heavier movement (slower turns, a lean into acceleration, heavy footfalls with a new mixed step sound). |
| **v0.13.1** | Scoriath's body from the owner's sculpted mold: matte basalt, lava in the grooves, glowing eyes and mouth, rigid claw hands (same rig and clips); run cadence re-measured. |
| **v0.14.0** | Scoriath's hands. Paired palm bursts and new recharge audio, a crossed-arm barrier of orbiting basalt, and a 0.15 s sweep into Lava Wave. |
| **v0.15.0** | Creatures of the Pit: script-sculpted, rigged Imp (UAL refit, hunched) and Hellhound (quadruped rig), nine clips each driven by the AI's timers; corpses that sink; spit from the jaw. |
| **v0.16.0** | Stone and Ash · Arena I art, breakable props, collision and frame pacing. |
| **v0.17.0** | Molten Core · Scoriath's new rig, movement, clothing and body flames. |
| **v0.18.0** | Fire and Glass · Molten attacks, slide, reload, ultimate and barrier. |
| **v0.19.0** | Fangs and Sludge · Rebuilt enemies, black spit and Imp finisher. |
| **v0.20.0** | Sun-Glint Vale · Gate, causeway, two cutscenes and the walk to the ink fall. |
| **v0.20.1** | Housekeeping · Editor collision and navigation refresh, retired character files removed, current asset guides. |
| **v0.21.0** | Scavenger Brute · The third enemy, reworked Imp and Hellhound looks, a larger arena, the enemy testing ground. |
| **v0.22.0** | The Unbound Wardens · The den and the twin boss: pair play, kick, chain snare, lantern and the survivor's rage. |
| **v0.23.0** | Ink and weight · Ink that holds him, heavy falls, enemies jumping down ledges, the Hellhound finisher, his death, a calmer camera. |
| **v0.24.0** | The long way to the gate · Arena I as eight places with two toll chains; enemies out of husks, crevices and the den. |
| **v0.25.0** | Worth the price · Skill prices and stronger skills, the passive's card, the new HUD and its power-up cues. |

The [changelog](CHANGELOG.md) groups v0.16.0–v0.19.0 retrospectively in the v0.20.0 build, and v0.21.0–v0.24.0 in the v0.25.0 build.
