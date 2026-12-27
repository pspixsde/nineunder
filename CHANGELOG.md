# Changelog

Game mechanics and notable engine changes. Lore and flavor live in `LORE.md`.

Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

The 0.20.0 build includes four retrospective milestones (0.16.0–0.19.0), and the 0.25.0 build includes four
more (0.21.0–0.24.0). Their entries group changes by theme. They have no separate builds or release dates.

## [Unreleased]

### Added

- **Arena II: Velmora's Comb.** The ink fall no longer ends the run. It closes over him and drops him into the Comb with his level, health, Nox, skills and curses as they were.
  Under one high hall of flesh, honeycomb and old stone a storm turns over a drop. Three ways lead off it, each into weather of its own: snow and ice, blown sand and
  bones, ash and smoking vents. The fourth way, to Velmora, is grown shut. Death or a new run starts at the shore of Arena I, as before.
- **The Comb is alive, and it has an end.** Imps come out of husks, swarmers sleep round three nests, one at the end of each branch, and walking sludges hang from the ceilings.
  Destroy all three nests and what blocks the fourth way withers. The line at the top of the screen always says what is next.
- **Velmora.** Fifteen metres of her, grown into the wall of her chamber. The way closes behind you. She strikes with two scythes wherever you stand (red light on the ground shows
  where), stamps on whoever is under her and bites whoever is right in front of her. Where her blades do not reach, lightning does. She rides the storm, which drags you
  towards her, and she drinks the souls kneeling before her to heal: break them first, or burst an eye to stop her.
- **Eleven eyes are her weak spots.** Shots into her shell do little while one of them still sees. Burst one of the two on her breast and she slumps, open to everything. Burst them all and she
  panics, blind, with nothing left to guard her. Below half her health she gets faster. Her bar at the top shows the eyes she has left.
- **The way out is down.** When she dies the storm goes quiet, and you jump into the shaft where it stood. That ends the run for now: Arena III is not built yet.
- **Swarmers and their nest, on the testing ground.** `--test-enemy nest`: a brain-shaped nest that sleeps until you come near or shoot it. Then its holes tear open and twelve
  swarmers pour out, with two or three more every few seconds for as long as it stands. They are weak and fast, close round you, and take turns: one hangs back with
  its jaws clicking and a red outline, then dives and bites. Shots throw them about, dead ones drop. Burst the nest and it stops, but for the last two or three that crawl
  out of the wreck. Leave, and they fly home.
- **Breaking things teaches a little.** Every prop he breaks himself gives a scrap of XP: 1 for an urn, a bone pile, an empty husk, a tally or a brazier,
  2 for a cage or a coffin. Everything in Arena I together is worth about one level more by the end.
- **XP crawls home.** Whatever he kills or breaks sheds the XP it was worth: small embers seep out of the body or the debris, sink to the ground, run over it to him like
  beetles and climb his legs into the cracks. An urn gives one or two dim ones, a Hellhound a handful, a Warden a bright stream, and he glows a little as they go in.
  The XP itself still counts at once.
- **Curses: a second thing to build on.** What others left unlived has hardened into stones with a rune, and Scoriath melts them into his crust. He carries
  two active ones (`1` and `2`) and four passive ones; all of them show in the HUD, with their cooldowns and what they have built up. There are twelve in three
  ranks: Faded, Restless and Unbroken.
  - *Active:* The Stopped Count (everyone but you stands still, and the damage lands at once), The Undertow (a whirl drags them together), The Empty Husk (they go for
    it instead of you, then it bursts), The Sunk Pan (what you just lost comes back as health and as a blow).
  - *Passive:* The Toll Link, The Endless Hunt, The Held Breath, The Fifth Stroke, The River's Crust, The Unfinished Sentence, The Sinner's Thirst, The Collector's Grip.
- **A curse is for good.** `F` takes one, and from then on it stays on you for the whole run: nothing lays it down, swaps it or trades it. Only The Unfinished Sentence can use itself up. The card says so and
  counts the places you have left. With no place free, all you can do with a new one is burn it: hold `F` for 1, 2 or 4 Nox. Find one you already carry and `F`
  fuses the two into the next rank for 2 or 4 Nox: the same Nox the skill tree wants. All of these keys can be rebound.
- **`Tab` shows everything he carries.** Under his passive, beside the skill tree, stands a panel with every curse on him, its rank, its key and whether it is ready.
  Point at one for all there is to know: what it does, its cooldown, its numbers at all three ranks and what raises it. Click an active one to put it on the other key.
- **Where they come from.** Five stone bowls in Arena I hold one each, every Scavenger Brute drops one, and coffins, Hellhounds and Imps sometimes do.
- **The Scavenger Brute is looking for something.** He no longer attacks on sight. He wanders and looks about, reaches for an urn, a bone pile, a
  coffin or an empty husk with his two free hands, breaks it, stares at what is left from one side and the other, and moves on.
  Hurt him, or break any prop within 15 m of him, and he comes for you. The Brutes out of the den
  hunt you from the start.
- **He shields himself with the coffin.** Shoot him from 6 m or more while he is after you and he swings it round in front of him and comes on behind it.
  From the front only a quarter of a shot gets through, and it does not set him burning. He takes it down to strike. Q breaks through it, and his back is open.
- **Both Wardens on the testing ground.** F6 brings them out together after the single one (`--test-enemy wardens`), with their health
  bars at the top. Killing one enrages the other, as at the gate.
- **Enemies have weight.** Brutes and Wardens are solid: Scoriath stops against them and slides round, slower while he touches them, and
  can no longer stand inside one and shoot. Imps and Hellhounds never block him; he shoulders them aside and only loses a little
  speed, however many there are. A dash goes through everyone and comes out on the far side, never inside. Nothing can pin him to
  a wall, and he can squeeze past one that fills a passage.
- **The Walking Sludge**, Arena II's climber. A heap of brain, bile and flesh that hangs from ceilings and walls and strikes from up there with a tentacle that stretches across the hall.
  Hurt, it crawls off behind the next pillar. Badly hurt, it lets go, falls on him and beats on from close by, with its club and its claws. Killed, it runs out into a puddle.

### Changed

- **The barrier's icon is a shield.** A cracked, molten one, with Scoriath's horns over its rim.
- **Nox and Pure Nox sit straight.** Each flame burns in the middle of a ring of its own, both rows line up with the level medallion, and the labels share a column.
- **New lettering for numbers, keys and text.** Carved capitals and digits, and a book face for whatever you read, in the HUD, the skill tree and every menu.
- **The skill tree has pictures.** Every major has an emblem of its own in a frame of rock: bare stone until he owns it, then molten, and the last one of each branch burns.
  A minor shows what it works on (fireball, clip, health, wave, dash, burning ground, shield, ultimate), a small mark for how (more, sooner, longer, farther), and what it gives:
  `+18%`, `−1.5 s`. The branches fan out over the whole screen, nothing touches its neighbour, and the links are cracks that fill with melt.
  What a node does stands on a card beside it, with its numbers before and after. No price, effect or path has changed.
- **The drawbridge comes down for real.** Each toll chain runs over an iron drum on its pylon and is worked out link by link: it keeps its length, bends no further
  than links can, swings, drags and piles up where it falls. In the scene the last pawl slips, the drums let go, the leaf tips and falls toward the far bank, pulls
  the loose chains over the drums and lands in dust.
- **The hollow in the Long Wait is a hole.** The land breaks away in ledges and torn walls down to ink far below, with fallen slabs, a drowned rib cage and
  somebody's cart. Mist lies in it. The Hellhound den beside it is plain rock from behind, not a black box.
- **He breaks the toll stones with his hands.** Shooting them does nothing now. Walk up to one and press `F`: he drives both hands into it, heats it from
  inside until the seals burn out and light breaks from the cracks, and it bursts to all sides. Nothing hurts him while he is at it.
- **The toll stones are carved.** A plinth, a block with sunk, glowing seals on all four sides, iron straps and a collar, and a shackle pinned through the cap.
- **The toll chains hang free.** No crag, boulder, ruin or prop reaches up to them any more, and there is room under them to see them fall.
- **All ink is one liquid.** What is thrown up, runs down or ripples now looks like the pools and Inkin.
  A shot into it throws up a thin torn film and fine spray, not a thick black crown, and the ripples only bend the reflection.
- **The ink fall falls.** Glassy at its lip, it breaks into tongues that speed up on the way down, tears, and boils and mists at its foot.
  A shot into it sinks as embers inside the sheet.
- **The Wardens tear their way out of the den.** They stop at the chains, hook them over their axes and haul. The upper one snaps, the lower one
  goes taut and holds before it breaks. The torn ends whip back and stay hanging from the piers; the rest lies in the yard. Their axes and lanterns
  no longer go through the stone.
- Only two chains are left across the den's mouth, hung high. Brutes walk out under them.
- **The Brute drags his coffin back.** After the slam he keeps his grip and swings it round his right side along the ground, in a half circle, instead
  of hauling it up again.
- The testing ground has a few props to break.
- **The crags of Arena I are rock.** Layered outcrops break out of their slopes and crown them, rubble and grass lie at their feet, and
  no boulder hangs in the air any more. Paths over the ink end in broken edges instead of ruled ones.
- **Hellhound dens are real clefts in the rock.** All nine are remade: a split buttress and a thick bed heaved up over a low gap, closed all round and solid from above.
  The dark stays inside the opening and deepens with every step into it; none of it lies on the rock outside. Gnawed bones and
  fallen stones lie at the door. A shot into one flies on into the dark and goes out. It leaves no burst on a wall that nobody can see.
- The lanterns on the posts have burnt out. They stand all over Arena I and light nothing.
- Columns age in two more ways: split to two thirds of their height, or whole and deeply gnawed. The drawbridge's planks have rotted
  back unevenly.
