# Playtest Notes — Nine Under

Owner's workspace for what needs fixing, changing or adding, and the agent's plan for it.
The owner plays and writes; the agent sorts, plans, builds and labels versions
(rules: `docs/RELEASING.md`).

**How this file works**

1. **Inbox** — dump anything, in any form. Give each note the next free number (#25, #26 …)
   so it can be referred to forever.
2. The agent sorts every Inbox note into a phase of the **Roadmap** (or *Parked*), adds
   notes where it disagrees or sees a dependency, and moves the raw text to *Raw notes*.
3. The owner reviews a phase, edits it, and ticks **Approved**. Only approved phases get
   built. One phase = one minor version.
4. When a phase ships, the agent marks it ✅, logs it under *Session log*, and writes the
   *Next session* line. Older phases and logs move to `docs/archive/`.

Status: ⬜ not started · 🔄 in progress · ✅ shipped · ⏸ parked.
Size (agent work, not your time): **S** an evening · **M** a few sessions · **L** a big
phase · **XL** split before starting.

---

## Next session

> One line: the first thing to do when you sit down next time.

- On the branch `phase/v0.16.0` (still labelled `v0.15.0`): start a new run and watch Scoriath get up, then fight through the gate and walk to the ink fall. Listen to the fall as you get closer. Write what still looks wrong in the Inbox, by name.
- Then say whether Arena I counts as finished. The `v0.15.0` creature checks below are still open.

---

## Inbox

> Write new notes here, numbered from **#26**.

-

---

## North star

- **Goal:** a small, shippable demo: one character (the fire kit), 3 arenas, 2–3 enemy types + a boss, a ~15–20 min run.
- **Order:** fun in graybox → a look that's cheap to make (low-poly + fog/emissive/bloom, CC0 bases) → short complete run → itch.io demo.
- **Pace:** 5–15 h/week; one version ≈ 2–3 weeks, one outcome, ≤6 items.
- **Every session ends playable**, with a "next time" line in `PLAYTEST.md`.
- **Later, after the demo:** Undead Hunter (character #2), items/inventory, more arenas.

---

## Owner to-do list

> Owner workspace. Agents do not add to or edit this list. Bigger ideas go here; playtest notes go in the Inbox.

- overall aim of the MVP - have 3 playable characters, each with their own abilities and skill trees
- add an inventory with 9 items 3 of which are active, items will randomly drop from killed enemies
- each character, location, enemy, interaction requires a section in lore md. Another important requirement is to make the  lore of the characters connected so that they don't feel like disconnected stories
- handle 3d models that are heavy even after decimating - file size. could be textures

---

## Roadmap

| Version | Phase | Notes covered | Size | Status | Approved |
|---------|-------|---------------|------|--------|----------|
| `v0.7.0` | Scoriath on the shore *(cut today)* | — | — | ✅ | — |
| `v0.7.1` | First-impression fixes | #1 #3 #4 #6 #8 #11 #15 (font, credits) #20, PROMPTS.md (#7) | M | ✅ | [x] |
| `v0.8.0` | Foundations + controls | #15 (controls), prep for #5 #7 #22 #24 | L | ✅ | [x] |
| `v0.9.0` | A bigger world with high ground | #2, #5a | L | ✅ | [x] |
| `v0.10.0` | Enemies that think | #5b, #7 | L | ✅ | [x] |
| `v0.11.0` | Kit and numbers | #13, #16a, #24 | M–L | ✅ | [x] |
| `v0.12.0` | Progression | #17, #18, #19 | L | ✅ | [x] |
| `v0.13.0` | Scoriath, reforged | #10 | L | ✅ | [x] |
| `v0.13.1` | Scoriath from the mold *(patch)* | #10 (model not good enough) | M | ✅ | [x] |
| `v0.14.0` | Scoriath's hands | #9, #12, #16b | M–L | ✅ | [x] |
| `v0.15.0` | Creatures of the Pit | Imp + Hellhound models (#7) | L | ✅ | [ ] |
| `v0.16.0` | Arena I, finished | #25 | L | 🔄 | [ ] |
| `v0.17.0` | Music and the gate | #14, #23 | M–L | ⬜ | [ ] |
| `v0.18.0` | Arena II | Q3 | L | ⬜ | [ ] |
| `v0.19.0` | Save and continue | #22 | M | ⬜ | [ ] |

Each phase ends playable. After each one: you play, write notes in the Inbox, and the
fixes go out as patch versions (`v0.8.1` …) before the next phase starts.

Phases up to `v0.15.0` in detail: [`docs/archive/PLAYTEST_v0.7-v0.14.md`](docs/archive/PLAYTEST_v0.7-v0.14.md).

### `v0.16.0` — Arena I, finished · L · 🔄

**Goal (#25):** finish what exists before new systems. The map comes first; you name what follows.

- **The map** 🔄 built, waiting for your playtest: the exit floor, missing colliders, models,
  materials and atmosphere. The layout is unchanged.
- **Scoriath** 🔄 rebuilt, waiting for your playtest: body, surface, fire, every animation, and the look of his
  lava and fireballs.
- **What else needs finishing:** yours to name.

**Done when:** you have walked Arena I from spawn to the ink fall and nothing on it looks like a
placeholder.

### `v0.17.0` — Music and the gate · M–L · ⬜

- **#14 — dynamic music:** a calm exploration layer and a combat layer that crossfade by
  combat state (enemies aggroed, wave active); a sting when the gate opens. Tracks must be
  free for commercial use (CC0 / CC-BY); no paid generation (Q5).
- **#23 — gate cutscene:** built early, on `fix/gate-cutscene` (session log, 2026-12-23): the gate opens; behind it the vale
  dissolves as he walks to the ink fall. Skippable. Open: your playtest.

### `v0.18.0` — Arena II · L · ⬜

- The arena behind the ink fall (`LORE.md` → Arena II — Obsession and Madness). Scope to
  be written once `v0.17` ships; it is where the gate cutscene and the arena autosave lead.

### `v0.19.0` — Save and continue · M · ⬜

- **#22:** Continue / New Run on the main menu. Saves on quit and when crossing to a new
  arena. Death deletes the save — no going back. One save slot.

### Parked (not scheduled)

- **A boss** (see *North star*).
- **Characters 2–3, inventory of 9 items** (see *Owner to-do list*) — after
  `1.0.0`; the MVP is Scoriath only (Q4).

---

## Open questions (owner)

None open. Answered 2026-12-14:

- **Q1 (#21):** drop it — no change.
- **Q2 (#2):** terrain pieces (terraces, ramps, stairs) placed in the editor; revisit later.
- **Q3:** yes — Arena II gets its own phase (now `v0.18.0`).
- **Q4:** Scoriath is the MVP focus; more characters after it.
- **Q5 (#14):** music free for commercial use; no ElevenLabs (too expensive).
- **Q6 (#7):** "better vision" = longer aggro range.
- **Q7 (#18):** level / XP / Nox reset every run.
- **Menu sounds (#4):** CC0 packs, layered. **Menu font (#15):** Cinzel labels, EB Garamond
  body.

---

## Raw notes

### Raw notes — #25, build v0.15.0 (owner, from chat, shortened)

- **#25:** Finalize what we have before music, the gate, Arena II and saves. Start with the Arena I
  map. The map looks good, but the level of detail doesn't: the structures on the ground, the variance,
  the models and the VFX all look like boilerplate. You can't go through the gate to Arena II because you
  fall through the ground there. Fix that and any similar places.

---

## Session log

### 2026-12-23 — Combined Arena I build (unreleased)

- Combined both enemies, Scoriath's fire and barrier, the gate scenes and the brazier move. Rebuilt the shaders.
  Sludge now splashes at the barrier on contact and stops shedding drops inside it.
- Both dev and release passed 95 tests. Scripted dev runs at 2560×1600 showed the barrier, opening gate
  and start of the vale walk. No Vulkan errors were logged. The bite used simulated damage.
- **Not yet checked by hand.** The individual playtest notes below still apply, especially Hellhound turns
  against a moving player, live shield impacts, sound, skipping and starting another run.

### 2026-12-23 — A new Imp and black sludge (toward `v0.16.0`, not released)

- **Your request:** a detailed Imp that fits the game, red-brown so it stands out, animated as well as Scoriath, and a spit
  that is clearly black sludge with dissolved entrails. What it does: `CHANGELOG.md`, *Unreleased*. How it is
  made: `docs/CHARACTERS.md`, *Imp*.
- **Checked by the agent** (scripted runs and still frames, not hands-on play):
  - `dev` build and all tests pass.
  - `check.py` on ten clips: in walk, run and retreat a planted foot moves less than 3 cm; no seams or jerks.
  - On the final build: rising from the ink, idle, wind-up, spit, walking off again (a frame every 0.03 s), knock-back into
    the next wind-up (every 0.05 s), being hit, burning, death and the corpse, the finisher up to the blow. No Vulkan
    or error messages in those runs.
  - On builds shortly before it: splash on Scoriath, splats on the ground, retreat, the finisher's slam. One run back then
    failed to load images because the PC was out of memory; it did not come back.
  - Speed, `dev` build, four Imps near the gate, two runs each, before → after: median frame 6.2 → 6.5 and 6.0 → 6.2 ms,
    GPU 5.9 → 6.0 and 5.1 → 5.8 ms, slowest 1 % of GPU frames 6.7 → 7.1 and 6.0 → 6.8 ms. Other programs were running.
- **Not yet checked by hand**
  - How the movement feels in live play: only still frames and measurements were seen.
  - Sludge running down a wall, and a whole wave spitting at once.
  - The new guard against spitting from behind a wall: the code was read, the case was not staged.
  - Whether the thinner yellow warning and the dimmer hit flash are still easy to catch in a fight.
  - The release build. The spit's sound is the old one.

### 2026-12-23 — The Hellhound, rebuilt (toward `v0.16.0`, not released)

- **Your request:** fierce, detailed, muscle red, clearly a made thing and not a dog; all its animations redone. What changed:
  `CHANGELOG.md`, *Unreleased*. How it is built: `docs/CHARACTERS.md`. One new number: `BALANCE.md`, its turn rate.
- **Checked by the agent:**
  - All tests pass, and so does its `check.py` on all 10 clips.
  - Scripted fights on wave 2, filmed from several sides: out of the ink, the gallop on flat ground and down stairs, wind-up, leap, bite,
    landing, turning back to him, burning and dying to his fireballs. No Vulkan errors.
  - Dev build, 2560x1600, two Hellhounds and three Imps: 7.1 ms a frame on average, 10.0 ms at the 99th percentile.
- **Not yet checked by hand**
  - The feel: whether it is still a threat now that it swings wide, and whether the wind-up reads early enough.
  - **Turning after a moving Scoriath.** In nearly all the footage he stands still. Circle one and dash past it: look for sliding feet, a lean the
    wrong way, flicker between animations, or a Hellhound that circles without ever attacking.
  - Staggering one with the Lava Wave, roaming before it sees him, and running up ramps.
  - Whether it hides as much as you want: Arena I is grey, so its red stands out there more than it blends in.
  - Its sounds are the old ones.

### 2026-12-23 — Scoriath smoulders, a new barrier (branch `fix/scoriath-fire`, not released)

- **Your notes:** he looked like a walking campfire, which also took the punch out of the ultimate; the ultimate's flames stood in
  front of the crosshair; the barrier needed a do-over. What changed: `CHANGELOG.md`, *Unreleased*. How: `docs/CHARACTERS.md`,
  *Surface*, and `docs/ARCHITECTURE.md`, `body_fire.cpp` and `barrier_fx.cpp`. The ultimate's activation is as it was.
- **The camera has not moved.** The barrier is clear round the crosshair: with it up, the picture there changes by about 0.5 of 255.
  Looked at from a steep, a normal and a flat angle.
- **Also fixed:** the barrier used to stay up over his body if he died inside it.
- **Checked by the agent** (scripted runs and still frames, not hands-on play): all tests pass, `dev` and `release` build, no Vulkan messages.
  The barrier going up, struck by an Imp's spit, on a ramp, running out, broken, with Barrier Nova, from the front, with the camera pushed close, during a run, a dash,
  a finisher, the ultimate and a death. His body fire at rest, running, firing, in Q, a reload, the ultimate and the intro.
- **Frame time:** only partly known, because ComfyUI kept the graphics card busy. In the same `release` build the barrier adds about
  0.6 ms to the transparent draws and the ultimate's flames almost nothing. Not compared with `main`.
- **Not yet checked by hand**
  - All of it in motion: whether the flares come too often or too seldom (by the numbers, something burns on him about a quarter
    of the time at rest), and how the barrier's rise and burn-away feel at full speed.
  - Aiming at a crowd through the barrier and during the ultimate.
  - A Hellhound's bite on the barrier: none came close enough in the scripted runs.
  - Whether the old barrier sounds still fit the new look.
  - A frame time comparison with `main` on a quiet PC.

### 2026-12-23 — The gate's two cutscenes and Sun-Glint Vale (branch `fix/gate-cutscene`, not released)

- **Your request (#23, ahead of `v0.17.0`):** a short cutscene when the gate opens; the vale behind it as a believable place, also
  through the windows and the bars; a second one as he walks out and it dissolves. What changed: `CHANGELOG.md`, *Unreleased*.
  How: `docs/LEVELS.md` → *Sun-Glint Vale*. No hints about where the gate is.
- **Added without being asked:** the title "Sun-Glint Vale" as he steps out, Vareth's line under "The gate opens", a walk
  clip for him, and two synthesized sounds. The arena's music now stops at the vale.
- **Checked by the agent** (scripted runs and still frames, not hands-on play): `dev` and `release` build, all tests; both
  cutscenes from start to end and skipped (by script, not with the real keys), also entering backwards or at an angle; the exit still finishes the arena; menu,
  map editor, closed gate. No Vulkan or error messages. `release` at 2560x1600: spawn 6.3 ms with the vale, 6.8 without;
  the vale cutscene 6–9 ms, 12–14 while it dissolves, slowest frame 18.
- **Not yet checked by hand**
  - The sounds: nobody has listened to them. Their loudness was only measured against the other files.
  - A full run with real fights up to the gate; the scene was started with the last enemies removed.
  - The real skip keys (Space, E, Enter, Esc), and a second run straight after a finished one. Only the code was read.
  - `export.py` without arguments since it was split up; only `export.py walk` was run.
  - Whether 18 s feels right the third time, and whether the skip key is noticed.

### 2026-12-23 — Everything on one branch (toward `v0.16.0`, not released)

- `phase/v0.16.0`, `fix/scoriath-abilities`, `fix/imp-finisher` and `chore/lore` are merged into `main`. The entries below still apply.
- **New where they met:** no finisher while the ultimate is cast. During one his ultimate's flames burn lower, and fire fades
  close to the camera; before that it filled the screen.
- **Checked by the agent:** `dev` and `release` build, all tests, `check.py` on all 19 clips, scripted finishers during the ultimate and its cast.
- **Not yet checked by hand:** a full run with all of it together.

### 2026-12-23 — Scoriath's fire: main attack, slide, ultimate (toward `v0.16.0`, not released)

- **Your notes:** the shots looked like discs of flame, the slide's scorch looked cheap, and the ultimate lacked
  drama. All three are redone. What changed: `CHANGELOG.md`, *Unreleased*. How: `docs/ARCHITECTURE.md`, `ability_fx.cpp`.
- **Numbers:** dash speed 26, duration 0.42 s, Long Stride +0.07 s; new `ultimate.windup` 0.5 s and `ultimate.brace` 1.15 s.
- **Checked by the agent:** all tests pass; scripted captures of shots, impacts, slides and the ultimate, also dashing
  out of its cast, being hit during it and dying in it. No validation errors. Release build, before → after, two runs:
  firing 4.2 → 4.3 and 4.3 → 4.4 ms on average, ultimate 4.4 → 5.0 and 4.5 → 5.0, 99 % of its frames under about 7 ms.
  Other copies of the game were running on the PC at times, so the slowest single frames say nothing.
- **Not yet checked by hand**
  - Aiming at a crowd while the ultimate burns: whether his own flames get in the way.
  - The longer slide near the shore, stairs and the pools; whether 9.5 m is too far.
  - Whether 1.15 s of standing still in the ultimate feels strong or slow.
  - The eruption's sound, which layers sounds the game already had.

### 2026-12-23 — Arena I and Scoriath, brought together (toward `v0.16.0`, not released)

What changed is in `CHANGELOG.md`, *Unreleased*; how the wall is built is in `docs/LEVELS.md`, *The gate wall*. The work
of `fix/arena-breakables` and `fix/scoriath-look` is now one branch, `phase/v0.16.0`.

- **Your notes on the map:** the ink fall looked like a blanket of straight lines, the wall like a backdrop with a
  straight line along the top, and outside the gate pictures hung in the air and walls disappeared. All reworked.
- **Your notes on Scoriath:** torn cloth, a get-up with weight, fire and embers without leaf shapes. Pyroclasm's last shot
  had only thin embers and a flash left. It now bursts into a ball of fire, the one flame that may cover the crosshair.
- **Checked by the agent** (scripted runs and still frames, not hands-on play):
  - `dev` build and all tests pass; no Vulkan or error messages in the captured runs.
  - A walk from the gate to the ink fall finishes the arena. Wave 2 fights with fireballs, Q, Shift, E and Space, and a death.
  - The wall from inside, outside and through the gate; the ink fall from far to close; the vale dissolving.
  - `--shotview`: shots hit the wall, the window bars and the gate as drawn, and go through the breaches.
  - `--probe`: one spot reported at (-33.5, -13.6), also before these changes. The ground ends a few centimetres short there, behind
    the invisible fence, where nobody can stand.
  - Frame time in the `release` build at 1600x900, `main` → this branch: spawn 4.0 → 4.7 ms, the wall 3.3 → 3.6,
    near the ink fall 2.7 → 3.1. Most of it is the wall, which has more stones and a modelled back. This branch alone, six
    seconds of close fight in wave 2 with every ability: 4.2 and 4.9 ms in two runs, 99 % of frames under about 6 ms, the slowest 14.5.
- **Not yet checked by hand**
  - How any of it feels in play: the get-up above all, then the reload on the run and the dash flames.
  - The sound of the ink fall. It was built and mixed, but nobody has listened to it in the game.
  - Whether breaking props gets in the way in a full fight, and whether the burst of Pyroclasm hides enemies for too long.
  - Whether Imps make use of the breaches; they were not tested near the wall.
- **Seen, not changed:** grass tufts on the causeway stop shots, with the sound of wood. A few thin bright lines remain on the ink fall.

### 2026-12-23 — A finisher on Imps (toward `v0.16.0`, not released)

- **Your request:** right click finishes a weak Imp and gives HP back. What it does: `CHANGELOG.md`, *Unreleased*. Numbers:
  `BALANCE.md`, *Finisher*. The two clips: `docs/CHARACTERS.md`. Sounds: `docs/AUDIO.md`.
- **Checked by the agent:**
  - All 90 tests pass, and so does `check.py` on all 19 of Scoriath's clips.
  - Scripted finishers from 0.4 to 3.5 m: on flat ground, up and down a ramp, on the pool's stairs, against a terrace wall,
    with a barrier up, during the ultimate, two in a row, and a whole wave. Dying before and after the blow. None down over a terrace edge.
    A click during Q's brace waits for it to end; an Imp with a fireball already on
    its way to it still dies once, at the blow.
  - A right click sent to the game window starts it. Vulkan validation is quiet.
  - Dev build, median GPU time of the transparent draws: 0.20 ms without a finisher, 0.24 ms with one.
- **Not yet checked by hand**
  - The feel in a real fight: whether 30 % HP, 3.6 m, 1.8 s and 15 % are the right trade when others shoot at him.
  - The four new sounds. They were measured, not heard.
  - Whether the camera's swing to his side is welcome or gets in the way when he is surrounded.
  - Finishing an Imp that is burning.
  - Finishing while several Imps and a Hellhound attack at once.
  - The button's label when it is bound to a key instead of the mouse.
- **Seen, not changed:** `hellhound_sounds_mix.py`, `lava_wave_mix.py` and `level_up_mix.py` give ffmpeg's `bandpass` a width without
  `t=h`, so it reads it as a Q factor and rings. The Hellhound's growl is mostly a 250 Hz and a 640 Hz tone because of it.

### 2026-12-22 — Leaky collision in Arena I (toward `v0.16.0`, not released)

- **Your notes:** shots flew through the arch's beam, a column piece floated, and most things outside the arena
  had no collision. All three are fixed. What changed: `CHANGELOG.md`, *Unreleased*. How: `docs/ARCHITECTURE.md`, *Physics*.
- **Map:** one change, the broken column on the east terrace is turned from 40° to 315°.
- **Checked by the agent:**
  - All 74 tests pass. A new one fails if any part of a prop in the arena hangs over a ledge; it found only that column.
  - Scripted shots land on the beam, a mooring post, a boulder and a ruin outside, the side of a ramp, a brazier's
    legs, the wall above and beside the gate, the far wall, and a terrace wall from arm's length.
  - What is drawn against what shots hit (`--shotview`), from twelve places. Nothing solid is missing.
  - The walk through the gate still finishes the arena. The ground probe finds no holes and no leaks.
  - Frame time is the same (3.0 ms, release build).
- **Not yet checked by hand**
  - A full fight: whether shots now catch on edges you expect them to clear, and whether Imps still find their shots.
  - Walking around the arch, broken walls, braziers and fallen drums, whose shapes are closer to the models now.
- **Seen, not changed:** the lava wave and the last-shot blast ignore columns and walls. Boulders and ruins
  outside the arena stop shots but not the camera.

### 2026-12-22 — Scoriath rebuilt: loose ends (toward `v0.16.0`, not released)

- **Reload.** The elbows no longer flip: his fists now rise in front of him, then slam. `check.py` has a new test
  for this and fails any clip whose arm comes close to a flip.
- **Crosshair.** His shoulder flames did cover it, in normal play and in the ultimate. They now fade out around it.
- **Rock.** His own fire bleached the basalt to beige in the ultimate. It stays darker now, though still browner than
  in the reference.
- **Imp and Hellhound.** The thin white outlines came from white gaps in their textures. The gaps are filled; the painted
  skin is unchanged. `creature_surface.py` does the same on the next full rebuild, which has not been run.
- **Banner and level-up message.** The shadow behind them no longer shows polygon edges.
- **Build.** Changed character models are now copied into the build every time. Before, the game could run an old one.
- **Vulkan errors in the terminal** (your note). Menu buttons that rebuild the arena deleted meshes the current frame was
  still using. Deleted meshes are now kept until no frame needs them. A scripted pass through play, retry, editor, nav overlay
  and back gave 75 errors before and none after. Not yet clicked through by hand.
- **Checked by the agent** (scripted runs and still frames, not hands-on play):
  - `dev` build, `nu_tests` and `check.py` on all 17 clips pass. No errors or validation messages in the captured runs.
  - Crosshair clear while standing, firing and in the ultimate, looking level, up and down.
  - Shots leave from the left and the right claw in turn. No visible jump between actions in the frames sampled.
  - Him against the reference sheet and video: body, veins, horns, spikes and heavy slams match in spirit.
  - Imp, Hellhound and spit up close; Molten Wake; the big last fireball of Pyroclasm in flight.
  - Frame rate at 2560x1600, one game running: 88–98 in wave 1, 75–95 in wave 2 with up to four enemies up.
  - New `reload`, `turn`, `stop`, `backing_off`, `waking` and `ultimate` pictures in `docs/screenshots/scoriath_reborn/`.
- **Not yet checked by hand**
  - How any of it feels on the keys, and a whole fight from spawn to exit.
  - Feet on stairs and slopes (there is no foot IK).
  - Pyroclasm's impact. Wave 3's frame rate since the rebuild.
  - `hit_heavy` is ready but nothing in the game plays it.
- **Seen, not changed:** the Imp is darker in the arena than in its pale reference. Its wind-up is a flat yellow tint and its
  spit a soft green ball. Up close, a thin soft edge light remains on Imps and hounds.

### 2026-12-22 — Scoriath rebuilt (toward `v0.16.0`, not released)

- **Your notes:** a clay figure with weak effects and textures; chopped or human-looking animations; dead wrists
  and fingers; an elastic torso. New references: `references/latest_reference_scoriath.jpeg` and
  `references/ref_video_rough.mp4`.
- **Body.** About 310 rigid rock plates over a molten core, from a new sculpt made on your PC with free tools.
- **Animation.** 17 new clips; none of the old human ones is left. New: backing off, a stop, turns on the spot and a second
  casting hand.
- **Effects.** Fire, embers and dripping melt on him; a lava material for his wave, dash trail, scorch marks and
  barrier rocks; streaks instead of cubes for shots and sparks.
- **Checked by the agent:**
  - `dev` build and all 59 test cases pass. No validation-layer messages in the captured runs.
  - `check.py` on all 17 clips: 99.6 % of the rock edges keep at least 94 % of their length, planted feet slide at most 4 cm,
    loops close, wrists turn 22 to 87 degrees and claws 13 to 57.
  - Frame sequences from the game for the run, stop, turn, backing off, running sideways while firing, fireballs, Q,
    Shift, E, reload, Space, a light hit, waking and death (`docs/screenshots/scoriath_reborn/`).
  - About 100 FPS at 2560x1600, two single readings of the on-screen counter during scripted moves.
- **Not yet checked by hand**
  - How any of it feels with a hand on the keys: everything above was scripted.
  - **Known flaw (fixed since, see the entry above):** raising his arms for the reload, the elbows flip (about 31 degrees in one tick, 0.35 s in; `clips.py`, `reload`).
  - Whether his shoulder flames get in the way of the crosshair, above all in the ultimate.
  - Fireballs leaving the claw that throws them, and the smoothed cuts between actions: measured or built, not looked at.
  - Him side by side with the reference sheet and video; the Imp, Hellhound and their spit up close.
  - `reload`, `turn`, `stop`, `backing_off` and `waking` in the screenshots predate the last flame colours.
  - `hit_heavy` is ready but nothing in the game plays it yet (same as before).
  - A whole fight: readability against enemies, frame rate with a full wave.
  - Feet on stairs and slopes (there is no foot IK).
  - Molten Wake and the last-shot fireball (Pyroclasm) with their new look.

### 2026-12-22 — Arena I, finished: the map (toward `v0.16.0`, not released)

- #25. **The exit.** The ground past the gate was drawn but had no collision. The causeway now has a floor,
  curbs and rock on both sides, and its end finishes the arena.
- #25. **Models and surfaces.** The wall, gate, columns, arches, ruins, terraces, stairs, basin, paving, boulders,
  braziers, cages, urns and bones are rebuilt with textured, chipped geometry. Nothing was downloaded:
  the textures and kit are generated by the scripts in `assets/source/env/`.
- #25. **Atmosphere.** Cloud sky, ground mist, flames and sparks, window light, puddles, the ink fall, the exit
  sigils and the ink rising when a wave spawns.
- **Unchanged:** `arena_i.json`, so every prop, pool and enemy is where it was.
- **Checked by the agent:**
  - `dev` build and all 59 test cases pass.
  - A collision probe over the arena: 69,479 samples, no holes, no leaks around the edge.
  - A scripted walk from the gate to the exit along the centre and 2 m to each side. All three finish the arena.
    A fourth walk crosses an ink pool: he steps over its rim and does not get stuck.
  - 24 camera views, with the Vulkan validation layer confirmed active and no errors in the logs. Before / after pairs are in
    `docs/screenshots/arena_i_art/`.
  - Frame rate at 2560x1600, single readings of the on-screen counter: 82–107 at spawn, the columns and the gate;
    67–107 on the exit path, with one reading of 56; 74 in wave 3 with five enemies up. The readings vary a
    lot between runs. The new art costs frame rate: the old spawn view showed about 120.
  - Editor: the live rebuild while dragging a terrain piece takes 50–70 ms, measured outside the editor.
- **Not yet checked by hand**
  - A full run in play, from spawn through three waves to the exit.
  - Frame rate over a whole fight, not single readings.
  - Enemies walking over the pool rims: they follow the ground, so their feet pass through the stone.
  - Whether enemies stand out against the more detailed ground, above all the grey Imps.
  - Whether the new colliders catch you or an enemy in a fight.
  - How dragging pieces feels in the map editor. Only still views of the editor were checked.
- **Seen, not changed:** the soft stain behind the banner titles shows faint polygon edges against the sky. It
  belongs to the HUD and was there before. (Fixed since.)

### 2026-12-19 — `v0.15.0` Creatures of the Pit

- #7. **The Imp** is sculpted from `references/imp.jpeg` in Blender scripts, as you chose. It is a gaunt, 1.8 m ashen
  body with black sludge at the mouth and belly, on the UAL rig with a jaw bone. Every clip is baked with a deep
  stoop. Its clips: idle, walk, run, a keyed spit wind-up and spit, hit, stagger, death and a rise from the ink.
- #7. **The Hellhound** is sculpted from `references/hellhound.jpeg`: charred hide with dim ember splits, a bone
  skull and red eyes. It has its own 37-joint quadruped rig with hand-keyed clips: idle, trot, gallop, growl, lunge,
  recover, hit, death and rise. In the last 30 % of the growl, when the lunge direction locks, it drops onto its
  hind legs and stiffens its tail. That is the dodge cue.
- **In game**, the AI drives the clips. Wind-up, lunge, recover, rise and stagger follow the AI's own timers, so the
  model never drifts from what the enemy is doing. Walking and running play at the speed the creature moves.
  The wind-up flash, hit flash and burn tint are kept. Dead enemies now fall, lie still for 1 s and sink over 0.8 s.
  Kills still count at once toward clearing the wave.
- **Spit from the mouth.** Imp spit and the AI's "do I have a shot" check both start at the animated jaw. Because of
  the stoop, that is about 0.95 m high, down from 1.25 m. Low cover blocks a little more spit, and Imps
  reposition for it.
- **Unchanged:** hit volumes, damage, speeds and the AI. The editor and the main menu show the models in their
  idle pose as map markers.
- **Checked by the agent:**
  - Export checks for both models: one skin, all clips present.
  - Contact sheets of every clip, and reference, face and scale-lineup renders.
  - Clean `dev` build with no new warnings. All 59 test cases pass. New tests cover clip choice from the AI timers,
    the corpse timer, both GLBs' clips, and the spit release matching the end of the wind-up.
  - A scripted wave-2 run: both models load, no warnings or validation errors. Imps hunch-run in, flare gold with arms
    spread in the wind-up, and hit him with spit (620 → 574). Hounds stalk in.
  - Stills are in `docs/screenshots/v0.15.0/`: `model_*`, `clips_*`, `combat_wave2`, `combat_closeup`.
- **Fixed while finishing:** a new test expected the spit release above 1.0 m, but the stooped Imp's mouth is at
  0.94 m. The point does follow the jaw in every clip; the test was wrong. The `CHANGELOG` line now gives the real
  height.
- The **Approved** box for `v0.15.0` is unticked. You asked me to finalise the version in chat; the box is yours.
- **Not yet checked by hand**
  - Whether a mixed wave reads at a glance in a real fight. This is the phase's "done when".
  - Whether each wind-up is readable early enough to dodge. In particular, the hound's "set" pose before the leap.
  - A hound's lunge, bite and landing in play. The scripted run did not reach a bite.
  - A death in play: the fall, the 1 s hold, the sink, and how corpses pile up in wave 3. These have only been seen
    in tests and contact sheets.
  - A Q stagger on each creature. The scripted waves fired before the enemies arrived.
  - Foot sliding at real speeds, and the Imp's grey against the stone while it moves.
  - The hound's ember brightness next to Scoriath.
  - Spit from 0.95 m: does low cover now feel unfair or stop Imps from firing.
  - Hit volumes against the new bodies. The Imp stoops well below its 1.8 m volume, so shots over its head can still
    hit. A hound's head and tail reach past its volume.
  - Whether the scripted-sculpt look convinces you. If it doesn't, the fallback is a Tripo-mold patch, as `v0.13.1`
    was.
