# Image prompts — reference art for modelling

Prompts for reference images that become 3D models in Blender. One entry per model.

**How to use**

1. Pick an entry under *Pending*. Paste the **Prompt** into your image generator. Generate
   until one image matches the **Must read** list.
2. Save the image to `references/<name> ref image.png` (same pattern as the existing ones).
3. Tell the agent. It moves the entry to *Generated & used*, with the file name and what the
   image is used for.

**Rules for every prompt**

- **Turnaround sheet:** front, side and back views of the same figure in one image, in a
  neutral A-pose (arms ~45° from the body). The modeller needs all three. One dramatic
  "hero" image is not enough; if you want one too, generate it separately.
- **Plain mid-grey background, even light, no fog or scenery.** Painted backgrounds blend
  into the silhouette and the colours can't be sampled.
- **Full body, nothing cropped, no weapons or props in the hands.**
- **Palette:** the world is cold blue-grey mist with near-black ink. Creatures read as
  **dark silhouettes with one strong emissive colour**: ember orange for Scoriath, sickly
  colours for the Pit's natives. Lore: `LORE.md`. Scale contract: `docs/LEVELS.md`.

---

## Pending

None. Add the next model's entry here.

---

## Generated & used

| Image | Used for | Model |
|-------|----------|-------|
| `references/character 1 ref image.png` | Scoriath, v0.7.0 model: basalt plates, ram horns, magma cracks | `assets/source/character/chr_scoriath/` |
| `references/arena 1 reference image.jpeg` | Arena I mood and layout: blue-grey dawn, mist, ruined courtyard | `game/src/arena_greybox.cpp`, `arena_dressing.cpp` |
| `references/scoriath_SECOND_REFERENCE.jpeg` | Scoriath, v0.13.0 redesign (#10): top-heavy rock body, lava seams, forearm shards | `assets/source/character/chr_scoriath/` |
| `references/latest_reference_scoriath.jpeg` | Scoriath, rebuilt after v0.15.0: rock plates over a molten core. `references/ref_video_rough.mp4` (only on the owner's PC, not in git) is the reference for how he moves | `assets/source/character/chr_scoriath/molten/` |
| `references/imp.jpeg` | Imp model, phase `v0.15.0` | `assets/models/character/chr_imp.glb` |
| `references/hellhound.jpeg` | Hellhound model, phase `v0.15.0` | `assets/models/character/chr_hellhound.glb` |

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
next to Scoriath, not a pet. **Lore:** `LORE.md` → Hellhound (proposal, `v0.10.0`): cursed
beasts that sank through Inkin, kept by the Pit as hunters of whatever leaves the river; the
curse smoulders under charred hide. In game since `v0.10.0` as a placeholder built from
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
