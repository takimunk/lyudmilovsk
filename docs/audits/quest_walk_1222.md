# Walking every quest as a player (round 15, the automatic side) — 2026-12-23

Branch `interact-1222-r15l` (from `interact-1222-r14`). All 254 quests of `Content/UI/quests.json`, walked in the offline
copy of `ULyudQuests` (`tools/questsim/engine.py`) by a new check, `tools/check_quest_walk.py`, wired into
`tools/run_all_suites.sh` (row `check_quest_walk`). The quests' own content belongs tonight to M (ids a..o) and N (ids
p..z): this doc lists what they should pick up; nothing of theirs was edited here.

## Method

The quest engine's rules, read from `Private/UI/LyudQuests.cpp` (and mirrored rule by rule in `engine.py`, which
`questsim.py` already proves against planted cases):

* An event goes to the quests that are **active** when it is handled (`HandleEvent`: the `Live` set). A quest that is not
  taken yet **does not hear** it: a step done before the quest is taken is forgotten and must be done again. Only
  `BeginStage` reads the world when a stage begins: `have` (the pocket), `reach` (standing there), `wear` (worn).
* A step of a **later** stage done early: the stages before it count as done (**skip-ahead**), except on a `talk`, a side
  quest's conversation stage (`talk`/`bring`), a `no_skip` stage, or an event the current or an earlier stage waits for too
  (`WaitedForBefore`). Then the event is ignored and the player does the step again when its stage comes.
* A **save** keeps each quest's state, stage and counts (`FLyudQuestProgress`), the journal, the flags and the tracked
  quest; the queue and the places the hero stands in are not saved, and `OnAfterLoad` clears `Inside`, keeps each active
  quest on a real stage with one count per objective, begins quests a finished stage's reward owes, and the auto-start ones.
* Every **ending** shows the generic "quest done" toast (`ULyudGameScreen::OnNews` Done) and writes `quest.<id>.done` in
  the journal. An ending is *flat* when nothing else answers it: no reward on the last stage, no line of the person the last
  step is with, no later line (`done:` variants, `quest.<id>.done` talks, residents' `line.<key>.<quest>.done`, a town topic
  or line on `<quest>.done`), no letter, no remark, no stamp, no friend's reaction, no code that reacts.

## Flat endings

The quests whose ending has nothing of its own (`python3 tools/check_quest_walk.py -v`). Each is in
`tools/check_quest_walk_allow.json` for tonight: **whoever gives one its moment deletes its line there** (a stale line fails
the check). Source = where the quest is written (edit the source; generated ones: rerun `tools/city/interiors.py`).

