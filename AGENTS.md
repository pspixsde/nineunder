# Nine Under — agent guide

Custom C++20 / Vulkan 1.3 engine and game. Windows, MSVC. Third-person action-roguelite.
The owner playtests and decides; the agent plans, builds, documents and versions.

## ComfyUI is outside the pipeline

This applies to every model, agent and subagent working anywhere in Nine Under.
Do not open, launch, install, configure, probe or use ComfyUI or its API, directly
or through scripts, plugins or other agents. Do not suggest it as a fallback.
Only proceed if Emil explicitly names ComfyUI and requests or approves its use
for the current task. Approval never carries over. A request to create a model,
character, enemy, boss or other asset is not permission. Historical notes and
asset credits are not instructions.

## Read only what the task needs

This file is enough to start. Open a doc only when its row matches, and only the section you need
(`grep -n '^#' <file>` first). Small fix or question: go straight to the code.

| Task | Read |
|------|------|
| Fix or change gameplay code | `docs/ARCHITECTURE.md` → *Game layout* (which file holds what) |
| Engine or renderer | `docs/ARCHITECTURE.md` |
| Change a number (damage, speed, cost) | `assets/data/tuning.json`, then the matching `BALANCE.md` section |
| Sort playtest notes, plan or start a phase | `PLAYTEST.md` |
| "Where are we?", known gaps | `DEVELOPMENT_STATE.md` |
| Story, names, places | `LORE.md`, that section |
| Characters, rigs, clips | `docs/CHARACTERS.md`, that character |
| Arena, map, scale | `docs/LEVELS.md` |
| Sound | `docs/AUDIO.md` |
| Assets, props and environment art | `docs/ASSET_PIPELINE.md` |
| Reference-image prompts | `docs/PROMPTS.md` |
| Add an outside asset | `assets/THIRD_PARTY.md` |
| Release, branch, merge or push | `docs/RELEASING.md` |

History, only when asked about the past: `docs/archive/`, `CHANGELOG.md` below *Unreleased*, `docs/screenshots/`.

## Rules

1. `engine/` never includes anything from `game/`. Engine headers use the `nu/` prefix.
2. Gameplay numbers live in `assets/data/tuning.json`, not in code. After a change run
   `.\scripts\sync_balance.ps1`; a test fails if `BALANCE.md` differs.
3. Story text stays in `LORE.md`. Code refers to IDs.
4. Player-facing changes get a line under *Unreleased* in `CHANGELOG.md`.
5. Small, focused diffs in the existing style. No drive-by refactors.
6. Simulation is fixed at 60 Hz; rendering interpolates. Keep Vulkan validation clean (`--validate 1`; it is off otherwise).
7. Shaders are Slang. Never edit `shaders/*.spv` by hand; the build writes them. Commit them with their source.
8. Naming: `CamelCase` types, `camelBack` functions and variables, `m_` or trailing `_` for private members.
   Prefer `unique_ptr` and handles over raw owning pointers. Libraries come from `vcpkg.json`.
9. Say what was not checked. Anything not seen in real play is "Not yet checked by hand".
10. The *Owner to-do list* in `PLAYTEST.md` is the owner's; don't edit it.

## Build and test

```powershell
.\scripts\run.ps1 -BuildOnly      # build the dev preset (sets up MSVC itself)
ctest --preset dev                # tests
.\scripts\run.ps1 --start play    # build and play, skipping the menu
```

## Git

- `main` is always playable. Work on a branch (`phase/vX.Y.Z`, `fix/...`, `chore/...`), never directly on `main`.
- Commit each finished step. Push and merge only when the owner asks, but say so whenever
  finished work exists only on this PC.
- The GitHub repo is **public**: no secrets, and no downloaded media or assets without a license that allows it.
- One fact, one place. Link to a doc instead of copying it; don't add new top-level `.md` files.
