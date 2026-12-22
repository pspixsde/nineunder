# Playtest Notes — Nine Under

Owner's workspace for what needs fixing, changing or adding, and the agent's plan for it.
The owner plays and writes; the agent sorts, plans, builds and labels versions
(rules: `AGENTS.md` → *Versioning*).

**How this file works**

1. **Inbox** — dump anything, in any form. Give each note the next free number (#25, #26 …)
   so it can be referred to forever.
2. The agent sorts every Inbox note into a phase of the **Roadmap** (or *Parked*), adds
   notes where it disagrees or sees a dependency, and moves the raw text to *Raw notes*.
3. The owner reviews a phase, edits it, and ticks **Approved**. Only approved phases get
   built. One phase = one minor version.
4. When a phase ships, the agent marks it ✅, logs it under *Session log*, and writes the
   *Next session* line.

Status: ⬜ not started · 🔄 in progress · ✅ shipped · ⏸ parked.
Size (agent work, not your time): **S** an evening · **M** a few sessions · **L** a big
phase · **XL** split before starting.

---

## Next session

> One line: the first thing to do when you sit down next time.

- Play a run as the new Scoriath and note any move that still looks wrong, by name (run, stop, turn, backing off, fireball, Q, Shift, E, reload, Space, hit, death, waking).
- Walk Arena I from spawn through the gate to the ink fall (current build, still labelled `v0.15.0`). Write what still looks unfinished in the Inbox, then say what to finish next. The `v0.15.0` creature checks below are still open.

---

## Inbox

> Write new notes here, numbered from **#26**.

-

---

## Agent notes — what has to come first, and why

These are things in the code today that would make several of your notes expensive or
force rework if we went at them in the order they were written.

1. **One 2,300-line file runs the whole game.** `game/src/game_app.cpp` holds the player,
   the Imp, projectiles, abilities, the skill tree, menus and the editor. The Imp is
   hard-coded (`ImpEnemy`, `damageImp`, `updateImpAi`). Adding the Hellhound (#7) or smarter
   AI (#5) now means copy-pasting the Imp. → Split the file and turn "Imp" into a general
   enemy with a type table **before** any new enemy (phase `v0.8`).
2. **The world assumes flat ground at height 0.** Enemies, the editor and spawn points all
   pin to y = 0 (the spawn is at y = 2, which is likely why Scoriath drops from the sky,
   #1). Elevation (#2) touches all of that, and AI that moves around cover (#5) has to know
   the terrain. → **Map shape first, then AI.** Doing AI on the flat map and adding hills
   afterwards means writing the AI twice.
3. **Abilities must be settled before skills and animations.** Major skills (#17) change
   how abilities work, and animations (#9, #12, #16) are timed to them. Q today is a
   3 m melee cone; your #16 makes it a forward lava wave, a different ability. → Rework Q
   and Shift as mechanics first (graybox VFX), then build skills on them, then animate.
4. **The numbers come before XP.** How much XP an enemy gives depends on how long it takes
   to kill; that is the stat pass (#24). → #24 before #18. The numbers live as constants
   in code today; they should move to one data file that hot-reloads, so balancing is
   quick and `BALANCE.md` cannot drift from the game.
5. **The body comes before its animations.** #10 changes Scoriath's proportions and rig, and
   every clip is retargeted onto it. → Model first, then reload / shield / Q animations,
   all in one art phase, so nothing is animated twice.
6. **Nothing is saved yet, not even settings.** Fullscreen (#3) and key bindings (#15) are
   useless if they reset every launch. → Settings file in `v0.7.1`; one `RunState` struct
   (arena, wave, HP, level, XP, Nox, skills) from `v0.8` on, so Save/Continue (#22) is
   mostly writing that struct to disk.
7. **There is no Arena II.** The gate cutscene (#23) ends at the ink fall, and autosave
   (#22) triggers "when crossing to a new arena". Both work better once there is somewhere
   to cross to. I've put them late and flagged Arena II as an open question.
8. **Unverified from last session:** a full 3-wave clear at the new scale, three death →
   retry cycles, the intro skip with real input. Folded into `v0.7.1`.

What I would **not** do early: the skill tree redesign (#17) before the abilities and
numbers exist, the character redesign (#10) before the Q / Shift / shield mechanics are
fixed, and save/load (#22) while a run is one arena long.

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

### `v0.7.1` — First-impression fixes · M · ✅ shipped 2026-12-14

**Goal:** the first five minutes stop feeling broken. Small, independent fixes.

- **#1 / #6 — wake on the ground.** Spawn snaps to the ground under the spawn point instead
  of dropping from 2 m; the spawn point sits on a flat, solid slab (no sinking into the
  paving). The editor puts the spawn marker on the surface.
- **#11 — intro skip.** Space reliably skips; the key that skipped is swallowed, and all
  ability input is ignored for ~0.5 s after the intro ends, so the ult can't fire by
  accident. (The general fix — an input action map — is in `v0.8`.)
- **#20 — aim.** Fireballs land exactly on what the crosshair covers, at every distance
  (the shot leaves the shoulder, so it must aim at the point the camera ray hits).
- **#8 — fireball speed** 28 → ~36 m/s (tunable).
- **#3 — fullscreen** option (borderless fullscreen / windowed) in Settings → General.
- **Settings are saved** (`settings.ini` in `%APPDATA%\NineUnder`): volumes, sensitivity, GUI
  scale, fullscreen.
- **#4 — menu sound:** new hover / click / back sounds in the game's register (stone,
  ember, low metal) instead of the muted click. CC0 sources, layered.
- **#15 (font, credits) — settings text:** labels in Cinzel, longer text in EB Garamond, Credits text wraps instead of
  clipping.
- **Version on the main menu** (bottom corner) so every note names its build.
- **`docs/PROMPTS.md`** (part of #7): image prompts for Imp and Hellhound reference images,
  split into *Pending* and *Generated & used*. Early, so you have the images by the time
  the models are needed. I'll add Scoriath's redesign prompt to it too.
- **Hand checks:** 3-wave clear, 3× death → retry, intro skip.

**Done when:** New Run → Scoriath wakes on solid ground;
skipping can't trigger the ult; shots hit the crosshair; settings survive a restart.

### `v0.8.0` — Foundations + controls · L · ✅ shipped 2026-12-14

**Goal:** the game plays the same, but the code is ready for the big phases. Plus one
thing you can see: rebindable controls.

- Split `game_app.cpp` into player, combat / projectiles, enemies, abilities, skill tree
  and menus files. No behaviour changes.
- **General enemy:** one `Enemy` with an *archetype* (stats, speeds, ranges, attack, model).
  The Imp becomes the first archetype.
- **Tuning data file:** all player, ability and enemy numbers in one
  `assets/data/tuning.json`, hot-reloaded in `dev`. `BALANCE.md` reads its *Current* column
  from it.
- **Input actions:** abilities read named actions (Fire, Q, Dash …) instead of raw keys.
- **#15 (controls) — rebind controls** in Settings → Controls, saved; conflicts are flagged.
- **`RunState`:** one struct for everything a run carries (arena, wave, HP, Nox, skills),
  reset on death.

**Done when:** a playthrough feels identical to `v0.7.1`; keys can be rebound and stay
rebound; editing `tuning.json` in `dev` changes the game without a rebuild.

### `v0.9.0` — A bigger world with high ground · L · ✅ shipped 2026-12-14

**Goal:** Arena I is larger and has height, and its structures are solid.

- **#2 — bigger Arena I with elevation:** about 1.5–2× the area, with raised terraces,
  ramps, broken stairs, a high ledge or two overlooking the courtyard, and a sunken part.
  See open question Q2 for how terrain is built.
- Map editor can place and move terrain pieces; the map file format gains heights.
- Enemies, waves, ink pools and props work on uneven ground.
- **#5a — projectiles hit the world:** fireballs and Imp spit collide with columns, walls,
  terrain and props. Impact: a burst of embers / ink, a scorch decal that fades, a short
  light flash and an impact sound by material (stone, wood, bone).
- A navigation grid is baked from the map (used by the AI in the next phase).

**Done when:** you can fight from high ground; hiding behind a column blocks Imp spit;
every impact is seen and heard.

### `v0.10.0` — Enemies that think · L · ✅ shipped 2026-12-14

**Goal:** cover is a real choice, and there are two enemy types that play differently.

- **#5b — AI uses line of sight.** An Imp that can't see you moves to a spot where it can
  (around cover, or up to high ground), and stops shooting into walls. Packs spread out
  instead of stacking.
- **#7 — Hellhound:** melee, faster than the Imp, longer aggro range (Q6),
  different HP / damage; lunge attack with a readable wind-up. Placeholder model until
  the reference images (from `docs/PROMPTS.md`) are modelled. Waves mix Imps and
  Hellhounds.
- Lore entry for the Hellhound in `LORE.md`.

**Done when:** standing behind cover makes Imps reposition; Hellhounds force you to move;
a mixed wave feels different from an Imp-only one.

### `v0.11.0` — Kit and numbers · M–L · ✅ shipped 2026-12-15

**Goal:** every ability is the final version of itself, and the numbers feel designed.

- **#16a — Q becomes a lava wave:** a forward wave of molten rock (two flows meeting in
  front of him) instead of the 3 m melee cone. Longer range and a wider hit so it's worth
  using. Graybox VFX for now; the full animation comes in `v0.13`.
- **#13 — Shift is a sprint-dash:** slower and readable, a short burst you can see and
  steer, not a blink. Keeps the scorch trail.
- **#24 — stat pass:** a proper stat model (base stats, damage per ability, enemy HP
  tiers, time-to-kill targets per enemy) instead of round placeholder numbers. Written up
  in `BALANCE.md` with the reasoning, applied through `tuning.json`.

**Done when:** each ability has a clear job; killing an Imp / Hellhound takes the
intended number of hits; `BALANCE.md` explains every number.

### `v0.12.0` — Progression · L · ✅ shipped 2026-12-15

**Goal:** killing things makes you stronger at a pace that feels right.

- **#18 — XP and levels:** enemies drop XP; levels give Nox. The curve is planned on paper
  first (target: a level every 1–2 waves early, slowing later) and shown in `BALANCE.md`.
  Pure Nox gets its real rule here. Level, XP and Nox reset every run (Q7).
- **#17 — new skill tree:** major and minor nodes, branching from the centre in 3–4
  directions, each branch with a theme (e.g. Fire damage, Molten body / HP, Ash speed,
  Barrier). Minors are small number bumps; majors change how an ability works and look
  bigger. A pannable, zoomable constellation view in the spirit of a passive tree (our own
  look, not a copy). I'll put the full node list in this file for your review before
  building it.
- **#19 — skill indicator:** the Skills button / key hint glows when you can afford a
  node, and more strongly when it's a major.

**Done when:** a full Arena I run ends with a few skills bought and at least one major
that changed how you play.

**Node list** (you approved it with the plan in chat; the data is
`assets/data/skill_tree.json`, the reasoning for each number is in `BALANCE.md` → *Skills*).
Four branches leave the centre: Pyre up, Magma right, Ash down, Ward left. Each branch has 2
minors, then forks: one side goes straight to major A, the other runs through 2 more minors
to major B. Four bridge minors link neighbouring branches. 28 nodes: 20 minors (1 Nox each)
and 8 majors (1 Pure Nox each). Minors never move a hits-to-kill breakpoint, even all at once.

| Branch | Node | Kind | Effect |
|---|---|---|---|
| Pyre | Hotter Coals | minor | Fireball damage +6 % |
| Pyre | Deep Clip | minor | Clip +1 (6 → 7) |
| Pyre | **Kindling** | major A | Every fireball sets its target burning, as ult shots do |
| Pyre | Quick Hands | minor | Reload −20 % (1.5 → 1.2 s) |
| Pyre | White Heat | minor | Fireball damage +6 % |
| Pyre | **Pyroclasm** | major B | The last fireball of each clip is a heavy shot: 2× damage and a 2.5 m burst |
| Magma | Stone Hide | minor | Max HP +8 % |
| Magma | Quick Flow | minor | Q cooldown −1 s (7 → 6) |
| Magma | **Molten Wake** | major A | The wave's path stays molten for 3 s: enemies in it burn and are slowed |
| Magma | Long Flow | minor | Q range +2 m (9 → 11) |
| Magma | Basalt Hide | minor | Max HP +8 % |
| Magma | **Twin Flow** | major B | Q holds 2 charges |
| Ash | Directional Dash | minor | The dash starts the way you move (from v0.10) |
| Ash | Short Breath | minor | Dash cooldown −0.75 s |
| Ash | **Momentum** | major A | +50 % move speed for 2 s after a dash (from v0.10) |
| Ash | Long Stride | minor | Dash +0.1 s (~1.5 m farther) |
| Ash | Lingering Ash | minor | Scorch trail +1 s (3 → 4) |
| Ash | **Cinder Rush** | major B | Dash through enemies: each takes a fireball's damage and is staggered 0.5 s |
| Ward | Barrier Reload | minor | The clip refills when the barrier ends (from v0.10) |
| Ward | Thick Ward | minor | Barrier absorbs +10 % of max HP (50 → 60 %) |
| Ward | **Barrier Nova** | major A | The barrier erupts when it ends: 2 D and knockback (from v0.10) |
| Ward | Quick Ward | minor | Barrier cooldown −2 s (16 → 14) |
| Ward | Long Ward | minor | Barrier +1 s (4 → 5) |
| Ward | **Returning Fire** | major B | Absorbed spit flies back at the Imp; a hound that bites the barrier burns and is staggered |
| Pyre–Magma | Searing Flow | bridge | Q damage +10 % (68 → 75) |
| Magma–Ash | Cinder Soles | bridge | Scorch DPS +25 % (12 → 15) |
| Ash–Ward | Restless Embers | bridge | Dash cooldown −0.5 s, barrier cooldown −1 s |
| Ward–Pyre | Kiln Breath | bridge | Ultimate cooldown −5 s (45 → 40) |

### `v0.13.0` — Scoriath, reforged · L · ✅ shipped 2026-12-15

**Goal:** he looks like a creature of rock and magma, not an athlete in a costume, and he
moves like something heavy.

The old XL phase is split in three (you chose *body first*, 2026-12-15): the body now, its
animations next (`v0.14.0`), the enemy models after (`v0.15.0`). Nothing is animated twice.

- **#10 — redesign** from `references/scoriath_SECOND_REFERENCE.jpeg`: top-heavy, wide
  shoulders, forearms thicker than the upper arms, huge clawed hands that reach the knees,
  the head low between the shoulders. Rock *is* the body: basalt slabs with lava in the
  seams, widest on the chest, forearms and knuckles. Same ram horns. Shards on shoulders,
  forearms, elbows, spine, knees and shins; lava drips from the forearms. Still 2.3 m.
  The image draws abs; the belly is slabs instead (the prompt's *Avoid* list).
- **Heavier movement:** slower turns, a lean when he starts, stops and turns, a longer
  stride, and footfalls you hear and feel (a heavier step sound, an ash puff, a light
  camera thump). Move speed, the dash and aim do not change.

**Done when:** side-by-side screenshots with `v0.12` show the change at a glance; he still
plays every existing clip without arms cutting through his body.

**Patch `v0.13.1` — Scoriath from the mold · ✅ shipped 2026-12-16.** You were not happy
with the v0.13.0 body and generated a mold (Tripo) from the reference. The patch keeps its
shape and rebuilds its surface and rig (`build_from_mold.py`); no new systems.

### `v0.14.0` — Scoriath's hands · M–L · ✅ shipped 2026-12-19

**Goal:** the three moves he does most read in a real fight.

- **#9 — reload:** both hands raised, a jolt through both arms, flame and lava bursting from
  the palms; new reload sound (no more revolver).
- **#12 — shield:** forearms crossed in front of the chest; the shield is a proper shape
  modelled on the ability icon, not a pill.
- **#16b — Q animation:** hands down to the ground, a swoosh forward, lava erupting under
  each hand and joining into the wave.

**Done when:** the three animations read in a real fight.

### `v0.15.0` — Creatures of the Pit · L · ✅ shipped 2026-12-19

**Goal:** the Imp and the Hellhound are real creatures, not a capsule and a box.

- **Imp** from `references/imp.jpeg`: humanoid, so it rides the same UAL rig and clips
  pipeline as Scoriath (walk, spit wind-up, spit, hit, death).
- **Hellhound** from `references/hellhound.jpeg`: a quadruped with its own rig and clips
  (run, growl, lunge, bite, recover, death).
- A general skinned-enemy animator driven by the AI's states (there is no skinned path for
  enemies yet).

**Done when:** a mixed wave reads at a glance; every wind-up is readable from the model.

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
- **#23 — gate cutscene:** the gate opens, the vale's mirage dissolves into bare ground, the
  camera follows the long path to the ink fall (as written in `LORE.md`). Skippable.

### `v0.18.0` — Arena II · L · ⬜

- The arena behind the ink fall (`LORE.md` → Arena II — Obsession and Madness). Scope to
  be written once `v0.17` ships; it is where the gate cutscene and the arena autosave lead.

### `v0.19.0` — Save and continue · M · ⬜

- **#22:** Continue / New Run on the main menu. Saves on quit and when crossing to a new
  arena. Death deletes the save — no going back. One save slot.

### Parked (not scheduled)

- **A boss** (north star in `FUTURE_CHANGES.md`).
- **Characters 2–3, inventory of 9 items** (owner To-Do in `FUTURE_CHANGES.md`) — after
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

### Raw notes — 2026-12-14, build v0.7.0 (owner, verbatim)

1. in the intro where the character wakes up, he seems to be dropping from the sky. he needs to wake up on the ground - not fall from sky to the ground
2. the map feels too small. we need to make it bigger. but I also think if we scale it up in size, it will feel a bit too flat so add some elevation, high ground, etc. to it
3. add the option to make the game full screen in the options
4. clicking on menu buttons make this muted sound - I don't like it. add a better sound that feels in line with the game's theme
5. make it so that obstacles in the game are not decoration only - make it so that projectiles don't go through them, but instead hit them. this needs to look good and also have a sound effect though - the projectile shouldn't just disappear into the structure. this also calls for better enemy AI because hiding behind an obstacle shouldn't just make them stand there and shoot at the character mindlessly - they should aim to go around or get a better sight on the character to hit him
6. ground looks good but make it so that character spawns on a more solid flat part of the ground so he doesn't sink into the tiles
7. add a new enemy type into the game - Hellhound. hellhounds are mellee enemies that are faster than imps and have a better vision. their stats should be different. for now use a placeholder for the model - but create a prompts.md file and describe what prompt I should use to generate a reference image of both Imp and Hellhound for you to later model them in Blender. we will use that md file in all future modelling so break it down into 2 parts - first one is what is pending, second what has already been generated and used.
8. main character's projectile speed seems too slow - increase it a bit
9. reload animation is off - what should be happening is that the character raises both of his hands and feels kind of an impact in both hands. while he does that flame and lava come out of his hands. reload sound is way off as well - it sounds like a revolver reloading
10. the character design definitely looks better now but it is still off - he looks like an athelete dressed in a demon costume. one way to fix this is to add more rocky and lava structures to his body and make is movements heavier. I want you to invest more time and effort into this so we don't have to redo this again.
11. pressing space to skip the animation in the beginning doesn't seem to be working and sometimes it is easy to spam it and use ulti right away - fix that.
12. shield animation should look like the character is crossing his forearms in front of his chess. also the shield is currently a pill on top of the character - polish this and make it proper. you can use the ability icon as reference to what it roughly needs to look like
13. shift ability is super fast and hard to notice - it almost feels like teleporting. slow it down a bit and make it feel like an actual shift/sprint in a direction.
14. we need to add music to the game - perhaps music that will change dynamically depending on whether you are in a combat or not
15. we need to add the ability to change controls into the settings. also settings text font (especially in the credits) doesn't seem to match the game's vibe. another thing is that in the the credits tab the text seems to get clipped on the right side - make it wrap instead (or whatever is recommended for a better look)
16. We need to add a proper Q ability animation. the idea is that scoriath points his hands to the ground and quickly swooshes them forward together. as he does that, the ground under his each hand erupts with lava and scorched ground and intersects as two raising flows in front of him forming this big wave of melting rock in front him. also adjust the range/radius of this ability - right now it is not effective at all and doesn't feel usable.
17. we need a complete redo and reformat of skills/skill tree. I want skills to be reformatted (visually and structurally): 2 kinds of skills - major and minor. major skills are bigger and you can feel by the looks that they are more important and affect the gameplay more. visually we need the skill tree to look better - think of something similar to Path of Exile (obviously we don't have so many skills and probably never will but the point stands). major skills need to bring improve in a major way - not just a number bump. however minor skills are exactly that minor bump. we need the skills to branch from the origin in more than 2 directions and same branch skills need to relate to each other in some way - can be hp, dmg, speed, etc. I'll let you decide how exactly - will review once done.
18. Let's add a level feature to the game so that when we kill enemies we gain xp that increases our level and leveling up gives us noxes (not enemies). this level, nox, xp drop from enemies system need to be balanced though - it shouldn't feel like we are not progressing at all or that we are progressing way too fast.
19. add some kind of an indicator to the skills button so that the player remembers to power them up when he has enough nox. and make the indicator even more prominent when a major skill can be powered up.
20. projectile direction doesn't seem to be entirely aligned with the crosshair
21. when starting the game with ".\scripts\run.ps1 --start play" and generally any start - make it start in the main menu
22. add ability to save the game and continue from where the player saved or start a new game - standard gamedev stuff. but make sure that if the player dies, they can't go back or play from the previous save. in Nine Under, death is always the end of the session. saving and coming back is mainly for when the player wants to leave and come back later or closes the game mid runthrough. add auto save when player crosses to a new arena.
23. add a cutscene for when the gate opens and we see how deceptive heavenly illusion dissipates and we see what really behind the gate - a long pathway to the waterfall of ink reaching which takes us to the next arena.
24. damage, hp and stat structuring feels like boilerplate numbers rather than something you would see in a real game - let's go over all of them and adjust to bring the right balance to the game.

---

## Session log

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

### 2026-12-19 — `v0.14.0` Scoriath's hands

- #9. Both hands rise, recoil together and throw flame and molten droplets. Separate pressure,
  impact and finish cues replace the metallic reload. The ultimate uses a shorter pressure cue.
- #12. E crosses the forearms and raises a spherical barrier of lava currents and basalt shards.
  The shield protects immediately, flares on impact and either scatters or cools as it ends.
- #16b. Q spends a charge and fixes aim on press. Nine simulation ticks later (0.15 s) it
  launches from the current position. The two eruptions stay on the ground as he moves away.
- Checked by the agent in the dev build. Blender exported 12 clips, one skin, 25,993 triangles
  and a height of 2.30 m. All 55 test cases passed. Scripted Arena I fights with live Imps
  covered reload, incoming spit, E, Q, movement, dash, Twin Flow and the ultimate. Reviewed
  a 68-damage Q hit and two releases from Q presses five ticks apart. See
  the new poses and combat frames in `docs/screenshots/v0.14.0/`. No Vulkan validation errors
  appeared in the captures. All four reload files decoded without clipping.
- **Not yet checked by hand**
  - Hold fire while moving. Check both reload speeds, sound balance and the timing of the jolt.
  - Raise E while surrounded. Check sight lines, the crossed wrists and the difference between
    a shield broken by damage and one that times out.
  - Sweep Q through a charging Hellhound, then try it on stairs and ramps. Check the delay,
    the two streams, and how the move feels with two quick Twin Flow casts.
  - The earlier Tripo license question for the body is still open.

### 2026-12-16 — `v0.13.1` Cast from the mold

- #10: **the body from your mold** (`drafts/d754cda6-….glb`, copied to
  `assets/source/character/chr_scoriath/mold/`; the draft itself is left where it was). What
  was wrong with it as it came: 435k triangles, 1 m tall, no rig, glossy plastic look, a
  muddy red-brown atlas with grey blotches, lava painted only on the chest, a blurry face.
  What `build_from_mold.py` does with it:
  - keeps the shape (the silhouette was the good part), scales it to 2.3 m
  - finds the grooves between its rock plates from the mesh itself and puts the lava there,
    only where he runs hot: sternum, forearms, knuckles, knees, an X across the back. The
    back and legs stay mostly dark, which is what the usual camera sees.
  - matte charcoal basalt from its colours (grey blotches and the painted chest blob gone),
    lighter worn rims on the plates, a fine stone grain in the normal map
  - the face: two white-hot scowling eye slits and a glowing mouth, placed on the sculpt
  - a 26k-triangle game mesh with clean UVs, baked at 2048²
  - the same UAL rig and 12 clips; the hands are sculpted claws, so they move as one piece.
    Weights are cleaned so a hanging hand never drags the thigh beside it.
- The run clip on this body covers 6.52 m/s (was 6.97); the animator's cadence follows it.
- Credits tab and `assets/THIRD_PARTY.md` name the Tripo source. **License to confirm:**
  free-plan Tripo outputs are public and need attribution; paid plans keep them private and
  commercial. Tell me which plan made it.
- Checked by the agent: export check (1 skin, 26.0k tris, 2.30 m, all 12 clips, no
  unweighted vertices); contact sheets of every clip and larger renders of idle, run, slash,
  barrier, cast, reload (no tearing or limbs through the body found); clean build; 53 test
  cases pass; a scripted run (idle, walk, lava wave, ult) on the new body.
  Screenshots in `docs/screenshots/v0.13.1/`: `compare_idle` (v0.13.0 | v0.13.1 at spawn),
  `model` (front, three-quarter, back, face), `ingame_walk_q_ult`.
- **Not yet checked by hand:**
  - whether he now looks good to you, in a real fight and up close in the intro
  - the rigid claw hands in cast, slash, barrier and reload: do the fingers look frozen
  - clipping in motion at full size, especially the shoulder spikes in slash and the hands
    against the thighs in the run
  - the face in the intro camera: are the eyes and mouth readable, too bright or too small
  - the death and wake clips on this body in the game (seen only on contact sheets)
  - the run cadence: do the feet still match the ground at the new 6.52 m/s clip speed

### 2026-12-15 — `v0.13.0` Scoriath, reforged

- **Split first.** The old XL phase is three now (you chose *body first*): `v0.13.0` the body,
  `v0.14.0` his reload / shield / Q animations (#9, #12, #16b), `v0.15.0` the Imp and
  Hellhound models from your new reference images. Music, Arena II and Save moved to
  `v0.16`–`v0.18`.
- #10: **the new body**, built from `references/scoriath_SECOND_REFERENCE.jpeg` through the
  same Blender scripts. Still 2.3 m and the same rig, so every clip still plays. Top-heavy:
  shoulders ~25 % wider, the head low and forward between the traps, longer arms, forearms
  thicker than the upper arms, hands 1.6× (they hang near the knees), thick legs. Big basalt
  slabs (12.5 cm, were 8.5) with wider lava seams; the glow is hottest on the sternum,
  forearms and knuckles, the whole upper body runs hot, an X across the back, legs cooler.
  Bigger shoulder spikes, forearm blades, elbow spurs, knee / shin / calf shards, a spine
  ridge, lava drips under the forearms. The image draws abs; the belly is slabs instead (the
  prompt's *Avoid* list). Arms spread 11° (was 7°) to clear the bigger body.
- #10: **heavier movement.** His body turns toward the aim more slowly (rate 10 → 6; the aim
  itself is unchanged). The chest leans into his acceleration: forward as he sets off, back
  as he stops, into turns (up to ~11°). Each step: a new heavy step sound (mixed from
  sounds already in the game, `footstep_heavy_mix.py`), an ash puff at the planted foot and a
  deeper camera dip (both in `tuning.json` → `feel`).
- Checked by the agent: export check (1 skin, 22.6k tris, 2.30 m, all 12 clips); contact
  sheets of every clip on the new body (no arm through the torso found at review size);
  clean build (only the old map save/load warnings); 53 test cases pass. Scripted runs with
  the new `--autoability walk / walkturn / shot` (`docs/screenshots/v0.13.0/`):
  - side by side with `v0.12` at the same moments: idle, run, barrier, lava wave, ult
    (`compare_*`); front and back of both models (`compare_model`)
  - the lean: forward 0.2 s after setting off, back 0.15 s after stopping, a roll into a
    curving walk
  - the intro wake-up and the idle on the new body
- **Not done on purpose:** a longer, slower stride. The run is the UAL jog; playing it slower
  than his ground speed would make his feet slide (there is no foot IK).
- **Known, left for `v0.14`:** his wider arms reach out of the barrier's pill shell (the real
  shield is #12); reload is still the old "Consume" clip and sound (#9).
- The **Approved** box for `v0.13.0` is unticked: you said go ahead in chat; the box is yours.
- **Not yet checked by hand:**
  - whether he reads as rock and magma in a real fight, from the usual camera (the phase's
    "done when")
  - the slower turn with a real mouse: does the body lag the aim too much when you flick
  - the heavy step sound: I could not listen to it; its level in the mix (bank volume 0.16)
    and whether it gets tiring over a long fight
  - the camera dip per step (0.35°): noticeable or seasick
  - clipping in motion at full size (the contact sheets are small), and the lava drips swinging
    with the arms

### 2026-12-15 — `v0.12.0` Progression

- #18: **XP and levels.** Kills give XP, levels give Nox. Imp 10 XP, Hellhound 15 (2.5 per
  fireball it takes). XP to the next level: 40, then +10 a level. Each level pays 2 Nox;
  every 3rd level also 1 Pure Nox (the real rule). Arena I is 150 XP: level 2 at the end
  of wave 1, 3 at the end of wave 2, 4 at the end of wave 3, so a run buys 6 minors and 1
  major, and wave 3 is played with the major. Level, XP and Nox reset every run. XP bar
  with "LV n" under the HP bar; a level-up toast at the bottom centre, an ember burst and a
  new sound (mixed from sounds already in the game, `level_up_mix.py`). Paper curve and
  tables: `BALANCE.md` → *Progression*.
- #17: **the new skill tree** (node list above, in `v0.12.0`). 28 nodes in four branches
  plus four bridges; minors 1 Nox, majors 1 Pure Nox; buy a node linked to one you own. Six
  new majors: Kindling, Pyroclasm, Molten Wake, Twin Flow, Cinder Rush, Returning Fire; the
  four v0.10 skills are nodes now. The tree is data (`assets/data/skill_tree.json`,
  hot-reloaded); descriptions fill in the live numbers and the tooltip shows each number
  before → after. Full-screen constellation: drag to pan, wheel to zoom toward the cursor,
  Home or double-click to recentre. Every minor's number is explained in `BALANCE.md` →
  *Skills*.
- #19: **skill indicator.** The SKILLS hint glows ember with "+n" when a minor is in reach,
  and gold with a pulse, a ring and "MAJOR" when a major is.
- Checked by the agent: clean build (only the old map save/load warnings), 53 test cases
  pass (new: the XP curve and rewards, "Arena I pace" from the shipped map and tuning, the
  shipped tree's shape and links, effect math, unlock rules, descriptions fill in, and
  **every minor at once keeps Imp = 4 and Hellhound = 6 fireballs**). Scripted runs
  (`docs/screenshots/v0.12.0/`):
  - `--level 3`: toast "+4 Nox, +1 Pure Nox", XP bar, LV 3 (`level_up_toast`); a kill logs
    +10 XP (`xp_kill`)
  - the tree at the default view, with a pinned major tooltip, zoomed and panned with
    minor names (`skill_tree`, `skill_tooltip_major`, `skill_zoomed`)
  - Kindling: an Imp died to 3 fireballs plus burn ticks
  - Pyroclasm: the last shot of each clip was heavy and burst on impact
  - Twin Flow: two waves 0.4 s apart ("1 of 2", "0 of 2" charges), pips over the Q slot
  - Molten Wake: an Imp hit by the wave kept burning in the path (`molten_wake`)
  - Cinder Rush: one dash went through both hounds, both attacks broken
  - Returning Fire: absorbed spit flew back at the Imp (34); a hound that bit the barrier
    was set burning and staggered (`returning_fire`)
  - SKILLS hint at level 2 (minor) and level 3 next to a major (`indicator_minor`,
    `indicator_major`)
  - `skill_tree.json` edited while running: reloaded live
- Fixed while checking: the tree first ran into the header (re-fitted between header and
  footer); molten ground was blown out to white (now deep red).
- The **Approved** box for `v0.12.0` is unticked: you approved the plan in chat; the box
  is yours to tick.
- **Not yet checked by hand:**
  - a full Arena I run with real buying: does it end with a few minors and one major that
    changed how you played (the phase's "done when"); does a level per wave feel right
  - pan, zoom and clicking nodes with a real mouse; misclicks (a click buys at once, no
    refunds)
  - whether each major reads in a real fight: the heavy shot, the molten lane, the rush
    through a hound, spit flying back
  - whether the SKILLS glow is noticed mid-fight without being distracting, and the
    level-up sound in the mix
  - Twin Flow's pips and Molten Wake's look (both graybox)

### 2026-12-15 — `v0.11.0` Kit and numbers

- #16a: **Q is a lava wave.** Two flows leave his hands and meet ~2.5 m ahead; the crest
  rolls on to 9 m at 15 m/s, widening from 2.4 to 5 m. It climbs steps and ramps, flows
  down drops, and stops at walls, terrace edges and the shore; columns and props don't stop
  it. Each enemy on its level is hit once, carried 2.8 m along and staggered 0.8 s: an Imp's
  spit wind-up is cancelled, a hound's growl or lunge is broken. During the ult it burns.
  Graybox: glowing humps for the crest, a path that cools over 1.5 s, scorch marks. It still
  plays the old slash animation (the real one is `v0.13`, #16b). New sound mixed from sounds
  already in the game (`assets/source/audio/lava_wave_mix.py`); the binding keeps your
  setting and is called *Lava Wave* in Controls.
- #13: **Shift is a sprint-dash.** 16 m/s for 0.45 s (about 6.5 m), easing back to a run;
  hold a direction key or turn the camera to steer it (up to 150 °/s). It moves through the
  character controller now, so walls and columns stop it and it stops at the shore. Scorch is
  laid where he runs; embers at his heels. No invulnerability. *Directional Dash* = the dash
  starts the way you move. (Small engine change: `Application::moveOverride_`.)
- #24: **stat pass.** One model in `BALANCE.md` → *Stat model*: a fireball is the unit
  (34); enemy HP is "fireballs to kill" (Imp 130 = 4, Hellhound 200 = 6, one clip); enemy
  damage is a share of his HP (620: spit 46 = 7.4 %, bite 84 = 13.5 %). Q and nova = 2
  fireballs, ult shot 46 + burn, scorch / burn 12/s. Every row's note says which rule set
  it. Q cooldown 7 s, dash 5 s. Open questions at the end of `BALANCE.md`.
- Checked by the agent: clean build (only the old map save/load warnings), 41 test cases
  pass (new: dash steering, the wave's sweep and width, and the hits-to-kill targets read
  from the shipped `tuning.json`). Scripted runs with the new `--autoability`
  (`docs/screenshots/v0.11.0/`):
  - dash from the spawn: 6.4 m; steered left: curves left, 6.2 m (`dash_curve_left`);
    into the east terrace: stops at the wall after 4.5 m (`dash_stopped_by_wall`); toward
    Inkin from the spawn: stops at the shore after 3.2 m
  - wave on open ground: 8.2 m (`wave_rolling`); up the court's east ramp: full length
    (`wave_up_the_ramp`); into the east terrace: stops at 6.2 m (`wave_stopped_by_terrace`)
  - waves at an Imp: one hit per wave, two of three broke its wind-up (`wave_hits_imp`);
    wave 2: one wave hit a Hellhound and an Imp in line, another broke a hound's attack
  - an Imp died to exactly 4 fireballs; Q + 2 fireballs killed an Imp (log, `--aidebug`)
  - `tuning.json` edited while running: wave range 9 → 5 rolled 4.2 m, back to 9 rolled 8.2 m
- The **Approved** box for `v0.11.0` is unticked: you said go ahead in chat; the box is
  yours to tick.
- **Not yet checked by hand:**
  - the dash's feel and speed with real input; steering with keys vs with the mouse;
    whether 5 s cooldown and no invulnerability feel fair against a hound lunge
  - whether the wave reads (two flows joining, the crest, the cooling path) and how its
    sound sits in the mix; whether 7 s cooldown makes you use it or save it
  - Q on a hound in its growl and mid-lunge in a real fight
  - whether 4 fireballs per Imp and 6 per hound feel right, and how hard waves 2 and 3
    are now (bites hurt more, Imps die faster)
  - a full 3-wave clear; 3× death → retry

### 2026-12-14 — `v0.10.0` Enemies that think

- #5b: enemies find paths over the nav grid (A*), so an Imp below the west terrace takes
  the stairs instead of stopping at the wall, and packs push apart. An Imp only starts a spit
  when the arc would reach Scoriath (checked against the real walls, columns, terrain and
  props). After half a second with no shot it walks to a spot that has one: round the
  column, behind the ruin, or up onto high ground, which it prefers. Imps keep away from the
  spots the others are walking to, so a pack spreads around cover. A spit already wound
  up still flies; ducking behind cover during the wind-up makes the cover take it.
- #7: the **Hellhound**. Notices you from 26 m (Imp: 16), runs at 6.4 m/s (you run 7),
  comes at you from the side while far, then crouches, glows red and growls for 0.55 s,
  leaps 5 m and bites once for 55. The leap's direction locks for the last 30 % of the
  growl: sidestep or dash then. After landing it stands still for 0.7 s: hit it then.
  280 HP, 5 fireballs. Placeholder: dark boxes with a faint ember glow. Sounds are mixed from
  sounds already in the game (no new generation). Lore proposal in `LORE.md`; edit freely.
- Waves: wave 1 is still the four placed Imps (the Imp-only baseline); wave 2 = 2 Imps + 2
  Hellhounds; wave 3 = 3 Imps + 2 Hellhounds. The HUD now counts "ENEMIES". In the editor
  each wave has an Imp and a Hellhound count, and Hellhounds can be placed (map v4; old
  maps load).
- Numbers: `tuning.json` → `enemies.hellhound` and `enemies.imp.repositionDelay`; `BALANCE.md`
  has a Hellhound section with the reasoning. These are first numbers; the stat pass is
  `v0.11`.
- Checked by the agent: clean build (only the old map save/load warnings), 36 test cases
  pass (new: paths around / up a terrace, unreachable goals, the spit arc, map v4 waves,
  v3 waves loading as Imps). Scripted runs with `--aidebug` (`docs/screenshots/v0.10.0/`):
  - an Imp below the west terrace walks to the stairs toward Scoriath (`path_to_terrace`)
  - Scoriath behind the pillar at (-11, -12): the Imp logged "no shot: moving", stepped
    round the pillar and spat again (`cover_blocked`, `cover_stepped_around`)
  - wave 2: hounds rise, path and flank; on open ground a hound wound up at 2.1–2.5 m and
    bit for 55 (log: HP 500 → 365 after two spits and a bite) (`hounds_flanking`,
    `hound_bite`)
  - Scoriath on the west high ledge in wave 3: three Imps took spots on the terrace below
    with clear arcs about 2.5 m apart, a hound came up the stairs and lunged
    (`high_ledge_wave3`)
  - standing on the ruin block at (6, 14), the hounds waited at its foot (they can't climb
    it, as intended)
- One run of eight printed a Windows `SymInitialize FAILED` line from a library; that run
  finished normally and it did not repeat.
- The **Approved** box for `v0.10.0` is unticked: you said go ahead in chat; the box is
  yours to tick.
- **Not yet checked by hand:**
  - whether Imps repositioning reads as "they're coming round" in a real fight, or feels
    twitchy; whether 0.5 s before they move is right
  - dodging a lunge with a late sidestep and with a dash; whether 0.55 s of growl is
    readable and the 0.7 s landing is long enough to punish
  - whether hounds "force you to move" and a mixed wave feels different from wave 1
  - how the growl, lunge and death sounds sound, and their loudness
  - the hound placeholder's look in play (it is dark; near Scoriath his glow lights it)
  - a full 3-wave clear (waves 2 and 3 are harder now); 3× death → retry
  - the editor with real input: placing a Hellhound, the wave counts, saving and reloading

### 2026-12-14 — `v0.9.0` High ground

- #2: Arena I is about 1.7× bigger (some 73 × 73 m). A sunken court in the middle holds two
  ink pools; stairs lead down from the south, broken stairs from the north and a ramp from
  the east. The west terrace has a ramp, broken stairs and a 4 m **high ledge** on top
  (stairs up). The east terrace is broken, and an Imp waits on it. There are ledges either
  side of the gate, one with stairs and one with a ramp. Spawn is now at the south end.
- Map editor: **Terrace / Ramp / Stairs / Basin** buttons. Drag a piece (snap 0.5 m / 15°),
  then set width, length, height, "stands at", yaw and broken. The arena rebuilds while you
  drag. **Show where enemies can walk** shows the nav grid (blue = walkable). Map files are
  v3 now.
- #5a: fireballs and spit stop at walls, columns, terraces, props, the gate and the ground,
  and splash into Inkin. Each hit throws embers or ink, leaves a scorch or ink mark (fades
  over 6–7 s) and a short flash, and plays a sound for what it hit: stone, wood (gate),
  iron (cages, braziers), bone (bone piles) or ink. Columns are now round to shots and to
  Scoriath, so shots land on the stone. The sounds are new CC0 mixes
  (`assets/source/audio/impact_sounds_mix.py`).
- Imps stay on walkable ground: they climb steps and ramps, don't walk off ledges and
  slide along walls. Melee and nova only reach Imps at about your height. Dash climbs steps,
  not terrace walls. The camera moves in front of walls instead of looking through them.
- The nav grid is baked and used to keep Imps on walkable ground. **Imps don't plan paths
  yet**: an Imp below a terrace walks toward you and stops at the wall. Real pathing is
  `v0.10.0`.
- Checked by the agent: clean build, 28 test cases pass. Screenshots: editor overview, nav
  overlay, the high ledge, the sunken court, the east terrace (a high-ground Imp spat at
  Scoriath), intro, main menu, cleared arena and the path past the gate (a selection is in
  `docs/screenshots/v0.9.0/`).
  - With Scoriath behind a column from an Imp, his fireballs hit the near face and the
    Imp's spit hit the far face (both in the log).
  - Shots into an ink pool registered as ink, shots at a terrace wall left marks.
- The **Approved** box for `v0.9.0` is still unticked: you said go ahead in chat; the box
  is yours to tick.
- **Not yet checked by hand:**
  - walking up and down every ramp and stairway, including the broken ones, and onto the
    high ledge
  - fighting from high ground: Imps below reaching you or not, dash off and onto terraces
  - Imps chasing across the sunken court and terraces without getting stuck or falling
  - hiding behind a column in a real fight; the sound of every surface in play (wood =
    gate, iron = cage or brazier, bone = bone pile)
  - whether the marks, embers and flashes read well, and how loud the impacts are next to
    the other sounds
  - camera collision feel near walls and on the ledge
  - the editor with real input: adding, dragging, resizing and turning terrain, saving and
    reloading the map
  - a full 3-wave clear in the bigger arena (is it too spread out with 4 + waves of Imps?)

### 2026-12-14 — `v0.8.0` Foundations + controls

- #15 (controls): Settings → **Controls**. Click a binding, press a key or mouse button
  (Mouse 4 / 5 work), Esc cancels. Shared keys turn red and name the other action; Esc / F1 /
  F2 / F11 / F12 are refused; **Reset to defaults**. Saved in `settings.ini` as
  `bind_<action> = key:q`. The HUD badges follow the bindings. Shot:
  `.\scripts\run.ps1 --start controls`.
- Tuning: every gameplay number is in `assets/data/tuning.json`. In a `dev` build, save the
  file while playing and it applies at once (the log says `Tuning reloaded`). Then run
  `.\scripts\sync_balance.ps1` so `BALANCE.md` shows the new *Current*. `nu_tests` fails if
  they drift. Two old `BALANCE.md` rows were wrong (dash 6 → 6.9 m, Q range 2.6 → 3.0 m); the
  game did not change.
- Code: `game_app.cpp` split into eight files by system; the Imp is now the first `Enemy`
  archetype (the Hellhound in `v0.10` is a new row, not a copy); `RunState` holds HP, Nox,
  skills and wave, ready for levels (`v0.12`) and saves (`v0.16`).
- Checked by the agent: clean build, 21 test cases pass, screenshots of play / controls /
  death / cleared / skill tree; `tuning.json` edited while running (value change, unknown key,
  broken JSON, restore); a `settings.ini` with custom, conflicting and reserved bindings
  loads correctly (your own file was backed up and restored).
- The **Approved** box for `v0.8.0` is still unticked: you approved the plan in chat, and the
  box is yours to tick.
- **Not yet checked by hand:**
  - a full 3-wave clear that feels the same as `v0.7.1`: hits, kills, Imp spit, Q, dash and
    scorch, barrier, ultimate and burns, buying skills
  - rebinding in the menu with real input: click → key, click → mouse button, Esc cancels,
    Reset to defaults
  - rebinding 3 keys, quitting, restarting: still rebound (the game writing the file)
  - intro skip with a rebound Ultimate / Barrier key: no ult or fireball afterwards
  - a `tuning.json` edit in the middle of a fight
  - death → Rise Again: full HP, 0 Nox, no skills, wave 1

### 2026-12-14 — `v0.7.1` First-impression fixes

- #1 / #6: Scoriath now starts on a large level slab at the spawn, which has its own
  collider, so he no longer drops 0.85 m. Paving tops are lowered to 1.5–4 cm (they were
  4–8.5 cm, because the arena's ×1.3 scale also stretched the slab heights).
  Shots: `docs/screenshots/v0.7.1/` (intro_wake, spawn_landing).
- #11: the skip was read after the press latches had already been cleared, so it only
  worked on some frames, and the uncleared Space then fired the ult. It is now read in the
  sim step, the key is used up, abilities are locked for 0.4 s, and fire waits for LMB to be
  released.
- #20: shots aim at the first thing on the crosshair ray (an Imp's capsule, a physics hit, or
  the ground). Before, they aimed at the ground behind the target and missed by parallax.
- #8: fireball 36 m/s. #3: fullscreen checkbox + F11; settings saved to
  `%APPDATA%\NineUnder\NineUnder\settings.ini`. Checked: a hand-written file loads, goes
  fullscreen at 2560×1600 and applies the scale.
- #4: menu hover / confirm / back sounds (CC0 Kenney, layered). #15: Cinzel labels,
  EB Garamond credits that wrap and scroll. The version shows on the main menu.
  `docs/PROMPTS.md` is written.
- **Not yet checked by hand:**
  - intro skip with Space / E / Enter / click / Esc, with no ult or fireball afterwards
  - shots landing on the crosshair, near (≤ 5 m) and far
  - the settings file being *written* by the game (BACK out of Settings, or F11), then a
    restart
  - how the three menu sounds sound
  - walking off the landing slab (a 4 cm step down)
  - a full 3-wave clear; 3× death → retry

### 2026-12-14 — Top-6 pass (v0.6.0 baseline list)

- #1: `.\scripts\run.ps1` builds and starts the game from any PowerShell (VS Code task too).
- #5: protagonist is Scoriath, exile of Arena IV; the Ferryman crosses Inkin (`LORE.md`).
- #2 / #3: Arena I relit as a blue-grey misty dawn (no purple left), 1.3× larger, flagstones
  and puddles, fluted columns, stone ink basins, plank gate; outskirts and ruins fade into
  fog, Inkin to the horizon with steps and mooring posts. Shots: `docs/screenshots/stage_d/`.
- #4: new runs open on the shore (camera drifts in from the water, skippable); Scoriath lies
  on his back and gets up (`wake`) while his cracks reignite.
- #6: Scoriath (2.3 m) is modelled, textured and rigged in Blender
  (`docs/screenshots/scoriath/`) and animated with retargeted Quaternius UAL clips; the
  world, capsule, reach and camera are at his scale. Legs follow the movement, the torso
  follows the aim, and footfalls are heavy (ash puff, camera dip).
- Not yet checked by hand: a full 3-wave clear at the new scale, three death → retry cycles,
  the intro skip with real input.

### 2026-12-13 — revival, Phase 0

- Build: `dev` preset builds clean; `nu_tests` passes.
- Fixed: map editor now saves to `assets/maps/arena_i.json` (dev builds); it
  previously saved into `build/`, where every rebuild overwrote it.
- Rescued the Oct 13 editor map as `assets/maps/arena_i.editor_2026-10-13.json`
  (spawn moved, ink pool/ruins moved, one extra Imp). Choose which to keep.
- Top-5 fix pass, Phase 1: ability icons no longer gamma-darkened (#1); protagonist is
  now Maddoc Ashgrave, the Pyre-keeper, in `LORE.md` (#2). Shot:
  `docs/screenshots/stage_c/play_icons.png`.
- Phase 2: rough / torn / cracked HUD and menu frames, coal ammo, blood drips, low-HP and
  ink "madness" sway (#5). Shots: `docs/screenshots/stage_c/` (play, pause, skills,
  settings, death).
- Phase 3: Arena I is a bounded island with an authored courtyard, pillars, arches,
  braziers, bones, urns and cages (#4); waves rise from the ink, the gate opens after the
  last one, exit unlocks; prop collision rebuilt on play entry. Props are procedural
  stand-ins until a CC0 kit is added. Shots: `docs/screenshots/stage_c/arena_*.png`.
  Not yet checked by hand: a full 3-wave clear and three death → retry cycles.
- Phase 4: audio engine + sound bank; all 25 events and the ambience / brazier / ink / ult
  loops have sounds (Kenney CC0 + 23 ElevenLabs clips, levels matched). Not yet heard by
  hand: mix balance in a real fight. Sound list and prompts: `docs/AUDIO.md`.
- Fix from your audio check: the fireball hit was one 50 ms click with a quiet tail, played
  at the Imp's position, so it vanished. It is now three layered variants (Kenney punch +
  flesh splat + the ElevenLabs sizzle) at hit-confirm loudness, played non-positional.
- Phase 5: Maddoc is a skinned, animated model (#3: model + animations; sounds were Phase 4).
  GPU skinning in the engine; directional run, all abilities, hurt and death animated.
  Shots: `docs/screenshots/stage_c/maddoc_*.png`. Not yet checked by hand: foot sliding at
  full speed, how the upper-body actions read in a real fight.
