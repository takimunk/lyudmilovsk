# Icon backlog: the 49 items with no pocket icon (2026-12-05)

**Closed 2026-12-11 on the Mac (branch mac-debts-1211):** all 49 cut, sketched and imported; `check_data` 0 problems.
B and C cut from their paid grids (the kite dragon from the bottom-right cell), D generated as `design/icons_1127/sheet_5.json`
(job `faba389f…`, 0.75 credits) with the row 1 right ticket kept and the spare cell dropped. The rest of this page is the plan as it was.

`python3 tools/check_data.py` reports one problem: 49 items have no `/Game/Inventory/Localized/ru/T_Icon_<id>`, so the
pocket shows a grey square. This is the plan to close it. **Nothing here has been generated for this doc.** A new paid
generation needs Dima's OK (the `game-assets` skill).

Most of the 49 have their pictures already. They are paid for and just never got cut or imported:

| Group | Items | State | What it costs |
|---|---|---|---|
| A. Restaurant menu | 26 `rs_*` | jpg cut (`textures/localized/ru/icon_rs_*.jpg`, from `design/restaurant/icons_grid.json`), no uasset, no diary sketch | nothing: import only |
| B. Yacht school | 12 | 4x3 grid **generated** 2026-11-28 (`tools/sailing/icon_grids.json`, job `36fde753…`), never downloaded or cut | nothing: download + cut + import |
| C. Kites | 3 | 2x2 grid **generated** 2026-11-28 (`design/kites/icon_kites_grid_2.json`, job `2d5b828e…`), never downloaded or cut | nothing: download + cut + import |
| D. Cruise ship and odds | 8 | prompt in `localization/assets.json` only, no picture | **one 3x3 sheet, about 1 credit** (the earlier sheets cost 1 each): needs Dima's OK |

The house icon style is the one in `design/city_goods/icons_city_4.json` and `design/icons_1127/sheet_*.json`. One object
per cell, centred and filling most of the cell, softly lit from the upper left, painterly realistic, on a plain dark
warm-grey cloth background with a faint vignette. Every cell has the same scale, with no borders, no text and no logos.
The goods are from a 1970s-80s Soviet seaside town, with no real brands.

## Items

Kinds are from `LyudInventory.cpp` `MakeDefs`. "Wear/Hand" and "Wear/Outer" are worn items with their slot. "Used in"
lists the main data that hands out, sells or asks for the item.

### A. Restaurant menu (26): picture exists, import only

Sold in the restaurant (`Content/Restaurant/menu.json`). Most of them are also festival dishes
(`Content/PeopleData/festivals.json`), and some are animal treats (`AnimalFriends.cpp`). The pictures come from the
restaurant's 4x4 grid. The cell prompts are in `design/restaurant/icons_grid.json`.

