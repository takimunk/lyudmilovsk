"""The words of the film camera's own interface (docs/photo.md), Russian first: the finder, the film, the studio's
counter, the darkroom, the album. Writes tools/photo/strings/ui.json; tools/photo/strings.py then builds the game's
tables. The studio's shop, the quest and the stamps are city words (tools/city/content/strings/photo.json).

    python3 tools/photo/strings_src.py"""
import json
import os

S = {}


def t(key, ru, en, ja):
    assert key not in S, key
    S[key] = {"ru": ru, "en": en, "ja": ja}


t("ui.photo.loaded", "Плёнка заряжена: 36 кадров.", "Film loaded: 36 frames.", "フィルムを入れた。36枚。")
t("ui.photo.no_film", "В аппарате нет плёнки.", "There is no film in the camera.", "カメラにフィルムがない。")
t("ui.photo.film_end", "Плёнка кончилась. R — перемотать.", "The film is finished. R to rewind.", "フィルムが終わった。Rで巻き戻す。")
t("ui.photo.rewind.nothing", "Перематывать нечего.", "Nothing to rewind.", "巻き戻すものがない。")
t("ui.photo.rewound", "Плёнка перемотана и вынута. Отснятых плёнок в кармане: {0}.", "The film is rewound and out. Exposed films in the pocket: {0}.",
  "フィルムを巻き戻して取り出した。撮影済みフィルム：{0}本。")
t("ui.photo.focus.inf", "∞", "∞", "∞")
t("ui.photo.focus.m", "{0} м", "{0} m", "{0} m")
t("ui.photo.finder", "резкость {0}   ·   кадр {1} из {2}", "focus {0}   ·   frame {1} of {2}", "ピント {0}   ·   {2}枚中{1}枚")
t("ui.photo.finder.no_film", "резкость {0}   ·   плёнки нет", "focus {0}   ·   no film", "ピント {0}   ·   フィルムなし")

t("ui.photo.studio.prints", "Отпечатки готовы: {0}. Они в альбоме (P).", "The prints are ready: {0}. They are in the album (P).", "プリントができた：{0}枚。アルバム（P）に入れた。")
t("ui.photo.studio.taken", "Плёнок сдано: {0}, {1} руб. Будет готово завтра к десяти утра.", "Films handed in: {0}, {1} rub. Ready tomorrow by ten in the morning.",
  "フィルムを{0}本預けた。{1}ルーブル。明日の朝10時にできあがる。")
t("ui.photo.studio.no_money", "Проявка стоит {0} руб. Столько нет.", "Developing costs {0} rub. You don't have that much.", "現像は{0}ルーブル。お金が足りない。")
t("ui.photo.studio.wait", "Плёнки ещё в работе. Будут готовы к десяти утра.", "The films are still being done. Ready by ten in the morning.", "フィルムはまだ現像中。朝10時にできあがる。")
t("ui.photo.studio.nothing", "Сдавать нечего: отснятых плёнок нет.", "Nothing to hand in: no exposed films.", "預けるものがない。撮影済みのフィルムがない。")

