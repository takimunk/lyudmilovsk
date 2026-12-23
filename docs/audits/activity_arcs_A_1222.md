# Activity arcs A, 2026-12-22: fishing, cooking, the weekend fair, the table games

Branch `interact-1222-arcA` (from `interact-1222-r3`). This audit looks at whole arcs, not single presses. The four
activities a player stays in for minutes are judged on four points, each scored 1 (flat) to 5 (rich):

1. **Teach**: does it teach itself without a wall of text? Hints in the world the first time, the first try easy, a hint
   line only when the player is stuck.
2. **Middle**: tension and feedback while it runs. Rising stakes, cues you can read (a bite's tug, a pan close to burning,
   an opponent hesitating), sound and camera that carry it.
3. **End**: a clear closing beat (the catch held up, the dish lifted off the fire, the prize handed over, the mate) with a
   sound and a pause.
4. **After**: what it leaves behind (an item, a stamp, a diary line, a resident's remark or rumour, a bond change), using
   the systems that already exist.

No new activities, mechanics or assets. Every word is in ru/en/ja.

## Scores (before)

| Activity | Teach | Middle | End | After | Sum | Notes (file:line on interact-1222-r3) |
|---|---|---|---|---|---|---|
| Fishing | 4 | 5 | 4 | 5 | **18** | Every state has its own prompt line (`LyudFishing.cpp:1483-1492`, idle/charge/wait/take/fight/run). Nibbles, the take, the rod bending, tension in % and a run warning, and the reel, drag and snap sounds carry the middle. The catch is shown in the hand for 2.4 s with a flap, and the first fish of a species or a record gets its own line (`:1360`). Afterwards there is the journal, the book, the `catch` rumour, the diary's `fish` topic, the gull and the restaurant. The weak spot: no hint when the player is stuck. A player who keeps striking at nibbles, or keeps snapping the line, sees the same states again with nothing that tells him why. |
| Cooking | 3 | 2 | 2 | 3 | **10** | The stove hints once per approach, but only when the pockets already hold a whole recipe (`LyudKitchen.cpp:420-426`), so a first visit with nothing to cook says nothing. A missed step gives "Missed the moment…" without ever saying the window is 5 s. Middle: a step opens (a line and a hiss), then waits 5 s in silence and slips. Ready waits 10 s, overdone 14 s, then it burns, and nothing rises in between: no "about to burn" beat, the fire's sound never changes, the pot does not move (`KitchenModel.cpp:140-190`). End: `TakeOffNow` (`:1075`) hides the vessel and toasts in the same frame. No lift, no pause, no taste. After: stamps `cook/*` and diary notes only for the first dish, the first burn and all ten. No diary topic for a day's cooking (`tools/daylog/content.py` has no `cook` rule) and no rumour kind (`tools/rumours/rumours.py`). |
| Weekend fair (rides + stalls) | 3 | 4 | 3 | 4 | **14** | The rides are rich: one clock for everyone, chairs that fly out and trail, the boats pumped to the bell, the lights, a friend in the next seat, stamps and the `ride` rumour (docs/weekend_fair.md). The stalls are the city things' *aim* game (`CityThingsModel.h:4799`): a marker bar and E. Readable, but the same bar at every stall, a result page, and the bell only on a win. Prizes, stamps `wfair/*`, the `prize` rumour, the diary's `fair_prize` and the friend's `friend_fair_win` stay behind. The data check was red before this branch: `wfair_check.py` still wanted "4 ₽" after the paper deliberately moved to "4 руб." (f98107d7). |
| Table games (chess, draughts, dominoes: the *duel*) | 2 | 2 | 3 | 4 | **11** | Teach: "1, 2, 3 — your move" and three options with their worth (`LyudCityThings.cpp:3066-3074`). Nothing ever says which move beats which, the first game is no easier, and there is no hint when stuck. Middle: three identical turns. The opponent's tell lands in the same frame as the last turn's result (`:3058-3063`), so nobody seems to think. The opponent never reacts to the hero, so pressing 1 every turn wins 53 % of games over the 38 duel tables (guessing at random 43 %, reading the tells 71.5 %), and it beats reading the tells outright at 3 of them (`fx_shells` 87 % against 61 %, `mk_haggle_fish` 86 % against 54 %, `sanatorium_chess` 74 % against 62 %; table below). End: the result page with its line ("lays the king down") and the opponent's words, and the bell on a win. After: the stamp `chess_wins/<regular>`, the `beat` rumour, the diary's `win`/`games`, the cups and the cup shelf at home. A regular already beaten greets the hero exactly like a stranger. |

**The flattest two: cooking (10) and the table games (11).** They get the deep work. Fishing and the fair get smaller wins.

## The plan, top-down

Cooking:
- K1, the pot's cues (`KitchenModel`): a step left waiting calls again 2 s before it slips ("Quick!", louder, the vessel
  rattles), and an overdone dish warns 7 s before it burns ("It's catching, it's smoking!"). The windows stay the same.
