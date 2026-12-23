# chr_pyre_keeper — Maddoc Ashgrave

Retired character. The current player uses [Scoriath](../../../../docs/CHARACTERS.md).

Built from KayKit `Rogue_Hooded.glb` (CC0, originals in `../kaykit_adventurers/`).

```powershell
python assets/source/character/chr_pyre_keeper/build_glb.py   # needs Pillow + numpy
```

Writes `assets/models/character/chr_pyre_keeper.glb` and, for reference, the two atlases
next to this file (`pyre_keeper_albedo.png`, `pyre_keeper_emissive.png`).

## Atlas cells

KayKit textures are an 8 × 4 grid of gradient swatches (128 × 256 px each). Cells used by
the kept body parts, found from their UVs, and what they became:

| Cell (row, col) | Used by | Maddoc |
|-----------------|---------|--------|
| (0, 0) | nose / ear highlights, legs | pale ash |
| (0, 1) | face skin | ashen soot-grey |
| (0, 2) | eyes | ember orange, emissive |
| (0, 3) | belt buckle | black iron |
| (0, 5), (0, 6) | gloves, belt | burnt leather |
| (1, 0) | tunic | oxblood, faint emissive smoulder |
| (1, 1) | hood, cape, sleeves | charcoal |
| (1, 7) | trousers | dark brown |
| (2, 3) | boots | dark leather |
| (2, 5) | bracers | burnt leather |

Clip ids and their KayKit sources: `docs/CHARACTERS.md`.
