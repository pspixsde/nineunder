# v0.15.0 — Creatures of the Pit · plan

## Context

`PLAYTEST.md` → Roadmap: `v0.15.0` is the next phase. It covers the Imp and Hellhound models (#7). Its goal is "the
Imp and the Hellhound are real creatures, not a capsule and a box". It is done when "a mixed wave
reads at a glance; every wind-up is readable from the model".

**Today's state:**
- The Imp is a tinted capsule (`impMesh_`).
- The Hellhound is a set of cubes animated in `GameApp::drawEnemy` (`game/src/game_render.cpp:488`).
- Dead enemies vanish at once. `killEnemy` sets `alive = false`, and the render loop at `game_render.cpp:614` skips them.
- The reference sheets exist: `references/imp.jpeg` and `references/hellhound.jpeg`. Both are front, side and back views on a grey background.

**Owner decisions (2026-12-19):**
- **Bodies are sculpted by the agent in Blender scripts.** This is the v0.13.0 metaball approach, not a Tripo mold.
- **The Hellhound's clips are keyed by hand** on its own quadruped rig. No new download.

Because the scripted approach disappointed on Scoriath in v0.13.0, the phase is staged like v0.13. The bodies come first, with an
owner review gate, then the rigs and clips, then the game code. If the stills are rejected, the fallback is a Tripo-mold
patch (`v0.15.1`, as `v0.13.1` was).

**Step 0, after approval:** copy this plan to `plans/v0.15.0.md`. Branch `phase/v0.15.0` off the current HEAD. Leave
the owner's uncommitted Approved ticks in `PLAYTEST.md` and the untracked `drafts/*.glb` alone. The `v0.15.0` box is
still unticked: building starts on your tick or a go-ahead in chat.

---

## Stage 1: the bodies (stop for owner review)

Each creature gets its own folder, built the way `chr_scoriath/` is. Reuse the metaball and
bmesh helpers by importing them from `chr_scoriath/scoriath_body.py`:
- `Elements` (`ell` / `chain`)
- `add_ellipsoid`, `add_capsule`, `add_cone`, `mirror`

Also reuse `bake_textures.py`. Import these modules and leave them where they are; don't move them.

**`assets/source/character/chr_imp/`**: `imp_body.py`, `imp_surface.py`, `build_model.py` → `chr_imp_model.blend`

- **Shape:** 1.8 m, gaunt and hunched forward. Long thin limbs, a twisted ribcage, a sunken belly, and oversized
  claw hands that hang near the knees. Long clawed toes, a spine ridge of vertebrae, small blunt horns, and a
  bald head with a lipless open jaw.
  - The modelling rest pose is the A-pose, matched to the UAL rig. The hunch goes into the clips (stage 2), not into the mesh.
- **Surface:** ashen grey skin with darker cracks and dark-red veins. Glossy black sludge pours from the mouth and from the
  split belly, down the abdomen. Sludge gets low roughness and black albedo; the cool rim light catches it.
  The eyes are milky white, with a very faint sickly emissive so the face reads in the mist.
- **Readability guard:** grey skin can vanish against the grey-blue stone. Check it in-engine in stage 3, and add rim or
  emissive if it does.
- **Budget:** ≤ 12k triangles and 1024² maps (albedo, emissive, ORM, normal). Hard parts (horns, claws, teeth) are separate
  islands, weighted rigidly, as on Scoriath.
- The jaw is its own island, ready for a `jaw` bone.

**`assets/source/character/chr_hellhound/`**: `hound_body.py`, `hound_surface.py`, `build_model.py` → `chr_hellhound_model.blend`

- **Shape:** shoulder 1.1 m, about 2 m from nose to rump, not counting the tail. A deep chest, a narrow tucked waist, long
  legs with a digitigrade hind hock, and showing ribs and spine ridges.
  - **Head:** a long bare-bone skull muzzle with too many teeth and no lips, ragged upright ears, and small sunken red eyes.
  - **Tail:** a thin whip with a bony ridge. The claws are blackened iron.
- **Surface:** charred black hide with splits showing dull ember-red muscle, and a bone-white skull. The splits are
  emissive, but **clearly dimmer than Scoriath's seams** (PROMPTS.md "Must read"). The eyes have a faint red glow.
- **Budget:** ≤ 15k triangles and 1024² maps.
- Smoke from the cracks is a stage 3 VFX, and only if it's cheap: a sparse wisp from the existing ember/ash particle code.

**Review renders** (a `render_review.py` per folder, as in `chr_scoriath/render_review.py`):
- front, side and back views of each body, placed **next to its reference sheet** at the same scale
- a close-up of each face
- a scale lineup: Scoriath, then the Imp, then the Hound

Save them to `docs/screenshots/v0.15.0/model_*`. **Stop and show you.** Fix the bodies or go to the Tripo fallback
before any rigging.

Commit: `Imp and Hellhound bodies from the reference sheets (v0.15.0 stage 1, PLAYTEST #7)`.

---

## Stage 2: rigs and clips

### Imp: the UAL rig, refit (`chr_imp/rig_and_export.py`, based on `chr_scoriath/rig_and_export.py`)

- Refit the UAL armature to the Imp's joints through `chr_imp/skeleton.json`, using the same refit and
  retarget-by-world-rotation code. Add one extra `jaw` bone under `Head`; only the keyed clips move it.
- **Hunch:** bake a forward bend of the spine and neck, and a dropped head, into every clip. This uses the same idea as
  Scoriath's `spread_arms` pass.
- **Clips.** Clips marked *keyed* are keyed by hand on the fitted rig, like Scoriath's reload and barrier.

  | Clip id | Source |
  |---|---|
  | `idle` | `Zombie_Idle_Loop` |
  | `walk` | `Zombie_Walk_Fwd_Loop` (roam 1.7 m/s; played backward to retreat) |
  | `run` | `Jog_Fwd_Loop` + hunch (chase 4.6 m/s) |
  | `spit_windup` | keyed: belly heaves, head rears back, jaw opens, arms flare |
  | `spit` | keyed: a forward lurch, the jaw at its widest, then recoil |
  | `hit` | `Hit_Chest` |
  | `stagger` | `Hit_Knockback` |
  | `death` | `Death01` |
  | `rise` | `ClimbUp_1m`, or keyed if it reads badly from the ink |

- Measure each locomotion clip's ground speed at export with `ground_speed()`, as for Scoriath. Write
  `chr_imp/clips.json` with the fps, the clip lengths and `walk_speed` / `run_speed`.
- Export to `assets/models/character/chr_imp.glb`, then run `check()`:
  - one skin
  - triangles within budget
  - height 1.8 m (± 2 %)
  - every clip present
  - no unweighted vertices

### Hellhound: its own quadruped rig (`chr_hellhound/rig_and_export.py`)

- **Bones:** about 40.
  - `root`, `pelvis`, `spine_1..3`, `chest`, `neck_1..2`, `head`, `jaw`, `ear_l/r`, `tail_1..5`
  - each front leg: `scapula`, `upper`, `lower`, `paw`, `toe`
  - each hind leg: `thigh`, `shin`, `hock`, `paw`, `toe`
- **Weights:** bone heat, then the same "keep own limb" cleanup used on Scoriath. Hard parts are rigid.
- **Clips, keyed in the script** (a parametric gait, with legs phased and the spine flexing):

  | Clip id | What it is |
  |---|---|
  | `idle` | breathing, ears twitching, tail sway |
  | `trot` | roam, 2.6 m/s |
  | `gallop` | chase and flank, 6.4 m/s: a rotary gallop with spine flex |
  | `growl` | the wind-up: front crouch, head low, jaw open, hackles up. **A distinct "set" pose in the last 30 %, when the lunge direction locks:** weight drops onto the hind legs, the tail stiffens. This is the dodge cue. |
  | `lunge` | the leap: legs stretched, jaws wide, snapping shut at the end |
  | `recover` | a heavy landing, then standing, panting (the 0.7 s punish window) |
  | `hit` | a flinch |
  | `death` | collapses onto its side |
  | `rise` | clawing out of the ink |

- Measure ground speed for `trot` and `gallop` and write `chr_hellhound/clips.json`.
- Export to `assets/models/character/chr_hellhound.glb`, with the same `check()`: shoulder 1.1 m (± 3 %).

**Contact sheets** of every clip for both creatures go in `docs/screenshots/v0.15.0/clips_*`, using the
`render_sheets` pattern.

Commit: `Imp and Hellhound rigs and clips (v0.15.0 stage 2, PLAYTEST #7)`.

---

## Stage 3: in game

### `EnemyAnimator` (new: `game/include/enemy_animator.hpp`, `game/src/enemy_animator.cpp`)

- **Shared models:** one `nu::ModelAsset` per `EnemyType`, loaded once in `GameApp` next to the player model.
  - Model paths go in a new field on `EnemyArchetype`, `const char* model`. A missing GLB falls back to the old
    capsule or box draw with a log warning, so the game never breaks on a missing asset.
- **Per-enemy state:** one `EnemyPoseState` per enemy, holding `AnimationPlayer`, `Pose`, `globals`, `palette`,
  smoothed yaw and locomotion phase.
  - These live in a vector **indexed the same as `enemies_`**. `enemies_` only grows by `push_back` (`game_encounter.cpp:168`)
    or is cleared (`game_enemies.cpp:44`), so `sync(enemies_.size())` resizes at the start of `update()`, never
    between update and draw.
  - Palettes stay at a fixed address from update to `drawScene`, which avoids the dangling-span problem of storing them
    inside `Enemy`.
- **Clip choice follows the AI state.** Timed clips are sampled from the sim's timers, not from wall-clock playback, so the
  model and the hit volume never drift. This also holds when `tuning.json` hot-reloads durations.

  | Enemy state | Clip and timing |
  |---|---|
  | Wind-up | `spit_windup` / `growl` at `1 - windupTimer / windupDuration` |
  | Lunge | `lunge` at `1 - lungeTimer / lungeDuration` |
  | Recover | `recover` from `recoverTimer` |
  | Rising | `rise` from `riseTimer` (the existing sink offsets stay: 1.9 m Imp, 1.3 m hound) |
  | Moving | idle / walk / run (or trot / gallop) blended by horizontal speed. Playback rate = speed ÷ the clip's measured ground speed, so feet don't slide. Moving backward (Imp retreat) plays the walk in reverse. |
  | Hit | an upper-body `hit` layer on `hitFlashTimer` |
  | Stagger | `stagger` on a new `staggerTimer` (see below) |

- **Facing:** a smoothed `enemy.yaw`.
- **Pure helper `enemyClipPhase(...)`** maps state and timers to a clip and time, and also holds the locomotion playback-rate math.
  It goes in `game/include/enemy_clips.hpp` / `game/src/enemy_clips.cpp`, added to `NineUnderLogic` (the library `nu_tests` links), so it can be tested without a renderer.
- **Tints are kept** (they are part of readability today): wind-up flash, hit flash, burn tint and the aggro tint. They
  pass as rim and emissive overrides on the skinned draws, as `PlayerAnimator::appendDraws` does. The hound's red wind-up
  glow now sits on its ember splits.

### Sim-side changes (small, render cues only, no change to how fights play)

- **`Enemy` (`game/include/enemy.hpp`):**
  - `deathTime`: seconds since death, 0 while alive.
  - `staggerTimer`: a render cue only. The Imp has no stagger state today; `staggerEnemy` only raises the cooldown.
- **`killEnemy` (`game_enemies.cpp:80`):** starts `deathTime`. The tick advances it.
  - A corpse plays `death`, lies for about 1 s, then sinks into the ground over 0.8 s and stops drawing. The values go in `tuning.json` → `feel`.
  - Corpses stay `alive = false`, so they are untargetable and don't count toward `anyAlive` (wave clear,
    `game_encounter.cpp:62`). Every hit test already skips `!alive`.
  - `devClearArena` and a reset clear `deathTime`.
