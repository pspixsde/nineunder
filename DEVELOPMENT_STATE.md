# Development State — Nine Under

High-level snapshot of where the project is. Update this when a version ships
or when the tech / content footprint changes in a meaningful way.

| Field | Value |
|-------|--------|
| **Game version** | `v0.15.0` |
| **Codename / slice** | "Creatures of the Pit" — modelled, animated Imp and Hellhound |
| **Last updated** | 2026-12-22 (Arena I art, unreleased) |
| **Primary platform** | Windows (MSVC / x64) |
| **Engine** | Custom C++20 + Vulkan 1.3 (`nu_engine`) |
| **Genre / camera** | Action-roguelite, third person |
| **Setting** | The Dread Pit (see `LORE.md`) |

Related docs: [`README.md`](README.md) (build), [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md),
[`CHANGELOG.md`](CHANGELOG.md), [`LORE.md`](LORE.md), [`FUTURE_CHANGES.md`](FUTURE_CHANGES.md),
[`BALANCE.md`](BALANCE.md).

---

## One-line status

**Arena I as an editable, textured encounter with height and two enemy types**: about 1.7×
bigger, with terraces, a high ledge, stairs, ramps and a sunken court, all placed in the map
editor. Fireballs and Imp spit hit the world. Enemies find paths over the baked nav grid;
Imps only spit with a clear arc and otherwise move to a spot that has one; Hellhounds run
him down and lunge. Waves mix both. Scoriath's kit is final in mechanics (graybox VFX): Q
rolls a lava wave that breaks attacks, Shift is a sprint he can steer, and the numbers come
from one stat model (`BALANCE.md`). Kills give XP and levels give Nox to spend in a 28-node
skill tree (a pannable constellation) whose majors change how an ability plays. Scoriath has
his v0.13.1 body (a sculpted mold, top-heavy, basalt plates with lava in the grooves, glowing
eyes) and moves like it: slow turns, a lean
into his acceleration, heavy footfalls. The Imp and the Hellhound are modelled, rigged
creatures whose clips follow the AI (wind-up, lunge, stagger, death and a sinking corpse). On v0.8.0's foundations (rebindable controls,
`tuning.json`, `Enemy` archetypes, `RunState`). Arena I has its
own art kit (unreleased); combat effects are still simple shapes.

---

## What works today (v0.15.0)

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
  grade composite; directional shadow map; 32 point lights; rim light; height fog; additive /
  alpha pipelines (`nu::BlendMode`); Slang-only shaders built by CMake. Game sets the mood in
  `GameApp::applySceneMood`. Shots in `docs/screenshots/stage_b/`.
- Unreleased: tiling PBR environment textures with mipmaps, 4x MSAA, ambient occlusion, wet ground and
  puddles, a cloud sky, and soft sprites for flames, mist and sparks (`shaders/mesh.slang`).

### Gameplay / content

- Arena I; map data in `assets/maps/arena_i.json` (map v4: waves list Imps
  and Hellhounds).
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
  lunge 5 m and bite once, then recover. `--aidebug 1` shows paths, has-shot markers and
  vantage spots; `--wave N` starts at wave N.
- Shots sweep against the world each tick (`updateProjectiles`); impacts spawn embers or
  ink, a fading mark, a light flash and a sound by surface (`surface.hpp`).
- Arena I is a bounded island built in code
  (`arena_greybox.cpp`: outline, cliff, edge fence, wall with windows, gate, path, ink fall)
  with an art kit (`env_art.cpp`, `props.cpp`; `models/env/arena_*.glb`; override a prop with
  `models/env/<kind>.glb`), sky / mist / flames / ink (`arena_fx.cpp`), ash / ember
  motes (`ambient_fx.cpp`) and an encounter loop (`game_encounter.cpp`): map Imps = wave 1,
  further waves rise from ink pools, gate sinks after the last wave, exit unlocks.
- Audio: `nu::AudioEngine` has cached one-shots, spatial
  sound, looping handles with fades, Sfx / Ambience / Music / UI buses and OGG Vorbis;
  `SoundBank` (`game/src/sound_bank.cpp`) maps 35 events + 6 loops to files with variants and
  placeholders; wiring in `game_audio.cpp`. File naming and sources: `docs/AUDIO.md`.
- GPU skinning: `gltf_loader.cpp` reads the first skin,
  its clips and JOINTS_0 / WEIGHTS_0 (bone-parented meshes become single-joint skins; static
  files load as before); `skinning.cpp` samples, blends and builds the palette; the renderer
  has skinned mesh / shadow pipelines (`skinned*.vert.spv`) and a per-frame joint buffer
  (set 0 binding 2, offset in `MaterialGpu::emissive.w`). Maddoc
  (`models/character/chr_pyre_keeper.glb`, built by
  `assets/source/character/chr_pyre_keeper/build_glb.py`) is driven by `PlayerAnimator`
  (`game/src/player_animator.cpp`, glue in `game_player.cpp`) on the 60 Hz sim.
- Scoriath (`chr_scoriath.glb`, v0.13.1 body: the owner's Tripo mold of
  `references/scoriath_SECOND_REFERENCE.jpeg`, surface rebuilt by `build_from_mold.py`):
  2.3 m, top-heavy, 26k tris, rigid claw hands, UAL rig and 12 clips, built by the scripts in
  `assets/source/character/chr_scoriath/` (`docs/CHARACTERS.md`). Heavy movement in
  `PlayerAnimator`: turn rate 6, a chest lean toward the smoothed ground acceleration
  (`bendSpine`), footfalls at the run's foot plants with the `step_heavy` mix, an ash puff at
  the planted foot and a camera dip (`feel.footfallKick` / `feel.footfallAsh`).
