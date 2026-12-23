# Characters — rigging, animation, and engine skinning

Pipeline overview: [`ASSET_PIPELINE.md`](ASSET_PIPELINE.md). Reference-image prompts (pending and
used): [`PROMPTS.md`](PROMPTS.md).

Scoriath, the Imp and the Hellhound each use a custom rig. Their build instructions are
under their names below. The shared skeleton proposal is for future humanoid imports.

## Proposed `nu_humanoid` skeleton

| Convention | Value |
|------------|--------|
| Units | metres, Y-up |
| Bind pose | A-pose |
| Hip height | ~1.0 m for a 1.85 m adult (scale per `height_m` in `asset.toml`) |
| Root | `Root` at world origin (bottom centre of character) |
| Pelvis | `Hips` |
| Naming | Mixamo-style (`mixamorig:Hips`, …) **or** stripped names without prefix — pick one per project and stick to it. Default export: **strip `mixamorig:`** in Blender before export. |

Recommended bone set (minimum):

`Root`, `Hips`, `Spine`, `Spine1`, `Spine2`, `Neck`, `Head`,
`LeftShoulder`, `LeftArm`, `LeftForeArm`, `LeftHand`,
`RightShoulder`, `RightArm`, `RightForeArm`, `RightHand`,
`LeftUpLeg`, `LeftLeg`, `LeftFoot`, `LeftToeBase`,
`RightUpLeg`, `RightLeg`, `RightFoot`, `RightToeBase`.

Store the reference armature as `assets/source/character/nu_humanoid/nu_humanoid.blend`
(create once in Blender / Rigify metarig → generate → rename).

## Optional Blender retargeting workflow