- **`staggerEnemy` (`game_abilities.cpp:246`):** sets `staggerTimer = seconds`.
- **Spit origin (`game_enemies.cpp:145`):** the spit leaves from the Imp's `jaw` or `Head` joint position at the moment of release,
  instead of a fixed `+1.25 m`. The fixed height stays as the fallback when no model is loaded.
  - The arc's start moves a few centimetres. This is a mechanical change, so it gets a `CHANGELOG` line.
  - The line-of-sight check (`hasShot`) uses the same origin so the two agree.
- **Hit volumes are unchanged** (Imp radius 0.55 m, half-height 0.9 m; hound radius 0.6 m, half-height 0.6 m). The hound
  model is placed so its chest and shoulders sit over the volume. Shots at the head or tail tip may pass through; this is
  noted in "Open for you".

### Render (`game_render.cpp`)

- `drawEnemy` uses the animator. The cube hound and capsule Imp remain only as the missing-model fallback.
- The draw loop also draws corpses (`!alive && deathTime < corpse end`).
- **Editor and main-menu markers** (`game_render.cpp:384`, `game_app.cpp:353`) show the model in its idle first frame,
  with the existing selection tint. The editor's aggro radii and markers don't change.
- **Optional, if cheap:** faint smoke wisps from the hound's back, using the existing ambient ash particles.

