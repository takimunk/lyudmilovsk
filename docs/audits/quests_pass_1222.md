# Quests pass, 22 December 2026: the hand-written quests

Branch `quests-polish-hand-1222` (from `perf-sound-1222`, 7976a30f). Data and words only: no new quest, mechanic or C++;
no voiced line touched (every changed or added key was checked against `audio/voice/<lang>/*.wav`). A second pass on the
generated quests runs on its own branch.

## Hand-written

**The split.** A quest is generated when its `quests.json` entry carries a `"from"` mark (`tools/city/interiors.py`: 164,
`tools/ship/cruise_talk.py`: 14) or when a generator writes its words (`tools/kites/town.py`: `kite_lesson`, `kite_poplar`,
`kite_eight`; `tools/lighthouse/strings_src.py`: `lighthouse_paraffin`). Every other entry is hand-written: 72 quests,
found by grepping every id through `tools/` (the only other hits are readers: checkers, the letters' and the paper's
mentions). The `fest_*` quests are hand-written too (no generator writes them; `check_festival_data.py` only reads them).

**Left out: the first hour** (another review): `awakening`, `birds`, `soda`, `explore`, the four `awakening` starts
(`waxwing`, `owner_supper`, `town_road`; `explore`), and `lab_duty` (begun on reaching the Academgorodok) with `lab_games`
(begun by it). **In scope: 63 quests.**

## How they were walked

