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

## Fixes (top down)

(filled in below as they land)
