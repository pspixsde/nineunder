# Versions, branches and releases

The owner playtests; the agent labels and documents versions.

## Version numbers

`0.MINOR.PATCH` until the itch.io demo, which is `1.0.0`.

- **MINOR** = one phase of the `PLAYTEST.md` roadmap, shipped whole. Never for part of a phase.
- **PATCH** = fixes and tuning found while playtesting that version. No new systems or content.
- The number lives in `project(NineUnder VERSION x.y.z)` in `CMakeLists.txt`. The game logs it and shows
  it on the main menu, so every playtest note names an exact build.

### Retrospective milestones

The Arena I work after v0.15.0 was grouped by theme in one versioning pass. Versions v0.16.0
through v0.19.0 are changelog milestones only. Use v0.20.0 for the combined build. Do not
create backdated tags for those milestones.

The same was done for the work after v0.20.1: v0.21.0 through v0.24.0 are changelog milestones only, and
v0.25.0 is the combined build. The normal phase rules apply from v0.26.0 onward.

## Branches

| Branch | Use |
|--------|-----|
| `main` | Always builds, passes its tests and can be played. Same on this PC and on GitHub |
| `phase/vX.Y.Z` | One roadmap phase |
| `fix/<what>` | A patch or a single fix |
| `chore/<what>` | Docs, tooling, cleanup |

1. Branch from an up-to-date `main`. Commit each finished step, with a message that says what changed.
2. Unfinished phases may be merged too, once the build is playable. Their notes stay under *Unreleased*
   and the version does not change.
3. When the owner says to land it: build and tests pass, then fast-forward `main` to the branch, push
   `main`, check the CI run, and delete the branch.
4. Start the next branch from the new `main`. Don't stack phase branches on each other.

Push only when the owner asks. If finished work is not on GitHub, say so at the end of the session.
Never rewrite pushed history.

## Patch checklist

- Run `.\scripts\run.ps1 -BuildOnly` and `ctest --preset dev`. Repeat with
  `.\scripts\run.ps1 -BuildOnly -Preset release` and `ctest --test-dir build/release`.
- For removed or renamed assets, test a fresh runtime folder. Incremental staging can
  leave old files behind. Check the game log for the version and missing assets.
- Verify relative Markdown links and check that the README still points to the active guides.
- Record the patch under the current phase in `PLAYTEST.md`. Keep open checks from the previous
  build visible and leave the owner's list unchanged.

## Shipping a version

When the build and `nu_tests` pass and the phase's "Done when" is met:

1. `CHANGELOG.md`: rename `[Unreleased]` to `## [x.y.z] — YYYY-MM-DD — "<codename>"` and start a new empty
   `[Unreleased]` above it.
2. `CMakeLists.txt`: bump `VERSION`.
3. `DEVELOPMENT_STATE.md`: version, codename, date, *What works today*, and a row in *Version history*.
4. `PLAYTEST.md`: mark the phase ✅, add a *Session log* entry (what changed, what is not yet checked by hand)
   and write *Next session*. Move finished phases and logs older than the previous version to `docs/archive/`,
   unchanged.
5. Commit as `Release vx.y.z: <codename>` and tag it `vx.y.z`. The tag is pushed together with `main`.