- **The carts and the ferry are built properly.** A cart has lost its right wheel and lies on the bare axle, its shafts and the wheel it
  has left, with the coffin slid to the low side and still roped down. The lost wheel leans against it. The ferry lies settled in the
  ink with her side stove in: overlapping planks nailed to ribs, thwarts, a scrolled stem and stern, a pole and a steering oar.
- **Much faster.** Things far away are drawn with fewer triangles, matched to what the screen can show, so the start of Arena I draws a
  quarter of what it did. The build you play from `run.ps1` no longer runs the graphics driver's checks all the time.
- Starting the game takes about half as long, and the first start after an update compiles its shaders much sooner.
- **No more running through a Brute to get behind its slam.** Whoever touches it, in front or at its side, takes the blow. Sidestep
  or dash clear.
- **Scoriath keeps his feet on the ground.** He no longer climbs urns, coffins, ruins or any other prop he walks into: he slides
  round them, and off one he lands on. Stairs, ramps and pool rims still carry him, and he rises onto a step instead of popping up.
- **A dash smashes through ink urns** instead of stopping dead on them.

### Fixed

- **Nobody walks into the side of a Hellhound den any more.** What stops Scoriath now follows the rock.
- **The invisible wall at the first bridge.** Both sides were closed along their whole length, also where the stones have long
  fallen out. Now only standing stones stop you, and you can walk off through the gaps.
- **The first bridge spans a gap again.** A ridge of gravel climbed across the middle of it and buried the deck.
- **The broken statue rests on the ground.** Its head lay balanced on one point, and a scrap of its arm hung in the air above the stump.
- Nobody gets stuck behind the terrace of the pool court any more: he could drop into a slot there and not climb out.
- Enemies jammed beside long pieces such as fallen beams, because these pushed them away as if they were round.
- An urn stood inside a column, one in the rim of an ink pool, and a brazier in the ink.

## [0.25.0] — 2026-12-26 — "Worth the price"

### Added

- **The HUD tells you when you can power up.** When a skill can be bought, violet soul fire catches on the level
  medallion and the skill tree key lights up under it. New Nox flies from Scoriath to the counter. The call opens on a
  level-up and again when the fight goes quiet, and stays small in between.
- **Pure Nox makes a bigger scene.** Gold fire, turning rays and sparks, for as long as a major power can be claimed.
- **Scoriath's passive has a place in the skill tree.** A card beside the tree shows Ember Harvest, the finisher he always has: how weak
  an Imp must be, what it gives back and the button. It belongs to him; another character will have another.
- **Skill tooltips say what you get.** "Hellhound: 6 → 5 fireballs", one more blow survived, damage a second.

### Changed

- **Skills cost what they are worth.** Minors cost 2 to 4 Nox, a branch's first major 1 Pure Nox and its last 2. The price stands
  on the node. Arena I pays for one whole branch or three first majors before the Wardens, no longer for nearly everything.
- **Skills are bigger.** Every damage and health skill now takes a shot off a kill or adds a blow to your life. Deep Clip gives two
  shots, Hotter Coals +18 % damage, Searing Flow +45 %, Kiln Breath 10 s off the ultimate, and so on through the tree.
- White Heat now strengthens the ultimate's fireballs. Quick Hands and Pyroclasm come early in Pyre; Kindling, the strongest, ends it.
- **Stronger last majors.** Cinder Rush hits twice as hard and every enemy it hits brings the next dash closer. Returning Fire hits twice as
  hard and every blow on the barrier brings the next one closer. Twin Flow also recharges faster.
- The Wardens give more XP: beating both pays a Pure Nox.
- The HUD no longer calls you to the tree at every level. It asks once your Nox pays for any minor within reach, so it stays quiet while
  you save, and about a major once, until more Pure Nox comes in.
- **New HUD.** Health is melt in a cracked basalt frame, the clip is glowing slag, abilities sit in stone medallions that
  go cold and heat up again, and the level stands in a medallion with XP running round it. Everything stays in its corner.
- **New ability icons**, rendered from Scoriath's own model in the poses of the four abilities.
- The arena's title is smaller, sits at the top edge and no longer lies on a dark patch. Waves show one ember per enemy.

### Fixed

- Holding Pure Nox with no path to a major power yet showed no gold cue at all. It now says so and points to the way there.

## [0.24.0] — Retrospective milestone — "The long way to the gate"

### Added

- **Arena I is a journey now.** He comes ashore far from the gate and finds his way to it through eight places: a landing, a road, a
  drowned colonnade, a court with a great pair of scales, two wings, a stair and the old court before the wall. Each has its own
  name, look, enemies and dangers. Only the enemies of the place he is in hunt him, and they give up if he gets away.
- **The toll chains.** The bridge to the gate is up. Two chains hold it, one anchored at the end of each wing. Take the wings in
  either order, strike the glowing anchors until they burst, and be ready for what comes then. When the second goes, the bridge falls.
- The line at the top of the screen says what to do next, and names the place he is fighting in.
- **Nothing rises from the ink any more.** The ink weakens every creature, so no enemy comes out of it now:
  - **Imps break out of husks.** There are more husks, a little bigger, and some are not empty. From the front you can't tell which. When a wave comes, they crack,
    shake and burst. Break a full one early and its Imp comes out at once. Break them all, if you like a crowd: up to 16 more Imps on the way.
  - **Hellhounds come out of crevices**, dark splits in the crags and under fallen slabs. Two eyes light up inside before they run.
  - **Scavenger Brutes are there from the start** and walk their rounds, one each in the Weighing Court, the Collectors' Yard and on the Pilgrims' Stair. In the
    last court they come out of the Wardens' den, and the first tears its lower chains down.
- The first fight on the Tally Road comes in two halves: two Imps, then two out of husks.
- Coffins break. New ruins to find: statues, ramparts, a rib cage to walk through, a sunken ferry, carts and lamps.
- **The cage by the Wardens' den breaks too.** It swings from its gibbet when hit, then its chain gives and it comes down.
- The map editor places Brutes and the new ruins, and sets the waves of the place you look at.

### Changed

- **The gate wall is almost twice as high.** A second storey with tall windows, a wheel window over the gate and a parapet. Nobody sees over
  it any more: the vale shows only through its openings.
- **A longer way to the ink fall.** Past the gate the causeway runs on for 48 m, between broken pillars and lamps.
- **Cages come apart.** Bars, hoops and roof fall as loose iron, knock against each other and stay lying in a heap.
- **The Scavenger Brute smashes.** He drags the coffin palm down. To strike he turns his forearm over, takes the bar from below, leans aside and
  slowly heaves it to his shoulder; then it comes down in one very fast blow, in the middle in front of him. Dust, grit and stones fly where it lands.
- **The Brute keeps his distance.** He strikes from where the coffin reaches and no longer creeps closer after each blow.
- The Brute's hands are gnarled and uneven, with skinned knuckles and fingers that broke and healed badly. His coffin and stitches are rougher too.

### Fixed

- Rocks in front of the gate wall no longer show the light of its windows through them.

## [0.23.0] — Retrospective milestone — "Ink and weight"

### Added

- **The ink takes hold.** It is thicker than water: in a pool it has his legs at once, and the longer he stays, the deeper it draws him.
  He wades, hauling each foot out with cords of ink hanging from it. A dash tears him loose.
- **Molten rock dies in ink.** Fireballs that land in a pool, the river or the ink fall throw up a slow, heavy crown, glow on
  under the surface while a crust forms, and go out in a hiss of steam. Imp spit only sinks in. Marks on stone are as before.
- **Falls have weight.** Scoriath reaches for the ground as he drops off a ledge or a ramp and takes the landing in his knees, deeper from higher up.
- **Ledges no longer stop them.** Imps, Hellhounds and Brutes jump down up to 6 m to get to him, each in its own way: the Hellhound
  straight off the edge at a run, the Imp flailing, the Brute after gathering himself. Going up they still need a ramp. The Wardens keep to the ramps.
- **A finisher for the Hellhound.** Weak enough, it can be pinned by the skull and beaten through the neck. There is no soul in it to
  burn, so it gives back next to nothing: 2.5 % of his max HP, against 15 % for an Imp. Best kept for the last one standing.

### Changed

- **Scoriath's death.** The blow drives him back, his knees give, he looks up once more and goes over on his face, at his full weight.
  His fire ebbs with him down to a last coal, the camera comes round to where he lies, and his
  enemies finish their blow, lose interest and walk home.
- **The death screen waits for him to fall.** The display fades, then "You fell", the place it happened, and the choices below him.
  A click or key brings them up at once; Enter rises again.

### Fixed

- A single badly shaded pixel no longer flares up as a white flash for a frame.
- **The camera no longer twitches when you land many hits.** In the ultimate, every hit held Scoriath still for a moment while the
  camera ran on, so he jerked across the screen. Now only the world he hits stops, and rapid shots stop it less often.
- **Your aim no longer creeps downward under rapid fire.** Hits and footsteps move the picture, never the aim.
- Camera shake, hit kicks and the view's widening ease in instead of jumping, and swing slower and heavier. The camera glides
  over stairs and no longer jumps or pumps in and out as columns pass behind Scoriath.

## [0.22.0] — Retrospective milestone — "The Unbound Wardens"

### Added

- **The Wardens' den.** A ruined guard post in a black bluff on the east side of Arena I, chained shut and too dark to see
  into. Nobody can enter it.
- **The Unbound Wardens** break through the chains after the final wave. Each twin has his own health bar.
  Defeat both to open the gate.
