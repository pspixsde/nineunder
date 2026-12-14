# Playtest Notes — Nine Under

Short, honest notes from playing the build. These drive what gets fixed next.
Newest session on top. Keep each entry to a few lines.

---

## Next session

> One line: the first thing to do when you sit down next time.

- Play Arena I for 15 minutes and fill in "Top 5 'not fun because…'" below.

---

## Top 5 "this isn't fun because…" (v0.6.0 baseline)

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
23. add a cutscene for when the gate opens 

---

## Session log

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
