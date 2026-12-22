# Text pass, 22 December 2026: what a player reads in the first hours

Branch `polish4-text-1222` (from polish3-1222, cd3f9fa7). Scope: the ru / en / ja words of the first hours, traced from
the code and data rather than guessed. That covers the main menu and settings, Awakening and the club (quests.json `awakening`, `soda`,
`birds`, `explore`, the quests the regulars and the owner start: `owner_supper`, `town_road`, `waxwing`, `maru_walk`,
`sparrow_hello`, `fisherman_cheese`, `tent_neighbours`, `tq_*`), the HUD notes, first-use hints and key card, every
"E — …" prompt, the diary (things, to do, days, map), the nearby items, the bird guide, the cable car, the Aton coast
(`south`, `south_uses`) and every key today's branches added (`git diff 1659d118..`). Voiced lines (a wav in
`audio/voice/<lang>/`) were not touched. Every table edit was checked with `tools/check_localization.py` (11 known icon
problems, none added) and `tools/ui_text_fit.py` (23 widgets, 0 may not fit).

Values changed: ru 6, en 106, ja 179 (city counts include the dev teleport labels that follow quest titles).

## Notable changes

* **ja, one word per thing.** Quests are クエスト in the HUD notes and the HUD setting (was 任務, a military word next to
  the diary's やること). The club owner is オーナー in the hero's notes (his name plate and 11 voiced lines already said
  that; 店主 stays in the city texts for other shopkeepers). The cable car's cabins are キャビン (the town road, the diary,
  the coast's view, the pin). The club is パソコンクラブ (the route map said コンピュータークラブ). A postcard is 絵はがき (52 said
  絵葉書). The hero is 僕 in his quest notes and diary (45 said ぼく; children and other speakers keep their own ぼく).
  Bird feeds name the guide's species (ニシコクマルガラス, ホシムクドリ, ヨーロッパコマドリ, ズアオアトリ: the short names are East Asian species).
* **ja punctuation.** Half-width ! ? : ( ) next to Japanese in the city's collections and home notes, the reader's
  too-dark note and an item → full width.
* **en.** Rouble everywhere outside voiced lines (the quest table had 23 ruble and 24 rouble). The Academgorodok station
  spelled like the place (was Akademgorodok). Item names in sentence case (the seven bird feeds and the feeder were
  title case), quest titles too (seven). The coast's place names take The and sentence case like the alley; the spur is
  "The spur" as the town road says (was The Shoulder). Calques and stiff lines smoothed: settings (Ambience, Ship's
  rolling), help (skates), feeder notes, Awakening/birds/soda/waxwing/owner's supper steps, "two at night" → "two in the
  morning", "cook from my own" → "cook with what I have", "lean to the porthole" → "lean towards".
* **ru.** Академгородок and Гастроном capitalised where two lines had them small; the guide's hints say ты (were вы).

Generators edited and rerun (each reproduces the committed tables apart from the change): `tools/city/interiors.py`
(content/strings), `tools/daylog/build_daylog.py`, `tools/reading/build_reading.py`, `tools/circles/build_circles.py`,
`tools/spacecraft/strings.py`, `tools/lobby_strings.py` (it owns `item.postcard`, `item.badge`: a rerun had put the old
ja back). Checked to reproduce and not needing changes: `tools/restaurant/strings.py`, `tools/smoking_strings.py`,
`tools/kites/strings.py --check`, `tools/kites/town.py --check`, `tools/characters/nao_strings.py`.

## Voiced lines with errors, left alone (each needs a paid re-recording)

* en `line.transport.next_academ.1`, `line.transport.arrive_academ.1`: "Akademgorodok", the board now says Academgorodok.
* en "rubles" in eight voiced lines (Lange `catch_norod.1`, `angler_spoon_dawn.2`; Galina `sodalab_tell.5`,
  `sodalab_where.1`; Olya `overdue_hint.1`, `overdue_cloudy_quiet.1`; Lev `overdue_admit.5`; Vika `lunch_where.1`): the
  rest of the game writes roubles. Only the subtitle differs; the audio is the same word.
