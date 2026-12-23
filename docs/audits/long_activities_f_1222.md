# Long activities F, 2026-12-23: fishing and the film camera, start to finish

Branch `interact-1222-r12f` from `interact-1222-r11` (PR #290, `f5aab040`). Round 12 of the interactives polish
(`BRIEF.md`): the longer activities a player returns to, each played start to finish in a sim, walking away halfway
included, looking for beats that are weak or were never connected. My area: fishing (`Private/Fishing/`: the cast, the
wait, the bite, the strike, the fight, the landing, the catch in the hand and the bag, the angler's book, selling) and
the film camera (`Private/Photo/`: raising it, framing, the shutter, the winding, the album, the studio, the darkroom, the
contest, the fair's photo board). Line numbers are the base's.

## What earlier rounds on other stacks already did (left alone)

These branches are not on this base; they wait for the Mac. Nothing they changed was redone, and the fixes below keep out of
their hunks (one line at the head of `HandleEvents`' loop, functions they did not touch), so a later merge is clean.

| Branch | Fishing / photo work there | What I did not touch because of it |
|---|---|---|
| `interact-1222-s6fishbike` (#185) | left hand on the reel's knob, the catch swung to the left hand and taken to the bag, the rod lowered before it goes, the blank as a spring, 30 m walk-off told, no bike/boat E with the line out | `PoseNow`, `Caught`/`Bag`, `PutAway`, `Draw`'s bend, the walk-off, the boat's E |
| `interact-1222-arcA` (#153) | stuck hints (two early strikes, two missed takes, two snaps) | the words in the `Missed`/`Gone`/`Snapped` cases |
| `interact-1222-s6camfire` (#187) | the film wound on after each frame, a fresh film heard, the camera down for a talk and with its buckle, a load resets the camera, the album's cover heard | `Shoot`, `Rewind`, `SetRaised`, `Tick`, `OnGameLoaded`, `OpenPages`/`CloseAlbum`/`PickPrint` |
| `interact-1222-arcB` (#154) | the darkroom's arc: the frame in the tray, the baths' sounds and timer clicks, the print on the line, Esc/Tab out, the tip | `StartDarkroom`, `FinishDarkroom`, the darkroom panel |

## Audit

| # | Interactive | How often | Failing bar points (file:line at the base) | Rank |
|---|---|---|---|---|
| 1 | The catch's look on the line and in the hand | every fight with 11 of the 26 catchables (every salmon, roach, eel, whitefish...) | 5: no `/Game/Sea/Fish/SM_<Id>` for 11 species (their Blender specs exist, never built): `ApplyFishLook` fails and the code's 10 cm grey stand-in sprat is scaled to the catch (`Fishing/FishingRod.cpp:509`, `:531`): an 80 cm grey sprat for a salmon, held in the hand | 1 |
| 2 | Selling the catch at the kitchen's door (Y) | every evening's catch of prized fish | 2/4/5: a line of text only: no hand, no sound, the money silent (`Fishing/LyudFishing.cpp:986`) | 2 |
| 3 | The studio's counter: films in, prints out | every film | 4/5: two toasts; the coins silent (`Photo/LyudPhoto.cpp:1620`), the prints only words, «они в альбоме (P)» (`:1613`) | 3 |
| 4 | The fair's photo board | each fair weekend | 3: carried behind the board in one frame (`:1118`); 6: he could walk off in the 0.6 s and still be "taken" in the hole, the frame kept the sharp `wfair_board` subject (stamp and quest for an empty hole) (`:1143`); E twice posed him twice | 4 |
| 5 | The strike | every take, every nibble struck | 4: a strike at nothing is silent, a strike with a fish on only heard as the splash 20 m out (`LyudFishing.cpp:1237`) | 5 |
| 6 | A fish slipping the hook | often (slack line, a head shake) | 4: silent; the snap has its crack (`:1268`) | 6 |
| 7 | The angler's book (N) | every visit to the records | 4: opened, shut and paged in silence (`LyudFishBook.cpp:403`, `:420`); 3: another fish's page swapped in one frame (`:259`, `:289`, `:333`); 8: the open book kept the old language after a switch | 7 |
| 8 | The contest's result | monthly | 4: the prize paid in silence (`LyudPhoto.cpp:1737`) | 8 |
| 9 | Changing the bait (X) | every session | 4: silent (`LyudFishing.cpp:677`) | 9 |
| 10 | Cast, flight, the float landing, nibbles, the take, the fight, the snap, the landing | always | passes (each has its sound or its sight; see the tables) | - |
| 11 | Raising the camera, the focus ring, the shutter, the album's leaves | always | passes here; the wind-on, the film's sound and the cover are s6camfire's | - |
| 12 | The darkroom | each own film | fails 4/5/6 on this base: arcB's arc fixes it (not redone) | - |

Sounds and fades that were never connected: every sound id the fishing and photo code names was checked
(`tools/longsim`: pool in `LyudSoundscape.cpp`, imported asset or a C++ stand-in with one; `silent_sounds_audit.py --strict`
for the kinds): all 21 play, 10 of them through their stand-ins (`rod_swish` -> `venik_swish`, `fish_splash` -> `swim_stroke`,
`float_plop`, `reel_click`, `reel_drag`, `line_snap`, `fish_flap`, `fish_bag`, `camera_flash`, `slide_click`). The book's
and the album's `SLyudFade`s are compound widgets whose children paint with the parent's opacity (not the round-11 reader's
custom `OnPaint`): they run. The meshes the code names: the camera's `SM_Prop_camera` exists; the fish meshes were the gap
(#1). What was never connected: the look of 11 fish, the kitchen's sale, the studio's prints, the strike at nothing, the
escape, the book.

## Start to finish (the sim's tables, `tools/longsim/run.sh trace`)

### Fishing, before and after

| Beat | Before | After |
|---|---|---|
| Rod up, cast (LMB hold, let go) | `rod_swish`, the float flies | same |
| The float lands | `float_plop` | same |
| Nibbles | the float twitches (seen) | same |
| X: another bait | silent, the line's bait name changes | the tin's lid (`pack_open`) |
| Struck too early / at nothing | silent (the float jumps) | the rod's whip at the tip (`rod_swish` 0.4) |
| The take | `float_plop` soft | same |
| The strike, a fish on | `fish_splash` out at the float | the whip at the tip, the splash out there |
| Runs | `reel_drag` | same |
| The line snaps | `line_snap`, "Леска лопнула" | same |
| The fish slips the hook | "Сорвалась…" in silence | a swirl where it was (`fish_splash` 0.45) |
| Landing, caught | `fish_splash`, `fish_flap`, the words | same (the hands: s6fishbike) |
| The catch in the hand (11 species) | a grey 10 cm sprat scaled to it | its look-alike's mesh and skin at its own length |
| Walked off mid-fight (30 m) | wound in (s6fishbike tells it) | same; the sim: nothing caught, the rod idle |
| Y at the kitchen's door | a line of text | the hand out palm up 0.85 s, `food_wrap` at 0.18 s, `rest_coins` at 0.6 s |
| N: the book | silent, pages swap in a frame | cover open/shut, a leaf per page, the page fades in from the right |

The sim's play of a perch (seed 7), as the game hears it now:

```
  t, s    event       heard (HandleEvents)               added (FishFeel)           said
     0.93 CastStart   rod_swish
     1.30 Cast        (seen)
     5.33 Landed      float_plop
     8.40 Take        float_plop
     8.73 Hooked      fish_splash                        rod_swish
     8.73 Run         reel_drag
    ...   Run         reel_drag   (x5)
    35.57 Landing     fish_splash
    36.47 Caught      fish_flap                                                     yes
```

Too early, then too late: `Missed` (whip, added) -> `Take` -> `Gone` + `BaitStolen` (words). A salmon wound against its
runs: `Hooked` -> `Snapped` at once (crack, words). A perch left slack: eight runs, then `Escaped` at 27.7 s (swirl,
added; words). Onto the planks: `Ashore` (words). Every event of every play has a sound, a word or a sight (checked).

The catch's look:

| Catchable | Shown as (built length, scaled to the catch) |
|---|---|
| Salmon | SeaTrout (55 cm) |
| Whitefish, Smelt, TwaiteShad, Roach, Vimba | Herring (20 cm): plain silver; a perch's stripes would say perch |
| Eel, RockGunnel | Eelpout (28 cm) |
| FourhornSculpin | Sculpin (22 cm) |
| BlackGoby | RoundGoby (15 cm) |
| NinespineStickleback | Stickleback (6 cm) |
| the other 15 | their own |

### The film camera, before and after

| Beat | Before | After |
|---|---|---|
| V, focus, shutter, R | buckle, detents, shutter, crank (wind-on and film: s6camfire) | same |
| Studio, films in | toast | toast + the coins |
| Studio, the next morning | toast «в альбоме (P)» | the envelope's paper, the coins if a new film went in (0.35 s), the album opens on the newest page at 0.9 s (still at the counter, nothing else up) |
| Studio, a save while the film is there | kept (model) | same (sim) |
| Contest box: entered | the act's paper, toast | same (the album's close: s6camfire) |
| Contest box: the result | toast | the prize counted out (`rest_coins`), a first place applauded (`sail_prize_claps`) |
| Photo board | carried there in a frame; free to walk off; E again poses again | a 0.35 s fade from black, held still until the shutter, frame only in the hole, E refused while held, the buckle as the camera comes back |
| Darkroom | (arcB) | (arcB) |

The sim's film: load (36) -> 18 frames -> a save and a restore (18 left) -> 18 more -> the 37th refused -> R -> the studio
at 17:00 (paid: coins) -> back at 20:00 (nothing, only the counter's bell) -> a save while it is there -> a second film shot
-> the next morning at 10:00 (36 prints; the envelope 0.00, the coins 0.35, the album 0.90) -> a print into the contest on
the 5th -> a save -> the 26th: place 6 of 6, no prize, no coins (each place's coins follow its prize: checked) -> told once.

## Fixes

| Commit | Area | Fix |
|---|---|---|
| c0541701 | Fishing #5, #6, #9 | `LyudFishFeel::ExtraCue` at the head of `HandleEvents`' loop: the whip at the tip on `Hooked` and `Missed`, a swirl on `Escaped`; `SetBait` plays the tin's lid. |
| 9585c549 | Fishing #2 | Y at the kitchen's door: `UHeroReachComponent::Touch` palm up at the chest (owned by the door's state: the rod's override refuses it), `food_wrap` then `rest_coins` (`LyudFishFeel::StepSale`, never both in one long frame). |
| 8d9e4735 | Fishing #1 | `ALyudFishingRod`: a species with no mesh shows its look-alike's mesh and skin together, prefetched with it, scaled from the look-alike's built length (`LookLength`); the wave along the mesh shown. Its own mesh wins once imported. |
| 4283b742 | Fishing #7 | The book's cover and leaves heard (`diary_open`/`diary_close`/`diary_page`, none when the level goes), the right page fades in (0.14 s). |
| c198b66a | Fishing #7 | The open book is built again in a new language at the same page (`PutUpPage`). |
| 2305694f | Photo #3, #8 | `UseStudio`: the envelope, the coins, the album on the new prints 0.9 s later (guards: a screen, the pockets, the pause, a page with the keys); `UseContest`: the prize's coins, a first place's applause. `PlayPhotoCue` (now or later by a one-shot timer). |
| 3cfbf344 | Photo #4 | `PoseAtBoard`: the fade from black, move and look held until the shutter, the frame only within 45 cm of his place, E refused while held, the buckle after the frame. |
| 1902f65f | Photo #3 | The prints' album does not open once he has walked 2.5 m off the counter. |
| 345b516f | Sim | `tools/longsim` (below). |
| (docs) | | `docs/fishing.md`, `docs/photo.md`, this file. |

New files: `Private/Fishing/FishFeelModel.h`, `Private/Photo/PhotoFeelModel.h` (plain C++, header-only: no unity names),
`tools/longsim/`. No new strings, keys, places, assets. Every sound is an imported one-shot pool or the C++ stand-in the
code already used. Perf: no new tick (the sale's beat steps inside `Kitchens`, already called each frame; the cues are
one-shot timers on an event); no per-frame allocation (an `FName` from a literal only on an event; the book's language is
compared while it is open, no copy); the look-alike's paths are built at the nibble and four times a second only while a
look is loading, as before; MIDs per species as before.

## The unexpected player (on what I touched)

| Interactive | Disruption | Result |
|---|---|---|
| Kitchen sale | the rod up (an override in the hand) | ok: the touch is refused (other owner), the sounds play |
| Kitchen sale | a bottle or food in the hand, on the bike, on a ladder | ok: `Touch` refuses (hold, `IsHandTaken`); sounds only |
| Kitchen sale | Y twice fast | ok: a second sale only if the kitchen still wants fish; the beat restarts once |
| Kitchen sale | walks off during the 0.85 s | ok: the touch ends by its time; the coins sound where he is |
| Strike / escape | a lure (the spoon hooks itself while winding) | ok: the whip plays with the rod's jerk (`Strike`), as a hit felt through the rod |
| Strike | no rod actor (a bird flown) | ok: the tip cue needs the rod; `HandleEvents` is not reached then |
| Book | N twice fast, Esc, Tab, a screen over it | ok: as before (`OpenedFrame`), the close sound once; none at a level change |
| Book | `lyud.Language en` while open | fixed in c198b66a: rebuilt at the same page |
| Book | clicking the same fish again | ok: no leaf sound, the page rebuilt without a jump (it fades in) |
| Studio | Tab, Esc, a talk or another page within 0.9 s | ok: the album does not open (guards) |
| Studio | walks off within 0.9 s | fixed in 1902f65f |
| Studio | the camera raised at the counter | ok: the album drops the camera (`OpenPages` -> `DropCamera`) |
| Studio | a save in the 0.9 s | ok: the prints are in the model already; the album may open over the loaded game's album (its own prints) |
| Contest | the result with no prize | ok: no coins, no applause (checked per place) |
| Photo board | walks off in the 0.6 s | fixed: held still; and the frame needs him in the hole |
| Photo board | E twice | fixed: refused while held |
| Photo board | Esc (pause) in the 0.6 s | ok: world timers wait with the pause; the hold is released at the shutter |
| Photo board | a load in the 0.6 s | ok: no frame (he is not in the hole); a reopened level drops the timers with the old controller |
| Photo board | the camera raised | ok: `DropCamera` first, as before |

## Checks

- `bash tools/longsim/run.sh`: 182 checks, 0 failed (`-Wall -Wextra -Wshadow -Wunused-variable -Werror`; `trace` prints the tables).
- `bash tools/fishing/run.sh`: ALL OK (catch rates, fights unchanged: the model is untouched).
- `bash tools/photosim/run.sh model`: photo 516, contest 2203, 0 failed.
- `python3 tools/city/silent_sounds_audit.py --strict`: exit 0 (no stand-in of the wrong kind).
- `python3 tools/check_unity_names.py`: 0 duplicated names; 1 shadowed variable, the base's (`LeafX`, Railway/Plants).
- `python3 tools/check_localization.py`: 11 problems, the base's (missing icon pictures); no new keys.
- `python3 tools/check_data.py`: 1 problem, the base's (37 items without icons).
- Nothing compiled here: Apple clang on the Mac must build it.

## Doubts

- The look-alikes are stand-ins: a roach or a vimba as a herring is silver and slender, not deep-bodied; an eel as an
  eelpout is brown and shorter in the body's taper. Better than a grey sprat; the real fix is building the eleven in Blender
  (`tools/fish_build.sh Salmon Whitefish ...`, then the import), after which nothing needs changing in the code.
- The palm-up hand at the kitchen's door is a guess at the pose (`Touch` at 44 cm forward, 10 right, 42 down from the eyes);
  it may want to be lower or further out by eye.
- `rod_swish` and `fish_splash` play their stand-ins (`venik_swish`, `swim_stroke`); the whip may read as a broom until
  the real `rod_swish` is made (docs/sound_backlog.md).
- The studio's album opening by itself might feel pushy to someone collecting many films; P or Esc shuts it at once.
- Holding move and look for the 0.6 s at the board uses the controller's counters (`SetIgnoreMoveInput`), balanced in the
  shutter's timer; if the level goes away in between the controller goes with it.

## Must be seen in the engine

| What | Where, what to press | What should happen |
|---|---|---|
| A salmon in the hand | `lyud.Fish.Give`, at the pier head `lyud.Fish.Hook Salmon`, wind it in | On the line and in the hand a silver sea trout's body at the salmon's length (not a grey sprat); it wriggles; the left hand holds it (s6fishbike's). Also `Roach`, `Eel`: a silver herring body, a long brown eelpout body. |
| The strike | cast, strike at once before anything bites (LMB) | A short whip at the rod's tip, the float jumps. Then on a take: the whip and the splash out there together. |
| A fish slipping the hook | `lyud.Fish.Hook Perch`, never wind | After a while «Сорвалась…» with a swirl where the fish was. |
| The bait | X with two baits in the pocket | The tin's lid, the line names the new bait. |
| The kitchen's door | evening, the Yantar's back door with a cod or two (`lyud.Fish.Kitchen`), the rod put away, Y | The right hand goes out at chest height, palm up, for under a second; the paper, then the coins; the «sold» line. With the rod up: no hand, the sounds. |
| The book | N, click three fish, N | The cover opens and shuts; a leaf for each new fish, the page sliding in a little from the right; the same fish again: no leaf. `lyud.Language en` while open: English at once, same page. |
| The studio | a shot film, the photo studio's counter (`photo.give`, shoot, R), E; the next day after 10:00, E again | First: the coins and the toast. Then: the envelope's paper, and under a second later the album opens on the last page with the new prints; P shuts it. Walk off right after E: no album. |
| The contest | `photo.contest` after the 26th with a judged entry | A prize: the coins (and applause for a first place) with the toast; no prize: the toast alone. |
| The photo board | the fair, the photo board with a film in the camera, E; try to walk at once | The view comes in from black behind the board; he cannot move or turn until the shutter; then the toast and a soft buckle, free again. E again in the hole during it: nothing. |
