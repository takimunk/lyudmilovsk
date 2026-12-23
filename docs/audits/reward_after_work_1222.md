# A reward after the work, not at the first E (round 14)

Branch `interact-1222-r14` (from `interact-1222-r13`, PR #298). It follows `unconnected_k_1222.md` finding 8, "pay before
the minutes", which was left open. Round 12 (`long_activities_h_1222.md`, `TellPendingPay`) had already moved the pay's
toast and the boss's hand to the end of the shift, but `Inv->Earn(O.Pay)` still ran at the first E. So a save made during
the fade (0.6 s to black) or the minutes' jump kept the money in the purse with the clock not moved, and the load then
dropped the untold toast.

**The rule now.** A run that passes its minutes itself (a fade's jump or a step's jump in `ULyudCityThings::Run`) gives
nothing until those minutes have passed:
- The use and the first-time stamps are held in the model: `FModel::HoldRun`. They become final at `RunsDone`.
- The money, the items and the quest event wait in the Pending lists. `TellPendingPay` gives them once
  `FadeMinutes == 0 && !bFadingIn && JumpLeft <= 0 && !bShowHeld`.

A save made in the middle writes the held runs into the model's own flat map: `"j:<n>" = "<day> <act>"` and
`"x:<set>/<piece>"`. The load takes them back: the act's use is uncounted (today's count and the total) and the stamps are
removed. The Pending lists are not saved, so the loaded game has no pay, items or event from that run. A loaded game is
therefore one where the shift has not been worked: no pay, and the day's job is still on offer.

**What a held run means for the daily limit.** After a load from the middle, the job is free again that day, and only
once. A save after the minutes have passed has `RunsDone` behind it: the day is spent and the stamp is kept.

