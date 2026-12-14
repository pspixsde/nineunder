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

| Label               | Content |
| ------------------- | ------- |
| **Current version** | `v0.7.0` — "Scoriath on the shore" |
| **Next version**    | `v0.7.1` — first-impression fixes |
| **Plan lives in**   | [`PLAYTEST.md`](PLAYTEST.md) → *Roadmap* (phases → versions). Versioning rules: [`AGENTS.md`](AGENTS.md) → *Versioning*. |

The old `v0.7` scope (collision rebuild, win/lose rules, retry reset, waves, authored
layout, objective HUD) shipped in `v0.7.0`. Still open from it: Pure Nox rules (now part of
the Progression phase) and the hand-run checks (3-wave clear, 3× death → retry), which are
in `v0.7.1`.
