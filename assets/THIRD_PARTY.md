# Third-party assets

Every asset not authored for Nine Under, with its source and license. The in-game
**Settings → Credits** tab must list the same entries (`game/src/ui/menus.cpp`).

The character sculpts are generated meshes and colours. The repository does not distribute the generation models.
[Pixal3D](https://huggingface.co/TencentARC/Pixal3D) and [TRELLIS.2](https://github.com/microsoft/TRELLIS.2/blob/main/LICENSE)
use MIT licences. The image encoder uses [Meta's DINOv3 License](https://github.com/facebookresearch/dinov3/blob/main/LICENSE.md),
which covers Meta's materials and derivatives. [BiRefNet](https://huggingface.co/ZhengPeng7/BiRefNet) lists MIT.
Neither helper's published terms state a separate redistribution requirement for generated meshes.

| Asset | Path | Author / source | License |
|-------|------|-----------------|---------|
| Cinzel (variable) | `fonts/Cinzel-Variable.ttf` | Natanael Gama — github.com/google/fonts (`ofl/cinzel`) | SIL OFL 1.1 (`fonts/OFL-Cinzel.txt`) |
| Cinzel Decorative Bold | `fonts/CinzelDecorative-Bold.ttf` | Natanael Gama — github.com/google/fonts (`ofl/cinzeldecorative`) | SIL OFL 1.1 (`fonts/OFL-CinzelDecorative.txt`) |
| Inter Regular / SemiBold / Bold | `fonts/Inter-*.ttf` | Rasmus Andersson — github.com/rsms/inter (release v4.1) | SIL OFL 1.1 (`fonts/OFL-Inter.txt`) |
| Sound effects | `audio/sfx/imp_death.wav`, `audio/sfx/imp_windup.wav` (+ `source/audio/zapsplat/fireball_hit.wav`, out of rotation) | Zapsplat — www.zapsplat.com | Zapsplat standard license (attribution) |
| RPG Audio | `audio/sfx/step_ash_01..10.ogg` (footstep00–09), `empty_click.ogg` (metalClick) | Kenney — kenney.nl/assets/rpg-audio | CC0 1.0 (`source/audio/kenney/rpg-audio/License.txt`) |
| Interface Sounds | `audio/sfx/ui_click.ogg` (click_001) | Kenney — kenney.nl/assets/interface-sounds | CC0 1.0 (`source/audio/kenney/interface-sounds/License.txt`) |
| Impact Sounds | layered into `reload_impact.ogg` (impactMining_002, `source/audio/reload_mix.py`), `audio/sfx/fireball_hit_01..03.ogg` (impactPunch_heavy_000–002, impactSoft_heavy_000/002/004, mixed with the generated sizzle) and `impact_stone/wood/iron/bone_01..03.ogg`, `ink_splat_01..03.ogg` (impactMining, impactPunch_heavy, impactWood, impactPlank, impactMetal, impactPlate_light, impactSoft; `source/audio/impact_sounds_mix.py`) | Kenney — kenney.nl/assets/impact-sounds | CC0 1.0 (`source/audio/kenney/impact-sounds/License.txt`) |
| Generated sound effects | Original `audio/sfx/*.ogg` recordings, the sizzle layer of `fireball_hit_01..03`, and the 3 `audio/amb/*.ogg` (prompts in `docs/AUDIO.md`) | Generated for Nine Under with ElevenLabs Sound Effects v3 (owner's paid plan), 2026-12-13 | ElevenLabs Terms of Service (paid-plan output) |
| Scoriath sculpt | Raw shape and colour of `models/character/chr_scoriath.glb` (`source/character/chr_scoriath/molten/sculpt*.npz`; cut into plates, rigged, textured and animated by the scripts beside it) | Generated for Nine Under on the owner's PC with Pixal3D / TRELLIS.2 in ComfyUI, from `references/latest_reference_scoriath.jpeg`, 2026-12-22 | Pixal3D / TRELLIS.2: MIT. DINOv3, BiRefNet (see above) |
| Imp sculpt | Raw shape and colour of `models/character/chr_imp.glb` (`source/character/chr_imp/sculpt*.npz`; cleaned, rigged, painted and animated by the scripts beside it) | Generated for Nine Under on the owner's PC with TRELLIS.2 in ComfyUI, from the front view in `references/imp.jpeg`, 2026-12-23 | TRELLIS.2: MIT. DINOv3, BiRefNet (see above) |
| Hellhound sculpt | Raw shape of `models/character/chr_hellhound.glb` (`source/character/chr_hellhound/flayed/sculpt_*.npz`; reshaped, painted, rigged and animated by the scripts beside it) | Generated for Nine Under on the owner's PC with Pixal3D / TRELLIS.2 in ComfyUI, from `references/hellhound.jpeg`, 2026-12-23 | Pixal3D / TRELLIS.2: MIT. DINOv3 (see above) |
| Universal Animation Library 1 & 2 (Standard) | Until v0.15.0: skeleton and 8 of the 12 clips in `models/character/chr_scoriath.glb` (retargeted by `source/character/chr_scoriath/rig_and_export.py`); originals in `source/character/quaternius_ual/` | Quaternius — quaternius.com | CC0 1.0 (`source/character/quaternius_ual/License.txt`) |
| Scoriath mold | No longer in the game. Body shape of `models/character/chr_scoriath.glb` from v0.13.1 to v0.15.0 ( surface, textures and rig rebuilt by `source/character/chr_scoriath/build_from_mold.py`); original in `source/character/chr_scoriath/mold/scoriath_mold_tripo.glb` | Generated for Nine Under by the owner with Tripo (image-to-3D, from `references/scoriath_SECOND_REFERENCE.jpeg`), 2026-12-15 | Tripo Terms of Service. **To confirm:** the owner's plan decides it (free-plan outputs are public with attribution; paid plans keep them private and commercial) |
| KayKit Adventurers Character Pack 1.0 | `models/character/chr_pyre_keeper.glb` (Rogue_Hooded body, rig and 15 clips; weapons removed, atlas recoloured, emissive atlas added by `source/character/chr_pyre_keeper/build_glb.py`); originals in `source/character/kaykit_adventurers/` | Kay Lousberg — github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0 | CC0 1.0 (`source/character/kaykit_adventurers/LICENSE.txt`) |

When adding CC0 model packs (Stage C/D of the visual overhaul), add a row per pack with
its download URL and keep the pack's license file next to the imported files.
