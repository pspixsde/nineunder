# Characters — rigging, animation, and engine skinning

Pipeline overview: [`ASSET_PIPELINE.md`](ASSET_PIPELINE.md). Reference-image prompts (pending and
used): [`PROMPTS.md`](PROMPTS.md).

Scoriath, the Imp, the Hellhound, the Unbound Warden and the Walking Sludge each use a custom rig. Their build instructions are
under their names below.

## Engine skinning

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

## Rebuilding characters

Use a Python environment with the packages below. The checked-in sculpt files are the starting
point. Keep the existing GLBs until the candidate model passes its checks and a visual review.
On a fresh checkout, use `uv` from the repository root. These versions passed the Scoriath rebuild.

```powershell
uv venv --python 3.12 build/charenv
uv pip install --python build/charenv/Scripts/python.exe numpy==2.5.5 scipy==1.18.1 scikit-image==0.26.0 fast-simplification==0.2.0 xatlas==0.0.11 moderngl==5.13.0 Pillow==13.0.0
```

### Scoriath (`chr_scoriath`) — rock over a molten core

After `references/archive/latest_reference_scoriath.jpeg`; he moves after `references/archive/ref_video_rough.mp4`
(only on the owner's PC, not in git).
2.3 m in his hunch, 110k tris, 118 joints (53 of them cloth and hip plates), 19 embedded clips plus a separate walk and death at 60 fps, 2048 textures. Everything is in
`assets/source/character/chr_scoriath/molten/`. Run the scripts in this order.

| Script | Job |
|--------|-----|
| `clean_sculpt.py` | The raw generated sculpt (double walls, pinholes) to one clean surface: `sculpt.npz`, `sculpt_colour.npz`. Only needed for a new sculpt |
| `build_body.py` | Cuts the surface into about 290 plates along its lava veins, fits them together in his hunched stance, puts a smooth core underneath, skins it all. Uses `shell.py` (closes the torso, parts the arms from the ribs), `head.py` (skull, horns, teeth) and `cloth.py` (belt, hip plates, the four cloths and two patches; `TORN` and `PATCH` list every strip, rip and hole) |
| `bake.py [size]` | UVs and textures: albedo, normal, ORM, and lava heat in the emissive slot |
| `export.py` | `assets/models/character/chr_scoriath.glb` and `clips.json` |
| `check.py` | Measures every clip: rock stretch, sliding feet and planted hands, loop seams, floor, wrist and finger range, and arms close to an elbow flip. Fails on a broken limit |
| `preview.py` | Contact sheets without the game |

**Isolated export check.** Run this from the repository root in PowerShell. A fresh directory
keeps the approved model, metadata and previous bake untouched.

```powershell
$py = 'build/charenv/Scripts/python.exe'
$root = Join-Path 'build' ("verify-scoriath-" + [guid]::NewGuid())
$source = 'assets/source/character/chr_scoriath/molten'
$copy = Join-Path $root $source
New-Item -ItemType Directory -Path $copy,"$root/assets/models/character" | Out-Null
Copy-Item "$source/*.py","$source/*.npz" -Destination $copy
foreach ($step in 'build_body','bake','export','check') {
    & $py "$copy/$step.py"
    if ($LASTEXITCODE) { throw "$step failed" }
}
& $py "$copy/export.py" walk
if ($LASTEXITCODE) { throw "Walk export failed" }
```

Compare the GLBs under `$root/assets/models/character` with the shipped models. Check the rig,
clip names, skin weights and triangle count. UV packing and baked textures can differ between
builds. Review the result in motion before replacing the shipped files.

**Why he does not stretch:** each plate has one set of weights, nearly all on one joint, so it rides
as a rigid piece. Only the core underneath bends, and it is lava.

**Clips** (`clips.py`) are key poses on the control channels of `solver.py` (hips, spine, shoulders,
hand and foot targets, wrists, claws). The spine trails the hips, the shoulders the spine, the claws
come last. `check.py` checks all 20 clips. The game takes `walk` and `death` from
`chr_scoriath_walk.glb` and `chr_scoriath_death.glb`, before the model's own (`PlayerAnimator::clip`).
`export.py death` or `export.py walk` rebuilds just that clip. A full `export.py` writes the body from the cached
`build/scoriath/mesh.npz`: run `build_body` and `bake` first, or an old body replaces the shipped one.
The beats of `death` (steps, knees 1.02 s, chest 2.52 s) are `kDeathSteps`, `kDeathKnees` and `kDeathDown` in
`player_animator.hpp`; its last pose is the first of `wake`.
The game relies on these times: the claws of `lava_wave` land at 0.21 s (`kWavePlunge`)
and the wave leaves at 0.28 s (`abilities.lavaWave.windup`); in `ult` he bursts at 0.5 s (`ULT_ERUPT`,
`abilities.ultimate.windup`); `reload` and `reload_run` both hit at 55 % (`kReloadImpact`),
so he can switch between them mid-way; the run is 7.0 m/s. `wake` lasts 5.4 s and starts after `kIntroLieTime`; both must fit in
`kIntroDuration`. `hold()` pins a hand to a point in the world while the body moves over it (`WAKE_PLANTS`).

**The finisher** is two clips made for each other: `finisher` here and the Imp's `finished`. Its times (grab, blow, rip,
slam) stand in both `clips.py` and `game/include/finisher.hpp`; a test fails if the throat leaves his palm. After a
change to `finisher()` run `chr_imp/finished.py` as well. The Hellhound's pair is `finisher_hound` in `moves.py` and its own
`finished`: run `export.py moves`, then `chr_hellhound/flayed/moves.py`.

