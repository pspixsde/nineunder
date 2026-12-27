# Asset pipeline

The game uses checked-in runtime assets. Run `git lfs pull` after cloning if binary files
are missing. Only rebuild an asset when changing it. The [asset directory](../assets/README.md)
lists the source and output folders.

All asset work follows the [ComfyUI restriction](../AGENTS.md#comfyui-is-outside-the-pipeline).

## Choose a workflow

| Task | Source and instructions |
|---|---|
| Rebuild Scoriath, the Imp, the Hellhound or the Brute | [Character scripts and isolated export check](CHARACTERS.md). Start from the saved sculpts. |
| Move props, change waves or edit terrain | [Level editor and scale](LEVELS.md). The map is `assets/maps/arena_i.json`. |
| Change the Arena I art kit | [Environment rebuild](#environment-rebuild) below |
| Change Arena II, its shape or its pieces | [Velmora's Comb](LEVELS.md#arena-ii-velmoras-comb) |
| Change ability icons or HUD art | [HUD art rebuild](#hud-art-rebuild) below |
| Rebuild or mix sounds | [Audio](AUDIO.md) |
| Prepare new visual references | [Reference prompts](PROMPTS.md) |
| Validate an individual imported prop | [Optional content CLI](../tools/content/README.md) |

## Environment rebuild

Work in metres. The game uses Y up. The kit exporter handles conversion from Blender.
Generate textures first when the displacement maps change. The wall depends on them.
Use Python with NumPy and Pillow, and point `NU_BLENDER` at Blender 4.2.

```powershell
python assets/source/env/textures.py
& $env:NU_BLENDER -b --factory-startup --python-exit-code 1 -P assets/source/env/kit.py -- columns arches ruins iron urns husk tally wall windows piers gate den crevice ramparts statues scales bridges pylon tolls coffins cart lantern ferry ribs snare details
```

Pass only the groups you changed after `--`. The scripts write `assets/textures/env/` and
`assets/models/env/arena_*.glb`. Keep piece names in sync with `game/src/env_art.cpp`
and `game/src/prop_shapes.cpp`. Check collision and walkability after geometry changes.

## HUD art rebuild

The ability icons are Scoriath's shipped model, posed with his own clips, so re-render them when his look changes.
Blender 4.2 renders the layers, then Python (NumPy, Pillow) adds fire and writes `assets/ui/icons/` and `assets/ui/hud/`.

```powershell
& $env:NU_BLENDER -b --factory-startup --python-exit-code 1 -P assets/source/ui/render_icons.py -- build/ui_layers
& $env:NU_BLENDER -b --factory-startup --python-exit-code 1 -P assets/source/ui/render_frames.py -- build/ui_layers
python assets/source/ui/compose.py build/ui_layers
```

Each script takes names after the folder to rebuild only those. File names and order match `ui::Art` in
`game/include/ui/hud.hpp`; `hud.cpp` relies on the frames' slot sizes, noted next to each frame in `render_frames.py`.

Three more scripts need neither Blender nor layers. `python assets/source/ui/curses.py` draws the curse stones and their signs and writes the
same signs as strokes into `assets/data/curses.json` (`--sheet file.png` shows all of them at HUD size).
`python assets/source/ui/skills.py` draws the skill tree's emblems (molten and cold) and signs; `--sheet file.png` shows them at the tree's sizes. Its order is
that of `kSkillEmblems` and `kSkillSigns` in `game/include/skill_tree.hpp`: a new picture goes in at the same place in both.
`python assets/source/fonts/make_fonts.py` (fontTools) cuts the game's fonts from Cinzel and EB Garamond.

## Before committing

1. Keep the source, reproducible scripts and intended outputs together. Keep temporary renders
   and intermediate meshes under `build/`. Never commit model weights or local configuration.
2. Record outside assets in [third-party assets](../assets/THIRD_PARTY.md) and update
   Settings → Credits. Check redistribution rights before adding files to this public project.
3. Build from the repository root with `.\scripts\run.ps1 -BuildOnly` and run `ctest --preset dev`.
   Check the affected scene and its logs for missing models, textures or clips.
4. Review `git status --short` and `git lfs status`. Commit only the intended files.
