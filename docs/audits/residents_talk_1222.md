# Residents' talk, 1222: barks and town small talk

Scope: lines spoken over heads (tools/barks/lines → Content/Dialogue/town_barks.txt,
Localization/barks/strings_{ru,en,ja}.json) and the town small talk on the E page
(18_townchat greetings, goodbyes, weather turns). Benches, friends, counters, the
restaurant, street vendors and grandmothers were left to the parallel pass (talk-b).
Text only: no C++ and no behaviour data. Only conditions the bark format already
had were used. No bark or town-talk line is voiced, so no recorded line changed.

## How it was measured

`tools/talkrepeat/run.sh [month] [lang]` builds a headless listener from the game's
own TownBarks/TownTalk/PeopleManners/Friends code (same build as barksim). It runs:

- 7 game days from Monday 04:00, with 1 s steps at the game's real-time scale.
- Two outings a day for the hero, 32.5 h out in all. The route takes in the club,
  square, market, promenade, beach, a bench, the cafe, the fair and the park.
- A weather script per day for the season, Saturday's weekend market and one deed a
  day for rumours from Tuesday.

It counts what the hero can hear (within 14 m), how soon a line comes back,
the generic share, temper and job coverage, and the condition values nobody heard.
It is deterministic and needs `LYUD_ANIMALS_DIR` when the walk grid is an LFS
pointer (run.sh builds it). `TALK_LOG=file` writes every line heard.

## Before → after (October / January / July weeks)

| | before | after |
|---|---|---|
| lines heard a day | 269 / 241 / 277 | 282 / 254 / 284 |
| distinct lines heard in the week | 528 / 471 / 513 | 743 / 656 / 675 |
| share of what is heard that is a repeat | 72 / 72 / 74 % | 62 / 63 / 66 % |
| median game minutes before a line comes back | 1058 / 1066 / 994 | 1390 / 1378 / 1241 |
| same day: median minutes | 66 / 88 / 55 | 75 / 91 / 61 |
| repeats within 60 min | 266 / 173 / 353 | 175 / 112 / 263 |
| repeats within 30 min | 32 / 12 / 110 | 24 / 7 / 75 |
| shortest gap (min) | 2.0 / 5.2 / 0.4 | 15.3 / 24.4 / 14.8 |
| generic (nothing about the moment, him, the speaker or where) | 2 / 3 / 3 % | 2 / 2 / 2 % |
| lines that notice the moment (weather, hour, season) | 36 / 33 / 39 % | 42 / 51 / 49 % |
| most-heard single line | a temper line about 20× | fisherman.1 15×, cold.8 14×, sun_day_summer.2 13× |

Temper lines written (bubbles plus the E-page turns), before → after: warm 5→31,
reserved 5→25, nervy 40→62, calm 3→27, curious 4→24, tidy 2→24, careless 2→22.

barksim: 785 → 908 sets, all checks ok. 88% of people have something to say.
Pairs with an exchange went from 30% to 35%, and greetings stay at 100%.

## What changed

- **Tempers with their own turns of phrase** (12_tempers). Each temper has a tic in
  all three languages. Warm: «золотко» / "love" / 〜ねえ. Reserved: «Бывает.» / "Fair
  enough." / 「…まあ」. Nervy: «Так, так, так…» / "Right, right, right…" / 「えっと、えっと」.
  Calm: «Успеется.» / "There's time." / 「急がない、急がない」. Curious: «А вот
  интересно…» / "Now I wonder…" / 「気にならない？」. Tidy: «Порядок.» / "All in order."
  / 「よし、きちんと。」. Careless: «А, ладно.» / "Ah, never mind." / 「ま、いっか。」.
  - New variants: rain, cold, sun, morning, evening, wind, fog and winter, plus
    temper greetings.
  - On the E page each temper also says hello, goodbye and weather in its own way
    (tc_hello_/tc_bye_/tc_weather_<temper>).
  - Base temper weights went down to 0.7 to make up for the extra conditions.
- **Greetings know him.**
  - A stranger's lines are spoken only when met = new.
  - Lines for someone who has seen him (met = seen) and someone who knows him
    (met = known) are separate.
  - New greetings for rain, snow, cold, fog, warmth, wind, the weekend, Monday and the
    sunset, and one for an elder meeting him for the first time.
- **Weather, season and hour** for strolls, commuters, pupils, the club's players,
  writers, artists, programmers, fishermen, musicians, students and homemakers.
  - sun_day is now April to September only, with separate summer and winter sets.
  - Sailing watchers are quiet in rain, fog and snow and have evening and grey-sky
    sets.
  - pupil_after_school runs on school days in the school months only.
- **Trades off duty** (03_jobs): about 20 trades have a voice after work.
- **Street life** (sweeping, the milk round, washing on the line, leaves, dominoes),
  **cafe tables, walking company, rumours** (cup, job, tamed, catch, beat) and
  **talk about the hero** got wider pools.
- **Gender fixes** in Russian:
  - Several cafe lines put a first-person past tense in the speaker's mouth, which
    fixed the speaker's sex. They were reworded.
  - Lines whose fact was wrong for the condition were moved: the "promised sun" line
    now plays only when cloudy, and the stranger lines only when met = new.

## Generators

- `tools/barks/build_barks.py` reproduced the committed outputs at base. It was
  rerun after every change, and the outputs were committed with their sources.
- rumours.py, the towndays tables and the street tables needed no change and were
  not rerun.

## Checks (after)

| check | result |
|---|---|
| barksim | ok |
| townchatsim | 1 failure, the known one (given-name forms, 922/926) |
| build_town_chat --check | ok |
| questsim | ok (17) |
| check_localization | 11, the known icon problems |
| check_data | 1 (missing icons for 37 items, not text) |
| ui_text_fit | 0 of 23 may not fit |

## Open

- Never heard in the sim, so not tested by it: bond (the sim has no friends),
  chrono lark/owl/night, sun = night, every festival but weekend_market, most
  heard_of kinds, aurora, rainbow and fireworks.
  - These are limits of the route and the hours, not missing lines.
  - barksim also can't reach chat_about_hero_known, street_sweep_wet or
    street_hang_laundry_wind on its sample day.
- Busiest sets now: weather_cold (103 heard / 9 lines) in January and sun_day
  (84/8) in July. These are the next pools to widen.
- town_barks.txt and the barks strings json are generated. They will conflict with
  talk-b's branch on merge: take either side, then rerun build_barks.py.

## In the engine, listen for

- Each temper's tic in bubbles and on the E talk page. One resident should sound
  the same in both places.
- A stranger's "you're new here" line never comes from someone who has greeted him
  for days.
- No sail-watching lines in rain or fog.
- No "sunny day" lines in a winter month.
- Japanese bubbles stay within 48 characters. Check how they wrap at 1080p.
