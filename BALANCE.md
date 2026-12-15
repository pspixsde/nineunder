# Balance & Tuning — Nine Under

Hybrid workspace for numeric feel. **Current** is what the game plays with: it comes from
`assets/data/tuning.json` and is written by `scripts/sync_balance.ps1` (a test fails if the two
disagree). **Suggested** rows are proposals only — implement when the owner asks.

Do not treat this file as lore; keep narrative in `LORE.md`.

---

## How to use

1. Edit **Suggested** (and notes) freely.
2. To try a number, edit `assets/data/tuning.json`. In a `dev` build the running game picks it up
   on save (the log says `Tuning reloaded`); no rebuild.
3. Keep the change? Run `.\scripts\sync_balance.ps1` to update **Current** here, and commit both.
4. Prefer small batches (one system at a time: Imp, fireball, burn, etc.).
5. The **stat model** below is checked by `nu_tests` ("stat model: hits to kill"). A change
   that breaks it is either a mistake or a new model: then change the model here and the
   test with it.

Units: seconds, metres, m/s, HP. `Key` is the path in `tuning.json`.

---

## Stat model (v0.11.0, PLAYTEST #24)

The numbers are not picked one by one. Three rules produce them, so they are not round, and
changing one rule moves a whole family together.

**1. One unit of damage, D = one fireball = 34.** Every other damage is a multiple of D:

| Source | Damage | In D | Why that much |
|--------|--------|------|---------------|
| Fireball (LMB) | 34 | 1 | The unit. Burst 106 DPS (0.32 s apart); a clip of 6 and a 1.5 s reload give ~66 DPS sustained. |
| Lava wave (Q) | 68 | 2 | Softens a whole line: Q + 2 fireballs kills an Imp, Q + 4 a Hellhound. Never a kill on its own. |
| Barrier nova (major skill) | 68 | 2 | Same weight as Q: a payoff, not a wave clear. |
| Ult fireball | 46 | 1.35 | Plus a burn stack. Fires 2.7× as fast: an Imp in 3 shots (0.24 s), a Hellhound in 5. |
| Scorch / burn | 12 / s | ~0.35 / s | Damage that adds up while you do something else; never the reason something dies. |

**2. Enemy HP = a number of fireballs, with a little slack.** HP sits a few points under
*n* × D, so *n* hits kill and *n* − 1 never do (no "one more hit" when a burn tick misses):

| Tier | Fireballs | HP | Time to kill (focused fire) | Enemies |
|------|-----------|----|-----------------------------|---------|
| Fodder | 4 | 4 D − 6 = **130** | ~1 s | Imp |
| Hunter | 6 | 6 D − 4 = **200** | ~1.6 s (one clip, nothing spare) | Hellhound |
| Brute *(future)* | ~12 | ~400 | ~4 s, needs a reload | — |
| Elite *(future)* | ~20 | ~680 | ~6–7 s, needs Q / ult | — |

The Hellhound has more HP than the Imp even though it is the scarier one, because it gives
you its own opening: the 0.7 s after a missed lunge is a Q and 3–4 shots.

**3. Enemy damage = a share of Scoriath's HP (620).** Fodder chips, hunters hurt:

| Hit | Damage | Share of his HP | Hits to kill him |
|-----|--------|-----------------|------------------|
| Imp spit (chip) | 46 | 7.4 % | 14 |
| Hellhound bite (heavy) | 84 | 13.5 % | 8 |
| Barrier (absorbs 50 % of max HP = 310) | — | — | holds ~6.7 spits or ~3.7 bites |

Standing still in the open against four Imps that all hit (one spit each per ~1.8 s) kills
him in about 6 s; a lone hound that lands every bite, in about 23 s. Moving, cover, the
barrier and Q are what close that gap.

**Waves of Arena I** (HP to burn through, in fireballs and in seconds of sustained fire):

| Wave | Enemies | HP | Fireballs | Sustained fire |
|------|---------|----|-----------|----------------|
| 1 | 4 Imps | 520 | ~15.3 (~2.5 clips) | ~8 s |
| 2 | 2 Imps + 2 Hellhounds | 660 | ~19.4 (~3.2 clips) | ~10 s |
| 3 | 3 Imps + 2 Hellhounds | 790 | ~23.2 (~3.9 clips) | ~12 s |

The ultimate (~220 DPS plus burns for 10 s, about 2,200 damage) clears any of them: that is
its job.

**What each ability is for:** fireball = steady single-target damage, the main source. Q =
hit a line, push it back and break wind-ups (the answer to a lunging hound or a pack lining up
a volley). Shift = get out of the way, and leave a slowing, burning trail behind. E = survive
a burst. Space = clear a wave.

---

