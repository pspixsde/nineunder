# Audio — Nine Under

How sound is wired, where files go, and where each sound comes from.

## Where files go

| Folder | Holds | Bus (Settings slider) |
|--------|-------|-----------------------|
| `assets/audio/sfx/` | one-shot events, `loop_ult`, `loop_swarm` | Effects |
| `assets/audio/amb/` | ambience beds and world loops | Ambience |
| `assets/audio/music/` | menu / arena music | Music |

- Name a file after its event stem: `fireball_cast.ogg`, or variants `fireball_cast_01.ogg`,
  `fireball_cast_02.ogg`, … A random variant plays each time, never the same one twice in a row.
- `.ogg`, `.wav`, `.flac` and `.mp3` all work. Prefer `.ogg` (small) for anything over a second.
- Dev builds read straight from `assets/audio/`; files are picked up when you press Play (no
  rebuild). The build also copies them into `data/audio/` for release.
- The log line `Sound bank: N/32 sound events, M/6 loops have their own files` shows coverage.
- Every file that is not ours gets a row in `assets/THIRD_PARTY.md`.

Code: event table in `game/src/sound_bank.cpp`, hooks in `game/src/game_app.cpp`,
`game/src/game_encounter.cpp`, beds / footsteps / listener in `game/src/game_audio.cpp`,
engine in `engine/audio/` (`nu::AudioEngine`).

## Events

Fallback = what plays if the event's own files are removed (a pitch-shifted other event).

