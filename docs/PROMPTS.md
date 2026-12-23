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

### Unbound Warden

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

### Scavenger Brute (working name)

Proposed look for the [third regular enemy](../PLAYTEST.md#parked-not-scheduled).

**Prompt**

> Create a wide modelling turnaround of a Scavenger Brute, a thickset humanoid
> scavenger built to absorb punishment. Show the same creature head to toe in three
> evenly spaced orthographic views, front, exact left profile and back. Align the
> soles, knees, hips and eyes across all three views. Keep every strap, plate and
> scar in the same place. Neutral A-pose, empty hands relaxed clear of the thighs,
> feet flat and set wide. Plain mid-grey studio background, even soft lighting.
>
> Give him the believable anatomy of a heavy adult stone hauler, about seven and
> a half heads tall. A thick neck slopes into a broad back, with the head carried
> slightly forward. A deep ribcage, stout waist, powerful thighs and thick forearms
> give him a low, solid stance. His bare, shaved scalp is furrowed with old scars.
> A flattened nose and a heavy clenched jaw give his face a stubborn, wary look.
>
> He has made armour from the ruins. A curved fragment of a barred iron window
> cups his left shoulder, its three bent bars strapped to a pad of cracked hide.
> Two wide leather belts cross his back to hold it in place. His right shoulder
> is bare, showing calloused ash-grey skin. Salvaged iron strips reinforce both
> forearms. A short split hide apron leaves the knees visible. Grounded dark
> fantasy game art, strong angular sculpted forms, matte soot-black iron, faded
> oxblood leather and chalky stone dust worked into the creases.

**Must read**
- A wide, forward-set silhouette with one raised shoulder and an exposed head.
- The weight comes from the torso and legs. Hands, feet and joints keep natural adult proportions.

---

## Generated & used

| Image | Used for | Model |
|-------|----------|-------|
| `references/character 1 ref image.png` | Scoriath, v0.7.0 model: basalt plates, ram horns, magma cracks | Historical model |
| `references/arena 1 reference image.jpeg` | Arena I mood and layout: blue-grey dawn, mist, ruined courtyard | `game/src/arena_greybox.cpp`, `arena_dressing.cpp` |
| `references/scoriath_SECOND_REFERENCE.jpeg` | Scoriath, v0.13.0 redesign (#10): top-heavy rock body, lava seams, forearm shards | Historical model |
| `references/latest_reference_scoriath.jpeg` | Scoriath, rebuilt after v0.15.0: rock plates over a molten core. `references/ref_video_rough.mp4` (only on the owner's PC, not in git) is the reference for how he moves | `assets/source/character/chr_scoriath/molten/` |
| `references/imp.jpeg` | Imp, original and rebuilt | `assets/models/character/chr_imp.glb` |
| `references/hellhound.jpeg` | Hellhound, original and rebuilt | `assets/models/character/chr_hellhound.glb` |

### The prompts that made them

### Scoriath — redesign (PLAYTEST #10) → `references/scoriath_SECOND_REFERENCE.jpeg`, phase `v0.13.0`

**Why:** the current model reads as "an athlete in a demon costume". It is too lean and
too human, the plates sit on the skin like armour, and it moves lightly. The original
reference (`references/character 1 ref image.png`) has the right idea: rock first, body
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

### Imp → `references/imp.jpeg`, phase `v0.15.0`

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

### Hellhound (PLAYTEST #7) → `references/hellhound.jpeg`, phase `v0.15.0`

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
