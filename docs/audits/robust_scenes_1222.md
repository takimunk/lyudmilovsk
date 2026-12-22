# Robust activity scenes 2026-12-22 (round 8, branch interact-1222-r8b)

Scope: the activity scenes: fishing (rod, boat, catch to hand and bag), the bike (mount, lead, stand, ride, paper throw,
bump), cooking (stove, vessel, calls, lift, burnt-away), table meals (restaurant, diner: cup/fork take and lay, Q, menu,
serve, coffee urn), film camera and darkroom, instruments, bonfire/campfire, pets and birds (treats, beckon, feeder pour,
seed toss, binoculars in BirdTame, bird guide), the duel code in `LyudCityThings`, snowballs, rink, yard games, kites,
sailing lessons, the book reader. The everyday hand/body layer (HeroCharacter, reach, doors, seats, vending, talk) is
another agent's: nothing there was edited (notes for them at the end).

Method: every interactive was walked as a player who does the unexpected (below), reading the tick, its busy/cancel
gates and its save hooks. A load reopens the level (`LyudSave.h:18`), so every world subsystem and actor starts fresh:
"load mid-way" is about what is *written* mid-way and about game-instance state; that is where the rows look.

## Audit table (failures found)

| # | Interactive | How often met | Failing bar point (file:line on base) | Rank | Result |
|---|---|---|---|---|---|
| 1 | Film camera at the eye, seated at a table | often (photograph your food) | 6: one left click took the picture **and** began the meal / opened the menu card (`Restaurant/LyudRestaurant.cpp:2050`, `:2059`, `Diner/LyudDiner.cpp:484`); the fork, the rod and the hand-held food already ask `ULyudPhoto::IsUp` | 1 | fixed 6937083c |
| 2 | Film camera at the eye with a kite out / in the dinghy | sometimes | 6: the click pulled a kite line or launched it, the wheel (the focus ring) reeled the kite or eased the sheet, the click let the sheet fly (`Kite/LyudKite.cpp:1701`, `:1713`, `:1757`; `Sailing/LyudDinghy.cpp:713`, `:723`); the camera's hands also took over the kite reel's hold (`Photo/LyudPhoto.cpp:1100`) | 2 | fixed 6937083c |
| 3 | Diner coffee urn: walking off mid-pour | sometimes | 2/6: nothing ended the 4.5 s pour: the override hold kept the arm stretched toward the lever/mug from across the room (`Diner/LyudDiner.cpp:1233` on) | 3 | fixed 2f6f1b12 |
| 4 | Campfire: save and load | rare but sticky | 7: `bHeroChose`/`bHeroLit` not saved: a fire lit before dusk (or put out at night) came back as the schedule had it (`North/LyudCampfire.cpp:187`; listed as left in `scenes_camera_music_fire_1222.md` row 15) | 4 | fixed 43f704bc (+ sim 5b722412) |
| 5 | Table meal cut short | often | 5: walking off / standing up / another meal destroyed the fork that had been taken up from the table: the plate left behind had none (`Food/LyudBite.cpp:697`) | 5 | fixed 71095587 |
| 6 | Campfire: E twice fast | sometimes | 4/5: the second E during the 1.1 s tend lit it and put it straight out again, the strike's sound replaced by the rake's (`North/LyudCampfire.cpp:444`) | 6 | fixed c838b685 |
| 7 | Banya steam room ladle | sometimes | 1: E ladled the stones without `PromptAllows` (a talk offer over the steam line got both) (`Winter/LyudWinterPlay.cpp:1364`) | 7 | fixed ffd9c37e |

Nothing else in the matrix failed: see below.

## Interactive × disruption

Legend: ok = traced and returns to normal (where: the gate that does it); fixed = this round; left = why.
Disruptions: walk off; E twice fast; Esc / F10 (game menu); J / M / Tab / K (diary) and B (bird guide); full or busy
hands (food, rod, camera, book, kite, leading a bike); sitting; riding; night / closing time / rain; save and load;
gamepad.