| Stem | When | Heard | Fallback (no own file) | Source |
|------|------|-------|-------------|----------------|
| `fireball_cast` | each fireball (LMB) | player | — | ElevenLabs |
| `fireball_hit` | fireball hits an Imp (`_01..03`) | global (hit confirm) | — | Kenney + ElevenLabs mix |
| `slash_swing` | (no longer played by Q since v0.11; a source for mixes) | player | — | ElevenLabs |
| `slash_hit` | the lava wave (Q) first connects | at the enemy | `fireball_hit` ×0.82 | ElevenLabs |
| `ability_lava_wave` (3) | Q: the ground cracks, molten rock surges | where the wave starts | `slash_swing` ×0.7 | Own mix (`ult_start` + CC0 Kenney + synth) |
| `dash` | Shift | player | — | ElevenLabs |
| `barrier_up` | E | player | — | ElevenLabs |
| `barrier_hit` | spit absorbed by the barrier | player | — | ElevenLabs |
| `barrier_break` | barrier broken (soft when it just expires) | player | — | ElevenLabs |
| `barrier_nova` | Major 2 nova | player | `fireball_hit` ×0.78 | ElevenLabs |
| `ult_start` | Space | player | — | ElevenLabs |
| `reload` / `reload_fast` | reload starts (auto or R) | player | - | Synthesized pressure |
| `reload_impact` | both palms recoil at 55% (standing); his claws go into the ground on Q | player | - | Kenney Impact Sounds + synth |
| `reload_clash` | reload on the run: his fists meet at 55% | player | `reload_impact` ×1.35 | Kenney Impact Sounds + synth |
| `reload_done` | reload finished | player | - | Synthesized fire |
| `empty_click` | LMB pressed while reloading | player | — | CC0 (Kenney) |
| `step_heavy` (6) | each foot plant of his run (v0.13.0) | player | `step_ash` ×0.85 | Own mix (`step_ash` + `impact_stone` + synth) |
| `step_ash` (10) | source for `step_heavy`; the `step_ink` placeholder | — | — | CC0 (Kenney) |
| `step_ink` | footstep in an ink pool | player | `step_ash` ×0.8 | ElevenLabs |
| `ink_pull` (4) | a leg torn out of the ink | player | `step_ink` ×0.8 | Own mix |
| `land_heavy` (3) | Scoriath comes down off a ledge; a Hellhound or an Imp, quieter | player / at the enemy | `reload_impact` ×0.9 | Own mix |
| `player_hurt` | hit (max ~3/s) | player | — | ElevenLabs |
| `player_death` | death | player | — | ElevenLabs |
| `imp_windup` | Imp starts its spit | at Imp | — | Zapsplat |
| `imp_spit` | Imp spits | at Imp | — | ElevenLabs |
| `imp_death` | Imp dies | at Imp | — | Zapsplat |
| `finisher_grab` | finisher: his hand closes on the Imp's throat, or the Hellhound's skull | at the victim | `slash_hit` ×1.25 | Own mix (CC0 Kenney + `imp_windup`) |
| `finisher_blow` | finisher: his claws go through it, 0.72 s in (Hellhound: 0.68) | at the victim | `slash_hit` ×0.75 | Own mix (CC0 Kenney + synth) |
| `finisher_slam` | finisher: it hits the ground, 1.26 s in (Hellhound: 0.34, quieter) | at the victim | `reload_impact` ×0.8 | Own mix (CC0 Kenney + synth) |
| `finisher_heal` | finisher: its fire runs into him (Hellhound: faint) | player | `barrier_up` ×0.8 | Own mix (synth) |
| `hellhound_growl` (3) | Hellhound starts its lunge wind-up | at hound | `imp_windup` ×0.55 | Own mix (synth growl + `imp_windup`) |
| `hellhound_lunge` (3) | Hellhound leaps (snap at 0.16 s) | at hound | `slash_swing` ×1.2 | Own mix (`slash_swing` + CC0 Kenney) |
| `hellhound_death` (3) | Hellhound dies | at hound | `imp_death` ×0.6 | Own mix (`imp_death` + synth + CC0 Kenney) |
| `brute_windup` | Brute swings the coffin up | at Brute | `hellhound_growl` ×0.62 | Placeholder only |
| `brute_swing` | Brute brings it down | at Brute | `slash_swing` ×0.6 | Placeholder only |
| `brute_slam` | the coffin lands | where it lands | `finisher_slam` ×0.75 | Placeholder only |
| `brute_death` | Brute dies | at Brute | `hellhound_death` ×0.62 | Placeholder only |
| `nest_wake` (2) | a nest clenches and its holes tear open (at 0.34 s) | at nest | `husk_hatch` ×0.6 | Own work, synthesized (`hive_mix.py`) |
| `nest_hit` (2) | a shot goes into it | at nest | `ink_splat` ×0.8 | Own work, same script |
| `nest_burst` (2) | it bursts | at nest | `husk_hatch` ×0.5 | Own work, same script |
| `swarmer_emerge` (3) | one squeezes out of a hole, or crawls out of the wreck | at swarmer | `ink_splat` ×1.3 | Own work, same script |
| `swarmer_rear` (3) | jaws clicking faster and faster: it is about to dive | at swarmer | `imp_windup` ×1.6 | Own work, same script |
| `swarmer_dart` (3) | it dives, or takes off from the ground | at swarmer | `slash_swing` ×1.6 | Own work, same script |
| `swarmer_bite` (3) | its jaws meet in him, the barrier or the husk | at swarmer | `impact_bone` ×1.5 | Own work, same script |
| `swarmer_death` (3), `swarmer_land` (3) | it dies; it hits the ground | at swarmer | `impact_bone` ×1.2, ×0.8 | Own work, same script |
| `sludge_windup` | it draws its tentacle back, or gets ready to lash | at Sludge | `imp_windup` ×0.52 | Placeholder only |
| `sludge_strike` | the tentacle shoots out, or it beats with it | at Sludge | `slash_swing` ×0.78 | Placeholder only |
| `sludge_hit` | the club lands | at Sludge | `slash_hit` ×0.62 | Placeholder only |
| `sludge_let_go` | it pulls its feet out of the ceiling: the warning of its fall | at Sludge | `imp_death` ×0.7 | Placeholder only |
| `sludge_slam` | it hits the ground | at Sludge | `finisher_slam` ×0.68 | Placeholder only |
| `sludge_drip` | bile drips off it while it hangs: he may hear it before he sees it | at Sludge | `step_ink` ×1.5 | Placeholder only |
| `sludge_death` | Walking Sludge dies | at Sludge | `imp_death` ×0.45 | Placeholder only |
| `husk_hatch` (3) | an Imp comes out of its husk, with `break_bone` | at husk | `imp_windup` ×0.77 | Own mix (synth + CC0 Kenney + `imp_windup`) |
| `wave_stir` (3) | the next wave stirs: rock groans, husks creak | global | `imp_windup` ×0.55 | Own mix (synth + CC0 Kenney) |
| `gate_open` | arena cleared | global | `fireball_hit` ×0.45 | ElevenLabs |
| `impact_stone` (3 variants) | a fireball or spit hits stone: ground, terraces, walls, columns, ruins | at impact | `fireball_hit` ×0.7 | CC0 (Kenney), layered |
| `impact_wood` (3) | a shot hits the gate | at impact | `impact_stone` ×0.85 | CC0 (Kenney), layered |
| `impact_iron` (3) | a shot hits a cage or a brazier | at impact | `impact_stone` ×1.2 | CC0 (Kenney), layered |
| `impact_bone` (3) | a shot lands on a bone pile or a husk | at impact | `impact_stone` ×1.3 | CC0 (Kenney), layered |
| `impact_clay` (3) | a shot hits an urn | at impact | `impact_stone` ×1.3 | CC0 (Kenney), layered |
| `break_clay` / `break_stone` / `break_iron` / `break_bone` (3 each) | an urn / a tally slab / a cage or brazier / bones or a husk go to pieces | at the prop | that material's `impact_*`, slower | CC0 (Kenney), layered |
| `ink_splat` (3) | Imp spit hits anything but Scoriath; any shot lands in ink | at impact | `step_ink` ×0.8 | CC0 (Kenney), layered |
| `ink_quench` (3) | molten rock goes out in ink | at impact | `reload_done` ×0.7 | Own mix |
| `ui_hover` (3 variants) | pointer moves onto a menu / editor / skill-tree widget | UI | — | CC0 (Kenney), layered |
| `ui_confirm` | any menu / editor / skill-tree widget click | UI | — | CC0 (Kenney) + own sizzle, layered |
| `ui_back` | BACK, Esc out of a menu | UI | `ui_confirm` ×0.8 | CC0 (Kenney), layered |
| `skill_unlock` | skill bought | UI | — | ElevenLabs |
| `level_up` | XP fills a level (v0.12.0) | UI | `skill_unlock` ×0.75 | Own mix (`ult_start` + `skill_unlock` + synth) |