## Player — vitals & weapon

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `player.maxHp` | 620 | | Rule 3: the base the enemy damage shares are taken from |
| Fireball damage | `player.fireball.damage` | 34 | | Rule 1: D, the unit |
| Fire interval (s) | `player.fireball.interval` | 0.32 | | Burst 106 DPS; 4 shots (an Imp) in ~1 s |
| Clip size | `player.clipSize` | 6 | | One clip = one Hellhound, nothing to spare |
| Reload duration (s) | `player.reloadDuration` | 1.5 | | Sustained ~66 DPS; a short, real gap. Manual **R** reload mid-clip |
| Projectile speed | `player.fireball.speed` | 36 | | PLAYTEST #8 (was 28) |
| Projectile lifetime (s) | `player.fireball.lifetime` | 3 | | Reaches ~100 m; the arena is ~73 m |
| Ink pool move speed × | `player.inkPoolSlow` | 0.5 | | While feet in pool; a dash ignores it |

---

## Abilities

| Ability | Key | Current | Suggested | Notes |
|---------|-----|---------|-----------|-------|
| Lava wave (Q) damage | `abilities.lavaWave.damage` | 68 | | Rule 1: 2 D. Q + 2 fireballs = an Imp, Q + 4 = a Hellhound |
| Lava wave cooldown (s) | `abilities.lavaWave.cooldown` | 7 | | Once per fight beat: it hits everything in a line and breaks attacks |
| Lava wave range (m) | `abilities.lavaWave.range` | 9 | | Past the Imps' 7.5 m holding range; walls and the shore cut it short |
| Lava wave speed (m/s) | `abilities.lavaWave.speed` | 15 | | Full range in 0.6 s: quick, but you see it roll |
| Lava wave start width (m) | `abilities.lavaWave.startWidth` | 2.4 | | The two flows from his hands, joined |
| Lava wave end width (m) | `abilities.lavaWave.endWidth` | 5 | | Catches a spread pack at range |
| Lava wave knockback (m) | `abilities.lavaWave.knockback` | 2.8 | | Carried along the wave: buys space |
| Lava wave stagger (s) | `abilities.lavaWave.stagger` | 0.8 | | Cancels a spit wind-up or a lunge; a hound stands still this long |
| Dash (Shift) cooldown (s) | `abilities.dash.cooldown` | 5 | | Up about once per hound lunge cycle (~3 s) plus a beat |
| Dash speed (m/s) | `abilities.dash.speed` | 16 | | 2.3× his run (7): fast, but you can follow it (PLAYTEST #13) |
| Dash duration (s) | `abilities.dash.duration` | 0.45 | | ~6.5 m with the ease-out; out of a 5 m lunge and its bite |
| Dash turn rate (°/s) | `abilities.dash.turnRate` | 150 | | ~65° of curve over a dash: steer round a column, not a U-turn |
| Dash momentum duration (s) | `abilities.dash.speedBuffDuration` | 2 | | Major skill |
| Dash momentum speed × | `abilities.dash.speedBuffMul` | 1.5 | | Major skill |
| Scorch trail duration (s) | `abilities.scorch.duration` | 3 | | Long enough for a chasing hound to run through it |
| Scorch radius (m) | `abilities.scorch.radius` | 1.1 | | A patch every 0.8 m makes a continuous trail |
| Scorch DPS | `abilities.scorch.dps` | 12 | | Rule 1: ~0.35 D/s; slowing is its real job |
| Scorch tick interval (s) | `abilities.scorch.tickInterval` | 0.5 | | Fewer, readable numbers (6 per tick) |
| Scorch enemy speed × | `abilities.scorch.enemySlow` | 0.5 | | A hound in the trail drops to 3.2 m/s |
| Barrier (E) cooldown (s) | `abilities.barrier.cooldown` | 16 | | About twice per wave |
| Barrier duration (s) | `abilities.barrier.duration` | 4 | | |
| Barrier absorb (× max HP) | `abilities.barrier.absorbFraction` | 0.5 | | Rule 3: 310 = ~6.7 spits or ~3.7 bites |
| Barrier nova damage | `abilities.barrier.novaDamage` | 68 | | Major skill. Rule 1: 2 D, as Q |
| Barrier nova radius (m) | `abilities.barrier.novaRadius` | 4.6 | | |
| Barrier nova knockback (m) | `abilities.barrier.novaKnockback` | 4 | | |
| Ultimate (Space) cooldown (s) | `abilities.ultimate.cooldown` | 45 | | Roughly once per wave or two |
| Ultimate duration (s) | `abilities.ultimate.duration` | 10 | | |
| Ult fire interval (s) | `abilities.ultimate.fireInterval` | 0.12 | | |
| Ult reload (s) | `abilities.ultimate.reloadDuration` | 0.65 | | |
| Ult fireball damage | `abilities.ultimate.fireballDamage` | 46 | | Rule 1: 1.35 D + burn; ~220 DPS, clears a wave |
| Burn duration (s) | `abilities.burn.duration` | 2 | | Stacking |
| Burn DPS | `abilities.burn.dps` | 12 | | Rule 1: ~0.35 D/s per stack, as scorch |
| Burn tick interval (s) | `abilities.burn.tickInterval` | 0.5 | | Fewer floating numbers (v0.5) |

---

## Imp

Fodder tier: dies to 4 fireballs, chips 7.4 % of his HP per spit. Dangerous in numbers and
from cover, not alone.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `enemies.imp.maxHp` | 130 | | Rule 2: 4 D − 6 (4 fireballs, Q + 2) |
| Aggro radius (m) | `enemies.imp.aggroRadius` | 16 | | Default; a map Imp can override it |
| Roam speed | `enemies.imp.roamSpeed` | 1.7 | | |
| Chase speed | `enemies.imp.chaseSpeed` | 4.6 | | Two thirds of his run: he can always get away |
| Retreat speed | `enemies.imp.retreatSpeed` | 2.1 | keep < chase | |
| Desired range (m) | `enemies.imp.desiredRange` | 7.5 | | Inside Q's 9 m |
| Attack range (m) | `enemies.imp.attackRange` | 11 | | |
| Reposition delay (s) | `enemies.imp.repositionDelay` | 0.5 | | Without a clear shot this long, it moves to a spot that has one |
| Attack interval (s) | `enemies.imp.attackInterval` | 1.35 | | After windup completes; one spit per ~1.8 s |
| Windup duration (s) | `enemies.imp.windupDuration` | 0.45 | | Yellow flash + `imp_windup.wav`; Q cancels it |
| Windup flash (s) | `enemies.imp.windupFlashDuration` | 0.45 | | |
| First attack delay (s) | `enemies.imp.firstAttackDelay` | 0.6 | | Placed in the map |
| Risen attack delay (s) | `enemies.imp.risenAttackDelay` | 1.2 | | Risen from the ink |
| Rise duration (s) | `enemies.imp.riseDuration` | 0.7 | | Untouchable while climbing out |
| Spit damage | `enemies.imp.attackDamage` | 46 | | Rule 3: 7.4 % of his HP, 14 to kill him |
| Spit speed | `enemies.imp.projectileSpeed` | 24 | | |
| Spit gravity | `enemies.imp.projectileGravity` | 16 | | |
| Spit radius (m) | `enemies.imp.projectileRadius` | 0.22 | | |
| Body radius (m) | `enemies.imp.bodyRadius` | 0.55 | | Hit volume |
| Body half-height (m) | `enemies.imp.halfHeight` | 0.9 | | Hit volume |

---

## Hellhound

Hunter tier (PLAYTEST #7): 6 fireballs, a bite takes 13.5 % of his HP. Slower than Scoriath
(7 m/s), so running away works but standing still to shoot does not. The lunge is dodged by
moving sideways late in the wind-up (the direction locks at 70 %) or by dashing; Q breaks it
outright. The 0.7 s landing is the moment to hit back.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `enemies.hellhound.maxHp` | 200 | | Rule 2: 6 D − 4 (one clip; Q + 4) |
| Aggro radius (m) | `enemies.hellhound.aggroRadius` | 26 | | "Better vision" = longer aggro range (Q6) |
| Roam speed | `enemies.hellhound.roamSpeed` | 2.6 | | |
| Chase speed | `enemies.hellhound.chaseSpeed` | 6.4 | keep < 7 | Scoriath runs 7 |
| Wind-up range (m) | `enemies.hellhound.attackRange` | 4 | | Starts the wind-up when this close with a clear run |
| Attack interval (s) | `enemies.hellhound.attackInterval` | 1.4 | | From landing to the next wind-up; a lunge cycle is ~2.9 s |
| Windup duration (s) | `enemies.hellhound.windupDuration` | 0.55 | | Crouch + ember-red glow + `hellhound_growl` |
| Windup flash (s) | `enemies.hellhound.windupFlashDuration` | 0.55 | | |
| First attack delay (s) | `enemies.hellhound.firstAttackDelay` | 0.8 | | Placed in the map |
| Risen attack delay (s) | `enemies.hellhound.risenAttackDelay` | 1 | | Risen from the ink |
| Rise duration (s) | `enemies.hellhound.riseDuration` | 0.7 | | Untouchable while climbing out |
| Bite damage | `enemies.hellhound.attackDamage` | 84 | | Rule 3: 13.5 % of his HP, 8 to kill him; once per lunge |
| Lunge distance (m) | `enemies.hellhound.lungeDistance` | 5 | | A dash (~6.5 m) clears it |
| Lunge duration (s) | `enemies.hellhound.lungeDuration` | 0.28 | | |
| Lunge recovery (s) | `enemies.hellhound.lungeRecover` | 0.7 | | Stands still after landing: Q + shots |
| Bite radius (m) | `enemies.hellhound.biteRadius` | 1 | | From its head |
| Body radius (m) | `enemies.hellhound.bodyRadius` | 0.6 | | Hit volume |
| Body half-height (m) | `enemies.hellhound.halfHeight` | 0.6 | | Hit volume (1.2 m tall) |

---

## Encounter

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Breather after a wave (s) | `encounter.waveBreather` | 2.2 | | |
| Rise telegraph (s) | `encounter.riseTelegraph` | 1.9 | | Ink bubbles before the first rise |
| Rise stagger (s) | `encounter.riseStagger` | 0.45 | | Between enemies of one wave |
| Gate opening (s) | `encounter.gateOpenSeconds` | 3 | | |

---

## Feel / juice

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Hitstop light (s) | `feel.hitstopLight` | 0.035 | tune by ear | Fireball |
| Hitstop heavy (s) | `feel.hitstopHeavy` | 0.055 | tune by ear | Lava wave (once per wave) / ult |
| Camera pitch kick light (°) | `feel.cameraKickLight` | 0.55 | | Recovers quickly |
| Camera pitch kick heavy (°) | `feel.cameraKickHeavy` | 1.1 | | |
| Hit flash (s) | `feel.hitFlash` | 0.18 | | Damage flash (red-ish) |
| HUD scale default | — | 1.5 | 1.25–1.75 | Settings → General (not in tuning.json) |

---

## Progression (v0.12.0, PLAYTEST #18)

Kills give **XP**; levels give **Nox** (minor skills) and, every third level, a **Pure Nox**
(a major skill). Level, XP, Nox and skills reset every run (PLAYTEST Q7). Planned on paper
first, from the stat model above; `nu_tests` ("Arena I pace") checks the result against the
shipped map.

**1. XP = 2.5 per fireball an enemy takes to kill.** Its XP is the work it costs, not how scary
it is: Imp (4 fireballs) **10**, Hellhound (6) **15**. A future Brute (~12) would give ~30.

**2. Arena I is worth 150 XP:** 9 Imps and 4 Hellhounds.

| Wave | Enemies | XP | XP so far |
|------|---------|----|-----------|
| 1 | 4 Imps (placed) | 40 | 40 |
| 2 | 2 Imps + 2 Hellhounds | 50 | 90 |
| 3 | 3 Imps + 2 Hellhounds | 60 | 150 |

**3. XP to the next level = 40 + 10 × (level − 1).** The first level is exactly wave 1, and
every level after costs 10 more, so levels come once a wave early and slow down later.

| Level | XP from the last | XP in total | Reached | Pays |
|-------|------------------|-------------|---------|------|
| 2 | 40 | 40 | last kill of wave 1 | 2 Nox |
| 3 | 50 | 90 | last kill of wave 2 | 2 Nox + 1 Pure Nox |
| 4 | 60 | 150 | last kill of wave 3 | 2 Nox |
| 5 | 70 | 220 | Arena II | 2 Nox |
| 6 | 80 | 300 | | 2 Nox + 1 Pure Nox |

The level lands with the kill that ends a wave, so it is spent in the breather (the tree pauses
the game).

**4. What a run buys.** A minor costs 1 Nox, a major 1 Pure Nox, and every major sits two
minors from the centre. Level 2 buys the two minors to a major's door; level 3 buys the major,
so **wave 3 is played with it**; level 4 buys two more minors. Arena I ends with **6 minors and
1 major**: a few skills and one that changes how you play (the phase's "done when").

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Imp XP | `enemies.imp.xp` | 10 | | Rule 1: 4 fireballs × 2.5 |
| Hellhound XP | `enemies.hellhound.xp` | 15 | | Rule 1: 6 fireballs × 2.5 |
| XP for level 2 | `economy.xpFirstLevel` | 40 | | Rule 3: exactly Arena I's wave 1 |
| XP step per level | `economy.xpLevelStep` | 10 | | Rule 3: one level per wave early, slower later |
| Nox per level | `economy.noxPerLevel` | 2 | | Two minors a level |
| Pure Nox every N levels | `economy.pureNoxEveryLevels` | 3 | | Levels 3, 6, 9 …: one major per ~arena |
| Minor skill cost (Nox) | `economy.minorSkillCost` | 1 | | |
| Major skill cost (Pure Nox) | `economy.majorSkillCost` | 1 | | |

---

## Open tuning questions

- Does a 4-fireball Imp feel like fodder in a real fight, or too fragile next to its
  repositioning? (If too fragile: Fodder = 5 D, HP 166.)
- Is a 7 s lava wave cooldown short enough that Q is used every fight beat, not saved?
- Should the barrier block reload, or stay ammo-neutral only?

---

*Current = `assets/data/tuning.json` (run `scripts/sync_balance.ps1`; checked by `nu_tests`).*
