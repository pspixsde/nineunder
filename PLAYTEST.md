# Playtest Notes — Nine Under

Owner's workspace for what needs fixing, changing or adding, and the agent's plan for it.
The owner plays and writes; the agent sorts, plans, builds and labels versions
(rules: `docs/RELEASING.md`).

**How this file works**

1. **Inbox** — dump anything, in any form. Give each note the next free number (#26, #27 …)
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

- Move a brazier in the map editor with the navigation overlay on. Confirm the old position opens and the new one closes. Restore its original position before saving.
- Play the full [Arena I sequence](#v0250--arena-i-integration) and note time to the den, remaining HP and skills bought.
- Continue with the focused checks in the [session log](#session-log). Add findings to the Inbox.
- The next planned feature is dynamic music (#14), pending approval.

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
| `v0.16.0` | Stone and Ash | #25 · Arena I, breakables and rendering | L | ◇ | — |
| `v0.17.0` | Molten Core | #25 · Scoriath's body, movement and fire | L | ◇ | — |
| `v0.18.0` | Fire and Glass | #25 · attacks, slide and barrier | L | ◇ | — |
| `v0.19.0` | Fangs and Sludge | Imp, Hellhound and finisher | L | ◇ | — |
| `v0.20.0` | Sun-Glint Vale | #23, #25 · gate, walk and ink fall | L | ✅ | [ ] |
| `v0.20.1` | Housekeeping *(patch)* | Editor navigation, assets and docs | S | ✅ | — |
| `v0.21.0` | Scavenger Brute | Brute, Imp and Hellhound looks | L | ◇ | — |
| `v0.22.0` | The Unbound Wardens | Den and twin boss | L | ◇ | — |
| `v0.23.0` | Ink and weight | Ink, falls, death, camera | L | ◇ | — |
| `v0.24.0` | The long way to the gate | Arena I as a journey, where enemies come from | L | ◇ | — |
| `v0.25.0` | Worth the price | Skills and HUD | L | ✅ | [ ] |
| `v0.26.0` | Dynamic music | #14 | M | ⬜ | [ ] |
| `v0.27.0` | Arena II | Q3 | L | 🔄 | [ ] |
| `v0.28.0` | Save and continue | #22 | M | ⬜ | [ ] |

◇ marks retrospective milestones: v0.16.0–v0.19.0 are in the v0.20.0 build, v0.21.0–v0.24.0 in the v0.25.0 build. See [versioning](docs/RELEASING.md).

Earlier plans and checks are archived for [v0.7–v0.14](docs/archive/PLAYTEST_v0.7-v0.14.md)
and [v0.15–v0.20](docs/archive/PLAYTEST_v0.15-v0.20.md).

### `v0.26.0` — Dynamic music · M · ⬜

- **#14 — dynamic music:** a calm exploration layer and a combat layer that crossfade by
  combat state (enemies aggroed, wave active); a sting when the gate opens. Tracks must be
  free for commercial use (CC0 / CC-BY); no paid generation (Q5).

### `v0.27.0` — Arena II · L · 🔄

- The arena behind the ink fall (`LORE.md` → Arena II — Velmora's Comb); it is where the arena autosave leads.
- Done, ahead of its turn on the owner's request: the map and the way into it ([how it is made](docs/LEVELS.md#arena-ii-velmoras-comb)), its creatures and nests, the way to Velmora, the fight with her, the way out through the drop.
- Open: sounds and music, balance for two arenas, what waits below the drop. To confirm: that the three nests are what opens the way to her (`LORE.md` only says that something has to be done in each branch).

### `v0.28.0` — Save and continue · M · ⬜

- **#22:** Continue / New Run on the main menu. Saves on quit and when crossing to a new
  arena. Death deletes the save — no going back. One save slot.

### Parked (not scheduled)

- **Characters 2–3** (see *Owner to-do list*) — after `1.0.0`; the MVP is Scoriath only (Q4). The inventory of 9 items
  became the [curses](#unreleased--curses).

---

## Open questions (owner)

None open. Answered 2026-12-14:

- **Q1 (#21):** drop it — no change.
- **Q2 (#2):** terrain pieces (terraces, ramps, stairs) placed in the editor; revisit later.
- **Q3:** yes — Arena II gets its own phase.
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

### Unreleased — Arena II, from the landing to Velmora

Owner request from chat: merge what the agents built and make one coherent arena of it: linked to Arena I, with its creatures and its boss.
What was checked by script, and what was not, is in [DEVELOPMENT_STATE.md](DEVELOPMENT_STATE.md#known-gaps-and-limitations). To go straight there: `.\scripts\run.ps1 --start comb`, or
`.\scripts\run.ps1 --start velmora` for the boss alone. Not yet checked by hand:

- Do you find the three nests without help? Is it clear that they are what opens the way?
- Are there too many or too few creatures? Is there a stretch where nothing happens?
- Velmora: can you read her blows in time? Which one feels unfair? Is she too long, too short, too easy?
- Do you understand the eyes without being told? Can you hit the ones on her flanks?
- Do the lightning and the pull of the storm keep you moving, or only annoy you?
- Is it clear, once she is dead, that you have to go back and jump?

### Unreleased — Arena II, the map

Owner request from chat: build the whole map of Arena II from the lore and the reference images, and let the ink fall lead into it. No enemies and no boss for now.
Checked in scripted runs: the walk from the gate through the ink fall into the Comb, with health, level, Nox, skills and curses kept; every way walked to its end; the trap probe; dying,
the menu and new runs from inside it, four times over. To go straight there: `.\scripts\run.ps1 --start comb`. Not yet checked by hand:

- Does the fall into the Comb feel like a fall, or like a cut? He wakes in the landing cave as he does on the shore.
- Is it clear from the hall where the three ways lead, and that the fourth is shut?
- Is anything too dark to read? Does the camera get in trouble close to walls, roots and rib cages?
- Is there enough room to fight, now that you know what will live there?
- Which of the three weathers looks weakest next to its reference?

### Unreleased — XP that crawls home, a skill tree with pictures, and everything together

Owner request from chat: bits of XP that leave corpses and debris and travel over the ground into him, brighter the more there is; icons in the skill tree, with what each
small one gives, and better spacing. Curses, dens and toll stones came together in the same step.
Checked in scripted runs: the trails of an urn, an Imp, a Hellhound, a Brute, a finished Imp and both Wardens; the tree with nothing, some and all of it owned, at three window
sizes and both ends of the zoom, and buying in it; `F` with a curse and a toll stone both in reach: the nearer one has it. The gate's scene now waits until the last Warden's XP
has reached him. Not yet checked by hand:

- Do the bits read as crawling in a real fight, or are they lost under the effects? Are an urn's too faint, a Warden's too many?
- They make no sound of their own. Should they?
- Can you tell what a minor does without pointing at it? Which sign is unclear?
- Does the tree feel right to move about in with the mouse?

### Unreleased — Dens that are clefts, and toll stones broken by hand

Owner request from chat: every Hellhound den a proper crack with depth and no way through its rock, better looking toll stones, and Scoriath breaking them
with his hands (`F`) instead of shooting them from far away.
Checked in scripted runs: all nine dens from four sides, `--probe 1` (no holes, no leaks, stuck nowhere), both stones broken from all four sides, two of them frame by
frame, with `--validate 1`; shots, Q and keys pressed meanwhile change nothing; the bridge falls once he is free. An urn by the first toll stone and a
tally by the second moved a little, clear of the dens and the chains. Not yet checked by hand:

- Do the dens read as dark openings from every way you come at them?
- Does breaking a stone feel strong, and is 3.4 seconds right the second time too? Is the camera's swing to his side and back smooth?
- Does the sound fit: the palms, the strain, the burst? Nobody has listened to it.
- Try it with a pack on you. Nothing can hurt him until he is free again: is that fair?

### Unreleased — The hole in the Long Wait, and the bridge comes down

Owner request from chat: the hollow behind the Long Wait less smooth and more dangerous, no black box behind the den, toll chains that touch nothing, a proper scene for the
breaking chains and the falling bridge, and a little XP from breakable props.
Checked in scripted runs: pictures of the hole from the paths and from above, each chain broken alone and both together, the scene played and skipped,
`--validate 1`, and `--probe 1` (the chains hang 1.68 m and 1.48 m clear of land, rocks and props; he gets stuck nowhere), and a death after
the bridge fell (it is up again). Not yet checked by hand:

- Does the hole feel deep and dangerous from the path? Is it too dark, or the mist too thick?
- Do the chains feel heavy? Is the wait before the bridge lets go too long or too short, and does the sound sit on the slip, the fall and the landing?
- Do you notice the XP from props, and is it still small over a whole run?

### Unreleased — Frame rate, the first bridge, carts and ferry

Owner request from chat: headroom for more props and items, an invisible wall by the first bridge, a broken statue that hung in the air, and
carts and a ferry that stand and look right.
Checked in scripted runs: timings before and after, pictures from several sides, a clean `--validate 1` run, and `--probe 1` (he gets stuck nowhere,
nothing leaks at the edge). Not yet checked by hand:

- Does it stay smooth through a whole run, above all in the big fights at the end? Does anything far away visibly change shape as you come closer?
- Walk along both sides of the first bridge, also where its side stones are missing. Does anything still stop you on open ground?
- Do the carts and the ferry fit the place, and do you slide round them cleanly in a fight?

### Unreleased — One ink, and the way out of the den

Owner request from chat: every splash and the ink fall look like the pools; the chains of the den act like chains, the twins work on them, Brutes
walk out under them, and no weapon goes through stone.
Checked in scripted runs: shots and steps into ink, the fall with the gate open and closed, the den's scene played and skipped, a Brute on his way
out. Axes and lanterns measured against the den's stone over the whole scene: never closer than 14 cm. Not yet checked by hand:

- Does a shot into ink look liquid now, and the fall like ink that falls?
- Do the chains feel heavy enough? Is the pause before the second one breaks too long or too short?
- How do the hook, the strain, both breaks and the axes in the stone sound together?

### Unreleased — Curses

Owner request from chat: a second layer of scaling next to the skill tree. Two active and four passive items that are found, fused with Nox and shown in the HUD; three ranks.
What was checked in scripted runs, and what only in code: [content checks](DEVELOPMENT_STATE.md#content-checks). Not yet checked by hand:

- Is it a real choice whether Nox goes into the tree or into a stone? Are 2 and 4 Nox right?
- Does a run find enough stones, or too many? Do two runs feel different?
- Which curse is always taken, which never? Does The Stopped Count make the Wardens too easy?
- Are the bowls easy to spot without being told? Is the card in the way during a fight?
- Curses are permanent now. Is "take it or wait" a real decision, and is it clear before the first `F` that it is for good?
- Can you tell all twelve signs apart in a fight? Does the hub on `Tab` answer every question about them?
- The new lettering: is anything harder to read than before?

### Unreleased — A Brute with a mind of his own, and solid bodies

Owner request from chat: the Brute drags his coffin back, shields himself from afar and is neutral until provoked, except out of the den;
bodies have weight, props are not steps, both Wardens on the testing ground.
Checked in scripted runs on the merged build: placed Brutes scavenge, one out of the den hunts at once, shield and slam against a solid body,
and `--probe 1` with the new footing (a lantern and a husk moved to open two gaps). Not yet checked by hand:

- Does the Brute read as harmless until you hurt him or break something near him? Is 15 m of hearing fair?
- Is the shield strong enough to matter and still beatable (Q, or getting behind him)?
- Do Brutes and Wardens feel solid without pinning you? Does sliding round props feel right in a fight?

### Unreleased — Arena I cleanup

Owner request from chat: fix floating and repetitive pieces, deepen the Hellhound dens, put the lanterns out, clear spots where anyone gets stuck.
Checked in scripted runs: `--probe 1` finds no spot he or an enemy can't leave; shots go out inside both kinds of den. Not yet checked by hand:

- Walk along the crags and behind the terrace of the pool court. Do you or an enemy still catch on anything?
- Shoot into a den, also with Pyroclasm. Does it feel like a hole? How does the muffled sound fit?
- Is the arena too dark in places now that the lanterns are out?

### v0.25.0 — Where enemies come from

Owner request from chat: no enemy rises from the ink. Imps come out of husks, Hellhounds out of crevices, Brutes roam and in the last court leave the den.
Checked in scripted runs and pictures: every place's wave as usual; the Threshold as usual until the Wardens came out; the whole path to the
open gate with every husk broken first; each crevice; the den's chains, also after a death. Not yet checked by hand:

- Does the first full husk come as a surprise, and is breaking them early fun or a nuisance? `tuning.json` has no switch for it: change `variant` in the map.
- Is there time to react to the eyes and the growl? `encounter.riseTelegraph` 1.9 s.
- Is a Brute from the den too long on his way at the Threshold? He starts first for that reason.
- The Stair now has a Brute in place of a Hellhound, the Yard's anchor wave two Hellhounds in place of a Brute.
- How `wave_stir` and `husk_hatch` sound. Nobody has listened to them yet.

### v0.25.0 — Arena I polish

- Not yet checked by hand. Scripted runs showed the longer causeway, the higher wall from every side, cages breaking frame by frame and
  the death on flat ground, on stairs and in the middle of a dash. Nobody has played or listened to any of it.
- Break a cage with fireballs, with the wave and by dashing. Does the iron fall with enough weight, and does the clatter fit?
- Hit the hanging cage beside the Wardens' den until its chain gives.
- Die a few times in a row. Does the fall stay good, and is the wait before "Rise again" right, or do you always skip it?
- Walk from the gate to the ink fall. Is the way long enough now?

### v0.25.0 — Arena I as a journey

- Not yet checked by hand. Tests prove that every place, pool and anchor can be walked to, and the gate only over the bridge;
  scripted runs showed the chains, the bridge scene, the waves at the gate and every start flag. Nobody has played it from shore to vale.
- Play it from the landing. Is it clear where to go, and that the glowing anchors are to be broken? How long does it take to the den?
- Try both orders of the wings, breaking an anchor before its guards are dead, and running past everyone to the bridge.
  Whoever is left behind stays there, and he reaches the Wardens with less power. Is that a fair price?
- Lure enemies out of their place. They should give up and walk back, without jitter at its border.
- Dying anywhere starts again at the landing. Say if that is too far.
- `--place 7` starts with only the gate left to do.

### v0.25.0 — Arena I integration

- Not yet checked by hand. Check the sealed den, Imp spit, Hellhound movement and the Brute’s slam.
- Check the [Unbound Wardens](LORE.md#bosses) leaving the den. Dodge the chop and the lunging sweep,
  stand close enough to be kicked, shoot into the raised lantern and dodge what comes back, then kill either twin and face the survivor.
  Can you get out of the way of the fast blows by reading the wind-up, is the unavoidable kick fair, can the flames be dodged, do the two feel like a pair, and is the survivor too much? Keep 10 to 24 m away until one throws the chain snare: can you see it coming, does a late sidestep or a dash get you out of it,
  is being bound short enough, and how do the chains sound? Not yet checked by hand. Check the gate stays shut until both die,
  walk through it and try a fresh run.
- Arena I’s roster is locked. The Imp, Hellhound and Scavenger Brute are the regular enemies.
  The twins are the only boss. Imps belong in every arena, Hellhounds in I–VII and Brutes only in I.
- For a quick boss check, use `.\scripts\run.ps1 --start play --wardens 0 --level 9` and spend Nox with Tab.
- Not yet checked by hand: the steadier camera. Use the ultimate on a pack and on the Wardens, run the stairs while firing, and pass
  close to columns. Hits should feel heavy and the picture stay calm. If it is now too calm, raise `feel.shakeDegrees` (1.8, was 2.2).
- Not yet checked by hand: the new [skill prices](BALANCE.md#skills-v0120-playtest-17). Play one run down a single branch and one across three. Watch how often
  you open the tree, whether saving up feels worth it, and whether the Wardens are fair without a health or barrier skill.
- Check the new HUD when earning Nox, buying a skill and claiming a major power.

### 2026-12-23 — v0.20.1, Housekeeping

- Dev and release each passed 96 tests, including the moved brazier footprint check. A fresh
  release folder loaded only the current models and showed the editor navigation overlay.
- Rebuilt Scoriath from the saved sculpt in isolation. All 20 clips passed. The rig, clip data
  and skin weights matched. The largest position difference on any axis was 3.4 mm. The new
  UV layout and textures stayed in the scratch build.
- The retired character sources and their asset records remain in Git at `85f3f7d`.
- **Not yet checked by hand.** Dragging props, editing sliders and reviewing the rebuilt
  Scoriath beside the current model in motion.

### 2026-12-23 — v0.20.0, Sun-Glint Vale

The owner playtested the combined Arena I build. The [changelog](CHANGELOG.md) groups the work
since v0.15.0 into five milestones. The earlier session notes keep their original working labels
in the [archive](docs/archive/PLAYTEST_v0.15-v0.20.md). Both versioned builds passed all 95 tests.

**Not yet checked by hand** in a targeted pass

- Circle a Hellhound on a ramp, interrupt its leap with Q and let another bite the barrier.
- Check the Imp's warning and hit flash in a crowd, spit near walls and a finisher during combat.
- Listen through both scenes, try the skip bindings and start another run from the menu.
- Check the pace of levels and major skills across a full run.