| id | ru | en | kind | icon (short; restaurant set: white china, thin amber band) |
|---|---|---|---|---|
| rs_baltic_fish | Балтийская рыбная тарелка | Baltic fish plate | Food | sprats on rye, smoked salmon fan, smoked eel, lemon |
| rs_blini_caviar | Блины с красной икрой | Blini with red caviar | Food | folded blini with red caviar |
| rs_borscht | Борщ со сметаной | Borscht with sour cream | Food | bowl of red borscht, spoon of sour cream |
| rs_bread | Хлебная корзинка | Bread basket | Food | wicker basket of sliced rye and white bread |
| rs_coffee | Кофе | Coffee | Drink | cup of black coffee on a saucer |
| rs_draniki | Драники | Draniki | Food | potato pancakes with sour cream |
| rs_fest_kulebyaka | Кулебяка | Kulebyaka | Food | sliced layered fish pie |
| rs_fest_sbiten | Сбитень | Sbiten | Drink | steaming honey-spice drink in a glass mug |
| rs_fest_ukha | Уха праздничная | Festival ukha | Food | clear fish soup in a tureen bowl |
| rs_fried_flounder | Камбала жареная | Pan-fried flounder | Food | whole fried flounder, lemon |
| rs_golubtsy | Голубцы | Golubtsy | Food | cabbage rolls in tomato sauce |
| rs_khachapuri | Хачапури по-аджарски | Adjarian khachapuri | Food | boat-shaped cheese bread, egg yolk |
| rs_medovik | Медовик | Medovik honey cake | Food | slice of layered honey cake |
| rs_mors | Клюквенный морс | Cranberry mors | Drink | glass of dark-red cranberry drink |
| rs_olivier | Салат «Оливье» | Olivier salad | Food | bowl of Olivier salad |
| rs_pasta | Тальятелле в сливочном соусе | Tagliatelle in cream sauce | Food | plate of tagliatelle in cream sauce |
| rs_pelmeni | Пельмени | Pelmeni | Food | bowl of pelmeni with butter and dill |
| rs_plombir | Пломбир в креманке | Plombir ice cream | Food | three plombir scoops, wafer, berry sauce, steel coupe on a stem |
| rs_ramen | Рамэн | Ramen | Food | bowl of ramen |
| rs_shashlik | Шашлык | Shashlik | Food | skewers of grilled meat, onion rings |
| rs_solyanka | Солянка сборная мясная | Meat solyanka | Food | bowl of solyanka, olive and lemon |
| rs_steak | Стейк с картофелем | Steak with potatoes | Food | steak with fried potatoes |
| rs_sushi_set | Сет суши | Sushi set | Food | board of sushi pieces |
| rs_syrniki | Сырники | Syrniki | Food | curd pancakes with jam |
| rs_tea | Чай в подстаканнике | Tea in a glass holder | Drink | tea glass in a metal podstakannik |
| rs_water | Вода | Water | Drink | glass carafe of water and a filled tumbler |

### B. Yacht school (12): grid generated, never downloaded

Items of the Luch dinghy school (`Content/City/sailing.json`, `sailing_boathouse.json`) and its quests
(`tools/city/content/x_sailing_quests.json` -> `Content/UI/quests.json`). The cell order and prompt are in
`tools/sailing/icon_grids.json` (4 columns x 3 rows, `gpt_image_2_6`, 1.75 credits, already spent).

| cell | id | ru | en | kind | icon |
|---|---|---|---|---|---|
| r1c1 | sail_card | Членская книжка «Луча» | Luch membership book | Misc | small dark-blue cloth booklet, one thin gold diagonal ray embossed |
| r1c2 | life_jacket | Спасательный жилет | Life jacket | Wear/Outer | orange foam life jacket, three black buckled straps |
| r1c3 | sail_gloves | Яхтенные перчатки | Sailing gloves | Misc | fingerless sailing gloves, worn leather palms |
| r1c4 | knot_cord | Шнур для узлов | Knot cord | Misc | coil of cream braided cord, bowline loop at one end |
| r2c1 | bailer | Черпак | Bailer | Misc | bailer scoop cut from a red plastic canister |
| r2c2 | sail_pennant | Вымпел школы «Луч» | Luch school pennant | Misc | white triangular pennant, one gold ray from the hoist |
| r2c3 | sail_book | «Школа яхтенного рулевого» | "The Young Helmsman's School" | Misc | pocket book in dark-blue oilcloth, tiny white sail on it |
| r2c4 | brass_screws | Латунные шурупы | Brass screws | Misc | twisted brown paper cone spilling brass wood screws |
| r3c1 | yacht_varnish | Яхтный лак | Yacht varnish | Misc | small tin of amber varnish, wire handle, a drip down its side |
| r3c2 | lucky_whistle | Счастливый свисток | Lucky whistle | Misc | yellow plastic toy whistle on a string, one edge chewed |
| r3c3 | bottle_letter | Бутылка с письмом | Message in a bottle | Misc | green bottle crusted with barnacles, red wax seal, rolled paper inside |
| r3c4 | race_mark | Гоночный знак (сдутый) | Race mark (deflated) | Misc | slumped orange inflatable buoy, sand and seaweed on it |

### C. Kites (3): grid generated, never downloaded

Sold at the kite counter (`tools/city/content/counters.json`) and flown by `LyudKite.cpp`. Kind is Wear/Hand. The grid is
2x2 (`design/kites/icon_kites_grid_2.json`). The dragon has both bottom cells: keep the better one.

