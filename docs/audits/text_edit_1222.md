# Text edit, 22 December 2026: today's new texts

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
