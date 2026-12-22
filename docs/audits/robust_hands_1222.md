# Round 8: the everyday hand and body layer made solid (branch `interact-1222-r8a`)

Branch `interact-1222-r8a` from `interact-1222-r8base`. Brief: /home/user/wt/BRIEF.md, "Round 8". Nothing was compiled: there
is no engine here. Owned: the hero (`HeroCharacter`, `HeroReachComponent`, `HandReach`, `Hand/`, `HeroAnimInstance`,
`HeroBodyFeel`), the pocket (`LyudInventory`), doors, the town's things and moving parts (`City/`), vending, counters and
hand-overs (`People/CounterTrade`, `CounterService`, `LyudHandOff`), `Food/LyudHandUse` and the talk (`NpcDialogue`). The activity
scenes (fishing, bikes, cooking, the photo camera, instruments, fires, animals, winter, yard games, kites, sailing, books) are
the other agent's; what they need is under "For the activity agent".

## How it was walked

Each interactive was played in code from its first E to its last state, then again with each disruption of the brief:
walking away, E twice fast, Esc / F10, J / M / Tab / K / B, full or busy hands (food, the bottle at the lips, a held prop,
leading a bicycle), seated, on a bicycle, nightfall / closing time / rain, a save and a load mid-way, and the gamepad. For each,
the hands (holds, touches, the left hand, held props), the view (eases, look locks), the sound, the prompt slot, the screens
(`SetExternalScreen`) and the resident involved were followed back to normal.

Two facts drive most of what was found:

- **Esc never reaches the game without a page up.** `ULyudGameMenuSubsystem::HandleKey` is a Slate input preprocessor: when no
  page holds the screen (`ULyudInventoryUI::IsOpen` false) it opens the pause menu and *consumes* Esc. Any game code polling
  `WasInputKeyJustPressed(EKeys::Escape)` without a page up never sees it. For a lying-down or a procedure that is fine (Esc is
  the pause there and nothing advertises otherwise); for the talk it broke the advertised "Esc — leave".
- **A reach of the hand locks the walk and the look (`IsMoveInputIgnored`) but not every E offer.** Doors and the town's
  things step aside through `CanOpen`; the bench, the club chair, the ladder and the beach hire did not, so E (or simply
  standing still) during a drink from the pocket started them mid-reach and their lines covered the drink's own.

Load is a reopened level (`ULyudSaveSubsystem::LoadSlot` -> `OpenLevel`), so every world subsystem and actor of this layer
starts fresh; only the game instance's pocket (`ULyudInventory`) and the talk counts outlive it. The pause menu pauses the
world: every tickable subsystem here stops with it (none ticks when paused), so nothing runs on under the menu.

## Audit (file:line on `interact-1222-r8base`)

