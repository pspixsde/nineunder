# Nine Under

A 3D action-roguelite from a third-person perspective, set in the Dread Pit.
Built on a custom C++20 / Vulkan 1.3 engine for maximum flexibility.

## Project guide

| Looking for | Start here |
|---|---|
| Playable features and known limitations | [Development state](DEVELOPMENT_STATE.md) |
| Next work and playtest notes | [Playtest](PLAYTEST.md) |
| Version history and release steps | [Changelog](CHANGELOG.md) · [Releasing](docs/RELEASING.md) |
| World, characters and narrative | [Lore](LORE.md) |
| Gameplay numbers and tuning | [Balance](BALANCE.md) |
| Code layout, renderer and diagnostics | [Architecture](docs/ARCHITECTURE.md) |
| Content sources and usage rights | [Asset pipeline](docs/ASSET_PIPELINE.md) · [Third-party assets](assets/THIRD_PARTY.md) |
| Rebuilding content | [Characters](docs/CHARACTERS.md) · [Levels](docs/LEVELS.md) · [Audio](docs/AUDIO.md) |
| Reference art | [Prompts](docs/PROMPTS.md) |

Use the checked-in assets to play. Authoring tools are optional. Older plans and session logs
live in `docs/archive/`. All agents must follow [AGENTS.md](AGENTS.md), including the
[ComfyUI restriction](AGENTS.md#comfyui-is-outside-the-pipeline).

## Prerequisites

| Tool | Notes |
|------|-------|
| **Visual Studio 2022** (or Build Tools) | **MSVC + Windows SDK** — required. LLVM/MinGW alone is not enough for the `x64-windows` vcpkg triplet |
| **CMake** ≥ 3.28 | |
| **Ninja** | `winget install Ninja-build.Ninja` |
| **Vulkan SDK** ≥ 1.3 | `winget install KhronosGroup.VulkanSDK` |
| **vcpkg** | Set `VCPKG_ROOT` (bootstrap clones to `C:\dev\vcpkg`) |
| **Git LFS** | `git lfs install` |

## Bootstrap

```powershell
.\scripts\bootstrap.ps1
```

That script clones vcpkg if needed and checks for MSVC / Ninja / Vulkan.

If MSVC is missing:

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

For a custom vcpkg installation, set `VCPKG_ROOT` before running CMake.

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
.\scripts\run.ps1 --test-enemy brute  # flat testing ground (imp, hellhound, brute, warden, wardens, swarmer, nest)
# F5 restarts the duel. F6 starts fresh against the next type. Main Menu leaves the testing ground.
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
.\scripts\run.ps1 -BuildOnly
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

## License

All rights reserved for now.