### Files touched (stage 3)

- New: `game/include/enemy_animator.hpp`, `game/src/enemy_animator.cpp`, `game/include/enemy_clips.hpp`,
  `game/src/enemy_clips.cpp`, `tests/src/test_enemy_anim.cpp`
- Changed:
  - `game/include/enemy.hpp`, `game/include/game_app.hpp`
  - `game/src/game_app.cpp` (load, destroy, update), `game/src/game_render.cpp`, `game/src/game_enemies.cpp`,
    `game/src/game_abilities.cpp`
  - `game/CMakeLists.txt`, `tests/CMakeLists.txt`
  - `assets/data/tuning.json` (`feel.corpseHold`, `feel.corpseSink`) and its loader in `game/src/tuning.cpp`, then
    `scripts/sync_balance.ps1`
- `engine/` doesn't change: skinning, `ModelAsset` and the 4096-joint palette budget already cover it. About 10
  enemies × ~65 joints plus Scoriath is about 750 joints.

Commit: `Imp and Hellhound in game: skinned, driven by the AI (v0.15.0 stage 3, PLAYTEST #7)`.

---

## Docs and release (`AGENTS.md` → Versioning)

- **`docs/CHARACTERS.md`:**
  - an Imp section: the UAL refit with jaw, the clip table
  - a Hellhound section: the quadruped bone list, the clip table, the timer-driven sampling