| Rank | Interactive | How often met | Failing bar points | Result |
|---|---|---|---|---|
| 1 | Talk with a resident: Esc | every talk | 6 clean exit: the hint says "E — next   Esc — leave", but the menu took Esc (`LyudGameMenu.cpp:359` `Open(false)`), so `NpcDialogue.cpp:977`'s poll never fired; the talk went on under the pause menu and after it | fixed `3b9685f5` |
| 2 | Pocket drink near a bench / the club chair / a ladder | daily | 1 prompt, 2 hand, 6: E mid-drink sat him down or put him on the rungs (`LyudBenchSit.cpp:291`, `HeroSeat.cpp:95`, `LyudLadder.cpp:668` had no reach check); their lines covered "Tab — stop drinking" | fixed `96ae724c` |
| 3 | Pocket drink on the beach | summer, daily | 1, 2: standing still to drink offered "set it up here" over the drink's line, E sat him in the chair mid-drink (`LyudBeachHire.cpp:393`) | fixed `559d175a` |
| 4 | Pocket drink: save at the lips | whenever saved | 7 save/load: `Started` was written only when the bottle went back (`LyudInventory.cpp:1366`), so a save mid-drink loaded it as before the drink | fixed `3c100516`, checked by `pocket_drink_sim.py` |
| 5 | Kiosk at the promenade rail | daily | 2, 5: the body feel's rail touch stayed under the trade screen, and the hand that pays as the screen shuts (`CounterService.cpp:349`) was refused (`HeroBodyFeel.cpp:535` had no screen check) | fixed `ef9f6f7c` |
| 6 | Vending: Tab during the drop | often (Tab right after buying) | 2, 3, 6: the tray's take started under the diary (`VendingMachine.cpp:547`): the reach turned the view and took the hand off the diary's cover | fixed `97150c80` |
| 7 | Counter hand-over under a screen | often | 2, 6: a resident's hand-over reached for the thing with the diary or a shop up (`LyudHandOff.cpp:281`, `:330`) | fixed `fa6a10d3` |
| 8 | Vending from a seat | rare (a bench or a waiting room beside a machine) | 1, 2: offered and bought from the seat with the bench's E (`VendingMachine.cpp:425`, `:615`) | fixed `36774872` |
| 9 | Pocket drink with a gamepad | pad players | 6: Tab / Esc only (`LyudInventory.cpp:1396`); the pad's View (the diary's Tab) and B did not put the bottle down | fixed `1fba89f2` |
| 10 | Cold breath while lying down / in the club chair's cutscene | winter | 5: mist from the hidden body's mouth into the lie camera's view (`HeroBodyFeel.cpp:513`) | fixed `4423a0fd` |
| - | Doors and swing doors | constantly | none: E gated by `HeroFreeForDoor` (screens, reach, seat, bike, ladder, bench, town modes), the handle touch refuses a full hand, the prompt rule kept | ok |
| - | Switches, taps, windows, wardrobes, moving parts | daily | none found: `CanOpen`, bike, ladder gates; pages hold the screen; parts follow `IsThingOpen` and are not saved (a page is never up after a load) | ok, one risk below |
| - | Ladders | rare | none besides rank 2: Space under a screen ignored, save puts him at the foot or over the top (`GetStandUpSpot`) | ok |
| - | Seats: sit and stand glides | daily | none: crouch undone, bike let go, ladder let go, save at the stand-up spot | ok |
| - | Pocket eating (food in the hand) | daily | none: hidden under a reach or a screen, put away by the diary, `Started` written per bite | ok |
| - | Held props (camera, book, guitar, binoculars, bird guide) | daily | none in this layer: `Release` on every way out, the bird guide closes on Esc / Tab / B / pad B / View, the menu, the diary | ok |
| - | Camera feel, Camera motion | always | none: cuts on teleports and loads (> 80 cm), springs only on foot; the pause freezes game time so no glide is carried over | ok |
| - | Body feel: rails, breath, shiver, sun, fire | daily | ranks 5 and 10 only: wet and shiver are not saved and a load is a new world | ok after fixes |
| - | Prompt slot | always | none beyond ranks 2-3: every owner here re-shows only into a free slot and rewrites on a language switch only while it owns the line | ok |

## Interactive x disruption

"ok" means walked in code and found to return to normal. Columns: away = walks away mid-way; 2E = E twice fast; menu = Esc /
F10; diary = Tab / J / M / K (and B for the bird guide); hands = food, the bottle, a held prop or a led bicycle in the hands;
seated; bike = on or leading a bicycle; time = nightfall, closing time, rain; save = a save and a load mid-way; pad = gamepad.

