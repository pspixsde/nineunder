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
| Climber | 9 | 9 D − 6 = **300** | ~3.5 s (a clip and a half), longer while it flees | Walking Sludge |
| Brute | 12 | 12 D − 8 = **400** | ~5 s (two clips and the reload between them) | Scavenger Brute |
| Elite *(future)* | ~20 | ~680 | ~6–7 s, needs Q / ult | — |

The Hellhound has more HP than the Imp even though it is the scarier one, because it gives
you its own opening: the 0.7 s after a missed lunge is a Q and 3–4 shots.

**3. Enemy damage = a share of Scoriath's HP (620).** Fodder chips, hunters hurt:

| Hit | Damage | Share of his HP | Hits to kill him |
|-----|--------|-----------------|------------------|
| Imp spit (chip) | 46 | 7.4 % | 14 |
| Hellhound bite (heavy) | 84 | 13.5 % | 8 |
| Scavenger Brute slam (crushing) | 140 | 22.6 % | 5 |
| Walking Sludge strike | 70 | 11.3 % | 9 |
| Walking Sludge drop | 125 | 20.2 % | 5 |
| Barrier (absorbs 50 % of max HP = 310) | — | — | holds ~6.7 spits, ~3.7 bites or ~2.2 slams |

Standing still in the open against four Imps that all hit (one spit each per ~1.8 s) kills
him in about 6 s; a lone hound that lands every bite, in about 23 s. Moving, cover, the
barrier and Q are what close that gap.

