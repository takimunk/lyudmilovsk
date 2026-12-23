# Text pass on the endings of PR #311 (and PR #302), 2026-12-23

Branch `endings-1223`, from `origin/interact-1222-r15` (08e6ab6d, PR #311, which contains PR #302 = `interact-1222-r14`).
Strings only: no code, no quest structure, no keys added, removed or renamed. The generated tables were rerun from their
sources (`tools/city/content/strings/*.json` → `tools/city/interiors.py`; `tools/daylog/content.py` → `build_daylog.py`);
`Content/Localization/quests/` is hand-written and was edited directly. None of the strings touched has a voice recording
(`audio/voice/<lang>/<key>.json`: no sidecar for any of them).

## What was read

| PR | diff | keys added or changed | read in |
|---|---|---|---|
| #302 (`r13..r14`) | `interiors.json` positions, a souvenir shelf, checks, C++ | **0** strings | — |
| #311 (`r14..r15`) | 13 string sources, `daylog/content.py`, `quests/`, main table | **56** keys (50 new, 6 changed) × ru/en/ja = 168 strings | ru, en, ja |

#311's 56 keys: 17 act lines that are a quest's last moment (`city.*`), 2 residents' done talks (Artūrs, Klaus),
3 owner's after-talks, 7 remarks + 7 `journal.heard.*` diary lines, 9 diary topic lines (`night_sky`, `ham`, `pump_room`),
8 quest journal entries (`home_okafor_dx` desc/done, `home_pemberton.bosun.log`, `rcb_mitten.bring.log`, four `wfair_weekend` logs
moved one step), 2 dev teleport names and `place.town_beach.name`.

The endings themselves: the 31 quests that #311 gave a moment (16 in `docs/audits/quest_walk_m_1222.md`, 15 in
`quest_walk_n_1222.md`). For each one the whole chain was read as a player meets it, in all three languages: the
description, every stage's journal entry, the last step's act line or talk (what is on screen), the reward, and the
journal's `quest.<id>.done` (what stays in the diary). 31 × 3 = 93 endings read.

## What was wrong