1. **Generate** concept (A-pose sheet) → image-to-3D (`triposg`).
2. **Process** in Blender (`nu-content process`) → remesh / scale.
3. **Retopo** for deformation: QuadriFlow or Instant Meshes → ~15–30k tris.
4. **UV + texture polish** (bake AI colour, StableProjectorz / texture paint).
5. **Auto-rig**
   - Humanoid: [Mixamo](https://www.mixamo.com/) or AccuRIG → download FBX with skin.
   - Or Rigify in Blender (more control).
6. **Retarget** onto `nu_humanoid` (Blender: bone map / Rokoko / Mixamo addon).
7. **Export** GLB with skins + animations (`nu-content export`).
8. Non-humanoid enemies: Rigify by hand; do not force `nu_humanoid`.

## Engine skinning (evaluation)

**Goal:** GPU skinning in the mesh vertex shader + CPU animation sampling.

### Options evaluated

| Option | Pros | Cons | Verdict |
|--------|------|------|---------|
| **ozz-animation** | Battle-tested, small, sampling + blending, glTF→ozz offline tools | Not always in vcpkg; extra cook step to ozz runtime format | **Preferred** when available on vcpkg or vendored under `third_party/` (MIT) |
| **In-house sampler** | No new dep; read glTF animation channels directly | Must implement blending, IK later | Acceptable MVP |
| **Assimp runtime** | Familiar | Heavy; duplicates fastgltf | Reject |

### Implemented (in-house, v0.7)

The in-house path won for now (no new dependency); ozz stays the upgrade if blending grows.

| Piece | Where |
|-------|-------|
| Skin stream: `nu::VertexSkin` (u16x4 joints + float4 weights), vertex binding 1 | `engine/render/include/nu/render/mesh.hpp` |
| glTF: first skin, inverse binds, rest TRS, clips (linear / step / cubic-spline value) | `engine/assets/src/gltf_loader.cpp` |
| Bone-parented meshes (hats, capes, held items) baked as single-joint skins | same |
| Sampling (lerp / slerp), per-joint masked blend, palette, crossfading `AnimationPlayer` | `engine/assets/src/skinning.cpp` |
| `ModelAsset::skeleton() / animations() / findAnimation()`, `appendDraws(..., palette)` | `engine/assets/src/model_asset.cpp` |
| Skinned mesh + shadow pipelines; joint palette SSBO (set 0, binding 2), per-draw offset in `MaterialGpu::emissive.w` | `engine/render/src/renderer.cpp`, `shaders/mesh.slang` |
| Tests | `tests/src/test_skinning.cpp` |

Usage: load a skinned `.glb` with `ModelAsset::load`, sample / blend a `nu::Pose`, call
`computeSkinPalette`, keep the palette alive until `drawScene`, and pass it to `appendDraws`.
Files without a skin load exactly as before (node transforms ignored, as the existing props
expect). Limits: one skin per file, 4 weights per vertex, 4096 joints per frame, no morph
targets, no root motion.

### Scoriath (`chr_scoriath`) — rock over a molten core

After `references/latest_reference_scoriath.jpeg`; he moves after `references/ref_video_rough.mp4`
(only on the owner's PC, not in git).
2.3 m in his hunch, 110k tris, 118 joints (53 of them cloth and hip plates), 19 clips at 60 fps, 2048 textures. Everything is in
`assets/source/character/chr_scoriath/molten/`, run in this order with Python (numpy, scipy,
scikit-image, fast-simplification, xatlas, moderngl, Pillow):

| Script | Job |
|--------|-----|
| `clean_sculpt.py` | The raw generated sculpt (double walls, pinholes) to one clean surface: `sculpt.npz`, `sculpt_colour.npz`. Only needed for a new sculpt |
| `build_body.py` | Cuts the surface into about 310 plates along its lava veins, fits them together in his hunched stance, puts a smooth core underneath, skins it all. Uses `shell.py` (closes the torso, parts the arms from the ribs), `head.py` (skull, horns, teeth) and `cloth.py` (belt, hip plates, the four cloths and two patches; `TORN` and `PATCH` list every strip, rip and hole) |
| `bake.py [size]` | UVs and textures: albedo, normal, ORM, and lava heat in the emissive slot |
| `export.py` | `assets/models/character/chr_scoriath.glb` and `clips.json` |
| `check.py` | Measures every clip: rock stretch, sliding feet and planted hands, loop seams, floor, wrist and finger range, and arms close to an elbow flip. Fails on a broken limit |
| `preview.py` | Contact sheets without the game |

**Why he does not stretch:** each plate has one set of weights, nearly all on one joint, so it rides
as a rigid piece. Only the core underneath bends, and it is lava.

**Clips** (`clips.py`) are key poses on the control channels of `solver.py` (hips, spine, shoulders,
hand and foot targets, wrists, claws). The spine trails the hips, the shoulders the spine, the claws
come last. To change a clip, edit its keys, then run `check.py` and `export.py`. `walk` (1.5 m/s, for the vale cutscene) has a file of its own,
`chr_scoriath_walk.glb`, which `PlayerAnimator` adds to the model: `check.py walk`, then `export.py walk`. The game relies on
these times: the claws of `lava_wave` land at 0.21 s (`kWavePlunge`)
and the wave leaves at 0.28 s (`abilities.lavaWave.windup`); in `ult` he bursts at 0.5 s (`ULT_ERUPT`,
`abilities.ultimate.windup`); `reload` and `reload_run` both hit at 55 % (`kReloadImpact`),
so he can switch between them mid-way; the run is 7.0 m/s. `wake` lasts 5.4 s and starts after `kIntroLieTime`; both must fit in
`kIntroDuration`. `hold()` pins a hand to a point in the world while the body moves over it (`WAKE_PLANTS`).

**The finisher** is two clips made for each other: `finisher` here and the Imp's `finished`. Its times (grab, blow, rip,
slam) stand in both `clips.py` and `game/include/finisher.hpp`; a test fails if the throat leaves his palm. After a
change to `finisher()` run `chr_imp/finished.py` as well.

**Surface:** `kMapMolten` in `shaders/mesh.slang`. Vertex colour r = nearness to a plate's edge, g = rock /
cloth / core, b = depth down a crack. Fire, embers and drops: `game/src/body_fire.cpp`. Flames (`kMapLick`)
stand on the cracks that `fissures.cpp` finds in the model by its vertex colours when it loads, and follow the skin; a crack that burns
also glows (`RenderScene::hotSpots`). Three at most at a time, 17 in the ultimate. Lava in the
world: `kMapLava` and `kMapLavaPool`. In the ultimate he boils over: `metallic` (0..1) lets melt run over the plates in
`shadeMolten`, and many cracks burn at once; both follow `GameApp::fury_`.

**In the game** (`PlayerAnimator`): he faces his run; for 0.9 s after an attack his body stays within
70 degrees of the aim and the spine does the rest. He reloads on the ground when he stands and fist on fist when he runs.

**Cloth:** the joints `skirt_<sheet><column>_<row>` have no keys. `game/src/cloth_sim.cpp` moves them every tick: points
hung from the belt, kept out of round capsules along his legs. Holes and torn edges are cut into the mesh, because the depth
and shadow passes see only geometry. Judge it in the game: `preview.py` shows it stiff. The hip plates (`tasset_*`) swing in `PlayerAnimator`.

### Scoriath v0.7–v0.15 (replaced)

The protagonist (lore: `LORE.md`): a 2.3 m horned basalt demon with glowing magma cracks,
after `references/scoriath_SECOND_REFERENCE.jpeg` (v0.13 redesign, PLAYTEST #10;
v0.7–v0.12 used `references/character 1 ref image.png`).

**Since v0.13.1 the body comes from a sculpted mold.** The owner generated
`mold/scoriath_mold_tripo.glb` (Tripo, image-to-3D, from the reference; 435k tris, 1 m tall, a
glossy muddy atlas and a soft face). `build_from_mold.py` keeps its shape and rebuilds the
surface:

```
blender -b -P assets/source/character/chr_scoriath/build_from_mold.py -- [--preview DIR] [--bake]
blender -b assets/source/character/chr_scoriath/chr_scoriath_model.blend -P assets/source/character/chr_scoriath/render_review.py -- DIR
```

1. Import, weld, scale to 2.30 m. Joints come from `mold/mold_joints.json` (read off the
   mold's slices; `--preview DIR` draws them over the mesh, front and side, with each mask).
2. Per vertex on the 435k mesh: **crevice** (concave mean curvature: the grooves between its
   rock plates) and **edge** (the plate rims), the **heat** map (hottest on the sternum,
   forearms, knuckles and knees; legs and back cooler; an X across the back drawn in x/z so the
   hunch does not push it off), a **horn** mask, and the **face**: two scowling eye slits and
   the mouth, placed by raycasting `EYES` / `MOUTH` onto the face.
3. Game mesh: voxel remesh (6 mm, watertight for bone heat) decimated to 26k tris. UVs come
   from a smoothed twin of it (unwrapped as it is, the plate bumps shatter it into thousands of
   slivers: 625 islands this way).
4. Cycles bakes the mold's colour, the masks and a tangent normal (the mold's 4K normal map +
   a fine stone grain) to 2048², then numpy composes the four maps: matte charcoal basalt
   (the mold's colour desaturated, its grey blotches clamped, lighter worn rims), lava only at
   the bottom of hot crevices (`CRACK_CORE`, `GLOW_HEAT_LO/HI`), the mold's own painted lava
   blob scorched dark, white-hot eyes, a lava mouth, horns in their own colour.

`skeleton.json` then has `"rigid_hands": true` and the hand chains: the mold's hands are
sculpted claws, so the finger bones are placed but do not deform.

The v0.13.0 procedural body is still buildable (`build_model.py` and the scripts below write
the same `chr_scoriath_model.blend` / `skeleton.json`):

```
blender -b -P assets/source/character/chr_scoriath/build_model.py -- [--preview DIR] [--bake]
```

| Script | Does |
|--------|------|
| `scoriath_body.py` | Proportions and joint table (2.3 m; top-heavy: wide shoulders, head low and forward, long arms), metaball block-out (no six-pack: belly slabs; forearms thicker than the upper arms), skull, clawed hands and feet. `HAND_SCALE`, `FOOT_SCALE`, `HEAD_SCALE`; `hand_chains()` is the one finger layout the mesh and the rig share |
| `scoriath_surface.py` | Voronoi plating (`BIG_CELL` 12.5 cm slabs, `SMALL_CELL` 5 cm on head / hands / feet / joints): recessed cracks, faceted slabs, the ember heat map (hottest on the sternum, forearms and knuckles; the whole upper body runs hot; an X across the shoulder blades; legs cooler), albedo / emissive / roughness |
| `scoriath_parts.py` | Hard parts on the surface: ram horns, crown ridge, teeth, claws, big shoulder spikes, forearm blades, elbow spur, knee / shin / calf shards, spine ridge, lava drips under the forearms |
| `build_model.py` | Voxel remesh, plating, parts; `--bake` decimates to the game mesh (about 22k tris), bakes and saves `chr_scoriath_model.blend` + `skeleton.json` |
| `bake_textures.py` | Cycles high → low bake: 2048² albedo, emissive (HDR ÷ 8), ORM, normal |
| `build_from_mold.py` | v0.13.1 body from the mold (above) |
| `render_review.py` | EEVEE review renders (front, three-quarter, back, face), emissive at the game's ×8 |

The emissive map stores glow ÷ 8; the GLB export is to set `KHR_materials_emissive_strength` to 8,
which the engine reads into `MaterialGpu::emissiveMapScale`. The game multiplies that each
frame for "ember breathing" (`GameApp::emberScale`): about 0.5 Hz ±25 %, flares on cast /
hurt / ult, dimmer below 35 % HP, near-dark at the start of the intro.

**Rig and clips** (`rig_and_export.py`): the skeleton is the one from the Quaternius Universal
Animation Library 1 + 2 (CC0; `root`, `pelvis`, `spine_01..03`, `neck_01`, `Head`,
`clavicle_l`, `upperarm_l`, … plus fingers), refitted to Scoriath's joints with the bone rolls
kept. Clips are retargeted as world-space rotations from the UAL mannequin (scaled ×1.236 so
the pelvis heights match; ×1.204 in v0.13.0, ×1.135 for the mold since v0.13.1), baked at
30 fps. The rest pose does not have to match: the mold stands mid-stride and it works. Only the pelvis keeps
translation, so there is no root motion. The upper arms are spread 11° so the swing clears his
bulk (7° before v0.13). The body uses bone-heat
weights, then each vertex keeps only the bones of its own limb plus the torso joint next to it
(`keep_own_limb`: on a one-piece body the heat bleeds between a hanging hand and the thigh, or
between the legs). Separate small mesh islands (horns, claws, shards, teeth in v0.13.0) are
weighted rigidly to their nearest bone. The script checks for one skin, ≤ 30k tris, 2.30 ± 0.02 m and every clip, then writes
`clips.json` with the measured run speed and foot-contact phases.

```
blender -b assets/source/character/chr_scoriath/chr_scoriath_model.blend \
    -P assets/source/character/chr_scoriath/rig_and_export.py -- [--sheets DIR]
```

It needs `UAL1_Standard.glb` / `UAL2_Standard.glb` extracted to
`assets/source/character/quaternius_ual/ual1|ual2/`. `--sheets` renders a contact sheet per
clip for review. Use `--hands-sheets DIR` to render only the three two-handed actions.

| Clip id | UAL source | Used for |
|---------|-----------|----------|
| `idle` | Idle_Loop | standing |
| `run_fwd` | Jog_Fwd_Loop (6.52 m/s at 1×, plants at 0.11 / 0.57; v0.13.0: 6.97, 0.11 / 0.61) | run; reversed for backpedalling |
| `cast` | Spell_Simple_Shoot | fireball, left-palm thrust (upper body) |
| `lava_wave` | hand-keyed | Q, sweep at 0.15 s |
| `dash_fwd` | Shield_Dash | dash, played at 1.6× facing the dash direction |
| `barrier` | hand-keyed | crossed forearms on activation |
| `reload` | hand-keyed | both palms recoil at 55% of the reload timer |
| `hit` / `hit_heavy` | Hit_Chest / Hit_Knockback | flinch |
| `death` | Death01 | death |
| `wake` | LayToIdle | intro get-up (`PlayerAction::Wake`) |
| `ult` | hand-keyed in the script | roar, arms flung up |

In game (`game/src/player_animator.cpp`): the legs turn toward the movement direction
(up to ±70°, ±40° when backpedalling) while the spine twists back so the torso keeps
facing the aim. Footfalls fire on the run's contact phases and drive the step sound, an ash
puff and a small camera dip.

### Imp (`chr_imp`)

1.80 m tall, starved, flayed and stooped: 46,720 triangles, 2048 maps, 41 joints. The body is a sculpt generated from
`references/imp.jpeg`, cleaned, rigged, painted and animated by the scripts in `assets/source/character/chr_imp/`.
The reference is grey. The owner asked for red-brown so that it stands out from the paving; the paint in `bake.py`
overrides the reference.

```powershell
$py = "build/charenv/Scripts/python.exe"          # the environment of Scoriath's scripts, above
$dir = "assets/source/character/chr_imp"
& $py "$dir/build_body.py"                         # sculpt.npz -> game mesh and skin weights
& $py "$dir/bake.py"                               # UVs, normals and paint; 1024 as an argument for a quick look
& $py "$dir/export.py"                             # clips -> chr_imp.glb and clips.json
& $py "$dir/finished.py"                           # adds the finisher clip: always after export.py
& $py "$dir/check.py"                              # sliding feet, seams, jerks, floor
& $py "$dir/preview.py" sheet.jpg walk 8 90,20     # pictures of a clip, or of the model without a clip name
```

`clean_sculpt.py raw.glb` made `sculpt*.npz` from the generator's output and is only needed for a new sculpt.
`imp_rig.py` holds the joints, `imp_solver.py` turns control channels into poses, `imp_clips.py` is the acting. The
first 24 joints are the old ones; new are four two-joint claws per hand and `drool`, the strings of sludge at
the jaw, which hang plumb and trail when it moves.

| Clip | Cue |
|---|---|
| `idle` | Hitching breath, the head jerks after sounds, the claws knead |
| `walk` / `run` / `back` | Limp at 1.70 m/s, lope at 4.60 m/s, backing away at 2.10 m/s. A planted foot stays put within 3 cm |
| `spit_windup` | Gags, rears up, spreads its arms and opens the jaw |
| `spit` | Lurches, retches and wipes itself upright |
| `hit` | Upper-body flinch |
| `stagger` | Knocked back, returns to idle |
| `death` | Knees give, falls on its face |
| `rise` | Claws its way up through the ink |
| `finished` | Scoriath's finisher: it hangs from his palm, is run through and slammed down |

`finished.py` solves its clip against Scoriath's `finisher`. The Imp is a set of weights on cords under his hand, and its
muscles let go at the blow. In the game `EnemyAnimator` pins its throat to his palm.

The emissive map holds the eyes and a faint heat that follows the skin. The game turns it up while an Imp winds up or is
weak enough for the finisher, and down when it dies (`tint` in `enemy_animator.cpp`).

The wind-up ends on the first spit key. Both the clear-arc test and the projectile
transform a point at the lips by that key's jaw skin matrix and the current facing.
Missing models use the old 1.25 m launch height.

### Hellhound (`chr_hellhound`) — flayed, and put together

Not an animal (`LORE.md`): the Crafter's work. A flayed body with a skull bolted onto a neck that never fitted it, legs
from other carcasses, scraps of burnt hide, iron staples along the joins, spines and a bony tail. It is muscle red, only its eyes
glow. 1.1 m at the shoulder, 53k triangles, 34 joints, 10 clips at 60 fps, 2048 textures. Everything is in
`assets/source/character/chr_hellhound/flayed/`, run in this order with the same Python as Scoriath's; work files go to `build/hound/`:

| Script | Job |
|--------|-----|
| `sculpt_source/` | The two pictures the raw sculpts were generated from, and `generate.py`. Only needed for a new sculpt |
| `clean_sculpt.py` | A raw sculpt to one closed skin: `sculpt_body.npz`, `sculpt_head.npz` (`sculpt_file.py` reads and writes them). Only needed for a new sculpt |
| `build_body.py` | Bends the sculpt out of a dog's shape (hump, starved waist, one heavy foreleg), cuts the joins, adds staples, spines, spurs, hide and tail, skins it |
| `bake.py` | UVs and textures. The colours are painted here, not taken from the sculpt: `MUSCLE`, `BONE`, `char` |
| `check.py` | Measures every clip: torn or folded flesh, sliding feet, floor, jerks, loop seams, and that growl, lunge and recover join up. Fails on a broken limit |
| `export.py` | `assets/models/character/chr_hellhound.glb` and `clips.json` |
| `preview.py out.jpg [clip] [count]` | Pictures without the game |

**Clips** (`clips.py`) are key poses on the control channels of `solver.py`. The feet are solved to the ground, so they do not slide at
the clip's own speed. To change a clip, edit its keys, then run `check.py` and `export.py`.

| Clip | Cue |
|---|---|
| `idle` | Breathing; the head weaves while the eyes stay on one spot |
| `trot` | Roaming, 2.6 m/s: head slung under the shoulder blades |
| `gallop` | The chase, 6.4 m/s: rotary, off the ground twice a stride, the back folding and stretching |
| `turn` | Round on the spot to its left, 100 degrees a second; played backwards to its right |
| `growl` | The wind-up: brakes, sinks onto its haunches, drawn and still from 70 % on |
| `lunge` | Drives off the haunches, jaws wide at half way, shut at two thirds, lands on the forelegs |
| `recover` | The haunches crash in under it, claws dig in, it shakes its head and stands |
| `hit` | Flinch, also played full-body on stagger |
| `death` | Forelegs buckle, the skull hits the stone, the rest topples over it |
| `rise` | Claws out of the ink, one foreleg after the other |

`growl`, `lunge` and `recover` start on the pose the last one ended on, so the brief blends preserve the motion.

**In the game:** an archetype with a `turnRate` (`tuning.json`) has weight. `GameApp::stride` limits how fast it turns, slows
it into a sharp bend, and makes it speed up and brake; it winds up only once it faces him. The leap starts fast and
runs out into a slide; the leap itself covers the same distance in the same time as before, the braking before it (about 0.7 m) and the slide after it (about 0.4 m) are new. `EnemyAnimator` adds the rest on top of the clips (`carryWeight`,
`bendInto`): it leans into turns, tilts on ramps, curls its spine, and its head stays on him.

The scripts and `.blend` files directly in `chr_hellhound/` made the old body (v0.15.0). **Do not run the old `rig_and_export.py`: it writes
over the new model.**

### Enemy playback and export

`EnemyAnimator` owns one model per type. Each enemy has its own pose and palette,
indexed in spawn order. The editor and menu share the first idle frame. Fixed ticks
sample wind-up, lunge, recover and rise by the fraction of the AI timer elapsed.
Every change of clip blends for 0.07 to 0.13 s (`blendSeconds`), except into `rise` and from the wind-up into the spit.
Locomotion crossfades between loops and divides horizontal speed by the measured
ground speed in each `clips.json`. The final death key holds for `feel.corpseHold`
seconds before the body sinks over `feel.corpseSink`. Death removes the enemy from
combat and wave counts immediately.

Update the measured speeds in `enemy_clips.cpp` if a new gait changes them.

### Maddoc (`chr_pyre_keeper`) — retired, no longer loaded (delete after sign-off)

Body, rig and clips are KayKit Adventurers `Rogue_Hooded` (CC0), repacked by
`assets/source/character/chr_pyre_keeper/build_glb.py` (weapons dropped, atlas recoloured,
emissive atlas, 15 clips renamed). This rig is KayKit's (`root`, `hips`, `upperarm.l`, …),
not `nu_humanoid`; the game drives it through `game/src/player_animator.cpp`.

| Clip id | Source clip | Used for |
|---------|-------------|----------|
| `idle` | Idle | standing |
| `run_fwd` | Running_A | run (played backwards for backpedalling) |
| `run_left` / `run_right` | Running_Strafe_Left / _Right | strafes |
| `cast` | Spellcast_Shoot | fireball (upper body) |
| `slash` | 1H_Melee_Attack_Slice_Horizontal | ember slash |
| `dash_fwd` / `_back` / `_left` / `_right` | Dodge_* | dash, by direction |
| `barrier` | Block | barrier |
| `ult` | Cheer | ultimate roar |
| `reload` | 1H_Ranged_Reload | reload (paced to the reload time) |
| `hit` | Hit_A | flinch |
| `death` | Death_A | death (last frame held) |

## Animation library

Prefer Mixamo locomotion packs (walk, run, idle, attack) retargeted to `nu_humanoid`.
Keep clip names stable: `idle`, `walk`, `run`, `jump`, `melee_light`, `hit`, `death`.