**Arena I** is a way through eight places. Two Imps meet him first, then two more hatch. Enemies stand in most
places; more come as he clears one or breaks a toll chain: Imps out of husks, Hellhounds out of crevices. See
[Progression](#progression-v0120-playtest-18) for the roster and [Encounter](#encounter)
for the pace. The last wave at the gate has 2,050 HP, enough to reward saving the ultimate for it.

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
| Ink pool move speed × | `player.inkPoolSlow` | 0.42 | | The moment the ink has his legs; a dash ignores it |
| ...once drawn down × | `player.inkSunkSlow` | 0.3 | | Staying in costs more than crossing; a dash tears him out and starts this over |
| ...drawn down after (s) | `player.inkSinkSeconds` | 2 | | Standing still 1.4× as fast, wading 0.6×: a crossing (~1 s) barely feels it |
| Landing: speed lost | `player.landSlow` | 0.55 | | From ~3 m down; a 1.2 m terrace costs about 60 % of that |
| ...for (s) | `player.landSlowSeconds` | 0.3 | | Weight, not a punishment |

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
| Lava wave wind-up (s) | `abilities.lavaWave.windup` | 0.28 | | From the key to the wave: he rears up and plunges. Was 0.15; longer reads heavier but costs reaction time |
| Lava wave brace (s) | `abilities.lavaWave.brace` | 0.55 | | Rooted while his claws are in the ground; a dash breaks free |
| Dash (Shift) cooldown (s) | `abilities.dash.cooldown` | 5 | | Up about once per hound lunge cycle (~3 s) plus a beat |
| Dash speed (m/s) | `abilities.dash.speed` | 26 | | 3.7× his run (7): a long, fast slide you can still follow and steer (PLAYTEST #13); was 16 |
| Dash duration (s) | `abilities.dash.duration` | 0.42 | | ~9.5 m with the ease-out (was ~6.5 m); well out of a 5 m lunge and its bite |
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
| Ultimate duration (s) | `abilities.ultimate.duration` | 10 | | From the eruption on: the cast does not eat into it |
| Ultimate wind-up (s) | `abilities.ultimate.windup` | 0.5 | | From the key to the eruption; the clip is timed to it |
| Ultimate brace (s) | `abilities.ultimate.brace` | 1.15 | | Rooted and holding his fire, but nothing hurts him meanwhile; a dash breaks free |
| Ult fire interval (s) | `abilities.ultimate.fireInterval` | 0.12 | | |
| Ult reload (s) | `abilities.ultimate.reloadDuration` | 0.65 | | |
| Ult fireball damage | `abilities.ultimate.fireballDamage` | 46 | | Rule 1: 1.35 D + burn; ~220 DPS, clears a wave |
| Burn duration (s) | `abilities.burn.duration` | 2 | | Stacking |
| Burn DPS | `abilities.burn.dps` | 12 | | Rule 1: ~0.35 D/s per stack, as scorch |
| Burn tick interval (s) | `abilities.burn.tickInterval` | 0.5 | | Fewer floating numbers (v0.5) |

---

## Finisher

The only way to get HP back in a fight. It is a trade: he stands in the open for 1.8 s, can be hit all the while
and cannot cancel. An Imp that sees him lands one spit in ~1.8 s, so with one other Imp firing he still comes out
about 50 HP ahead, with two it is even, and with three, or a hound beside him, he loses HP. The timing comes from
the clips (`game/include/finisher.hpp`), not from here.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Imp or Hellhound can be finished at (× its HP) | `finisher.healthFraction` | 0.3 | | Imp 39 HP: after 3 fireballs, 2 ult shots, or Q + 1. Hellhound 60 HP |
| Reach (m) | `finisher.reach` | 3.6 | | He charges the last of it in 0.2 s |
| HP given back, Imp (× max HP) | `finisher.healFraction` | 0.15 | | 93 of 620: two spits. Grows with max HP skills |
| HP given back, Hellhound (× max HP) | `finisher.houndHealFraction` | 0.025 | | 15 or 16 of 620, for 1.2 s of standing still. Meant to be nearly worthless: only for the last Hellhound of a wave, with nothing else near |
| HP arrives over (s) | `finisher.healSeconds` | 0.6 | | From the killing blow; dying before it gives nothing |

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
| Jumps down (m) | `enemies.imp.dropHeight` | 6 | | Highest ledge it jumps down from while it hunts him; ramps stay the way up |
| First attack delay (s) | `enemies.imp.firstAttackDelay` | 0.6 | | Placed in the map |
| Wave attack delay (s) | `enemies.imp.risenAttackDelay` | 1.2 | | Out of a husk |
| Roam radius (m) | `enemies.imp.roamRadius` | 6 | | How far from home it wanders |
| Hatch duration (s) | `enemies.imp.riseDuration` | 0.7 | | Untouchable while it unfolds out of the husk |
| Spit damage | `enemies.imp.attackDamage` | 46 | | Rule 3: 7.4 % of his HP, 14 to kill him |
| Spit speed | `enemies.imp.projectileSpeed` | 32 | | 0.26 s from its desired range, 0.38 s from its farthest: a sidestep on the flash still clears it |
| Spit gravity | `enemies.imp.projectileGravity` | 16 | | |
| Spit radius (m) | `enemies.imp.projectileRadius` | 0.16 | | Matches the drawn head (0.105 m) plus its lumps |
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
| Jumps down (m) | `enemies.hellhound.dropHeight` | 6 | | At a run it goes straight off the edge |
| First attack delay (s) | `enemies.hellhound.firstAttackDelay` | 0.8 | | Placed in the map |
| Wave attack delay (s) | `enemies.hellhound.risenAttackDelay` | 0.4 | | Once it is out of its crevice; it cannot be hurt before |
| Roam radius (m) | `enemies.hellhound.roamRadius` | 6 | | |
| Bite damage | `enemies.hellhound.attackDamage` | 84 | | Rule 3: 13.5 % of his HP, 8 to kill him; once per lunge |
| Lunge distance (m) | `enemies.hellhound.lungeDistance` | 5 | | A dash (~9.5 m) clears it |
| Lunge duration (s) | `enemies.hellhound.lungeDuration` | 0.28 | | |
| Lunge recovery (s) | `enemies.hellhound.lungeRecover` | 0.7 | | Stands still after landing: Q + shots |
| Bite radius (m) | `enemies.hellhound.biteRadius` | 1 | | From its head |
| Turn rate (°/s) | `enemies.hellhound.turnRate` | 280 | | It runs where it faces and slows into a bend, so a sidestep makes it swing wide |
| Body radius (m) | `enemies.hellhound.bodyRadius` | 0.6 | | Hit volume |
| Body half-height (m) | `enemies.hellhound.halfHeight` | 0.6 | | Hit volume (1.2 m tall) |

---

## Scavenger Brute

He is neutral: he wanders about his place looking for urns, bones, coffins and empty husks, and breaks what he tries to pick
up. He fights only once Scoriath has hurt him or broken a prop within `propHearing`; out of the den he hunts at once. Shot at from afar he comes on behind his
coffin and takes a quarter of the damage from the front; Q, or getting behind him, gets round it.

Brute tier: 12 fireballs, a slam takes 22.6 % of his HP. The slowest regular enemy and the hardest hitter among them. He
drags a coffin, takes it from below, heaves it slowly up behind his right shoulder and brings it down in front of him in
0.2 s: the wind-up is the warning, the blow itself is too fast to answer. He keeps his distance between blows. The direction locks
at 70 % of the wind-up, so a late sidestep or a dash clears it; Q breaks the wind-up outright. Leaning on him is no way out:
he plants his feet and the swing takes whoever touches him, as far round as his shoulder. The
1.2 s he needs to haul the coffin back is the moment to empty a clip into him.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `enemies.brute.maxHp` | 400 | | Rule 2: 12 D − 8 (two clips; Q + 10) |
| Aggro radius (m) | `enemies.brute.aggroRadius` | 22 | | Unused: placed, he is neutral; out of the den he hunts from 40 m |
| Roam speed | `enemies.brute.roamSpeed` | 1.3 | | His `walk` clip is made for this speed |
| Chase speed | `enemies.brute.chaseSpeed` | 3.6 | | Half of Scoriath's run; his `stride` clip is made for this speed |
| Wind-up range (m) | `enemies.brute.attackRange` | 2.5 | | Barely more than `slamStand`, so the first blow comes from where all the others do. Step (1.2) + reach (3.1) leave 1.8 m for whoever backs away |
| Attack interval (s) | `enemies.brute.attackInterval` | 1 | | From the end of the recovery to the next wind-up; a slam cycle is ~3.6 s |
| Windup duration (s) | `enemies.brute.windupDuration` | 1.2 | | He changes his grip (0.45 s), then lifts; Q cancels it. As long as his `slam_windup` clip |
| Windup flash (s) | `enemies.brute.windupFlashDuration` | 1.2 | | |
| Jumps down (m) | `enemies.brute.dropHeight` | 6 | | He gathers on the edge first and needs 0.85 s after the landing |
| First attack delay (s) | `enemies.brute.firstAttackDelay` | 0.8 | | Placed in the map |
| Wave attack delay (s) | `enemies.brute.risenAttackDelay` | 0.4 | | Once he is out of the den |
| Roam radius (m) | `enemies.brute.roamRadius` | 13 | | He walks his whole place, never out of it |
| Slam damage | `enemies.brute.attackDamage` | 140 | | Rule 3: 22.6 % of his HP, 5 to kill him |
| Slam step (m) | `enemies.brute.lungeDistance` | 1.2 | | He steps into the blow, at most this far and never closer than `slamStand` |
| Slam duration (s) | `enemies.brute.lungeDuration` | 0.2 | | The coffin lands at the end of it. As long as his `slam` clip |
| Slam recovery (s) | `enemies.brute.lungeRecover` | 1.2 | | Bent over the coffin: Q + a clip |
| Slam reach (m) | `enemies.brute.slamReach` | 3.1 | | Where the coffin's far end lies, measured from him |
| Slam radius (m) | `enemies.brute.slamRadius` | 0.9 | | Half the width of the strip it hits |
| Slam stand (m) | `enemies.brute.slamStand` | 2.3 | | How far from Scoriath he strikes: the middle of the coffin lands on him. Between blows he stays there |
| Knockback share | `enemies.brute.knockback` | 0.4 | | How far Q moves him: 1 = like an Imp |
| Turn rate (°/s) | `enemies.brute.turnRate` | 150 | | He comes round slowly: circle him |
| Hears a prop break (m) | `enemies.brute.propHearing` | 15 | | Any prop Scoriath breaks this near makes him hostile |
| Shield from (m) | `enemies.brute.shieldRange` | 6 | | Hit by a shot from at least this far, he takes cover (0.5 s, standing) |
| Shield down (m) | `enemies.brute.shieldDrop` | 4.5 | | He lowers it here (0.45 s, standing) and strikes with it |
| Shield hold (s) | `enemies.brute.shieldSeconds` | 2.5 | | After the last shot that hit him |
| Shield damage share | `enemies.brute.shieldDamage` | 0.25 | | Of a shot within 70° of his front; it does not set him burning. Q ignores the shield and breaks it |
| Shield speed | `enemies.brute.shieldSpeed` | 3 | | Slower than his chase (3.6) |
| Body radius (m) | `enemies.brute.bodyRadius` | 0.96 | | Hit volume |
| Body half-height (m) | `enemies.brute.halfHeight` | 1.5 | | Hit volume and model scale |

---

## Walking Sludge

Arena II's climber: a heap of brain, bile and flesh that hangs from ceilings and walls;
`--test-enemy sludge` puts one under a ceiling. Nine fireballs: tougher than the small ones, no tank.

Up there it keeps still and strikes from up to `attackRange` with a tentacle that stretches across the hall. Every 30 % of
its HP it loses it breaks off and crawls away, best to where something stands between them. Below 45 % it comes for him
along the ceiling, lets go and falls on him (off a wall it leaps), and does not climb again: from then on it lashes, sweeps and claws from close by.
Q and the ground abilities do not reach it while it hangs. Killed up there, it falls dead and hits nobody.

Shot at from the start it has time for one or two strikes before it drops. What costs him is the drop
(125): it is warned of by 0.55 s in which it pulls its feet out of the ceiling, and takes a dash.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `enemies.sludge.maxHp` | 300 | | Rule 2: 9 D − 6 (a clip and a half) |
| Aggro radius (m) | `enemies.sludge.aggroRadius` | 24 | | Measured through the air while it hangs |
| Roam speed | `enemies.sludge.roamSpeed` | 1.3 | | Its `walk` and `cling_walk` clips are made for this speed |
| Chase speed | `enemies.sludge.chaseSpeed` | 3.4 | | Its `run` and `cling_run` clips are made for this speed. Half of Scoriath's run |
| Strike range (m) | `enemies.sludge.attackRange` | 13 | | It strikes from here on in (an Imp: 11), or from as near as the walls let it after 1.1 s |
| Attack interval (s) | `enemies.sludge.attackInterval` | 1.5 | | After the recovery: × 0.8–1.3 up there, × 0.25–0.6 on the ground |
| Strike wind-up (s) | `enemies.sludge.windupDuration` | 0.75 | | As long as its `cling_windup` clip. It follows him for the first 68 %, then the line is fixed: step aside |
| Windup flash (s) | `enemies.sludge.windupFlashDuration` | 0.75 | | |
| Jumps down (m) | `enemies.sludge.dropHeight` | 0 | | Unused: it drops from anywhere, by its own rules |
| First attack delay (s) | `enemies.sludge.firstAttackDelay` | 0.9 | | |
| Wave attack delay (s) | `enemies.sludge.risenAttackDelay` | 0.9 | | |
| Roam radius (m) | `enemies.sludge.roamRadius` | 5 | | Along the ceiling, round the place it hung itself up at |
| Strike damage | `enemies.sludge.attackDamage` | 70 | | Rule 3: 11.3 % of his HP, 9 to kill him |
| Strike reach (m) | `enemies.sludge.strikeReach` | 17 | | How far the tentacle stretches; it goes on 2.5 m behind him, or until something stops it |
| Strike radius (m) | `enemies.sludge.strikeRadius` | 0.85 | | From the middle of the tentacle to the middle of him |
| Flees after | `enemies.sludge.fleeShare` | 0.3 | | Of its HP lost since it last did: it breaks off and crawls away, behind something if there is anything |
| Flee speed | `enemies.sludge.fleeSpeed` | 4.8 | | Also how it comes for him at the end |
| Flees for (s) | `enemies.sludge.fleeSeconds` | 1.9 | | Less when it gets there sooner |
| Lets go below | `enemies.sludge.dropShare` | 0.45 | | Of its HP: from here on it only wants to be over him, and throws itself down |
| Lets go within (m) | `enemies.sludge.dropRange` | 9 | | On the ground, from right under it. After 3.5 s it lets go from wherever it is |
| Drop push (m/s) | `enemies.sludge.dropPush` | 4 | | Off a ceiling it kicks itself down: 0.6 s from 7 m up, after 0.55 s in which it pulls its feet out. Off a wall it leaps in an arc, up to 12 m/s fast |
| Drop radius (m) | `enemies.sludge.dropRadius` | 2.4 | | It aims ahead of him and still bends its fall until 0.35 s before it lands; a dash clears it |
| Drop damage | `enemies.sludge.dropDamage` | 125 | | Rule 3: 20.2 % of his HP, 5 to kill him |
| Lash range (m) | `enemies.sludge.lashRange` | 4.3 | | On the ground: the club comes down over its head |
| Lash radius (m) | `enemies.sludge.lashRadius` | 0.8 | | Half the width of the strip it hits |
| Lash damage | `enemies.sludge.lashDamage` | 95 | | Rule 3: 15.3 % of his HP, 7 to kill him |
| Lash wind-up (s) | `enemies.sludge.lashWindup` | 0.68 | | As long as its `lash_windup` clip |
| Sweep reach (m) | `enemies.sludge.sweepReach` | 3.5 | | From its right side round to its left, not behind it |
| Sweep damage | `enemies.sludge.sweepDamage` | 80 | | Rule 3: 12.9 % of his HP, 8 to kill him |
| Sweep wind-up (s) | `enemies.sludge.sweepWindup` | 0.58 | | As long as its `sweep_windup` clip |
| Claw range (m) | `enemies.sludge.clawRange` | 2.3 | | Whoever stands right in front of its maw |
| Claw damage | `enemies.sludge.clawDamage` | 48 | | Rule 3: 7.7 % of his HP, 13 to kill him |
| Claw wind-up (s) | `enemies.sludge.clawWindup` | 0.38 | | As long as its `claw_windup` clip |
| Knockback share | `enemies.sludge.knockback` | 0.35 | | How far Q moves it on the ground: 1 = like an Imp |
| Turn rate (°/s) | `enemies.sludge.turnRate` | 170 | | |
| Body radius (m) | `enemies.sludge.bodyRadius` | 1 | | Hit volume |
| Body half-height (m) | `enemies.sludge.halfHeight` | 0.95 | | Hit volume, and how far its middle hangs from the ceiling |

---

## Unbound Wardens

Each takes 48 base fireballs. One twin presses Scoriath while the other works round to the far side
of him; after every blow they change places, and their blows never land within `strikeGap` of each other.

- **Sweep:** short wind-up, then he shoots forward and the axe is across in 0.12 s. It starts from up to `sweepRange` away.
  Dodge on the wind-up: once the blow starts it is too late. Running does not get him clear, a dash in the first 0.35 s does.
- **Chop:** long wind-up, the hardest hit in the arena. Its line locks for the last 30 % of the wind-up; then it lands in 0.10 s.
- **Kick:** no wind-up and no way out for whoever comes within `kickRange`, on any side. Little damage, but it throws him
  `kickShove` metres onto his back; he is on his feet again after 1.7 s. The barrier takes the damage, not the throw. While he is down,
  and for 0.35 s after, nothing hurts him. In his own wind-up or recovery the Warden does not kick: that is the time to be close.
- **Chain snare:** if he keeps more than `snareNear` metres away for 0.8 s, one of them drives his axe into the ground, whirls three
  chains over his head for a second and throws them where Scoriath will be. They do not follow him: stopping, turning or a dash
  after the throw gets clear, running straight on does not. Caught, he stands bound for 1.3 s and bursts them. Nothing else can
  hurt him in that time, nor for 0.4 s after; the barrier breaks the chains. It takes the Warden 2.65 s, without his axe: a stagger
  ends it, and he does not kick meanwhile.
- **Lantern:** empty at the start. Raised, it draws in shots from the front, one flame for each (two for
  Pyroclasm's). With two or more in it he raises it again and they come back from all round him.
  Q or a stagger makes him drop it; from behind or the side it catches nothing.
- **The survivor** drinks his brother's fire: HP back up to `enrageHeal`, a full lantern that refills by
  itself, faster on his feet than Scoriath and faster with his axe, and a backhand after every sweep. The backhand does not
  lunge like the sweep: a dash back or aside in the first 0.3 s of the wind-up gets clear of both.

Swings follow the [authored clips](docs/CHARACTERS.md#unbound-warden-chr_warden-chr_warden_twin--the-gaoler-and-his-mirror-image).

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP per twin | `enemies.warden.maxHp` | 1632 | | |
| Body radius (m) | `enemies.warden.bodyRadius` | 1.25 | | |
| Body half-height (m) | `enemies.warden.halfHeight` | 2 | | Hit volume and model scale |
| Chase speed (m/s) | `enemies.warden.chaseSpeed` | 6.4 | | |
| Turn rate (degrees/s) | `enemies.warden.turnRate` | 160 | | |
| Knockback share | `enemies.warden.knockback` | 0.15 | | |
| XP per twin | `enemies.warden.xp` | 190 | | |
| Grace after emergence (s) | `enemies.warden.firstAttackDelay` | 1.2 | | |
| Rest after recovery (s) | `enemies.warden.attackInterval` | 0.85 | | |
| Circle of the other twin (m) | `enemies.warden.ringRadius` | 5.4 | | |
| Between their two blows (s) | `enemies.warden.strikeGap` | 0.45 | | |
| Chop range (m) | `enemies.warden.attackRange` | 4.2 | | He starts it from here |
| Chop wind-up (s) | `enemies.warden.windupDuration` | 1.35 | | |
| Chop damage | `enemies.warden.attackDamage` | 190 | | Rule 3: 30.6 % of his HP, 4 to kill him |
| Chop reach (m) | `enemies.warden.slamReach` | 4.4 | | He steps 1 m into it |
| Chop half-width (m) | `enemies.warden.slamRadius` | 1 | | |
| Sweep range (m) | `enemies.warden.sweepRange` | 7.6 | | He starts it from here |
| Sweep wind-up (s) | `enemies.warden.sweepWindup` | 0.55 | | |
| Sweep or backhand damage | `enemies.warden.sweepDamage` | 105 | | 16.9 % of his HP |
| Sweep radius (m) | `enemies.warden.sweepReach` | 5.3 | | |
| Sweep lunge, at most (m) | `enemies.warden.sweepLunge` | 6.5 | | He ends it about an axe's length from him |
| Kick range (m) | `enemies.warden.kickRange` | 2.9 | | |
| Kick damage | `enemies.warden.kickDamage` | 30 | | |
| Kick throw (m) | `enemies.warden.kickShove` | 7.5 | | |
| Between kicks (s) | `enemies.warden.kickInterval` | 4 | | The other twin waits 40 % of it too |
| Snare from (m) | `enemies.warden.snareNear` | 10 | | Closer in he does not throw it... |
| Snare up to (m) | `enemies.warden.snareFar` | 24 | | ...nor from farther off |
| Snare speed (m/s) | `enemies.warden.snareSpeed` | 21 | | 0.5 s from 10 m, 1 s from 21 m |
| Snare catches within (m) | `enemies.warden.snareRadius` | 0.6 | | Of his body; its chains look wider than that |
| Snare damage | `enemies.warden.snareDamage` | 25 | | 4 % of his HP: what costs him is the 1.6 s |
| Between snares (s) | `enemies.warden.snareInterval` | 9 | | The other twin waits half of it |
| Lantern from (m) | `enemies.warden.guardRange` | 9 | | Farther off than this he raises it to drink... |
| Lantern up to (m) | `enemies.warden.guardFar` | 14 | | ...but from beyond this he runs at him first |
| Lantern closer in (chance/s) | `enemies.warden.guardChance` | 0.08 | | |
| Walk behind it (m/s) | `enemies.warden.guardSpeed` | 1.4 | | His `guard_walk` clip is made for this speed |
| Lantern up, at most (s) | `enemies.warden.guardSeconds` | 5 | | |
| His brother keeps off for (s) | `enemies.warden.guardAlone` | 2.8 | | He goes round behind him meanwhile, out of the line of fire |
| Between lanterns (s) | `enemies.warden.guardInterval` | 8 | | 2 s if there is something in it to spill |
| Pull on shots (m) | `enemies.warden.lanternReach` | 7 | | |
| Flames it holds | `enemies.warden.lanternCharges` | 9 | | |
| Flame damage | `enemies.warden.flameDamage` | 30 | | All nine: 270 |
| Flame speed (m/s) | `enemies.warden.flameSpeed` | 15.5 | | |
| Flame turn rate (degrees/s) | `enemies.warden.flameTurn` | 155 | | |
| Flame hunts him for (s) | `enemies.warden.flameHunt` | 0.75 | | Then it flies on straight: dash once they turn on him |
| Survivor: chase multiplier | `enemies.warden.enrageSpeed` | 1.2 | | |
| Survivor: wind-up share | `enemies.warden.enrageWindup` | 0.78 | | |
| Survivor: recovery and rest share | `enemies.warden.enrageRest` | 0.55 | | |
| Survivor: healed up to (share of HP) | `enemies.warden.enrageHeal` | 0.5 | | |
| Survivor: seconds per new flame | `enemies.warden.enrageRefill` | 1.6 | | |

---

## Swarmers and their nest

Three nests stand in Arena II; proposed numbers, not yet checked by hand. One fireball kills a swarmer, if it hits: the work is in
hitting it. A bite is small (3.2 % of his HP) and only three of them attack at once. In `nu_tests`, twelve of them land 2.2
bites a second on someone who stands still (dead in 14 s), and one bite in seven on someone who turns aside as each one
dives. Killing them buys time, killing the nest ends it. Q clears a lane through those in front of him.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Swarmer HP | `enemies.swarmer.maxHp` | 30 | | Rule 2: 1 D − 4. An ultimate shot, Q and the Barrier's nova kill it too |
| Swarmer body radius (m) | `enemies.swarmer.bodyRadius` | 0.42 | | Hit volume, more than there is of it: it never holds still |
| Swarmer body half-height (m) | `enemies.swarmer.halfHeight` | 0.36 | | Hit volume |
| Flight speed (m/s) | `enemies.swarmer.chaseSpeed` | 8.5 | keep > 7 | On its way to him; he cannot outrun it |
| Dives from (m) | `enemies.swarmer.attackRange` | 5.5 | | |
| Attack interval (s) | `enemies.swarmer.attackInterval` | 3.6 | | Of each one, ±25 % |
| Warning (s) | `enemies.swarmer.windupDuration` | 0.4 | | Hangs back, jaws wide, red outline, `swarmer_rear`; the dive is aimed after 62 % of it |
| Bite damage | `enemies.swarmer.attackDamage` | 20 | | Rule 3: 3.2 % of his HP, 31 to kill him |
| Bite reach (m) | `enemies.swarmer.biteRadius` | 0.62 | | From the middle of its body |
| Nest HP | `enemies.nest.maxHp` | 540 | | 16 D − 4. Standing still to shoot it, with the swarm out, is the risk |
| Nest body radius (m) | `enemies.nest.bodyRadius` | 1.15 | | Hit volume |
| Nest body half-height (m) | `enemies.nest.halfHeight` | 1.55 | | Hit volume (3.1 m tall) |
| Nest wakes within (m) | `enemies.nest.aggroRadius` | 13 | | Or as soon as he hurts it |
| Burst | `swarm.burst` | 12 | | How many come out as it wakes... |
| Burst (s) | `swarm.burstSeconds` | 1.6 | | ...in so long |
| Followers | `swarm.follow` | 3 | | Two or three more... |
| Followers every (s) | `swarm.followEvery` | 5 | | ...this often, ±20 %, until the nest is destroyed |
| Most of one nest alive | `swarm.alive` | 16 | | No more come out while so many are |
| Last ones | `swarm.last` | 3 | | Two or three crawl out of the wreck |
| Leash (m) | `swarm.leash` | 34 | | Farther off than this... |
| Forgets after (s) | `swarm.forget` | 5 | | ...for so long, they fly home and the nest sleeps |
| Attack at once | `swarm.divers` | 3 | | The knob for how hard a swarm hits |
| Ring (m) | `swarm.ring` | 3.1 | | How far off him they circle, 0.8 to 1.35 times this |
| Dart speed (m/s) | `swarm.dartSpeed` | 11 | | From one place in the ring to the next |
| Dive speed (m/s) | `swarm.diveSpeed` | 14.5 | | His dash is faster |
| Thrust (m/s²) | `swarm.thrust` | 48 | tune by feel | Lower: heavier, wider bends. Higher: twitchier |

---

## Velmora

The ruler of Arena II, fought in her chamber; proposed numbers, not yet checked by hand. She never leaves her wall, so what
decides it is where he stands and what he shoots at. Eleven eyes watch over her: six big, five small. A shot into one is
worth 1.7, one into her shell 0.4 while any eye is left and 1.25 once none is, or while she lies open. By the sums: 51 shots
burst every eye and take 2950 of her HP, 53 more end it. That is a minute without a miss. The scripted aim, standing still,
needed more than two: it could not see the eyes on her flanks from where it stood, and the six souls gave her back 1092 HP (21 %).

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Velmora HP | `enemies.velmora.maxHp` | 5200 | | A Warden has 1632 |
| Velmora reach of area damage (m) | `enemies.velmora.bodyRadius` | 9.5 | | Out from the wall: what bursts nearer than this reaches her |
| Velmora half-height (m) | `enemies.velmora.halfHeight` | 7.5 | | Shots meet her as she is posed, not this |
| Velmora XP | `enemies.velmora.xp` | 420 | | |
| Velmora wakes within (m) | `enemies.velmora.aggroRadius` | 27 | | Or as soon as he hurts her |
| Velmora rest between blows (s) | `enemies.velmora.attackInterval` | 0.45 | | |
| Slam damage | `enemies.velmora.attackDamage` | 150 | | One scythe from above |
| Big eye HP | `velmora.eyeHp` | 190 | | 6 D. One of the two on her breast: she slumps and lies open for 5.7 s |
| Small eye HP | `velmora.smallEyeHp` | 95 | | 3 D |
| Shot into an eye (×) | `velmora.eyeDamage` | 1.7 | | |
| Shot into her shell (×) | `velmora.bodyDamage` | 0.4 | | While an eye is left |
| Shot while she lies open (×) | `velmora.openDamage` | 1.25 | | Slumped, in a panic, or blind |
| Slam radius (m) | `velmora.blowRadius` | 2.3 | | |
| Crush radius (m) | `velmora.crushRadius` | 3.4 | | Each of the two |
| Crush damage | `velmora.crushDamage` | 190 | | Both scythes |
| Sweep damage | `velmora.sweepDamage` | 110 | | Flat across the room: the blade itself hits |
| Sweep throws him (m) | `velmora.sweepShove` | 5 | | |
| Pierce damage | `velmora.pierceDamage` | 140 | | Her longest reach |
| Stomp damage | `velmora.stompDamage` | 100 | | For one who stands at her feet |
| Bite damage (Velmora) | `velmora.snapDamage` | 130 | | For one who stands right before her |
| Lightning damage | `velmora.boltDamage` | 80 | | Also strikes wherever her scythes do not reach |
| Lightning radius (m) | `velmora.boltRadius` | 1.9 | | |
| Lightning warning (s) | `velmora.boltDelay` | 1 | | Light on the ground first |
| Lightning every (s) | `velmora.boltEvery` | 0.42 | | While she rides the storm |
| Storm's pull (m/s) | `velmora.wind` | 2 | | Towards her; not in a dash |
| Storm every (s) | `velmora.stormEvery` | 24 | | From 90 % HP on; 0.7 of it in her rage |
| Drinks souls every (s) | `velmora.drainEvery` | 26 | | Below 80 % HP, while one of the six is left |
| Healed per soul (share of HP) | `velmora.soulHeal` | 0.035 | | He can break them first |
| Rage from (share of HP) | `velmora.rageShare` | 0.5 | | |
| Rage pace (×) | `velmora.ragePace` | 1.25 | | Wind-ups and recoveries |

---

## Bodies

What he walks into when he walks into someone. **Heavy** (Brutes, Wardens): solid, he slides round them. **Light** (Imps,
Hellhounds): shouldered aside, never in his way. A dash goes through all of them.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Heavy up to this knockback share | `bodies.heavyKnockback` | 0.5 | | Against each enemy's `knockback`: Brute 0.4, Warden 0.15 |
| Brushing distance (m) | `bodies.touch` | 0.3 | | Round a heavy body. A Brute's slam also catches who stands this close |
| His speed along a heavy one | `bodies.heavySlow` | 0.5 | | Slow enough that a Brute (150°/s) and a Warden (160°/s) turn with him |
| His speed through light ones | `bodies.lightSlow` | 0.72 | | The slowest any swarm can make him |
| Light ones go aside (m/s) | `bodies.shoveSpeed` | 9 | | In a dash as fast as he comes |
| Eased out of a heavy one (m/s) | `bodies.easeSpeed` | 6 | | |
| A heavy one steps back (m/s) | `bodies.yieldSpeed` | 2.5 | | So that it cannot pin him to a wall |

---

## Encounter

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Breather after a wave (s) | `encounter.waveBreather` | 2.2 | | |
| Rise telegraph (s) | `encounter.riseTelegraph` | 1.9 | | Husks crack and shake, eyes burn in the crevices |
| Rise stagger (s) | `encounter.riseStagger` | 0.8 | | Between enemies in each group |
| Wave capacity | `encounter.waveCapacity` | 5 | | Includes enemies still on their way out |
| Reinforce at | `encounter.reinforceAt` | 2 | | Survivors left when the next group is called |
| Gate opening (s) | `encounter.gateOpenSeconds` | 3 | | |

---

## Breakable props

Only Scoriath's attacks break things. A hit in the second half of its count shows the cracked or bent model.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Ink urn (hits) | `breakables.urnHits` | 2 | | The first leaves it cracked and leaning. A dash goes straight through |
| Bone pile (hits) | `breakables.bonesHits` | 1 | | |
| Husk (hits) | `breakables.huskHits` | 2 | | |
| Tally slab (hits) | `breakables.tallyHits` | 3 | | |
| Brazier (hits) | `breakables.brazierHits` | 4 | | Puts its fire and light out |
| Cage (hits) | `breakables.cageHits` | 5 | | |
| Coffin (hits) | `breakables.coffinHits` | 3 | | |
| Lava wave counts as (hits) | `breakables.waveHits` | 3 | | |
| Pyroclasm burst counts as (hits) | `breakables.blastHits` | 2 | | On top of the shot itself |
| Barrier nova counts as (hits) | `breakables.novaHits` | 2 | | |
| Pieces lie around (s) | `breakables.shardSeconds` | 7 | | Then they sink; a low pile stays |
| Ink urn (XP) | `breakables.urnXp` | 1 | | XP: *Progression*, rule 5. Only for what he breaks himself |
| Bone pile (XP) | `breakables.bonesXp` | 1 | | |
| Husk, empty (XP) | `breakables.huskXp` | 1 | | A full one pays nothing: the Imp in it does |
| Tally slab (XP) | `breakables.tallyXp` | 1 | | |
| Brazier (XP) | `breakables.brazierXp` | 1 | | |
| Cage (XP) | `breakables.cageXp` | 2 | | Five hits |
| Coffin (XP) | `breakables.coffinXp` | 2 | | |

---

## Feel / juice

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Hitstop light (s) | `feel.hitstopLight` | 0.035 | tune by ear | Fireball, the ultimate's too. Only the world stands still: he and the camera move on |
| Hitstop heavy (s) | `feel.hitstopHeavy` | 0.055 | tune by ear | Lava wave (once per wave), Pyroclasm, nova, Cinder Rush |
| Camera pitch kick light (°) | `feel.cameraKickLight` | 0.55 | | Picture only: the aim never moves. Eases in and out; dips never add up |
| Camera pitch kick heavy (°) | `feel.cameraKickHeavy` | 1.1 | | |
| Gap between full light hits (s) | `feel.hitGap` | 0.3 | | Under his own 0.32 s: normal fire always lands in full. Faster hits (the ultimate, 0.12) dip the view less and do not stop the world again. Heavy hits closer together than this, like a dash through a pack, also count as one |
| Hit flash (s) | `feel.hitFlash` | 0.18 | | Damage flash (red-ish) |
| Corpse hold (s) | `feel.corpseHold` | 1 | | After the fall finishes |
| Corpse sink (s) | `feel.corpseSink` | 0.8 | | Time to disappear below the floor |
| Footfall camera dip (°) | `feel.footfallKick` | 0.35 | tune by feel | Each of his steps (v0.13 heavier body; was 0.18) |
| Footfall ash motes | `feel.footfallAsh` | 9 | | Puffed at the planted foot (was 5, under the capsule) |
| Camera shake at full strength (°) | `feel.shakeDegrees` | 1.8 | | Picture only, the aim never moves. 0 turns it off. Was 2.2, and twice as fast |
| Camera shake fade (strength/s) | `feel.shakeFade` | 1.5 | | |
| Shake, claws or fists on the ground (0..1) | `feel.shakeSlam` | 0.5 | | Felt as its square: a quarter of full |
| Shake, lava wave (0..1) | `feel.shakeWave` | 1 | | Rumbles on while the wave rolls |
| Hitstop, finisher (s) | `feel.hitstopFinisher` | 0.09 | tune by feel | The killing blow |
| Shake, finisher (0..1) | `feel.shakeFinisher` | 0.75 | tune by feel | The Imp hits the ground; the blow, the grab and a Hellhound get less |
| HUD scale default | — | 1.5 | 1.25–1.75 | Settings → General (not in tuning.json) |

---

## Progression (v0.12.0, PLAYTEST #18)

Kills give **XP**; levels give **Nox** (minor skills) and, every third level, a **Pure Nox**
(major skills). Level, XP, Nox and skills reset every run (PLAYTEST Q7). Planned on paper
first, from the stat model above; `nu_tests` ("Arena I pace") checks the result against the
shipped map.

**1. XP = 2.5 per fireball an enemy takes to kill.** Its XP is the work it costs, not how scary
it is: Imp (4 fireballs) **10**, Hellhound (6) **15**. Scavenger Brute (12) **30**. An Unbound
Warden (48) would be 120; the boss pays **190**, so that beating both gives level 12 and its Pure Nox.

**2. Arena I** gives 645 XP before the boss. The first two fights each
pay a level, so the first major can be ready for the Brute in the Weighing Court. The two wings can be
taken in either order. That gives a budget of 16 Nox and 3 Pure Nox before the den opens; both Wardens bring it to 22 and 4. Whoever he
runs past stays behind, and so does the XP.

| Place | Imps | Hounds | Brutes | XP | Total XP | Level |
|-------|------|--------|--------|----|----------|-------|
| The Tally Road | 4 | 0 | 0 | 40 | 40 | 2 |
| The Drowned Colonnade | 5 | 3 | 0 | 95 | 135 | 3 |
| The Weighing Court | 2 | 1 | 1 | 65 | 200 | 4 |
| The Long Wait (west wing) | 5 | 3 | 0 | 95 | 295 | 5 |
| The Collectors' Yard (east wing) | 1 | 4 | 1 | 100 | 395 | 7 |
| The Pilgrims' Stair | 2 | 1 | 1 | 65 | 460 | 7 |
| The Threshold | 5 | 3 | 3 | 185 | 645 | 9 |

- **Six Brutes, never two new things at once.** One each walks the Weighing Court, the Yard and the Stair from the start, so he sees them before
  he fights them. Only the Threshold sends them in waves, one and then two, out of the den.
- **Full husks.** 28 of the husks hold an Imp; the waves use 12. A wave takes the full ones nearest to him that he isn't standing beside. An Imp he
  breaks out early is one more to fight as long as enough full husks are left for the wave; after that the wave is one smaller each. So at most 16 come on top.
- **The reward for all 16** is 160 XP: one level, 2 Nox and up to 16 finishers. It buys one more minor or two, not a build. Husks close to
  the next enemies make it a risk.

**3. XP to the next level = 40 + 10 × (level − 1).** Every level pays 2 Nox. The curve is the one from v0.12: the pace of
levels was right, but a level bought two of the 20 minors, so by the den he owned nearly all of them.

**4. The budget buys a build, not the tree.** All minors cost 52 Nox and all majors 12 Pure Nox, over three times what Arena I
pays before the den. By then he can have

- **one branch to its end**: 9–11 Nox, both of its majors, and 5–7 Nox left for another; or
- **the near major of three branches**: 4–5 Nox and 1 Pure Nox each.

**5. Breaking everything is worth one level.** Whatever he smashes himself pays 1 XP, a cage or a coffin 2: 179 XP in all of Arena I, so 2 Nox for whoever goes
round and breaks every last urn. Full husks pay nothing (their Imp does), nor do the toll chains' anchors (he has to). Together with all 16 spare Imps it
stays under the fourth Pure Nox before the den (level 12), which needs 345.

The first minor is there at level 2, the first major by level 4. After that he saves: following a branch, at most six of the
eight level-ups before the den end in a purchase. The tree pauses the game, so the HUD calls him there only when
his Nox pays for any minor beside him: at levels 2, 3, 5, 7 and 9 if he buys what he can each time. What he has looked at and left, it does not
repeat until more comes in. `nu_tests` plays all four branches through.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Imp XP | `enemies.imp.xp` | 10 | | Rule 1: 4 fireballs × 2.5 |
| Hellhound XP | `enemies.hellhound.xp` | 15 | | Rule 1: 6 fireballs × 2.5 |
| Scavenger Brute XP | `enemies.brute.xp` | 30 | | Rule 1: 12 fireballs × 2.5 |
| Swarmer XP | `enemies.swarmer.xp` | 2 | | Rule 1: 1 fireball. Only the first burst of a nest pays: what follows would never end |
| Nest XP | `enemies.nest.xp` | 40 | | Rule 1: 16 fireballs × 2.5. With its first burst: 64 |
| Walking Sludge XP | `enemies.sludge.xp` | 22 | | Rule 1: 9 fireballs × 2.5 |
| XP for level 2 | `economy.xpFirstLevel` | 40 | | Rule 3: exactly Arena I's first fight |
| XP step per level | `economy.xpLevelStep` | 10 | | Rule 3: one level per wave early, slower later |
| Nox per level | `economy.noxPerLevel` | 2 | | One cheap minor, or half a dear one |
| Pure Nox every N levels | `economy.pureNoxEveryLevels` | 3 | | Levels 3, 6, 9 …: three before the den, a fourth from the boss |

---

## Skills (v0.12.0, PLAYTEST #17)

The tree lives in `assets/data/skill_tree.json`, prices included. Four branches (Pyre, Magma, Ash, Ward), 20 minors and 8
majors, and one **passive** that is his from the start. The passive belongs to the character, so it comes with his tree;
another character's file has another. Scoriath's is the [finisher](#finisher).

**1. 1 Nox = 5 % worth.** Worth is how much better a number gets, times how much of a fight that number is:

| Number | Share of a fight | Why |
|--------|------------------|-----|
| Sustained fire (damage, clip, reload) | 1 | The main source of damage, always there |
| Max HP | 1 | The barrier and the finisher grow with it |
| Ultimate (damage, how often) | 0.5 | ~220 DPS for 10 of every 45 s is ~49 DPS, against 66 of plain fire |
| Lava wave (how often) | 0.5 | 68 on two or three enemies every 7 s, and it breaks attacks. Its damage alone 0.4, its area 0.25 |
| Barrier (absorb, how often) | 0.5 | 310 HP every 16 s next to 620 of his own. How long it lasts 0.3 |
| Dash (how often, how far) | 0.4 | Escape, not damage |
| Scorch trail (damage, how long) | 0.2 | Only what follows him feels it |

The price is the worth ÷ 5, rounded. The two minors that switch on a behaviour cost 2. `nu_tests` works the prices out again.

**2. What he pays for, he feels.** A minor that adds damage or HP takes a shot off a kill or adds a blow to his life. (Until now
the rule was the opposite: both fireball minors together changed nothing on an Imp or a hound.) The card beside the node works out which.

**3. The passive stays in reach.** No sum of minors lets plain hits skip past an Imp's weak window: with +27 % fireball damage
three shots would kill it outright, and he could never tear it apart. That is why there is one fireball minor, at +18 %.

**4. Percentages on one number add up and apply to the base** (+10 % and +15 % = +25 %). Flat amounts are added after.

| Minor | Cost | Effect | Worth | What it means |
|-------|------|--------|-------|---------------|
| Quick Hands | 2 | Reload −20 % (1.5 → 1.2 s) | 11 % | 66 → 73 DPS |
| Deep Clip | 2 | Clip +2 (6 → 8) | 10 % | Two Imps to a clip |
| Hotter Coals | 4 | Fireball damage +18 % (34 → 40) | 18 % | Hellhound 6 → 5, Brute 12 → 10, Warden 48 → 41 |
| White Heat | 3 | Ultimate fireball +30 % (46 → 60) | 15 % | In the ultimate: Hellhound 5 → 4, Brute 9 → 7 |
| Stone Hide | 2 | Max HP +10 % | 10 % | One more spit, bite or axe blow |
| Quick Flow | 3 | Q cooldown −1.5 s (7 → 5.5) | 14 % | Q every fight beat |
| Long Flow | 3 | Q range +3 m, end width +1.5 m | 15 % | 60 % more ground: the back of a pack |
| Basalt Hide | 3 | Max HP +15 % | 15 % | With Stone Hide 620 → 775: a sixth Brute slam |
| Directional Dash | 2 | Behaviour, and turning +60 °/s | — | Judged, not computed |
| Short Breath | 3 | Dash cooldown −1.25 s (5 → 3.75) | 13 % | With Restless Embers 3.25, never below 3 |
| Long Stride | 2 | Dash duration +0.1 s | 10 % | About 2 m more ground |
| Lingering Ash | 3 | Scorch trail +2 s (3 → 5) | 13 % | Still there when the hound comes round |
| Barrier Reload | 2 | Behaviour | — | A reload saved per barrier |
| Thick Ward | 3 | Barrier absorbs +15 % of max HP (50 → 65 %) | 15 % | Two more spits, or one more bite |
| Quick Ward | 2 | Barrier cooldown −3 s (16 → 13) | 12 % | With Restless Embers 11.5 |
| Long Ward | 2 | Barrier +1.5 s (4 → 5.5) | 11 % | Never up more than half the time |
| Searing Flow | 4 | Q damage +45 % (68 → 99) | 18 % | Q + 1 fireball kills an Imp, Q + 3 a Hellhound |
| Cinder Soles | 2 | Scorch damage +50 % (12 → 18) | 10 % | Molten Wake burns with it |
| Restless Embers | 2 | Dash cooldown −0.5 s, barrier −1.5 s | 10 % | |
| Kiln Breath | 3 | Ultimate cooldown −10 s (45 → 35) | 14 % | One more ultimate in a long arena |

| Major | Cost | Why that much |
|-------|------|---------------|
| Pyroclasm | 1 | A sixth more damage on one enemy, a fireball's worth to everything beside it |
| Molten Wake | 1 | Half a wave again on whatever stays in it, and it slows |
| Momentum | 1 | 1.5× speed for 2 of every 5 s |
| Barrier Nova | 1 | A second Q every barrier, all round him |
| Kindling | 2 | 24 burn on every hit of 34, stacking: up to +70 % on one enemy. It cost the same as Pyroclasm; now it ends the branch |
| Twin Flow | 2 | Two charges, and Q's cooldown −1.5 s. The second charge alone never added a wave per minute |
| Cinder Rush | 2 | 2 D to all he passes, and 0.5 s off the next dash for each: a pack feeds the dash |
| Returning Fire | 2 | 2 D back at the spitter, and 0.5 s off the next barrier for each blow it takes |

**Majors** are flags the game code checks; the numbers they need, in fireballs (D) so they follow
the fireball and its minors:

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Pyroclasm hit (× D) | `skills.pyroclasm.damageMul` | 2 | | The last shot of a clip: 68, Q's weight |
| Pyroclasm blast (× D) | `skills.pyroclasm.blastMul` | 1 | | On impact, around the hit |
| Pyroclasm blast radius (m) | `skills.pyroclasm.blastRadius` | 2.5 | | A tight pack, not the room |
| Molten Wake duration (s) | `skills.moltenWake.duration` | 3 | | Burns at scorch DPS while it lasts |
| Twin Flow charges | `skills.twinFlow.charges` | 2 | | Recharged one at a time by Q's cooldown |
| Cinder Rush hit (× D) | `skills.cinderRush.damageMul` | 2 | | Once per enemy per dash |
| Cinder Rush stagger (s) | `skills.cinderRush.stagger` | 0.8 | | Breaks a wind-up or a lunge |
| Cinder Rush refund (s) | `skills.cinderRush.refund` | 0.5 | | Off the dash's cooldown, per enemy hit |
| Cinder Rush reach (m) | `skills.cinderRush.reach` | 0.6 | | Added to the enemy's body radius |
| Returning Fire shot (× D) | `skills.returningFire.damageMul` | 2 | | Spit the barrier absorbs flies back |
| Returning Fire refund (s) | `skills.returningFire.refund` | 0.5 | | Off the barrier's cooldown, per blow it takes |
| Returning Fire stagger (s) | `skills.returningFire.stagger` | 0.8 | | Whatever strikes the barrier up close, also set burning |

---

## Curses

What they are: `LORE.md` → *Items and artifacts*. Names, texts, runes and where some always lie: `assets/data/curses.json`.
Two active slots (`1`, `2`), four passive ones. Effects are multiples of a fireball's damage (D = `player.fireball.damage`), so
they grow with the tree.

**1. Nox buys either.** A rank costs what a good minor costs, and the ranks are worth about what a minor is worth (5 % a Nox).
Of the 16 Nox before the den, two fusions to Restless and one to Unbroken take 8: half a tree.

**2. A run finds about ten.** Five always lie in the Arena, each Brute drops one, the rest is chance. A stone he already
carries comes up three times as often, so nearly every run gets to choose a fusion (`nu_tests` rolls 2000 runs).

**3. Burning is change, not income.** A burnt stone pays less than it cost to make.

**4. The rank is the better of the two, plus one.** So a Restless find is never worth less than a Faded one.

**5. A curse is for good.** Six places, about ten stones: taking one early costs the choice later. Burning is only for what still
lies on the ground, so a full build pays Nox and nothing else.

### Finding, fusing, burning

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Passive slots | `curses.passiveSlots` | 4 | | 1 to 4 |
| Fuse to Restless (Nox) | `curses.fuseRestless` | 2 | | A cheap minor |
| Fuse to Unbroken (Nox) | `curses.fuseUnbroken` | 4 | | The dearest minor |
| Burn a Faded one (Nox) | `curses.burnFaded` | 1 | |  |
| Burn a Restless one (Nox) | `curses.burnRestless` | 2 | |  |
| Burn an Unbroken one (Nox) | `curses.burnUnbroken` | 4 | |  |
| Hold to burn (s) | `curses.burnSeconds` | 0.7 | | Long enough not to happen by accident |
| Reach (m) | `curses.reach` | 2.3 | | To take one |
| Chance of Restless | `curses.chanceRestless` | 0.18 | |  |
| Chance of Unbroken | `curses.chanceUnbroken` | 0.03 | |  |
| Weight of one he carries | `curses.twinWeight` | 3 | | 1 = like any other |
| Brute drops one | `curses.bruteChance` | 1 | | He has collected them |
| Brute: luck | `curses.bruteLuck` | 0.12 | | Added to the chance of Restless; a quarter of it to Unbroken |
| Coffin holds one | `curses.coffinChance` | 0.16 | |  |
| Hellhound drops one | `curses.houndChance` | 0.05 | |  |
| Imp drops one | `curses.impChance` | 0.02 | |  |

### Active ones

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Stopped Count: cooldown (s) | `curses.stoppedCount.cooldown` | 32 | | Between the barrier and the ultimate |
| Stopped Count: lasts (s), Faded | `curses.stoppedCount.seconds.faded` | 2.4 | | 4 shots, 6, a whole clip |
| Stopped Count: lasts (s), Restless | `curses.stoppedCount.seconds.restless` | 3 | |  |
| Stopped Count: lasts (s), Unbroken | `curses.stoppedCount.seconds.unbroken` | 3.8 | |  |
| Stopped Count: interest, Faded | `curses.stoppedCount.interest.faded` | 0.1 | | On top of all he did meanwhile |
| Stopped Count: interest, Restless | `curses.stoppedCount.interest.restless` | 0.2 | |  |
| Stopped Count: interest, Unbroken | `curses.stoppedCount.interest.unbroken` | 0.4 | |  |
| Stopped Count: share on a Warden | `curses.stoppedCount.wardenShare` | 0.5 | | Of the time |
| Undertow: cooldown (s) | `curses.undertow.cooldown` | 18 | | About a barrier |
| Undertow: range (m) | `curses.undertow.range` | 14 | |  |
| Undertow: pulls for (s) | `curses.undertow.seconds` | 1.5 | |  |
| Undertow: pull (m/s) | `curses.undertow.pull` | 7.5 | | Heavy ones less, by their knockback |
| Undertow: catches within (m) | `curses.undertow.burst` | 3.2 | | When it shuts |
| Undertow: radius (m), Faded | `curses.undertow.radius.faded` | 6 | |  |
| Undertow: radius (m), Restless | `curses.undertow.radius.restless` | 7 | |  |
| Undertow: radius (m), Unbroken | `curses.undertow.radius.unbroken` | 8.5 | |  |
| Undertow: damage (x D), Faded | `curses.undertow.damageMul.faded` | 1.2 | | Its worth is the pack it leaves for Q |
| Undertow: damage (x D), Restless | `curses.undertow.damageMul.restless` | 1.8 | |  |
| Undertow: damage (x D), Unbroken | `curses.undertow.damageMul.unbroken` | 2.6 | |  |
| Empty Husk: cooldown (s) | `curses.emptyHusk.cooldown` | 24 | |  |
| Empty Husk: noticed within (m) | `curses.emptyHusk.notice` | 24 | |  |
| Empty Husk: blast radius (m) | `curses.emptyHusk.blastRadius` | 4 | |  |
| Empty Husk: stands (s), Faded | `curses.emptyHusk.seconds.faded` | 4 | |  |
| Empty Husk: stands (s), Restless | `curses.emptyHusk.seconds.restless` | 5 | |  |
| Empty Husk: stands (s), Unbroken | `curses.emptyHusk.seconds.unbroken` | 6 | |  |
| Empty Husk: damage (x D), Faded | `curses.emptyHusk.damageMul.faded` | 1.2 | |  |
| Empty Husk: damage (x D), Restless | `curses.emptyHusk.damageMul.restless` | 1.8 | |  |
| Empty Husk: damage (x D), Unbroken | `curses.emptyHusk.damageMul.unbroken` | 2.6 | |  |
| Sunk Pan: cooldown (s) | `curses.sunkPan.cooldown` | 20 | |  |
| Sunk Pan: weighs the last (s) | `curses.sunkPan.window` | 5 | |  |
| Sunk Pan: radius (m) | `curses.sunkPan.radius` | 7 | |  |
| Sunk Pan: healed, Faded | `curses.sunkPan.healShare.faded` | 0.35 | | Share of the HP lost; one bite is 84 |
| Sunk Pan: healed, Restless | `curses.sunkPan.healShare.restless` | 0.45 | |  |
| Sunk Pan: healed, Unbroken | `curses.sunkPan.healShare.unbroken` | 0.6 | |  |
| Sunk Pan: dealt, Faded | `curses.sunkPan.damageShare.faded` | 0.6 | | Share of the HP lost, to each |
| Sunk Pan: dealt, Restless | `curses.sunkPan.damageShare.restless` | 0.9 | |  |
| Sunk Pan: dealt, Unbroken | `curses.sunkPan.damageShare.unbroken` | 1.3 | |  |

### Passive ones

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Toll Link: reach (m) | `curses.tollLink.reach` | 7 | |  |
| Toll Link: share, Faded | `curses.tollLink.share.faded` | 0.25 | | Of the hit; nothing against one alone |
| Toll Link: share, Restless | `curses.tollLink.share.restless` | 0.35 | |  |
| Toll Link: share, Unbroken | `curses.tollLink.share.unbroken` | 0.5 | |  |
| Endless Hunt: stacks | `curses.endlessHunt.stacks` | 5 | |  |
| Endless Hunt: lasts (s) | `curses.endlessHunt.seconds` | 5 | | From the last kill |
| Endless Hunt: faster per kill, Faded | `curses.endlessHunt.speed.faded` | 0.04 | | Legs, fire interval and reload |
| Endless Hunt: faster per kill, Restless | `curses.endlessHunt.speed.restless` | 0.055 | |  |
| Endless Hunt: faster per kill, Unbroken | `curses.endlessHunt.speed.unbroken` | 0.075 | |  |
| Held Breath: radius (m) | `curses.heldBreath.radius` | 3.2 | |  |
| Held Breath: damage (x D), Faded | `curses.heldBreath.damageMul.faded` | 0.8 | |  |
| Held Breath: damage (x D), Restless | `curses.heldBreath.damageMul.restless` | 1.2 | |  |
| Held Breath: damage (x D), Unbroken | `curses.heldBreath.damageMul.unbroken` | 1.8 | |  |
| Fifth Stroke: every nth hit | `curses.fifthStroke.strokes` | 5 | | Only hits count |
| Fifth Stroke: damage (x), Faded | `curses.fifthStroke.damageMul.faded` | 1.8 | | Of the shot: +16, +28, +44 % over five |
| Fifth Stroke: damage (x), Restless | `curses.fifthStroke.damageMul.restless` | 2.4 | |  |
| Fifth Stroke: damage (x), Unbroken | `curses.fifthStroke.damageMul.unbroken` | 3.2 | |  |
| River's Crust: grows after (s), Faded | `curses.riversCrust.seconds.faded` | 10 | | Unhurt |
| River's Crust: grows after (s), Restless | `curses.riversCrust.seconds.restless` | 8 | |  |
| River's Crust: grows after (s), Unbroken | `curses.riversCrust.seconds.unbroken` | 6 | |  |
| River's Crust: takes, Faded | `curses.riversCrust.share.faded` | 0.5 | | Of one blow |
| River's Crust: takes, Restless | `curses.riversCrust.share.restless` | 0.65 | |  |
| River's Crust: takes, Unbroken | `curses.riversCrust.share.unbroken` | 0.8 | |  |
| Unfinished Sentence: spared (s) | `curses.unfinishedSentence.spared` | 1.2 | | Nothing hurts him for so long |
| Unfinished Sentence: throws back (m) | `curses.unfinishedSentence.radius` | 5 | |  |
| Unfinished Sentence: health left, Faded | `curses.unfinishedSentence.hp.faded` | 0.2 | | Share of max HP; each use costs a rank |
| Unfinished Sentence: health left, Restless | `curses.unfinishedSentence.hp.restless` | 0.3 | |  |
| Unfinished Sentence: health left, Unbroken | `curses.unfinishedSentence.hp.unbroken` | 0.45 | |  |
| Sinner's Thirst: lasts (s) | `curses.sinnersThirst.seconds` | 5 | | Out of the ink |
| Sinner's Thirst: damage, Faded | `curses.sinnersThirst.damage.faded` | 0.15 | | More, on all he does |
| Sinner's Thirst: damage, Restless | `curses.sinnersThirst.damage.restless` | 0.25 | |  |
| Sinner's Thirst: damage, Unbroken | `curses.sinnersThirst.damage.unbroken` | 0.4 | |  |
| Collector's Grip: refund (s), Faded | `curses.collectorsGrip.refund.faded` | 0.4 | | Per prop broken, off every cooldown |
| Collector's Grip: refund (s), Restless | `curses.collectorsGrip.refund.restless` | 0.7 | |  |
| Collector's Grip: refund (s), Unbroken | `curses.collectorsGrip.refund.unbroken` | 1.1 | |  |

---

## Open tuning questions

- Pre-den builds now hold 5 or so minors and 2–3 majors instead of 16 and 3: stronger in one thing, weaker in the rest. Are the
  Wardens still fair for a build with no HP or barrier in it?
- Does a 4-fireball Imp feel like fodder in a real fight, or too fragile next to its
  repositioning? (If too fragile: Fodder = 5 D, HP 166.)
- Is a 7 s lava wave cooldown short enough that Q is used every fight beat, not saved?
- Should the barrier block reload, or stay ammo-neutral only?
- Is 15 % of max HP worth 1.6 s of standing still, or does the finisher only get used on the last Imp?
- Is a Hellhound worth finishing at 2.5 %, now and then, when nothing else is near? It should not be more than that.

---

*Current = `assets/data/tuning.json` (run `scripts/sync_balance.ps1`; checked by `nu_tests`).*
