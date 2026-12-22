# Text edit, 22 December 2026: today's new texts

## Residents' lines

Branch `text-edit-a-1222` (from `text-edit-1222`, 4ce816eb). Scope: what the two residents' talk passes added or changed
today (`git diff 8e1908a67`): the barks sources (`tools/barks/lines`: greetings, strolls, trades, the club, counters,
manners, tempers, friends, rumours, sailing, street life, chat, the cafe tables, company), the named residents' new
`again` and `sun.*` exchanges of `npc_dialogue.txt` (their words in the quests and main tables), and the city staff's new
weather/hour answers (`tools/city/content/strings/talk.json`, `x_farlight.json`). Every line was read with its set's
conditions (hours, months, weekday, weather, sun, age, sex) next to it. Hints, quests, paper, settings and UI text are the
other editor's section. No voiced line touched: none of these keys has a take in `audio/voice/<lang>/`.

Values changed: ru 33, en 54, ja 44 (barks 81, city 10, the residents' exchanges 44), plus four set conditions. The barks
and the city tables were rebuilt from their sources (`build_barks.py`: 0 PROBLEM; `interiors.py`); the residents'
exchanges live in the hand-kept quests and main tables and were edited there.

Kinds of fixes:

- **The line against its gate.** A greeting's words against its hours (no «Добрый вечер» at 15:00 in a `sun = low`
  set, no «Добрый день» in an ungated rain set, a payday "evening" from 14:00); school lines in July (three sets got
  `months = 9-5`); stars in the rain (`friend_bench_night` got `weather = !rain !snow !fog`); wind in a fog set; "sea
  wind" in a rain answer; a sunset after dark in October. `sun.low` is the sun under 10° in the morning too
  (`NpcSunState`), so the new named residents' `sun.low` lines no longer say "sunset".
- **Russian:** first-person past or short forms that fix the speaker's sex in lines both sexes say («Я уж привык»,
  «Сам теперь не знаю», «дома одному»); ты/вы (Mila to the hero); a broken idiom («ничем не похоже»).
- **English:** calques and slips ("It's about time" for «самое время», "Half the town's visitors", "the yard keeper",
  "If not, also"), tense, a lifeguard with no fixed sex, Yuki's "Papa" → "Dad" (she says "Mum").
- **Japanese:** feminine particles (あらあら, 〜のよ, 〜よ, そうね) in lines both sexes say → おやおや and plain endings; a
  calqued 光の反射 for «солнечный зайчик»; 四十雀 → シジュウカラ as in the staff talk.