| Interactive | Walk off | E twice | Esc / F10 | Diary keys | Busy hands | Sit / ride | Night, closing, rain | Save / load | Gamepad |
|---|---|---|---|---|---|---|---|---|---|
| Fishing rod | ok: 30 m off winds in with a word (`LyudFishing` 91f93873) | ok: Q/X need `LowerLeft < 0`, E is not the rod's | ok: menu pauses; `bBusy` hides the rod, drops a charging swing (`LyudFishing.cpp:2001`) | ok: same `bBusy`, left hand off the reel | ok: bars/rungs/water/cabin/meal wind in and hide (`:1999`); camera up takes no click (`:2059`) | ok: bike/boat refuse E while the line is out (e44ddedf) | ok (no rule) | ok: the catch is in the pocket from landing (`Bag`, `:1521`); boat aboard saved | n/a (mouse only) |
| Rowing boat | ok: `BoatUseBlocked` | ok | ok | ok | ok | ok | ok | ok: `bBoatAboard`, mooring saved | n/a |
| Bike (mount, lead, stand, ride, throw, bump) | ok | ok: `StandLeft` guards R, `Act` switches | ok: `bFree` (`HeroBike.cpp:350`) | ok | ok: camera up, ladder, line out, reach busy block (`:358`) | ok | ok | ok: ridden bike saved where it stands, not on a cabin floor (`LyudBike.cpp:612`); hero placed by `GetStandUpSpot` | n/a (keyboard only in `HeroCharacter`) |
| Paper round | ok | ok: `PromptAllows` (`LyudRounds.cpp:659`) | ok: `UI->IsOpen` returns (`:613`) | ok | ok: throw needs the empty hand, camera down | ok | ok | ok: `WriteRound` on save | n/a |
| Cooking (stove, vessel, Y, lift, burnt-away) | ok: pot taken off by itself (d0a33a17); empty vessel goes when he walks off | ok: Y tends only when a step is due | ok: page closes on menu (`LyudKitchen.cpp:698`) | ok: `bCalm` (`:496`), page on Tab | ok: `StartStir` only with a free hand | ok: no Y from the saddle | left: a stove's opening hours are only asked when the page opens (cooking on past closing is harmless) | ok: own save hook (`:242`) | n/a |
| Restaurant table (sit, card, dish, Q, serve, bill) | ok: table laid again after `TableResetS` | ok: one press per state | ok: card closes on menu (`LyudRestaurant.cpp:1969`) | ok: card closes on Tab | **fixed**: camera click | ok: no chair from the saddle | ok: kitchen closing refuses orders (`:1651`) | ok (fresh level; dishes are not saved) | n/a |
| Table meal (take, bite, Q, lay) | **fixed**: fork stays by the plate | ok: Take queues a click as the first bite | ok: paused | ok: no bite under a screen (`LyudBite.cpp:310`) | ok: food in the hand put away first (`:69`) | ok | ok | ok (transient) | n/a |
| Diner (dish, waitress, urn) | **fixed**: urn | ok: urn needs `Pour == None` | ok | ok: `bBusy` (`LyudDiner.cpp:1572`) | **fixed**: camera click; urn refused with hands on the bars | ok | ok: doors lock only with nobody inside (`:742`) | ok | n/a |
| Film camera, darkroom, album | ok: darkroom locks the walk | ok: E in the bath needs 0.4 s | ok: album/darkroom are external screens (`LyudPhoto.cpp:653`), Esc is theirs | ok: lowered under any screen (`:1005`) | ok: raised without hands over the rod, food, (now) the kite | ok: down on the bars/rungs, works seated | ok | ok: `OnGameLoaded` drops the camera, ends a bath (`:517`) | n/a |
| Instruments (piano, guitar, applause) | ok: screen locks the walk | ok | ok: closes on menu (`LyudInstruments.cpp:520`) | ok: closes on the diary (`:528`) | ok: food put away | ok | ok | ok: pitch restored into the save (`:141`), put away on load (90ffd5d7) | n/a |
| Campfire (North) | ok: tend 1.1 s | **fixed** | ok | ok: no prompt under a screen | ok: no tend with the hand taken | ok: no E from the saddle | left: rain does not touch fires (a world rule) | **fixed** | n/a |
| Beach bonfire / Maslenitsa doll | ok (no hero action) | n/a | n/a | n/a | n/a | n/a | left: rain (as above) | ok (schedule-driven) | n/a |
| Pets (hand out, treat, beckon, name call) | ok: hand ends when the target is lost | ok: `CallCooldown` | ok: `bInUI` ends the hand (`AnimalFriends.cpp:1088`) | ok | ok: no hand/treat with the hands taken (`:1117`) | ok: E is the bike's | ok | ok: `LyudPets` save hook | n/a |
| Birds: palm, feeder pour, seed toss, binoculars | ok | ok: `TakeLeft` guards the feeder (`BirdFeeder.cpp:692`) | ok: `bInUI` (`BirdTame.cpp:1155`) | ok | ok: binoculars without hands when busy (`:1557`); no hands at a fixed viewer (0f21f6c9) | ok | ok | ok: feeder taken back not taken from a loaded save (2714bfd5) | n/a |
| Bird guide | ok: screen locks the walk | n/a | ok: external screen, Esc is its own | ok: Tab / pad View shut it; B opens only via `CanOpen` | ok | ok | ok | ok (no state) | ok: pad B / View shut, d-pad and stick walk the list, triggers zoom |
| Duel (`LyudCityThings` table games) | ok: `PageWalkAway`, or standing up when seated (`LyudCityThings.cpp:2931`) | ok: 1/2/3 only while the opponent waits | ok: `OtherScreenUp` ends it, a decided result stands | ok: same | ok | ok | ok | ok: model has no mid-game save (a load starts with no game) | n/a |
| Snowballs, snowman | ok | ok: `ThrowCooldown` | ok: scoop cut short is let fall (eed1c819) | ok | ok: no G with the hand holding anything (`LyudWinterPlay.cpp:1873`) | ok | ok | ok: a load mid-scoop drops the ball (717d98b0) | n/a |
| Rink (skates, fall) | ok | n/a | ok | ok | ok | ok | ok | ok: a load on the ice steps him off cleanly (3ba71123) | n/a |
| Banya | ok | **fixed** (prompt rule) | ok | ok: no ladle under a screen | ok | ok: no door from the saddle | ok: closed hours prompt | ok | n/a |
| Yard games (hide-and-seek) | ok: called after, then "you left" | ok: `bScreen` includes `!PromptAllows` (`LyudYardGames.cpp:880`) | ok | ok | ok | ok: not from the bike | ok | ok: a load takes him out quietly (3ecdf799) | n/a |
| Kites (fly, launch, rescue) | ok: tree rescue lets go at 9 m | ok: helper/rescue need `PromptAllows` | ok: `bBusy` keeps it flying as it was (`LyudKite.cpp:1597`) | ok | **fixed**: camera click/wheel; wound in on the bars/rungs/water | ok | ok | ok: own save hook (`:946`) | n/a |
| Sailing lessons, dinghy | ok | ok: `PromptAllows` (`LyudSailing.cpp:1119`) | ok: `DinghyScreenUp` | ok | **fixed**: camera click/wheel | ok | ok: night leave / recall saved | ok: boat out and aboard saved, fleet stowed on load (`:1794`) | ok: lean, reef, dump, right keep their twins; nothing new today without one |
| Book reader (Books/) | ok: screen | ok | ok: closes on menu (`LyudBooks.cpp:879`) | ok: closes on the diary or Tab (`:884`) | ok | ok: seated reading needs a free line (`LyudReading.cpp:250`) | ok | ok: own load hook | n/a |