| Interactive | away | 2E | menu | diary | hands | seated | bike | time | save | pad |
|---|---|---|---|---|---|---|---|---|---|---|
| Talk with a resident | ok (closes past 240+120 cm) | ok (next line; the press is the talk's) | **fixed `3b9685f5`** (Esc leaves) | ok (a page closes the talk) | ok (no new talk during a reach) | ok (no new talk) | ok (talk keeps E priority) | ok (resident leaves: closes) | ok (counts reset before load) | left: no pad binding existed |
| Doors, swing doors | ok | ok (opens, shuts) | ok | ok (no door under a page) | ok (the handle touch refuses a full hand) | ok | ok (door wins E, no touch) | ok | ok (`OnGameLoaded`) | left: no pad binding existed |
| Town things (switch, tap, window, wardrobe page, mailbox) | ok (page shuts past `PageWalkAway`) | ok | ok (page holds Esc) | ok | ok (`CanOpen`) | ok (seat screen only) | ok | ok (opening hours in the model) | ok (pages never up after a load) | left |
| Moving parts (`ULyudCityParts`) | ok (shut as the page goes; hidden past 35 m) | ok (retargets mid-ease) | ok (timer and tick pause) | ok | n/a | n/a | n/a | n/a | ok (not saved: follow the things) | n/a |
| Bench sit, club chair, beach chair | ok (a step gets up) | ok | ok | ok | **fixed `96ae724c`, `559d175a`** (not during a reach) | ok | ok | ok | ok (saved at the stand-up spot) | left |
| Ladders | ok | ok | ok | ok | **fixed `96ae724c`** | ok | ok | ok | ok (foot / top) | left |
| Pocket drink | n/a (walk locked) | ok | ok (pauses; resumes) | ok (Tab cuts) | ok (refused with the bars, rungs, water) | ok | ok | ok | **fixed `3c100516`** | **fixed `1fba89f2`** |
| Pocket food in the hand | ok | ok | ok (hidden) | ok (put away) | ok | ok | ok (hidden while the bars have it) | ok | ok (`Started` per bite) | left: Q / LMB only, as before |
| Vending machine | ok (waits on the tray, cleared past 11 m) | ok (one sale per press, none while dispensing) | ok | **fixed `97150c80`** | ok (the reach puts food away and back) | **fixed `36774872`** | ok (`IsHandTaken`) | ok (24 h) | ok (paid = in the pocket) | left |
| Counters, kiosks, paying, change | ok (no touch past reach, coins vanish) | ok | ok (shop holds Esc) | **fixed `fa6a10d3`** | ok (touch refuses) | n/a | ok | left: a shop screen stays usable over closing time (by design of the trade screen) | ok (screen is gone after load) | ok (shop has pad keys) |
| Hand-overs (`LyudHandOff`) | ok (ends past 2 x 260 cm) | n/a | ok | **fixed `fa6a10d3`** | ok (waits for the hand) | n/a | ok (waits) | ok | ok (visual only; goods already in the pocket) | n/a |
| Held props / bird guide | ok | ok | ok (closes on the menu) | ok (the diary takes the hands) | ok | ok (seated pose) | ok (refused with the bars) | n/a | ok | ok (B, View) |
| Grips, left hand, Touch | ok (stale holds lapse in 1 s) | ok | ok | ok | ok (`Touch` refuses a full hand) | ok | ok | n/a | ok | n/a |
| Camera feel | ok | n/a | ok (game time frozen: no glide carried) | ok | n/a | ok (off while seated) | ok (bike's own) | n/a | ok (load = cut) | n/a |
| Body feel (rail, breath, shiver, sun, fire) | ok (rail lapses in 0.3 s) | n/a | ok | **fixed `ef9f6f7c`** | ok (only free hands) | ok | ok | ok (weather read once a second) | ok (not saved, new world) | n/a |

## Fixes (top down, one commit each)

1. `3b9685f5` **Talk: Esc leaves a talk** instead of opening the pause menu over it (`ANpcTalkDirector::LeaveByEsc`, asked by
   `ULyudGameMenuSubsystem::HandleKey` before it opens the menu; F10 still opens it).
2. `96ae724c` **Seats, ladders: no bench, club chair or ladder taken while the hand's reach holds the hero** (their prompts
   step aside too, so the drink's "Tab — stop" shows).
3. `1fba89f2` **Pocket drink: the pad's View and B put the bottle down** as Tab and Esc do.
4. `36774872` **Vending: no sale from a seat**; goods already dropping wait on the tray till he stands.
5. `97150c80` **Vending: goods dropped while the diary is open wait on the tray** (taken once it shuts).
6. `fa6a10d3` **Hand-overs: his hand does not take a thing over the counter under an open screen** (waits while their hand is
   out, then let go unshown).
7. `4423a0fd` **Body feel: no breath's mist from a hidden body** (lying down, the club chair's cutscene).
8. `3c100516` **Pocket drink: the bottle's level is in the pocket at every swallow** (a save at the lips loads it right).
9. `aae4784c` **tools: `pocket_drink_sim.py`** (run by `tools/camfeelsim/run.sh`).
10. `559d175a` **Beach hire: no chair offered or sat in while the hand's reach holds the hero.**
11. `ef9f6f7c` **Body feel: the hands let go of a rail, the brow and a fire under a screen** (the counter's paying hand is no
    longer refused by the rail's touch).

Performance: every change is a few extra comparisons on paths that already ran (`IsMoveInputIgnored`, `IsOpen`, `IsSeated`,
`IsHidden`) or a TMap write four times per drink. Nothing new ticks, nothing is allocated per frame.

## Offline checks

- New: `tools/camfeelsim/pocket_drink_sim.py` (in `tools/camfeelsim/run.sh`): the drink's level, swallows and the pocket's
  `Started` copied from `LyudInventory.cpp`. Saved at any frame the pocket is at most one swallow (0.25) above the truth (before:
  up to 1.00, the bottle loaded full); Tab at any frame keeps the exact level or finishes it at 0.15 or less; a whole drink
  leaves the empty bottle and four swallows; an open bottle drunk on later is heard four times in all; two bottles: the open one
  is finished first.
- `tools/camfeelsim/run.sh`: all pass. `tools/citysim/run.sh`: 773 passed, 0 failed. `tools/countersim/run.sh`: all ok.
  `tools/gripsim/run.sh`: all after placements pass.
- `tools/check_unity_names.py`: 338 files, 0 duplicated, 0 shadowed. `tools/check_console_names.py`: 837, 0 duplicated.
- `tools/check_localization.py` (11) and `tools/check_data.py` (1 problem): the same missing item icons as before (kites, the
  restaurant's dishes, the cruise). No text or data was added.

## For the activity agent (not edited here)

- **Esc without a page goes to the pause menu.** Any activity that polls Esc while no page holds the screen
  (`ULyudInventoryUI::SetExternalScreen`) never sees it. In the activity files every Esc poll found sits under a page
  (fish book, books, restaurant card, kitchen, instruments, the photo album and darkroom via `ULyudPhoto::LockHero`), so
  nothing is broken there today; keep it so when adding an exit key.
- **E offers and the reach.** An offer that starts on E (or on standing still) should step aside while
  `PC->IsMoveInputIgnored()` (a drink from the pocket, a pick-up): the bench, the chair, the ladder and the beach hire now do.
- **The photo camera (P) during a talk** is not refused by `ULyudPhoto` (`LyudPhoto.cpp:1024` checks only the move lock): the
  talk goes on with the camera at the eye and E still moves it on. Harmless, but `ANpcTalkDirector::IsTalking` could gate it.

## Risks

- **Talk and the menu:** Esc in a talk no longer opens the menu on that press; a second Esc (talk over) does. In PIE Esc still
  stops play, as before (the talk's own poll stays for that case).
- **`IsMoveInputIgnored` as the gate** (rank 2, 3): it also covers a time jump with the walk held and a scripted move. Offering
  no bench or ladder then is right, but a system that ignores move input for a long time (a mode we did not see) would hide
  these prompts for as long.
- **Body feel under any screen:** the warm palms at a fire drop while a city page is up beside the fire (none known) and come
  back after 1.2 s standing still.
- **Moving parts:** a wardrobe leaf opening blocks the pawn and is moved without a sweep. If the hero stands inside its swing the
  capsule is pushed out by the movement's depenetration (a small shove). Not changed: needs the engine to judge.
- **The drink's level per swallow:** a game saved just after the last swallow keeps a nearly empty bottle (about 0.2 left) in
  the pocket instead of the empty one; drunk again it is a short last sip. Consistent, not lossy.

## Must be seen in the engine

1. **Talk Esc** (anyone with a name label, E, then Esc): the line goes with its voice faded, no pause menu; the "E — talk" line
   comes back while still facing them. Then F10 during a talk: the menu opens over it as before.
2. **Drink by a bench** (Tab > a bottle > Use, standing at a bench): the bench's line goes while the bottle is up, "Tab — stop
   drinking" shows, E does nothing; after the drink "E — sit on the bench" is back. The same at the club chair and at the foot
   of a ladder (the spacecraft stage).
3. **Drink on the beach** with a rental on: standing still to drink, no "set it up here" comes up; after the drink it does.
4. **Save at the lips** (drink, F10 > save while the bottle is tipped, load): the bottle in the pocket is open at about the
   level it had (Use again: the drink is shorter, no swallow heard twice).
5. **Promenade kiosk**: walk along the railing (the near hand on it), stop at a kiosk, E, buy, close: the hand comes off the
   rail when the screen opens and lays the money on the counter when it shuts, then takes the change.
6. **Vending + Tab**: buy (E), press Tab at once: the diary opens, the bottle lies on the tray; close the diary: the hand takes
   it then. Also from a bench next to a machine (if any): no offer while seated.
7. **Counter hand-over + Tab**: buy at a staffed counter, close the trade, press Tab before the server's hand is out: no reach
   under the diary; the server's arm drops after a few seconds.
8. **Pad**: drink from the pocket with a gamepad, press View or B: the bottle goes back down open.
9. **Cold mist**: `lyud.Hero.Feel.AirC -10`, lie down on a bed (E, a home's bed): no puffs in the lie camera's view.
10. **Regression sweep**: E at doors, switches, a wardrobe (leaf opens, Esc, leaf shuts with a knock), a ladder, a bench and a
    vending machine with empty hands, all as before.

### The ten most important things to try on the Mac

1. Club or street: talk to a resident, press Esc mid-talk -> the talk ends at once, no pause menu, no voice left.
2. Stand at a bench, drink from the pocket, press E during the drink -> nothing happens; the drink's "Tab — stop" line shows.
3. Spacecraft stage ladder: drink at its foot, press E -> no grab; after the drink E climbs.
4. Promenade: walk along the rail to a kiosk, buy something -> the hand leaves the rail for the trade, pays on the counter, takes the change.
5. Any vending machine: buy, press Tab at once -> the goods wait on the tray, taken when the diary shuts.
6. Drink, save (F10) while the bottle is tipped, load -> the bottle in the pocket is part-drunk, not full.
7. Beach with a hired set: stand still and drink -> no "set it up here" line over the drink.
8. Gamepad: drink and press View / B -> the bottle goes down, kept open.
9. Staffed counter: buy, shut the trade, Tab at once -> no reach under the diary.
10. Cold night (`lyud.Hero.Feel.AirC -10`), lie in a bed -> no mist in the lie camera; get up outdoors -> the mist is back.