- **The Wardens fight as a pair.** One presses while the other works round behind; after each blow they change places.
  He charges, bowed over his axe, nearly as fast as Scoriath runs. Both wind-ups are as long as before, but the blows
  themselves land in about a tenth of a second: all you see of the blade is the pale smear of the air it cut. With the **sweep** he
  shoots forward and reaches you from over 7 m away. The **chop** is the hardest hit in the arena and breaks up the paving where it lands.
  Nothing about his axe or his boot burns: that was never his.
- **The lantern.** From afar he raises it and walks at you, and your fire bends into the glass. Then he spills it: flames fly apart and
  come at you from all sides. Q or a stagger makes him drop it; shots from behind get past it.
- **The lantern shows what is in it.** Empty, it is dark, smoked glass. Every flame it swallows makes it burn brighter: embers, then
  fire, then flames that lick out through the bars and light the ground.
- **The Wardens' kick cannot be dodged.** Come too close, on any side, and the boot takes Scoriath off his feet: he flies, lands on his
  back, slides, lies there and scrambles up. The barrier takes the damage, not the throw. Nothing can hurt him until he stands again.
- **The Wardens throw a chain snare.** Keep away from them and one drives his axe into the stone, tears three chains off his hip,
  whirls them over his head and throws. Step aside late, dash through it or raise the barrier. If it takes Scoriath, it binds his
  arms to his body: he heaves against it twice, his heat runs into the iron, and he breaks out in a storm of links.
- **The last Warden drinks his brother's fire.** His roar throws Scoriath on his back, unless the barrier is up. He heals to at least half,
  burns, outruns Scoriath, strikes faster, follows every sweep with a backhand at whoever is still near, and his lantern fills by itself.
- The Wardens' armour is closed from every angle, their mail is torn and uneven, their mouths look alive, and their axes are longer.

### Changed

- Brutes are 20% larger and both Wardens are a third larger. Their hit volumes grow with them. The twins have a wider den and more room in the entrance shot.

## [0.21.0] — Retrospective milestone — "Scavenger Brute"

### Added

- **The Scavenger Brute**, the third enemy of Arena I. A three-armed giant in a sack hood
  drags a coffin by its handle. He is slow and takes 12 fireballs. He swings the coffin over his head and brings it down
  for 140 damage; sidestep or dash late in the swing, or break it with Q, and hit him while he hauls it back.
- **Three kinds of enemy in Arena I.** Hounds and six Brutes join the hunt in stages. Reinforcements come when two enemies remain.
- **Enemy testing ground.** Run `.\scripts\run.ps1 --test-enemy brute` to fight one enemy on a flat floor.
  F5 restarts the fight and F6 cycles through Imps, Hellhounds, Brutes and single Wardens.

### Changed

- **The Scavenger Brute has been remade up close.** His hood is a sagging sack, ripped over the mouth and stitched shut badly, with
  hardly a tooth showing. He has real hands and feet with nails, torn cloth that hangs, bandages, and skin that changes at every seam.
  Shoulders and hips no longer pinch or stretch when he swings the coffin.
- **Imps look like the dead they are.** Their skin is paler and greyer, still warm enough to stand out from the paving.
- **Imps no longer square up.** Their arms hang and drag as they walk and run. Before a spit the belly cramps: both
  hands clutch it, the Imp rears back, then folds over and retches.
- **The Hellhound's gallop is smoother.** Its legs reach, land and push off in one flow, without snapping.
- **Imp spit is smaller and a third faster** (32 m/s, was 24), with smaller splashes and stains. The warning before it is as
  long as before.
- **Arena I is larger**, about 97 × 82 m instead of 73 × 73, with an open yard in front of the den, a second sunken court in
  the west, more ruins, and two more ink pools.

### Fixed

- Imps step while recovering from a spit, including when backing away or strafing. Both arms stay clear of the torso during the finisher.
- The fallen Brute rests his head and hands on the ground.

## [0.20.1] — 2026-12-23 — "Housekeeping"

### Fixed

- The editor updates collision and the walkable area after moving, adding, removing or reshaping props.
  Release the mouse to see the new path around them.

### Changed

- Removed retired character assets and their Blender exporters. The credits now list the current models.
- Updated the Hellhound description to match its flayed body and stapled skull.
- Replaced obsolete setup guides with a README index and current asset rebuild instructions.

## [0.20.0] — 2026-12-23 — "Sun-Glint Vale"

### Added

- **The gate opens in a short cutscene.** When the last enemy is down, the picture cuts to the gate for about four
  seconds: the runes flare, it sinks, and Sun-Glint Vale lies behind it. Then you are back where you stood. Nothing tells
  you which way it is.
- **Sun-Glint Vale is a place.** Blue sky, small clouds and a bright green plain, seen through the windows, the breaches
  and the gate's bars from the first minute, and still there when you step through. Then Scoriath walks out into the grass, and it
  dissolves around him: there was only ever the old path, and the ink fall at its end. Any of the keys for the ultimate
  or the barrier, Enter or Esc skips either cutscene. The vale and its going have their own sound.
- **Scoriath can walk.** Slow and heavy, head up. So far only in that cutscene.
- **A causeway to the ink fall.** Behind the gate, the way out is now about 34 m long instead of 11. Old paving
  thins out over bare earth, columns and an arch stand on piers to both sides, crags close in, and lone
  pillars and mooring posts lean in Inkin.

### Changed

- **The ink fall is ink.** One heavy black sheet that sags, tears and folds, instead of straight pale lines. It
  roars louder the closer you come, the light and colour drain out of the air around it, and ink creeps toward you
  over the last slabs in thin veins.
- **The gate wall is a ruin, not a backdrop.** Whole stretches have fallen in, and you see and shoot through the
  gaps. The ledge along the top runs only where the wall still stands, and the rubble lies at its foot. A course of
  bones and skulls runs through the masonry. It is built on both sides, with heavy piers between the bays.
- **The vale was never there.** Walk out through the open gate, and the green view and its light in the windows
  come apart behind you.

### Fixed

- **The ink fall lands.** It no longer runs through the floor. It pours over a rock lip between cliffs and strikes
  Inkin behind three broken steps, with churning ink, spray and black drops where it hits.
- **The gate has somewhere to go.** It drops into a stone slot with iron lips and guide rails, and kicks up dust. It
  stays solid until it is down: you could walk through the bars while it sank.
- **Grass grows out of earth.** Tufts stand in low patches of soil where a flagstone is missing. They no longer
  poke through slabs, columns or walls.
- **No more pictures hanging in the air behind the wall.** The wall itself
  no longer vanishes when you look at it from behind.
- **The way out has a floor.** Past the open gate you fell through the ground. The causeway to the
  ink fall is now solid from edge to edge, and walking to its end finishes the arena.

## [0.19.0] — Retrospective milestone — "Fangs and Sludge"

### Added

- **Finish an Imp, get HP back.** An Imp below 30 % HP glows, and within 3.6 m the right mouse button appears over
  it. Press it: Scoriath charges in, takes it by the throat, drives his claws through it and slams it into the
  ground. Its fire runs into him and gives back 15 % of his max HP. It takes 1.8 s, he can be hit all the while and
  he cannot stop, so mind who else is near. Dying before the blow gives nothing. The button can be changed in
  Settings (`BALANCE.md` → *Finisher*).

### Changed

- **A new Imp.** Flayed, starved and horned, with ribs, sinew, torn cheeks and claws you can count, in red-brown instead
  of grey, so it stands out from the stone. Every movement is new: it limps, lopes, gags and rears up to spit, falls
  on its knees and then on its face. It backs away on its own steps instead of walking in reverse, and one movement
  now runs into the next. The yellow warning, the hit flash, burning and the glow of a weak Imp now light its
  outline and eyes; they no longer paint the whole body.
- **Imps spit black sludge.** It is a wet, ropey mass with a length of their own gut wound into it. It drips from their
  mouths, sheds drops in flight, splashes over Scoriath, and leaves splats that run down walls and dry up. The
  green ball is gone. Damage, speed and range are the same. It leaves
  the mouth of the new body, 1.15 m high and 0.6 m in front (was 0.95 and 0.35), and never from behind a wall.
- **The Hellhound is a new creature.** It no longer looks like a dog. It is what the Crafter puts together: flayed, muscle
  red, a bare skull stapled onto the wrong neck, legs that do not match, spines down its back and coals for eyes.
- **It moves like something heavy.** All its animations are new. It gallops with its whole back, leans into bends, slows
  for sharp ones and steps round on the spot instead of spinning. Its head stays on Scoriath. The leap comes off its
  haunches and ends in a slide. It must face him before it winds up, so running round behind it buys a moment. Damage and
  timing are unchanged, but it no longer stops dead: it slides about 0.7 m closer as it winds up and 0.4 m on after it lands.
- Updated the model credits for Scoriath, the Imp and the Hellhound.

### Fixed

- The Imp and the Hellhound no longer have thin white outlines and seams at a distance.

## [0.18.0] — Retrospective milestone — "Fire and Glass"

### Changed

- **The main attack is molten rock, not a disc of flame.** Each shot is a lump of melt in a ragged sheath of fire,
  with a burning wake that drifts and thins out behind it. Where it hits, fire and sparks spray off the surface,
  stone chips fly, and the spot chars, cracks and glows in the stone itself. Heavier shots leave bigger marks.
- **The slide (Shift) is faster, longer and scorches the ground.** He covers 9.5 m instead of 6.3 m in the same
  0.4 s, in a new low slide, and the view opens up with the speed. Behind him the ground is torn open: slabs heaved
  up on both sides, melt in the cracks, fire over it. It glows for about 3 s, cools to char and is gone after about 6 s.
  Long Stride now adds about 1.5 m.