Gamepad: the hero's E, the activities' mouse buttons and most keys have no pad twin anywhere in the old code
(`grep Gamepad_` finds only the diary, the game menu, the bird guide and the dinghy). Today added pad keys only to the
bird guide (61146a89), with twins for every key; the dinghy's keys all keep theirs. Nothing to add here without new keys.

## Fixes (one per commit)

| Commit | Area | What |
|---|---|---|
| 43f704bc | Campfire | `ALyudCampfire` is `ILyudSaveable`: `bScheduled`, `bHeroChose`, `bHeroLit` saved; `OnGameLoaded` snaps the fire to its level (no catching) and the next schedule check two seconds on. |
| 2f6f1b12 | Diner coffee | Past 2.6 m from the urn (or the hands taken by a led bike) mid-pour: the stream stops, the mug stands filled under the tap, ready, the hand lets go. |
| ffd9c37e | Banya | The steam room's E (the ladle) only while the steam's line is the one showing. |
| c838b685 | Campfire | No second toggle while the hand is still at the logs. |
| 6937083c | Film camera | With the camera at the eye the click and the wheel are its own: no meal begun, no card opened, no kite line pulled or launched, no kite reeled, no dinghy sheet eased or let fly; the camera is raised without hands over the kite's reel (as over the rod). |
| 5b722412 | Sim | north model: the fire's choice over a save and a load. |
| 71095587 | Table meal | A meal cut short lays the fork / spoon / chopsticks at once where they were taken from (tagged, attached to the dish as a normal lay; not on level teardown). |