For each quest, from the hint to the last line: what starts it; each stage's journal entry against the objective's
event, its map place (`ui_map.py` places, radius) and the person's day (`people.json` duties, the tq3 residents' hours as
their own notes give them); the giver's talk (`npc_dialogue.txt`) and the remarks (`quest_scenes.json`); the done line,
the reward; and who mentions it afterwards. The town paper prints any finished quest by its title (`paper.front.quest.*`,
`paper.brief.quest`): every quest has that, so it is not scored. The rumours and the barks have no quest condition (the
rumours go by game events, the barks by the person's life), so the aftermath that data can add is a remark (said once over
the speaker's head, text only, with a diary line `journal.heard.*`) or a giver's `done` line.

Scores 1-5. **Clarity**: does the journal say what, where and when. **Map**: the objective's place exists, sits where the
thing or the person is, and agrees with the text. **Ending**: a payoff line, a reward, a done entry that feels earned.
**Aftermath**: 1 nothing, 2 only the hero's own done entry, 3 the giver's after-line, 4 one other person remembers, 5 several.

## Scores (before → after)

| Quest | Clarity | Map | Ending | Aftermath | What changed |
|---|---|---|---|---|---|
| `waxwing_after` | 5 | 5 | 5 | 5 | |
| `evening_paper` | 4 | 4 | 5 | 5 | |
| `crow_gift` | 4 → 5 | 4 | 5 | 4 | "the square" → the Academgorodok's square, Yuki's hours |
| `fisherman_cheese` | 4 → 5 | 3 → 5 | 5 | 5 | Lange's bench hours; the hand-over marks the promenade |
| `window_feeder` | 4 → 5 | 5 | 5 | 5 | the Academgorodok's square, Dasha's hours |
| `magpie_key` | 5 | 4 | 5 | 4 | |
| `painter_views` | 4 → 5 | 5 | 5 | 5 | the Academgorodok's square, Aya's hours (ask, tell) |
| `first_catch` | 3 → 5 | 3 → 5 | 5 | 4 | "ashore" → his bench and hours; Lange's talks mark the promenade, the catch the pier |
| `maru_walk` | 5 | 5 | 3 | 2 → 4 | Sonya's remark |
| `sparrow_hello` | 5 | 5 | 5 | 5 | |
| `soda_science` | 5 | 5 | 5 | 5 | |
| `hot_corn` | 3 → 5 | 3 → 5 | 5 | 5 | Ivan's yard bench 15-17:30; the hand-over marks the Academgorodok |
| `lab_lunch` | 5 | 5 | 5 | 5 | |
| `night_signal` | 5 | 5 | 5 | 5 | |
| `tent_neighbours` | 5 | 5 | 5 | 5 | |
| `overdue_journal` | 5 | 5 | 5 | 5 | |
| `autumn_count` | 5 | 5 | 5 | 4 | |
| `fest_sea_festival` | 2 → 5 | 2 → 4 | 3 | 4 | venues and hours; the fireworks mark the pier |
| `fest_lantern_night` | 3 → 5 | 2 → 3 | 3 | 4 | the beach below the promenade, 19-20:30, 30 roubles |
| `fest_maslenitsa` | 3 → 5 | 2 → 3 | 3 | 4 | the fair 11-16, the bonfire place at 16, six paces |
| `fest_midsummer` | 2 → 5 | 2 → 3 | 3 | 4 | "the east terrace" → the lookout on the top terrace's east edge, 3:30 |
| `fest_new_year` | 2 → 5 | 2 → 4 | 3 | 4 | the tree at 22, fireworks at 23:48 (pier) |
| `fest_perseids` | 2 → 5 | 2 → 3 | 3 | 2 → 4 | from 22:30, the north-east; Tyoma's remark |
| `fest_lunar_new_year` | 3 → 5 | 2 → 5 | 3 | 4 | drums 17, firecrackers at midnight (square) |
| `fest_holi` | 2 → 5 | 2 → 3 | 3 | 4 | "the park" → the Seaside Park by the fair square, 11-14 |
| `fest_tanabata` | 3 → 5 | 2 → 5 | 3 | 4 | the bamboo on the promenade 16-21:30 |
| `fest_toro_nagashi` | 3 → 5 | 2 → 3 | 3 | 4 | 19:30-22, 20 roubles |
| `fest_mid_autumn` | 3 → 5 | 2 → 5 | 3 | 4 | the moon from 20:30 (promenade) |
| `fest_sun_day` | 3 → 5 | 2 → 4 | 3 | 2 → 4 | hours; square, promenade; the owner's remark |
| `fest_city_day` | 3 → 5 | 2 → 5 | 3 | 2 → 4 | parade 16 (promenade), fireworks 21:36 (pier); Nina's remark |
| `fest_sail_opening` | 3 → 5 | 2 → 4 | 3 | 2 → 4 | flag 10, parade 11 (pier), tea 15:30; Lange's remark |
| `fest_sail_closing` | 3 → 5 | 2 → 3 | 3 | 2 → 4 | boats 15:30, flag 16:30, bonfire till 20:30; Lange's remark |
| `nh_science_day` | 3 → 5 | 2 → 3 | 4 | 2 → 4 | the fair square from 11, the lottery table, the coffee kiosk, till 19; Galina's remark |
| `nh_old_new_year` | 3 → 5 | 2 → 4 | 4 | 2 → 4 | carols 16:30 and midnight (square), the dumpling bar 17-21; the owner's remark |
| `nh_neptune_day` | 3 → 5 | 2 → 4 | 4 | 2 → 4 | tower 1, the rental, the buoy (promenade), the boats (pier); Timur's remark |
| `tq_saturn` | 5 | 5 | 5 | 5 | |
| `tq_reel` | 5 | 5 | 5 | 5 | |
| `tq_request` | 5 | 5 | 5 | 5 | |
| `tq_round` | 5 | 5 | 5 | 5 | |
| `tq_quote` | 5 | 5 | 5 | 5 | |
| `tq_square` | 5 | 5 | 5 | 3 → 4 | Vera's remark |
| `tq_card` | 5 | 5 | 5 | 3 → 4 | the owner's remark |
| `tq_lullaby` | 5 | 5 | 5 | 5 | |
| `tq_water` | 5 | 5 | 5 | 4 | |
| `tq_log` | 5 | 5 | 5 | 3 → 4 | Ivan's remark |
| `tq2_whiteear` | 5 | 5 | 5 | 3 → 4 | Nao's remark |
| `tq2_jam` | 5 | 5 | 5 | 3 → 4 | Yamada's remark |
| `tq2_plant` | 5 | 5 | 5 | 3 → 4 | Olya's remark |
| `tq2_ukha` | 4 → 5 | 3 → 5 | 5 | 3 → 4 | "on the pier" → the promenade bench by the pier; marker; Aslan's remark |
| `tq2_fortune` | 5 | 5 | 5 | 3 → 4 | Stas's remark |
| `tq2_chess` | 5 | 5 | 5 | 4 | |
| `tq2_science` | 5 | 5 | 5 | 3 → 4 | Vika's remark |
| `tq3_whistle` | 5 | 4 | 5 | 3 → 4 | Nour's remark |
| `tq3_milk` | 5 | 4 | 5 | 3 → 4 | Tyler's remark |
| `tq3_pension` | 5 | 3 | 5 | 3 → 4 | Maarja's remark |
| `tq3_flag` | 5 | 4 | 5 | 4 → 5 | Le's remark |
| `tq3_clock` | 5 | 3 | 5 | 3 → 4 | Alejandro's remark |
| `tq3_referee` | 5 | 3 | 5 | 4 → 5 | Aino's remark |
| `tq3_number` | 5 | 3 | 5 | 3 → 4 | Lyudmila's remark |
| `aya_coast` | 5 | 5 | 5 | 3 → 4 | Sorokin's remark |
| `sorokin_falcon` | 5 | 5 | 5 | 3 → 4 | Dasha's remark |
| `lange_mouth` | 5 | 4 → 5 | 5 | 3 → 4 | the tell marks the promenade (his bench); Ivan's remark |
| `yellow_arrow` | 5 | 3 | 4 | 2 → 4 | Nao's remark |

Scores of 1-2 before: 33 (the festivals' clarity, map and aftermath, `maru_walk`'s and `yellow_arrow`'s aftermath); after: 0.
Scores of 3 before: 57; after: 29 (the festivals' endings, which have no giver and no reward, the beach and bonfire
venues, which have no map place, the tq3 residents' `town` markers, `maru_walk`'s ending, `yellow_arrow`'s marker).
Averages over the 63: clarity 4.2 → 5.0, map 3.7 → 4.4, ending 4.4, aftermath 3.7 → 4.3.

## What changed

1. **The festival quests** (15 `fest_*`, 3 `nh_*`): each journal entry names the venues and the hours from
   `festivals.json`'s programmes (the fair square, Sun Square, the end of the pier, the beach below the promenade, the
   bonfire place, the Seaside Park, the top terrace's lookout, the dumpling bar, lifeguard tower 1); the objectives carry the
   hour; 16 objectives got a map place where the venue is one (`square`, `pier`, `promenade`). The festival `beach` is the
   town's beach (S-BEACH, 167, 1000), not the map's `beach` by the club, so the beach and bonfire objectives stay unmarked.
2. **Lange's bench.** He mends nets on S-BENCH-P12 (100.8, 867.9): the promenade by the pier's root, 45 m from the
   `promenade` place's middle (radius 40); the `pier` marker is 128 m away. `tq2_ukha` and `lange_mouth` hand-overs, `first_catch` and
   `fisherman_cheese` talks now mark the promenade and give his 12:30-17; the first catch marks the pier (its "end of the pier").
3. **Ivan Korneev** (`hot_corn`): the yard bench 15-17:30, marked.
4. **The Academgorodok's square** (`crow_gift`, `window_feeder`, `painter_views`): "the square" read as Sun Square, the
   map's `square`; now named, with the giver's bench hours.
5. **29 remarks** with diary lines at the `done` stage (8 festivals, 21 quests), each by somebody already used as a remark
   person at the hours the note gives; text only, unvoiced like the remarks of `tq*`, `aya_coast` and the coast quests.

Checks after every batch: `tools/questsim/run.sh` (17 ok), `check_quest_talk.py` (0 problems), `quest_talk_reach.py`
(0 never said, 0 orphans, 0 remarks on stages that never come), `city/quest_audit.py` (0 errors, the 6 known warnings),
`check_localization.py` (the 11 known icon problems), `check_data.py` (the 1 known icon problem),
`festivalsim/check_festival_data.py` (30 ok), `ui_text_fit.py` (0 may not fit).

## For the first-hour review

- `explore`: none of its four objectives has a `place`, though all four (`beach`, `cable_lower`, `academ`, `promenade`)
  are map places: the first open-ended walk shows no marker.
- `awakening`: `go_out` (club_door) and `reach_cable` (cable_upper) have no `place`; the first two outdoor steps show no marker.
- `maru_walk` can begin in the first hour (Maru sniffs the hand at the club door): it has no reward and nobody talks about
  it; this pass added only a done remark by Sonya (in the club, later), nothing on its stages.
- Not checked here: `waxwing`'s first stages and `owner_supper`'s hours (Aslan Tue-Sun 10-20 matches `people.json`
  if day 0 is Monday).

## Open items

- `yellow_arrow`: the Beach halt is at (182, -60) (`railway.json` stops), 136 m from the map's `beach` marker; no map place
  is nearer. A `beach_halt` place in `tools/ui_map.py` would fix the marker (a map change, left out).
- The tq3 residents' objectives are marked `town` (260 m): their benches and rounds have no map place.
- Festival endings have no reward and no giver; the paper's generic quest story is their only voice besides the remarks.
- `sail_opening.tea` and the Maslenitsa/Midsummer/closing bonfires: the venue is the town beach or the bonfire place, which
  have no map place of their own.

## What to check in the engine

- The new markers: `pier` for the fireworks (watch is counted within 400 m), `square`, `promenade`; and that a festival
  quest's marker shows while the phase has not begun.
- That the 29 remarks fire after `done` (the hero must first be out of reach; one voice at a time) and their diary lines
  appear in J; residents' remarks (`t_*`) at their hours.
- Lange is found on S-BENCH-P12 when the promenade marker shows; that the promenade's 40 m circle reads as "here" for a
  bench 45 m from its middle.
- Japanese line lengths in the speech bubbles (the longest new ones are the festival entries, 120-150 characters, in the
  journal).