- **Lava Wave (Q) tears the ground open.** Scoriath rears up, drives both claws into the ground and rips it apart
  with a roar. The wave is a wall of molten rock with fire on it; slabs of ground heave up along its path, chunks
  fly, and the path glows for about 3 s. The camera shakes and the sound is deeper and longer. Shaking never moves
  your aim. The wave now leaves 0.28 s after the key (was 0.15 s), and he stands rooted for 0.55 s; a dash breaks
  him free. Damage, range and cooldown are unchanged.
- **Reloading on the run has its own move.** He strikes his fists together in front of his chest, with sparks and a
  crack of stone, instead of hitting the air. Standing still he slams the ground as before, now with a light shake.
- **The barrier (E) is new from the ground up.** His forearms clash, and a thin shell of molten glass burns up round him
  from the ground, with broken plates of crust in its skin. It is clear in the middle, so you still see what you aim
  at. A blow lights up the spot, spit breaks on the glass, and a ripple runs through the cracks, and the shell glows more the less it can still take.
  When the time is up it burns away from the crown down, in glowing edges and embers. When it is broken, it bursts: the
  plates come apart and splinters fly. With Barrier Nova a wave of fire rolls out over the ground. Size, duration and
  protection are unchanged.
- **The ultimate (Space) is an eruption.** He folds shut while fire is drawn into him, then flings his claws over his
  horns and bursts: jets of fire, sparks and stone in every direction, a ring of fire along the ground, and the
  ground round him breaks up. While it lasts he boils: melt runs over his plates, tall flames stand on the cracks of
  his body, close to him and clear of the crosshair, and his footprints burn. The eruption itself does no damage. It comes 0.5 s after the key, he stands rooted for 1.15 s
  and cannot be hurt meanwhile; a dash breaks him free. The 10 s now count from the eruption.
- **Pyroclasm's last shot explodes.** It bursts into a ball of fire where it lands. Before, there was only a
  flash and a few thin embers. Damage and radius are unchanged.

### Fixed

- **Fire burns out behind "You fell".** Sparks, flames and glowing ground no longer hang still in the air when he dies.

## [0.17.0] — Retrospective milestone — "Molten Core"

### Changed

- **Scoriath is new from the ground up:** body, rig, surface and every animation. He is slabs of rock
  over a molten core. The rock is rigid and never stretches; when he moves, the cracks open and the
  lava shows. Flames lick out of his back and shoulders and trail his movement, embers shake loose, and
  drops of melt fall from his claws and cool on the ground. The fire goes out when he dies.
- **He moves like his weight.** A deep hunch, a lunging lope with dragging claws, a braced stop, stomping
  turns on the spot and his own way of backing off. He runs facing where he goes and twists his spine
  back to the aim to attack. Fireballs alternate between the claws. Wrists and fingers move in every
  clip, and the loincloth swings.
- **Scoriath's head is solid.** A closed dragon skull with clean ram horns; the floating bits and hanging strings
  are gone.
- **Scoriath's clothing is new.** A belt, hip plates and torn cloths that hang, swing and trail, and that his
  legs push aside instead of going through. The torso underneath is closed rock. The cloth has centuries in Inkin
  behind it: ripped to strips of uneven length, holed, patched, stained with rust and ink, its edges burnt and
  still smouldering. Belt and hip plates are chipped.
- **He gets up like it costs him.** In the opening he lies sprawled on the stone with the cloth fallen over his
  hips. He claws a hold, heaves, buckles, digs his toes in and heaves again, rests on one knee, and stands up into
  his hunch. His claws and feet stay where he plants them. He dies into the same sprawl. The cut to play no longer
  snaps his cloth and fire.
- **He smoulders, he doesn't burn.** Scoriath is no longer wrapped in flames. His cracks glow, and now and then one of
  them flares up for a moment, throws a few embers and goes dark again. The flames grow out of the cracks themselves
  and lie back in the wind when he runs. The ultimate is when he burns.
- **His fire burns like fire.** Embers are fine sparks that swirl, flicker and cool from yellow to dull red. The
  dash and his fireballs trail torn flames instead of round dots, and impacts throw thin sparks.
- **Lava looks like lava.** Lava Wave, the dash trail, Molten Wake, scorch marks and the barrier's rocks are
  glowing seams under dark crust that cool as they age. Fireballs, sparks and trails are streaks of
  fire instead of cubes.
- **Clear aim.** Scoriath's flames fade out where they would cover the crosshair.
- His rock keeps its dark colour next to his own fire, above all in the ultimate, instead of bleaching to beige.
- Dev: `--autoability` also takes `fire@t`, `walkback@t`, `walkside@t`, `look@t` (camera swings 120 degrees)
  `hurt@t` and `die@t`.

## [0.16.0] — Retrospective milestone — "Stone and Ash"

### Added

- **You can break things.** Urns, bone piles, cages and braziers go to pieces when Scoriath hits them. The first
  hits crack them, bend them and tip them over; the last one sends the pieces flying, and a low pile stays behind.
  An urn takes 2 fireballs, a brazier 4, a cage 5, bones 1. The Lava Wave, Pyroclasm and the barrier's nova count
  for more. A broken urn spills ink; a broken brazier spills its coals and goes dark. Each material has its own
  sound, enemies walk through where the prop stood, and a new run puts everything back (`BALANCE.md` →
  *Breakable props*).
- **Two new props from the lore.** Husks: the split shells souls leave behind when they are pressed into Imps
  (2 hits). Tally slabs: a Warden's count of the dead, in strokes of five (3 hits).
- **New urns.** The old model is gone. In its place are two in dark, fire-crazed clay: a tall one with two handles
  and a squat one with a lid.

### Changed

- **Arena I has its real surfaces.** Same layout, new models and materials: chipped stone blocks,
  fluted columns, a brick-and-rubble wall with a barred gate, cracked flagstones with wet mud
  and puddles between them, ledged boulders, dead grass, wooden piles and ruins out in the Inkin.
- **Atmosphere:** moving cloud, ground mist, new brazier flames and sparks, green light in the vale
  windows, an ink fall that runs, and violet sigils marking the exit instead of a purple slab.
- Enemies rising from the ink now push up a column of ink and cold sparks.
- Moved one brazier in Arena I two metres closer to the arch.
- Renderer: textured PBR surfaces, mipmaps, 4x MSAA and ambient occlusion.
- **Much faster, same picture.** The renderer culls objects outside the view, uses a depth prepass, caches the
  shadows of things that don't move and draws equal props together. On the RTX 4060 Laptop at 2560x1600: about
  100 to 180 FPS in the arena, 86 to 150 in a fight, with vsync on. Up to 64 lights can be in view (was 32 in total).
- Dev: `--perf <csv>` logs where each frame's time goes, `--render-off` switches single optimizations off
  (`docs/ARCHITECTURE.md`, *Performance*).

### Fixed

- **Shots hit what you see.** Fireballs and spit now stop on the stone, wood and iron as they are drawn, not on
  rough boxes around them. They used to fly through the beam on top of the arch, the sides of ramps, the wall
  above the gate, and nearly everything outside the arena: boulders, mooring posts, the pier, the distant ruins,
  the far wall and the cliffs. They also burst on empty air beside the gate and broken walls. Only the gaps in
  cages and between brazier legs stay closed: a fireball is too big for them. The crosshair aims at the same
  surfaces, and a shot fired right against a wall no longer starts behind it. The game starts about 0.6 s slower.
- The broken column on the east terrace no longer has a piece floating past the edge. Fallen column drums now
  block you where they lie; their collision was turned the wrong way.
- Fallen stones you can see now also block you: the loose block of a broken wall, the second drum of a
  fallen column and the entablature under a broken arch. The stone rims of the ink pools are solid too:
  you step up onto them instead of wading through them.
- **No more stutter at high frame rates.** Every third frame waited for the graphics card twice, so frames
  came in a 19 / 2 / 9 ms rhythm even when the average was fine. The longest frames in a fight went from
  26 to 14 ms. With vsync at 240 Hz, frames still alternate between one and two screen refreshes.
- **No more single-frame hitches** when the ultimate starts, when new text or damage numbers appear, or
  when the game writes to its log.
- **Motion is smooth above 60 FPS.** The hero, enemies, projectiles and fire move on every drawn frame
  instead of 60 times a second, and so does the camera.
- **The mouse no longer loses movement** on frames without a simulation step. Turning is more direct, and
  the same sensitivity setting now turns further. Lower it in the settings if it feels too fast.
- No more Vulkan errors in the terminal when you start a run, rise again or leave the map editor. The old
  ground was deleted while the current frame was still drawing it.
- The arena title and the level-up message sit on a smooth shadow instead of one with visible edges.

## [0.15.0] — 2026-12-19 — "Creatures of the Pit"

### Added
- Skinned Imp and Hellhound models with nine animations each. The Hellhound drops onto its hind legs and stiffens its tail when its lunge direction locks.
- Dead enemies finish their fall, lie still for one second and sink over 0.8 seconds. Kills still count immediately toward wave clear.

### Changed
- Imp spit now leaves the animated jaw. The arc starts about 0.95 m high and 0.35 m in front of the Imp, instead of 1.25 m above its feet. The line-of-sight check uses the same release point, so low cover now blocks more spit and Imps reposition for it.

## [0.14.0] — 2026-12-19 — "Scoriath's hands"

### Changed