- Map Editor: place / drag Imps, Hellhounds, ink pools, props and terrain pieces (size, height, yaw,
  broken variant, snap); the arena rebuilds live; nav overlay; Spawn + Next Level
  (non-deletable); per-wave Imp and Hellhound counts.
- Play: spawn from map, ink slow 50%, next-level → main menu.
- Progression (`progression.hpp`, `BALANCE.md` → *Progression*): kills give XP (Imp 10,
  Hellhound 15); XP to the next level 40, +10 a level; each level pays 2 Nox, every 3rd
  also 1 Pure Nox. Arena I reaches level 4: 6 minors and 1 major. XP bar with "LV n",
  level-up toast, embers and sound. `--level N`.
- Skill tree (TAB, pauses; `skill_tree.hpp`, data in `assets/data/skill_tree.json`,
  hot-reloaded): 28 nodes in four branches (Pyre, Magma, Ash, Ward) plus bridges; minors
  change tuning numbers (effective tuning = file + owned effects), majors switch on
  behaviours: Kindling, Pyroclasm, Molten Wake, Twin Flow, Momentum, Cinder Rush, Barrier
  Nova, Returning Fire. Full-screen constellation: pan, zoom toward the cursor, tooltips
  with live before → after numbers. The SKILLS hint glows when a node is in reach (gold for
  a major). `--skills id,id`, `--skillview`.
- Imp telegraph / aggro bang while aggroed; damage always aggros. Enemies are a general
  `Enemy` with an `EnemyArchetype` (`enemy.hpp`): the Imp (ranged spit) and the Hellhound
  (melee lunge, own growl / lunge / death sounds). Both are skinned models
  (`chr_imp.glb` on the refit UAL rig, `chr_hellhound.glb` on a hand-keyed quadruped rig);
  `EnemyAnimator` samples wind-up, lunge, recover, rise and stagger clips from the sim timers
  and plays locomotion at ground speed. Corpses fall, hold and sink (`feel.corpseHold / corpseSink`).
  Imp spit leaves the animated jaw. Missing models fall back to the old capsule / box draws.
- `RunState` (`run_state.hpp`): HP, level, XP, Nox, Pure Nox, owned skill ids, wave — reset
  on a new run or retry.
- Kit (`game_abilities.cpp`, geometry in `kit_math.hpp`): fire (LMB); **Q lava wave** winds up for 0.15 s. Two
  flows erupt under his hands and join into a crest that rolls 9 m over the terrain (`groundReach`: climbs steps and
  ramps, stops at walls and the shore), hits each enemy on its level once, knocks it back and
  breaks a wind-up or lunge; basalt crest, cooling path and scorch marks, own mixed sound.
  **Shift sprint-dash**: 16 m/s for 0.45 s through the character controller (engine
  `Application::moveOverride_`), steered by the move keys or the camera, stops at walls and
  the shore, lays scorch as it goes. E crosses his arms to raise a surrounding barrier
  of lava and basalt. R raises both hands for a fiery recharge with a jolt at 55% of the
  reload. Space activates the ultimate. `--autoability` scripts ability use for checks.
- Stat model (`BALANCE.md`): D = a fireball (34); enemy HP = fireballs to kill (Imp 4,
  Hellhound 6); enemy damage = share of his 620 HP (spit 7.4 %, bite 13.5 %). `nu_tests`
  checks the hits-to-kill targets against the shipped `tuning.json`.

### Lore / design docs

- World notes in `LORE.md`; `BALANCE.md` for numeric tuning proposals.

---

## Setup (developer machine)

See `README.md`. Short path: VS Developer shell → `cmake --preset dev` →
`cmake --build --preset dev` → `.\build\dev\game\NineUnder.exe`.

---

## Known gaps / limitations (honest)

- Combat effects are still graybox shapes; multi-enemy AI packs / full Stage 2 arena rules unfinished.
- Progression pace and the majors are checked by scripted runs only; how they feel in a
  full run is the owner's playtest. Molten Wake and Pyroclasm use graybox looks.
- The v0.14 combat poses were checked in scripted fights. See `PLAYTEST.md` for hands-on checks.
- Prop colliders are rebuilt on play entry / editor exit, not while dragging in the editor
  (terrain is rebuilt live).
- Enemy AI is per-enemy (no shared squad plan): spreading comes from separation and from
  Imps avoiding each other's vantage spots. Hellhounds don't jump down ledges; a hound
  below a terrace with no ramp near waits at its foot.
- Enemy hit volumes are unchanged by the models: the Imp's idle stoop puts the top of its head
  around 1.2–1.3 m inside a 1.8 m volume, and shots at a hound's head or tail tip can pass through.
- Impact marks are flat discs; on curved or very uneven surfaces their edges can float.
- The renderer has no frustum culling: every arena mesh is drawn each frame, and only the first 32
  point lights are used.
- Imps are still capsules and the Hellhound a box; their models are `v0.15` (reference
  images are in `references/`). The player is Scoriath (`chr_scoriath.glb`, 2.3 m, UAL rig and
  clips).
- Scoriath's v0.13.1 body: its shapes are as soft as the generated mold (the plates are lumps,
  not cut slabs); the hands are rigid claws (no finger curl in any clip); the license of the
  Tripo mold depends on the owner's plan and is still to confirm (`assets/THIRD_PARTY.md`).
- The run cadence is the UAL jog's: slowing it for a longer stride would slide the feet (no
  foot IK). There is still one run clip: strafes come from leg yaw plus spine twist, and the
  backpedal is the run reversed. The old KayKit body (`chr_pyre_keeper.glb`) is no longer
  loaded but stays until the owner signs off.
- No root motion or foot IK: run playback follows speed, but feet can slide a little at
  very low or very high speeds.
- No music yet (menu / arena slots exist); Imp death / wind-up are still the Zapsplat
  placeholders.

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
