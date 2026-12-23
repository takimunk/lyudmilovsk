# Scenes played through: the film camera, the instruments, the fires (round 6, 2026-12-22)

Branch `interact-1222-s6camfire` on `interact-1222-feel6base`. Files: `Private/Photo/LyudPhoto.cpp`,
`Private/Music/LyudInstruments.cpp`, `Private/North/LyudCampfire.cpp`, the bonfire (`ALyudBonfire`) in
`Private/Festival/LyudFestival.cpp`, their headers, `docs/photo.md`, `docs/instruments.md`. No shared hand or camera code
was touched; the only new dependency is `LyudPhoto.cpp` including `NpcDialogue.h` (read only: `ANpcTalkDirector::IsTalking`).
No new keys, places, activities, assets or strings. Every sound added is an imported one-shot pool
(`tools/city/silent_sounds_audit.py --strict`: 0).

## Audit

Line numbers are the base's (`d13ffd77`). Bar points as in BRIEF.md (1 prompt, 2 hand, 3 easing, 4 sound, 5 visible
response, 6 clean exit, 7 save/load, 8 languages).

| # | Step | How often | Failing bar points (file:line on the base) | Rank | Done |
|---|---|---|---|---|---|
| 1 | Camera up, then E in front of somebody | often in town | 6: a talk started under the raised camera and the whole conversation ran with the narrowed view and the frame lines (`LyudPhoto.cpp:968`, only `IsHandTaken` lowers it) | 1 | fixed |
| 2 | Shooting frame after frame | every film, 36 times | 4/5: after the shutter nothing; the shutter could fire again the moment the finder opened, no wind-on (`LyudPhoto.cpp:1135-1183`) | 2 | fixed |
| 3 | A film going in (camera raised empty; after R) | every film | 4: silent, only a toast (`:852`, `:1128`) | 4 | fixed |
| 4 | Loading a save over the raised camera, the album or a bath | rare | 7: narrowed FOV, frame lines and hands carried into the loaded game; a bath ran on and could develop the loaded game's film (`:508`) | 3 | fixed |
| 5 | Camera taken down by the bars, rungs, a screen, pause | sometimes | 4: lowered in silence while V lowers with the buckle (`:970`) | 6 | fixed |
| 6 | Album P open / close | every visit to the prints | 4: cover silent while its leaves are heard (`:1854`, `:1956`) | 8 | fixed |
| 7 | Tune ends with stars | every tune well played | 4: people clap (`ReactManner clap`) in silence (`LyudInstruments.cpp:1136`) | 2 | fixed |
| 8 | Loading a save over the keyboard | rare | 7: keyboard, locked input and hands left up; closing then eased the view to the other game's pitch (`:122`) | 3 | fixed |
| 9 | Piano opened / closed; guitar put down | every play | 4: the act's `piano_chord` has no asset, the piano opens and closes silently; the guitar is taken up with a ring and put down in silence (`:258`, `:357`) | 5 | fixed |
| 10 | A beach / circle bonfire appearing and ending | every festival evening, the people's evening circles | 3/4: stood at full height, light and crackle from its first frame (the circle lights one wherever people gather, often in sight); at its end vanished in one frame with its crackle cut (`LyudFestival.cpp:3605-3640`) | 1 | fixed |
| 11 | Maslenitsa's doll | once a year | 3/5: vanished in one frame (`:3629`) | 7 | fixed |
| 12 | Putting out the North's campfire | each visit at night | 4/5: a cigarette's tiny hiss, the smoke only thinned (`LyudCampfire.cpp:194`) | 2 | fixed |
| 13 | Lighting / putting out: hand vs sound | each E at the fire | 2/3: sound and fire change at the press while the crouch and hand only start; the same half-closed hand for the lighter and the rake (`:194`, `:243`, `:405`) | 4 | fixed |
| 14 | Campfire crackle starting | each lighting, each arrival | 4: full volume in one frame (`:478`) | 6 | fixed |
| 15 | Campfire: the hero's choice after a load | rare | 7: `bHeroChose`/`bHeroLit` are not saved: a fire lit before dusk and saved comes back out (the schedule) | 9 | not fixed: needs a save record for the North |
| 16 | Campfire / bonfire in rain | rainy nights | rain does not touch either fire | - | not fixed: a world rule, not polish |
| 17 | Sitting by the campfire | - | the camp's three `log_bench`es are not seats (nothing reads them) | - | not fixed: a new activity |
| 18 | Feeding a fire | - | no such action exists (the bonfire is fed only by the people's circle, `KeepUntil`) | - | not fixed: a new activity |

## The scenes, step by step (after the fixes)

### The film camera

1. **V.** `SetRaised(true)`: the strap's buckle (`sail_buckle` 0.25). `Raise` 0 -> 1 at 4/s; the view's angle eases from the
   normal one to 48 degrees by `SmoothStep(Raise)`; both hands take the camera from the chest and bring it to under the eye
   (`HoldCamera`, `FLyudHeldProp`, Grip priority, blend 0.22 s). An empty camera with a film in the pocket loads it: toast
   and now the carton and the cassette's click (`pack_open` 0.4). Residents: none yet.
2. **Framing.** The finder overlay (frame lines, focus and frames left) fades in over `Raise > 0.02`. Mouse look as usual.
3. **Focus.** Wheel: the ring steps with a detent click (`slide_click` 0.3). The hands are under the eye, out of the
   narrowed view (their pose does not change).
4. **Shoot.** Left button: the finder goes dark for 0.35 s with the shutter (`camera_flash` 0.8); the picture is captured
   (one hitch hidden by the dark). Residents within 8 m answer the lens (`ReactManner`: wave, fold arms, pose, nod by
   their traits). **New:** as the finder opens again the lever's ratchet (`reel_click` 0.32), and the shutter waits until
   the film is wound (0.7 s shot to shot). It winds even if the camera goes down meanwhile.
5. **End of film.** The last frame: toast "film end", no wind. A press after it: the same toast.
6. **R, rewind.** The crank's click (`reel_click` 0.5) and a toast; the next film from the pocket goes in and is heard
   0.8 s later (`pack_open`), after the crank.
7. **Lowering.** V again: the buckle (0.18), `Raise` back to 0, the view's angle eases back, the hands bring the camera to
   the chest and let go at 0. **New:** the same buckle when anything else takes it down (a screen, pause, the bars, a talk).
8. **Album P** (camera down). **New:** the cover is heard opening (`diary_open`), A/D turn leaves (`diary_page`), P/Esc/Q/
   Tab shut it (`diary_close`). Opening tells the quests `photo <place>` for every place with a print (the photo quest
   moment: the views of «Портрет города» count once the album is opened).
9. **Interruptions.** Inventory or a screen: down (eased, buckle). A talk: **new**, down while it lasts and V does not
   raise it. Bicycle bars, rungs, water: down. Album/contest/wall/darkroom over a raised camera: down at once (their screen
   covers the view). Save/load or a new game: **new**, the camera down at once with the view's angle given back, nothing
   left to wind, the album shut, a bath ended without a word.

### The instruments

1. **Piano: E at a piano act** (`open: piano`). `Open(false)`: **new**, a soft knock of wood where the keys are (the
   fallboard, `sail_bump_wood` 0.2; the act's `piano_chord` has no asset). The view eases down to -34 degrees over 0.55 s,
   both hands come over the keys (`HoldHands`, Grip). Input locked, the external screen set (no other prompt, no talk).
2. **Guitar: "Play" in the pockets.** The guitar comes up from his side over ~0.4 s, its open strings ring faintly.
   The view eases to -42.
3. **Free play.** Keys: the note sounds (procedural synth), the hand by the note dips (piano) or the strumming hand sweeps
   and the fretting hand slides (guitar). After 2 s of playing, people within 10 m sway, one says `hero_plays`.
4. **Rhythm game.** Q, pick, E/Space on the notes; the guitar strums the chords itself, the piano's left hand holds them.
5. **Tune ends.** Toast with stars; with a star or more people clap and one says `hero_played`. **New:** the clapping is
   heard from the clappers (`sail_prize_claps`, louder with more of them).
6. **By a fire with the guitar.** Every 4.5 s a person within 12 m of the fire sings the tune's next line
   (`hero_sing_<tune>`, town talk) and sways.
7. **Esc / Tab.** Out of the list, then the tune, then closed: notes let go, the view eases back to where it was, the
   hands go down (3.2/s). **New:** the piano's fallboard knock (0.16), the guitar's strings brushing faintly (0.08) as it
   goes down, ringing out on their own.
8. **Interruptions.** The pause menu over it stops the tune (the voice pauses with the world). A screen opening, the guitar
   leaving the pocket: closed. **New:** a load or a new game closes it with no ease of the view (the save's view stands).

### The fires

North campfire (`ALyudCampfire`, `lyud.North.Fire`, teleport to the camp):

1. **Finding it.** From dusk it burns: three flame tongues, a flickering shadowless light, embers, grey smoke. Near: the
   crackle loop, **new** faded in over 2 s (it came in at full volume).
2. **E — light / put out** (prompt by the PROMPT RULE: within 2.6 m, looking down at it, no door in view, not on a bike).
3. **Lighting.** He crouches (reach crouch 0.8) and the hand goes out over the logs (override, Offer). **New:** the hand is
   a fist round the lighter; the lighter's strike is heard when it reaches the logs (0.4 s), and only then the flames start
   to catch (3 s). Crackle fades in.
4. **Standing by it.** After 1.2 s still and facing it, 0.7-3 m away, both palms go out to the fire (round 5,
   `HeroBodyFeel`); a step back drops them. With the guitar: the sing-along above.
5. **Putting it out.** **New:** the hand is open, raking; when it reaches the logs the logs are heard knocked apart
   (`sail_bump_wood` 0.45) with the hiss, and the embers give off a gush of white-grey smoke for 4 s; the flames die down over
   6 s, the crackle fades out (1.5 s) under 0.1.
6. **Leaving.** Past the near range the crackle fades out (1 s), the prompt clears; far, the fire sleeps with the North.
7. **Interruptions.** The tending cut short (the hand taken): the sound and the change come at once. The North going to
   sleep mid-tend: nothing waits. Save/load: the schedule rules after a load (row 15).

Beach / circle bonfire (`ALyudBonfire`):

1. **It is lit** (a festival phase, or the people's evening circle, `PeopleLife.cpp:3055`). **New:** it catches over 4 s,
   the flames rising from low, the light and the crackle with them.
2. **Burning.** Flicker; people round it; the hero's palms to it from 1.4-5 m; the guitar's sing-along.
3. **Maslenitsa.** **New:** at a third of the burn the doll burns down into the fire over 8 s.
4. **Dying down.** Over its last ten minutes the flames and light sink; **new**, the crackle quietens with them.
5. **The end.** **New:** the last embers die over 3 real seconds, the crackle with them, then it goes; fed again meanwhile
   by the circle it comes back up.

## Fixes (one commit each)

1. `Photo: the camera comes down for a talk, and with its buckle when anything else takes it`
2. `Photo: the film is wound on after each frame`
3. `Photo: a fresh film going in is heard`
4. `Photo: a loaded game or a new one starts with the camera down`
5. `Photo: the album's cover is heard opening and shutting`
6. `Music: the applause after a tune is heard`
7. `Music: a loaded or new game starts with the instrument put away`
8. `Music: the piano's fallboard and the guitar put down are heard`
9. `Fire: the beach bonfire catches and dies down instead of popping in and out`
10. `Fire: Maslenitsa's straw doll burns down into the bonfire`
11. `Fire: putting out the North's campfire is heard and seen`
12. `Fire: the campfire's crackle fades in as it catches`
13. `Fire: the campfire's strike and rake are heard when the hand reaches the logs`

Balance: unchanged, except that the shutter now fires at most every 0.7 s (it was every 0.35 s): nothing counts shots per
second.

Perf: nothing new ticks. The camera looks for the talk director once (then a weak pointer; a level without one is
looked at every 5 s, only while the camera is raised or V is pressed). The bonfire sets its crackle's volume only when it
moves (it was compared every tick before too). The campfire's smoke gush is 4 s of puffs into the existing pool.

## Suites

| Suite | Result |
|---|---|
| `run_all_suites.sh --only photosim,instrumentsim,festivalsim,musicsim` | photosim pass, festivalsim test/year/at pass (30 checks), instrumentsim 514 checks 0 failed, musicsim 2447335 passed 0 failed (same as the base) |
| `tools/north_sim/run.sh model` | north model: ok |
| `check_unity_names.py` | 338 files, 0 duplicated names, 0 shadowed variables |
| `check_localization.py` | 11 problems, the same 11 as the base (icon pictures not in this checkout); no strings changed |
| `silent_sounds_audit.py --strict` | exit 0 |

## Must be seen in the engine

| Where | What to press | What should happen |
|---|---|---|
| Anywhere in town with the camera and films (F7 photo: give) | V, then shoot several frames quickly | Each shot: dark finder and the shutter, then a ratchet click as the finder opens; a click held down earlier does nothing until it is heard. The last frame: no ratchet, "film end". |
| same | R, with a film in the pocket | The crank's click, then ~0.8 s later the carton and cassette click. |
| Empty camera, film in the pocket | V | The buckle and the carton click together with the "loaded" toast. |
| In front of a resident, camera up | E | The talk starts; the camera eases down with the buckle; V during the talk does nothing; after it V raises it. |
| Camera up | Esc, save, load the save | The loaded game has the normal view's angle, no frame lines, empty hands. |
| Camera down | P, A/D, P | Cover opening, leaves, cover shutting. |
| Hall «Своды» piano (F7 instruments.hall_piano) | E, play, Esc | A soft wooden knock as it opens and as it closes (check the level against the synth). |
| Guitar (F7 instruments.guitar) | open, Esc | Faint open strings coming up and, fainter, going down, ringing after the keyboard is gone. |
| Piano with people near, `lyud.Instr auto korobeiniki` | wait for the end | Clapping heard from where the clappers stand. |
| Piano open | Esc to the pause menu, load a save | The game loads with no keyboard, input free, the save's view (not tipped down or up). |
| A festival evening bonfire (`festivalsim at` for a date with `bonfire`) or a people's circle | watch it lit | Flames rise from low over ~4 s with their light and crackle; at its end it sinks and goes over ~3 s, the crackle fading, no cut. |
| Maslenitsa bonfire | wait a third of the burn | The doll sinks into the fire over ~8 s. |
| North camp at dusk (`lyud.North.Fire -1`, teleport to the camp) | E on the burning fire | Crouch, open hand to the logs; as it gets there a wooden knock and hiss and a white-grey gush of smoke for a few seconds; flames die down. |
| same, fire out | E | Crouch, fist to the logs; the lighter's strike as it gets there, then the flames catch; the crackle fades in. |

## Remaining weaknesses

- The campfire's hero choice is not saved (row 15). Rain does not touch the fires. No seats by the campfire, no feeding.
- The camera's hands do not move for the focus ring or the wind lever: at the eye they are outside the narrowed view.
- The album is a screen, not a book held in the hands (the diary's Book hold is the diary screen's own).
- Stand-in sounds: the wind lever and the rewind share `reel_click` (-> `sail_block_click`); the fallboard and the raked
  logs are `sail_bump_wood`; the piano act's own `piano_chord` is still silent.