* ja `line.transport.next_aton.1` 「コンピュータークラブ前」 (the club is パソコンクラブ elsewhere).
* ja Aya `line.nishimura_aya.views_wait.1`, `views_tell.5` say 絵葉書 (now 絵はがき elsewhere).
* ru/en voiced hero lines use "..." where the rest of the text has "…" (`line.hero.swim_breath.1`, the flight lines).

## Not done, for Dima

* **Mayak or Lighthouse?** The station «Маяк» is "Lighthouse" on the cable car's board, diagram and announcements, but
  "Mayak Station" as a place on the coast and in the city texts (the sunset photo quest says both in one answer). ja is
  灯台 on the board and マヤーク駅 as a place. One should win; I did not choose.
* **Coast trail signs** (`south.sign.trail.*`, textures typeset by `tools/south_signs.py`): ja 展望台 where the place and
  quests say 見晴らし台, 海岸通り for the promenade (遊歩道 elsewhere), en/ja "Beach station" / 「海辺」駅 for the station the
  cable car calls Amber Shore / 琥珀海岸. Changing them means retypesetting and reimporting the sign textures on the Mac.
* `tools/ship/cruise_talk.py` (shiptalk) keeps title-case quest titles and 26 ぼく in the hero's ship notes: not the first
  hours, not rerun.
* ja えさ / 餌 are both used for bird feed (えさ in the HUD and the first quests, 餌 in the waxwing quest and 餌台). The same
  word, so left; one script throughout would read more evenly.
* The newspaper keeps "4 rub." in prose (round 2's choice for the fair ticket); "4 roubles" would read better in a
  sentence.

## Naming decisions

Made later the same day, to follow the voiced cable-car announcements («Маяк» = "Lighthouse" / 「灯台」), and applied
across the en / ja tables and their sources (Russian unchanged; voiced lines untouched):

1. **The headland station is Lighthouse / 「灯台」駅.** en "Lighthouse station" in running text and as a place name
   (no article), ja 「灯台」駅 (『灯台』駅 inside 「」 quotes, 灯台 alone on the board and in announcements). The tower
   itself is "the lighthouse" / 灯台: the keeper's role is "lighthouse keeper" / 灯台守, the log is "Lighthouse watch
   log" / 「灯台 当直日誌」. Mayak Station / マヤーク駅 are gone from en / ja. Not affected: the newspaper «Маяк»
   ('Mayak' in the kiosk job), the courtyard team «Маяк» (en Lighthouse, ja 『マヤーク』), book and film titles,
   Mayakovsky. 25 values (city 15, lighthouse 6, the coast 4).
2. **ja bird and pet feed is えさ, fishing bait is 餌.** えさ / えさ台 / えさやり for birds, gulls, crows, cats,
   aquarium fish, the school hamster and the bakery's starter; 餌 stays for fishing (釣り餌, 練り餌, worms, shrimp,
   the bait stall, bucket and shop). 137 values (city 89, quests 33, main table 13, barks 2). Left: 26 voiced
   subtitles (Sorokin, Tanya, Dasha, Vika, Misha, Timur and the hero say 餌台 / 餌) and the ship's gull quest
   (`quest.ship_birds.gull.log`, `.feed_gull.obj`; `tools/ship/cruise_talk.py` no longer reproduces quests.json, so it
   was not rerun and its table is not hand-edited; `line.ship_haruto.birds_report.3` is also in it).
3. **ja coast trail: 展望台 and 遊歩道.** The belvedere is 展望台 everywhere (place, map trail, dev teleport, the
   town-road quest, the trail board page, the view page: was 見晴らし台); the promenade plank says 遊歩道 (was
   海岸通り; 海岸通り stays in the town texts, where it is the seafront street). The «Пляж» plank is the sea
   railway's beach halt (`rail.stop.beach` Beach / 海辺), not a cable-car station, so "Beach station" / 「海辺」駅
   stay. **The ja sign textures must be retypeset (`python3 tools/south_signs.py --lang ja`) and reimported on the
   Mac** (the promenade plank changed).

Still open: the quests table calls the same halt 「浜辺」駅 (`dev.tp.yellow_arrow_halt`, `quest.yellow_arrow.ride.obj`)
where the train's board says 海辺; and `tools/south_signs.py --strings` now adds `south.sign.trail.dist.90m_1min`,
a distance the land walks that the committed south tables lack (left out of these commits).