## Sim checks added

- `tools/north_sim/run.sh model`: the campfire's hero choice survives a load (a fresh fire's first schedule check before
  the record, then the restored record): lit by day stays lit; put out in the threshold band stays out as the sun sinks on;
  the night's end still hands it back to the schedule.

## Suites run

check_unity_names (0 duplicates, 0 shadowed), check_localization and check_data (11 / 1 problems, the same as on
interact-1222-r8base: missing icons), north_sim model ok, kitchensim 393/0, yardsim ok, winterplaysim 90/0, kitesim ok,
photosim 527/0 + contest 2203/0, booksim 68/0, citysim 773/0, countersim ok, sailschoolsim 451/0, fishing ALL OK,
birdsim ran through. No balance or sim number changed.

## For the hand/body agent (their files, not edited)

- `ULyudInventoryUI::CanOpen` asks `Reach->IsBusy()` (a reach sequence) only: the diary opens over an override hold
  that is mid-motion (the diner's pour, the campfire's tend). Harmless today (the diary's Book hold outranks Offer and the
  holds come back), but a `HasOverrideHold()` from an activity could be worth a look if a pose ever looks wrong under it.
- The hero's E has no gamepad twin (`HeroCharacter`); every activity's E goes through `ANpcTalkDirector::UsePressed`,
  so a twin there would reach all of them at once.

## Ten things to try on the Mac

1. Restaurant «Янтарь», seated, V to raise the camera, look at the menu card and click: a picture, no card. Lower: click opens it.
2. Diner booth: raise the camera over a served dish and click: a picture, the meal does not begin.
3. Kite on the beach in the air: V, click and scroll: the kite flies on untouched, the camera has no hands on it; lower, steer again.
4. Dinghy lesson: V aboard, click and scroll: the sheet stays; lower: the wheel and the click work the sheet again.
5. Diner urn: E to pour, walk out the door at once: the arm lets go, the full mug stands under the tap; drink it later.
6. North camp before dusk: E to light, save, load: it is burning at once. After dusk: put it out, save, load: out, and it stays out until the night ends.
7. Campfire: E, E in quick succession: lit once, the strike heard, not put out again.
8. Restaurant: take a few bites with the fork, then walk out mid-meal: when you look back the fork lies by the plate; sit again: it is taken from there.
9. Banya steam room with a bather in front offering a talk: E talks and does not ladle the stones.
10. Fishing with a fish on, Tab and back, then F10 and back: the rod comes back, the fight goes on; Q winds in and lowers it.

## Must be seen in the engine

| Where | Press | What should happen |
|---|---|---|
| Restaurant / diner table | V, LMB on the card or a dish | shutter only; with the camera down the same click opens the card / begins the meal |
| Beach, kite flying | V, LMB, RMB, wheel | the lines and the reel do nothing while it is up; the hands stay on the reel (not the camera's grip) |
| Dinghy | V, LMB, wheel | no sheet change; the gamepad's RT still dumps the sheet |
| Diner urn | E, walk away | no stretched arm; mug full under the tap, LMB drinks it |
| North camp | E, save, load | the fire at its level at once, the prompt matching it |
| Campfire | E twice | one toggle |
| Restaurant | eat with the fork, walk 3 m+ off | the fork lies to the right of the plate, a clink; nothing in the hand |
| Banya | E with a talk offer up | the talk only |

## Risks

- Nothing compiled here (no UE). Every call is one the same file or its neighbours already make (`ULyudPhoto::IsUp`,
  `ULyudKiteFlying::HasHand`, `ClearOverrideHold`, `SetPoured`/`SetReady`, `UWorld::bIsTearingDown` as in `LyudBodyAnim`).
- The campfire is a placed actor: its record is keyed by its level name like every other `ILyudSaveable`. An older save has
  no record: the fire follows the schedule as before.
- The fork laid at once on a walk-off snaps (he is 3 m+ away and has usually turned); a stand-up mid-meal at the
  restaurant snaps it within view. A vanish was the alternative.
- The kite's lines are left as they are while the camera is up: a kite needing a pull may fall while the player frames it
  (the rod's line behaves the same).

## Remaining weaknesses

- Rain does not touch either fire; no seats by the campfire (new rules or activities, out of scope).
- A cooking stove's hours are only checked when its page opens.
- A fish lost to a ladder or a swim mid-fight is still lost without a word.
- No gamepad for the hero's E or any activity's mouse buttons (no new keys this round).
