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
| Cinzel (variable) | `source/fonts/Cinzel-Variable.ttf`; changed into `fonts/NineUnderCaps-*.ttf` (`source/fonts/make_fonts.py`) | Natanael Gama — github.com/google/fonts (`ofl/cinzel`) | SIL OFL 1.1 (`fonts/OFL-Cinzel.txt`) |
| Cinzel Decorative Bold | `fonts/CinzelDecorative-Bold.ttf` | Natanael Gama — github.com/google/fonts (`ofl/cinzeldecorative`) | SIL OFL 1.1 (`fonts/OFL-CinzelDecorative.txt`) |
| EB Garamond (variable) | `source/fonts/EBGaramond-Variable.ttf`; changed into `fonts/NineUnderText-*.ttf` (`source/fonts/make_fonts.py`) | Georg Duffner, Octavio Pardo — github.com/google/fonts (`ofl/ebgaramond`) | SIL OFL 1.1 (`fonts/OFL-EBGaramond.txt`) |
| Sound effects | `audio/sfx/imp_death.wav`, `audio/sfx/imp_windup.wav` (+ `source/audio/zapsplat/fireball_hit.wav`, out of rotation) | Zapsplat — www.zapsplat.com | Zapsplat standard license (attribution) |
| RPG Audio | `audio/sfx/step_ash_01..10.ogg` (footstep00–09), `empty_click.ogg` (metalClick) | Kenney — kenney.nl/assets/rpg-audio | CC0 1.0 (`source/audio/kenney/rpg-audio/License.txt`) |
| Interface Sounds | `audio/sfx/ui_click.ogg` (click_001) | Kenney — kenney.nl/assets/interface-sounds | CC0 1.0 (`source/audio/kenney/interface-sounds/License.txt`) |
| Impact Sounds | layered into `reload_impact.ogg` (impactMining_002, `source/audio/reload_mix.py`), `audio/sfx/fireball_hit_01..03.ogg` (impactPunch_heavy_000–002, impactSoft_heavy_000/002/004, mixed with the generated sizzle) and `impact_stone/wood/iron/bone_01..03.ogg`, `ink_splat_01..03.ogg` (impactMining, impactPunch_heavy, impactWood, impactPlank, impactMetal, impactPlate_light, impactSoft; `source/audio/impact_sounds_mix.py`) | Kenney — kenney.nl/assets/impact-sounds | CC0 1.0 (`source/audio/kenney/impact-sounds/License.txt`) |
| Generated sound effects | Original `audio/sfx/*.ogg` recordings, the sizzle layer of `fireball_hit_01..03`, and the 3 `audio/amb/*.ogg` (prompts in `docs/AUDIO.md`) | Generated for Nine Under with ElevenLabs Sound Effects v3 (owner's paid plan), 2026-12-13 | ElevenLabs Terms of Service (paid-plan output) |
| Scoriath sculpt | Raw shape and colour of `models/character/chr_scoriath.glb` (`source/character/chr_scoriath/molten/sculpt*.npz`; cut into plates, rigged, textured and animated by the scripts beside it) | Generated for Nine Under on the owner's PC with Pixal3D / TRELLIS.2 in ComfyUI, from `references/archive/latest_reference_scoriath.jpeg`, 2026-12-22 | Pixal3D / TRELLIS.2: MIT. DINOv3, BiRefNet (see above) |
| Imp sculpt | Raw shape and colour of `models/character/chr_imp.glb` (`source/character/chr_imp/sculpt*.npz`; cleaned, rigged, painted and animated by the scripts beside it) | Generated for Nine Under on the owner's PC with TRELLIS.2 in ComfyUI, from the front view in `references/archive/imp.jpeg`, 2026-12-23 | TRELLIS.2: MIT. DINOv3, BiRefNet (see above) |
| Hellhound sculpt | Raw shape of `models/character/chr_hellhound.glb` (`source/character/chr_hellhound/flayed/sculpt_*.npz`; reshaped, painted, rigged and animated by the scripts beside it) | Generated for Nine Under on the owner's PC with Pixal3D / TRELLIS.2 in ComfyUI, from `references/archive/hellhound.jpeg`, 2026-12-23 | Pixal3D / TRELLIS.2: MIT. DINOv3 (see above) |
| Scavenger Brute sculpt | Raw shape of the body of `models/character/chr_brute.glb` (`source/character/chr_brute/sculpt_body.npz`; cleaned, painted, rigged and animated by the scripts beside it, which also model his head, clothes and coffin) | Generated for Nine Under on the owner's PC with Pixal3D / TRELLIS.2 in ComfyUI, from `references/brute-modelling-sheet-simple.jpeg`, 2026-12-23 | Pixal3D / TRELLIS.2: MIT. DINOv3 (see above) |

When adding CC0 model packs, add a row per pack with
its download URL and keep the pack's license file next to the imported files.
