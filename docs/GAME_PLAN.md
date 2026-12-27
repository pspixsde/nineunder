# Game plan

What Nine Under is meant to become, in what order, and what is still undecided.
Written 2026-12-26 from a conversation with Emil. High level on purpose: phases and versions stay in
[`PLAYTEST.md`](../PLAYTEST.md#roadmap), numbers in [`BALANCE.md`](../BALANCE.md), story in [`LORE.md`](../LORE.md).

- **Decided** is Emil's call.
- **Proposal** is a suggestion. It counts only once Emil agrees.
- **Open** needs an answer from Emil. All open questions are in [one list](#open-questions).

---

## What we are making

A fast third-person action-roguelite through nine arenas of hell. You pick a character, build them up during the run,
and fight your way down. Bosses have the weight and tension of Sekiro and Bloodborne; the player's kit is closer to a
hero shooter. If you die, the run is over.

**Decided**

- **Death is final.** Everything from the run is lost and you start again at Arena I.
- **You can take a break.** Leave to the main menu and continue later, as long as you haven't died.
- **Every arena is harder than the last.** Arena I introduces the game. By Arena IX you need a real build.
- **Every run should be different.** Items come first, then more characters.
- **Every boss asks one question** that no other boss asks.
- **No shops.** Nobody buys or sells anything in hell.
- **The dash stays as it is.** Dash, barrier, dash already works as a defence.

**How we work: the process of a big studio, at our size**

- Order follows what depends on what, not what is most fun to do next.
- One phase at a time. It is finished when its "done when" is true, including a playtest by hand.
- Decide on paper first when a change touches many systems (items, characters, saving).
- New ideas go to the Inbox in `PLAYTEST.md`, not into the current phase.

---

## Difficulty across the run

| Arena | How it should feel | Its boss |
|-------|--------------------|----------|
| I | Introduction. Easy, and routine once you know it | The Wardens: can you handle two bodies and a lantern that eats your shots? |
| II | Medium. The real game starts and choices matter | Open |
| III | Hard | Open |
| IV–VIII | Harder each time | IV: Haldrec. VII: the Crafter. The rest open |
| IX | Very hard. Only a thought-out build gets through | Open |

**Proposal:** raise difficulty through new enemy combinations, less time to react and new demands. If it comes only from
more health and damage, later arenas get longer instead of harder.

### Why the Wardens feel too easy

Emil's verdict from playtesting: far too easy, above all after clearing the whole map. The numbers agree.

- Each Warden's health was set at 48 basic fireballs, and does not account for the skills you bring.
- Clearing the arena pays for the whole fire branch, both major skills included. On paper, with every shot landing, that
  cuts one Warden from **about 25 seconds to about 10**, before the lava wave, the ultimate or the finisher's healing.
- Standing inside him and circling avoids most of what he does.

More health alone would punish weak builds and barely slow strong ones. **Proposal:** make them solid, make circling
dangerous, tighten how the twins work together, and only then raise health, tested with a full-clear build.

---

## The order of work

Everything on Emil's list of 2026-12-26 has a place here.

### 1. The fight feels right

*Why first:* every later enemy, boss and character is built on this.

- Test mode with both Wardens at once
- Solid enemies: big ones block you, small ones get pushed aside
- An answer to circling; the kick gets a short warning, but the fight as a whole gets harder
- Scoriath reacts to being hit, and more to heavy blows
- Enemies getting stuck, spots where the player gets stuck, Scoriath climbing urns and small structures
- Wardens: work better as a pair, and a twin's death changes the fight more

**Done when** standing inside a Warden is a bad idea, and a full-clear build has to work for the win.

### 2. Items

*Why now:* the biggest step towards runs that differ, and Arena II's difficulty depends on how strong items make you.
**First version built (curses), waiting for a playtest.** See [Items](#items).

**Done when** two runs in a row through Arena I lead to noticeably different builds.

### 3. Arena I finished

*Why here:* it becomes the quality bar that every later arena is held to.

- All sound effects redone (music stays parked)
- Map cleanup: floating structures, cheap-looking elements, Hellhound dens; the spawn mechanic reworked
- Brute: shield walk, shove, coffin return, and neutral until provoked
- Wardens: model, entrance and rage animations
- Effects: ink and shots landing in it, breaking cages, shield reacting to hits, Scoriath's death
- XP: visible on its way to the player, and a little from breakable objects
- HUD redesign, with room for items: fonts, Nox numbers, shield icon, crosshair with ammo. Lines in the settings tabs

**Done when** someone who has never seen the game can play it from the shore to the ink fall without help.

### 4. Arena II

- Lore first, then references, then enemies and a boss built around its own question
- Bring the balance rules up to two arenas

**Done when** Arena II is clearly harder than Arena I, and an Arena I build with no plan struggles in it.

### 5. Save and continue

*Why here:* with two arenas a run is long enough to need it, and by then we know what a run has to store.
Already planned the way Emil wants it: one run, saved on leaving, deleted on death.

**Done when** you can quit, come back and continue, and a dead run is really gone.

### 6. The second character

*The concept starts now, on paper. Building waits until here.* The code for combat and animation is written around
Scoriath, so his parts are separated from what any character needs before the second one goes in.

- Skill tree visuals: icons and details on hover, built once for both characters
- Main menu in the style of Mortal Kombat 9, with both characters in it

**Done when** the same arena asks for a different way of playing with each character.

### 7. Arenas III to IX

One at a time, each with its own lore, enemies, boss question and way in. Further characters come in between.

---

## Items

**Decided:** items are coming, and soon. No buying or selling.
Emil's earlier note: an inventory of nine items, three of them active, dropping at random from killed enemies.

**Built: curses.** Emil asked for two active items, three or four passive ones, three ranks, and fusing two of the same with Nox. That replaces the nine slots.
What they are: `LORE.md` → *Items and artifacts*. Numbers: [`BALANCE.md`](../BALANCE.md) → *Curses*. From the ideas below, the Brutes and the dead ends are in.
The bargain is not: a curse is for good (Emil), so the great scales are only a landmark. Nor is a piece of the boss: the Wardens drop none so far.

**The proposal it grew from: found, then burned in.** Scoriath is molten rock, so he does not wear an item. He melts it into his body.
That gives us forging without a shop or a blacksmith. Sources that already fit the world:

| Source | Why it fits |
|--------|-------------|
| A Scavenger Brute's coffin | It is his collection bag. Killing him opens it |
| Dead ends and side rooms in Arena I | They were left free for loot |
| Bosses | A piece of the boss, always worth having. The Wardens' lantern, for example |
| A bargain | You give something for good, like health or a skill, and get something strong |

**Proposal for a first set:** a small number of items that change *how* you play, not "+5 % damage", because the skill
tree already does numbers. They should also work for a character who isn't made of fire.

---

## The second character

**Decided:** there will be one, and the concept starts now.

The Undead Hunter already has a backstory in `LORE.md`, but nothing says how he plays. The concept should answer:

1. What does he do that Scoriath can't?
2. At what distance does he want to fight? Scoriath already covers range.
3. How does he defend himself, and how does he get health back?
4. What are his passive, his four abilities and the idea behind each skill branch?
5. How do the Wardens feel different with him?

---

## Open questions

### Answer first: they shape stages 1 and 2

1. **How hard should the Wardens be?** Arena I should be easy, but its boss is too easy now.
   *Suggestion:* an easy arena with a boss that is the first real test. A new player loses to him a few times.
2. **What does "nine items, three active" mean?** Answered: two active and four passive slots, twelve curses to find.
3. **Where do items come from, and is there forging?** Answered by the first version; see [Items](#items).
4. **Does anything survive death?** Losing the run is decided. But are new characters or items unlocked for good?
   *Suggestion:* unlock new options, never raw power. Death keeps its weight and a lost run still counts for something.
5. **What else changes from run to run?** Arena I's map and enemies are always the same, and every run starts there.
   If it becomes a chore, players feel it before they reach the good part.
   *Suggestion:* vary items and enemies first, and let skilled players get through it quickly.

### Before Arena II

6. **How long is a full run?** Nine arenas at 20 minutes each are three hours, lost with one death.
   Time one real Arena I run first. The answer sets the size of every later arena.
7. **What carries growth after Arena II?** Arena I with its boss pays for about 40 % of the minor skills and a third of
   the majors. At that pace the tree is full around Arena III, with six arenas to go.
   *Options:* slower levels, a bigger tree, or items taking over.
8. **Do bosses get a posture meter?** Emil isn't sure. *Suggestion:* leave it out, make the Wardens harder first,
   and come back to it only if winning still feels like shooting down a health bar.
9. **What question does Arena II's boss ask?** Velmora is an insect-like queen who cannot move (`LORE.md` → *Bosses*),
   with weak spots and the storm on her side. Her question is still open.
10. **Can you save in the middle of a boss fight?** *Suggestion:* yes, but you continue at the start of the fight, with
    the health you had when it began.

### Later

11. **What is the first public release?** `PLAYTEST.md` says a small demo with Scoriath and three arenas; Emil's own list
    there says three characters. *Suggestion:* two arenas, Scoriath, items and two great bosses. The rest follows.
12. **Do characters share arenas, items and story order?** Haldrec is Scoriath's enemy. Who is he to the Undead Hunter?
13. **What are Arenas V, VI, VIII and IX?** They have no lore yet, and Arena III has only its name.

---

## Gaps that are easy to forget

- **Teaching the player.** Arena I is meant to be the introduction, but how it teaches the kit is not worked out.
- **Other players.** Emil knows every warning sign by heart. Let two or three people play Arena I before stage 4.
- **Playing what is built.** Several recent changes have only been checked in scripted runs. The list is in the
  [session log](../PLAYTEST.md#session-log).

---

## Next

1. **Emil:** play the Wardens after a full clear, and write down how long the run and the fight took.
2. **Emil:** answer questions 1 to 5, and start the second character's concept.
3. **Agent:** plan stage 1 as a phase in `PLAYTEST.md`, for Emil to approve.
