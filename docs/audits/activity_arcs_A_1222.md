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
| Table games (chess, draughts, dominoes: the *duel*) | 2 | 2 | 3 | 4 | **11** | Teach: "1, 2, 3 — your move" and three options with their worth (`LyudCityThings.cpp:3066-3074`). Nothing ever says which move beats which, the first game is no easier, and there is no hint when stuck. Middle: three identical turns. The opponent's tell lands in the same frame as the last turn's result (`:3058-3063`), so nobody seems to think. The opponent never reacts to the hero, so **always pressing 1 beats reading the tells** at 10 of the 38 duel tables (`fx_shells` 87 % against 61 %, `mk_haggle_fish` 86 % against 54 %, `sanatorium_chess` 74 % against 62 %; table below). End: the result page with its line ("lays the king down") and the opponent's words, and the bell on a win. After: the stamp `chess_wins/<regular>`, the `beat` rumour, the diary's `win`/`games`, the cups and the cup shelf at home. A regular already beaten greets the hero exactly like a stranger. |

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

<!-- results are filled in below as the fixes land -->