- Scoriath raises both hands to reload. Flame and lava burst from his palms on recoil,
  with new pressure, impact and completion sounds at normal and ultimate speed (#9).
- E crosses his forearms and wraps him in orbiting basalt and lava. Protection still starts
  immediately in all directions. Hits flare, broken shields scatter and expired shields cool (#12).
- Q now takes **0.15 seconds** to launch. Aim and charge use are locked on press. The wave
  starts from Scoriath's position at release, with two eruptions under his hands converging
  into a rocky crest. Range, damage, travel speed and recharge are unchanged (#16b).
- Dev builds accept `reload@time` in `--autoability` after firing.

## [0.13.1] — 2026-12-16 — "Cast from the mold"

### Changed

- **Scoriath's body, again** (PLAYTEST #10, the v0.13.0 model was not good enough): the body
  is now a sculpt you generated from `references/scoriath_SECOND_REFERENCE.jpeg`, with its
  surface rebuilt: matte charcoal basalt with worn plate rims, lava only in the grooves between
  the plates (brightest on the sternum, forearms, knuckles and knees, an X across the back),
  two white-hot scowling eyes and a lava mouth, horns in their own colour. Same height (2.3 m),
  same rig, same 12 clips, same hitbox; 26k triangles. His hands are sculpted claws that move
  as one piece (the finger bones no longer bend them).
- His run cadence follows the new body: the run clip covers 6.52 m/s at 1× (was 6.97), so the
  feet still match the ground at the same move speed.

## [0.13.0] — 2026-12-15 — "Scoriath, reforged"

### Changed

- **Scoriath, reforged** (PLAYTEST #10): a new body after
  `references/scoriath_SECOND_REFERENCE.jpeg`. Still 2.3 m, but top-heavy: wide shoulders
  with big spikes, the head low and forward between them, forearms thicker than the upper
  arms with blades along the outer edge, huge clawed hands that hang near the knees, thick
  legs. The rock *is* the body: big basalt slabs (not small tiles) with lava in the seams,
  hottest on the chest, forearms and knuckles, an X across the back, and lava dripping from
  the forearms. Every existing animation plays on the new body; the arms swing a little
  wider (11° instead of 7°) to clear it. Same rig, same clips, same hitbox.
- **He moves like something heavy** (PLAYTEST #10): his body turns toward the aim more
  slowly (turn rate 10 → 6; your aim and shots are unchanged, they follow the camera); his
  chest leans into his acceleration: forward as he sets off, back as he stops, into a turn
  (up to ~11°); every step lands harder: a new step sound (`step_heavy`, six variants mixed
  from sounds already in the game, `assets/source/audio/footstep_heavy_mix.py`), a bigger
  ash puff at the planted foot (9 motes, was 5 under his centre) and a deeper camera dip
  (0.35°, was 0.18°). The last two are `feel.footfallAsh` / `feel.footfallKick` in
  `tuning.json`. Move speed, the dash and the run cycle are unchanged.
- Dev: `--autoability` takes `walk@t` / `walkturn@t` (1.6 s of scripted walking, straight or
  curving) and `shot@t` (a screenshot at that play time, saved next to `--screenshot`).

## [0.12.0] — 2026-12-15 — "Progression"

### Added

- **XP and levels** (PLAYTEST #18): kills give XP; levels give Nox. An Imp gives 10 XP, a
  Hellhound 15 (2.5 per fireball it takes to kill). XP to the next level is 40, then 10
  more each level (40, 50, 60 …), so Arena I's three waves give one level each. Each level
  pays **2 Nox**; every 3rd level (3, 6, 9 …) also pays **1 Pure Nox**. Level, XP and Nox
  reset every run. An XP bar with "LV n" sits under the HP bar; a level-up shows a toast
  ("LEVEL 3 · +2 NOX · +1 PURE NOX"), bursts embers round Scoriath and plays a new sound
  (`assets/source/audio/level_up_mix.py`). Curve and reasoning: `BALANCE.md` →
  *Progression*. Dev: `--level N` starts at level N.
- **A new skill tree** (PLAYTEST #17): 28 nodes in four branches out of the centre (Pyre
  up, Magma right, Ash down, Ward left), 20 minors and 8 majors, with four bridge minors
  between neighbouring branches. A minor costs 1 Nox, a major 1 Pure Nox; you can buy a
  node linked to one you own. Minors are small number bumps that never move a
  hits-to-kill breakpoint; majors change how an ability plays. Node list: PLAYTEST.md →
  `v0.12.0`; every number: `BALANCE.md` → *Skills*. The tree is data
  (`assets/data/skill_tree.json`, hot-reloaded in dev) and its descriptions show the live
  numbers. Dev: `--skills id,id` starts with nodes owned; `--skillview zoom,x,y[,node]`
  frames the tree for screenshots.
- **Six new majors:**
  - *Kindling* (Pyre): every fireball sets its target burning, as ult shots do.
  - *Pyroclasm* (Pyre): the last fireball of each clip is a heavy shot, bigger and
    brighter: 2× a fireball on the enemy it hits, and a 2.5 m burst of 1× on impact.
  - *Molten Wake* (Magma): the lava wave's path stays molten for 3 s; enemies standing in
    it burn at scorch DPS and are slowed.
  - *Twin Flow* (Magma): Q holds 2 charges, recharged one at a time; pips above the Q
    slot show them.
  - *Cinder Rush* (Ash): the dash goes through enemies; each one passed takes a
    fireball's damage and is staggered 0.5 s, which breaks a wind-up or a lunge.
  - *Returning Fire* (Ward): spit the barrier absorbs flies back at the Imp that spat it
    (a fireball's damage); a Hellhound that bites the barrier is set burning and
    staggered.
- **Skill indicator** (PLAYTEST #19): the SKILLS key hint under the currencies glows when
  a node can be bought. A minor in reach: a slow ember breath and "SKILLS +n" (how many
  you can buy). A major in reach: a faster gold pulse, a ring breathing out from the key
  and "SKILLS · MAJOR". The level-up toast ends with "TAB TO SPEND", using the bound key.

### Changed

- **Kills no longer give Nox or Pure Nox directly**; levels do (see above). Pure Nox now
  has a real rule: one every 3rd level.
- **The skill screen is a constellation**: full screen, pannable (drag empty space with
  the left button, or anywhere with the right) and zoomable toward the cursor (wheel,
  0.6–1.8×); Home or a double-click recentres. Owned paths glow, buyable nodes are lit,
  the rest is cold. The header shows level, XP and both currencies; the tooltip shows each
  number before → after. A click buys; there are no refunds within a run.
- The four v0.10 skills are now nodes of the tree: *Directional Dash* and *Momentum* in
  Ash, *Barrier Reload* and *Barrier Nova* in Ward. Minors cost 1 Nox (was 2) and majors
  1 Pure Nox (was 5).

## [0.11.0] — 2026-12-15 — "Kit and numbers"

### Changed

- **Stat pass** (PLAYTEST #24): the numbers now come from one model, written up with the
  reasoning in `BALANCE.md` → *Stat model* and checked by `nu_tests`.
  - **Damage is counted in fireballs.** A fireball does 34 (was 60), 0.32 s apart (was
    0.35), reload 1.5 s (was 1.75). Q and the barrier nova do 2 fireballs' worth (68), an
    ult fireball 46 plus burn (was 80), and scorch and burn 12/s (were 10).
  - **Enemy HP is a number of fireballs.** Imp: 130 HP, 4 fireballs (was 360 / 6), or Q +
    2. Hellhound: 200 HP, 6 fireballs, exactly one clip (was 280 / 5), or Q + 4.
  - **Enemy damage is a share of his HP.** Scoriath has 620 HP (was 500). Imp spit 46
    (7.4 %, 14 to kill him; was 40); Hellhound bite 84 (13.5 %, 8 to kill him; was 55).
    The barrier still absorbs half his HP (now 310).
  - Q cooldown 7 s (the cone was 3 s; the wave hits a whole line and breaks attacks).
    Dash cooldown 5 s (was 6).
- Dev: with `--aidebug 1` every hit on an enemy is logged with its HP left.

- **Q is a lava wave** (PLAYTEST #16a): instead of a 3 m melee cone, Scoriath sends a wave
  of molten rock rolling forward along his aim. Two flows start at his hands and meet in
  front of him, and the crest rolls on for 9 m at 15 m/s, widening from 2.4 m to 5 m. It
  climbs steps and ramps and flows down drops. Walls, terrace edges and the shore stop it;
  columns and props don't. Every enemy it passes on its level is hit **once**, carried
  2.8 m along the wave and **staggered** for 0.8 s: an Imp's spit wind-up is cancelled, and
  a Hellhound's growl or a lunge in flight is broken off. That is its job: hit a line of
  enemies and answer a lunging hound. Cast during the ultimate, it burns. The path glows
  and cools for 1.5 s and leaves scorch marks. Graybox look; the hands-to-the-ground
  animation is `v0.13` (#16b). New sound, mixed from sounds already in the game
  (`assets/source/audio/lava_wave_mix.py`). `tuning.json`: `abilities.lavaWave` (was
  `abilities.melee`). The Q binding keeps its saved setting; Controls calls it *Lava Wave*.
- **Shift is a sprint-dash** (PLAYTEST #13): instead of a 6.9 m blink, Scoriath bursts
  forward at 16 m/s for 0.45 s (about 6.5 m), easing back into a run at the end. You can
  see it and **steer** it: hold a direction key and the dash bends toward it, or turn the
  camera (up to 150 °/s). It stops at walls, columns and the shore instead of passing
  through. The scorch trail is laid where he actually runs, and embers kick up at his
  heels. *Directional Dash* now means the dash *starts* the way you are moving. There are
  no invulnerability frames: a hound's lunge is dodged by being somewhere else.
  `tuning.json`: `abilities.dash.speed`, `duration`, `turnRate` (`distance` is gone).
- Dev: `--autoability q@1.5,dash@3,dashleft@5` uses abilities at set times in play
  (`dashleft` / `dashright` steer the dash) for scripted checks.

## [0.10.0] — 2026-12-14 — "Enemies that think"

### Added

- **The Hellhound** (PLAYTEST #7): a fast melee hunter. It notices Scoriath from much
  farther than an Imp (26 m against 16), runs at 6.4 m/s (he runs at 7, so you can outrun it
  but not stand still and shoot), and while still far it comes at him from the side, so
  two hounds arrive from two directions. Close and on his level, it crouches, its cracks
  glow red and it growls (0.55 s), then it leaps 5 m and bites once for 55. It tracks him
  for most of the wind-up; the last part is the moment to sidestep or dash. After a leap it
  stands still for 0.7 s, the moment to hit back. 280 HP (5 fireballs). If he stands
  where it can't climb, it waits at the foot. The barrier absorbs bites like spit.
  Placeholder look (boxes) until its reference image is modelled. Numbers in `tuning.json`
  → `enemies.hellhound`, explained in `BALANCE.md`.
- **Hellhound sounds**: growl, leap-and-snap and death, 3 variants each, mixed from sounds
  already in the game (`assets/source/audio/hellhound_sounds_mix.py`).
- **Mixed waves**: waves name how many Imps and Hellhounds rise from the ink. Arena I:
  wave 1 is the four placed Imps; wave 2 is 2 Imps + 2 Hellhounds; wave 3 is 3 Imps + 2
  Hellhounds. The banner says when hounds are among them. The HUD counts **enemies**.
- **Map editor**: place a Hellhound; each ink wave has an Imp and a Hellhound count. Map
  files are v4 (old files load, their waves as Imps only).
- **Hellhound lore** in `LORE.md` (a proposal).
- Dev: `--aidebug 1` draws enemy paths, a clear-shot marker over each Imp and the spot it
  is walking to; `--wave N` starts a run at wave N.

### Changed

- **Enemies find their way** (PLAYTEST #5b): an enemy that can't walk straight at Scoriath
  follows a path over the navigation grid: around terraces and columns, up ramps and
  stairs. An Imp below the west terrace now takes the stairs instead of stopping at the
  wall. If he stands somewhere it can't reach, it goes as close as it can.
- **Packs spread out**: enemies push apart instead of stacking on one spot.
- **Imps look before they spit** (PLAYTEST #5b): an Imp only starts its spit when the arc
  would reach Scoriath. After half a second with no clear shot (`enemies.imp.repositionDelay`)
  it walks to a spot that has one: around the column, to the other side of the ruin, or up
  onto high ground, which it prefers. Imps pick spots apart from each other, so a pack
  spreads around cover instead of queuing behind it. A spit already wound up still flies:
  if he ducks behind cover during the wind-up, the cover takes it. While holding range,
  Imps sidestep now and then.

## [0.9.0] — 2026-12-14 — "High ground"

### Added

- **A bigger Arena I with high ground** (PLAYTEST #2): about 1.7× the old area (some
  73 × 73 m). In the middle, a **sunken court** with two ink pools, reached by stairs from
  the south, broken stairs from the north and a ramp from the east. On the west, a long
  **terrace** with a ramp, broken stairs and a **high ledge** above it. On the east, a
  broken terrace where an Imp waits. Two **ledges** stand either side of the gate, one
  reached by stairs and one by a ramp. Scoriath walks up ramps and stairs (steps up to
  0.4 m, slopes up to 50°).
- **Terrain pieces in the map editor**: Terrace, Ramp, Stairs and Basin (a sunken court). Add them
  from the panel, drag them (0.5 m / 15° snap, can be turned off), and set width, length,
  height, the height they stand at, yaw and a broken variant. The panel shows a ramp's
  slope. The arena rebuilds live while you drag. **Stand on the ground under it** drops a
  piece onto whatever is below it. **Show where enemies can walk** overlays the
  navigation grid.
- **Shots hit the world** (PLAYTEST #5a): fireballs and Imp spit stop at walls, columns,
  terrain, props, the gate and the ground, and splash into Inkin past the shore. Every hit
  throws embers (fire) or black-green ink (spit), leaves a scorch or ink mark that fades
  over 6–7 s, and gives a short light flash. **Standing behind a column blocks Imp spit.**
- **Impact sounds by material**, 3 variants each: stone (ground, terraces, walls,
  columns, ruins), wood (the gate), iron (cages, braziers), bone (bone piles) and an ink
  splat (spit, or any shot landing in ink). Spit plays the splat plus a quieter
  material knock. CC0, layered from Kenney Impact Sounds.
- **Navigation grid** (0.5 m cells) baked from the map: where an Imp can stand and which
  neighbouring cells it can step to. Wall feet and props are blocked.
- **Camera collision**: the camera moves in front of walls and terraces instead of
  looking through them, then eases back out.
- Dev flags: `--at x,z[,yaw[,pitch]]` (place Scoriath), `--cam x,y,z,yaw,pitch` and
  `--nav 1` (editor camera, nav overlay), `--autofire secs`.

### Changed

- Imps move on uneven ground. They stay on walkable cells, step up at most 0.45 m, don't
  walk off ledges or into terrace walls, and pick roam points on their own level. They
  slide along walls instead of stopping.
- The Q melee and the barrier nova only hit Imps within 1.6 m of Scoriath's height.
  Knockback can't push Imps through walls or off ledges.
- Dash climbs steps and ramps (up to 0.5 m) but not terrace walls, and keeps its height
  when it crosses a drop.
- Ink rises, scorch patches, ink pools, props and aggro rings sit on the ground at their
  height. Ink slow only applies at the pool's own height.
- Fireballs hit Imps by a swept test, so a fast shot at point-blank range can't pass
  through one. Imp spit hits Scoriath the same way.
- Columns collide as round shafts on a square plinth (was one wide box): Scoriath slides
  around them, and shots land on the stone, not in the air next to it.
- Spawn moved to the south end; the gate and next-level point moved north with the wall.
  The main-menu camera orbits wider and the shadow range covers the larger arena.
- Map files are **v3**: terrain pieces with `size`, and heights on everything. v1 and v2
  maps still load.

### Internal

- `terrain.hpp/.cpp` (in `NineUnderLogic`): terrain pieces, surface height, terrain
  raycast, nav grid bake. `arena_terrain.cpp`: the ground grid mesh and piece meshes.
  `surface.hpp`: a body's material in its physics user data.
- Engine: `PhysicsWorld::addMesh`, `addCylinder`, `setUserData`, raycast body filter,
  `RayHit::userData`; `Camera::setMaxDistance`, `pivot()`.
- `map_data.cpp` moved into `NineUnderLogic`. New tests: terrain, ramps, stairs, basins,
  terrain raycast, nav grid, map v3 round trip (28 test cases).

## [0.8.0] — 2026-12-14 — "Foundations + controls"

### Added

- **Rebindable controls** (PLAYTEST #15): Settings → **Controls** lists every action (move,
  fire, reload, Q, dash, barrier, ultimate, skill tree). Click one, then press a key or mouse
  button (Mouse 4 / 5 included); Esc cancels. Two actions on the same key are marked red
  with the other action's name. Esc, F1, F2, F11 and F12 can't be bound. **Reset to
  defaults**. Bindings are saved with the other settings (`bind_<action>` in
  `settings.ini`).
- HUD key badges (Q / Shift / E / Space, Tab for skills) show the current bindings.
- **`assets/data/tuning.json`**: every gameplay number in one file (player, abilities,
  Imp, wave timings, Nox and skill costs, hit feel). In a `dev` build the running game
  reloads it on save; a bad value or broken file is reported in the log and the previous
  values stay. Changing max HP keeps the current HP fraction.
- `scripts/sync_balance.ps1` writes `BALANCE.md`'s *Current* column from `tuning.json`;
  `nu_tests` fails if they disagree.
- Engine: the whole keyboard in `nu::Key`, `MouseButton::X1` / `X2`, latched mouse presses,
  `nu::InputBinding` (down / pressed / consume, names, settings ids), `Input::takeLastPress`,
  `Input::setMoveBindings`.
- Dev flag `--start controls`.

### Changed

- Defaults are unchanged: WASD, LMB, R, Q, Left Shift, E, Space, Tab. Intro skip is Enter
  or the Ultimate / Barrier key (Space / E by default) or a click.
- `BALANCE.md` lists one number per row with its `tuning.json` key. Two old rows were
  wrong and are now the real values: dash distance 6.9 m (said 6) and Q range 3.0 m (said 2.6).

### Internal

- `game_app.cpp` (2,300 lines) split by system into `game_abilities / combat / enemies /
  skills / menus / editor / render .cpp`.
- General enemy: `Enemy` + `EnemyArchetype` (`enemy.hpp`); the Imp is the first archetype.
  Map files unchanged.
- `RunState` holds HP, Nox, Pure Nox, skills and the wave; reset as one on a new run or retry.
- New dependency: `nlohmann-json` (vcpkg). New `NineUnderLogic` library shared with the tests.

## [0.7.1] — 2026-12-14 — "First-impression fixes"

### Added

- **Fullscreen** (borderless, desktop resolution): Settings → General checkbox, or **F11**
  anywhere.
- **Settings are saved** to `%APPDATA%\NineUnder\NineUnder\settings.ini` and restored at
  start: fullscreen, mouse sensitivity, interface scale, damage numbers, all volumes.
- Menu sounds: a stone-chip tick when the pointer moves onto a widget, an iron latch with
  a low thump and an ember hiss on click, a duller latch on BACK / Esc (CC0, layered;
  `assets/source/audio/ui_sounds_mix.py`). Replaces the muted click.
- The build version shows in the main menu's bottom-right corner and in the log.
- `docs/PROMPTS.md`: image prompts for reference art (Scoriath redesign, Imp, Hellhound),
  split into pending and used.
- Engine: `PhysicsWorld::raycast`, `Window::setFullscreen`, `nu::userDataDir`, key/value
  file helpers (`parseKeyValues` / `formatKeyValues`); `Key::F11`, `Key::Enter`.
- Dev flag `--start credits`.

### Changed

- Fireball speed 28 → 36 m/s.
- Shots fly to what the crosshair covers (the first enemy, prop, wall or ground along the
  camera ray), not to the ground behind it, so they no longer pass beside close targets.
- A new run starts with Scoriath lying on a large, level stone slab at the spawn. He no
  longer drops about 0.85 m onto the shore at the start, or after the fall-out safety net.
- The paving slabs sit lower (tops ~1.5–4 cm above the walking surface instead of 4–8.5 cm),
  so feet no longer sink into them.
- Intro skip: Space, E and Enter skip reliably. The key that skips is used up, ability
  input is ignored for 0.4 s afterwards, and fire waits for the mouse button to be released,
  so skipping can no longer fire the ultimate (or a fireball). The skip opens after 0.6 s
  (was 0.4).
- Settings: row labels in Cinzel. The Credits text is in EB Garamond, wraps inside the panel
  (it was clipped on the right) and scrolls when it is longer than the panel.

## [0.7.0] — 2026-12-14 — "Scoriath on the shore"

Cut retroactively: everything built between 0.6.0 and the first versioning rules
(`AGENTS.md` → Versioning). Visual overhaul, Arena I encounter loop, audio, GPU skinning,
Scoriath.

### Added

- One command builds and starts the game: `.\scripts\run.ps1` (enters the VS x64 dev shell
  itself; `-NoBuild`, `-BuildOnly`, `-Preset`, extra arguments go to the game). VS Code task
  "Run Nine Under".
- A new run opens with Scoriath waking on the shore of Inkin: the camera drifts in low over
  the water and the mist to his shoulder while his cracks reignite, then the arena banner
  and control. No music until then. Space / E / click / Esc skips; Retry skips it. Dev flag
  `--start intro`.
- Arena I outskirts: the land runs on into the fog on the east, west and north, with ruin
  silhouettes (column groups, fallen entablatures) standing in the mist; Inkin covers the
  south to the horizon, its far bank never seen. Broken steps lead from the spawn down into
  the water, beside a collapsed slab pier and the Ferryman's leaning mooring posts. The vale
  wall runs on past the island in both directions.
- Flagstone paving over the courtyard (irregular slabs, mud gaps, missing stones) with rain
  puddles in the sunken hollows.
- Water shading for Inkin, ink pools and puddles: drifting ripples and a fresnel
  reflection of the mist with a faint sun glint (`kMapWater` material flag).
- Engine: `Application::configureCharacter` (game sets the capsule), `Camera::setPivot`
  (over-the-shoulder look-at point) and `Camera::setFovY`; materials carry an emissive-map
  scale (read from glTF `emissiveFactor` × `KHR_materials_emissive_strength`) and ORM
  roughness / metallic / occlusion are now used in full.

- Dark-gothic UI theme: Cinzel / Cinzel Decorative / Inter fonts (OFL) replace the pixel
  font, so text is sharp at every interface scale.
- Main menu over a slowly orbiting view of the arena, with drifting embers and an ember-lit
  title; the Map Editor entry moves to a small corner link.
- New HUD: ornate HP bar with a trailing damage "chip" and low-HP pulse, barrier absorb bar,
  ember-diamond ammo, framed ability slots with radial cooldown sweep, seconds remaining,
  key badges and a "ready" flash; currency chips; "Imps remain" objective line; hit-marker
  crosshair that blooms while firing; enemy bars only when an Imp is aggroed or hurt, with a
  gold flash during its spit wind-up; outlined damage numbers that pop (DoT ticks smaller).
- Death screen ("You Fell", red fade, Rise Again / Main Menu), framed pause and settings
  panels, restyled skill tree with hover descriptions; 0.35 s fades between scenes.
- **F12** saves a screenshot to `screenshots/`. Dev flags: `--start <play|pause|death|settings|skills|editor>`,
  `--screenshot <png> --screenshot-after <sec>` (captures one frame, then quits).
- HDR rendering with post-processing: bloom, ACES tonemapping, exposure, colour grade
  (lift / gain / saturation / contrast), vignette and film grain.
- Directional shadows (2048² map fitted to the arena, 3×3 PCF), up to 32 point lights,
  hemisphere ambient, fresnel rim light and height fog.
- Additive and alpha-blended draws (sorted back-to-front) for VFX.
- Arena I relit as the Dread Pit: cold moonlit key light, violet void and low ink mist;
  ink pools and the ink shore glow and light their surroundings; fireballs, Imp spit, scorch
  zones, the barrier and the ultimate cast light; trail sparks and melee slashes glow
  additively; the barrier is a glowing ember shell; ember rune band on the gate; the player
  and Imps get ember / ink-violet rim light so they read against the dark ground. Gameplay
  and colliders are unchanged.

- Arena I encounter loop: the Imps placed in the map are wave 1; when they die the ink
  stirs, and the next wave climbs out of the ink pools after a short telegraph (bubbling
  violet column, light, sound). Risen Imps are untouchable while emerging and come out
  already hunting. When the last wave dies the gate sinks, its runes flare, and the path to
  the ink fall opens; the next-level marker only works after that. Waves are authored per
  map (`"waves"` in the map JSON, editable in the Map Editor); Arena I ships with 3 / 3 / 4.
- HUD: objective reads `WAVE n/N · IMPS k`, then "THE INK STIRS" between waves and "THE
  GATE STANDS OPEN" after the clear; large centred banners announce the arena, each new
  wave, and the gate opening (with Vareth's line).
- Arena set dressing: pillars (whole / broken / stump), arches, braziers (flickering light
  and rising embers), bone piles, urns and cages, all with colliders. Placeable in the Map
  Editor with yaw / scale / variant; drop a `models/env/<kind>.glb` to replace a stand-in.
- Drifting ash over the whole arena.
- Dev flag `--start cleared` (arena already cleared, gate opening).
- Sound for the whole kit and arena: fireball cast / hit, hook swing / hit, dash, barrier up /
  absorb / break, nova, ultimate roar and burn loop, reload, dry-fire click, footsteps (ash and
  ink), hurt, death, Imp spit wind-up / spit / death, Imps rising from the ink, the next wave
  stirring, the gate opening, UI clicks, skill unlock; an arena ambience bed and crackling
  braziers / bubbling ink pools you hear by position. Sounds are CC0 (Kenney) footsteps, clicks
  and latches plus effects generated with ElevenLabs; list and prompts in `docs/AUDIO.md`.
- Settings → Audio: separate Effects, Ambience and Music sliders under Master.
- Maddoc Ashgrave has a body: a hooded, ash-skinned pyre-keeper with ember eyes replaces the
  capsule. He idles, runs with a directional blend (forward, strafes, backpedal) whose pace
  follows his speed, and turns smoothly to face your aim. Every ability is acted out: cast,
  hook slash, a dodge in the dash direction, barrier guard, an arms-up roar for the ultimate,
  coal reload (paced to the reload time), flinch when hurt and a fall on death. Attacks while
  running use the upper body only; standing still, the whole body. A coal glows in his
  casting hand and flares on every throw; he smoulders during the ultimate. Model: KayKit
  Adventurers (CC0), recoloured (`assets/source/character/chr_pyre_keeper/`).
- Engine: GPU skinning. glTF skins, inverse-bind matrices and animation clips load into
  `nu::Skeleton` / `nu::AnimationClip`; linear / slerp sampling, per-joint masked blending,
  crossfading `nu::AnimationPlayer`; skinned mesh and shadow pipelines read a per-frame joint
  palette (`DrawItem::skinPalette`). Meshes parented under a bone (hoods, capes, held items)
  follow it. Unit tests cover sampling, crossfades, masks and the bind-pose palette.

### Changed

- **Scale: the protagonist is 2.3 m tall.** Capsule radius 0.45 → 0.5, total height 2.3 m.
  Body-relative reach scaled with him: melee range 2.6 → 3.0 m, dash 6 → 6.9 m, barrier
  nova radius 4 → 4.6 m. Arena I is 1.3× larger (about 55 × 57 m); maps are now
  `"version": 2` and older maps are scaled on load. Columns stand about 7.5 m, arches 6 m;
  braziers, urns and steps stay human-sized so the size reads.
- **Scoriath replaces Maddoc's body.** A 2.3 m basalt-plated demon with ram horns, claws,
  shoulder and shin shards and glowing magma cracks, modelled, baked and rigged in Blender
  (`assets/source/character/chr_scoriath/`) and animated with retargeted Quaternius UAL clips
  (CC0). His cracks "breathe" (slow ±25 % pulse), flare on cast, hurt and ult, and dim below
  35 % HP.
- Movement reads heavier: the legs turn toward where he moves (up to 70°, 40° backpedalling)
  while the torso keeps facing the aim. Turn rate 14 → 10. Each footfall plays the step,
  kicks up an ash puff (not in ink) and dips the camera slightly. Dash is a forward lunge in
  the dash direction instead of a sideways hop. Fireball is a left-palm thrust. Reload is
  him digging slag from his chest.
- Camera: eye-level over-the-shoulder view (pitch −12°, 6 m, FOV 55°, look-at point at
  his shoulder, offset 0.55 m right) instead of the high, steep look that made the arena
  read as a miniature. Fireballs leave from his shoulder toward the crosshair's aim point.
- Arena I mood follows the reference: a cold blue-grey dawn with a low pale sun behind the
  wall, thick mist that swallows every edge of the world, a slightly desaturated cool grade.
  All purple is gone: ink veins, pools, the river and the ink fall are near-black water;
  the Imps' rim is cold grey. The ink-rise telegraph is a dark plume.
- Arena I is no longer an island in the void: the cliff skirt, shore glow and spires are
  gone (see the outskirts above). Spawn moved to the top of the shore steps.
- Props: fluted Doric columns with capitals (broken ones leave two fallen drums), arches
  carry a full entablature, ink pools sit in broken stone basins with the ink above the
  paving, the gate is a heavy plank double door with iron straps and studs between square
  stone piers. Colliders follow the new sizes.
- Lore: the protagonist is Scoriath, an exile of Arena IV (`LORE.md`); Vareth's gate line
  is now "Go on, exile. I counted every one."
- HUD and menus look hand-made and hellish instead of clean and square: ability slots are
  irregular stone shards (icon, cooldown sweep and active band clipped to the shard) with
  smouldering embers under them when ready; the HP bar has a torn fill edge, thorned caps
  with nail heads, and blood that runs off it when you are hit; ammo pips are coals;
  currency chips and key badges have rough, chipped edges with wax-seal gems; panels are
  burnt and cracked with iron corner brackets; ornament rules are uneven scratches.
- "Madness": at low HP, in ink, or just after a hit, HUD frames sway more and HUD text
  bleeds a faint red double image. Menus stay steady.
- Swapchain is now UNORM; sRGB encoding happens in the final composite pass, so UI colours
  are no longer brightened by a second gamma encode.
- Slang is the single shader source: the GLSL copies (`mesh.vert` / `mesh.frag`) are gone and
  CMake compiles `shaders/*.slang` with slangc on every build (committed `.spv` files remain
  as a fallback when slangc is missing). `tools/compile_shaders.ps1` is Slang-only.
- Arena I is no longer a 140 m flat sandbox: it is a bounded, irregular island (about
  42 × 44 m) with a cliff falling into the mist, rubble along the edge and invisible walls,
  ink veins seeping in from the shore, and the river Inkin to the south. The vale wall has
  barred windows that leak warm light, buttresses and bone inlays; spires stand in the fog.
  New authored layout: spawn on the ink shore, a ruined courtyard ringed by pillars with
  three ink pools, and the gate approach.
- Dash stops at the island edge and in front of props instead of passing through them.
  Imps stay on the island and are pushed out of props.
- Ink pools are round, with a dark lip.
- Denser fog so the island edge fades out; shadow map refitted to the smaller arena.
- Retry faces the camera toward the gate, like a fresh start.
- Imp sounds and the hook hit are positional (panned and quieter with distance from the camera).
  The fireball hit is a loud, non-positional hit confirm (punch + flesh splat + sizzle, three
  variants) so it is always heard.

### Fixed

- The player's hit volume for Imp spit sat higher than his body (offset upward), so low
  shots could pass through his legs.
- The gate now sinks fully into the ground at the larger arena scale.
- Ruin (and every prop) collision is rebuilt when entering play and when leaving the Map
  Editor, so what you collide with matches what the editor shows.
- Ability icons were drawn gamma-darkened since the swapchain moved to UNORM (they were still
  uploaded as sRGB textures); they now show their true colours. Ability slots are slightly
  larger, key badges sit below the slot instead of over the art, and the cooldown dimming
  is lighter.
- Player / Imp capsules had inverted triangle winding, so back-face culling showed their
  inside; they now render (and light) correctly.
- The green spawn marker no longer appears in gameplay (editor and menu only).
- Map Editor saves in non-release builds now write to source `assets/maps/arena_i.json`
  instead of the staged `build/.../data/` copy, which every rebuild overwrote.

## [0.6.0] — 2026-10-12

### Added

- Visual skill tree (Start → two Minors → two Majors) with real effects:
  - Minor 1 (2 Nox): dash follows move input direction
  - Minor 2 (2 Nox): barrier expiry instantly refills ammo
  - Major 1 (5 Pure Nox): +50% move speed for 2s after dash
  - Major 2 (5 Pure Nox): barrier expiry nova (50 dmg + knockback)
- Map Editor (main menu): free cam, place/move Imps / ink pools / ruins, compulsory Spawn + Next Level markers, Imp aggro rings; saves `assets/maps/arena_i.json`
- Next Level marker returns to main menu on touch
- Ink pools slow the player by 50% while standing in them
- GUI scale setting (menus + HUD); replaces HUD-only scale

### Changed

- Arena walkable area expanded (larger floor / wall pushed back)
- Imp `!` stays while aggroed; any damage aggroes even outside radius
- Skill tree opens paused (no camera look); Imp kills grant +1 Nox and +1 Pure Nox (stub)

### Removed

- Upper-right Arena I helper panel
- **F1** free-cam and **F2** mouse-toggle binds from gameplay

## [0.5.0] — 2026-10-12

### Added

- Imp attack telegraph: yellow flash + `imp_windup.wav` (randomized pitch) before spit.
- Light combat feel: brief hitstop + camera pitch nudge on melee / fireball / ult hits.
- HUD scale slider (General settings); default scale 1.5.
- Keybind labels under ability slots (**Q** / **SHIFT** / **E** / **SPACE**).
- Manual reload with **R** (mid-clip, shooter-style).
- Currencies: **Nox** (+1 on Imp kill) and **Pure Nox** (stub); top-left HUD boxes.
- Skill tree overlay (**TAB**): placeholder Minor / Major skills (no effects yet).
- `BALANCE.md` hybrid tuning workspace (current numbers + suggested changes).

### Changed

- Ability binds: melee **Q**, scorched dash **Shift**, barrier **E**, ult **Space** (was Q/E/R/F).
- Show-mouse toggle moved from **Tab** to **F2**.
- Helper panel moved to upper-right; currencies / skill-tree entry occupy upper-left.
- Burn and scorch DoT floating numbers tick every 0.5s instead of ~0.1s chunks.
- Input: key press latches survive frames with no fixed step (fixes missed ability presses).

### Removed

- Molten barrier no longer grants unlimited ammo / skips reload while active.

## [0.4.0] — 2026-10-11

### Added

- Ability kit: **Q** melee (icon), **E** scorched dash (6s CD), **R** molten barrier (16s CD), **F** ult (45s CD).
- Ult buff (10s): faster fire/reload, 80 dmg shots, stackable burn (2s / 10 DPS).
- Scorched trail: 50% enemy slow + 10 DPS for 3s; barrier absorbs spit up to 50% max HP / 4s and skips reload.
- Settings (main + pause): General (mouse sensitivity, damage numbers), Audio (volume), Credits (Zapsplat).
- Damage red vignette (flash on hit; persistent when low HP).
- Ability icons from `assets/ui/icons/`.

### Changed

- Imp retreat speed slower than chase so melee approach is viable.
- Imp spit projectile speed increased.

## [0.3.0] — 2026-10-11

### Added

- Imp roam + aggro AI: notice bang, mid-range chase, parabolic spit (40 damage).
- Player melee ability (**Q**): 100 damage + knockback, 3s cooldown; ability slot HUD (3 basic + ult).
- Ammo pips (6 yellow rectangles) above HP bar with fill-on-reload.
- FPS counter (upper right); fireball trail VFX.
- Distant Imp spawn so aggro radius is testable on approach.

### Fixed

- Quit-time Vulkan validation: wait for GPU idle before freeing meshes/descriptor sets.

### Removed

- **F2** player-kill debug bind.

## [0.2.0] — 2026-10-11

### Added

- Player ranged attack (LMB): forward projectile, 60 damage, fire rate, reload after 6 shots.
- Player HP (500) with bottom-left HP bar; center-screen attack crosshair.
- Imp takes damage from projectiles; hit flash, floating damage numbers, `fireball_hit.wav`.
- Pause menu (Esc: Resume / Main Menu) and death menu (Play Again / Main Menu).
- **F2** now kills the player (opens death menu).

### Fixed

- Vulkan validation: ImGui loader no longer queries instance-level entry points via `vkGetDeviceProcAddr`.
- Swapchain present semaphore reuse (per-image `renderFinished` + image-in-flight fences); reduces shutdown hitch.
- Imp world HP bar Y drift when orbiting the camera (Vulkan NDC Y mapping).

### Removed

- Temporary **F2** Imp kill/respawn audio test.

## [0.1.1] — 2026-10-11

### Added

- Main menu with **Play** / **Quit** (Esc from play returns to menu).
- Immobile **Imp** enemy placeholder (360 HP, world-space HP bar, capsule mesh).
- Temporary **F2** kill/respawn for Imp audio testing.
- Imp death SFX (`assets/audio/sfx/imp_death.wav`) with random pitch shift.
- Two Arena I instances of `prop_ink_urn` from the authored urn GLB.
- `AudioEngine::playSound` / `update` one-shot playback helpers.



### Changed

- Jump removed (Space no longer launches the character).
- Sample runtime prop is now `prop_ink_urn` (practice cube remains for cooker CI).



### Removed

- `prop_ruin_block_a` sample asset and all game load paths for it.



## [0.1.0] — 2026-10-10



### Added

- Initial project scaffold: CMake + vcpkg, `nu_engine` / `NineUnder` split.
- M0–M3 setup path: SDL3 window, Vulkan 1.3 bring-up, glTF/PBR pipeline hooks,
Jolt character sandbox, graybox Arena I scene.
- **3D content pipeline** (`tools/content` / `nu-content`): asset manifests,
budgets, Blender headless process/export, ComfyUI workflow stubs (TripoSG /
TripoSR / Hunyuan3D-mini), validate + HTML report.
- Textured static `ModelAsset` (tangents, PBR maps, `COL_*` collision,
`SPAWN_*` prefabs), material descriptor set, cooker `--validate` / meshopt /
KTX2 dump, dev model hot-reload.
- Docs: `ASSET_PIPELINE.md`, `CHARACTERS.md` (`nu_humanoid` + ozz evaluation),
`LEVELS.md`, `HOWTO_3D_PIPELINE.md`, `MCP_SETUP.md`.