t("ui.photo.dark.nothing", "Проявлять нечего: отснятых плёнок нет.", "Nothing to develop: no exposed films.", "現像するものがない。撮影済みのフィルムがない。")
t("ui.photo.dark.bath.0", "Проявитель", "Developer", "現像液")
t("ui.photo.dark.bath.1", "Стоп-ванна", "Stop bath", "停止液")
t("ui.photo.dark.bath.2", "Фиксаж", "Fixer", "定着液")
t("ui.photo.dark.seconds", "{0} с   (нужно {1})", "{0} s   (needs {1})", "{0} 秒   （目安 {1}）")
t("ui.photo.dark.bath.3", "Сушится на верёвке", "Hung on the line to dry", "ひもに吊るして乾かしている")
t("ui.photo.dark.hint.0", "Смотрите, как проступает снимок. E — вынуть, когда он готов   ·   Esc — выйти", "Watch the picture come up. E takes it out when it's ready   ·   Esc leaves", "像が浮かんでくるのを見て、できたらEで引き上げる　Esc：やめる")
t("ui.photo.dark.hint.1", "Несколько секунд, чтобы остановить проявку. E — дальше", "A few seconds to stop the developing. E moves on", "数秒で現像を止める。E：次へ")
t("ui.photo.dark.hint.2", "Фиксаж закрепит снимок на свету. E — вынуть", "The fixer makes it safe in the light. E takes it out", "定着液で光に強くする。E：引き上げる")
t("ui.photo.dark.cancel", "Плёнка осталась в кармане: проявите её в другой раз.", "The film is still in your pocket: develop it another time.", "フィルムはポケットに残した。また今度現像しよう。")
t("ui.photo.dark.tip.0.long", "В проявителе передержали: снимок ушёл в черноту. Вынимайте, как только он проступит.", "Too long in the developer: the picture went dark. Take it out as soon as it has come up.", "現像液に長く入れすぎて、像が黒くなった。浮かんだらすぐ引き上げよう。")
t("ui.photo.dark.tip.0.short", "Из проявителя вынули рано: снимок не успел проступить. Дайте ему время.", "Out of the developer too soon: the picture hadn't come up. Give it time.", "現像液から早く出しすぎて、像が出きらなかった。もう少し待とう。")
t("ui.photo.dark.tip.1.long", "Стоп-ванна держит недолго: несколько секунд, и дальше.", "The stop bath is short: a few seconds and on.", "停止液は短くていい。数秒で次へ。")
t("ui.photo.dark.tip.1.short", "Стоп-ванну проскочили: проявка шла дальше. Подержите там пару секунд.", "The stop bath was skipped past: the developing went on. Leave it there a couple of seconds.", "停止液をすぐ通りすぎて、現像が止まらなかった。数秒は入れておこう。")
t("ui.photo.dark.tip.2.long", "В фиксаже передержали: отпечатки побледнели. Хватит и положенного.", "Too long in the fixer: the prints bleached. The time it says is enough.", "定着液に長すぎて、プリントが色あせた。目安の時間で十分。")
t("ui.photo.dark.tip.2.short", "Фиксаж не успел: снимки потемнели на свету. Дайте ему досидеть.", "The fixer hadn't finished: the prints darkened in the light. Let it run its time.", "定着が足りず、光でプリントが暗くなった。時間いっぱい入れておこう。")
t("ui.photo.dark.done", "Плёнка проявлена, отпечатки высохли: {0}. Они в альбоме (P).", "The film is developed, the prints are dry: {0}. They are in the album (P).",
  "現像できた。乾いたプリントは{0}枚。アルバム（P）に入れた。")
t("ui.photo.dark.pale", "Плёнка проявлена кое-как, отпечатки вышли серые: {0}.", "The film came out so-so, the prints are grey: {0}.", "現像はいまひとつ。プリントは灰色っぽい：{0}枚。")
t("ui.photo.dark.ruined", "Плёнка испорчена: на ней ничего не вышло.", "The film is ruined: nothing came out on it.", "フィルムをだめにした。何も写っていない。")

t("ui.photo.album.title", "Альбом", "Album", "アルバム")
t("ui.photo.album.empty", "Пока ни одного отпечатка.", "Not a single print yet.", "プリントはまだ一枚もない。")
t("ui.photo.album.keys", "A, D — листать   ·   P — закрыть", "A, D — turn pages   ·   P — close", "A・D：ページをめくる　P：閉じる")
t("ui.photo.album.page", "{0} / {1}", "{0} / {1}", "{0} / {1}")
t("ui.photo.album.caption", "{0}, {1}", "{0}, {1}", "{0}　{1}")
t("ui.photo.album.nowhere", "где-то в пути", "somewhere on the way", "どこかの道で")

# the photo club's monthly contest (docs/photo.md "The contest"); {0} of the theme lines is a theme's name below
t("ui.photo.contest.theme.sea", "«Море»", "“The Sea”", "「海」")
t("ui.photo.contest.theme.birds", "«Птицы»", "“Birds”", "「鳥」")
t("ui.photo.contest.theme.work", "«Люди за работой»", "“People at Work”", "「働く人びと」")
t("ui.photo.contest.theme.festival", "«Праздник»", "“The Festival”", "「祭り」")
t("ui.photo.contest.no_prints", "Тема месяца — {0}. Отпечатки принимают до {1}-го числа, а в альбоме пока пусто.",
  "This month's theme is {0}. Prints are taken until the {1}th, and the album is still empty.",
  "今月のテーマは{0}。プリントの受付は{1}日まで。アルバムはまだ空だ。")
t("ui.photo.contest.pick.title", "На конкурс: {0}", "For the contest: {0}", "コンテストに出す：{0}")
t("ui.photo.contest.pick.caption", "[{0}]  {1}", "[{0}]  {1}", "[{0}]  {1}")
t("ui.photo.contest.pick.keys", "1–4 — отдать этот отпечаток   ·   A, D — листать   ·   P — не сейчас",
  "1–4 — hand in that print   ·   A, D — turn pages   ·   P — not now", "1〜4：そのプリントを出す　A・D：ページをめくる　P：やめておく")
