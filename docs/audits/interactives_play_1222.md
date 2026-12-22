# Interactives: play, friends, animals and birds, rounds, the south, the cockpit (2026-12-22)

Branch `interact-1222-play` from main `1659d118`, with `2ecb2777` (Hand: Touch and TouchToward, the first commit of
`interact-1222-core`) fast-forwarded in, so the hand's short touch can be used here. Hero-side only: the residents',
animals' and birds' own behaviour is not touched.

Bar points (BRIEF.md): 1 prompt and the prompt rule, 2 the hand, 3 easing, 4 a sound from an imported one-shot pool,
5 a visible response, 6 a clean cancel/exit, 7 save/load, 8 languages.

How often met: **H** most days of play, **M** now and then, **L** a few times a game.

## Audit

| # | Interactive | How often | Failing bar points (file:line at `1659d118`) | Rank |
|---|---|---|---|---|
| 1 | Picking a fallen apple / fruit (`[E] Pick up`) | H | 1: the line is put up only when the aim changes, never again after a door or a bench took the slot, never rewritten after a language switch, and offered with the hands on the bars / a ladder / in the water where E does nothing (`Plants/ProceduralPlant.cpp:1596-1604`). 4: the fruit goes into the pocket in silence (`:1341`) | 1 |
| 2 | Stroking, offering a hand, a treat to a cat or dog (E / F) | H | 1: E and F act without `PromptAllows`, so a press under another system's line (a bench, a pick-up) also stroked or fed (`Animals/AnimalFriends.cpp:1069`, `:1086`). 4: the treat comes out of the pocket silently (`:745`) | 2 |
| 3 | Friends' pages: gift, a talk, tea at a host's table | H | 6: the pages hold the screen (`SetExternalScreen`) and close on Esc/Space but not on Tab (`People/LyudFriends.cpp:1422`, `People/LyudFriendsTalk.cpp:407`). 2, 4, 5: tea is served in silence, asking a topic is only text: the hand never goes to the cup (`People/LyudFriends.cpp:942`, `:1478`) | 3 |
| 4 | Quest pick-ups (`ui.quest.take`) | M | 4: the reach takes it and pockets it silently (`UI/LyudQuestDirector.cpp:423`) | 4 |
| 5 | Bird feeder: fill it, take it back (E) | M | 2: no hand to the tray. 4: no sound for the feed poured or the feeder lifted (`Birds/BirdFeeder.cpp:604-613`, `:689`, `:727`) | 5 |
| 6 | Seeds poured onto the palm (F) | M | 4: the handful appears on the palm silently (`BirdTame.cpp:797`) | 6 |
| 7 | Morning rounds: the bundle and the parcels taken, a paper thrown, a bell rung, a parcel handed | M | 2: no arm for the throw, the bell, the bundle or the parcel handed (`Rounds/LyudRounds.cpp:639`, `:660`, `:771`, `:818`, `:886`). 4: bundle, parcels, throw and hand-over silent (only the bell and the landing are heard) | 7 |
| 8 | Circles: join, a round's doing (E) | M | 1: E acts without `PromptAllows`; offered with a bicycle led by hand (`People/LyudCircles.cpp:500-505`) | 8 |
| 9 | The cockpit's switches, cover, launch button, hatch, wheel, record, thermos, log (E) | L (every flight, many presses) | 1: E acts without `PromptAllows` (`Spacecraft/LyudSpaceflight.cpp:3226`). 2: nothing the hand works is touched: switches flip with the arm at his side (`:1555`) | 9 |
| 10 | Lighthouse: the stair door (up / down / locked), the weather log | L | 2, 4: the door is gone through without a hand or a sound; the locked door says so only in words (`South/LyudLighthouse.cpp:528`). 4: the log's pages turn in silence; 6: Tab does not shut the log (`:831`) | 10 |
| 11 | The south's benches and coin viewers | L | 3: the view snaps to the bench's or the viewer's heading (`South/LyudSouthSpot.cpp:175`, `:187`). 2, 4: the viewer is looked through with no hand on it and no sound | 11 |
| 12 | Yard games: join hide-and-seek, find a hider | L | 2, 5: "found you" is only a toast, no gesture (`People/LyudYardGames.cpp:950`). 4: no honest pool (a child's game has no imported one-shot that fits) | 12 |
| 13 | Calling an animal by its name tag (E) | M | passes: no line of its own, and it keeps off any other line (`Animals/AnimalNameTags.cpp:320`). No voice for the call (none is made) | — |
| 14 | Bench talk with a friend (they come and sit) | M | passes: toast and spoken lines, nothing pressed | — |

## Fixes (top down, one commit each)

1. **Plants** - the pick-up line follows the prompt rule (back once the slot is free, rewritten after a language switch
   only while it is the plant's) and is not offered while the hand is busy or on the bars / a ladder / in the water.
2. **Plants** - a picked fruit goes into the pocket with a rustle (`food_wrap`).
3. **Quests** - a quest's thing picked up goes into the pocket with the same rustle.
4. **Animals** - E and F at a cat or a dog act only while their line is the one showing (`PromptAllows`).
5. **Animals** - a treat comes out onto the palm with a rustle of its paper, once, when it shows in the hand.
6. **Friends** - Tab shuts a gift, talk or tea page, as Esc does (the closing press opens nothing else that frame).
7. **Friends** - tea is heard poured as he sits down (`rest_pour`); each topic he asks, his hand goes to his cup (a
   short touch) and it clinks on its saucer (`rest_clink`).
8. **Bird feeder** - E puts the hand to the tray (`TouchToward`), the handful poured is heard (`food_wrap`), the feeder
   taken back knocks on its wood (`sail_bump_wood`).
9. **Birds** - seeds shaken out onto the palm are heard (at most once per 0.6 s spill cooldown).
10. **Rounds** - the hand rings the bell, takes the parcels from the postman, hands a parcel over at a door and flings
    the paper; the bundle, the parcels, the hand-over (`food_wrap`, `rest_menu`) and a paper pulled out are heard.
11. **Circles** - E joins / does a round's doing only while the circle's line shows, and not with a bicycle led by hand.
12. **Spacecraft** - E works the cockpit only while its line is the one showing.
13. **Spacecraft** - the hand goes to the very point he works (toggles, cover, launch button, wheel, hatch, record,
    needle, thermos, log, chute), except while the cabin climbs or comes down under the canopy.
14. **Lighthouse** - his hand goes to the tower's door; it is heard opening (`rest_door`) or rattling shut when locked.
15. **Lighthouse** - the weather log's pages are heard (`rest_menu`); Tab shuts it as Esc does.
16. **South** - the view turns to a bench's or a viewer's heading over 0.5 s (eased) instead of snapping.
17. **South** - the coin viewer is taken by its grips (a 1.2 s touch) with a click on its yoke (`sail_cleat_snap`);
    a bench is heard taking his weight (`sail_bump_wood`).
18. **Yard games** - finding a hider, his hand is thrown out toward the one found.

Also on this branch: `2ecb2777` (Touch / TouchToward) fast-forwarded from `interact-1222-core`, unchanged, so the
two branches merge cleanly.

Every sound named is an imported, non-looping pool (`Content/Audio/{Food,Restaurant,Sailing}`; `loop: false` in its
sidecar). None is played per frame. No per-frame allocation was added; the plant's pick line looks up the reach and the
hero only while a fruit lies about (as before).

## Suites

- `tools/check_unity_names.py`: 335 files, 0 duplicated names, 0 shadowed variables.
- `tools/{yardsim,circlesim,roundsim,lighthousesim,spacecraftsim,birdsim,plantsim,questsim}/run.sh`: pass.
- `tools/animalsim/run.sh`: 2 fail, `animal_world.bin: bad header` (an LFS file not smudged in this box; not touched).
- `tools/togethersim/run.sh` (1 fail: tonight's role clashes) and `tools/townchatsim/run.sh` (1 fail: 4 given names
  without their forms): data checks of models this branch does not touch (no input of theirs changed).
- `tools/check_localization.py`: 11 problems, all missing item icon pictures (as on main). No string was added.
- `tools/check_data.py`: 1 problem, the 37 item icons (as on main).
- `tools/city/silent_sounds_audit.py --strict`: no new silent id.

## Risks

- `Touch` refuses while another hold is on the hand. At the feeder with feed equipped the bag's carry hold is up, so the
  hand does not go to the tray there (the sound still plays); it does when the feeder is taken back with nothing in hand.
- The bell and the hand-over aim at the door's point from `rounds.json` plus 1-1.25 m. Where the bell is well to the
  side of that point, the hand goes to the door instead. Out of reach, nothing moves (by design).
- The lighthouse door's hand goes ahead of him at the step (the door is what is in view), not to a modelled handle.
- In the cockpit the touch is refused during the climb and the descent (a world point would be left behind). Switches
  worked then are heard and seen moving, but no hand goes to them.
- The south viewer's grips are guessed at 42 cm ahead of the looker's spot and 1.25 m up.

## Remaining weaknesses

- Yard games and the name-tag call have no sound: no imported one-shot fits a child's game or a whistle/call.
- Circles' round doings ("knit a row", "take the mug") have no hand: each wants its own pose and target.
- The bird feeder's fill wants the bag hand itself to tip into the tray (a pose of BirdTame's carry hold).
- `rest_menu` and `food_wrap` stand for every paper sound here until a newspaper / parcel pool is made.

## Must be seen in the engine

1. **Apple**: under a fruit tree with fruit on the grass, look at one: `[E] Pick up` shows. Walk to a door so its line
   takes the slot, step back: the pick line returns. Switch to `lyud.Language ja` while looking: the line is rewritten.
   Get on a bicycle by the fruit: no line. Press E on foot: the hand takes it, a soft rustle at the hip.
2. **Cat or dog**: crouch by a friendly cat with a bench's line up over the cat's line: E sits down (or does the
   bench's thing) and does not stroke. With a treat, F: the treat appears on the palm with a crinkle.
3. **Friends' tea** (`friends` dev setup, or an invitation): sit at the host's chair: a pour is heard. Press 1: the
   hand goes to the near cup, a clink. Tab: the page shuts at once and the diary does not open with the same press.
   Open a gift page (E at a friend) and a talk: Tab shuts each.
4. **Feeder**: E with nothing in hand at a feeder: the hand to the tray, a wooden knock, the feeder goes. Put one up and
   fill it with seeds equipped: a rustle (no hand: the bag is in it).
5. **Seeds**: F with seeds: the handful appears with a rustle; jerk the hand to spill: the next handful rustles again.
6. **Rounds** (paper): take the bundle at the kiosk (paper sound). On foot, LMB: the right arm flings out, the paper
   flies. Post round: E at the postman: hand to his door, a rustle. Ring a bell: the finger goes to the door, the bell
   rings; when they answer, the hand goes out again with the parcel and it rustles.
7. **Circles**: at a meeting with a bicycle led by hand: no join line. With a bench's line over it: E does not join.
8. **Cockpit** (`Dev` flight setup): seated on the pad, look at a toggle and press E: the hand reaches it as it flips.
   During the climb the same press works with no hand. Look at the thermos, the record, the cover: the hand goes to each.
9. **Lighthouse**: E at the tower's door in the open hours: the hand goes ahead, the latch and door are heard, the fade.
   Out of hours: a rattle and the "locked" toast. The log: each page turn is heard; Tab shuts it.
10. **South**: E at a bench of the rotunda facing away from its heading: the view turns over half a second. E at a coin
    viewer: the view turns, the hands go to its grips, a click.
11. **Yard**: join hide-and-seek, count, find a hider by E: the hand is thrown out toward them as the toast shows.