| cell | id | ru | en | kind | icon |
|---|---|---|---|---|---|
| top left | kite_delta | Змей-дельта | Delta kite | Wear/Hand | wide orange ripstop delta, one pale-yellow stripe, wooden spars, line reel beside it |
| top right | kite_stunt | Пилотажный змей | Stunt kite | Wear/Hand | swept teal-and-white two-line kite, coiled lines, two padded wrist handles |
| bottom (pick one) | kite_dragon | Змей-дракон | Dragon kite | Wear/Hand | painted crimson-and-gold dragon head, long crimson tail curled in loops, reel |

### D. Cruise ship and odds (8): to generate, one 3x3 sheet, needs Dima's OK

The motor ship's tickets and souvenirs (`Content/Cruise/cruise.json`, `LyudCruise.cpp`, `tools/city/content/x_ship.json`,
`x_ship_saloon.json`), plus the yard keeper's whistle from quest `tq3_whistle`. Each item's own words are already
`icon_<id>.prompt` in `localization/assets.json`.

| cell | id | ru | en | kind | used in | icon |
|---|---|---|---|---|---|---|
| r1 left | cruise_ticket | Билет на теплоход | Ship ticket | Misc | the cruise (`cruise.json`, `x_ship.json`), checked at boarding | long pale-blue paper steamship ticket, perforated counterfoil, small sun-disc emblem, blue wave stripe along the edge |
| r1 middle | cruise_ticket_hold | Билет на теплоход (трюмная каюта) | Ship ticket (hold cabin) | Misc | the cruise, the cheapest cabin | the same ticket in pale buff paper, plain brown stripe, slightly creased |
| r1 right | cruise_ticket_lux | Билет на теплоход (люкс) | Ship ticket (de luxe) | Misc | the cruise, the de-luxe cabin | the same ticket as crisp cream card, gold sun disc, thin gold border |
| r2 left | cabin_key | Ключ от каюты | Cabin key | Misc | handed out on boarding (`LyudCruise.cpp`) | old brass key on a short chain, heavy pear-shaped varnished wooden fob, small round brass number plate |
| r2 middle | cruise_diploma | Диплом морехода | Seafarer's diploma | Misc | the ship saloon (`x_ship_saloon.json`) | cream diploma sheet, ornamental blue rope-and-anchor border, round seal with a sun disc, a small white motor ship drawn at the top, an ink signature |
| r2 right | ship_postcard | Открытка с теплоходом | Postcard of the ship | Misc | a quest reward; the ship (`x_ship.json`, `LyudCruise.cpp`) | vintage postcard of a white two-deck motor ship with a yellow sun disc on its funnel band, at anchor on a calm sea, stamp corner showing |
| r3 left | milk_cocktail | Молочный коктейль «Полдень» | Noon milk cocktail | Drink | the ship saloon (`x_ship_saloon.json`); a quest | tall ribbed glass of pale apricot milk cocktail, thick foam to the brim, striped paper straw, small nickel shaker beside it |
| r3 middle | keeper_whistle | Свисток дворника | Yard keeper's whistle | Misc | quest `tq3_whistle` (`quests.json`, `quest_scenes.json`) | small nickel-plated pea whistle on a loop of faded cord, a damp yellow birch leaf stuck to it |
| r3 right | (spare) cruise_ticket_lux, take 2 | | | | | a second take of the de-luxe ticket, a little turned, so the three tickets can be told apart at pocket size; keep whichever reads better |

The three tickets share one shape on purpose. Their colour (blue, buff, cream and gold) is what tells them apart, so look
at them side by side in the pocket before committing.

**Sheet prompt** (`design/icons_1127/sheet_5.json`, same service, model and wording as sheets 1-4):

- service `higgsfield MCP`, tool `generate_image_batch`, model `gpt_image_2_5`
- arguments: `aspect_ratio 1:1`, `resolution 2k`, `quality medium`
- run `get_cost: true` first, and check `balance`
- `cells_row_major: ["cruise_ticket", "cruise_ticket_hold", "cruise_ticket_lux", "cabin_key", "cruise_diploma",
  "ship_postcard", "milk_cocktail", "keeper_whistle", "cruise_ticket_lux_alt"]`