**Clips beside the model:** `chr_scoriath_moves.glb` holds `wade`, `fall`, `land`, `knockdown`, `snared`, `toll_break` and `finisher_hound` (`moves.py`, written by
`export.py moves`), so a new clip does not touch the big file. `knockdown` (thrown on his back, up again) keeps the beats of `knockdown.hpp`, `snared` (bound by the Wardens' chains) those of `snare.hpp`, `toll_break` (his hands in a toll stone until it bursts) those of `toll_break.hpp`. Where the chains lie on him is in `chr_scoriath_bonds.json`: `bonds.py` winds them round
his body as `snared` holds it, so run it again when that clip or his mesh changes. Enemies do the same with `sidecar.py`; see *Enemy playback and export*.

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

### Imp (`chr_imp`)

1.80 m tall, starved, flayed and stooped: 46,720 triangles, 2048 maps, 41 joints. The body is a sculpt generated from
`references/archive/imp.jpeg`, cleaned, rigged, painted and animated by the scripts in `assets/source/character/chr_imp/`.
The reference is grey; the owner wants it paler and greyer than raw muscle, but still warm against the paving. The paint in
`bake.py` overrides the reference: `ASHEN` there says how far the life has gone out of the skin (0 red-brown, 1 ashen).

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
| `walk` / `run` / `back` | Limp at 1.70 m/s, lope at 4.60 m/s, backing away at 2.10 m/s. A planted foot stays put within 3 cm. The arms hang and drag along; they are never held up |
| `sidestep` | 1.15 m/s to its left, reversed for its right. The hips and legs keep stepping under a moving spit |
| `spit_windup` | Its belly cramps and both hands go to it (`clutch`); it gags, rears up holding on with the right, and opens the jaw |
| `spit` | Folds over the hand on its belly, retches, the loose arm swings through; it drags itself upright |
| `hit` | Upper-body flinch |
| `stagger` | Knocked back, returns to idle |
| `death` | Knees give, falls on its face |
| `rise` | Unused since enemies stopped coming out of the ink; `hatch` replaced it |
| `finished` | Scoriath's finisher: it hangs from his palm, is run through and slammed down |

`finished.py` solves its clip against Scoriath's `finisher`. Its hips and feet swing below his hand.
Both wrists follow arcs relative to the chest so the claws stay outside the ribs through the turn and slam.
In the game `EnemyAnimator` pins its throat to his palm.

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
| `sculpt_source/` | Original body and head reference images. Rebuild from the saved sculpts with `build_body.py` |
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
| `gallop` | The chase, 6.4 m/s: rotary, off the ground twice a stride, the back folding and stretching. Each paw meets and leaves the ground at the ground's speed (`bound`) |
| `turn` | Round on the spot to its left, 100 degrees a second; played backwards to its right |
| `growl` | The wind-up: brakes, sinks onto its haunches, drawn and still from 70 % on |
| `lunge` | Drives off the haunches, jaws wide at half way, shut at two thirds, lands on the forelegs |
| `recover` | The haunches crash in under it, claws dig in, it shakes its head and stands |
| `hit` | Flinch, also played full-body on stagger |
| `death` | Forelegs buckle, the skull hits the stone, the rest topples over it |
| `rise` | Unused: it runs out of a crevice with its gait |

`growl`, `lunge` and `recover` start on the pose the last one ended on, so the brief blends preserve the motion.

**In the game:** an archetype with a `turnRate` (`tuning.json`) has weight. `GameApp::stride` limits how fast it turns, slows
it into a sharp bend, and makes it speed up and brake; it winds up only once it faces him. The leap starts fast and
runs out into a slide; the leap itself covers the same distance in the same time as before, the braking before it (about 0.7 m) and the slide after it (about 0.4 m) are new. `EnemyAnimator` adds the rest on top of the clips (`carryWeight`,
`bendInto`): it leans into turns, tilts on ramps, curls its spine, and its head stays on him.

### Scavenger Brute (`chr_brute`)

2.58 m in bind pose, about 2.8–2.9 m in game at idle, 167,201 triangles, 3072 maps, 88 joints, 16 clips at 60 fps. Three arms: his own right one drags a coffin, a
lean one and a shorter grafted one hang on his left. Everything is in `assets/source/character/chr_brute/`, run in this
order with the same Python as Scoriath's; work files go to `build/brute/`:

| Script | Job |
|--------|-----|
| `sculpt_source/` | Original front, left and back views. Rebuild from the saved body sculpt |
| `clean_sculpt.py raw.glb` | The raw sculpt without its cloth: one closed naked skin, `sculpt_body.npz`. Only needed for a new sculpt |
| `cloth.py [sack] [skirt]` | Lets the sack and the skirt fall on him in Blender (`drape.py`, in the background) and keeps them in `sculpt_cloth.npz`. Only needed when their cut or his body changes; `--again` skips the fall and redoes what follows it |
| `build_body.py` | Skins the body and dresses it. `anatomy.py` works muscles, wounds and seams into the sculpt, `hands.py` replaces his hands and toes and gives them nails (`OWN` makes every finger different: thickness, knuckles, bends, old breaks), `hood.py` sews the sack and models what shows through it (the game draws no back faces: whatever can be looked into needs a dark inside), `gear.py` adds bandages, apron, ropes, bones and staples, `coffin.py` the coffin, `shapes.py` the basic forms |
| `bake.py` | UVs and textures, all painted here; a size as an argument for a quick look |
| `check.py` | Measures every clip: stretched skin, sliding feet, floor, jerks, loop seams, the coffin against the floor and his body, his fist on the bar, and that the three clips of the slam join up. Fails on a broken limit |
| `export.py` | `assets/models/character/chr_brute.glb` and `clips.json` |
| `preview.py out.jpg [clip] [count] [yaw]` | Pictures without the game |

The mask is a sack tied at the neck. It has ripped over his mouth and been sewn up badly: a few long stitches with loose ends, dark gaps
between them, and only a hint of short, worn teeth behind. No fangs. `rig.py` holds the joints. `shoulder_*` and `hip_*` turn half as far as the limb
below them and carry the skin around the joint, so the clips never key them; `solver.py` works them out. In `solver.py` the coffin is solved first and the
right arm follows its bar: `cd` 1 lets the far end lie on the floor, `cd` 0 points the coffin at `cp` (0 hangs, 90 straight
back, 180 up, 270 straight ahead). `clips.py` is the acting (run it to solve all clips at once; they are kept in `build/brute/clips/` until something changes); `slam_windup`, `slam` and `recover` are solved in one go and cut
up after.

| Clip | Cue |
|---|---|
| `idle` | Heavy breath, the coffin on the floor behind him, its bar held from above, palm down |
| `walk` / `stride` | Roaming at 1.30 m/s, the chase at 3.60 m/s, the coffin dragging. A planted foot stays put within 1 cm |
| `turn` | Round on the spot to his left, 100 degrees a second; played backwards to his right |
| `slam_windup` | 1.2 s. Lets go of the bar, turns his forearm over clockwise and takes it from below, palm up; leans to his right and heaves the coffin off the ground to his shoulder |
| `slam` | 0.2 s. Steps in and whips it over his head, down in the middle in front of him; it lands on the last key |
| `recover` | 1.2 s. The blow has turned the coffin over, so he already has the bar from above. He keeps it and swings the coffin about his shoulder along the floor, clockwise half round past his right side, back to where `idle` has it |
| `shield_raise` / `shield_lower` | 0.5 s and 0.45 s, both feet planted: the coffin comes round his right side and up before him, and goes back |
| `shield` / `shield_walk` | Crouched behind it; coming on at 2.6 m/s |
| `scavenge` | 6.4 s. Bends down to something 1 m ahead (model units) with both left hands; it breaks at 1.7 s (`BREAKS`); he looks at it with his head on one side, then on the other, and draws back |
| `hit` / `stagger` | Flinch; knocked back |
| `death` | Knees give, falls on his face beside the coffin |
| `rise` | Unused: he walks out of the den with his gait |

**In the game:** he moves with the Hellhound's weight (`GameApp::stride`). The blow is `GameApp::slamDown`: it hits a strip in front
of him as long as the coffin (`slamReach`, `slamRadius`). He walks up to `slamStand`, strikes from there every time (`attackRange` is barely more) and steps after him only if he backs away.
Every slam leaves the coffin on its other side. It is alike from both, so `EnemyAnimator` remembers which one is up (`coffinTurned`) and picks the nearer
at each change of clip. While the coffin leads, a hit shakes only his head and left arms (`slamMask`). The dust and stones are `ImpactFx`. `test_enemy_anim.cpp` checks that the clip lands it there.

He is neutral (`EnemyArchetype::neutral`), unless he came out of the den (`Enemy::hunter`), until `GameApp::provoke`: any damage, or a prop that Scoriath breaks within `propHearing`. What a Brute or
a hatching Imp breaks does not count. Until then `updateScavenging` sends him to the nearest thing `worthKeeping` in his place while Scoriath is within 40 m.
The shield is `takeShot` and `updateShield`; `CoffinShield` in `scavenger.hpp` says what it stops. Numbers: `BALANCE.md`. The kScavenge and kShield times there
must match the clips.

### Unbound Warden (`chr_warden`, `chr_warden_twin`) — the gaoler and his mirror image

The boss of Arena I (`LORE.md`): two of them, the same man mirrored. They emerge from the [den](LEVELS.md#the-wardens-den) after the last wave.
3.0 m in bind pose, about 3.9 m in game at idle, 168k triangles, 110 joints, 25 clips at 60 fps, four materials (plate and gear at 2048, tiling mail at 512, the glass of the lantern, which the game lights by how much is in it).
The Warden has the axe in his right hand and the lantern in his left; the twin the other way round, joint names included, so `hand_r`
is always the right hand. Built from `references/warden-sheet-no-weapon-or-lantern.jpeg` (shape) and
`references/realistic-detailed-warden.jpeg` (axe, lantern, mood); where they differ, as in the round riveted helmet, the sheet decided. Both pictures are only on the owner's PC, not in git.

There is no sculpt: every plate, link and key is modelled in code. Everything is in `assets/source/character/chr_warden/`,
run in this order with the same Python as Scoriath's; work files go to `build/warden/`:

| Script | Job |
|--------|-----|
| `mesh.py`, `plates.py` | Tools: solids, tubes, links, and beaten plates with cut edges, dents, rivets and spikes |
| `armour.py`, `gear.py`, `hands.py`, `face.py`, `cloth.py` | The parts: armour and chains; axe, lantern and keys; gauntlets; face and teeth; tabard and mail skirt |
| `rig.py` | The joints, and where each loose chain, key ring and strip of cloth hangs |
| `build_body.py` | Puts the parts together, thins them out and skins them |
| `bake.py` | UVs and textures. The colours are painted here |
| `check.py [clips]` | Measures every clip: sliding feet, floor, jerks, loop seams, joins, and axe, lantern, forearms or shoulders cutting through him. Fails on a broken limit |
| `holes.py` | Looks at every clip from all sides, above and below, and counts the pixels where you see into the armour |
| `export.py` | Both GLBs and `clips.json` |
| `preview.py out.jpg [clips] [count] [angles]` | Pictures without the game |

**Clips** (`clips.py`) are key poses on the control channels of `solver.py`; the hands are aimed and the feet are solved to the ground.
What hangs on him is not keyed: `hang.py` runs lantern, chains, keys and cloth as weights on cords through the finished motion
and writes them back as joint rotations, so the game plays them like any other joint. Results are kept in
`build/warden/clips/` until the motion changes.

| Clip | Cue |
|---|---|
| `idle` | Two breaths, the belly rising; he looks slowly from side to side |
| `walk`, `run` | 1.25 m/s, the weight dropped onto each foot; 4.8 m/s, a charge: bowed low, long strides, axe trailing, lantern held in |
| `turn` | Round on the spot to his left, 60 degrees a second; played backwards to his right. The twin: the other way round |
| `chop_windup`, `chop`, `chop_recover` | Over the head and into the floor at 0.10 s, where the blade sticks and he has to wrench it out |
| `sweep_windup`, `sweep`, `sweep_recover` | Flat from the axe side across, his whole body thrown after it; in front of him at 0.11 s |
| `backhand`, `backhand_recover` | Can follow `sweep` in place of its recovery: hauled back the other way, in front at 0.36 s |
| `kick`, `kick_recover` | No wind-up: the knee comes up and the boot is out at 0.20 s |
| `guard_raise`, `guard`, `guard_walk`, `guard_lower` | The lantern held out before him, axe drawn back; he walks behind it at 1.05 m/s |
| `release` | Swings the lantern up; the first flame leaves at 0.62 s |
| `roar` | For when the other twin dies: he looks at him, holds the lantern out and drinks from 0.85 s; bursts and roars at 2.20 s |
| `snare` | In `chr_warden_moves.glb` and `chr_warden_twin_moves.glb` (`moves.py`). Axe into the stone at 0.34 s, chains off his hip at 0.52 s, over his head until he throws at 1.52 s, axe back in hand at 2.06 s (`snare.hpp`). Meanwhile `EnemyAnimator::leaveAxe` holds the axe where it stands |
| `emerge` | In the same files (`emerge.py`). 8 s: walks up to the den's chains, axe upright; the notch under the crescent comes down on them at 3.28 s, the upper one breaks at 3.62 s, the lower at 4.50 s, and the axe hits the stone at 4.68 s; then he walks out. The beats and his pace are also in `den_chains.hpp`/`.cpp`: change both |
| `doze`, `wake` | On duty, asleep on his feet; then he lifts the lantern to see who is there |
| `hit`, `stagger` | Hardly noticed; two steps back with the arms thrown out |
| `death` | Knees at 0.95 s, falls on his face at 1.95 s; the lantern rolls onto its side |

The game moves him forward during a blow along `travel` in `clips.json`, so that his feet do not slide. `encounter.hpp` holds the
same moments, and `test_enemy_anim.cpp` checks that the axe is there at that time.

Wind-up, blow and recovery start on the exact pose the last one ended on, hanging parts included. The moments above are
under `events` in `clips.json`.

**In the game** (`game_wardens.cpp`): while a blow is quick the axe leaves the air it cut behind it, heel to toe of the blade (`trailAxe`), and
where iron meets stone there are chips and dust, never fire (`steel_fx.cpp`). The lantern's glass, embers,
flames and light all follow how full it is (`drawWardenLights`); empty, it has none.

### Velmora (`chr_velmora`) — the queen in the wall

The boss of Arena II (`LORE.md`). The fight is in `game_velmora.cpp`, its rules in `velmora.hpp`, her numbers in [`BALANCE.md`](../BALANCE.md#velmora). `--start velmora` goes straight to her.
True metres, so draw her at scale 1: about 15 m tall, floor at y = 0, growing out of a wall at z = 0 and facing +Z; +X is her left. She never leaves the wall.
337k triangles, 141 joints, 55 clips at 60 fps, 69 MB. Shape and colour follow the owner's reference pictures, which are only on the owner's PC, not in git.

Everything is in `assets/source/character/chr_velmora/`, run in this order with the same Python as Scoriath's (a GPU is needed); work files go to `build/velmora/`:

| Script | Job |
|--------|-----|
| `shape.py`, `sculpt.glsl`, `paint.glsl` | Her measures; the sculpt as a distance field; her colours. `gpu.py` runs them |
| `rig.py` | The joints |
| `build_body.py` | Cuts the mesh from the sculpt, thins and skins it |
| `bake.py` | UVs and textures |
| `check.py [clips]` | Measures every clip: sliding feet, floor, jerks, loop seams, joins, scythes cutting through her |
| `export.py` | The GLB and `clips.json` |
| `preview.py out.jpg [clips] [count] [angles]` | Pictures without the game; `out.gif` moves |

**Clips** (`clips.py`) are key poses on the channels of `solver.py`; feet and scythes are solved. Sacs, collar, small claws and strings of spit follow in `hang.py`.
Blows come as `_windup`, `_strike`, `_recover`; states as `_start`, `_loop`, `_end`. Within one of these each part starts on the exact pose the last one ended on.
All begin and end within about 4 cm of the first frame of `idle`, so blend for a moment. `_l` and `_r` are mirrored; `_l` is her left.

| Clip | Cue |
|---|---|
| `idle`, `sleep` | Loops of 8 and 6 s |
| `wake`, `roar` | Eye by eye, then up; the scream runs from 0.95 to 2.30 s |
| `slam_*` | One scythe overhead into the floor, 15 m out |
| `sweep_*` | Flat across the room at about 1 m, 0.10 to 0.36 s |
| `pierce_*` | Her longest reach: 18.7 m out |
| `crush` | Both scythes |
| `stomp_*` | A front claw, for whoever is under her |
| `snap` | Her jaws, right in front of her |
| `storm`, `drain` | She rides the storm, both scythes raised; she bows over the souls and drinks, a gulp at 0.55 and 1.75 s of the loop |
| `flinch_*`, `stagger`, `panic` | Hit; down and open; limbs thrown aside, her front bare |
| `death` | 7 s; the last pose is the corpse |

`clips.json` has the moment of every hit and where it lands (`events`, metres in her own space), and the path of both scythes, wrist and tip, every 1/30 s (`scythes`).

**Eyes.** Eleven, each its own weak spot: `chest_l/r/s`, `head_lo_l/r`, `head_hi_l/r`, `back_l/r`, `flank_l/r`. Body clips already blink and look around.
`eyes_closed`, `eyes_opening`, `eyes_closing`, `eyes_burst` and `eyes_gone` move eyes only. Lay one over the body clip for a single eye with `blendPoses` and a joint mask of
`eye_`, `lidu_`, `lidl_` and `gore_` plus its name. The place of joint `eye_<name>` is where to aim.

**The wall.** Material `velmora_hive` is the piece of wall and the webs she hangs in. It is a draw of its own, so leave it out if the chamber brings its own wall; it has no back.

**In the game.** `VelmoraRig` turns and stretches a whole arm about the shoulder so that its point ends on the mark, wherever he stands (0.86 to 1.45 times its length). A blow lands on the tick
its strike clip ends: the point falls its last 14 m in three ticks, so any earlier it would hit from the air. Shots meet her bones and eyes as she is posed; what he runs into is a box and two posts.
Dev, in `--autoability`: `queen4@t` makes that her next move (the number is its place in `QueenMove`), `eye@t` bursts her next eye. `--unhurt` lets her blows land without taking health.

**Open.** Her heart is not modelled (`LORE.md` leaves it undecided). She has no sounds of her own. What nobody has checked by hand: [DEVELOPMENT_STATE.md](../DEVELOPMENT_STATE.md#known-gaps-and-limitations).

### Swarmer and nest (`chr_swarmer`, `chr_nest`) — what lives in the Comb

Arena II's small enemy and where it comes from (`LORE.md`). Three nests stand in the Comb (`comb_place.py`). To see one alone: `--test-enemy nest`, `--test-enemy swarmer`, or
`nest12@1` in `--autoability` (a nest 12 m ahead of him in any arena).
The swarmer: body 0.5 m, wings about 1 m, 23k triangles, 45 joints, 11 clips at 60 fps, two materials (body; clear wings, drawn last and blended).
The nest: 3 m, 61k triangles, 72 joints, 5 clips at 30 fps, one 4096 sheet. It is hollow from the start, so the living nest and the wreck are the same mesh.
After `references/arena-2-swarmer.jpeg` and `references/arena-2-nest.jpeg`, which are only on the owner's PC. Sculpted, painted and animated
entirely by script, in `assets/source/character/chr_hive/`; work files go to `build/hive/`:

| Script | Job |
|--------|-----|
| `sculpt.py`, `bake.py`, `motion.py`, `look.py` | Tools: solids and folds, sculpt to game mesh with maps, animation curves (`lag`, `ring`), pictures without the game |
| `swarmer_body.py`, `swarmer_bake.py`, `swarmer_export.py` | The swarmer, in this order. Joints: `swarmer_rig.py`, clips: `swarmer_clips.py` |
| `nest_body.py`, `nest_bake.py [size]`, `nest_export.py` | The nest, in this order, after the swarmer (its heads look out of the holes). Joints: `nest_rig.py`, clips: `nest_clips.py`. The export also writes `game/src/nest_holes.cpp`: where the holes are |
| `check.py` | Measures every clip: loop seams, floor, joins, and whether a piece of the wreck hangs in the air. Fails on a broken limit |
| `look_model.py`, `look_nest.py`, `look_pieces.py` | Pictures of a finished GLB, or of the sculpt |

| Clip | Cue |
|---|---|
| `emerge` | Squeezes out of a hole in three shoves and lets go at 0.34 s; backwards when it goes home |
| `fly`, `dash`, `dive` | Hovering, darting, coming at him with its legs forward. The game adds the lean (`swarmerLean`) |
| `rear`, `bite` | The warning; the jaws meet at 0.062 s, then it pushes itself off him |
| `hit`, `death`, `land` | Thrown about; falls with its wings still beating; lands, bounces once and curls up |
| `crawl`, `idle` | The last few out of the wreck |
| nest `idle`, `awake` | Breathes slowly; breathes fast, the holes working |
| nest `wake` | Clenches, and every hole tears open at 0.32 s |
| nest `hit`, `death` | A blow runs through it; swells and bursts along the groove at 0.62 s, then sinks into itself. The wreck stays |

The moments above are constants in `swarm.hpp`; `test_swarm.cpp` holds the models to them.

**Putting a nest into an arena.** Call `spawnNest(position, yaw, place)` where the arena's other enemies are spawned (`syncEnemiesFromMap`); it does
the rest: its collider, waking, the swarm, the wreck. What to know:

- With a `place`, that place is cleared only when the nest is destroyed and everything that came out of it is dead, the last crawlers included. Until then its swarm also holds back the next wave of that place. With -1 it counts for nothing.
- It wants flat ground, about 1.6 m of room around it and 4 m above. It adds no obstacle to the nav grid: add one of about 1.2 m if enemies on foot share the place.
- Swarmers stop at anything a shot stops at, look for him along the nav grid when they cannot see him, and stay inside `arena_.island`.
- `swarm.leash` (34 m) has to be longer than the place is wide, or he can shoot the nest from where the swarm gives up.
- The nest is one more static mesh of 61k triangles per nest; the models are loaded at start like every enemy.

### Walking Sludge (`chr_sludge`)

Arena II's climber, after prompt 6 in [`PROMPTS.md`](PROMPTS.md). About 2 m high and 2.5 m wide, 102,903 triangles, 97 joints, 24 clips at 60 fps. No sculpt from
outside: its body is a distance field written by hand (`sculpt.glsl`), so everything about it is in `assets/source/character/chr_sludge/`.
Run in this order with the same Python as Scoriath's; work files go to `build/sludge/`:

| Script | Job |
|--------|-----|
| `build_body.py` | Turns the field into a skin with weights and adds what is hard or hangs (`pieces.py`: teeth, claws, ribs, the club's studs, strings of bile) |
| `bake.py [size]` | UVs and textures; every texel asks the field itself for shape, dirt and colour |
| `check.py` | Measures every clip: sliding or sinking pads, jerks, loop seams, clips that follow one another, torn flesh. Fails on a broken limit |
| `export.py` | `assets/models/character/chr_sludge.glb` and `clips.json` |
| `preview.py out.jpg [clip] [count]` | Pictures without the game |

`rig.py` holds the joints, `solver.py` turns the controls into rotations, `clips.py` is the acting. In every clip the surface it stands on is y = 0, whichever way that faces in the game.

| Clip | Cue |
|---|---|
| `idle`, `walk`, `run`, `turn` | On the ground; 1.3 and 3.4 m/s |
| `cling_idle`, `cling_walk`, `cling_run` | The same, hanging: the body sags away from the pads |
| `cling_windup` / `cling_strike` / `cling_recover` | 0.75 / 0.2 / 1.15 s. The strike from afar. The clip only throws the shoulder; the game stretches the tentacle to where it hits |
| `let_go` / `fall` / `land` | 0.55 s, pulls its pads out one by one; spread out in the air; bursts apart on the ground and gathers itself |
| `lash_*`, `sweep_*`, `claw_*` | Wind-up, blow and recovery of the three blows on the ground: the club over its head, the club round it, the thin arm |
| `stagger`, `death` | Knocked back; it runs out like a cut bag. There is no flinch clip: a hit runs through it as a wobble |

**In the game:** `walking_sludge.cpp` has the rules (finding a place to hang, crawling round corners, beams and pillars, reach of the blows, the fall), `game_walking_sludge.cpp`
what it wants. It needs nothing from the map: `settleSludge` looks for a ceiling above where it was put, else a wall beside it, else it stays on the ground and fights there.
It has its own position and "up" (`SludgeState`), and shots hit an upright cylinder round it. `SludgeRig` puts each pad on what is under it, gives the tentacle weight, and lets flesh and
slime hang down whichever way it is turned. `BileFx` draws drips, bursts and puddles. Try it with `--test-enemy sludge`, or anywhere with `putsludgeX:Z@t` in `--autoability` (`wound0.4@t` takes it to 40 % HP).

### Enemy playback and export

**Out of the husk.** The Imp's `hatch` (`chr_imp_moves.glb`, `moves.py`, 0.7 s = `enemies.imp.riseDuration`) starts folded up as the husk sat and ends standing.

**Ledges.** `leap` and `land` of the Hellhound, the Imp and the Brute lie in `chr_<name>_moves.glb`, written by the `moves.py`
beside their other scripts (`sidecar.py`: skeleton and clips only). `leap` is keyed for 0.8 s: the gather on the edge
(`LeapTiming` in `enemy_clips.hpp`), then the fall, whose end holds if the drop is deeper. `land` ends standing.

`EnemyAnimator` owns one model per type. Each enemy has its own pose and palette,
indexed in spawn order. The editor and menu share the first idle frame. Fixed ticks
sample wind-up, lunge, recover and hatch by the fraction of the AI timer elapsed.
Most changes of clip blend for 0.07 to 0.13 s (`blendSeconds`), except into `hatch`, from the wind-up into the spit, and through the Brute's slam. He gets 0.24 s out of `scavenge` and from behind his shield.
Locomotion crossfades between loops and divides horizontal speed by the measured
ground speed in each `clips.json`. For Brutes and Wardens, `enemyModelScale` scales the rig and
stride length together from the tuned body half-height. Turning rates stay angular.
A moving Imp keeps the spit release key, then layers the recoil above its stepping hips.
The Imp blends into its first step over 0.05 s and turns its hips into diagonal steps while the chest keeps its aim.
The final death key holds for `feel.corpseHold`
seconds before the body sinks over `feel.corpseSink`. Death removes the enemy from
combat and wave counts immediately.

Update the measured speeds in `enemy_clips.cpp` if a new gait changes them.
