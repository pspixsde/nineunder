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

Units: seconds, metres, m/s, HP. `Key` is the path in `tuning.json`.

---

## Player — vitals & weapon

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `player.maxHp` | 500 | 500 | |
| Fireball damage | `player.fireball.damage` | 60 | 55–65 | |
| Fire interval (s) | `player.fireball.interval` | 0.35 | 0.30–0.35 | |
| Clip size | `player.clipSize` | 6 | 6 | |
| Reload duration (s) | `player.reloadDuration` | 1.75 | 1.4–1.6 | Manual **R** reload mid-clip (v0.5) |
| Projectile speed | `player.fireball.speed` | 36 | 34–38 | |
| Projectile lifetime (s) | `player.fireball.lifetime` | 3 | 3.0 | |
| Ink pool move speed × | `player.inkPoolSlow` | 0.5 | 0.4–0.6 | While feet in pool |

---

## Abilities

| Ability | Key | Current | Suggested | Notes |
|---------|-----|---------|-----------|-------|
| Lava wave (Q) damage | `abilities.lavaWave.damage` | 100 | | |
| Lava wave cooldown (s) | `abilities.lavaWave.cooldown` | 3 | | |
| Lava wave range (m) | `abilities.lavaWave.range` | 9 | | |
| Lava wave speed (m/s) | `abilities.lavaWave.speed` | 15 | | |
| Lava wave start width (m) | `abilities.lavaWave.startWidth` | 2.4 | | |
| Lava wave end width (m) | `abilities.lavaWave.endWidth` | 5 | | |
| Lava wave knockback (m) | `abilities.lavaWave.knockback` | 2.8 | | |
| Lava wave stagger (s) | `abilities.lavaWave.stagger` | 0.8 | | |
| Dash (Shift) cooldown (s) | `abilities.dash.cooldown` | 6 | 5–6 | |
| Dash speed (m/s) | `abilities.dash.speed` | 16 | | |
| Dash duration (s) | `abilities.dash.duration` | 0.45 | | |
| Dash turn rate (°/s) | `abilities.dash.turnRate` | 150 | | |
| Dash momentum duration (s) | `abilities.dash.speedBuffDuration` | 2 | | Major skill |
| Dash momentum speed × | `abilities.dash.speedBuffMul` | 1.5 | | Major skill |
| Scorch trail duration (s) | `abilities.scorch.duration` | 3 | | |
| Scorch radius (m) | `abilities.scorch.radius` | 1.1 | | |
| Scorch DPS | `abilities.scorch.dps` | 10 | 8–10 | |
| Scorch tick interval (s) | `abilities.scorch.tickInterval` | 0.5 | 0.4–0.6 | Was ~0.1s chunks (v0.4) |
| Scorch enemy speed × | `abilities.scorch.enemySlow` | 0.5 | | While inside a zone |
| Barrier (E) cooldown (s) | `abilities.barrier.cooldown` | 16 | 14–16 | No longer infinite ammo (v0.5) |
| Barrier duration (s) | `abilities.barrier.duration` | 4 | | |
| Barrier absorb (× max HP) | `abilities.barrier.absorbFraction` | 0.5 | | |
| Barrier nova damage | `abilities.barrier.novaDamage` | 50 | | Major skill |
| Barrier nova radius (m) | `abilities.barrier.novaRadius` | 4.6 | | |
| Barrier nova knockback (m) | `abilities.barrier.novaKnockback` | 4 | | |
| Ultimate (Space) cooldown (s) | `abilities.ultimate.cooldown` | 45 | 40–45 | |
| Ultimate duration (s) | `abilities.ultimate.duration` | 10 | | |
| Ult fire interval (s) | `abilities.ultimate.fireInterval` | 0.12 | 0.12–0.15 | |
| Ult reload (s) | `abilities.ultimate.reloadDuration` | 0.65 | 0.65 | |
| Ult fireball damage | `abilities.ultimate.fireballDamage` | 80 | 70–80 | Applies burn stacks |
| Burn duration (s) | `abilities.burn.duration` | 2 | 2.0–2.5 | Stacking |
| Burn DPS | `abilities.burn.dps` | 10 | 8–10 | |
| Burn tick interval (s) | `abilities.burn.tickInterval` | 0.5 | 0.45–0.6 | Fewer floating "1"s (v0.5) |

---

