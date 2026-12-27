# Image prompts — reference art for modelling

Reference briefs and the original prompts behind earlier designs. For current models and rigs see [Characters](CHARACTERS.md).

**How to use**

1. Pick an entry under *Pending*. Paste the **Prompt** into your image generator. Generate
   until one image matches the **Must read** list.
2. Save the image to `references/<name> ref image.png` (same pattern as the existing ones).
3. Tell the agent. It moves the entry to *Generated & used*, with the file name and what the
   image is used for.

**Reference guidelines**

- **Views:** use a neutral front view and add side and back views for details that are hard
  to infer. Match the pose and proportions across views.
- **Plain mid-grey background, even light, no fog or scenery.** Painted backgrounds blend
  into the silhouette and the colours can't be sampled.
- **Full body, nothing cropped, no weapons or props in the hands.**
- **Palette:** check the silhouette against the blue-grey mist and dark ink of Arena I.
  Follow [Lore](../LORE.md) and the [scale contract](LEVELS.md#scale-contract).

---

## Pending

### Arena II — Velmora's Comb

**Lore:** `LORE.md` → *Arena II*, *Velmora*, *Enemy types*. Work from the top: the hub sets the look, everything after it borrows from it.
Attach the finished hub image as a style reference to the other scenes (2, 7, 9), if the generator allows it. For the sheets (3 to 6), use it
only for palette and material: their background stays plain grey.
Sizes are proposals until the models are in the game. Save all of them as `references/arena-2-<name>.png`.

| # | Image | File | Needed for |
|---|-------|------|------------|
| 1 | The main hall | `arena-2-hub` | The look of everything else, the map's centre |
| 2 | Snow, sand and eruption biomes (three images) | `arena-2-biome-snow`, `-sand`, `-eruption` | The branches |
| 3 | Overgrowth kit | `arena-2-kit` | Modelling the map |
| 4 | Swarmer | `arena-2-swarmer` | Model |
| 5 | Nest | `arena-2-nest` | Model |
| 6 | Walking sludge | `arena-2-sludge` | Model |
| 7 | Velmora in her chamber | `arena-2-velmora-chamber` | Deciding what she is |
| 8 | Velmora, modelling sheet | `arena-2-velmora-sheet` | Model. Only once 7 is right |
| 9 | The landing | `arena-2-landing` | The way in. Can wait |

**For all of them:** nothing in this arena glows orange like Scoriath, so that he stays the brightest thing on screen.

#### 1. The main hall → `references/arena-2-hub.png`

**Why:** the first reference (`references/arena-2-reference.webp`) has the right tornado and layout, but reads as ruins with some slime on them.
This has to read as a living hive that swallowed some ruins long ago.

**Prompt**

> Wide 16:9 environment concept art for a dark fantasy game, seen from eye level behind where a player would stand.
> The inside of a colossal living hive, a vast round hall completely enclosed by flesh, like the hollow centre of a
> giant wasp nest. There is no sky: far above, the walls close into a ceiling of the same tissue, heavy with hanging
> lumps and dripping strands.
>
> Nearly every surface is organic. Brown-white, brain-like folds cover walls, floor and ceiling in thick, wet layers,
> with ridges of pale cartilage, stretched membranes, hexagonal cells sunk into the flesh, and rot in dark brown
> patches. Everything is coated in thick slime: it runs down the walls in sheets, stretches in ropes from surface to
> surface and pools on the floor, mixed with yellowish bile. Only here and there does old stone still
> show through: the broken edge of an arch, a few steps, half a pillar sinking into the tissue.
>
> In the centre the floor ends in a ragged round drop. A gigantic dark tornado stands in it and reaches up to the
> ceiling, tearing scraps of flesh and stone around with it, lit from inside by pale violet lightning. A broad, uneven
> walkway of hardened tissue runs around the drop. Several large tunnel mouths open in the outer wall, each with a
> different weather behind it: blowing snow in one, a yellow sandstorm in the next, black ash and a dull dark red
> glow in the third. Tiny, thin, kneeling human figures on the walkway show the size of the hall, all of them
> facing the same way.
>
> Muted, dark palette of bone white, brown, grey-pink and sickly yellow. Damp, glossy surfaces, thick air, soft pale
> light from the lightning. Grounded, realistic, disgusting, painterly detail, clear walkable floor.

**Must read**
- About nine tenths flesh, one tenth stone. If the first thing you see is architecture, generate again.
- Slime everywhere: running, stretching, dripping. Dry-looking tissue is wrong.
- Closed ceiling, no sky, no daylight.
- A clear floor to walk on, and at least three exits that look different from each other.

**Avoid:** rows of intact gothic arches, chains, open sky, orange lava light, clean symmetry, text.

#### 2. The biomes → `references/arena-2-biome-<name>.png`

Three images from one prompt. Use the shared part, then add one of the three endings.

**Prompt, shared part**

> Wide 16:9 environment concept art for a dark fantasy game, eye-level view along a path a player would walk. A huge
> chamber inside a living hive, fully enclosed, with walls and ceiling of brown-white, brain-like tissue, pale
> cartilage and stretched membranes. No sky. An impossible weather fills the room, as if somebody had dreamt it into
> the flesh. The path winds forward between obstacles and rises toward a dark tunnel at the far end. On one side,
> a swollen, brain-shaped nest about three metres high grows out of the ground. Muted, dark palette, damp surfaces, grounded and
> realistic, painterly detail, readable walkable ground.

**Ending: snow**

> A blizzard blows through the chamber. Snow lies in drifts over the folds of flesh, which show dark and wet where it
> has melted. Long, heavy icicles hang from the tissue of the ceiling and some have crashed to the ground and shattered.
> Cold blue-grey light.

**Ending: sand**

> The floor is buried under pale dunes that run up against the fleshy walls. A sandstorm rolls through the middle of
> the chamber as a dense, dirty yellow wall of dust. Ribs of cartilage stick out of the sand like the bones of something
> buried. Dry, cracked, leathery tissue. Dim ochre light.

**Ending: eruption**

> The floor has split open into jagged vents. Black ash and thick smoke burst out of them, cinders rain down from the
> ceiling, and the tissue around the vents is charred, blistered and curled. Everything is covered in grey ash. The
> only light is a dull, dark crimson from deep inside the cracks.

**Must read**
- The hive stays visible in every one of them: snow *on flesh*, never just a snowy cave.
- You can tell the three apart from a thumbnail.

**Avoid:** open sky, sun, trees, bright orange lava, people in the foreground.

#### 3. Overgrowth kit → `references/arena-2-kit.png`

**Prompt**

> Modelling sheet of separate environment pieces for a dark fantasy game, evenly spaced on a plain mid-grey background,
> soft even studio light, no scenery, each piece shown whole and from a slight three-quarter angle. All pieces are made
> of the same material: brown-white, brain-like tissue with pale cartilage, wet and rotting.
>
> The pieces: a straight wall section of folded tissue with hexagonal cells sunk into it; a thick pillar of twisted
> strands that spreads into roots at floor and ceiling; a tunnel mouth ringed with cartilage; a hanging lump with
> dripping strands; a cluster of round, yellowish sacs under a thin membrane; a stretch of floor with a shallow pool of
> bile; a low ridge that could serve as cover; a broken stone arch, half swallowed by the tissue.
>
> Realistic, tactile, weathered surfaces, clear outlines, consistent scale and lighting.

**Must read**
- Every piece is separate and uncropped, with nothing overlapping.
- The wall and floor sections could repeat side by side.

**Avoid:** labels, text, dramatic light, pieces grown together.

#### 4. Swarmer → `references/arena-2-swarmer.png`

**Gameplay:** weak, fast and flying; comes in swarms and surrounds him. It is seen small and moving, so the outline matters more than the detail.
Proposed size: body about 0.5 m, wings about 1 m across.

**Prompt**

> Creature modelling sheet of a flying, beetle-like insect the size of a small dog. Show the same creature in three
> orthographic views, top, exact left profile and front, wings spread, at the same scale. In a separate panel, show it
> once more with its wings folded under its shell. Plain mid-grey background, soft even studio light, no scenery.
>
> Its shell is extremely pale, almost white, like something that has never seen light, thin enough at the edges for
> brownish veins to show through. The two wing cases are ridged like the folds of a brain. Beneath them spread two
> long, torn, smoky-clear wings. The head is small, low and eyeless, and ends in a pair of sharp, dark brown,
> sideways-closing jaws. Six thin, jointed legs like finger bones hang below it with hooked tips. The belly is soft,
> damp, segmented and greyish pink.
>
> Grounded dark fantasy game creature, lifelike insect anatomy, a compact body with a bold, simple outline.

**Must read**
- A pale shape that stands out against dark brown flesh, and is recognisable at 20 metres.
- Exactly six legs and one pair of clear wings under one pair of hard wing cases, the same in every view.

**Avoid:** glowing parts, a stinger like a wasp's, long antennae, fur, bright colours, a cute look.

#### 5. Nest → `references/arena-2-nest.png`

**Gameplay:** swarmers pour out of it until it is destroyed. Proposed size: about 3 m high.

**Prompt**

> Modelling sheet of a living insect nest for a dark fantasy game, about three metres high, shown from the front, from
> the exact left side and from the back, at the same scale. In a separate panel, show the same nest destroyed. Plain
> mid-grey background, soft even studio light, no scenery.
>
> The nest looks like an enormous, swollen brain that has grown out of the ground: two uneven halves of brown-white,
> glistening folds, split by a deep groove. Between the folds sit about ten dark, round holes with raised, puckered rims
> of cartilage, big enough for an insect the size of a small dog to crawl out. A few pale beetle heads show in them.
> Thick strands like roots or nerves hold it to the ground. Yellowish bile seeps from the holes.
>
> Destroyed, it has burst open along the groove and sagged into itself, and shows a hollow, honeycombed inside and torn
> membranes. Grounded, realistic, disgusting, with a clear, heavy outline.

**Must read**
- Brain first, nest second, and it is obvious where the swarm comes out.
- Whole and destroyed are clearly the same object.

**Avoid:** a face, a mouth, eyes, tentacles, a glowing core.

#### 6. Walking sludge → `references/arena-2-sludge.png`

**Gameplay:** sits on walls and ceilings and strikes from there with a long tentacle. Badly hurt, it throws itself down and fights from close up.
Not a tank. Proposed size: about 2 m high and 2.5 m wide on the ground.

**Prompt**

> Creature modelling sheet of a crawling mass of living sludge for a dark fantasy game, about two metres high and two
> and a half metres wide. Show the same creature from the front, exact left profile and back at the same scale, standing
> on the ground. Below them, two smaller pose studies of the same creature: clinging upside down to a ceiling with one
> long tentacle reaching down, and falling with all its limbs spread. Plain mid-grey background, soft even studio light,
> no scenery.
>
> Its body is a sagging, lopsided heap of brown-white brain tissue, dark yellow bile and half-dissolved flesh, held
> together by bent ribs and bands of cartilage that press through the surface. It has no head. High on the front, where
> the mass is thickest, broken ribs form a crooked opening like a cage, dark and wet inside. Four thick, boneless limbs
> drag it along, each ending in a wide, splayed pad with small hooks of bone for climbing. From one shoulder grows a
> single, much longer tentacle, thick at its root, with a heavy, bone-studded club at the end. Slime hangs from its
> underside in ropes.
>
> Realistic wet and gristly surfaces, a clear, asymmetric outline, a solid body that could be modelled and animated.

**Must read**
- A solid creature with countable limbs, not a puddle: four climbing limbs and one long striking tentacle in every view.
- The tentacle is the first thing you notice. It is the attack.

**Avoid:** a see-through jelly slime, a human face, many eyes (those are Velmora's), dozens of tentacles, a green colour.

#### 7. Velmora in her chamber → `references/arena-2-velmora-chamber.png`

**Gameplay:** a boss who cannot move from her place. Her limbs reach everybody in the room, and her weak spots are her eyes.
Make several and compare: how many eyes are open is still undecided, and this image is meant to decide it. Proposed size: about 15 m from the floor to the top of her.

**Prompt**

> Wide 16:9 boss concept art for a dark fantasy game, seen from eye level at the entrance of an enormous, enclosed
> chamber inside a living hive. A colossal, insect-like queen fills the whole far side of the room. She has grown so far
> beyond her own size that she has merged with it: her swollen, segmented body spreads into the walls and ceiling, and
> nobody could say where her flesh ends and the hive begins.
>
> She is no ordinary insect. Her front part leans out of the wall, a long, pale, armoured torso with a crown-like, ridged
> plate of bone for a head and heavy, dark, folded jaws beneath it. Round eyes as big as barrels are scattered unevenly
> over her head, chest and the swollen flesh around her. Most are shut under thick, wrinkled lids. A few are wide open,
> wet and pale yellow, with small black pupils, all staring at the viewer.
>
> Six gigantic, jointed insect limbs of pale, chitinous plates reach out from her into the room, ending in long, scythe-like
> claws. Some brace against the floor and the walls, one is raised to strike. Between them lies a wide, open, roughly
> round floor of hardened tissue. Tiny, thin human figures crawl toward her on their knees. Wind and scraps of flesh
> whirl under the ceiling, lit by pale violet lightning.
>
> Bone white, brown, grey-pink and sickly yellow, deep shadows, glossy damp surfaces. Majestic and revolting, grounded
> and realistic, painterly detail.

**Must read**
- She is part of the room. She could not stand up and leave.
- The eyes are the clearest target in the picture, and open and closed ones are easy to tell apart.
- Free floor in front of her to fight on.

**Avoid:** a human woman's face or body, a spider, wings, a throne, glowing orange, a sky.

#### 8. Velmora, modelling sheet → `references/arena-2-velmora-sheet.png`

Attach the image chosen in 7, and change the numbers of limbs and eyes below to match it.

**Prompt**

> Modelling sheet of the attached boss creature, exactly the same design. Show her front part, from the wall she grows
> out of to her head, in three orthographic views: front, exact left profile and top, at the same scale. Plain mid-grey
> background, soft even studio light, no scenery, no storm, no people. The wall she has merged with is cut off cleanly
> as a flat slab behind her. All six limbs are half extended and clear of each other, so that every joint can be seen.
>
> In separate panels, show: one limb at full length from the side, with its joints and claw; one eye in three states,
> closed under its lid, wide open, and burst; the head and jaws from the front, closed and open.
>
> Same proportions, eye positions and plates in every view. Realistic, tactile surfaces, clear outlines.

**Must read**
- The limbs and eyes match from view to view. Count them.
- Each limb has clear joints that can be animated.

**Avoid:** a changed design, overlapping limbs, text and labels.

#### 9. The landing → `references/arena-2-landing.png`

**Prompt**

> Wide 16:9 environment concept art for a dark fantasy game, eye-level view. A small, round chamber inside a living hive,
> fully enclosed by brown-white, brain-like tissue and pale cartilage. From a dark hole very high in the ceiling falls a thin
> waterfall of black ink. It breaks up on its way down and reaches the ground only as drops and black mist. Below it lies
> a wide, very shallow black puddle, no more than ankle deep, with narrow canals of ink running off from it across the
> floor in all directions. All around, dark tunnel mouths of different sizes lead out of the chamber. Damp, quiet and
> eerie, dim pale light from above, muted palette, grounded and realistic, painterly detail.

**Must read**
- A puddle, not a pond or a river.
- Several ways out, none of them obviously the right one.

**Avoid:** sky, a lake, blue water, intact buildings, people.

## Generated & used

The Brute, Warden and Arena II reference images stay on the owner’s PC.

| Image | Used for | Model |
|-------|----------|-------|
| `references/archive/character 1 ref image.png` | Scoriath, v0.7.0 model: basalt plates, ram horns, magma cracks | Historical model |
| `references/archive/arena 1 reference image.jpeg` | Arena I mood and layout: blue-grey dawn, mist, ruined courtyard | `game/src/arena_greybox.cpp`, `arena_dressing.cpp` |
| `references/archive/scoriath_SECOND_REFERENCE.jpeg` | Scoriath, v0.13.0 redesign (#10): top-heavy rock body, lava seams, forearm shards | Historical model |
| `references/archive/latest_reference_scoriath.jpeg` | Scoriath, rebuilt after v0.15.0: rock plates over a molten core. `references/archive/ref_video_rough.mp4` (only on the owner's PC, not in git) is the reference for how he moves | `assets/source/character/chr_scoriath/molten/` |
| `references/archive/imp.jpeg` | Imp, original and rebuilt | `assets/models/character/chr_imp.glb` |
| `references/archive/hellhound.jpeg` | Hellhound, original and rebuilt | `assets/models/character/chr_hellhound.glb` |
| `references/brute-modelling-sheet-simple.jpeg` (shape), `-detailed.jpeg` (detail), `references/realistic-detailed-brute.jpeg` (mood, coffin) | Scavenger Brute | `assets/models/character/chr_brute.glb` |
| `references/warden-sheet-no-weapon-or-lantern.jpeg`, `references/realistic-detailed-warden.jpeg` | Unbound Warden and his twin: shape from the sheet; axe, lantern and mood from the painting | `assets/models/character/chr_warden.glb`, `chr_warden_twin.glb` |
| `references/arena-2-reference.webp` | Arena II mood: a closed, overgrown hive, brain-like mass over old arcades, the tornado. Too much stone, no variety of weather; the briefs above replace it | `game/src/comb.cpp`, `assets/source/env/comb_*.py` |

### The prompts that made them

### Scavenger Brute → `references/brute-modelling-sheet-*.jpeg`

**Prompt**

> Create a wide modelling sheet of the Scavenger Brute, a hulking, three-armed
> grave scavenger. Show the same creature head to toe in three orthographic views:
> front, left profile showing the two-arm side, and back. Match the scale, pose,
> seams and straps across views. Use a plain mid-grey background and soft, even
> studio light. Render a grounded dark fantasy game sculpt with lifelike anatomy,
> broad angular planes and tactile, weathered surfaces.
>
> Build him like a heavyweight labourer with adult proportions. His head juts
> forward between high, rounded shoulders. A deep chest and thick waist bear down
> on powerful thighs, slightly bent knees and broad bare feet planted well apart.
> His own right side has one massive arm with a riveted iron forearm brace. On his
> left, a lean upper arm reaches outward while a shorter third arm hangs from a
> distinct muscular socket grafted to the ribs just below the armpit. Stagger the
> two left elbows in depth so each arm reads clearly in profile. All three hands
> are empty and relaxed, with long, slightly curled fingers.
>
> A filthy ochre sack hood fits tightly over his skull, pulled together with
> coarse black stitches. Tiny pale eyes peer through ragged dark holes. Crisscrossed
> wire laces the mouth slit over broken teeth. Heavy sutures pucker bruised,
> grey-pink flesh across the shoulders, ribs and thighs. Short yellowed bones
> lashed along his right shoulder and upper arm break the outline of his back.
> A torn brown hide apron crosses his belly and hangs in strips between his knees.
> A rope belt carries a small jawbone, iron hooks and a few dark feathers.
>
> In a separate panel beside the turnaround, show his club in full side view:
> a heavy tapered coffin of splintered dark planks bound with rusty iron bands
> and rope, with a stout iron grip near one end for his powerful right hand.

**Must read**
- Stitched sack hood, hunched shoulders and a wide, weight-bearing stance.
- One braced right arm and two distinct left arms. Check the sides stay consistent from front to back.
- The coffin club has a grip that fits the right hand and a clear outline for separate modelling.

### Scoriath — redesign (PLAYTEST #10) → `references/archive/scoriath_SECOND_REFERENCE.jpeg`, phase `v0.13.0`

**Why:** the current model reads as "an athlete in a demon costume". It is too lean and
too human, the plates sit on the skin like armour, and it moves lightly. The original
reference (`references/archive/character 1 ref image.png`) has the right idea: rock first, body
second. The redesign pushes it further toward mass and geology.

**Prompt**

> Character turnaround sheet, front view, side view and back view of the same creature,
> neutral A-pose, full body, plain mid-grey studio background, even soft lighting, no
> scenery. A 2.3-metre demon made of cooling volcanic rock: a hulking, top-heavy body with
> massive shoulders and forearms, a short thick neck and a heavy jaw, the head low between
> the shoulders. Ram horns curling forward. The whole body is basalt and obsidian slabs fused
> together, with no visible skin. Deep cracks between the slabs glow with molten orange lava;
> the cracks are widest on the chest, the forearms and the knuckles. Jagged rock shards jut
> from the shoulders, elbows, spine and shins. Huge hands with stone claws; thick, digitigrade
> legs with clawed stone feet. Lava drips slowly from the forearms. Stylised dark fantasy,
> game character concept art, clean readable silhouette, matte stone, strong emissive cracks.

**Must read**
- More mass above the waist than below; arms reach the knees.
- Rock **is** the body. Plates are not worn over muscles.
- Glow only in the cracks (no glowing skin, no fire aura).
- The same horns and colour scheme as the current Scoriath, so he is still recognisable.

**Avoid:** human abs or a six-pack, a slim waist, a cape or armour straps, weapons, a
dynamic pose, smoke covering the legs.

### Imp → `references/archive/imp.jpeg`, phase `v0.15.0`

**Lore:** `LORE.md` → Imp. Once mortal souls, tortured for eons until nothing human is left.
Mindless bottom-feeders whose insides have dissolved into black sludge, which they vomit
at anyone who passes. Scale: ~1.8 m, a former human, shorter than Scoriath (2.3 m).

**Prompt**

> Character turnaround sheet, front view, side view and back view of the same creature,
> neutral A-pose, full body, plain mid-grey studio background, even soft lighting, no
> scenery. A gaunt, hunched humanoid demon about 1.8 metres tall, an ancient tortured soul
> with nothing human left. Emaciated grey-ashen skin stretched over a twisted ribcage, long
> thin limbs, oversized clawed hands, a spine bent forward. A small hairless head with a
> lipless jaw hanging open; the mouth and the cracks in its belly leak thick black sludge
> like rotten blood. Small blunt horns, blank milky eyes. Cracked, flaking skin with dark
> veins. Stylised dark fantasy, game creature concept art, clean readable silhouette,
> muted colours with glossy black sludge.

**Must read**
- Clearly smaller and thinner than Scoriath; hunched.
- Black sludge at the mouth and the belly: this is its attack.
- Reads as "pitiful and wrong", not muscular or heroic.

**Avoid:** wings, a tail with a spade tip, red cartoon-devil skin, clothing, weapons, cute
proportions.

### Hellhound (PLAYTEST #7) → `references/archive/hellhound.jpeg`, phase `v0.15.0`

**Gameplay:** a fast melee hunter with a longer aggro range than the Imp. It lunges after
a readable wind-up. Scale: shoulder height ~1.1 m, body length ~2 m, so it is a threat
next to Scoriath, not a pet. **Lore:** `LORE.md` → Hellhound.
In game since `v0.10.0` as a placeholder built from
boxes; this image is what replaces it.

**Prompt**

> Creature turnaround sheet, front view, side view and back view of the same beast,
> neutral standing pose, full body, plain mid-grey studio background, even soft lighting, no
> scenery. A gaunt hellhound with a shoulder height of 1.1 metres: a lean, long-legged
> canine predator built for running, a deep chest and a narrow waist, the spine and ribs
> showing through charred black hide. The skin is split in places and shows dull ember-red
> muscle underneath. A long skull-like muzzle with too many teeth, no lips, and small sunken
> eyes glowing faint red. Ragged ears, a thin whip-like tail. Claws like blackened iron.
> Smoke trails faintly from the cracks in its hide. Stylised dark fantasy, game creature
> concept art, clean readable silhouette, dark muted colours with a faint ember glow.

**Must read**
- Reads as **fast** (long legs, lean, low head), not bulky.
- A dark silhouette with a little ember glow. Its glow must stay dimmer than Scoriath's, so
  the player is always the brightest thing on screen.
- Four legs, canine stance (easy to rig as a quadruped).

**Avoid:** three heads, full flame or a lava body (that is Scoriath's look), armour or
collars, a wolf-like coat of fur, cute proportions.

### Unbound Warden → `references/warden-sheet-no-weapon-or-lantern.jpeg`

Use one base model for both [twins](../LORE.md#bosses). Mirror it for the second
Warden and leave individual details for later.

**Prompt**

> Create a wide, three-view modelling sheet of one Unbound Warden, a towering infernal
> jailer. Show the same figure from the front, exact left profile and back, head to
> soles, in three evenly spaced orthographic views. Match the scale, ground line,
> joint heights and armour fittings across all views. Use a relaxed A-pose, open
> empty hands clear of the hips, feet planted shoulder-width apart. Plain mid-grey
> studio background, soft even light.
>
> Build him like a massive ageing heavyweight with lifelike adult proportions. His
> shoulders sit high around a thick neck. A heavy belly hangs over his belt, supported
> by broad hips and powerful legs. He stands upright with the weary authority of
> someone who has guarded the same gate for centuries. A riveted iron hood curves
> down over his face. Two deep eye holes sit above an open arch framing a rotten,
> gaping mouth with receding gums and broken teeth.
>
> Broad plates overlap around the belly like iron hoops. Short, blunt spikes crown
> the shoulders. A heavy chain runs from his right shoulder across his chest, around
> his left hip and up his back. A split link hangs loose at the hip. Render grounded
> dark fantasy game art with sculpted, angular planes, charcoal iron, muted orange
> rust in the seams and pale worn edges that catch the light. Keep the main shapes
> bold enough to read through blue-grey dawn mist.

**Must read**
- The hood, spiked shoulders and round armoured belly identify the boss at a distance.
- The chain follows one continuous path across views. Model the crescent polearm separately.