**Old saves.** No `UPROPERTY` was added. The new keys live in the existing `Saved` map (`"CityThings"`). A save written
before this change has no `j:` or `x:` keys, so the load takes nothing back. Money, stamps, counts and days load exactly as
written. An old save made mid-shift (with the old code's pay already in the purse) keeps that pay and that counted day.
Nothing is lost and nothing is doubled, because `PendingPay` was never saved.

## Cases

| # | Case | Before | Fix | Saved mid-act, then loaded | Old save | Checks |
|---|---|---|---|---|---|---|
| 1 | Small jobs' pay: `job_k1_papers`, `job_mk_boxes`, `job_px_watch`, `t4_round` (fade); `aoki_sew`, `px_lantern`, `street_rake` (jump); `job_lg_flags` (talk, jump) | `LyudCityThings.cpp` Run `Inv->Earn(O.Pay)` at E; the work-book stamp in the model at E (only its toast waited) | pay earned in `TellPendingPay`; use and stamps `HoldRun` | no pay in the purse, no stamp; the day's job still available (`Uncount`) | as written; an old mid-shift save keeps the pay it had | citysim "a job's pay waits for its shift", "saved mid-shift then loaded: the day's use is still there / its stamps are not had"; `check_reward_gates` rule 2 (an Earn of a Pay before a jump) |
| 2 | Free acts with minutes: 54 that give an item (kettles and samovars, the hall's bread and pies, school apples and kompot, the ship's galley and quiz...), about 180 that give a stamp, about 400 `do` targets of quests | items `Inv->Add`, stamps, `ULyudQuests::Notify(event)` at E, before the fade or jump | `bHoldTillDone` (price 0, minutes the run passes itself, no game, shop, open, screen, book, sleep or lift): items to `PendingGive`, stamps to `PendingStamps`, event to `PendingEvents`, `HoldRun(act)` | no item, no stamp, no quest credit; the use comes back | as written | citysim: 66 such daily acts run, saved mid, loaded, saved after, loaded |
| 3 | Cinema session held behind its newsreel (`cinema`, `cinema_week`, `cinema_reel`; free `san_film`) | the load gave back the ticket and the day's use (`SavedShowPaid`) but kept the `ticket_stub`, the `films/<film>` stamp and the `do cinema` credit (`cinema_night` done, `tq_reel`'s session ticked, `rassvet_reel`'s postcard) | `bHoldShow`: stamps and event pending until the session is no longer held (`!bShowHeld`: the feature began, or he left); `HoldRun(-1)` for a paid session (its use comes back by `SavedShowPaidAct`), `HoldRun(act)` for a free one; the stub removed by the load with the refund (`Model->Acts[LoadedShowPaidAct].Give`) | ticket money back, no stub, no film stamp, no quest credit; buying again gives all at the feature | an old save has no held session record of the model's; `SavedShowPaid` was already saved | `check_save_roundtrip` (`j:`, `x:` read and written); engine list |
| 4 | Free mini-game begun (a job's game, morning exercises, yard games), saved mid-play | `SavedGamePaidAct` only when nothing was played: the load had no game and the day's try spent (a lost day; the game pays only at its end) | `OnGameSaving`: a free game not over gives its try back too | the try comes back, nothing paid | as before (the field existed) | engine list |

Other shows that are not held (a TV, a telescope, a kiosk's diagram, a film with no newsreel) now tell their stamps and
event after the first share of their minutes, at most 0.6 s later. The model holds their stamps for that time.

## Looked at and left (allow-listed in `check_reward_gates.py` `JUMP_ALLOW`, or not of this kind)

- `ULyudCityThings::FinishGame`: a game's pay and stamps come at its end. The play itself, in real time, was the work.
  The minutes after it only bring the clock up to date (allow-listed).
- `ULyudCityThings::Tick`: the load's refunds (bed chooser, game not played, held session) are money given back, not a
  reward (allow-listed).
- Bought acts with minutes (paid teas, the rentals `pu_rental_boat` and `pu_rental_keys`, `san_voucher`, `san_extend`):
  the purchase is made at the till. A save keeps what was bought and the price spent. Nothing comes free, so these are not
  held (`O.Price <= 0` in the rule).
- Sleep: the paid bed's chooser and fade were already given back (`SavedSleepPaid`). No sleep act gives a stamp, an item
  or a quest `do` target (checked on `interiors.json`).
- A show stopped with E keeps its stamp. That is by design, and a save is no worse than stopping.
- Reading (`texts`): the library-diary stamp is for taking the book. The minutes pass page by page as he reads, with no
  jump of the clock.
- Book club: the stamp is for joining. The talk plays in real time, and `ClubMonths` is saved.
- Procedures (sanatorium): `EndProc` stamps at the scene's end, after its cut minutes. The act's remaining minutes after
  the scene are case 2.
- Rounds (`LyudRounds::Finish`), the funfair (fare back at save, stamp at the ride's end), the kitchen (dish at the end,
  pot back at save), the banya (refund on load), ship poker (stakes back at save), the beach hire's sunbath (after its
  time, `SunDay` saved), sailing and kite lessons (stamp at the end): these give after the work already.
- Not taken back by a load mid-act (they are not rewards): the page of lines turned (`LineOf`/`ReadDay`), a once line shown,
  the "did" target, the plot visited, and a free stay begun (`ship_bridge_tour`, no daily limit). No line with pay is a
  once line (checked).
- A counter that talks and sells (`TalkOffer` with a shop) and passes minutes is not held. None of them pays.

## Checks

- `tools/citysim/oncechecks.h` ("a reward is had once, for the work"), new:
  - free acts with minutes are held: 66, of which 8 are small jobs;
  - a job's pay waits for its shift;
  - saved mid-shift then loaded: the day's use is still there, and its stamps are not had;
  - saved after the shift: its stamps are had, and there is no second shift the same day;
  - a save with no held run (an old save's form) loads with its stamps and counts as written;
  - a held run of an act or set the data no longer has loads as nothing.
- `tools/check_reward_gates.py`, second rule "a reward before the work": a function that jumps the clock or fades to black
  and gives something before that jump must use `HoldRun`, or be in `JUMP_ALLOW` with a reason. An `Earn` of a `...Pay`
  before the jump is always a problem. Run on the old `LyudCityThings.cpp`, it flags `Run`'s `Inv->Earn(O.Pay)`.
- Runs: citysim 925 passed; firsthourssim 265 checks, 0 failed; longsim 182 checks, 0 failed; check_reward_gates 0
  problems (4 allowed); check_save_roundtrip 0/0; check_event_wiring 0/0; check_unity_names 0 duplicated (the 1 shadow,
  `LeafX`, was there before); interiors.py --check ok; quest_audit 0 errors (6 warnings, as before); silent_sounds_audit
  --strict ok.
- `run_all_suites --only` cinemasim, citysim, questsim, check_data, check_localization, silent_sounds, check_event_wiring,
  check_save_roundtrip, check_reward_gates, circlesim: all pass. `togethersim.data` and `.week` fail with
  "4 clashes"; they fail the same way without this change.

## Must be seen in the engine

1. **Newspaper kiosk K1, the papers job (`job_k1_papers`).** Press E. During the fade to black, press Esc and save. Load.
   - The purse is as it was before E, there is no work-book stamp, and E offers the job again.
   - Then do the shift fully. The money must appear only when the black lifts, with the seller's hand and the coins
     (round 12's look). It must not appear at E.
2. **A kettle (`put_kettle`, a flat's kitchen).** Press E. The tea goes into the bag about 0.6 s later, with its toast, and
   the kettle's sound plays at E as before. Save during that 0.6 s and load: no tea, and the kettle can be used again
   today.
3. **Lifeguard tower, the flags job (`job_lg_flags`, a talk counter).** Press E. The talk opens. After the 5 minutes'
   jump (under a second), the pay toast and the coins arrive while the talk is up.
4. **Rassvet cinema with the day's films present (`tools/films/fetch_films.py`).** Buy a session.
   - During the newsreel, save and load. The 30 roubles are back, there is no ticket stub, there is no new film stamp,
     and `cinema_night` is not done.
   - Buy again and stay. The stamp and the quest step come when the feature starts.
   - Leave during the newsreel instead. As before, the stub, stamp and step are kept, and the ticket is not refunded.
5. **A small job's mini-game, or the morning exercises.** Make one move, save, and load. The day's try is offered again,
   with no pay.
6. **Developer mode.** `lyud.City.Do <the job thing's id>` from across town. The pay must still arrive after the
   jump.