## Imp

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `enemies.imp.maxHp` | 360 | 320–360 | |
| Aggro radius (m) | `enemies.imp.aggroRadius` | 16 | 14–16 | Default; a map Imp can override it |
| Roam speed | `enemies.imp.roamSpeed` | 1.7 | | |
| Chase speed | `enemies.imp.chaseSpeed` | 4.6 | | |
| Retreat speed | `enemies.imp.retreatSpeed` | 2.1 | keep < chase | |
| Desired range (m) | `enemies.imp.desiredRange` | 7.5 | | |
| Attack range (m) | `enemies.imp.attackRange` | 11 | | |
| Reposition delay (s) | `enemies.imp.repositionDelay` | 0.5 | | Without a clear shot this long, it moves to a spot that has one |
| Attack interval (s) | `enemies.imp.attackInterval` | 1.35 | 1.2–1.5 | After windup completes |
| Windup duration (s) | `enemies.imp.windupDuration` | 0.45 | 0.35–0.55 | Yellow flash + `imp_windup.wav` |
| Windup flash (s) | `enemies.imp.windupFlashDuration` | 0.45 | | |
| First attack delay (s) | `enemies.imp.firstAttackDelay` | 0.6 | | Placed in the map |
| Risen attack delay (s) | `enemies.imp.risenAttackDelay` | 1.2 | | Risen from the ink |
| Rise duration (s) | `enemies.imp.riseDuration` | 0.7 | | Untouchable while climbing out |
| Spit damage | `enemies.imp.attackDamage` | 40 | 35–45 | |
| Spit speed | `enemies.imp.projectileSpeed` | 24 | | |
| Spit gravity | `enemies.imp.projectileGravity` | 16 | | |
| Spit radius (m) | `enemies.imp.projectileRadius` | 0.22 | | |
| Body radius (m) | `enemies.imp.bodyRadius` | 0.55 | | Hit volume |
| Body half-height (m) | `enemies.imp.halfHeight` | 0.9 | | Hit volume |

---

## Hellhound

Fast melee hunter (PLAYTEST #7). First numbers, chosen against the Imp and Scoriath; the
real stat pass is `v0.11` (#24). Intent: 5 fireballs to kill (Imp: 6); slower than Scoriath
(7 m/s) so running away works but standing still to shoot does not; the lunge is dodged by
moving sideways late in the wind-up (the direction locks at 70 %); the 0.7 s landing is the
moment to hit back.

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Max HP | `enemies.hellhound.maxHp` | 280 | | 5 fireballs |
| Aggro radius (m) | `enemies.hellhound.aggroRadius` | 26 | | "Better vision" = longer aggro range (Q6) |
| Roam speed | `enemies.hellhound.roamSpeed` | 2.6 | | |
| Chase speed | `enemies.hellhound.chaseSpeed` | 6.4 | keep < 7 | Scoriath runs 7 |
| Wind-up range (m) | `enemies.hellhound.attackRange` | 4 | | Starts the wind-up when this close with a clear run |
| Attack interval (s) | `enemies.hellhound.attackInterval` | 1.4 | | From landing to the next wind-up |
| Windup duration (s) | `enemies.hellhound.windupDuration` | 0.55 | | Crouch + ember-red glow + `hellhound_growl` |
| Windup flash (s) | `enemies.hellhound.windupFlashDuration` | 0.55 | | |
| First attack delay (s) | `enemies.hellhound.firstAttackDelay` | 0.8 | | Placed in the map |
| Risen attack delay (s) | `enemies.hellhound.risenAttackDelay` | 1 | | Risen from the ink |
| Rise duration (s) | `enemies.hellhound.riseDuration` | 0.7 | | Untouchable while climbing out |
| Bite damage | `enemies.hellhound.attackDamage` | 55 | | Once per lunge |
| Lunge distance (m) | `enemies.hellhound.lungeDistance` | 5 | | |
| Lunge duration (s) | `enemies.hellhound.lungeDuration` | 0.28 | | |
| Lunge recovery (s) | `enemies.hellhound.lungeRecover` | 0.7 | | Stands still after landing |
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
| Hitstop heavy (s) | `feel.hitstopHeavy` | 0.055 | tune by ear | Melee / ult |
| Camera pitch kick light (°) | `feel.cameraKickLight` | 0.55 | | Recovers quickly |
| Camera pitch kick heavy (°) | `feel.cameraKickHeavy` | 1.1 | | |
| Hit flash (s) | `feel.hitFlash` | 0.18 | | Damage flash (red-ish) |
| HUD scale default | — | 1.5 | 1.25–1.75 | Settings → General (not in tuning.json) |

---

## Economy & skills

| Stat | Key | Current | Suggested | Notes |
|------|-----|---------|-----------|-------|
| Nox per kill | `economy.noxPerKill` | 1 | 1 | Instant on death |
| Pure Nox per kill | `economy.pureNoxPerKill` | 1 | TBD | Stub so majors are testable |
| Minor skill cost (Nox) | `economy.minorSkillCost` | 2 | | Directional dash, barrier reload |
| Major skill cost (Pure Nox) | `economy.majorSkillCost` | 5 | | Dash momentum, barrier nova |

---

## Open tuning questions

- Is Imp windup (0.45s) readable enough without feeling sluggish?
- Should barrier block reload, or stay ammo-neutral only?
- Target time-to-kill on a single Imp for a fresh player (~seconds)?

---

*Current = `assets/data/tuning.json` (run `scripts/sync_balance.ps1`; checked by `nu_tests`).*