| Loop | Folder | Where | Source |
|------|--------|-------|----------------|
| `amb_arena` | amb | everywhere (menu too) | ElevenLabs |
| `loop_brazier` | amb | each brazier, 1.5–12 m falloff | ElevenLabs |
| `loop_ink_pool` | amb | each ink pool, 1.5–10 m falloff | ElevenLabs |
| `loop_ink_fall` | amb | the ink fall behind the gate, 6–38 m falloff; silent while the vale stands | own work, synthesized (`assets/source/audio/ink_fall_mix.py`) |
| `loop_vale` | amb | the vale in the gate's cutscenes; fades as it dissolves | own work, synthesized (`assets/source/audio/vale_mix.py`) |
| `vale_fade` | amb | the vale dissolving. Played once: the scene ends before the file does | own work, same script |
| `loop_ult` | sfx | while the ultimate is active | ElevenLabs |
| `loop_swarm` | sfx | wings: one bed for all swarmers in the air, louder the more there are, from where most of them are | own work, synthesized (`assets/source/audio/hive_mix.py`) |
| `music_menu` | music | menus | later (optional) |
| `music_arena` | music | in a run | later (optional) |

## Status (2026-12-13)

All 32 events (5 added in v0.9.0) and 4 of 6 loops have files (music is optional and not made yet). Levels were
matched with a static gain per file: one-shots about −24 dB mean, `loop_ult` −26 dB, beds
−30 dB (very transient sounds are peak-capped at −1 dB, so they sit lower). Old Zapsplat
`fireball_hit.wav` moved to `assets/source/audio/zapsplat/` (it was ~20 dB louder than the rest).

`fireball_hit_01..03` (2026-12-13 fix): the ElevenLabs hit was one 50 ms click plus a −40 dB tail,
so it vanished in play. Each variant now layers Kenney `impactPunch_heavy_000/001/002` (pitched
down ×0.82/0.88/0.78) + `impactSoft_heavy_000/002/004` (×0.9, −7 dB) + the ElevenLabs sizzle
(spike limited, tail lifted), soft-clipped and set to −10 dB loudest-50 ms (peers sit −11 to
−15). Script: `assets/source/audio/fireball_hit_mix.py`; old clip kept as
`assets/source/audio/elevenlabs/fireball_hit_sizzle.ogg`. It plays non-positional.

