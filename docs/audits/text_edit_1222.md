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

## Interface, quests and paper

Branch `text-edit-b-1222` (from `text-edit-1222`, 4ce816eb). Scope: what today's branches added or changed for the HUD
hints and keys card, the settings and menu rows, toasts and notes, the quests (the hand-written quests table, the town's
quest sources in `tools/city/content`, the quest remarks of `quest_scenes.json` and their diary lines, the after-lines of
`x_quest_after.json`), the festival journals, the town paper and the railway's lines. Residents' everyday talk (barks,
friends, counters, `npc_dialogue`, the city's talk and topics, the `again` and `sun.*` exchanges in the quests table) is
the other editor's section. Found with `git diff 8e1908a67` on the tables and sources; every festival journal checked
against `festivals.json`'s programmes and the act hours of `x_holidays.json`; names counted across all tables before
choosing. No voiced line touched (each key checked against `audio/voice/<lang>/`).

Values changed: ru 14, en 29, ja 46. Generators: `tools/paper/paper.py` and `tools/city/interiors.py` were checked to
reproduce the committed tables before the edit, then rerun on the edited sources (`strings_src.py`, `x_quest_after.json`,
`x_p_t1h2.json`, `x_p_wave.json`, `x_small_quests.json`, `x_place_quests.json`, `homes.json`); nothing generated was
hand-edited.

| Key | Before | After | Why |
|---|---|---|---|
| `quest.yellow_arrow.ride.obj` (ru/en/ja) | в 7:00 от остановки «Пляж» / 7:00 from the Beach halt / 7:00、「浜辺」駅から | 7:01 … / 7:01、「海辺」駅から | The train leaves the tunnel at 7:00 and is at the Beach halt at 7:01 (`railway.json`, the paper's own line); ja halt as on the board and the coast signs |
| `paper.rail.arrow.tue` (ru) | Билет — 5 руб. в кассе на платформе | … в автомате на платформе | The halt has a coin ticket box, not a cashier (`docs/railway.md` "The ticket box"); en "from the machine", ja already 券売機 |
| `paper.rail.arrow.tue/wed/thu` (ja) | 海辺停留所 / 7時1分海辺 | 「海辺」駅 / 7時1分「海辺」 | One name for the halt (text pass decision: 「海辺」駅) |
| `quest.nh_neptune_day.go.log` (ru/en/ja) | До пяти … а спасатели варят уху | … от вышки можно доплыть до буя. А до семи спасатели варят уху | The lifeguards' ukha is served 12-19 (`nh_lifeguard.ukha`), not till five like the rope and the tubes |
| `quest.nh_neptune_day.go.log` (ru, ja) | «Гражданин моря» / 「海の市民」 | «Житель моря» / 「海の住人」 | The certificate is called «Житель моря» / 海の住人 in the done entry and the rope game |
| `quest.nh_neptune_day.go.log` (ja) | 第一救助塔 | 第一監視塔 | 監視塔 in 37 other places |
| `quest.fest_sea_festival.go.log`, `fest_maslenitsa`, `nh_science_day` (ja) | 市の広場 | 市場広場 | The fair square is 市場広場 on the map and in 35 texts; 市の広場 reads as "the city square" |
| `quest.fest_holi.go.log`, `.colours.obj` (ja, en) | 海辺公園 / in the Seaside Park | 海辺の公園 / in Seaside Park | As the map names it (`place.park.name`) |
| `quest.fest_mid_autumn.go.log` (en) | The mid-autumn festival. | The Mid-Autumn Festival. | A festival's name, capitalised like the Sea Festival and Lantern Night |
| `quest.fest_new_year.go.log`, `fest_lunar_new_year` (ja) | 零時十二分前に | 零時の十二分前に | Reads as a time, not as "0:12" |
| `ui.settings.hints_on/off` (ru/en/ja) | Подсказки: Вкл. / Hints: On / ヒント：オン | Подсказки на экране: да / Hints on screen: on / ヒントの表示：オン | The rows next to it say "…: да / on / ：オン" (date and quest, sun glare, head tilt) |
| `ui.gfx.power` (ja) | メニュー・背景時の省電力 | 省電力（メニュー・待機中） | 背景 is "scenery"; the row means "while the window is in the background". Fits the row (`ui_text_fit.py --ja`) |
| `ui.hint.guide` (ru) | B — справочник птиц | B — орнитологический справочник | The item, the keys card and the guide all say «Орнитологический справочник» |
| `ui.help.move` (ru) | пробел — прыжок | Пробел — прыжок | A key's name, capitalised as in the swimming line |
| `quest.tq_quote.ask.log`, `line.girl_b.tq_quote_card.1` (en/ja) | the Gastronom kiosk / 「ガストロノム」 | the grocery kiosk / 食料品店 | The shop is "the grocery" / 食料品店 in 36 other texts (the kefir's label keeps «Гастроном») |
| `quest.tq2_science.*`, `journal.heard.tq2_science_vika`, two remarks (ja) | ヴィカ・リー / ヴィカ | リ・ヴィーカ / ヴィーカ | Her name plate and 37 texts |
| `line.sorokin_oleg.devils_stone.1` (ja) | ニシムラさん | 西村さん | Aya Nishimura is 西村アヤ |
| `journal.heard.tq2_jam_clerk` (ja) | ヤマダさん | 山田さん | 山田博 everywhere else |
| `line.nao.tq_card_ask.4`, `tq_card_wait.1` (ja) | 葉書 | 絵はがき | The kiosk's picture postcard (text pass: 絵はがき); 葉書 stays for K.'s chess cards in Holm's house, which are plain cards |
| `city.after.t1h2_card.1`, `t1h2_watch.1`, `quest.t1h2_card.*`, `quest.home_holm.desc`, two things (ru) | Холм | Хольм | Holm's house wrote him both ways; Хольм in 40 places |
| `city.after.alley_feeder.1` (ja) | アルトゥルス | アルトゥールス | As in his quest (19 to 2) |
| `city.after.wf_keeper.1` (ja) | テーブルに巣箱はもうなく | テーブルにえさ台はもうなく | Russian and English: a feeder (кормушка), not a nest box |
| `city.after.library_chess_note.1`, `school_bag.1`, `home_mansour.1`… (ja) | Ｔ・И / Ｌ・Ｋ、６Ｂ | T・I / L・K、6B | A Cyrillic И in Japanese; initials half-width like the other notes |
| `quest.room_settle.done`, `quest.street_hot_day.done` (en) | ten rubles | ten roubles | House spelling |
| `paper.rail.arrow.tue`, `paper.wfair.fri.3` (en) | 5 rub. / 4 rub. | 5 roubles / 4 roubles | Prose in a newspaper, not a price tag |
| `quest.wave_catch.done` (en/ja) | you've a light hand / 手が軽い | you've got a lucky hand / 運のいい手をしてる | «Рука лёгкая» means lucky; 手が軽い does not |
| `quest.lab_lunch.eat.log` (en) | eat it to the bottom: a half-eaten bowl does not count | finish the bowl: half a bowl does not count | A calque |
| `quest.night_signal.signal.log` (ja) | クラブの小川さんが売っている | クラブのオーナーが売っている | The hero calls him オーナー in his notes (text pass) |
| `quest.owner_supper.get_cheese.obj`, `fisherman_cheese` (ja) | クラブのそばのアスランから… | クラブ前のアスランから… | Fits the quest box in one line (a lone 「買う」 on the second) |

Checked and left: every festival journal's hours against `festivals.json` (sea festival, lantern night, Maslenitsa,
midsummer, New Year, Perseids, lunar New Year, Holi, Tanabata, toro nagashi, mid-autumn, sun day, town day, sail
opening and closing, Old New Year's dumpling bar 17-21, Neptune's rope and tubes 12-17); Tanya's hours (Mon-Sat 9-19),
Aslan's (Tue-Sun 10-20), the library's (Tue-Sun 10-20); the paper's Yellow Arrow on Tuesday to Thursday (day 0 =
Monday); no канцелярит in today's ru; no half-width punctuation, `[E]` or ₽ in today's texts.

Checks: `tools/questsim/run.sh` (17 ok), `check_quest_talk.py` (0 problems), `quest_talk_reach.py` (0 never said, 0 orphans),
`tools/papersim/run.sh` (38 passed), `interiors.py --check` (ok), `paper.py --check`, `check_localization.py` (the 11
known icon problems), `check_data.py` (the 1 known icon problem), `ui_text_fit.py` (23 widgets, 0 may not fit) and `--ja` (0 broken mid-word).

### Open

- **Holm in the other tables.** `friends.host.holm.name`, `friends.tea.holm.*` and `letters.who.holm` / `letters.home.holm.*`
  still say «Холм» (residents' and letters' tables, not this section). One spelling wins; this section chose Хольм.
- **The midsummer sunrise** begins at 3:36 (`27.6`); the step says "с 3:30" / "from 3:30" and the journal "к половине
  четвёртого" (arrive by then). Left: harmless, but "3:36" would match the programme to the minute.
- **Festival names in quest titles.** `quest.fest_mid_autumn.title` (Праздник луны / The moon festival / お月見) and
  `fest_toro_nagashi` (Фонарики на воде / Lanterns on the water) differ from the festival's own name in the calendar and
  the journal (Праздник середины осени, Торо-нагаси). Titles are older than today; a choice for Dima.
- **ja final 。 in the tq2 quests' spoken lines.** 104 lines in the quests table end without 。 (all the `tq2_*` talk);
  the main table has none. Not changed (a whole block, consistent within itself).
- `city.ask.alley.feeder.2` (ja) still has 〈アトン〉: city talk, the other editor's.
- Nine Japanese quest steps leave a lone last word on a second line of the quest box (`ui_text_fit.py --ja`, info):
  `tq_request.post.obj`, `home_aoki.fitting.obj`, `kite_eight.helper.obj` (generated by `tools/kites/town.py`) and others.

## Recorded lines and Japanese names (closing check)

- Recorded lines: every voice sidecar (932 per language, `audio/voice/<lang>/*.json`, incl. the 34 cable-car station announcements `line.transport.*`) was compared with the current string tables after this pass: 0 differences, 0 missing keys. Train announcements (`rail.announce.*`, said by `ULyudTrainPassenger`) have no recordings; they are text only. So no recorded line was changed and nothing waits for a recording round.
- «Янтарь» in ja is 「ヤンタル」 everywhere (house convention, the sign, 24 of 30 uses). Fixed ヤンターリ (kitchen) and ヤンタリ (radio news, sanatorium talk).
- «Волна» (the tower, its arcade and shops, the record shop with the hit parade and request box, the amateur theatre, the fair, the radiogram) in ja is 「ヴォルナ」 everywhere; the tower is ヴォルナ・タワー (en "the Wave Tower"). 「波」, ウェーブ and 波の塔 are gone. The rooftop quest keeps its pun as 「ヴォルナ」（波）. No recorded line or painted sign used any of the spellings, so the most common one that reads as a name won.
- Not changed: the radio station «Волна Людмиловска» stays 「リュドミロフスクの波」 / en "Lyudmilovsk Wave" (house convention); the town-talk rumour that said 「ヴォルナ・リュドミロフスカ」 / "Volna Lyudmilovska" now uses it too.
- Choir «Прибой»: the two 合唱団「波」 became 合唱団「寄せ波」 like the other 37 uses. The 11-20 convention note says 「プリボイ」; the game uses 「寄せ波」 throughout, so the note is what is out of date (question for Dima only if he prefers the transliteration).
- Regenerated: tools/city/interiors.py, tools/music/music.py, tools/rumours/rumours.py; check_localization 11 known, ui_text_fit --ja 0.