| Key | Before | After | Why |
|---|---|---|---|
| `town.greet_sunset.2`, `greet_sunset_b.1` (ru/en/ja) | Добрый вечер. … / Good evening. / こんばんは。 | Здравствуй. … / Hello. / やあ。 | Gated 15-20/22 with `sun = low`: in winter that is three in the afternoon |
| `town.greet_rain_b.3` (ru) | Добрый день. В такой дождь… | Здравствуй. В такой дождь… | The set has no hours: it plays at night too |
| `town.greet_today_payday.1` (ru/en/ja) | Добрый день! / Afternoon! | Здравствуй! / Hello! / やあ！ | Hours 14-23 |
| `town.counter_hello_today_payday.1` (ru/en/ja) | Вечер получки: … / Payday evening | В день получки … / Payday: | Hours 14-23: "evening" at two |
| `town.counter_hello_weekend.2` (ru/en) | В субботу все за пирогами / Saturdays | В выходные … / At weekends | The set is Saturday and Sunday |
| `greet_kid_school`, `greet_teen_school`, `friend_wave_kid_after_school` (conditions) | weekdays and hours only | `months = 9-5` added | «Наконец-то уроки всё» on a weekday in July |
| `friend_bench_night` (condition) | `sun = night` | + `weather = !rain !snow !fog` | «Звёзды вышли» in the rain |
| `town.friend_wave_wind.1` (ru/en/ja) | Ветер всё уносит! / The wind takes everything! | Это ты? В такую погоду не разберёшь! | The set is `windy fog`: no wind in fog |
| `town.lifeguard_off.2` (ru/en/ja) | Зимой спасаю только чаек | Не сезон: спасаю только чаек | Months 10-4: October and April aren't winter |
| `town.evening_front.7` (ru/en/ja) | Мороженое … и закат | Мороженое … и море рядом | 18-22 in any month: dark from October |
| `town.chat_hero6.1` (ru/en/ja) | Тот мальчик с биноклем опять тут | Тот мальчик опять тут стоит, в небо смотрит | Nothing says he has binoculars |
| `city.ask.fish.catch.3` (ru/en/ja) | Ветер с моря, рыба ушла… | В такую погоду рыба уходит… | Gated `rain wet`, not wind |
| `city.ask.photo.darkroom.2` (ru/en/ja) | Туман убирает лишнее | Туман и дождь убирают лишнее | Gated `fog rain` |
| `city.ask.fish.golden.3` (ru/en/ja) | к обеду будет салака | будет свежая салака | No hours: "by lunchtime" in the evening |
| `line.orlova_tanya.sun_low.1`, `li_vika`, `sorokin_oleg`, `khuazhev_aslan`, `guseva_valentina`, `melnikova_anya`, `ito_ren`, `okada_kiyo` `.sun_low.1` | «Закат…», «Солнце садится…», «Вечером…», «Скоро в источник» | «Солнце низко…» in each one's own words | `sun.low` is also the morning's low sun (Tanya's kiosk opens at 9, a winter sunrise) |
| `town.greet_known_neighbour.3` (ru) | Я уж привык, что ты тут каждый день. | Ты тут каждый день, мне уже и привычно. | Spoken by men and women |
| `town.friend_bench_station.2` (ru) | Сам теперь не знаю, мне куда. | Теперь и не знаю, мне-то куда. | Station staff of both sexes |
| `town.friend_bench_today_cold.1` (ru/en) | Но дома одному совсем тоска. | Но дома сидеть — совсем тоска. | Ditto |
| `line.sato_mila.sun_night.1` (ru) | Уже ночь, а вы на улице. … иди домой. | Уже ночь, а ты на улице. | A doctor and mother of 33 to a teenager, and the same line ends on ты |
| `town.writer.8` (ru) | Ничем не похоже. | Ни на что не похоже. | Broken idiom |
| `town.greet_day.6` (en) | Had your lunch? It's about time. | … Now's the time for it. | "About time" means "at last" |
| `town.stroll_summer.1` (en) | Half the town's visitors in summer. | Half the people here in summer are visitors. | Misread the Russian |
| `line.lange_pyotr.again5.1` (en/ja) | The sea owes nobody. / 海に貸しはない。 | The sea pays its debts. / 海は借りを返す。 | «Море не должник»: the sea pays back, the empty nets will be made up |
| `line.kimura_dasha.again7.1` (en) | I don't get no excuse for what. Which is the excuse. | I didn't get it: no excuse for what? Which is my excuse. | Unreadable |
| `line.sato_yuki.sun_night.1` (en) | Papa says in Japan. | Dad says in Japan. | Yuki says "Mum" in her other lines; British |
| `town.temper_warm.4/.7`, `temper_warm_rain.1`, `_cold.1`, `_hello_seen.1`, `tc_hello_warm.1` (ja) | あらあら | おやおや | The warm temper is men's too; あらあら is a woman's word |
| `town.counter_hello_seller.4`, `queue_join_elder.2`, `queue_join_rain.1`, `tc_weather_warm_p.1`, `chat22.3` (ja) | 正確よ / 並んだものよ / ましね / いいのよ / そうね | 正確だよ / 並んだもんだ / ましだ / いいもんだよ / そうだね | Ditto: any seller or elder |
| `town.greet_kid_clear.1` (ja) | 見て、光の反射！ | 見て、鏡で光を当ててるの！ | A child playing with a mirror, not a physics word |

Left alone: the ja ウソ (bullfinch) in `greet_cold.4` (a real bird name, if a rare one); «Холод собачий. Даже собаки так
не говорят.» (a joke, not an error). The town-wide spellings of the Wave and the Yantar in ja (ヴォルナ / 「波」 /
ウェーブ, ヤンタル / ヤンターリ / ヤンタリ) are split across many older tables and quests; today's residents' lines use
ヴォルナ for the shopping arcade, which matches the most texts about the arcade's shops, so nothing was changed here.

Checks: `build_barks.py` 0 PROBLEM; barksim ok (two en lines brought back under the 100-character bubble);
`interiors.py --check` ok; `check_quest_talk` 254 quests, 0 problems; `quest_talk_reach` 56 people, 451 entries, 0
never said, 0 orphans; `check_localization` 11 (the known missing icons); `ui_text_fit` 0 of 23 may not fit, `--ja` 0
broken mid-word.