## CC0 (Kenney, kenney.nl — CC0 1.0)

Full packs (with `License.txt`) are in `assets/source/audio/kenney/<pack>/`:

- **RPG Audio** → `footstep00–09` = `step_ash_01..10`, `metalClick` = `empty_click`
- **Recharge** cues are rebuilt with `python assets/source/audio/reload_mix.py` (numpy and ffmpeg).
- **Interface Sounds** → `click_001` was `ui_click` (replaced in v0.7.1: too muted)
- **Menu sounds (v0.7.1)** — `assets/source/audio/ui_sounds_mix.py` (numpy + ffmpeg):
  `ui_hover_01..03` = Impact `impactMining_000..002` ×0.72, 160 ms (stone chip);
  `ui_confirm` = RPG `metalLatch` ×0.8 + Impact `impactPunch_heavy_001` ×0.6 (low thump) +
  the `fireball_hit_sizzle` tail band-passed (ember hiss); `ui_back` = RPG `metalClick` ×0.62
  + Impact `impactSoft_medium_002` ×0.7, low-passed. Levels: loudest 50 ms at −27 / −15 /
  −20 dB.
- **Impact Sounds** → `impactPunch_heavy_000–002` + `impactSoft_heavy_000/002/004` layered
  into `fireball_hit_01..03`
- **World impacts (v0.9.0)** — `assets/source/audio/impact_sounds_mix.py`, three variants each:
  `impact_stone` = `impactMining_000/002/004` ×0.8 + `impactPunch_heavy_000..002` ×0.7;
  `impact_wood` = `impactWood_heavy` + `impactPlank_medium` ×0.9; `impact_iron` =
  `impactMetal_heavy` ×0.85 + `impactMetal_medium`; `impact_bone` = `impactWood_light` ×1.4 +
  `impactPlate_light` ×1.2; `ink_splat` = `impactSoft_heavy` ×0.7 + `impactSoft_medium` ×0.85.
  Levels: loudest 50 ms at −16 to −18 dB. Spit plays `ink_splat` plus the surface sound at 45 %.
- **Waves on their way** — `assets/source/audio/hatch_mix.py`, three variants each: `wave_stir` = low filtered noise + `impactMining` ×0.4 +
  `impactWood_light` ×0.5–0.8 creaking faster and faster; `husk_hatch` = tearing noise + `impactSoft_medium` ×0.7 + `imp_windup` ×0.8–0.9.
  Levels: loudest 50 ms at −19 / −17 dB.
- **Hellhound (v0.10.0)** — `assets/source/audio/hellhound_sounds_mix.py`, three variants each,
  no new recordings or generation. `hellhound_growl` = a synthesised growl (noise through
  two throat formants at 230 / 640 Hz, pulsed at 26–31 Hz like vocal fry, swelling over the
  wind-up) + `imp_windup` ×0.5 low-passed; `hellhound_lunge` = `slash_swing` ×1.2 + a jaw snap
  (`impactPunch_medium` ×1.3 + `impactWood_light` ×1.7) at 0.16 s; `hellhound_death` =
  `imp_death` ×0.6 + a falling growl (30 → 11 Hz) + `impactSoft_heavy` ×0.6 as the body lands.
  Levels: loudest 50 ms at −15 to −17 dB.
- **Lava wave (v0.11.0)** — `assets/source/audio/lava_wave_mix.py`, three variants, no new
  recordings or generation. `ability_lava_wave` = the ground cracking (`impactPlate_heavy`
  ×0.55 + `impactMining` ×0.5, low-passed) + the surge (`ult_start` ×0.8, low-passed) + a
  synthesised rolling rumble (brown noise, 40–160 Hz) + a sparse lava crackle, over a falling
  sub drop (74 → 31 Hz) and a second, deeper crack. 2.0 s; loudest 50 ms at −11 dB.
- **Level up (v0.12.0)** — `assets/source/audio/level_up_mix.py`, one file, no new recordings
  or generation. `level_up` = a low swell (`ult_start` ×0.7, low-passed) + a struck low-metal
  chord rising A2 → E3 → A3 (synthesised bell partials) + `skill_unlock` ×0.85 under the last
  step + an ember crackle. 1.6 s; loudest 50 ms at −16 dB.