t("ui.photo.contest.entered", "Отпечаток опустили в ящик конкурса. Жюри соберётся {0}-го числа.",
  "The print is in the contest box. The jury sits on the {0}th.", "プリントをコンテストの箱に入れた。審査は{0}日。")
t("ui.photo.contest.wait", "Отпечаток уже в ящике. Жюри соберётся {0}-го числа.", "The print is already in the box. The jury sits on the {0}th.",
  "プリントはもう箱の中。審査は{0}日。")
t("ui.photo.contest.closed", "Приём на этот месяц окончен. Тема следующего — {0}.", "Entries for this month are closed. Next month's theme is {0}.",
  "今月の受付は終わった。来月のテーマは{0}。")
t("ui.photo.contest.won", "Конкурс {0}: первое место! Приз {2} руб., отпечаток повесили на стену клуба.",
  "The {0} contest: first place! The prize is {2} rub., and the print hangs on the club's wall.",
  "コンテスト{0}：1位！賞金{2}ルーブル。プリントはクラブの壁に飾られた。")
t("ui.photo.contest.prize", "Конкурс {0}: {1}-е место. Приз {2} руб., отпечаток повесили на стену клуба.",
  "The {0} contest: place {1}. The prize is {2} rub., and the print hangs on the club's wall.",
  "コンテスト{0}：{1}位。賞金{2}ルーブル。プリントはクラブの壁に飾られた。")
t("ui.photo.contest.placed", "Конкурс {0}: {1}-е место из {2}. Жюри советует: ближе к теме, резче, и снимать при низком солнце.",
  "The {0} contest: place {1} of {2}. The jury's advice: closer to the theme, sharper, and shoot when the sun is low.",
  "コンテスト{0}：{2}人中{1}位。審査員の助言：テーマに近く、もっとシャープに、日の低い時間に撮ること。")
t("ui.photo.contest.wall.title", "Стена фотоклуба", "The photo club's wall", "写真クラブの壁")
t("ui.photo.contest.wall.caption", "{0}-е место, {1}. {2}", "Place {0}, {1}. {2}", "{0}位　{1}　{2}")
t("ui.photo.contest.wall.empty", "Твоих отпечатков здесь пока нет.", "None of your prints hang here yet.", "ここにはまだ自分のプリントがない。")

# the weekend fair's photo board (docs/weekend_fair.md "Photographs"): a passer-by takes the hero with his own camera
t("ui.photo.pose.no_camera", "Сняться в стенде можно своим аппаратом: прохожий щёлкнет. Аппарата нет.",
  "Anyone will take you in the board with your own camera. You have none.", "自分のカメラがあれば、通りがかりの人が撮ってくれる。カメラがない。")
t("ui.photo.pose.smile", "Прохожий берёт твой аппарат: «Улыбочку!»", "A passer-by takes your camera: \"Smile!\"", "通りがかりの人がカメラを受け取った。「はい、笑って！」")
t("ui.photo.pose.taken", "Щёлк! Кадр в аппарате, осталось {0}. Прохожий возвращает аппарат.",
  "Click! The frame is on the film, {0} left. The passer-by hands the camera back.", "カシャ！フィルムに一枚。残り{0}枚。カメラが返ってきた。")
t("dev.action.photo.contest", "Ящик фотоконкурса", "The photo contest box", "写真コンテストの箱")
t("dev.action.photo.wall", "Стена фотоклуба", "The photo club's wall", "写真クラブの壁")
t("dev.group.photo", "Фотоаппарат", "Camera", "カメラ")
t("dev.action.photo.give", "Дать фотоаппарат, 3 плёнки и 200 руб.", "Give a camera, 3 films and 200 roubles", "カメラ、フィルム3本、200ルーブルをもらう")
t("dev.action.photo.develop", "Проявить все плёнки сейчас", "Develop every film now", "すべてのフィルムを今すぐ現像")
t("dev.action.photo.album", "Открыть альбом", "Open the album", "アルバムを開く")

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "strings", "ui.json")
with open(out, "w", encoding="utf-8") as f:
    json.dump(S, f, ensure_ascii=False, indent=1, sort_keys=True)
    f.write("\n")
print("ui.json: %d keys" % len(S))
