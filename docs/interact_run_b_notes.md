# run_b: what the list format cannot check yet (for the driver's owner)

`unreal/Lyudmilovsk/Content/Dev/interact_run/run_b.json` turns the Mac lists of PRs #298, #302, #311 and #327 into one
run (docs/interact_run.md). It uses only the format's fields and check kinds. Where an item needs something the format
does not have, the item checks what it can, and this file says what is missing. Some items are `skip` until the gap is
closed. No C++ was written for this. Every proposal below is a suggestion for `Private/Dev/LyudInteractRun.cpp`.

The run starts on the new game's day (Tue 2026-10-20). It goes Tue, then Wed, then Thu (`weekday` only moves on), and
ends with the motor ship, which is far away. Inside a day the items are grouped by place: the south (diary), the
library, the clinic, the Serpentine, the store, the sailing school, the beach, the pier, the promenade's south units,
Holm's house, the Rassvet, the store again, Club 3, the promenade board, the fair lane, Kiosk 6, the Academgorodok
houses and the commune. `time` sometimes goes back within a day: `SetClock` keeps the date.

Estimate (the doc's rule: settle + steps + timeout, plus 45 s for the one `save`): 15.3 min worst case. A realistic
estimate (settle + steps or wait + about 1.5 s) is about 9.5 min. Five items reload the level (4 inside their act, plus
`beach_castle_save`). These reloads are the run's main cost.

## 1. A `log` check (regex over the log lines since the act)

This is the biggest gap. The game already logs most of what the Mac lists ask to look at:

- `CityThings: do <thing> (<kind>, act <act>) -> <verdict> line=<line key> minutes=.. price=.. ...`. The verdict is
  `ok`, `closed`, `no_money`, `needs_item`, `no_staff`, `daily_done`, `taken`, `next` or `pay`. The `line=` part is
  the line key that was shown.
- `CityThings: stamp <set/piece> (n of m needed)`.
- `CityThings: game over on <thing>: <result> a:b line=<key>`.
- `LyudQuests: <quest> skips ahead to stage <n> on ...` and `LyudQuests: event ...`.

Suggested check: `{"kind": "log", "match": "<regex>"}`, with `"not": true` also possible. With it, these items could
check what they now leave to the screenshot:

| item | would check |
|---|---|
| `library_rules_board` | `line=city\.look\.librules\.` |
| `rentals_rules_board`, `beer_bar_rules_board` | `line=city\.look\.rules\.[1-5]` and not `librules` |
| `rcb_socks_box` | `line=city\.rcb\.lost_box\.3` |
| `rcb_mitten_pair` | `line=city\.rcb\.slip\.pair`; `rcb_mitten_slip_first`: not `slip\.pair` |
| `sail_brave_whistle` | `line=city\.sail\.desk\.whistle` |
| `px_tea_cat` | `line=city\.px\.cat\.tea` |
| `photo_strip_reward` | `line=city\.do\.photo_booth\.strip` |
| `store_umbrella_mic` | `line=city\.ps\.mic\.d10` |
| `t3_tomato_door` | `line=city\.t3\.d304\.tomato` |
| `capsule_qsl_in_order` | `line=city\.cap3\.qsl\.pinned`; `capsule_qsl_wall_first`: not `pinned` |
| `pemberton_bosun_*` | `line=city\.sp\.p\.bosun\.fed` only in the second item |
| `k1_papers_full_shift` | `-> ok` (the job was offered again after the load), not `daily_done` |
| `kettle_tea_after` | `-> ok` after the load (the day's use came back) |
| `library_guide_desk`, `bread_store_evening` | `-> ok .* shop=library_desk`, `shop=store_grocery` |
| `pev_stamp_before_poster` | the start, then the band stage settled in the same second |

## 2. A save and a load inside the act (#302 is about this)

`save: true` saves only after the checks pass. #302 asks for a save at a set moment instead: during the fade to black
(K1 papers), in the 0.6 s before the tea (the kettle), during the newsreel (the Rassvet), and after one move of a
mini-game (the cafe's scoops). These four items use act steps `{"cmd": "lyud.Save InteractRunB"}` and
`{"cmd": "lyud.Load 0"}`, then `{"wait": 30}`, and `not` checks: the pay, the stamp, the tea and the stub must never
arrive. The next item uses the same thing again, which proves the day's use came back.

The driver's owner needs to:

- **Confirm a load started by a `cmd` step is survived.** The item should keep waiting, with the hero, the subsystems
  and the money/item baselines found again after the reload. If not, add act steps `{"save": true}` and
  `{"load": true}` that do what the `save` field does, but at that point of the act.
- **Add "equals the count before the act, after the load".** For example `{"kind": "item", "id": "tea", "delta": 0,
  "after_load": true}`: checked only once the load is over. Without it, a `delta: 0` is met at once, so only `not`
  checks can be used.
- **The kettle race.** `kettle_save_before_tea` saves 0.15 s after E and loads at once. If the reload starts more than
  about 0.6 s after E, the tea arrives in the live game before the load, which is correct, and the `not` check fails
  falsely. A synchronous load step, or the `after_load` check above, fixes this.
- **The reload budget.** The doc says 30–60 s per reload. These items wait 30 s (timeout 34). Raise `wait` if the Mac
  needs longer.
- **The Rassvet needs the day's films** (`tools/films/fetch_films.py`). Without them there is no newsreel, and
  `rassvet_newsreel_save_load` saves during whatever the session shows instead.

## 3. Prompt text, toasts and "fits on one line"

- **The prompt's text.** `no_feed_line_*` (#327) wants `ui.tame.nofeed` on the prompt line, not cut off, in ru/en/ja.
  The `prompt` check knows only its owner. Suggestion: a `prompt` field `key` (the string key shown) and `fits: true`
  (the text's desired width is within the prompt box). Today these items are screenshots only (`checks: []`), one per
  language. The same applies to `bread_tracker_*` (the HUD tracker's objective on one line) and the feed bag's
  description in the inventory box (not in the list: selecting an item in Tab has no step).
- **A `toast` check** (`key`, `count`) for:
  - `book_club_unread`: `reading.club.unread` exactly once per session.
  - `book_club_join_prompt`: no second toast.
  - `lg_flags_pay_in_talk`: the pay toast while the talk is up.
  - every quest's done toast.

  `ULyudGameScreen::Toast` would need to keep the last few keys, the way `LyudSoundLog` keeps the last sounds. Today
  the book club checks `lyud.Reading report` ("sits now 1") and takes the screenshot 2.5 s in.
- **A prompt check after the act.** `phase` knows only `before`. `book_club_join_prompt` runs `reading.finish_month`
  in its setup so that the default `before` phase can see the join prompt.

## 4. People, talk topics, remarks

- **No check places a person.** #327 asks for Lev Zotov on `academ_bench_1` at 17:30, and Akosua on the entrance bench
  by day. `lyud.People.Who <key>` logs character and manner, not place. Suggestion: `{"kind": "person", "key":
  "zotov_lev", "near": "academ_bench_1", "radius": 300}`. The item `lev_on_bench` is `skip`.
- **No command asks a townsperson a topic.** `lyud.Barks.Say` takes a line key or a `rest_*` moment, not the `tc_town`
  moment. And no check reads which line was said. The item `whats_worth_seeing` (#327: three in five answers are
  `town.tc_town_autumn.1..7` in October) is `skip`. Suggestion: `lyud.Barks.Say` should also accept `tc_*` moments,
  plus a `log` check (1) on the `TownTalk:` line, given the key of the line said is logged.
- **#311's "remarks on done"** are not in the list for the same reasons: they are a walk past or a talk, and the check
  is the line that is said. These are Nao after `awakening`, Tyoma, Vera, Stas, Timur, the owner's one-time lines, and
  Artūrs and Klaus.

## 5. A new game between save and load

#298 j#4 (the rowing boat) and j#5 (the sand castle) are about a save loaded after another game was played: the old
game's state must not leak in. There is no new-game console command.

- `beach_castle_save` checks only the castle's own round trip (`save: true`, `lyud.Beach.Info` "castle 1 work 4").
- `rowing_boat_after_load` is `skip`. It also needs the boat moved off its mooring: `lyud.Fish.Boat` knows only
  `board`, `leave` and `home`.

Suggestion: a dev action `game.new` (the menu's new game, no intro), and `lyud.Fish.Boat at <x> <y>`.

## 6. The mesh that crosses hands

#298 k#1 and k#3: the key from Kiosk 6 must be the corvids' key mesh, a friend's coin its own mesh, and binoculars a
grey ball, never the apple's red ball. The `hand` check names the owner only. Suggestion: a `hand` field `mesh` (a name
part of the static mesh on the hand's held or offered component), with `not` for `SM_Apple`. `kiosk6_keycut` checks the
hand, the 6 roubles and `find_key` +1, and takes its picture at the moment of the hand (`shot: "hand"`).
`friend_gift_coin` is `skip`: no command opens a friend's gift chooser.

## 7. Giving to a person

`ship_key` (#298 k#2): the key goes from the hero's hand into Senya's. The quest's dev block boards the cruise and goes
to Senya. The hand-over is a talk choice, and the check would be on the NPC's hand. The item is `skip` until there is
a talk-choice step (pick a topic or a gift by key) and an NPC hand check.

## 8. "Nothing keeps playing afterwards"

#298 i#1–5 ask that a creak, a click, a pour or a motor plays once and that no loop is left running. The `sound` check
sees what played. These items use `"not": true` on the old loop's pool (`ship_creak`, `sail_stopwatch`, `sail_hose`,
`vending_hum`, `projector_whirr`, `cat_purr`, `radio_static`) as a stand-in. A real check would be "no looping audio
component started since the act is still playing at `wait`". `LyudSoundLog` could flag loops, or `lyud.Run.Sounds`
could list live loops. The room tones are checked with `state` on `lyud.City.Tone`: `clock_room` at Kiosk 6, and
`lighthouse_room` then `lighthouse_storm` in rain in the keeper's room.

## 9. Timing inside an item

#302: "the money must appear only when the black lifts, not at E", and "the tea about 0.6 s after E". A met check
stays met, and nothing says how early is too early. Suggestion: a check field `not_before` (seconds after the act), or
`after_fade: true`. Today `k1_papers_full_shift` and `kettle_tea_after` check that it came. The "not at E" part is
covered only by the save-in-the-fade item's `not` check, which would catch pay given at E.

## 10. The diary

`diary_places`, `bosun_flat_no_fair` and `falling_stars_diary` read `lyud.DayLog.Report` through `state` and match the
English text of `diary.day.<topic>.plain.*` (the run sets `lyud.Language en`). This breaks if the lines are reworded.
Suggestion: a `daylog` check with a topic id that reads the day's topics, not the text. The day keeps at most 4 topics
(`max_topics` in daylog.json). So the diary items come first in their day (Tue, Wed), before the run's other acts add
topics. The keeper's acts also add `lighthouse`, which is why the pier comes after `diary_places`.

## 11. Smaller things

- `lyud.City.Do` is the console path (`Run(Thing, true)`). There is no hand touch and no greeting, and it skips "sit
  down first". The list uses it only where the real E would first need a seat (the Rassvet's seats), or for the second
  thing of a two-step item. Those items do not check the hand for that step.
- Items with `checks: []` (`route_map_fade` and the language shots) pass on their picture alone.
  - `route_map_fade` would need a widget-opacity check: the diagram's `FPainter` tint in the middle of the panel's
    0.2 s fade. Today it is a shot at 0.1 s.
- There is no `Dev.Time HH:MM` console line. The items rely on the driver's `time` field (`SetClock`, the same date).
- `reading.club_now` jumps a week ahead if it is pressed after Thursday 18:40. Only `book_club_unread` runs it.
- Not in the list, but could be added later:
  - `nh_science_day`'s load at 1/3 (quest_walk #3): a festival day and a save. `check_quest_walk` covers it offline.
  - The `rs_*` icons (they wait for the Mac's import).
  - `home_okafor_dx`, `t3_bowl`, `t3_fifth`, `prom_*`, `unit_herring`, `sail_lost_mark`, and the `wfair_weekend`
    journal entries (#311's p–z table): each is the same shape as `px_tea_cat` and costs about 10 s.