- **Finisher (v0.19.0)** — `assets/source/audio/finisher_mix.py`, one file each, no new recordings
  or generation; the recipe is in the script's header. Loudest 50 ms: grab −15 dB, blow −11,
  slam −12, heal −18. In ffmpeg, write `bandpass=…:t=h:w=…`: without `t=h` the width is a Q
  factor and the filter whistles.
- **Chain snare** — `assets/source/audio/snare_mix.py`: `snare_draw`, `snare_whirl`, `snare_catch`, `snare_strain`, `snare_break`, `snare_fall`;
  no new recordings or generation; the recipe is in the script's header.
- **Ink and landings** — `assets/source/audio/ink_sounds_mix.py`: `ink_quench`, `ink_pull`, `land_heavy`; no new recordings
  or generation; the recipe is in the script.
- **Heavy footsteps (v0.13.0)** — `assets/source/audio/footstep_heavy_mix.py`, six variants,
  no new recordings or generation. `step_heavy` = a sub thump (48–58 Hz sine dropping in
  pitch, 90 ms decay) + `impact_stone` ×0.6, low-passed at 900 Hz + `step_ash` ×0.8 for the
  crunch. 0.45 s; peak −1 dB. Its energy sits ~10 dB above `step_ash`, so the bank plays it at
  0.16 (`step_ash` was 0.35).

## ElevenLabs (generated 2026-12-13)

Model `eleven_text_to_sound_v3`, prompt influence 0.5, one take each (lean set), via the
ElevenLabs connector into the flow "Nine Under - Arena I SFX (lean set)" — re-run a node
there to get another take. MP3 → OGG (Vorbis q5), leading silence trimmed on one-shots.

| File | Len | Prompt |
|------|-----|--------|
| `fireball_cast` | 1.0 s | Handful of burning coals flung through the air, fast fiery whoosh with crackling embers, close-mic |
| `fireball_hit` | 1.2 s | Burning coal striking flesh, meaty thump with a sharp sizzle and ember spray |
| `slash_swing` | 0.8 s | Heavy iron hook swung fast, low metallic whoosh with crackling sparks |
| `slash_hit` | 0.8 s | Iron hook tearing into leathery hide, wet meaty impact with a short sizzle |
| `dash` | 0.7 s | Sudden burst of fire and smoke, fast low whoosh |
| `barrier_up` | 1.5 s | Thick smoke billowing up fast, deep rumbling exhale with glowing coals crackling |
| `barrier_hit` | 0.6 s | Glob of acid splashing against hot smoke, short sharp sizzle |
| `barrier_break` | 1.2 s | Hollow smoky whump collapsing, scattering dying embers |
| `barrier_nova` | 1.5 s | Explosive blast of fire and smoke, deep boom with a roaring flame rush |
| `ult_start` | 2.5 s | Monstrous demon roar rising out of roaring flames, deep guttural growl |
| `reload` (retired in v0.14) | 1.5 s | Coals scooped and shaken in an iron censer, rattling embers and metal clinks |
| `step_ink` | 0.5 s | Single footstep in thick sticky tar, slow wet squelch |
| `player_hurt` | 0.6 s | Gruff man's short pained grunt through clenched teeth |
| `player_death` | 2.5 s | Man's long dying groan, slowly fading to silence |
| `imp_spit` | 0.6 s | Small creature hawking and spitting a wet glob of acid |
| `ink_rise` (retired) | 2.0 s | Thick black tar bubbling up as a small creature claws out with a gurgling hiss |
| `wave_stir` (retired, own mix now) | 2.5 s | Tar pit swelling and bubbling with a low ominous rumble |
| `gate_open` | 4.0 s | Massive stone gate grinding and sinking into the ground, heavy rumble and rattling chains |
| `skill_unlock` | 1.5 s | Coal flaring to life with a whoosh and a low resonant bell toll |
| `amb_arena` (loop) | 30 s | Desolate wasteland ambience, low howling wind, faint distant moans, dripping, deep drone |
| `loop_brazier` (loop) | 10 s | Crackling fire in an iron brazier, steady glowing coals, close-mic |
| `loop_ink_pool` (loop) | 10 s | Slow thick bubbling tar pool, occasional deep blorp |
| `loop_ult` (loop) | 8 s | Roaring fire engulfing a figure with low demonic breathing |

Cost: 140 credits for all 23 (the up-front estimate was 428).