1. **The same ending told twice in a row** (the main problem; 15 quests). #311 put each ending's moment on the last act's
   line, but the line was mostly the journal's `done` text again: the same quote, the same gesture, the same list. The
   player read it on screen and then, word for word, in J. Fix: the act line keeps the moment (it is what is seen); the
   `done` entry becomes the afterwards: what happened next, or what the hero kept. Where the `done` was already the
   afterwards (rcb_mitten's evening note, store_umbrella) only the repeated half was cut.
2. **One phrase across quests**: "73" ended four radio things in a row (Ilmar's corner, the kettle's "parting 73",
   Gunnar's "Well done. 73.", the capsule's done). It now stays where it was explained first (`capsule_qsl.done`,
   Gunnar's own log, a diary line); the pinned card and the kettle end on their own thing, Gunnar's ending on his red
   pencil. "The pair was together" (the sock's box) and "The pair is together" (its done) were the same words.
3. **The diary echoing the quest on the same day**: `night_sky` repeated falling_stars' "the night sky is not still at
   all", `pump_room` repeated mineral_water's "iron and something warm" (and the owner's "iron and warm stone" the same
   evening), `ham` repeated home_okafor_dx's "a line in the log in my own hand". Those three lines were rewritten.
4. **Small facts**: the kettle line wrote in ink "the way he does" while Gunnar's log is pencil on a string
   (`city.t1h4.log.line`, `log.5`); the cat sniffed "the steam" of cooled tea; the empty "pin" waiting for the card.
5. **Two "I didn't…" diary punchlines** (Tyoma "I didn't argue", Nao "I didn't ask whom"): Tyoma's now counts his stars.
6. **House style**: ja 『ドルージバ』 and 『ルーチ』 are places → 「」; bird feed 餌 → えさ (the pigeons); en curly quotes in
   the two sailing lines → straight; en "ticket booth" → "ticket office" (касса); en "fed them from the palm".
7. **ja voice**: Tyoma's 「ママは、夢で三つ見たんだって」 read as "Mum saw three" → 「ママが言うには、ぼく、夢で三つ見たんだって」.

Kept as they were (good, specific, in voice): Artūrs' blue tit, Klaus' "a likeness of a man who doesn't like having his
picture taken", the owner's Maru and Night Watch lines, all seven remarks but Tyoma's diary line, the Akosua door/bench
pair, number five's match ("The coach called it second place"), bowl No. 7 on the shelf, the bosun's "Now that's what I
call crew", Petka and the gulls, the fishmonger's shrimp, `wfair_weekend`'s four moved logs, the dx description in the
hero's voice, `store_umbrella`, `alley_feeder`, `grandpa_portrait`, `lab_games`, `maru_walk`, the six fest_* endings.

## Before → after (36 keys: 89 strings changed, 19 kept beside them)

21 of the 36 keys are #311's own; the other 15 are the `done` entries (and one log) of the same 31 endings, which #311 left
as they were but which its new act lines now repeat.

### `city.cap3.qsl.pinned`
- ru before: Пустая булавка в нижнем ряду ждала именно эту карточку: «Людмиловск — 20 м, слышно на 5 и 7». Прикалываешь её, отходишь на шаг. Ряд закончен, и в углу кто-то давно вывел карандашом «73!».
- ru after: В нижнем ряду булавка ждала именно эту карточку: «Людмиловск — 20 м, слышно на 5 и 7». Я приколол её и отошёл на шаг. Ряд закончен. Ильмар ждал ответа от кого-то особенного, а ответили, выходит, нам двоим.
- en before: The empty pin in the bottom row was waiting for exactly this card: "Lyudmilovsk, 20 m, heard 5 and 7." You pin it up and step back. The row is complete, and in its corner someone pencilled "73!" long ago.
- en after: In the bottom row the pin was waiting for exactly this card: "Lyudmilovsk, 20 m, heard 5 and 7." I pinned it up and stepped back. The row is complete. Ilmar was waiting for an answer from someone special, and the answer, it turns out, came to the two of us.
- ja before: 一番下の列の空いたピンは、まさにこのカードを待っていた。「リュドミロフスク、20m、5と7で受信」。ピンで留めて一歩下がる。列がそろった。すみには、ずっと前にだれかが鉛筆で書いた「73!」。
- ja after: 一番下の列のピンは、まさにこのカードを待っていた。「リュドミロフスク、20m、5と7で受信」。ピンで留めて、一歩下がった。列がそろった。イルマルは誰か特別な相手からの返事を待っていた。返事は、僕たち二人あてに来たらしい。
### `city.do.photo_booth.strip`
- ru before: Четыре вспышки, и через десять минут фотограф выдал мне полоску ещё влажных снимков. Мальчик на них смотрит внимательно, будто хочет что-то спросить. «Своё лицо надо снимать самому», — сказал фотограф и сунул мне в карман катушку плёнки.
- ru after: Четыре вспышки, и через десять минут фотограф выдал мне полоску ещё влажных снимков. На первом кадре я моргнул, на последнем почти улыбнулся. «Дальше — сам», — сказал фотограф и сунул мне в карман катушку плёнки.
- en before: Four flashes, and ten minutes later the photographer handed me a strip of prints, still damp. The boy in them looks closely, as if he wants to ask something. "Your own face you should take yourself," the photographer said, and slipped a roll of film into my pocket.
- en after: Four flashes, and ten minutes later the photographer handed me a strip of prints, still damp. In the first frame I blinked; in the last I nearly smiled. "From here on, you take them yourself," the photographer said, and slipped a roll of film into my pocket.
- ja before: フラッシュが四回。十分後、写真屋さんがまだ湿っている写真の帯を渡してくれた。写っている男の子は、何か聞きたそうにじっとこちらを見ている。「自分の顔は自分で撮るもんだよ」と写真屋さんは言って、フィルムを一本ポケットに入れてくれた。
- ja after: フラッシュが四回。十分後、写真屋さんがまだ湿っている写真の帯を渡してくれた。一枚目の僕はまばたきしていて、最後の一枚ではほとんど笑っている。「この先は自分で撮りな」と写真屋さんは言って、フィルムを一本ポケットに入れてくれた。
### `city.pu.pu_beer_chat.roach`
- ru (kept): Бармен понюхал воблу, хмыкнул и взял мел. Под счётом на доске появилось: «Суббота. Ответный матч. Судья нейтральный». Он посмотрел на меня: «Нейтральный — это ты». И поставил на стойку «Байкал»: «За счёт заведения. Судей у нас кормят».
- en before: The bartender sniffed the roach, grunted and took the chalk. Under the score on the board appeared: "Saturday. Return match. Neutral referee." He looked at me: "Neutral, that's you." And he set a Baikal on the counter: "On the house. We feed our referees."
- en after: The bartender sniffed the roach, grunted and took the chalk. Under the score on the board he wrote: "Saturday. Return match. Neutral referee." He looked at me: "Neutral, that's you." And he set a Baikal on the counter: "On the house. We feed our referees."
- ja (kept): バーテンは干し魚のにおいをかいで鼻を鳴らし、チョークを手に取った。黒板の得点の下に書き足された。「土曜、再戦。審判は中立」。そして僕を見た。「中立ってのは、おまえだ」。カウンターにバイカルが置かれた。「店のおごりだ。審判にはご馳走するのがうちの決まりでね」
### `city.pu.pu_fish_chat.shrimp`
- ru (kept): Рыбник посмотрел на креветку у меня в ладони, потом на меня. Насадил её на крючок одним движением, хвостиком вверх, и вернул: «Вот так. Но тишина важнее. Завтра с утра на мол — и молчи». За прилавком он сунул мне двадцать пять рублей: «На леску. Старая у тебя, небось, гнилая».
- en (kept): The fishmonger looked at the shrimp in my palm, then at me. He threaded it on the hook in one movement, tail up, and handed it back: "Like that. But silence matters more. Tomorrow morning, onto the pier, and keep quiet." Over the counter he pushed twenty-five roubles at me: "For line. Yours is rotten, I bet."
- ja before: 魚屋さんは僕の手のひらのエビを見て、それから僕を見た。ひと動きで尻尾を上にして針に刺し、返してくれた。「こうだ。でも静けさのほうが大事だ。明日の朝、桟橋で黙ってな」。カウンター越しに二十五ルーブル押しつけてきた。「釣り糸代だ。おまえのは腐ってるだろ」
- ja after: 魚屋さんは僕の手のひらのエビを見て、それから僕を見た。手早く尻尾を上にして針に刺し、返してくれた。「こうだ。でも静けさのほうが大事だ。明日の朝、桟橋で黙ってな」。カウンター越しに二十五ルーブル押しつけてきた。「釣り糸代だ。おまえのは腐ってるだろ」
### `city.pu.pu_souvenir_chat.card`
- ru before: Хозяйка повертела мою открытку, посмотрела штемпель «Спички» на свет и поставила её на вертушку между Ялтой и Байкалом. «Местная, — сказала она. — Первая за весь сезон». Вертушка скрипнула и повернулась к окну, к нашему ветру.
- ru after: Хозяйка повертела мою открытку, посмотрела штемпель «Спички» на свет и поставила её на вертушку между Ялтой и Байкалом. «Местная, — сказала она. — Первая за весь сезон». И приколола мне на куртку значок с красной кабинкой: «Это за первую местную».
- en before: The owner turned my postcard over, held the "Matches" postmark to the light and stood it on the rack between Yalta and Baikal. "A local one," she said. "The first all season." The rack creaked and turned to the window, to our wind.
- en after: The owner turned my postcard over, held the "Matches" postmark to the light and stood it on the rack between Yalta and Baikal. "A local one," she said. "The first all season." And she pinned a badge with a red cabin on my jacket: "That's for the first local one."
- ja before: 店主は僕の絵はがきをひっくり返し、「マッチ」の消印を光にかざしてから、ラックのヤルタとバイカルの間に挿した。「地元のね」と彼女は言った。「今シーズン初めてよ」。ラックがきしんで、窓のほう、この町の風のほうへ回った。
- ja after: 店主は僕の絵はがきをひっくり返し、「マッチ」の消印を光にかざしてから、ラックのヤルタとバイカルの間に挿した。「地元のね」と彼女は言った。「今シーズン初めてよ」。そして僕の上着に赤いゴンドラのバッジを留めてくれた。「初めての地元の一枚に」
### `city.px.cat.tea`
- ru before: Я поставил перед корзиной блюдце с остывшим чаем, как полагается. Кот открыл один глаз, понюхал пар и медленно моргнул: одобрено. Под чашками на столе нашлась записка: «Спасибо, незнакомец. Ты заварил лучше Арама, только ему не говори». Рядом пятнадцать рублей.
- ru after: Я поставил перед корзиной блюдце с остывшим чаем, как полагается. Кот открыл один глаз, понюхал блюдце и медленно моргнул: одобрено. Под чашками на столе нашлась записка: «Спасибо, незнакомец. Ты заварил лучше Арама, только ему не говори». Рядом пятнадцать рублей.
- en before: I set a saucer of cooled tea before the basket, as is proper. The cat opened one eye, sniffed the steam and blinked slowly: approved. Under the cups on the table there was a note: "Thank you, stranger. You brew better than Aram, just don't tell him." Fifteen roubles beside it.
- en after: I set a saucer of cooled tea before the basket, as is proper. The cat opened one eye, sniffed the saucer and blinked slowly: approved. Under the cups on the table there was a note: "Thank you, stranger. You brew better than Aram, just don't tell him." Fifteen roubles beside it.
- ja before: 作法どおり、冷ましたお茶の受け皿をかごの前に置いた。猫は片目をあけて湯気をかぎ、ゆっくりまばたきした。合格だ。机のカップの下にメモがあった。「ありがとう、見知らぬ人。アラムよりおいしくいれたね。彼には内緒で」。横に十五ルーブル。
- ja after: 作法どおり、冷ましたお茶の受け皿をかごの前に置いた。猫は片目をあけて受け皿のにおいをかぎ、ゆっくりまばたきした。合格だ。机のカップの下にメモがあった。「ありがとう、見知らぬ人。アラムよりおいしくいれたね。彼には内緒で」。横に十五ルーブル。
### `city.rcb.fold.sheet`
- ru (kept): Простыня с крыши пахнет морем и чуть-чуть голубями. Я сложил её вчетверо, потом ещё раз, углом к углу. Нина Павловна зашла за мылом, посмотрела на стопку и сказала: «Ну вот, а говорили, без сушилки нельзя». На краю стола остался свёрток с печеньем.
- en before: The sheet from the roof smells of the sea and a little of pigeons. I folded it in four, then again, corner to corner. Nina Pavlovna came in for soap, looked at the pile and said: "There, and they said you can't manage without the dryer." A twist of biscuits was left on the corner of the table.
- en after: The sheet from the roof smells of the sea and a little of pigeons. I folded it in four, then again, corner to corner. Nina Pavlovna came in for soap, looked at the pile and said: "There, and they said you can't manage without the dryer." A paper twist of biscuits was left on the corner of the table.
- ja (kept): 屋上から取りこんだシーツは海の匂いと、ちょっぴり鳩の匂いがする。四つにたたみ、角と角を合わせてもう一度。石けんを買いに来たニーナ・パヴロヴナが山を見て言った。「ほらね、乾燥機なしじゃ無理だなんて言っていたのに」。机の端にビスケットの包みが残っていた。
### `city.sail.carry.mark`
- ru (kept): Мы с боцманом внесли знак в эллинг вдвоём, как раненого. Он подкачал его ножным насосом, нашёл на шве дыру, заклеил её резиной и прижал ладонью: «Вот это я понимаю — экипаж». Знак номер три снова стоит круглый и оранжевый, хоть сейчас к острову.
- en before: The bosun and I carried the mark into the boat hall between us, like a casualty. He pumped it up with the foot pump, found the hole in the seam, patched it with rubber and pressed it down with his palm: “Now that's what I call crew.” Mark three stands round and orange again, ready for the island.
- en after: The bosun and I carried the mark into the boat hall between us, like a casualty. He pumped it up with the foot pump, found the hole in the seam, patched it with rubber and pressed it down with his palm: "Now that's what I call crew." Mark three stands round and orange again, ready for the island.
- ja (kept): ボースンと二人で、けが人を運ぶようにブイを艇庫へ運びこんだ。ボースンは足踏みポンプで空気を入れ、継ぎ目の穴を見つけてゴムを貼り、手のひらで押さえた。「これぞクルーだ」。三番ブイはまた丸くてオレンジ色、いつでも島へ出られる。
### `city.sail.desk.whistle`
- ru (kept): Тренер повертел свисток, сдул с него песок и выглянул в окно: «Ну-ка, Петька!» Малыш в спасжилете прибежал с причала, и свисток повис у него на шее. Через минуту с воды так засвистело, что чайки поднялись над всей бухтой. Тренер положил передо мной пятнадцать рублей: «За спасение имущества».
- en before: The coach turned the whistle over, blew the sand off it and looked out of the window: “Petka, come here!” The little one in a life jacket ran up from the jetty, and the whistle went round his neck. A minute later such a whistling came from the water that the gulls rose over the whole bay. The coach put fifteen roubles in front of me: “For salvage.”
- en after: The coach turned the whistle over, blew the sand off it and looked out of the window: "Petka, come here!" The little one in a life jacket ran up from the jetty, and the whistle went round his neck. A minute later such a whistling came from the water that the gulls rose over the whole bay. The coach put fifteen roubles in front of me: "For salvage."
- ja (kept): コーチは笛をひっくり返して砂を吹き飛ばし、窓の外をのぞいた。「おい、ペーチカ！」。救命胴衣の小さな子が桟橋から駆けてきて、笛がその首にかかった。一分後、水の上からものすごい笛の音がして、湾じゅうのカモメが舞い上がった。コーチは僕の前に十五ルーブル置いた。「救助の謝礼だ」
### `city.sp.p.bosun.fed`
- ru before: Сыплю на воду щепотку мучника. Из-под коряги выстреливают два уса, вода вздрагивает, и щепотки как не бывало. Дариуш хлопает себя по колену: «Вот! Я же говорил: не грусть, а вахта».
- ru after: Сыплю на воду щепотку мучника. Из-под коряги выстреливают два уса, вода вздрагивает, и щепотки как не бывало. Дариуш хлопает себя по колену: «Вот! Я же говорил: не хандрит он, а вахту несёт».
- en before: I drop a pinch of mealworms on the water. Two whiskers shoot out from under the root, the water jumps, and the pinch is gone. Dariush slaps his knee: "There! I told you: not sad, on watch."
- en after: I drop a pinch of mealworms on the water. Two whiskers shoot out from under the root, the water jumps, and the pinch is gone. Dariush slaps his knee: "There! I told you: he's not sulking, he's on watch."
- ja before: ミールワームをひとつまみ水に落とす。流木の下から二本のひげが飛び出し、水がはねて、ひとつまみは消えた。ダリウシュがひざを打つ。「ほらな！言っただろう、しょげてるんじゃない、見張りなんだ」。
- ja after: ミールワームをひとつまみ水に落とす。流木の下から二本のひげが飛び出し、水がはねて、ひとつまみは消えた。ダリウシュがひざを打つ。「ほらな！言っただろう、すねてるんじゃない、見張りをしてるんだ」。
### `city.t1h4.kettle.watch`
- ru before: Чай в чайнике настоялся до крепости дёгтя. Пью его у окна и вписываю в журнал Гуннара то, что поймал: время, позывной, слышимость. Чернилами, как он. Где-то за морем станция на прощание отстукивает «73».
- ru after: Чай в чайнике настоялся до крепости дёгтя. Пью его у окна и переписываю ночную связь в журнал Гуннара его же привязанным карандашом, буквами покрупнее, чтобы утром разобрал. В наушниках на столе ещё шуршит чужое утро.
- en before: The tea in the kettle has stewed as strong as tar. I drink it by the window and write what I caught into Gunnar's log: the time, the call sign, the signal. In ink, the way he does. Somewhere across the sea a station taps out a parting "73".
- en after: The tea in the kettle has stewed as strong as tar. I drink it by the window and copy the night's contact into Gunnar's log with his own pencil on its string, in big letters so he can read them in the morning. The headphones on the table still hiss with someone else's morning.
- ja before: やかんのお茶はタールみたいに濃く出ている。窓辺で飲みながら、捕まえたものをグンナルの記録に書きこむ。時刻、コールサイン、信号の強さ。彼と同じくインクで。海のむこうのどこかで、ある局が別れの「73」を打っている。
- ja after: やかんのお茶はタールみたいに濃く出ている。窓辺で飲みながら、夜の交信をグンナルの日誌に写す。糸で結んである彼の鉛筆で、朝になっても読めるように大きな字で。机の上のヘッドホンでは、よその国の朝がまだざわざわいっている。
### `quest.home_okafor_dx.done`
- ru before: В журнале новая строчка моим почерком: время, позывной, слышимость. Кружку я поставил слева, где ей место. Утром Гуннар подчеркнёт строчку и допишет: «Молодец. 73».
- ru after: В журнале Гуннара новая строчка моим почерком, а кружка стоит слева, где ей место. Утром он подчеркнёт строчку красным: красным у него отмечено только самое важное.
- en before: A new line in the log in my own hand: the time, the call sign, the signal. I put the mug back on the left, where it lives. In the morning Gunnar will underline the line and add: "Well done. 73."
- en after: There's a new line in Gunnar's log in my own hand, and the mug is back on the left, where it lives. In the morning he'll underline the line in red: in his log, red is kept for what matters most.
- ja before: 記録に、僕の字で新しい一行。時刻、コールサイン、信号の強さ。マグは左の、いつもの場所に戻した。朝になればグンナルが下線を引いて書き足すだろう。「よくやった。73」。
- ja after: グンナルの日誌に、僕の字で新しい一行。マグは左の、いつもの場所に戻した。朝になれば彼はその行に赤で線を引くだろう。彼の日誌で赤が使われるのは、いちばん大事なことだけだ。
### `quest.home_pemberton.done`
- ru before: Боцман выплыл из коряги раньше, чем мучник коснулся воды. Дариуш записал в тетрадку: «Ел отлично. Гость с рынка». Отдал мне открытку со своим пароходом, а Жанар сунула в карман тридцать рублей: «На обратную дорогу с рынка».
- ru after: Дариуш записал в тетрадку: «Ел отлично. Гость с рынка». Отдал мне открытку со своим пароходом, а Жанар сунула в карман тридцать рублей: «На обратную дорогу с рынка».
- en before: Bosun was out of his root before the mealworms touched the water. Dariush wrote in the logbook: 'Ate very well. Guest from the market.' He gave me a postcard of his ship, and Zhanar slipped thirty roubles into my pocket: 'For the way back from the market.'
- en after: Dariush wrote in the logbook: "Ate very well. Guest from the market." He gave me a postcard of his ship, and Zhanar slipped thirty roubles into my pocket: "For the way back from the market."
- ja before: ミールワームが水に触れる前に、ボースンは流木から出てきた。ダリウシュは日誌に「食欲旺盛。市場からの客人」と書き、自分の船の絵はがきをくれた。ジャナルは「市場からの帰り道の分よ」と三十ルーブルをポケットに入れてくれた。
- ja after: ダリウシュは日誌に「食欲旺盛。市場からの客人」と書き、自分の船の絵はがきをくれた。ジャナルは「市場からの帰り道の分よ」と三十ルーブルをポケットに入れてくれた。
### `quest.prom_postcard.done`
- ru before: Хозяйка поставила мою открытку на вертушку между Ялтой и Байкалом. На обороте я написал: «Привет из Людмиловска! Здесь ветер». Теперь вертушка скрипит и нашим ветром тоже.
- ru after: На обороте моей открытки написано: «Привет из Людмиловска! Здесь ветер». Теперь вертушка в сувенирной скрипит и нашим ветром тоже.
- en before: The owner put my card on the rack between Yalta and Baikal. On the back I wrote: "Greetings from Lyudmilovsk! There's wind here." Now the rack squeaks with our wind too.
- en after: On the back of my card it says: "Greetings from Lyudmilovsk! There's wind here." Now the rack in the souvenir shop squeaks with our wind too.
- ja before: 店主は僕の絵はがきをヤルタとバイカルの間に挿した。裏には「リュドミロフスクより。ここは風が吹いています」と書いた。これでラックはこの町の風でもきしむ。
- ja after: 僕の絵はがきの裏には「リュドミロフスクより。ここは風が吹いています」と書いてある。これでお土産屋のラックは、この町の風でもきしむ。
### `quest.prom_recount.done`
- ru before: Бармен понюхал воблу, хмыкнул и дописал мелом: «Суббота. Ответный матч. Судья нейтральный». Нейтральным, похоже, буду я. «Байкал» мне налили за счёт заведения.
- ru after: Вобла теперь висит над стойкой на гвоздике, рядом со счётом: бармен говорит, пусть все помнят вкус поражения. Чужого. В субботу сужу я.
- en before: The bartender sniffed the roach, grunted and chalked underneath: "Saturday. Return match. Neutral referee." The neutral one, it seems, will be me. My Baikal was on the house.
- en after: The roach now hangs over the counter on a nail, beside the score: the bartender says let everyone remember the taste of defeat. Somebody else's. On Saturday I referee.
- ja before: バーテンは干し魚のにおいをかいで鼻を鳴らし、チョークで書き足した。「土曜、再戦。審判は中立」中立なのはどうやら僕らしい。バイカルは店のおごりだった。
- ja after: 干し魚はいま、カウンターの上の釘に、得点の横でぶらさがっている。敗北の味をみんな覚えておけ、とバーテンは言う。ほかのやつの敗北の、だそうだ。土曜は僕が審判だ。
### `quest.px_tea.done`
- ru before: Кот в корзине открыл глаз и, кажется, одобрил. На столе осталось две чашки, одна горячая, другая недопитая. Под ними записка: «Спасибо, незнакомец. Ты заварил лучше Арама, только ему не говори». Мне оставили пятнадцать рублей на леденцы.
- ru after: Записку смотрителей я оставил себе. Арама я так ни разу и не видел, но тайну храню.
- en before: The cat in the basket opened an eye and, it seems, approved. Two cups stood on the table, one hot, one half-drunk. A note under them: "Thank you, stranger. You brew better than Aram, just don't tell him." They left me fifteen roubles for sweets.
- en after: I kept the keepers' note. I still haven't once met Aram, but I'm keeping the secret.
- ja before: かごの猫が片目をあけ、どうやら認めてくれたらしい。机には二つのカップ、ひとつは熱く、ひとつは飲みかけ。下にメモ。「ありがとう、見知らぬ人。アラムよりおいしくいれたね。彼には内緒で」。飴代に十五ルーブルが置いてあった。
- ja after: 灯台守のメモは取っておいた。アラムにはまだ一度も会ったことがないけれど、内緒は守っている。
### `quest.rcb_mitten.done`
- ru before: Положил красную варежку рядом с найдёнышем — правая и левая, одна вязка. Вечером на бумажке появилось: «Пара нашлась! Это бабушкины, Лусия. Спасибо!» и леденец, приклеенный скотчем.
- ru after: Вечером на бумажке «Чья?» появилось: «Пара нашлась! Это бабушкины. Лусия. Спасибо!» — и леденец, приклеенный скотчем. Батарея на второй площадке теперь греет только себя.
- en before: I laid the red mitten beside the foundling: a right and a left, the same knitting. In the evening the slip said: "The pair is found! They're Granny's. Lucía. Thank you!" with a sweet stuck on with tape.
- en after: In the evening the "Whose?" slip said: "The pair is found! They're Granny's. Lucía. Thank you!" with a sweet stuck on with tape. The radiator on the second landing warms only itself now.
- ja before: 赤い手袋を拾われた片方の隣に置いた。右と左、同じ編み目。夕方、紙に書き足してあった。「対が見つかった！ おばあちゃんのなの。ルシア。ありがとう！」。テープで飴が貼りつけてある。
- ja after: 夕方、「誰の？」の紙に書き足してあった。「対が見つかった！おばあちゃんのなの。ルシア。ありがとう！」。テープで飴が貼りつけてある。二階の踊り場の暖房は、いまは自分だけをあたためている。
### `quest.rcb_sheet.done`
- ru before: Простыня легла в стопку ровно, как в магазине. Нина Павловна, зайдя за мылом, заметила: «Ну вот, а говорили, без сушилки нельзя». И дала мне печенья.
- ru after: Сушилку так и не починили. Зато мою простыню, сложенную углом к углу, Нина Павловна теперь показывает всем, кто приходит с мокрым бельём: «Вот как надо».
- en before: The sheet lay in the pile as straight as in a shop. Nina Pavlovna, who had come in for soap, remarked: "There, and they said you can't manage without the dryer." And she gave me some biscuits.
- en after: The dryer still hasn't been mended. But Nina Pavlovna now shows my sheet, folded corner to corner, to everyone who comes in with wet washing: "That's how it's done."
- ja before: シーツは店のようにきちんと山に収まった。石けんを買いに来たニーナ・パヴロヴナが言った。「ほらね、乾燥機なしじゃ無理だなんて言っていたのに」。そしてビスケットをくれた。
- ja after: 乾燥機はまだ直っていない。でもニーナ・パヴロヴナは、角と角を合わせてたたんだ僕のシーツを、ぬれた洗濯物を持ってくる人みんなに見せている。「こうやるのよ」
### `quest.rcb_socks.done`
- ru before: Пара собралась. Нина Павловна вечером сказала, что Витя теперь ходит по двору, как будто ему подарили велосипед. Мне досталось тёплое «спасибо» и чай.
- ru after: Витин носок снова при паре. Нина Павловна вечером сказала, что Витя теперь ходит по двору, как будто ему подарили велосипед. Мне досталось тёплое «спасибо» и чай.
- en before: The pair is together. Nina Pavlovna said that evening Vitya walks round the yard as if he'd been given a bicycle. I got a warm thank-you and some tea.
- en after: Vitya's sock has its partner again. Nina Pavlovna said that evening Vitya walks round the yard as if he'd been given a bicycle. I got a warm thank-you and some tea.
- ja before: 対がそろった。夕方ニーナ・パヴロヴナが、ヴィーチャは自転車をもらったみたいに中庭を歩いていると言った。僕はあたたかい「ありがとう」とお茶をもらった。
- ja after: ヴィーチャの靴下に、また相方ができた。夕方ニーナ・パヴロヴナが、ヴィーチャは自転車をもらったみたいに中庭を歩いていると言った。僕はあたたかい「ありがとう」とお茶をもらった。
### `quest.sail_brave.done`
- ru before: Тренер повесил свисток малышу на шею. Через полчаса тот уже свистел с воды так, что слышала вся бухта.
- ru after: Петька теперь не снимает свисток даже на берегу. Тренер говорит, это первый «Оптимист», которого слышно раньше, чем видно.
- en before: The coach hung the whistle round the little one's neck. Half an hour later he was whistling from the water so the whole bay could hear.
- en after: Petka doesn't take the whistle off even ashore now. The coach says he's the first Optimist you hear before you see.
- ja before: コーチが笛を子どもの首にかけた。三十分後には、湾じゅうに聞こえるくらい水の上から吹いていた。
- ja after: ペーチカはもう陸でも笛を首から外さない。コーチに言わせると、姿より先に音が聞こえるオプティミストは初めてだそうだ。
### `quest.sail_lost_mark.done`
- ru before: Боцман подкачал буй, заклеил шов и сказал: «Вот это я понимаю — экипаж». В субботу знак номер три снова стоял у острова.
- ru after: В субботу знак номер три снова стоял у острова, и гонки начались вовремя. Заплатку на его боку видно, только если знать, куда смотреть.
- en before: The bosun pumped the mark up, patched the seam and said: "Now that's what I call crew." On Saturday mark three stood by the island again.
- en after: On Saturday mark three stood by the island again, and the races started on time. You can only see the patch on its side if you know where to look.
- ja before: ボースンはブイに空気を入れ、継ぎ目を貼り、「これぞクルーだ」と言った。土曜日、三番ブイはまた島のそばに立っていた。
- ja after: 土曜日、三番ブイはまた島のそばに立ち、レースは時間どおりに始まった。脇腹の継ぎあては、どこを見ればいいか知っている人にしか見えない。
### `quest.school_lesson.done`
- ru before: Получил «четыре» за ответ, которого не помню. Учительница сказала: «Приходи ещё, тебе тут место всегда найдётся».
- ru after: Тихо сесть за последнюю парту не вышло: новеньких тут замечают сразу. В рюкзаке теперь тетрадь в клетку, и в ней пока ни строчки.
- en before: Got a B for an answer I don't remember giving. The teacher said: "Come again, there'll always be a place for you here."
- en after: Quietly sitting at the back didn't work: they spot a new boy here at once. There's a squared exercise book in my bag now, without a single line in it yet.
- ja before: 覚えていない答えで「良」をもらった。先生は言った。「また来なさい。あなたの席はいつでもあるから」
- ja after: 一番うしろの席にこっそり座る作戦は失敗だった。ここでは新入りはすぐ見つかる。かばんには方眼ノートが一冊。まだ一行も書いていない。
### `quest.t3_bowl.done`
- ru before: Зелёная, как море в хмурый день, с двумя синими крапинками, и один бок чуть выше другого. Мастерица сказала: «Она живая». Налью в неё чай.
- ru after: Налил в миску №7 первый чай. Пить из неё приходится двумя руками, и это, по-моему, правильно.
- en before: Green as the sea on a grey day, with two blue specks and one side a little higher than the other. The potter said: "It's alive." I'll pour tea into it.
- en after: I poured the first tea into bowl No. 7. You have to drink from it with both hands, and that seems right to me.
- ja before: 曇りの日の海みたいな緑で、青い点が二つ、片側がほんの少し高い。先生は言った。「この子は生きてるわ」。この鉢にお茶を注ごう。
- ja after: 7番の鉢に最初のお茶を注いだ。両手で持たないと飲めない。それでいいんだと思う。
### `quest.t3_fifth.done`
- ru before: Мы заняли второе место. На шкафчике №5 теперь моё имя, а у кассы мне оставили грамоту. Тренер сказал: «Ещё разок?». Кажется, я сказал «да».
- ru after: Грамоту за второе место мне оставили у кассы: «Пятому номеру, „Прибой-мл.“». Тренер спросил: «Ещё разок?» Кажется, я сказал «да».
- en before: We took second place. Locker No. 5 now has my name and a certificate is waiting for me at the till. The coach said: "One more time?" I think I said yes.
- en after: A certificate for second place was left for me at the till: "To number five, Surf Juniors." The coach asked: "One more time?" I think I said yes.
- ja before: 僕たちは二位になった。5番のロッカーには僕の名前がついて、受付には賞状が待っている。コーチは「もう一回やるか？」と言った。たぶん僕は「はい」と答えた。
- ja after: 受付に二位の賞状が置いてあった。「『プリボイ・ジュニア』五番どのへ」。コーチは「もう一回やるか？」と聞いた。たぶん僕は「はい」と答えた。
### `quest.t3_tomato.done`
- ru before: Акосуа открыла не сразу, понюхала помидор, как цветок, и сказала: «Розовое сердце. Агата сказала бы, что поздновато». Сунула мне свёрток вяленой рыбы: «С мола. Внучке передай привет».
- ru after: Первый помидор с крыши 3-03 отдан, как заведено. Свёрток вяленой рыбы пахнет молом, и я несу его наверх, в сад, вместе с приветом.
- en before: Akosua took a while to open, smelled the tomato like a flower and said: "Pink Heart. Agata would have said it's a bit late." She pushed a packet of dried fish into my hands: "From the mole. Give my love to the granddaughter."
- en after: The first tomato from the roof of 3-03 has gone where it should, as the custom says. The packet of dried fish smells of the mole, and I carry it up to the garden along with Akosua's love.
- ja before: アコスアはなかなか出てこなかった。トマトを花のように嗅いで言った。「ピンクのハートね。アガタなら、ちょっと遅いって言うわ」。そして干し魚の包みを押しつけた。「防波堤のよ。お孫さんによろしく」。
- ja after: 3-03の屋上の最初のトマトは、しきたりどおり届けた。干し魚の包みは防波堤の匂いがする。それを「よろしく」といっしょに、屋上の庭へ持って上がる。
### `quest.unit_herring.done`
- ru before: Рыбник посмотрел на креветку, на меня и сказал: «Тишина важнее». На мол я пойду завтра, когда клюёт на тишину.
- ru after: Двадцать пять рублей рыбника лежат у меня отдельно, «на леску». Завтра с утра — на мол, и ни слова: сельдь, говорят, клюёт на тишину.
- en before: The fishmonger looked at the shrimp, then at me, and said: "Silence matters more." I'll go to the pier tomorrow, when they bite on silence.
- en after: The fishmonger's twenty-five roubles are in a pocket of their own, "for line". Tomorrow morning, onto the pier, and not a word: herring, they say, bite on silence.
- ja before: 魚屋さんはエビを見て、僕を見て、「静けさのほうが大事だ」と言った。桟橋には明日行こう、魚が静けさに食いつくときに。
- ja after: 魚屋さんの二十五ルーブルは「釣り糸代」として別のポケットに入れてある。明日の朝は桟橋へ。ひと言もしゃべらない。ニシンは静けさに食いつくそうだ。
### `quest.wfair_weekend.done`
- ru before: Билет, полёт над набережной, яблоко и огни над морем. Хорошие получились выходные.
- ru after: Розовый билет я повесил на нитку: вот для чего была дырочка. Вертушка с ярмарки крутится у окна, а пальцы до сих пор пахнут карамелью.
- en before: A ticket, a flight over the promenade, an apple and the lights over the sea. A good weekend.
- en after: I hung the pink ticket on a thread: so that's what the hole was for. The pinwheel from the fair turns by the window, and my fingers still smell of caramel.
- ja before: 切符、遊歩道の上を飛んだこと、りんご飴、海の上の灯り。いい週末になった。
- ja after: ピンクの切符に糸を通してつるした。あの穴はこのためだったんだ。縁日のかざぐるまが窓辺で回っていて、指にはまだカラメルの匂いが残っている。
### `quest.wfair_weekend.ticket.log`
- ru (kept): Касса ярмарки — будка у входа, где висит афиша. Сначала билет: без него ни на одну карусель не пустят.
- en before: The fair's ticket booth is by the entrance, under the poster. A ticket first: no ride lets you on without one.
- en after: The fair's ticket office is the booth by the entrance, under the poster. A ticket first: no ride lets you on without one.
- ja (kept): 縁日の切符売り場は入口のポスターの下にある。まずは切符。切符がないと、どの乗り物にも乗せてもらえない。
### `diary.day.night_sky.plain.2`
- ru before: Ночное небо совсем не неподвижное. Если долго смотреть, оно всё время что-то делает.
- ru after: Нашёл Большую Медведицу без всякой карты. Ковш висит прямо над морем, будто собрался зачерпнуть.
- en before: The night sky isn't still at all. Look long enough and it's always up to something.
- en after: Found the Plough without any map. It hangs right over the sea, as if about to scoop some up.
- ja before: 夜空はぜんぜんじっとしていない。長く見てると、いつも何かしてる。
- ja after: 地図なしで北斗七星を見つけた。ひしゃくが海の真上にかかっていて、今にも水をすくいそうだった。
### `diary.day.ham.plain.2`
- ru before: Записал в чужой журнал связь своим почерком. Теперь где-то за морем знают, что я есть.
- ru after: Записал позывной на ладони, чтобы не потерять до журнала. Теперь где-то за морем знают, что я есть.
- en before: Wrote a contact into someone's log in my own hand. Somewhere across the sea they know I exist now.
- en after: Wrote a call sign on my palm so as not to lose it before the log. Somewhere across the sea they know I exist now.
- ja before: よその記録に、自分の字で交信を書いた。海のむこうのどこかで、僕がいることを知ってる人がいる。
- ja after: 日誌に書くまで忘れないよう、コールサインを手のひらに書いた。海のむこうのどこかで、僕がいることを知ってる人がいる。
### `diary.day.pump_room.plain.0`
- ru before: Пил минеральную воду из источника. На вкус железо и что-то тёплое.
- ru after: Пузырьки в минералке щекочут нос, как лимонад, только без сладкого. Отдыхающий рядом выпил свою кружку залпом и сморщился.
- en before: Drank mineral water from the spring. It tastes of iron and something warm.
- en after: The bubbles in the mineral water tickle your nose like lemonade, only not sweet. The guest beside me drank his mug in one go and screwed up his face.
- ja before: 泉のミネラルウォーターを飲んだ。鉄と、なにかあたたかい味がした。
- ja after: ミネラルウォーターの泡が鼻をくすぐる。レモネードみたいだけど、甘くない。となりの保養客は一気に飲みほして、顔をしかめた。
### `line.owner.birds_after.1`
- ru (kept): Голуби у двери притихли, а потом заворковали все разом. Кто-то кормил их с ладони. Я слышал.
- en before: The pigeons at the door went quiet for a while, then cooed all at once. Somebody fed them from the palm. I heard it.
- en after: The pigeons at the door went quiet for a while, then cooed all at once. Somebody fed them from their hand. I heard it.
- ja before: 戸口のハトがしばらく黙って、それから一斉に鳴き出した。誰かが手のひらから餌をやったな。聞こえた。
- ja after: 戸口のハトがしばらく黙って、それから一斉に鳴き出した。誰かが手のひらからえさをやったな。聞こえた。
### `line.kid_boy.stars_slept.1`
- ru (kept): Ты видел, как падали? Я заснул у окна. Мама говорит, я три штуки видел во сне. Во сне тоже считается.
- en (kept): Did you see them fall? I fell asleep at the window. Mum says I saw three in my sleep. Sleep counts too.
- ja before: 流れ星、見た？ぼく、窓のところで寝ちゃった。ママは、夢で三つ見たんだって。夢でもかぞえていいんだよ。
- ja after: 流れ星、見た？ぼく、窓のところで寝ちゃった。ママが言うには、ぼく、夢で三つ見たんだって。夢でもかぞえていいんだよ。
### `journal.heard.tyoma_stars_slept`
- ru before: Тёма проспал звездопад у окна, но уверяет, что три звезды видел во сне. Спорить я не стал.
- ru after: Тёма проспал звездопад у окна, но уверяет, что три звезды видел во сне. Я записал ему три.
- en before: Tyoma slept through the falling stars at his window, but insists he saw three in his sleep. I didn't argue.
- en after: Tyoma slept through the falling stars at his window, but insists he saw three in his sleep. I put him down for three.
- ja before: テョーマは窓辺で流れ星を寝過ごしたけど、夢で三つ見たと言いはっている。僕は言い返さなかった。
- ja after: テョーマは窓辺で流れ星を寝過ごしたけど、夢で三つ見たと言いはっている。僕は三つと書いておいた。
### `line.guy_a.sail_next_year.1`
- ru (kept): Видел, как вышли паруса? В следующем году запишусь в «Луч». Я так каждый год говорю. В этот раз точно. Как и каждый год.
- en (kept): Saw the sails go out? Next year I'm signing up for the Luch. I say that every year. This time I mean it. Like every year.
- ja before: 帆が出ていくの見た？来年は『ルーチ』に入るよ。毎年そう言ってる。今度こそ本気。毎年のことだけどな。
- ja after: 帆が出ていくの見た？来年は「ルーチ」に入るよ。毎年そう言ってる。今度こそ本気。毎年のことだけどな。
### `line.owner.spring_smell.1`
- ru (kept): От тебя пахнет источником. Железом и тёплым камнем. Кто-то пил воду в «Дружбе».
- en (kept): You smell of the spring. Iron and warm stone. Somebody's been drinking the water at the Druzhba.
- ja before: 泉のにおいがする。鉄と、あたたかい石のにおいだ。誰かが『ドルージバ』で水を飲んできたな。
- ja after: 泉のにおいがする。鉄と、あたたかい石のにおいだ。誰かが「ドルージバ」で水を飲んできたな。

## Questions for Dima

1. **Money with a quip.** Five endings hand the hero money with a one-word reason ("For line", "For salvage", "For the way
   back from the market", the keepers' fifteen, Nurlan's "you jump the queue"). Each is fine alone; read in a row they are
   one shape. Keep, or let some rewards arrive without a word?
2. **"73"** stays in three places (the capsule's done explains it, Gunnar's log, a diary line). Enough, or should it be
   the radio hams' running signature everywhere?
3. **Sanatorium name**: mineral_water says «Дружба» (ja 療養所「ドルージバ」) while the course and letters say «Корона»
   (still open from 2026-11-20). The owner's new line uses «Дружба».
4. **`maru_walk.done`** is still a rule list ("I can walk her any day, only not at night...") under the owner's new
   after-talk. A journal line with a moment of its own, and the rules moved to the stage log?
5. `photo_strip` and `school_lesson` both end on who the hero is (the boy in the prints "wants to ask something"; the school
   done now pays off the desc's back-desk wish instead of the amnesia, on purpose, so the two do not share a moral).

## Checks

`tools/check_localization.py` (baseline and after: 32107 keys, 0 problems), `tools/ui_text_fit.py` and `--ja` (23 widgets,
0 may not fit), `check_ui_glyphs.py` (taken from `origin/review-1222/batch10`, where it lives, run against this tree's
tables: 5 problems before and after, all pre-existing CJK in other keys: 簀 繡 蠟 颶), `tools/check_quest_talk.py` (254, 0),
`tools/city/interiors.py --check` (ok; a rerun changes only the three city tables), `tools/daylog/build_daylog.py --check`
and `tools/daylog/run.sh` (ok), `tools/questsim/run.sh` (17 ok), `tools/check_quest_walk.py` (8 ok, no stale allow lines).
`git diff origin/interact-1222-r15 --stat`: 14 string sources, `tools/daylog/content.py`, the regenerated city and diary
tables, the hand-written quests table, this doc.
