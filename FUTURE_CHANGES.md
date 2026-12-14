# Future Changes — Nine Under

Planning workspace for what comes next. Complements `DEVELOPMENT_STATE.md`
(current truth) and `CHANGELOG.md` (what already shipped mechanically).
The full milestone roadmap, decision sheet, and agent protocol live in
[`docs/ROADMAP_ARCHIVE.md`](docs/ROADMAP_ARCHIVE.md).

---

## 1. North star (revival, Dec 2026)

- **Goal:** a small, shippable demo: one character (the fire kit), 3 arenas, 2–3 enemy types + a boss, a ~15–20 min run.
- **Order:** fun in graybox → a look that's cheap to make (low-poly + fog/emissive/bloom, CC0 bases) → short complete run → itch.io demo.
- **Pace:** 5–15 h/week; one version ≈ 2–3 weeks, one outcome, ≤6 items.
- **Every session ends playable**, with a "next time" line in `PLAYTEST.md`.
- **Later, after the demo:** Undead Hunter (character #2), items/inventory, more arenas.

---

## 2. To Do List

> **Owner workspace.** Do not auto-fill this section.  
> Dump anything here: immediate fixes, backlog, design notes, constraints, open
> questions. Prefer clear directives (“change X so that Y”) over vague wishes.



- overall aim of the MVP - have 3 playable characters, each with their own abilities and skill trees
- add an inventory with 9 items 3 of which are active, items will randomly drop from killed enemies
- each character, location, enemy, interaction requires a section in lore md. Another important requirement is to make the  lore of the characters connected so that they don't feel like disconnected stories
- handle 3d models that are heavy even after decimating - file size. could be textures 



---



## 3. Next Version Changes


| Label               | Content                                                                                         |
| ------------------- | ----------------------------------------------------------------------------------------------- |
| **Current version** | `v0.6.0`                                                                                        |
| **Next version**    | `v0.7` *(proposed — dependable Arena I encounter loop)*                                         |
| **Intent**          | Close Decision Sheet checkpoints 1–3 enough that start → fight → win/lose → exit/retry is trustworthy in graybox Arena I (supports ▶ M1; advances M2). |


> Hybrid workspace: the agent proposes/updates this block when versions move;
> you edit and approve. When locked, this section feeds the next update plan. Find the agent protocol below.


### Proposed scope for `v0.6` → `v0.7`

*(Draft — edit freely. Not approved yet.)*

**Status (agent, 2026-12-13):** owner chose to merge the v0.6 playtest Top-5 fixes into
`v0.7`. Done in the working tree: icons (#1), Maddoc lore (#2), hellish HUD (#5), and the
Arena I island + set dressing (#4) together with items 1, 3, 4, 5, 7 and 8 below (prop
collision rebuild, gate/exit rules, reset, ink-pool waves, authored layout, objective HUD).
Audio (CC0 + ElevenLabs) and the skinned, animated CC0 Maddoc model (#3, with engine GPU
skinning) are in too, so all five Top-5 fixes have landed; next is the owner's 15-minute
replay and a new Top 5. Item 6 (Pure Nox rules) moves to a later version. Items 1/3/4 still
need the hand-run checklist below.

**Release outcome:** after `v0.7`, a developer can author and repeatedly play one Arena I
encounter whose win, lose, retry, and exit rules are explicit and whose collisions match
what the map editor shows—without relying on the next-level stub as the only “completion.”

**Size assumption:** one focused combat/encounter pass (not a content batch). Cut below the
line if capacity is tight.

#### Recommended committed scope

1. **Trustworthy ruin collision (Checkpoint 1)**
   - **Change:** rebuild ruin physics when leaving the map editor (and on play entry) so
     editor placement matches what the player collides with.
   - **Why now:** known editor-to-play inconsistency invalidates combat and cover tests.
   - **Done when:** place/move a ruin in the editor, enter play, and collision matches the
     visible ruin without a full restart workaround.

2. **Dependable combat playtest pass (Checkpoint 2 / ▶ M1)**
   - **Change:** focused fix/tune pass on the existing Pyre-keeper kit and Imp: hit detection,
     telegraphs, camera/collision frustrators, and the largest ability-interaction bugs
     found in play (slows, barrier, dash, cooldowns).
   - **Why now:** components exist, but M1 exit still requires evidence that fights are
     readable and decisions matter—not that more systems exist.
   - **Done when:** a short written playtest note lists remaining frustrations; no issue in
     that note routinely makes combat unreadable or unfair under intended conditions.

3. **Real Arena I win/lose rules (Checkpoint 3 / M2)**
   - **Change:** replace the next-level → main-menu stub with an explicit encounter state:
     start / active / completed / failed; a defined clear condition (e.g. required Imp
     clear or authored objective); locked/unlocked exit; clear success and failure feedback.
   - **Why now:** Arena I is editable but not yet a complete encounter; this is the main
     missing player-facing loop.
   - **Done when:** start → fight → clear → exit and death → retry work without debug
     commands or developer explanation.

4. **Correct retry / session reset**
   - **Change:** on defeat retry and on fresh play entry, reset player, enemies, hazards,
     and encounter-local state to the authored starting setup.
   - **Why now:** M2 exit requires reliable resets; broken resets poison every other test.
   - **Done when:** three consecutive death→retry cycles restore the same starting encounter
     state (spawns, objectives, exit lock).

5. **Sustained-fight support (wave / respawn stub)**
   - **Change:** minimal Imp respawn or wave stub so Arena I can sustain a fight long enough
     to evaluate kit roles and positioning—not a full reinforcement designer.
   - **Why now:** sparse one-shot clears make combat and upgrade cadence hard to judge.
   - **Done when:** an authored Arena I setup can keep pressure for a short encounter without
     hand-placing every Imp mid-fight; behavior is documented as temporary if needed.

6. **Pure Nox temporary economy rules**
   - **Change:** replace undocumented +1-per-kill Pure Nox stub with explicit temporary rules
     (earn rate, spend sinks tied to existing skills, what resets on retry vs new play).
   - **Why now:** Checkpoint 4 is not the primary target, but a named temporary economy
     prevents fake progression while testing the Arena I loop; Decision Sheet forbids
     finalizing a whole-game economy here.
   - **Done when:** BALANCE/docs state the temporary rules; in-run earn/spend/reset matches
     those rules for the Arena I sequence.

#### Optional if capacity remains

7. **Authored representative Arena I fight** — one deliberate layout using existing Imps,
   ink, and ruins that creates positioning choices (supports M2 “authored encounter”).
8. **Objective / completion HUD clarity** — make the required clear condition and exit
   state obvious without a design doc open.
9. **Basic onboarding strip** — minimal prompts for spawn, objective, and retry so a cold
   playtest of Arena I needs less verbal briefing.

**Cut line:** keep 1–4; drop 5–6 before dropping collision or win/lose; treat 7–9 as
stretch only.

### Out of scope for `v0.7` (parked)

- Full enemy AI packs / complementary enemy role (M5)
- Multi-arena run loop, run summary, meta progression (M4+)
- Inventory / items vertical slice (M7; To Do MVP note stays parked)
- Second playable character (M8; To Do MVP note stays parked)
- Final art, animation batch, or narrative scripting for Maddoc / Vareth (M6+)
- Whole-game Pure Nox / Nox economy finalization (M3/M12)

### Tradeoffs and owner input

**Why this release:** Decision Sheet reading at v0.6.0 points at checkpoints 1–3;
roadmap ▶ is M1 with M2 as the natural completion of Arena I. This scope prefers a
trustworthy single encounter over new systems or content volume.

**Deferred on purpose:** item inventory and extra characters remain owner MVP aims but
depend on a proven encounter and progression loop; pulling them into `v0.7` would multiply
unvalidated interactions.

**Needs owner input only if it changes scope:**
- Clear condition preference: “kill all required Imps” vs a specific authored objective marker.
- Whether overall height of stretch work should favor the authored fight (7) or HUD/onboarding (8–9).

**Playtest / regression checklist (minimum):**
- Editor ruin place → play collision match
- Full clear → exit unlock → leave encounter
- Death → retry ×3 restores start state
- Kit actions + Imp telegraphs remain usable under the sustained-fight stub
- Pure Nox earn/spend/reset matches the temporary documented rules

**Milestone evidence:** `v0.7` can demonstrate substantial M1 progress and partial M2;
do not mark M1/M2 complete unless their exit criteria are actually shown in play.

### Approval

- [ ] Scope edited / accepted by owner 
- [ ] Ready to turn into an implementation plan  

---

*When the next version ships: move delivered items into* `CHANGELOG.md`*, update*
`DEVELOPMENT_STATE.md`, and replace this section with the following hop.*
