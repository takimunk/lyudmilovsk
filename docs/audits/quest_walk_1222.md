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

(filled in as the checks land; see below)

## Checks and how to run

    python3 tools/check_quest_walk.py          # all checks; exit code = failed checks
    python3 tools/check_quest_walk.py -v       # with the outcome counts and the flat list
    tools/run_all_suites.sh --only check_quest_walk

## Must be seen in the engine

(filled in at the end)