> Nine inventory icons for a moody adventure game, arranged as a 3 by 3 grid of equal square cells on one picture: in
> every cell one object centred and filling most of the cell, softly lit from the upper left, painterly realistic style,
> plain dark warm-grey cloth background with a faint vignette, the same background and the same scale in every cell
> (every object drawn at the same icon size, as large as the cell allows with a margin), no borders, frames or lines
> between the cells, nothing crossing a cell edge, exactly one object or one small group per cell, no text, letters,
> numbers or logos anywhere, not even on the objects. Things of a 1970s-80s Soviet seaside town and its white passenger
> motor ship, no real brands. Row 1, left: a long pale blue paper steamship ticket with a perforated counterfoil, a small
> printed sun disc emblem and a blue wave stripe along the edge. Row 1, middle: the same long steamship ticket in pale buff
> paper with a plain brown stripe along the edge, slightly creased. Row 1, right: the same long steamship ticket as crisp
> new cream card with a gold sun disc emblem and a thin gold border. Row 2, left: an old brass cabin key on a short chain
> with a heavy pear-shaped varnished wooden fob and a small round brass number plate on the fob. Row 2, middle: a cream
> paper diploma sheet with an ornamental blue border of ropes and anchors, a round seal with a sun disc, a small drawing
> of a white motor ship at the top and a curling ink signature at the bottom. Row 2, right: a vintage picture postcard of
> a small white two-deck passenger motor ship with a yellow sun disc on its funnel band, at anchor on a calm sea, a postage
> stamp corner showing. Row 3, left: a tall ribbed glass of pale apricot milk cocktail with thick foam to the brim, a
> striped paper straw, a small nickel-plated shaker beside it. Row 3, middle: a small nickel-plated pea whistle on a short
> loop of faded cord, a damp yellow birch leaf stuck to it. Row 3, right: the cream and gold steamship ticket again, turned
> slightly, lying on a corner.

If the generation runs in the cloud, write the sidecar there (service, tool, every argument, job id, output URL, credits,
date, `cells_row_major`). The cloud box cannot reach Higgsfield's CDN, so the cutting happens on the Mac (below).
`tools/icons_from_sheets.py` writes `icon_cruise_ticket_lux_alt.jpg` for the spare cell. Keep the better ticket as
`icon_cruise_ticket_lux.jpg` and delete the other.

## Running it (on the Mac, the cloud box cannot reach the CDN)

1. **B, yacht school** (no spend):
   `python3 tools/sailing/icons.py icons_sailing 36fde753-1624-40de-ae9f-988819b15f9c <output_url from tools/sailing/icon_grids.json>`.
   This downloads the grid to `design/sailing/`, writes the sidecar and sha256, and cuts the 12 cells into
   `textures/localized/ru/icon_<id>.jpg`. Check that the `icon_<id>` entries for these 12 land in
   `localization/assets.json`: `check_localization` currently flags `sail_pennant` and `yacht_varnish` for missing entries.
2. **C, kites** (no spend): follow the `todo` in `design/kites/icon_kites_grid_2.json`. Download `output_url` as
   `design/kites/icon_kites_grid_2.png`, fill in the sha256, then cut 2x2 with `tools/characters/cut_grid.py` into
   `icon_kite_delta|kite_stunt|kite_dragon.jpg`, each with a sidecar like `icon_kite_box.json`. For the dragon, pick the
   better bottom cell.
3. **D, ship** (only after Dima's OK): generate `sheet_5` as above, write the sidecar, then `python3 tools/icons_from_sheets.py`.
4. **All four groups**: look at every icon, then make the diary sketches:
   `python3 tools/ui_diary_icons.py <the 49 ids>`. Then import, with the same id list for both scripts:
   `ICONS=icon_a,icon_b,... UnrealEditor-Cmd Lyudmilovsk.uproject -run=pythonscript -script=unreal/scripts/import_hall_assets.py`
   and the same `ICONS=...` with `import_diary_assets.py`. Group A only needs this step, since its jpgs are already
   committed.
5. Commit the jpgs, their sidecars and the uassets. Re-run `python3 tools/check_data.py`: the `icons` problem should be
   gone.
