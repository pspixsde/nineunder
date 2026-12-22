# Nine Under

A 3D action-roguelite from a third-person perspective, set in the Dread Pit.
Built on a custom C++20 / Vulkan 1.3 engine for maximum flexibility.

World and character notes live in [`LORE.md`](LORE.md).
Current state: [`DEVELOPMENT_STATE.md`](DEVELOPMENT_STATE.md). Roadmap and playtest notes:
[`PLAYTEST.md`](PLAYTEST.md). Changes: [`CHANGELOG.md`](CHANGELOG.md).
Versions and branches: [`docs/RELEASING.md`](docs/RELEASING.md).
Engine architecture is described in [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).
3D content pipeline how-to: [`docs/HOWTO_3D_PIPELINE.md`](docs/HOWTO_3D_PIPELINE.md)
(reference: [`docs/ASSET_PIPELINE.md`](docs/ASSET_PIPELINE.md),
CLI: [`tools/content`](tools/content)); characters
[`docs/CHARACTERS.md`](docs/CHARACTERS.md), levels [`docs/LEVELS.md`](docs/LEVELS.md).

## Prerequisites

| Tool | Notes |
|------|-------|
| **Visual Studio 2022** (or Build Tools) | **MSVC + Windows SDK** — required. LLVM/MinGW alone is not enough for the `x64-windows` vcpkg triplet |
| **CMake** ≥ 3.28 | |
| **Ninja** | `winget install Ninja-build.Ninja` |
| **Vulkan SDK** ≥ 1.3 | `winget install KhronosGroup.VulkanSDK` |
| **vcpkg** | Set `VCPKG_ROOT` (bootstrap clones to `C:\dev\vcpkg`) |
| **Git LFS** | `git lfs install` |
| **Blender** LTS 4.2 (optional) | Content cleanup/export; set `NU_BLENDER` |
| **uv** or Python 3.11+ (optional) | `tools/content` pipeline CLI (`nu-content`) |
| **ComfyUI** (optional) | Local image / image-to-3D; set `NU_COMFYUI_URL` |

## Bootstrap

```powershell
.\scripts\bootstrap.ps1
```

That script clones vcpkg if needed and checks for MSVC / Ninja / Vulkan.

If MSVC is missing:

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Then open **x64 Native Tools Command Prompt for VS 2022** (or VS Developer PowerShell) so `cl.exe` is on `PATH`.

```powershell
# Permanent env (System Properties → Environment Variables), or per session:
$env:VCPKG_ROOT = "C:\dev\vcpkg"
```

Shaders are written in Slang (`shaders/*.slang`) and compiled to SPIR-V by the CMake build when
`slangc` is found (Vulkan SDK 1.4.363+). The committed `shaders/*.spv` are a fallback for machines
without it; `.\tools\compile_shaders.ps1` rebuilds them by hand.

## Build and run

From the repo root, in any PowerShell window:

```powershell
.\scripts\run.ps1                 # builds what changed (dev preset), then starts the game
.\scripts\run.ps1 --start play    # extra arguments go to the game (here: skip the menu)
.\scripts\run.ps1 -NoBuild        # start the last build without building
```

In VS Code: **Terminal → Run Task → Run Nine Under**.

The script enters the Visual Studio x64 environment itself. To do the same by hand, run from a
**VS x64 developer shell**:

```powershell
$env:VCPKG_ROOT = "C:\dev\vcpkg"   # if not set permanently
cmake --preset dev
cmake --build --preset dev
.\build\dev\game\NineUnder.exe
```

Presets: `debug` (unoptimized + ASan), `dev` (day-to-day), `release` (shipping).

## Tests

```powershell
cmake --build --preset dev --target nu_tests
ctest --preset dev
```

## Layout

```
engine/     # static lib nu_engine — game-agnostic
game/       # NineUnder.exe — gameplay
tools/      # asset cooker, shader helpers, content/ (nu-content)
shaders/    # Slang sources → SPIR-V
assets/     # source art (Git LFS) — see assets/README.md
tests/      # doctest unit tests
docs/       # architecture, releasing, asset pipeline, characters, levels, audio; archive/ = history
references/ # reference images for the models
```

`engine/` must never include headers from `game/`.

## Content pipeline (quick)

```powershell
cd tools/content
pip install -e .
nu-content make-primitive prop_example --category prop
nu-content status
nu-content validate --all
```

Full docs: [`docs/ASSET_PIPELINE.md`](docs/ASSET_PIPELINE.md).

## License

All rights reserved for now.