- K2, the closing beat: the vessel is lifted off the ring toward the hero (the hand at it, the view eased to it), and the
  result and a taste line come when the lift ends.
- K3, teaching: the first stove ever explains Y even with empty pockets; the first slip ever says how long a step waits.
- K4, after: the diary writes a line on a day he cooked; the first dish without a slip becomes town talk (`cook` rumour:
  barks, the paper's column, a P.S., the staff's answer).

Table games:
- T1, the opponent learns (`CityThingsModel`): after a turn the hero won, a regular may play the move that beats a repeat.
  Their look still betrays the move as often as before.
- T2, hesitation: while the opponent thinks, the panel says so; the tell comes when the pause ends.
- T3, teaching: the cycle of the three moves on the first duel at a table, and again whenever two turns in a row are lost;
  "everything on the last move" when it is level before the last turn.
- T4, after: a regular already beaten greets the hero as a rival ("Again? This time I'm ready.").

Smaller wins: the fair's data check (F1), and fishing's stuck hints (S1).


## What changed (commits on `interact-1222-arcA`, top-down)

| Commit | Area | What |
|---|---|---|
| a72c2b4c | Kitchen, middle | `KitchenModel`: `EPotEvent::StepUrged` 2 s before a waiting step slips, once a step; `Scorching` 7 s before an overdone dish burns, once. The game puts "Quick!" before the step's line (`ui.cook.urge`) or shows `ui.cook.scorching`, plays the call's hiss 1.3 x louder and rattles the vessel on the ring (0.8 s, a few degrees and 0.6 cm, while nothing else moves it). The windows are unchanged. |
| 03e5be71 | Kitchen, end | `StartLift`/`EndLift`: the vessel rises 20 cm and comes 16 cm toward him over 0.75 s, the hand gripping it (override hold, Offer, only when the hand is free and within 140 cm), the view eased to it. Then the plate's knock (a burnt one's hiss) and the result toast, and 1.3 s later a taste line by quality (`ui.cook.taste.{1,2,3}.n`; the jam keeps its jar line). Without a vessel it is told at once, as before. |
| 00eb0ad2 | Kitchen, teach | `TaughtBits` (SaveGame): the first stove before any dish says what Y does there (`ui.cook.hint_first`); the first slip ever says a call waits about five seconds (`ui.cook.hint_slip`). |
| acff8ad9 | Kitchen, after | The diary's topic `cook` (rank 58, named by the dish: `ULyudQuests::Notify("cooked", <dish item>)`). |
| a83d3bd0 | Kitchen, after | Rumour kind `cook` on the stamp `cook/fine`: two remark sets in `15_rumours.txt`, the paper's column, a P.S., the staff's answer. |
| 2529118b | Games, middle | `CityThingsModel` `BeginRound`: after a turn the hero won, the regular plays the counter of a repeat with probability `0.4 + 0.4·skill`. The tell is rolled after that, so it betrays the move they settle on as often as before. citysim checks it (421 of 600 against chance's 200). |
| d4ce798e | Games, middle | Through the pause after a turn the panel says `city.game.thinking` ("{0} is thinking over the move…"). The tell appears when the pause ends, rebuilt once (`bGameTellUp`), not every frame. |
| 92f0592e | Games, teach | `city.game.cycle` (which move beats which, from the moves' own names) on the first two games of an act (`TotalUses <= 2`) and whenever two turns in a row are lost; `city.game.decider` when the score is level before the last turn. |
| 68560d29 | Games, after | A regular whose win stamp the hero holds (`collect` with `{opponent}`) greets him with `city.game.rematch.1..3`; 2601aef1 keeps it to the clubs' `<game>_wins/` stamps (not the dance partners or the haggles). |
| 7198a659 | Games, end | A lost or drawn duel ends on its `hit` pool at 0.7 (it was silent); a win keeps its `end` bell. |
| bcf2cf1f | Fishing, teach | Hints only when stuck, once a session each: two strikes too early (not with a lure), two takes missed, two lines snapped before a fish is landed (`ui.fish.stuck_early/late/snap`). |
| a0cd1aff | Fair, data | `wfair_check.py` reads the paper's own money style ("4 руб." / "4 rub." / "4ルーブル"). The fair's suite is green again. |
| ad05dc88 | Docs | docs/kitchen.md, docs/city_interiors.md. The duel's cycle was written as `1 > 2 > 3 > 1` there; `MoveBeats` plays `1 > 3 > 2 > 1` (move I beats move I + 2), and the new cycle line follows the code. |

Every word is in ru/en/ja: `tools/city/content/strings/kitchen.json` and `games.json` (built by `interiors.py`), the
hand-written `Localization/strings_*.json` (`ui.fish.stuck_*`), `tools/daylog/content.py`, `tools/rumours/rumours.py`,
`tools/barks/lines/15_rumours.txt`. No assets were added. Every sound is an existing one-shot pool already played by the same
code (`steam_hiss`, `cig_putout`, `rest_clink`, `rest_plate`, the duels' `mouse_clicks`).

## Balance, before and after (headless)

| What | Before | After | How |
|---|---|---|---|
| Kitchen windows | step 5 s, ready 10 s, overdone 14 s | the same | `tools/kitchensim/run.sh test` (393 checks, was 388) |
| A cook who walks about (answers a call in 1–9 s, a second call in 0.5–2.5 s; 850 dishes) | steps slipped 53 %, dishes without a slip 48 %, burnt 0 | 21 %, 79 %, 0 | kitchensim `WanderTable` (the same pot with and without the second calls). Portions: +1 only for a dish without a slip, as before. A careful cook gains nothing new; a wandering one is warned. |
| Duel, pressing 1 every turn (38 tables, 3000 games each) | wins 53 % | 44 % | /tmp probe on `Content/City/interiors.json` (copy of citytest's loop) |
| Duel, guessing at random | 43 % | 43 % | same |
| Duel, reading the tell every time | 71.5 % | 72 % | same |
| Duel, trusting the tell 70 % of the time | 64 % | 64 % | same |
| Tables where pressing 1 beats reading | 3 | 2 (`fx_shells` 75/62, `mk_haggle_fish` 74/56: tricky, low-skill hagglers) | same |
| citysim "reading beats blind" | 236 vs 103 of 300 | 239 vs 83 | `tools/citysim/run.sh` (773 passed, was 772) |
| Fishing (catch rates, fights, rods) | ALL OK, e.g. sea trout on the spinning rod 77 %, salmon 21 % | unchanged (game side only) | `tools/fishing/run.sh` |
| Fair stalls, a player with 40 ms / 70 ms timing error | cans 63 % / 26 %, wheel 66 % / 40 %, hoopla 29 % / 6 % | unchanged | probe; the hoopla is harsh for an ordinary hand (5 rings, 6 points), left as designed (the paper prints those numbers) |
| Ship poker | readers +47.4 chips/100 hands, non-readers +19.5 | unchanged | `tools/pokersim/run.sh` |

No reward touches bird feed: nothing in `tools/birdsim` or the feed balance was touched.

## Scores (after)

| Activity | Teach | Middle | End | After | Sum |
|---|---|---|---|---|---|
| Fishing | 5 | 5 | 4 | 5 | **19** (was 18) |
| Cooking | 4 | 4 | 4 | 4 | **16** (was 10) |
| Weekend fair | 3 | 4 | 3 | 4 | **14** (data check only) |
| Table games | 4 | 4 | 3 | 5 | **16** (was 11) |

## Suites run

`tools/kitchensim/run.sh test` 393/0; `tools/citysim/run.sh` 773/0 and `fair` 10/0; `tools/fishing/run.sh` ALL OK;
`tools/funfairsim/run.sh` all ok (it was red before: the paper check); `tools/festivalsim/run.sh` 30 ok; `tools/daylog/run.sh` OK;
`tools/barksim/run.sh` all words and checks ok, exit 1 as on the base (`animal_world.bin: bad header`, an LFS file not
smudged here); `rumours.py --check`, `interiors.py --check`, `build_daylog.py --check` clean; `check_localization.py` 11
problems, all missing icon pictures, as on the base; `check_data.py` 1 problem (37 items without icons), as on the base;
`check_unity_names.py` 0 duplicates, 0 shadowed.

## Risks

- None of this was compiled (no UE here). The C++ was kept to the calls the files already make (`SetOverrideHold`,
  `FLyudLookEase::Start`, `PlayEffect`, `HasStamp`, `TotalUses`). The new members are plain fields; one `UPROPERTY(SaveGame)`
  (`ULyudKitchen::TaughtBits`); one `static constexpr` in `ULyudFishing` (a UCLASS, like `ALyudFishingRod::Segments`).
- The lift moves a spawned static mesh for 0.75 s (one `SetActorLocation` a frame, as the settle already did). If another
  override hold owns the hand, the hand stays out and only the vessel moves.
- The duel's adaptation changes every duel's dice after a won turn, and the cups use the same duel. Seeds of saved games
  replay differently from the second turn on. Perfect play (knowing the move) still always wins (citysim).
- The duel's panel lines are generic, and the dance invitation (`dnc_invite`) and the market's haggling are duels too: there
  "<name> is thinking over the move…" and the cycle sentence (moves named by their own keys, ending "Watch your opponent.")
  read a little like a board game. The rematch greeting is limited to the clubs' `_wins/` stamps.
- The taste lines are generic ("Had a taste…") and also fit the cold dishes; the jam keeps its own line.

## Must be seen in the engine

1. **Kitchen, the second call.** Commune canteen (teleport to a canteen counter, `kitchen.kit` in F7). Y → 3 (fried fish).
   Do not press Y when "One side is done!" shows. After about 3 s the line should become "Quick! One side is done!…", the
   hiss a little louder, and the pan should shake on the ring for under a second. Two seconds later "Missed the moment…",
   and on a first slip ever "A pot waits about five seconds…".
2. **Kitchen, the smoke.** Let a dish sit after "Done!": at +10 s "It is overcooking!", at +17 s "It is catching, it is
   smoking!" with a rattle, at +24 s "Burnt.". Check that the prompt line follows each, and again after a language switch
   in the menu.
3. **Kitchen, off the fire.** Y on "Done!": the pan should rise off the ring toward the hero over about ¾ s, the right
   hand closed on it and the view easing to it, then the plate's knock and "Fried fish: it came out…", and ~1.3 s later
   "Had a taste…". Holding a bottle: the pan rises without the hand. Esc/walking off during the lift must leave nothing
   floating. A save during the lift keeps the dish in the pocket.
4. **Kitchen, first stove.** On a new game, walk up to a canteen counter in its hours with empty pockets: one toast "A stove.
   Y: see what I could cook…", never again after that.
5. **Kitchen, after.** Cook a dish without a slip, sleep to the evening: the diary should have the `cook` line with the
   dish's name. Residents near the canteen should later remark (`rumour_cook_*`), and `lyud.Rumours` / the staff's "What is
   the talk of the town?" should know it.
6. **Duel.** Club chess (`interiors.game_duel`): at the start and after each turn the hint should read "<name> is thinking
   over the move…" for ~1.4 s, then their look. On the first two games the cycle line ("Attack" beats "Manoeuvre"…) sits
   under it. At 2:2 before move 3: "Level: the last move decides it all.". Lose a game: a soft click at the end. Win against
   someone, start again with the same regular (`lyud.City.Game`): their hello is a rematch line.
7. **Fishing.** Strike twice at nibbles before the float goes under: the line "Too early! Strike when the float goes right
   under…" (once a session). Do the same with a lure: no such line.