| quest | owner | source | how it ends now | what is there to build on |
|---|---|---|---|---|
| awakening | M | Content/UI/quests.json (hand) | reach `cable_upper`; the reward starts explore, waxwing, owner_supper, town_road (four "new quest" toasts) | the first quest of the game: a diary line or the cable-car attendant's word on arrival would close the first hour |
| fest_city_day | M | Content/UI/quests.json (hand) | festival_visit `city_day.parade` + festival_watch `city_day.fireworks` | other fest_* quests end with a reward (a souvenir, rubles) |
| fest_perseids | M | Content/UI/quests.json (hand) | festival_watch `perseids.meteors` | as above; a diary line on the night of stars |
| fest_sail_closing | M | Content/UI/quests.json (hand) | festival_visit `sail_closing.boats` + festival_watch `sail_closing.bonfire` | as above |
| fest_sail_opening | M | Content/UI/quests.json (hand) | festival_visit `sail_opening.parade` + `sail_opening.tea` | as above |
| fest_sun_day | M | Content/UI/quests.json (hand) | festival_visit `sun_day.zenith`, `sun_day.sunset`, festival_watch `sun_day.kites` | as above |
| maru_walk | M | Content/UI/quests.json (hand) | animal_home `Maru` (the dog's own "sent home" toast is everyday) | the owner by the club door; a diary line; a stamp |
| mineral_water | M | tools/city/content/quests.json | use `water` (after do `pump_room` at the sanatorium) | the pump-room attendant's line; a resident at the sanatorium |
| photo_strip | N | tools/city/content/quests.json | do `photo_booth` (its everyday lines `city.do.photo_booth.*`) | a strip as an item reward (photo prints exist) |
| school_lesson | N | tools/city/content/quests.json | do `blackboard` (its everyday lines) | the teacher's line; a stamp of the school |
| ship_sharp | N | tools/ship/cruise_talk.py | card_sharp_caught `ship_albert` (the poker table's own scene); starts ship_sharp_word, ship_sharp_report | the next two quests carry it; Givi's word |

Counts over all 254 (one quest may have several): reward on the last stage 227, the last step's person speaks 89, a later
line 69, a remark 35, next quest 27, an act that gives 22, a letter 13, a friend 10, a stamp 5, code 2.

## Findings by kind

Numbers from `python3 tools/check_quest_walk.py -v` on this branch (254 quests, 863 objectives).

| kind | met | outcome | fix |
|---|---|---|---|
| a step whose event is told **once**, done before its stage began (a stamp: `AnnounceStamps` tells only a new one) | 13 steps: pev_summer_evening (band, lighthouse), wfair_weekend (chain ride, lights), nh_science_day / nh_old_new_year / nh_neptune_day (3 stamps each) | **stuck for ever** on the base (the check, run on `interact-1222-r14`, lists all 13) | `ULyudQuests::BeginStage` counts a `stamp` objective already in the collection (`ULyudCityThings::HasStamp`), as it does `have`/`reach`/`wear`: Private/UI/LyudQuests.cpp BeginStage, 9 lines + 1 include |
| a step done before the quest is taken | 863 (each objective once) | 86 take the quest themselves (start_on), 149 are counted when the stage begins (have, reach, wear, stamp, bring's item), 628 are forgotten and done again: by design (an inactive quest hears nothing) | none (the once-only kind above was the dead end) |
| a step of a later stage done while an earlier stage is on | 748 cases | 507 counted by skip-ahead, 241 ignored (a talk, a side quest's conversation, `no_skip`, an event an earlier stage waits for too) and done again when their stage comes; none stuck | none |
| a save and a load after every step | 842 loads | the same stage and counts come back and every quest finishes the same stages, rewards and rubles (the hero loading inside a place is reported there again) | none; the check also pins the SaveGame fields and the four `OnAfterLoad` fix-ups the copy mirrors |
| the offline copy itself | `engine.py` | BeginStage's `wear` pre-count (in the C++ since round 10) was not in the copy | `engine.py` mirrors it (rule `begin_wear`) and the stamp one (`begin_stamp`), with an engine test in questsim |
| an objective's map marker | 228 markers | every one is a map place; every reach is marked at its own target; 58 stage jumps land inside their marker; 43 talks' people have a duty inside the marker | 6 allowed (below) |
| a festival's day missed | 47 festival steps | every festival named comes back by its rule (date, nth weekday, weekly, Easter, moons, a trigger): a missed day waits a year, it does not dead-end | none |
| an ending with nothing of its own | 11 of 254 | see "Flat endings" | for M and N tonight |

### Hints for the owners (allowed in `tools/check_quest_walk_allow.json`, M's to decide)

* **kite_lesson** (launch, climb, land) and **kite_eight** (fly): the marker is map.json `beach` (118.5, 60), the valley
  beach by the rail halt, while the stage's dev jump `kite_beach` (150, 600) and the lesson as written are on the town
  beach (people_places `beach_0..12`, y 486..1206), 430-520 m north. A kite flies anywhere, so nothing is stuck, but the
  map sends the player to the other beach. Either a map place for the town beach, or the dev jump moved. (M)
* kite_poplar.rescue (the poplar 50 m up from the square's centre) and yellow_arrow.catch (the halt 120 m south of the
  `beach` marker): the nearest map place; allowed as right enough.
* Not judged: markers on regions (club, valley, sea, town, the land), the promenade (a strip whose circle only marks it),
  stages that begin a walk (reach, animal_walk_reach: the jump lands at the start) or mark several places; 31 talks whose
  person has no duty spot in the data (residents who are free all day, the club's people, the ship's people).

No one-line data corrections were found for M or N beyond the kite marker choice above.

## Checks and how to run

    python3 tools/check_quest_walk.py          # all checks; exit code = failed checks
    python3 tools/check_quest_walk.py -v       # with the outcome counts and the flat list
    python3 tools/check_quest_walk.py <tree>   # another checkout or exported tree (its LyudQuests.cpp rules are used)
    tools/run_all_suites.sh --only check_quest_walk

The checks (each prints its counts under it):

* **endings** - every quest ends with a response of its own (see Method); a flat one fails unless allowed.
* **before** - every objective done before its quest is taken, then the quest played to the end; an event told once is
  not told again. Fails on a quest left stuck.
* **order** - every objective of a later stage done while each earlier stage is on, then played to the end. Fails on a
  quest left stuck.
* **saveload** - a save after every step of every quest, a load into a fresh session (`engine.Sim.load` = OnAfterLoad), the
  hero standing where he saved; the same stage and counts, the same finished stages, the same rubles. Also fails when
  `FLyudQuestProgress`'s saved fields or OnAfterLoad's fix-ups change without the copy.
* **hints** - markers are map places; a reach is marked at its target; a stage's dev jump lands inside its marker; a person
  to be talked to has a duty inside it (a mismatch there is printed, not failed: a duty is not all of a person's day).
* **windows** - a festival step names a festival whose calendar rule comes back.
* **self-test** - with BeginStage's stamp pre-count switched off in the copy, "before" must find stuck quests.
* **allow-list** - `tools/check_quest_walk_allow.json`, one reason per line; a stale line fails.

The once-only events are the ones verified in the source (`ONCE` in the script: stamp, stamp_set, collection). The others
were read as repeatable: bird_tamed (an old friend fed again is told again, BirdBook NoteTamed), animal_friend/_walk/_home
(told on every such moment), yellow_arrow (each run), card_sharp_caught (only while a quest stands on `watch_hands`,
LyudShipPoker SharpWanted), festival_* (each year), the city's do/visit/ask/read (each time).

Suites run on this branch: questsim (17 ok), check_quest_walk (8 ok), check_data (0 problems), check_localization (0
problems), check_event_wiring (0 errors), quest_audit (0 errors), check_quest_talk (0 problems), check_unity_names (0
duplicated names; the one shadow it notes, LeafX in LyudTrain/ForestFloor, is older than this branch).

## Must be seen in the engine

1. **A stamp got before its quest** (the BeginStage change). New game; F7 -> developer mode: give the band's stamp
   first (`lyud.City.Collections stamp pev_evening/band`, or watch the promenade band on a summer evening) without reading the summer
   evening poster; then read the poster on the promenade board (`lyud.City.Do P-PROM-BOARD/pev_poster`). Expected: the quest starts and its first stage (band) is done
   at once (the stage toast, the next step "lighthouse" shown), instead of waiting for a band stamp that never comes again.
   The same for the weekend fair: ride the chain carousel (stamp `wfair_rides/chain`) before taking the fair's poster.
   The log line `LyudQuests: event settle` follows the start.
2. **Nothing else changes for a quest taken first**: take the summer evening's poster, then get the band's stamp: the
   stage finishes on the stamp event as before (one toast, not two).
3. **A load at the start of a festival day's stamp quest** (nh_science_day, first Saturday of December): load a save made
   after one stamp of the three; the quest shows 1/3 and goes on with the other two.