- **`docs/PROMPTS.md`:** fill in the *Model* column for both images.
- **`LORE.md`:** no prose change.
- **`CHANGELOG.md` → `[Unreleased]`, as entries land:**
  - the new models and animations
  - corpses that fall and sink
  - the spit leaving the mouth
  - the hound's growl "set" cue
- **When all three stages pass:**
  1. Rename `[Unreleased]` to `## [0.15.0] — <date> — "Creatures of the Pit"`.
  2. In `CMakeLists.txt`, set `VERSION 0.15.0`.
  3. Update `DEVELOPMENT_STATE.md`.
  4. Update `PLAYTEST.md`: mark the phase ✅, add a Session log entry, and write the Next session line.
  5. Commit `Release v0.15.0: Creatures of the Pit` and tag `v0.15.0` locally. Don't push.

## Verification

1. **Blender export checks** (both scripts, headless with `NU_BLENDER`): one skin, triangle budget, height or shoulder
   height, all clips, no unweighted vertices. Clip contact sheets reviewed for limbs passing through bodies.
2. **Build:** `dev` preset, clean, with no new warnings at `/W4`.
3. **`nu_tests` passes**, including new cases:
   - `enemyClipPhase`: a wind-up at 0 %, 70 % (the lock) and 100 %; lunge and recover; rise; picking a locomotion clip by speed
   - both GLBs load with a skin and every expected clip name. This uses `nu::loadGltf`, the CPU-side parser in
     `engine/assets/include/nu/assets/gltf_loader.hpp`, so no GPU is needed.
   - the playback-rate math for locomotion
   - the corpse timer leaves `anyAlive` false
4. **Scripted runs** using `--wave 2` / `--wave 3`, `--aidebug`, `--autoability` and `--screenshot`, saved to
   `docs/screenshots/v0.15.0/`:
   - an Imp mid-wind-up and mid-spit, with the sludge leaving its mouth
   - a hound in its growl, at the lock pose, mid-leap, and landing
   - a Q stagger on each
   - a death and the corpse sinking
   - an Imp rising from the ink
   - a mixed wave from the default camera
   - the main menu and the editor with the new markers
   - no Vulkan validation errors in the log
5. **Not yet checked by hand** (goes in the session log as-is):
   - whether a mixed wave reads at a glance in a real fight
   - whether each wind-up is readable early enough to dodge
   - foot sliding at real speeds
   - the Imp's grey against the stone in motion
   - the hound's ember brightness next to Scoriath
   - corpses piling up in wave 3

## Open for you (defaults in place unless you say otherwise)

- **Hound hit volume:** kept as it is (one 0.6 m cylinder over the chest). The alternative is a second volume for the
  head or hindquarters, which is a mechanical change and better left to a patch after you've played it.
- **Corpses:** lie for about 1 s, then sink into the ground. The alternative is that they dissolve into ink.
- **Fallback:** if the stage 1 stills don't convince you, you generate Tripo molds from the two sheets, and the patch
  (`v0.15.1`) rebuilds their surface and rigs on the same pipeline. The Tripo licence question from `v0.13.1` is still open.
