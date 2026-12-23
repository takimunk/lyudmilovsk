# Town interiors: things to do inside the buildings

The town's buildings ([city_buildings.md](city_buildings.md)) have rooms the hero can walk into. This page is the
contract between the three parts that make those rooms alive: the furniture (Blender kit), the data (what each thing
is and does) and the game code (`ULyudCityThings`). The work list is [city_backlog.md](city_backlog.md).

## 1. Furniture and things (Blender)

* `blender/city/interior_kit.py`: the shared furniture kit for all building modules (chairs, tables, shelves with
  books, counters, beds, lamps, rugs, posters, plants, kitchen and shop fittings, pianos, arcade cabinets, gym
  gear...). Building modules call it instead of drawing boxes by hand. Old helpers (`_furn1.py`, `furn_int2.py`,
  `furn_int3.py`) stay for the code that uses them.
* `CT_Atlas`: one material slot with a picture atlas (`textures/city/atlas_D.jpg`, drawn by `tools/city/atlas.py`
  with Pillow, no paid generation): book spines, posters, paintings, signs, labels, rugs, screens, clock faces, notice
  boards, menus. The kit maps UVs into named atlas cells (`interior_kit.ATLAS`).
* Collision: furniture goes to `B.detail` (no collision) by default. Anything the hero or a townsperson would walk
  through and that is taller than 0.5 m and wider than 0.4 m (counters, shelves, tables, beds, pianos) ALSO gets one
  simple box in the shell (`B.m`), slightly smaller than the visible object, so nobody walks through it. Chairs, stools,
  plants and small props never block.
* Budget per building: interior furniture adds at most ~25k triangles to `detail`; lamps stay within the number the
  type already has plus 6 (the game shows at most 24 at once, `lyud.City.LampBudget`).
* A thing the hero can use is declared in the building module with `B.thing(id, kind, pos, yaw, **props)`
  (`citykit.Building.thing`), exported as `"things"` in `blender/export/city/<type>.json`. `pos` is the point the
  hero looks at (the middle of the object, building frame, metres), `yaw` the way the object faces (kit convention:
  0 = toward the street, -y; 90 = +x), ids are unique inside the building and stable (`hall_piano`, `desk_2`).
* Preview without Unreal: `python3 blender/city/shoot_interior.py -- <type> --auto 4 --top 0,2.6` (Cycles, about 40 s
  a shot on 4 cores; look at every shot before calling a room done: floating furniture, things in walls, stretched
  UVs, z-fighting, doors blocked).
* Windows from inside: `B.window` also puts a room-side card facing in (`CT_WindowIn`: a bright daylight pane by day,
  dark blue at night, after the sun; it lights nothing, so keep lighting rooms with `B.lamp`). Nothing to do in a
  module: every window gets one (`B.inside_windows`, [city_buildings.md](city_buildings.md#windows-and-lights)). Do not
  draw your own glowing panes behind windows; leave the wall's inner face open at the window so the card shows.

### Promenade units

The 32 shop units of the seawall W1 (`promenade_units` in the plan, W1-U01..32) are rooms behind the wall's face:
`blender/city/buildings/promenade_unit.py`, one type with 12 `VARIANTS` (cafe, fish, rental, workshop, dumplings,
souvenirs, bakery, photo, barber, books, beer, pasty -> `promenade_unit__<variant>`), the variant of a unit by its name in
one place: `tools/city_plan.py` `UNIT_VARIANTS` (written into the plan as `variant`, with `front`/`front_ue`: the bay's
middle on the face at the promenade's level, the room's origin; `door` stays the point 0.6 m before the doorway). Its
staff come from the same file (`UNIT_STAFF_BY_NAME`, equal to town_life's table), so a counter's role is someone who
really works there.

* Levels: T1 is only 3.3 m over the promenade. The room's floor is the promenade (+2 cm), its ceiling 3.0 m, slab to
  3.25 under the block's top at 3.32; inside 9.7 x 6.0 m (y 0.40..6.40 behind the face; the face's reveals are 0.28 deep).
  For the room to fit, W1's landscape stays level with the promenade under it and steps up to T1 at 7.9..8.3 m behind the
  face (`city_plan.W1_RAMP_START`, `W1_RAMP`), and W1's block is 9.5 m deep (`W1_DEPTH`) so the step stays hidden.
* `tools/city_mesh.py` leaves a unit's doorway open (no door panel, a concrete threshold, the plinth cut) and keeps the
  shop window's glass (`W1-Uxx-w1`, lit by `ALyudCityWindows`); from inside, the window hole looks out through it.
* Shop windows: the glass is see-through (`city_mesh.ALPHA`: `City_ShopGlass` at 0.22, written by `world_mesh.py` as glTF
  `alphaMode: BLEND`; take the entry out for the old opaque card), so from the promenade one looks into the real room,
  lit by its own pendant while the unit is open. From far the lit pane of `ALyudCityWindows` still covers it (one instance,
  no room to draw); within `lyud.CityWindows.RoomDistance` (45 m, 6 m of slack, 0 = never) of the viewer the pane is put
  away. Checked with the windows every 2 s, never per frame. Not yet seen in the engine: if Interchange's translucent
  glTF material sorts badly against the room, set the alpha to 1 and the distance to 0 and it is as before.
* `unreal/scripts/import_city.py place` puts an `ALyudCityBuilding` per unit (`place_units`: at `front`, yaw like a plot,
  tags City/NoGrass/NoTree/Roof, lamp hours from the unit's staff, no door actor).
* Each dressing declares its things with stable ids, the same in every unit of a trade (`cafe_bar`, `fish_counter`,
  `barber_chair_1`, `shelf_birds`, `photo_booth`, `photo_stool`, `darts`...); rules may name them `promenade_unit/<id>`.
  Spots: `staff_<role>[_n]` (kind `work`) where each role stands, `counter` where a customer is served, `stand`/`seat`
  for visitors; `tools/town/town_life.py` (`unit_room`) makes a built unit a walked interior: staff at their spots, in
  by the doorway (`path`: 1.2 m inside).
* One lit pendant per room (`B.lamp`), the other fixtures unlit; a sign over the window outside where the atlas has
  the trade's word (`sign_buffet`, `sign_canteen`, `sign_bread`, `sign_books`, `sign_barber`, `sign_photo`).
* Preview: `python3 blender/city/shoot_interior.py -- promenade_unit:<variant> --cam 4.4,0.8,1.65,232,-12 --lens 15`
  (from inside the doorway across the room).

### Thing kinds

| kind | What it is | Props |
|---|---|---|
| `seat` | a chair, bench, sofa, stool the hero can sit on | `height` (seat surface over the floor, m) |
| `bed` | a bed or couch to lie down on (rest, pass time) | `height` |
| `shelf` | a bookshelf, magazine rack, record crate: browse and read | `topic` (free word: `birds`, `sea`, `science`, `poetry`, `kids`, `local`, `music`...) |
| `board` | a notice board, timetable, poster wall, exhibit plaque, painting: read or look | `topic` |
| `counter` | where a member of staff serves (shop, ticket office, reception, bar, cloakroom) | `role` (the staff role standing there), `service` (free word: `shop`, `tickets`, `reception`, `bar`, `lending`, `cloakroom`) |
| `machine` | arcade cabinet, jukebox, weighing scale, photo booth, telescope, payphone, water fountain, vending | `what` |
| `play` | piano, chess table, table tennis, billiards, darts, table football | `what` |
| `sport` | barbell, wall bars, punching bag, treadmill, pool lane, basketball hoop | `what` |
| `craft` | easel, potter's wheel, workbench, sewing machine, darkroom, school desk/blackboard | `what` |
| `screen` | cinema screen, stage, TV, aquarium, slide projector: watch for a while | `what` |
| `take` | something lying about that may be picked up once a day (a free newspaper, a leaflet, a cup of water) | `item` |
| `door` | a storey link or inner door that only needs a caption (roof, staff only) | `to` |

`pos`/`yaw` say where the object is; where the hero ends up (sitting, standing in front) is worked out by the game.

### Using the kit

* `import interior_kit as kit`; the catalogue (every piece, its size, options, budget) is the docstring at the top of
  the file, `kit.PIECES` maps names to functions. Every piece is `kit.<name>(B, x, y, z=0.0, yaw=0.0, **options)`:
  `(x, y)` the centre of its footprint on the floor `z`, `yaw` the way its front faces (0 = -y, 90 = +x).
* Each returns a dict: `top` (height of its working surface, world z), `seats` (`[(x, y, z, yaw)]` where someone
  sits; `seat`, one world point, on pieces used standing or from a stool), `foot` (footprint polygon), `size`, `height`, `tris`, `solid`, plus piece extras
  (`screen`, `lamps`...). Use them for `B.thing(...)`, `B.spot(...)` and for stacking (`kit.cup(B, x, y, t["top"])`).
* `solid=True` (the default on counters, shelves, tables, beds, pianos) adds the hidden collision core to `B.m`.
  Lamps: only `pendant`, `lamp_green`, `floor_lamp`, `table_lamp` with `light=True` call `B.lamp`.
* Layout: `kit.row(fn, B, x0, y0, x1, y1, n, yaw)`, `kit.grid(...)`, `kit.around_table(B, x, y, w, d, yaw,
  per_side=(n_front, n_back, n_left, n_right))`, and `kit.Room(B, (x0, y0, x1, y1))` with `keep_door`, `keep`,
  `place`, `along("n", [...])`, `scatter` (seeded, nothing overlaps). Call `kit.check(B)` after furnishing: it lists
  overlapping floor pieces, pieces outside the rooms and blocked doors.
* Round-2 pieces (transport, services, shop goods, studio, sport, canteen: `bicycle`, `pram`, `mailboxes`,
  `barber_chair`, `teller_grille`, `serving_line`, `palm`, `parquet`, `court_lines`... full list in the catalogue
  docstring) follow the same rules. Hanging pieces (`model_plane`, `bird_feeder(kind="hang")`) take `top_z` like
  `punching_bag`; `[flat]` pieces (`parquet`, `court_lines`) lie on the floor z you pass. `done(footprint=(x0, x1, y0, y1))`
  reports a footprint other than the mesh bounds (a plant's pot, not its leaves). `office_desk` returns `chair` with the
  yaw of the desk (the worker looks across it, toward -y at yaw 0).
* Showroom of everything: `python3 blender/city/kit_showroom.py -- [--no-render] [--close]` (lint numbers, then
  `renders/city/interior/kit_*.jpg`).
* Adding a piece: write `def name(B, x, y, z=0.0, yaw=0.0, ..., solid=...)` with `p = _P(B, x, y, z, yaw, "name")`,
  draw in local metres (front toward -y) with `p.box/bev/cyl/lathe/rod/slab/card_front...`, add `p.core(...)` for a
  collision box, end with `return p.done(solid=solid, top=..., seats=[(u, v, h, dyaw)])`; add it to `PIECES` and the catalogue, then
  run the showroom. `done()` lifts coplanar overlapping faces 4 mm apart (`geom.separate_coplanar`) and gives
  every non-atlas face metre UVs. New flat slots for the kit: `CT_Brass`, `CT_Lacquer`, `CT_Leather`, `CT_Baize`,
  `CT_Paper`, `CT_Rubber`, `CT_Leaf`.
* Atlas cells (`blender/city/atlas_cells.json`, `kit.cell("poster", rnd)` picks one of a group) are named
  `<group>_<variant>`: `spine_00..39`, `painting_<subject>`, `poster_*`, `cinema_*`, `travel_*`, `kids_*`, `map_*`,
  `chart_*`, `board_*`, `menu_*`, `price_*`, `notice_*`, `rug_*`, `tile_*`, `clock_*`, `screen_*`, `sleeve_*`, `mag_*`,
  `news_*`, `paper_*`, `label_00..59`, `sign_<shop>`, `fabric_*` and single cells (`keys_piano`, `chess_board`...).
  A new cell: a `@cell(name, w, h)` function in `tools/city/atlas.py`, run `python3 tools/city/atlas.py --sheet`
  (rewrites the jpg and the json; all UVs come from the json, so nothing else changes). Text on cells is Russian.

* Round rooms (twin_cylinder_house, 2026-12-12). A painting that moves on by weekday: several `B.dress` cards
  on one easel, each with `weekdays`, plus an act whose `lines` key on `d`. A stair through a slab: cut the slot
  out of the ceiling polygon (`_notched`, polar) and close the well with a parapet in `B.m`, so the reach audit sees
  it. Where every wall is glass (hexagon panels), hang pictures on the straight partition, not on the drum.

## 2. Data

`tools/city/interiors.py` (python3, stdlib) reads the plan (`Content/City/city_plan.json`), every building export
(`blender/export/city/<type>[__<plot>].json`), the content tables `tools/city/content/*.json` and the strings
`tools/city/content/strings/*.json`, and writes (deterministic; run it after any export or content change):

```
python3 tools/city/interiors.py            # write everything below
python3 tools/city/interiors.py --check    # write nothing; fail on broken content; per-plot summary table
```

* `Content/City/interiors.json`, one record per line:

```json
{"things": [
  {"id": "P-LIBRARY/stack_7_a", "plot": "P-LIBRARY", "kind": "shelf", "ue": [-42162.7, 99114.6, -2070.0], "yaw": 84.4,
   "props": {"topic": "birds"}, "act": "read_birds", "hours": [10, 20], "days": "tue-sun", "auto": 1}
 ],
 "acts": {
  "read_birds": {"prompt": "city.act.read.prompt", "minutes": 15, "price": 0, "lines": ["city.read.birds.1", "..."],
                 "pose": "stand", "sound": "page_turn", "event": "do", "target": "read_birds", "give": [], "daily": 0,
                 "needs_staff": "", "needs_item": "", "fade": false, "shop": "", "screen": "", "until": -1, "any_hour": false}
 },
 "shops": {"library_desk": {"title": "city.shop.library_desk.title", "role": "librarian",
                            "goods": [{"item": "bird_guide", "price": 60, "count": 1}]}}}
```

  `ue` = Unreal cm (the building's front point + the thing's local point, storey z included), `yaw` = Unreal degrees the
  object faces (plan yaw minus the kit yaw). `hours` `[open, close)` and `days` (`mon-sun`, `tue-sun`, or `mon,wed`) come
  from the staff of the act's `needs_staff` role, else from the plot's public staff (cleaners, janitors, guards don't
  open a building), else round the clock; a rule may give its own. Every thing has an act, every act every field.
* **Staff variants.** An act whose `needs_staff` role does not work at the plot gets a copy for the role that does: the
  counter's own `role` when the plot has it, else (a counter or a shop) the plot's first selling role, e.g.
  `buy_club_buffet@seller`; at a plot with no staff at all (the shops on a residential block's ground floor, a house
  canteen) `<act>@open` without staff, open 9-20 Mon-Sat unless a rule gives hours. The copy keeps the original
  `target`, so quests see it as the original act. Any other staff mismatch is an error.
* **Auto things.** While a building declares no `things`, its `spots` become things flagged `"auto": 1`: `seat`/`bench`/
  `table` → seat, `counter` → counter (role: the plot's first selling role), `view` → board `topic=view`; a rule
  (`tools/city/content/plots.json`) may give any other spot (a `stand`, a `work` place) a kind, or `skip` one. A promenade
  unit whose variant is not built gets one counter at its door; built ones use their room's things (see "Promenade units"). As soon as a building exports one `thing`, its spots are no longer used, except a spot a rule names with `"spot": "<thing id>"` and a `kind`: that makes a thing of that id at the spot's look point (not `auto`; its act and props come from the rules naming the new id). It is for a use the model has a prop for but the building's script declared no thing: `"P-CLUB3/photo_seat_2": {"spot": "contest_box", "kind": "take"}` puts the photo contest's box at the lab's table (`spot_things` in `interiors.py`).
* `Content/Dev/teleports/interiors.json`: one teleport per public building (1.5 m inside its main street door, facing
  in; kiosks and open halls: 2 m in front, facing them) and one per upper storey that has things; x/y map metres
  (docs/world_map.md), z world cm = the floor (feet), names `dev.tp.city.<plot>[.<storey>]` in the city strings. The floor
  under a thing (`thing_floor`, the storeys' and the quest stages' teleports): its `height` or its kind's usual rise under
  it, put on an export spot's floor within 8 m when one is 0.3 m under to 1.2 m over that (a box 0.2 m over the lifeguard
  deck used to put the hero 0.9 m into the slab).
* `Content/Localization/city/strings_{ru,en,ja}.json` (merged at load like `Localization/town/`): every key of
  `tools/city/content/strings/*.json` (`{"key": {"ru", "en", "ja"}}`, one file per theme) plus the teleport names. A key
  of the hand-written table may be used but never redefined (it would win).
* `Content/UI/quests.json`: the side quests of every content file's `"quests"` section (`quests.json` first, then the
  others by file name: `quests_*.json`, a building's own `x_<building>.json`; the same format as `quests.json`), one line
  each, marked `"from": "tools/city/interiors.py"`, replaced on every run (a quest dropped from the content goes away); the
  other quests stay byte for byte. A quest id in two files, or one without stages, is an error; every merged quest gets the
  same checks and the same `dev` blocks. Quest events used:
  `do <act id>`, `visit <plot id>` (sent by the game at the first use of a thing in a plot each day), `get|have|use
  <item>`, `reach <map place>`. The town's plots are not map places (`Content/UI/map.json`): the town quests name none.

`--check` fails on: an unknown kind or act, a string missing in any language (prompts, lines, titles, quest words), a
prompt with a placeholder, an unknown item (the ids are parsed from `LyudInventory.cpp`), a shop without a staff role,
a `needs_staff` role that does not work at the plot (and no staff variant fits), duplicate thing ids, a declared thing
more than 3 m outside its footprint or closer than 0.3 m to another (auto things that would fail are dropped and
counted), a quest event or target that does not exist, a quest `do` step no thing in town makes (or only things whose
staff their plot lacks), a quest `visit` of a plot without things, and an id rule (`<plot|type>/<id>`) that matches no
thing (ids change when a building is refurnished: fix or drop the rule).

### Acts

An act is what happens when the hero presses E at a thing:

| field | meaning |
|---|---|
| `prompt` | key of the whole prompt line ("E — полистать"); no price in it: the game adds it with `city.act.prompt_price` |
| `lines` | keys of texts shown in order, wrapping round (pages of a shelf, notices of a board, what happened at a game); an entry may carry conditions (below) |
| `rotate` | `use` (the default: the next line at every use, a shelf's next page) or `daily` (one line a game day, the next one on the next day the thing is read, so a running story is never skipped: notice boards, wall newspapers, price boards, the cinema's posters) |
| `title` | key of the page/trade screen title (every `buy_<shop>` act: the shop's title) |
| `minutes` | game minutes that pass (0: none). With `fade` the screen fades out and in |
| `until` | the hour the act ends at instead of `minutes` (sleep till 7; -1: none); `minutes` is the fallback |
| `price` | roubles taken (refused with `city.act.no_money` if the hero has less) |
| `give` | items put in the pocket: `[["item_id", n]]` (existing items only) |
| `needs_item` | an item the hero must have |
| `needs_staff` | a staff role that must be on shift at this plot (the projectionist for a film) |
| `any_hour` | runs outside the open hours too (seats, beds, doors, views); always written, the game defaults it for sit/lie |
| `pose` | `stand`, `sit`, `lie`, or an activity of activities.json (a seat given a standing act gets `<act>_seated`: the same act seated, same `target`) |
| `sound` | a one-shot of the soundscape (plausible ids; an unknown id plays nothing) |
| `event`/`target` | reported to the quests: always `do` + the act id |
| `daily` | how many times a day it gives its reward (0: no limit) |
| `shop` | opens the trade screen with this stock of `shops` when `needs_staff` is on shift |
| `screen` | `scope`, `scope_coin`, `scope_sun`: a telescope, the act opens the eyepiece (docs/telescopes.md; its line is the caption, its minutes do not pass, it is never watched from a seat). `diagram`: the cable car's real route diagram (`ULyudTransportSubsystem::OpenDiagram`, only to look at: no cabin is called from it; the line is the diagram's caption over the map, the minutes do not pass; kiosk 5's wall diagram). Otherwise a screen show (`film`, `stage`, `tv`, `slides`): the page in the dark wide style, the line cut into subtitles shown one after another, the minutes passing with them; a sitting show on a thing that is not a seat wants the hero seated first (a seat of the plot within 25 m) and is then offered from the seat |
| `open` | another system's screen opens instead of the act's page (`ULyudCityThings::OnOpen(screen, thing)`; one of `OPEN_SCREENS` in `interiors.py`): `books` (the library's classics, `ULyudBookScreen`), `photo_lab` (the photo studio takes films in and gives prints out), `photo_darkroom` (the hero develops his own film), `photo_contest` (the photo club's monthly contest at its table: hand a print in, hear the result) and `photo_wall` (the wall of the contest's winners; all four `Private/Photo/LyudPhoto.cpp`, docs/photo.md). The act still takes its price, gives its items, plays its sound and reports its event; its line is taken but not shown, its `minutes` do not pass, and a counter's staff talk is not offered |
| `collect` | a stamp every run gives (`"shelves/birds"`), or `"set/{line}"`: every line it shows is a piece of its own (the line's key: the films of «Рассвет»'s programme, a jukebox's records); an act `like` it inherits it (`"collect": ""` drops it) |
| `closed` | what things doing this act say while their plot is shut: an act id or a line key (see "Closed") |
| `game` | a mini-game played instead of showing `lines` (see "Mini-games"); an act `like` it inherits it (`"game": null` drops it) |
| `proc` | a procedure: a short hands-on scene (pick, pour, sip on the clock, breathe with a ring, tap, cuts, the doctor's numbers, a guest's word) played first, the act running when it is over with the result's words on top (docs/sanatorium_procedures.md); not with `game` |
| `read` | `{"texts": ["<text id>", ...], "rotate": "use"|"daily"}`: the reading view opens one of these texts instead of the lines (in turn at each use, or one a game day); only on a `shelf`, `board`, `seat` or `take` (see "The reading page") |
| `sleep` | `true` (with `pose: lie`): the hero chooses the hour he wakes at instead of the act's `minutes`/`until` (which give the first hour offered; see "Sitting and lying") |
| `stay` | `{"id": "<stay>", "days": 1..60}`: running it puts the hero on that stay for so many days (added to the days left of one he is on): a sanatorium's voucher (see "Stays") |
| `needs_stay` | a stay id: only for those on it; without it the thing does the act's `no_stay` instead |
| `no_stay` | with `needs_stay`: an act id (a real act that runs in full: the voucher sold at the same window) or a line key / `"<prefix>.*"` (words only, made like a closed act); none: refused as closed |
| `like` | content only: inherit every field of that act, then override |

A thing record of `interiors.json` has `id`, `plot`, `kind`, `ue`, `yaw`, `props`, `act`, `hours`, `days`, and when they
apply `auto`, `collect` (the stamp using it gives: a rule's `"collect": "kiosks/{plot}"` with the plot filled in) and `closed`
(the act it does while its plot is shut). A `<plot|type>/<id>` rule may give `kind`, `props`, `act`, `hours`, `days`,
`collect`, `closed`. The file's `collections` section: `{"<set>": {"title": key, "pieces": [...]}}` (and `"by": "code"` on a
set whose stamps the game's code gives).

### Collections

Stamps the hero gathers, kept in the save with the rest ("CityThings": `c:<set>/<piece>`): the shelf topics he has read
(`shelves`: the `read_<topic>` acts, `"collect": "shelves/<topic>"`), the films seen at «Рассвет» (`films`: `cinema` and the
acts `like` it, `"films/{line}"`), the jukebox records heard (`records`: `jukebox` and its likes), the bus-stop kiosks
visited (`kiosks`: the rule `bus_stop_kiosk/counter`, `"kiosks/{plot}"`). Declared in a content file's `collections` section
(`tools/city/content/collections.json`): `{"<set>": {"title": "<key>", "pieces": [...]}}`; without `pieces` the set is every
piece something in town gives (a building's new lines grow it by themselves). `--check` fails on a stamp of an undeclared set
or piece, a declared piece nothing gives, a missing title. A set with `"by": "code"` is given by the game's code, not by a
thing in town (`ULyudCityThings::GiveStamp("<set>/<piece>")`): it must write its `pieces` out, and neither `--check` nor
`quest_audit.py` asks that something in town gives them (the photo album's `photo_birds`, `photo_sky`, `photo_life` in
`tools/city/content/photo.json`: a sharp frame of the subject on a developed film). The first time a stamp comes the HUD says `city.coll.got`
(«Фильмы «Рассвета»»: 3 из 16), at the last one `city.coll.complete`. `"bonus": [pieces]` marks pieces that are shown and
stamped but not needed for the set to be whole or paid (the sky set's comet, which comes back once in years). Lines may ask for stamps (`have`, `count`). Console
`lyud.City.Collections` (each set "n of m" to the log and on the page; `grant|clear <set|*>`); developer mode
`interiors.collections` (the page) and `interiors.collections_all` (toggle: every set complete / cleared).

### A complete set pays

Every collection gives something once, at its last stamp (backlog item 30). A content file's `rewards` section
(`tools/city/content/x_rewards.json`, words in `strings/x_rewards.json`):

```
"rewards": {"<set>": {"pay": roubles | "item": "<item id>", "count": n | "item_from": "<shop id>", "like": "<id prefix>", "pay": n
                      | "free": "<item id>", "days": n}}
```

A reward is a keepsake with a name and a diary sentence (`city.coll.reward.<set>.name` / `.note`: the reader's card with a
photograph, the framed Rassvet poster, the chess club's badge) and one thing to hold: roubles, an existing item, the first
good of a shop the hero has none of (`item_from`; with `like` only the goods whose id begins so: a record of the Wave, never
its guitar; `pay` when he owns them all), or a good that costs nothing for some days (`free`: the bus-stop kiosks' daily
paper for 30 days; `ULyudCityThings::OpenShopOf` asks `FModel::PriceOn`). Keepsakes are not items: they live on the
diary's page, so none needs an icon. `interiors.py` writes each reward into its collection (`"reward"`); a set with none
(a branch that brings a new set) still pays roubles by its size under the default words, with a warning; a reward whose set
does not exist yet is a warning too.

The model (`FModel::TakeRewards(day)`) hands back the sets complete and not yet paid and marks them (`g:<set>` in the
save: the day). The game (`ULyudCityThings::PayCollections`, after every stamp's HUD note, after a developer grant, and
once after a save is loaded, so a set completed before rewards existed pays then) gives the item or roubles, says
`city.coll.reward.toast`, writes the diary's entry `city.coll.reward.diary` and sends the quest event `collection <set>`.
`lyud.City.Collections clear <set>` forgets the payment with the stamps.

### The rental's beach set

Backlog item 35. The rental units (`promenade_unit:rental`, W1-U03, U15, U27) hire things out, each a one-day stay
(`tools/city/content/x_rental.json`, words in `strings/x_rental.json`):

* **A deck chair and a parasol** at the key board (`rental_keys`, act `pu_rental_keys`: 15 roubles, once a day, the
  attendant must be in; stay `beach_set`). `ULyudBeachHire` (`Source/.../City/LyudBeachHire.*`) then offers, on the beach
  (within 30 m of a `beach` seat of the public spaces, on its level), `city.rental.set.prompt`: E stands the kit's lounger
  and umbrella where the hero is (one transient actor, no collision, out of Lumen, nothing per frame beyond the prompt's
  check), E by it sits him in the chair, E from further off moves it. Seated for 25 s between 9 and 19 on a clear day: a
  sunbath (toast, diary note, event `do sunbathe`), once a day. The set is gone when the stay ends (`city.rental.taken_back`).
  Console `lyud.Beach.Hire [days]`, `lyud.Beach.Set`, `lyud.Beach.Sit`; dev action `interiors.beach_set`.
* **The rowing boat** at the oars on the back wall (`rental_oars`, act `pu_rental_boat`: 25 roubles against the mooring's
  30; stay `boat_day`). `ALyudRowBoat::Board` at the mooring takes the day as paid and its prompt says board, not hire.
* Bicycles are free to ride in the bikes' code, so the rental hires none; its bicycles stay on show.

Checks: `tools/citysim/rentalchecks.h` (prices, once a day, the attendant away, the save, the words in three tables).

**The diary's «Коллекции» pages** come after its «Люди» pages (`SLyudDiarySpread::CollectionsPage`): the
count of complete sets, then every set with its `n of m`, every piece two to a row (a box, ticked when he has it, and its
label: see "Piece names"), and its keepsake:
`city.coll.page.reward` once paid, `city.coll.page.promise` before, the days left of a free good. Order
(`FModel::CollectionRows`): the paid sets (oldest first), the ones begun (the fullest first), the untouched. The console
page of `lyud.City.Collections` stays as the developer's plain list.
The pages are measured like «Дни» and «Прочитанное» (`SLyudDiaryScreen::PaginateCollections`): a row is as tall as the
longer of its two wrapped labels, the keepsake goes after the last row, and a set that does not fit goes on over the page
under its head again (`city.coll.page.more`: «Кубки клубов (дальше)»), so nothing overflows a page.

### Piece names

Every piece has a name (`interiors.py` writes `"names"`, a key per piece, into each collection; `--check` fails on a piece
with none). Resolved in this order:

1. the set's entry in a content file's `piece_names` section (`tools/city/content/coll_names.json`): a key for the piece
   (it must exist), else the entry's `"*"`; a whole-set entry may be a string. Either is a **source word**: `regular` (the
   regular's name: `chess_wins`, `market_haggles`), `text` (the title of the text whose stamp it is: `reading`), `plot` (the
   place name `city.plot.<plot>.name`: `kiosks`), or a **key pattern** over the piece id: `{piece}`, `{snake}` (CamelCase as
   snake_case: `bird.{snake}.name` for `photo_birds`), `{rest}` (after the first `_`: `festival.{rest}.name` for the
   `fest_*` of `photo_life`, `city.dnc.p.{rest}`), `{tail}` (after the last `.`: the films' line keys). A pattern that names
   no string falls through, so one pattern and a few exceptions cover a set;
2. `city.coll.<set>.<piece>` (new words in `tools/city/content/strings/coll_names.json`; a set made by a generator keeps
   them in the generator's own strings: winter's in `tools/winter_play/strings.json`, the sailing's in `tools/sailing`).

Existing words come first: the birds' species names, the festivals', the records' and the books' titles, the recipes,
the stations, the regulars and dance partners, the cruise programme, the texts' titles, the poker hands, the planets.

**What the page shows** (`ULyudCityThings::CollectionViews`, the one rule for every set): a piece he has shows its
**name** in ink. A piece still missing never shows its name, only a **hint** in faint pencil, the first of:

* its own clue, `city.coll.<set>.<piece>.hint` when that string exists (`"hints"` in the data): «? — <clue>»
  (`city.coll.page.clue`); a clue is written only where one is cheap and keeps the find a find;
* where to look: the place of the first thing in town that gives it (`"where"`, the plot; only a plot with a place name,
  never for a set of places such as the kiosks): «? — ищи: Рынок» (`city.coll.page.where`, `ULyudCityThings::PlotName`);
* which of how many it is (a piece the game's code gives: the photographs, the kites, the telescope): «? — № 5 из 8»
  (`city.coll.page.nth`), so the found names around it say what kind of thing is missing.

The clues are in `tools/city/content/strings/coll_hints.json`; `python3 interiors.py --list-bare` prints the pieces that
still fall to the bare number (set, piece, N/M, name).

Checks: `tools/citysim/rewardchecks.h` (each of the sets one stamp short pays nothing and pays itself once at the last;
the words in three languages; the paper's price over the month; the save; the page's order), `quest_audit.py` (0 errors:
a set given by code or by the tournaments is marked `by`, an event the code sends by name is known from the source).

### Closed

While a thing's plot is shut (the thing's `hours`/`days`; never with `interiors.open_all_hours`) a thing with a `closed` act
does that instead of being refused: the café's chairs say they are up on the tables, the cinema screen that the curtain is
drawn. It only shows words (no time, money, visit, stamp or sitting: a seat with a closed act can't be sat on at night) and
keeps a page of its own. Given by, first found: the thing's rule (`"closed"`), its act's `closed`, then the `closed_by`
section `{"<plot id | building type | plot kind>": {"<thing kind> | *": "<act or line key>"}}` (plot over type over plot
kind; `tools/city/content/collections.json`). A line key (or `"<prefix>.*"`) becomes an act `_closed:<key>`
(`city.act.look.prompt`, event `look`, target `closed`). Things open round the clock never get one. No geometry changes.

**Season and broken days.** A rule may also give `"months": [5, ..., 10]` (the thing is shut outside them) and
`"broken": 0.12` (shut on that share of days, by the same die as the building's dress set `broken`, so its sign shows
on exactly those days). Both need a closed act and work even for things open round the clock. The soda-water automats
use them (`docs/soda_machines.md`).

**Lines by the day and the hour.** In the content an entry of `lines` may be `{"k": "<key or prefix.*>", <conditions>}`;
interiors.py writes each line it gives as `{"k": key, <conditions>}` (plain keys stay strings, so old data reads the same):
`"h": [from, to]` hours (`[21, 6]` runs past midnight), `"d": "mon-fri"` weekdays, `"date": "05-09"` or `["12-20", "01-10"]`
(wrapping the year), `"after": N` (N game days after the game began, `UGameCalendar::StartDate`), `"every": [n, r]` (on the
days since the game began with `% n == r`: a notice of its own each game day, in order). A line shows only while all its
conditions hold; among those the act turns (`rotate`). Every act must have a line for every hour (citysim checks it): give
day lines `[6, 21]` and night lines `[21, 6]` together (`look_view`, `telescope`, `binoculars_post`); festival, weather and
collection lines only ever add to lines that always hold. `--check` fails on an unknown condition or a bad value (a festival
id not in `Content/PeopleData/festivals.json`, a weather word not in the list, a stamp of an undeclared collection).

| line field | meaning |
|---|---|
| `k` | the string key, or `"<prefix>.*"` for all that prefix's strings (each gets the same conditions) |
| `h` | `[from, to)` hours; `[21, 6]` runs past midnight |
| `d` | weekdays: `"mon-fri"`, `"sat,sun"`, `"fri-mon"` |
| `date` | `"MM-DD"` or `["MM-DD", "MM-DD"]` (a range may wrap the year) |
| `after` | from N whole game days after the game began (`Since >= N`) |
| `before` | until N game days after the game began (`Since < N`); with `after` a dated notice's days on the board, so notices replace each other instead of piling up (`--check` fails on `before <= after`) |
| `once` | `true`: shown once at a thing, then skipped there (remembered in the save, `o:<thing>|<key>`; per thing: another board with the same act shows it once too) |
| `every` | `[n, r]`: the days since the game began `% n == r` |
| `festival` | `"any"` (a holiday today: `ULyudFestivalSubsystem::IsFestivalToday`; the weekly market does not count), `"none"` (no holiday today), a festival id (`new_year`, `lantern_night`, `sea_festival`, `weekend_market`...: one on now, `ActiveFestivals`) or a list of ids. On a `daily` act a holding festival line takes the day (the board shows the holiday notice all day; the run of notices goes on the next day where it was, nothing skipped); on a `use` act it joins the turn |
| `weather` | `rain`, `snow`, `fog`, `cold` (< 2 C), `warm` (> 22 C), `clear`, `wet` (wet ground), `dry` (nothing falling), or a list: any of them; a `"!word"` must not be so now (`["dry", "!fog"]`: dry and clear of fog; unknown weather has none of the words, so a line of only `!words` holds then). From `ULyudWeatherSubsystem::GetSky()` with the townsfolk's talk thresholds (`LyudCity::WeatherBits`) |
| `have` | `"set/piece"`: the hero has that stamp |
| `count` | `["set", n]`: the hero has at least n stamps of the set |
| `collect` | no condition: the stamp the hero gets when the line is shown; `"set/*"` on a `"<prefix>.*"` entry gives each line the key's last part as its piece |
| `pay` | no condition: roubles (1..500) the hero earns when a run shows the line (a small job, below): only an act's own lines (the act needs a `daily` limit) and a game's result lines; never a closed thing's words, a page turned with "next", a topic or a text (`--check` refuses those) |
| `read` | `"<text id>"`: the hero has read that text of the reading view to its end (`--check` fails on an unknown text) |
| `stay` | `"<stay id>"`: the hero is on that stay today; `"!<id>"`: he is not (see "Stays"). A treatment's old lines carry `"!san"`, its course lines (with their stamps) `"san"` |
| `flag` | `"name"`, `"!name"` or a list (all must hold): a flag the game's code sets (`ULyudCityThings::SetFlag`, not saved: its owner sets it again): the cruise's `cruise_*`; the sanatorium's guests in the town now, `guest_<name>` and on their day of leaving `guest_<name>_last` (`UPeopleLifeSubsystem::UpdateGuestFlags`; the tables' stories and the guests' chairs, docs/town_life.md "The sanatorium's guests") |

Content tables (`tools/city/content/*.json`, each with any of `acts`, `shops`, `rules`, `defaults`,
`defaults_by_plot_kind`, `quests`, `collections`, `closed_by`, `texts`; any other section is an error, and so is a key defined in two
files; a building's own content goes in `x_<building>.json`, its words in `strings/x_<building>.json`): `acts.json` (defaults per kind, generic acts,
shelves, boards), `activities.json` (machines, games, sport, crafts, screens), `counters.json` (shops, counter talk),
`plots.json` (what the buildings' spots do while there are no declared things). An act may say `"like": "<act>"` to
inherit, and `"lines": "<prefix>"` for all `<prefix>.<n>` strings, or a list of keys where `"<prefix>.*"` stands for that
prefix's strings (a board's generic notices followed by a building's own: `["city.look.club.*", "city.reg.cog.*"]`). A thing's act is found by its rules, first match
wins: `<plot>/<thing id>`, then `<type>/<thing id>` (globs allowed: `workers_club/seat*`; an exact id beats a glob; these
may also set `kind`, `props`, `act`, `hours`, `days`), then `shop=<id>` in its props (act `buy_<id>`), then
`<kind>:<prop>=<value>[,<prop>=<value>]` (most conditions win; `*:what=piano` matches any kind; a value may be a glob
and `id` is the thing's id: `machine:what=jukebox,id=*radio*`), then `take` with
`item=<id>` (`take_<id>`), then the plot kind's default (`hotel` beds sleep the night, `clinic` beds nap, `residential`
counters are closed), then the kind's default (`sit`, `bed_private`, `read_misc`, `look_misc`, `counter_talk`,
`use_misc`, `watch_misc`, `take_any`, `door_any`).

### Mini-games

An act's `game` (`tools/city/content/activities.json`, `games.json`) is played on a small panel instead of the act's page:
the hero stands (or sits: `pose: sit`) at the thing (walking 2.5 m off, getting up or any screen ends it unfinished),
and the act's `minutes` pass at the end. The
model plays it (`LyudCity::FModel` `StartGame`/`TickGame`/`PressGame`/`FinishGame`, deterministic from a seed: the thing,
the day, the uses), so citysim decides every rule. Three types:

* `aim` (darts, billiards, the gallery, ring toss, the strongman, the arcade, the hoop): a marker runs to and fro along a
  bar; E throws. Within the zone's bright middle (zone/6 round its centre) 2 points, within the zone 1, else a miss; a throw
  not made in 8 s is a miss. `rounds` throws; alone: `need` points wins, half of it is a draw; against a regular: more
  points than his (he throws by his skill).
* `rally` (table tennis, table football, badminton): the ball flies along the bar; E while it is in the window at the
  hero's end hits it back (a press in the first 40% of a flight is ignored; early or late loses the point). After each hit
  the window narrows (`shrink`) and the ball quickens (`pace`). Against a regular: first to `need` points; he returns with
  `0.55 + 0.4·skill − 0.05·hits` (0.25..0.96). Alone: `need` hits in a row wins, half of it a draw.
* `duel` (chess, checkers, dominoes): `rounds` turns; keys 1/2/3 pick one of three `moves`, each beating the one before
  it (`MoveBeats`: `1 > 3 > 2 > 1`, the winner scores its `power`). The opponent leans to a move by his style (`bold` the first, `careful`
  the second, `tricky` the third, `steady` none) and gives a tell (`tell`, `{0}` his name) that is honest with probability
  `0.9 − 0.5·skill` (a tricky one 0.15 less; 0.35..0.85): reading it wins most games, guessing about a third. After a turn
  the hero won, the regular expects the same move again and plays its counter with probability `0.4 + 0.4·skill`
  (`DuelAdaptBase`, `DuelAdaptSkill`; the tell still betrays it), so pressing the same key every turn wins no more than
  guessing (44 % of games on the town's tables, reading the tells 72 %). The panel says the opponent is thinking through the
  pause after a turn and shows the tell when it ends; it spells out the cycle (`city.game.cycle`) on the first two games of an
  act and whenever two turns in a row are lost, says `city.game.decider` when it is level before the last turn, and a
  regular beaten before (their `collect` stamp) greets him with `city.game.rematch.1..3`. A lost or drawn duel ends on its
  `hit` sound, softer; a win on its `end` sound.

| game field | meaning |
|---|---|
| `type` | `aim`, `rally`, `duel` |
| `title`, `keys` | the panel's title and keys line (defaults `city.game.title`, `city.game.keys.<type>`) |
| `rounds`, `need` | throws / turns, and points or hits to win (defaults by type: aim 5/5, rally 1/3, duel 3/1) |
| `speed`, `zone` | the marker's (ball's) speed in bars a second, the zone's (window's) width 0..1 |
| `shrink`, `pace` | rally: the window ×shrink (0.5..1) and the flight ÷pace (1..1.5) after each hit |
| `vs` | the regulars' game (`chess`, `darts`...): somebody who plays it sits in; none: the hero plays alone |
| `moves` | duel: three `{"k", "power" 1..5, "tell"}` |
| `win`, `lose`, `draw` | line sets (like `lines`, conditions allowed) shown on the result page, `{0}` the opponent; `--check` and citysim want one for every hour |
| `collect` | the stamp a win gives; `{opponent}` is the regular's id (`chess_wins/{opponent}`: «chess opponents beaten») |
| `prize` | items a win gives: `[["item", n]]` |
| `daily` | games a day (0: no limit); after that the act runs as before, with its own lines |
| `pay` | roubles a point (aim) or a hit (rally) the hero scored, whatever the result, on top of the result line's own `pay` (a small job paid by the piece; needs `daily`) |
| `sounds` | `{"hit", "miss", "end"}` soundscape ids (defaults `rest_clink`/`mouse_clicks`, none, `rest_bell`) |

**Regulars** (`games.json` `regulars`, written to `interiors.json`): `{"<id>": {"name": "npc.<resident>.name", "style",
"skill" 0..1, "plays": [vs...], "plots": [...] (none: anywhere), "hello", "win", "lose"}}`: real residents of the town
(names from `Content/Localization/town`, only read), ten of them (Giuseppe, Noam, Anahit, Nils, Lars, Ursula, Kenji, Joost,
Freja, Hiroshi; lines `city.player.<id>.*`). The game picks one of those who play it on that plot or anywhere (else anyone
who plays it), by the seed. A win `Notify("win", <act target>)` for the quests besides the usual `do`. Result page:
`<thing>#<result>` keeps its own place in the lines. Words: `strings/games.json`. A text with `"gen": "regulars:<plot>"`
shows the regulars found at that plot (name, style, games; `ULyudCityThings::RegularsPages`, eight to a page; its own pages
only while none is): the club «Шестерня» has `cog_regulars`, read in turn with the chess ladder on the library shelf
`stack_r_3` by the chess tables. `--check` fails on a plot no regular is found at. Every regular of the town:
`interiors.regulars` / `lyud.City.Game regulars` (developer mode).

### Small jobs

The bicycle rounds (the morning papers from kiosk 1, the post round for the old postman) are run by the engine, not by an
act: `docs/rounds.md`. The boards carry their sheet (`city.text.jobs.rounds`), and `x_rounds.json` holds their stamp set and quest.

Short paid shifts (`tools/city/content/x_jobs.json`, strings `strings/x_jobs.json`): the hero earns roubles by the result of a
real loop of acts, at most once a day (or so many entries a day), with a resident of the town as the boss on shift (the act's
`needs_staff`). No job block in the model: a job is an ordinary act whose lines carry `pay`, or a game with `pay` a point and
paid result lines (`FOutcome::Pay`, `FGameEnd::Pay`; the game calls `ULyudInventory::Earn` and shows `city.job.paid`). A job
thing gets its hours and days from its rule, and its old act becomes its `closed` words, so outside the job it says what it
always said, unpaid. Every job's lines give the piece of the stamp set `work_book` («Трудовая книжка»). The pay and the
stamp are earned at the first E but told when the shift is over (after a fade's black, after the minutes have passed:
`ULyudCityThings::TellPendingPay`): the boss on shift within 2.6 m holds the money out, his hand meets hers, the coins are
heard (`AnnouncePay`); a job game's pay the same at its end. Every shift is heard at its first E (citysim checks it).

| job | thing | when | boss (role) | how it pays |
|---|---|---|---|---|
| the morning papers | `P-KIOSK1/price_board` | wed-sun 8-10 | Yerlan Romero (seller) | 25, rain 35, cold 30 |
| the crates | `P-MARKET/market_scales_2` | sat 7-10 (the sellers come at seven) | Parisa Petrosyan (seller) | 20, rain 25 |
| the scales | `P-MARKET/market_scales` | sat 7-13 | the same | aim: 3 a point + win 20 / draw 10 / lose 5 |
| the flag | `P-LIFEGUARD1/flag_halyard` | wed-sun 10-19 | Eitan Kowalski (lifeguard) | 10; the line is the right flag: fog red, rain or cold yellow, calm green, drizzle yellow |
| the watch | `P-LIFEGUARD1/whistle` | wed-sun 10-19 | the same | rally: 3 a whistle in time + 25 / 15 / 8 |
| the night log | `P-PIER/keeper_clockwork` | 18-7, six entries a day | Aram Oliveira, after midnight Arkady Kobayashi (lighthouse_keeper) | the lamp 15, an hour's entry 10, dawn 15 |
| the ice cream | `P-CAFE/cake_vitrine` | open hours | the barista | aim: 2 a scoop + 20 / 12 / 6; after it the case shows its menu text |
| the door | `P-CLUB2/ticket_stubs` | wed-sun 17-20 | Kaveh Bergström (clerk) | rally: 2 a ticket + 20 / 12 / 6 |

The boards "Требуется помощь" (`job_board` on the house committees' duty boards, `job_board_youth` on the games room's rules
board in P-UNITE) read a notice text: a heading page, today's jobs by weekday, the beach, and the board's old page (the duty
roster, the games room's rules). The bosses' counters (and the flag) have a talk topic `job.*` (its second answer once the hero
has done that job). The quest `job_book` begins at a board and wants each job once (50 roubles). citysim `JobChecks` plays
every job on the real data: pay by weather and result, once a day, the closed words unpaid, the book filled.

### The dances

The Vaults' dance evenings (Friday and Saturday 19-23: asking a partner as a duel of tells, the ladies' choice at 22 as a
rally, the poster, the bar's topics, the partners' stamps, the quest `dnc_white_dance`, the town coming): docs/dances.md,
`x_dances.json`.

### Tournaments

Three weekly knock-out cups of eight (`tools/city/content/x_tournaments.json`, words `strings/x_tournaments.json`; the rules in
`Private/City/CityCupsModel.h`, plain C++ on top of the model; `interiors.py` writes them to `Content/City/tournaments.json`):

| cup | game | where | when | bracket board |
|---|---|---|---|---|
| `cog_chess` | chess | P-CLUB3 (both chess tables) | Saturday, rounds 13:00, 14:30, 16:00 | `league_board` (was `cog_league`) |
| `san_dominoes` | dominoes | P-SANATORIUM lounge | Wednesday, 15:00, 16:00, 17:00 | `pump_schedule` |
| `tt_cup` | table tennis | P-T3SPORT (both tables) | Sunday, 11:00, 12:00, 13:00 | `cabin_results` (was `t3_results`) |

```
"tournaments": {"<id>": {"title": key, "venue": key, "game": "<vs>", "plot": "P-…", "days": "sat", "start": 13, "step": 1.5,
                         "collect": "cups/<id>", "fest_title": key, "fest_collect": "fest_cups/<id>"}}
a text {"gen": "cup:<id>", "kind": "notice", "pages": [fallback]} read on some thing of the town (the bracket board)
```

* **A holiday's cup** (docs/festivals.md "The new toys"): when the tournament's weekday falls on a holiday
  (`FWhen::bFestival`), the board is headed with `fest_title` and says so (`city.cup.fest`), the bracket keeps the label
  afterwards (`city.cup.fest_bracket`; remembered under `k:f:<cup>@<day>` once a match of that day is recorded), and the
  champion takes a second stamp, `fest_collect` (the collection `fest_cups`), beside the weekly cup. Only on a holiday
  that is not a public day off: on a day off there is no cup at all (**Holidays** below), and `IsFestDay` is false.
* **The field**: every regular who plays the game (the clubs' ten, the x_ files' own, and 15 guests in x_tournaments.json:
  real residents free at those hours, each with a style, a skill and three lines; they also sit down at their venue's
  tables any day). Eight are drawn by a hash of the cup and the day and seated by it, so a day's bracket is the same
  whenever it is asked; matches between regulars go by skill and a die of the day (the stronger win about two times in
  three). `--check`: at least eight players, a table of the game on the plot open through the three rounds that weekday, a
  board reading the `cup:<id>` text.
* **The hero**: reading the board to its last page writes his name on the sheet (`city.cup.toast.signed`) for today if the
  first round has not begun, else for next week. Signed up, in his round's hours at a table of the plot with the game, the
  game's opponent is the bracket's (`FCups::MatchAt`; the title says the cup and the round) and the day's limit of games
  does not count (`FAsk::bFreeGame`). A win: the next round's hour under the result line; a draw is played again; a loss
  or not sitting down by the end of the round (a no-show) puts him out. The final won gives the stamp `cups/<id>`
  (collection `cups`, «Кубки клубов»): the cup stands in the board's cup case.
* **The board** (`FCups::Pages`): the tournament (weekday and venue, the rounds' hours, the game's rule, the sheet: "your name
  is on the list"), today's bracket from its start or the last one (the hero as «новичок (вы)», "(to be decided)" for the
  winners to come, no-shows), the cup case (the last six champions, the hero's cups).
* **Holidays**: no cup is played on a public holiday (a festival's day off: Big Sun Day falls on the chess cup's Saturday).
  The game hands `FCups::IsHoliday` the festivals' calendar; the sheet then signs up for the week after, the board's first
  page says why (`city.cup.holiday`), there is no match, no news, and the board shows the last cup before it.
  tools/togethersim found the regulars watching the zenith on the square while their bracket played.
* **The paper** (`ULyudCityThings::GetCupNews`): the morning after, the champion and runner-up and how far the hero got; his
  cup is a front story; the day's tournament is announced on the bills page.
* **Saved** with the model's map: `k:s:<cup>@<day>` signed up, `k:r:<cup>@<day>` his results (`W`/`L`), so brackets of past
  days are worked out again from them.
* Console `lyud.City.Cups [sign]` (the boards to the log; `sign`: on every sheet), developer mode `interiors.cups_sign`.
* citysim (`tools/citysim/cupchecks.h`): 52 weeks of each cup (sane, stable, played out, the stronger win more, many
  champions), the hero's whole way to the cup (a draw replayed, the opponents of the next rounds, the stamp, the news), a
  no-show, a loss, the save, every word of a month of boards.
* Not done: the regulars are not seen at the tables (the life sim does not seat them on game things yet), no cup item (the
  stamp and the case's line stand for it).

### Wall clocks and light switches

* A clock: any thing with `what=clock` or `what=wall_clock`, or a `board` with `topic=clock`: the act `look_clock`, lines
  `city.clock.*` with `{time}` (the game's clock, `LyudCity::FillTime`, filled in by the engine at showing). Any line of any
  act may use `{time}`.
* A light switch: `what=switch` with `switch=room` (7 m round it), `hall` (15 m) or a number of metres (1..30); a bare
  `what=switch` is a room. E: if any room lamp (`B.lamp`) of the town's buildings within that radius and on the switch's floor
  (1.5 m under to 4 m over it) is lit, all go off, else all on, whatever the hours say (`ULyudWindowLights::SwitchLampsNear`:
  flags read by the lamp pool, no components, no windows). Back to the hours when the hero walks into another plot or starts
  over. `city.act.switch.on|off|none` on the prompt line.
* Most buildings declare them now (the building modules: `B.thing(..., "board", topic="clock")`,
  `B.thing(..., "machine", what="switch", switch="room")` by a door, or `_homekit.switch(B, id, x, y, yaw, z=floor)`, which
  draws the plate too).

### Small things that answer a touch

Backlog item 31: content `tools/city/content/x_touch.json` (+ `strings/x_touch.json`), helpers in
`blender/city/buildings/_homekit.py` (each draws its piece and declares its thing):

| Thing (`what`) | Helper | Act | What happens |
|---|---|---|---|
| `window`, `vent`, `balcony_door` | `window_latch(B, id, near, z=floor, what=..., room=test)`: the window card nearest `near`, a handle on the wall's inner face | `open_window` (0.5), `open_vent` (0.3), `open_balcony` (0.8) | opens, see below |
| `mailbox` | `mailbox_thing(B, id, x, y, yaw, z, rows)` beside `mailboxes(...)` | `peek_mailbox` | a peek through the slots: the morning paper on weekdays, postcards on holidays, damp papers in the rain, flyers, a child's note |
| `tap` | `tap_thing(B, id, x, y, yaw, z)` at a kitchen unit's sink module | `kitchen_tap` | lines by the weather (icy in the cold, a splash on a hot day) and the hour |
| `switch` | `switch(B, id, x, y, yaw, z)` | `light_switch` | the room's lamps (above) |

In 2026-11 they were added to the houses that had none: the twin cylinders (P-T1H3, P-T3H1: mailboxes, a switch either
side of the studio doorway, the kitchenette's tap, a hexagon's vent), the origami row (P-T1H5: switches on both floors,
the kitchen tap, the children's window), the pilotis slab (P-T4H1: mailboxes, switches in the lobby, the common room, the
caretaker's room and Lev Markovich's flat, two taps, the flat's window) and the terrace risers (P-RISER1/2: the stair's
mailboxes, the maisonette's switch, tap and window). The rest of the town already had its switches, clocks, radios (the
station plays: docs/music.md), lifts (the unite block, the stacked beam tower, both capsule towers) and cats.

After changing a module: `python3 blender/city/build_city.py -- <type> --no-render` (the json and the glb; works with
pip's `bpy` in the cloud too), `python3 tools/city/interiors.py`, `python3 tools/city/reach_audit.py <type>`; on the Mac
also `unreal/scripts/import_city.py` for the meshes.

### Coins, scales and strips

The depth pass of 2026-11-27 on the things a player passes most (bus stops, the promenade, the clinic, the library, the
store, the clubs) that only printed a line. Content `tools/city/content/x_touch_town.json` (acts `tch_*`, words
`strings/x_touch_town.json`, keys `city.tch.*`), plus small changes to the kiosks' acts in `x_p_kiosk.json`. No new
geometry, no new items.

| Where | Thing | What happens now |
|---|---|---|
| every payphone (W1-U12/U24 at the pasty house, bus stop 1, the lobbies, the unite block's street) | `what=payphone` (rule `machine:what=payphone,id=*phone*`, act `tch_call`; kiosk 1's `xk1_phone` is `like` it) | a scene: the coin drops (rain, cold), the dial offers three numbers (keys 1-3): **100, the speaking clock**, which reads the game's time (`{time}`), any number torn off a notice, 09 the enquiries, a random number. The answer is the picked number's own. 1 rouble. Stamp `coin_slots/phone` |
| the bus-stop notices (all six kiosks) | `stop_notices` (`xk_notices`, `xk1_notices`) | the first four looks at each board (one a day) find a new notice with a fringe of numbers: the hero tears one off (stamp `strips/puppy`, `cat`, `guitar`, `swap`, a `once` line per board). Each number torn joins the payphone's dial, with its own answer (the puppy with a white ear, Peach the cat found, the guitar teacher, the old stamp collector at the Cog) |
| bus stop 3's weighing machine | `k3_scales` (`xk3_weigh` `like` `tch_fortune_scale`) | a scene: a coin, the needle stops at the hero's weight (`measure`, `{0}` kg: `FModel::VitalsOn`, the same numbers as the doctor's card), then a fortune card (eight, in turn: `fortunes/1..8`). Stamp `coin_slots/scale` |
| the fair's fortune globe | `P-FAIR/fortune_globe` (the rule is Science Day's `nh_sci_globe` in x_holidays.json, which is `like` `tch_globe`) | the same eight cards, in another order. Stamp `coin_slots/globe`. On Science Day (11-19) the electric-globe scene plays first (docs/festivals.md), then the card |
| the clinic's and the sanatorium's scales | `P-CLINIC/patient_0`, `P-SANATORIUM/treat_scales` (`tch_med_scales`, target `scales`, so the `checkup` quest still counts it) | a scene: the nurse (8-20) or nobody, the weight in kg written on the card or remembered |
| «Морской бой» | `P-CLUB3/arcade_1` (`tch_seabattle`) | the club's arcade is the periscope game: an aim game of its own (torpedo when the ship is in the crosshair), 5 roubles. Stamp `coin_slots/seabattle` on a win |
| the drinking fountains of bus stops 2 and 5 | `k2_fountain`, `k5_fountain` (`like` `tch_fountain`) | a `pour` scene: hold E, let go at the mark for a proper drink, hold on and the jet hits your nose. Off in frost or snow (`when`) |
| the clinic's water cooler | `P-CLINIC/water_cooler` (`tch_cooler`) | a `pour` scene with a paper cone that soaks from below |
| the librarian's door | `P-LIBRARY/office_door` (`tch_knock` prompt, act `tch_lib_knock`) | a knock answers by the hour: catalogue cards rustling, lunch with dill, the librarian over her glasses, Thursday's new books in brown paper, a note "gone to the stacks" once; shut (Monday, night): its own words (`city.tch.lib.shut.*`) |
| the store's staff door | `P-STORE/g_staff_door` (`tch_store_knock`) | a knock: crates in the morning, someone counting, a loader's tip about Monday's oranges, Saturday's football on the radio, a cat at night |
| the capsule towers' lobby magazines | `P-CAPSULE/lobby_magazine`, `P-T5H1/lobby_magazine` | they gave nothing (`take_any`); now `take_magazine_travel` puts the «Берега» magazine in the pocket once a day |

* **Scenes, not cures.** A proc with `"scene": true` (`FProcDef::bScene`) plays like a procedure but is not counted by
  `FModel::ProcCount` (so a phone call never improves the sanatorium card's numbers) and the game sends no `procedure`
  event for it (`ULyudCityThings::FinishProcedure`); its act still reports `do <act>`. `interiors.py` refuses `scene` with
  `vitals`.
* **Numbers on the dial by stamps.** A `pick` step shows the first three options whose conditions hold; a later `by_pick`
  step must list its answers in the same order with the same conditions (`have: strips/<x>`), so the n-th option shown and
  the n-th answer that holds are the same number.
* **Collections** (all with rewards in the same file): `coin_slots` «Монетка в щель» (phone, scale, globe, seabattle: 30
  roubles), `strips` «Отрывные телефончики» (4: 20 roubles), `fortunes` «Билетики судьбы» (8: 25 roubles).
* **Diary** (`tools/daylog/content.py`): topics `phone_call` (`do tch_call`, `do xk1_phone`) and `fortune` (`do xk3_weigh`,
  `do tch_globe`).
* **Developer mode.** A content file's `dev_points` section (`{"<id>": {"thing": "<plot>/<id>", "name": "<key>"}}`) makes a
  teleport `city.pt.<id>` in front of that thing in the interiors group, the clock an hour after it opens, or at the point's
  own `"time": "HH:MM"` (a thing open for one hour, the Vaults' ladies' choice, docs/dances.md) (the weekday is
  not set: `lyud.City.Weekday fri` for the fair). Eleven points: the pasty house's payphone, bus stop 2's notices and
  fountain, bus stop 3's weighing machine, the fair's globe, the clinic's scales and cooler, «Морской бой», the
  librarian's and the store's staff doors, the capsule tower's magazines. `lyud.City.Collections grant strips` puts every
  number on the dial at once.
* Checks: citysim `CoinChecks` (`tools/citysim/coinchecks.h`): the dial without and with a torn number, the speaking clock's
  `{time}`, four strips then the board's own notices, eight weighings and eight cards, the globe's cards, the clinic's
  weight and its `scales` target, a drink and a splash and the frost, the cooler, the procedure count untouched, the
  knocks by the hour and when shut, the magazine in the pocket, the arcade's game and stamp.
* Not done: no soda-water machine (no building has one; a mesh and a thing would be needed), the sounds `phone_dial`,
  `scale_clunk`, `water_sip` are still silent ids, the dial is a list of keys, not a drawn dial.

### A season with its own words

A thing shut out of its season (a rule's `"months"`) shows its `closed` act all winter, so a closed act that only says "shut
till tomorrow" reads wrong in January. Give the closed act dated lines instead: the unite block's paddling pool
(`P-UNITE/roof_pool`, `months` 5-9) closes with `un_pool_closed`, whose lines are the night's words with `"date": ["05-01",
"09-30"]` and the drained pool's with `"date": ["10-01", "04-30"]`. The same block's roof lap (`un_track`) reads the time
off a wall clock put up beside the track's bend (`{time}` in its lines). Checked in citysim (`UniteChecks`, homechecks.h).

### Windows that open

Any act with `"window": 0.1..1` (how wide: a vent 0.3, a casement 0.5, a balcony door 0.8) is a window that opens. E on a
shut one runs the act as usual (a look-out act keeps its lines and minutes: `city.act.window_look.prompt`, «открыть окно и
выглянуть») and opens it; E on an open one shuts it at once (the prompt says `city.act.window.shut_prompt`). The prompt
line says how it feels by the weather and the hour (`city.window.<open|shut>.<rain|snow|fog|cold|warm|night|day>`,
`FModel::WindowNote`), with a latch (`sail_cleat_snap`) opening and the sash's knock (`sail_bump_wood`) shutting. While a window of this visit is open, the soundscape hears the widest one
(`ULyudSoundscapeSubsystem::SetOpenAir`): its indoor/outdoor mix leans toward the outside by up to 0.35 (the wind, the
sea, the rain and the birds come in less muffled, the room tone goes quieter), never far enough to change the music's mood.
The windows shut behind him when he walks into another plot or starts over (`FModel::ShutWindows`, like the switches'
lamps); not saved. Where the window has a sash (below) it is drawn open too. Developer mode: `interiors.window_nearest`.
Checked in citysim ("small things that answer a touch").

### Doors, drawers and sashes that move

A wardrobe's two leaves, a kitchen cupboard's door, an inner window's casement or vent (and the round house's hex sashes),
a capsule bed's drawer move when the hero uses them. Blender (`blender/city/moving_parts.py`, called from `_homekit.py`'s
`wardrobe_thing`, `cupboard_thing`, `window_latch`, `twin_cylinder_house.py`, `capsule_tower.py`) cuts each moving piece out
of the building's detail mesh, leaves an inside behind it (the wardrobe's coats on their rail and a shelf, the cupboard's jars
and a pan, the drawer's blanket, the sky behind the casement; the hidden collision core is cut back to the back and sides)
and exports the piece once per shape as `blender/export/city/parts/<type>.glb` (`<type>` = kind + hash of the geometry, pivot
at the hinge or the slide's start). The building json lists them (`"parts"`, `"part_types"`) and `tools/city/interiors.py`
puts them on their things in `interiors.json`: `"parts": [{"type", "ue" (cm, world), "yaw", "swing"|"tilt" (degrees) |
"slide" (cm), "grip" (cm, world)}]`. `unreal/scripts/import_city.py import` brings them in as `/Game/City/Parts/SM_CityPart_<type>`
with the buildings (always together: a building's detail without its leaves needs the parts, and the other way round).

In the game `ULyudCityParts` (`Private/City/LyudCityParts.cpp`) makes a plot's parts only while the hero is within 25 m (gone
past 35 m): plain movable static mesh components, no navigation, out of Lumen and the distance fields, the interior draw
distance; a leaf, door or drawer blocks the pawn only, a sash nothing. Every tenth of a second it asks the thing
(`ULyudCityThings::IsThingOpen`): a window is open while it is open this visit (`FModel::ToggleWindow`, shut behind him as he
leaves), a wardrobe, cupboard or drawer while its page is up. Then the part eases there in about half a second (0.5 s a leaf,
0.55 s a sash, 0.42 s a drawer, shorter from half way; opening waits 0.12 s for the hand, which `TouchThing` sends to the
part's grip). It ticks only while one moves. A leaf, door or drawer knocks softly shut (`sail_bump_wood`); the opening
sounds are the acts' own (the wardrobe's creak, the cupboard's doors, the window's latch). Nothing is saved; the
townsfolk don't run acts, so they move nothing. Console `lyud.City.Parts.Report`, `lyud.City.Parts.Open 1|0|-1`; developer
mode `interiors.parts_open`. Citysim "doors, drawers and sashes that move". The motor ship's cabins have no parts yet (their
own builder).

### Things to open and pick up

The furnished homes answer more than a sit: a **wardrobe** (`what=wardrobe`, act `open_wardrobe`: what hangs inside by the
weather, a cold day finds the winter coat at the front) and a **kitchen cupboard** (`what=cupboard`, `open_cupboard`: jars,
the holiday's hidden sweets, the morning's coffee) open on E; a **kettle** goes on (`what=kettle`, `put_kettle`: five
minutes, a tea once a day) where the home had none; each home's **photo** on the bedside table is picked up (its first
line: what it shows) and turned over (the second: what is written on the back); a **note** left on the kitchen table
(`what=note`, `"rotate": "daily"`) is the resident's word of the day, another one tomorrow. Content
`tools/city/content/x_home_touch.json` (+ `strings/x_home_touch.json`): generic acts by `what`, the photos and notes by id
rule per home (`<plot>/<prefix>_photo`, `_note`). Things from `blender/city/buildings/_homekit.py` (`wardrobe_thing`,
`cupboard_thing`, `kettle` with its mesh, `photo_frame` with a small standing frame, `note_left` with a folded paper),
placed in four homes so far: Holm (P-T1H2, cobogo_house), Lev Markovich (P-T4H1, pilotis_curve_slab, his new red kettle),
Colette Bauer (P-SERPENTINE, serpentine_slab), Priya Tulegenova (P-UNITE, unite_block; her wardrobe keeps its old
"store" board). Reach audit clean; citysim "things to open and pick up in the homes". The Mac reimports the four types
(the frames, notes and the kettle are new meshes).

The same in the club rooms and the sanatorium (`tools/city/content/x_room_touch.json`, `strings/x_room_touch.json`, all by
id rule): in the Rassvet (P-CLUB2, workers_club) the radio amateurs' electric kettle (`radio_kettle`, a tea once a day, a
night line when someone was on the air late) and the note they leave each other (`radio_note`), the dance teacher's 1979
recital photo by the record player (`dance_photo`); in the Cog club (P-CLUB3, cog_club) a reader's note on the second
reading table (`cart_note`), the model makers' kettle (`workshop_kettle`, a cold-day line) and their glider photo
(`workshop_photo`) on the workshop benches; in the sanatorium (P-SANATORIUM) the paid-couch guest's photo on the cabinet
and their note on the blanket (`guest_photo`, `guest_note`). `_homekit.table_kettle` is a free-standing electric kettle
on a table top. Citysim "things to pick up in the club rooms and the sanatorium". The Mac reimports the three types. The
Aton club's own rooms, the station halls' staff corners and the Mayak keeper's annex are built by other systems (club
hall, `ALyudStationHall`, `south.py`) and do not take city things yet.

### Shut doors of real neighbours

A house with many flats keeps most doors shut but lets the hero hear who lives behind them (the stacked boxes, P-T3H2,
2026-12-12): every canyon door has its letter box and number card (geometry only), and a few doors of residents of
`PeopleData/townsfolk.json` get a brass name plate and a `door` thing (`door_<flat>`, `to=flat`) whose act (prompt
`city.t3.p.listen`) reads the plate (the first line, no condition) and then a sound of the hour that follows the
resident's life data: Akosua Virtanen's kettle at dawn (a lark), the empty flat while the Bakkers are at work and school
(`d: mon-fri`), the bosun's snoring after 22. Use only people who live in that flat, never invented ones. The open flat
next to them is the one whose resident lives there too (Solveig Pham, 3-03); a quest may send the hero to knock at a shut
door (`t3_tomato`: `have tomatoes` + `do t3_d304` in one stage). Checked in citysim `StackedBoxesChecks`.
### A thing that grows over the week

The terrace risers (`tools/city/content/x_p_riser.json`, 2026-12-12) show how to make one object change by the day, in both
the mesh and the words: Rimma Aoki's dress form (P-RISER2) wears four dress sets with complementary phases over a 7-day
round (`rimma_dress_0..3`: `phase=(7, 0, 2)`, `(7, 2, 4)`, `(7, 4, 6)`, `(7, 6, 7)`: pattern paper, the toile, the linen dress
with three suns, finished with seven), and its act's lines carry `"every": [7, r]`, one per day, plus one line that always
holds; both count days since the game began, so the words always describe what is drawn. Tomo Girma's drawing table
(P-RISER1) does the same in words only. A home's paid repeatable act is a `scene` proc whose act lines `pay` with `daily: 1`
(the seam on the Chaika, `aoki_sew`). Checks: citysim `RiserChecks` (`tools/citysim/riserchecks.h`).
### The Santos home (a family house)

The folded house P-T1H5 (origami_row house 3, the blue one) is a family home of five that answers the touch
(`tools/city/content/x_p_t1h5.json`, words `strings/x_p_t1h5.json`, pieces `blender/city/buildings/_santos.py`; the first
pass and quest `home_santos` stay in `stories.json`). Patterns other homes may copy:

* **The furniture follows the clock, and so do the words.** A dressing set and the lines of the thing that looks at it share
  their condition: the family table is laid for five 18-21 (`santos_dinner`) and `kitchen_table`'s line `table.d` holds
  `[18, 21]`; the school bags lie by the door 13-8 (`santos_bags`) and `hall_bags` says where they went at 8-13 (school on
  weekdays, the sea at the weekend). The drawing of the week on the children's wall comes from the weekly sets
  (`phase=(28, 7k, 7k+7)`, `KIDS_DRAWING` in the module) and `kids_drawing`'s 28 lines carry `"every": [28, r]` with the
  same cell, so its words always describe the picture on the wall (citysim checks 56 days).
* **A home act with hours.** A rule's `hours` and `closed` work in a house too: the loft's signal (`loft_signal`, quest
  `t1h5_express`) runs the evening express only 18-21 and otherwise shows Timo's timetable; the hopscotch on the garden
  paving (`garden_chalk`) is played 9-20.
* **A neighbour child as a regular.** The hopscotch is an `aim` game against Santiago Hakobyan (7, number four in
  townsfolk.json): a `regulars` entry in the building's own file with `plays: ["hopscotch"]`, `plots: ["P-T1H5"]` and the
  game word `city.game.vs.hopscotch`; three games a day, then the chalk's own lines.
* **Name plates that listen.** `_santos.name_plate` by every door of the row; the plates of the households townsfolk.json
  puts there (the Hakobyans at 0-04, the Nowaks at 0-06) tell what is heard through the door by the hour and the weekday
  from their duties (Chinedu at the hire shop Wed-Sun 9-14.5, Ji-hoon at the restaurant Wed-Sun 10-16, Santiago at school);
  the empty houses share one act.
* The rest: the garden's swing (a seat), sandpit (`rotate: daily`) and bike pile; the hall's height marks on a painted
  architrave round the street door (`_santos.door_marks`); the kitchen's kettle, cupboard, fridge door (notes, the railway's
  timetable that starts the quest) and note of the day; the parents' photo and wardrobe (`_homekit`); the toy box; the
  loft's model railway (on a toy chest, collision inside it), its log (a `did` line once the express has run) and the
  dolls' house (five dolls). Collection `t1h5_santos` (15 pieces, a driver's pass and three lollipops), dev points
  `city.pt.t1h5_*`. Citysim `SantosChecks` (`tools/citysim/santoschecks.h`).

### Sitting and lying

What is a real pose and what is a stand-in:

* **Sitting is a real pose** (any `seat`, any thing with `height`, an act with `pose: sit`): `AHeroCharacter::SitOn` (the
  restaurant's mechanism, `HandReach::ApplySit` in the hero's anim) on one pooled anchor. The seat's frame is the floor under
  the cushion's front edge facing the thing's `yaw`; the floor is a trace down from the cushion checked by
  `LyudCity::FModel::SeatFloor` (a hit up near the cushion is the seat's own box: the floor is `height` below it; a hit more
  than 60 cm from where `height` puts the floor, a stairwell or a hole, is not believed): the feet stay on the floor. The
  spot he stands up to is found as he sits (`StandOffsetFor`): in front, beside, behind (a bed: off its side), the first
  where his capsule fits (`ECC_Pawn`) with floor under it within 40 cm of the seat's; in front when none does. Seated, the
  view is held within a cone about the seat's facing (`APlayerCameraManager::ViewYawMin/Max`; half-angle the thing's
  `cone` prop 30..170, default 110: `FModel::LookCone`), let go on every way up. Any step (or Space) stands him up.
  Sitting down is eased, not a jump: the body goes from where he stood onto the cushion and turns to face out over 0.45 s
  (`AHeroCharacter::SitOn`/`KeepSeated`, a seat farther than 2.2 m is still taken at once), the view turns onto the seat's
  facing over 0.5 s and the cone is set once it is there (`TickSitView`); getting up, the view follows the body off the
  seat over 0.35 s (`CalcCamera`). A chair knocks (`sail_bump_wood`), a bed, sofa or armchair rustles (`sheets_rustle`).
* **The hand.** Using a thing standing (a switch, a latch, a tap, a wardrobe, a mailbox, a photo, a lift's door...) sends
  the right hand to it and back (`TouchThing`: `UHeroReachComponent::TouchToward`, only within an arm and with the hand
  free; not for seats, games, shows, counters he talks across or console runs). The fingers close by `what`: a switch
  pressed nearly straight, a latch, tap, kettle, bicycle grip or watering can's handle taken, a photo, note or the fish food
  at an aquarium pinched. A rally game at a `what=table_tennis` thing keeps a shake-hands bat grip low before
  him while it is played (the override hold at Grip, a handle capsule made once), a hit of his pushes it forward over 0.3 s;
  `EndGame` lets it go on every way out. No bat mesh is drawn yet (no prop of one). E runs the thing only while its own line is
  the one showing (`PromptAllows`), and nothing of the town's is offered on a ladder.
* **Lying is a camera stand-in** (the hero has no lying pose; the townsfolk's lying clips are on another skeleton): he sits
  on the bed's edge, hidden, and the view settles over 1.6 s (ease in-out) onto a pooled camera at the pillow, looking toward
  the nearest window view of the room (a thing of the plot with `topic=view` within 6 m, 1 m under to 2.5 m over the bed:
  `FModel::WindowFrom`), else at the ceiling. Any step, Space or E gets him up.
* **Sleep** (`"sleep": true` on a lie act: the hotel's and the sanatorium's night beds, `sleep_night` and its likes): once he
  is on the pillow the page shows an hour chooser (`city.sleep.*`): A/D or the arrows change the hour (round the clock, never
  the hour it is now: `FModel::SleepStep`), E sleeps, W/S/Esc/Space get him up. The first hour offered is the act's `until`,
  else now plus its `minutes` to the next whole hour (`FModel::SleepDefaultHour`). E: the screen goes black, the clock jumps
  to the hour (`UGameCalendar::SetNow`: the people's life resettles), the view comes back, a moment of the window, he gets
  up and the bed's line shows on the page.
* **Never stuck**: one seat at a time (a new sit stands him up first); the seat's anchor gone from under him (he is no longer
  seated but was never stood up): walking and collision come back (`RecoverFromSeat`, logged); a load while seated or lying:
  everything the hero was in the middle of here is let go (the text, the chooser, a game, a show, a fade, the pillow's view),
  he stands up where he would from the seat when the save had him there, else stays where the save put him; a townsperson
  can't claim the seat or bed he is on, and he can't take one somebody holds (`city.act.taken`). While a text or the chooser
  is up the seat's keys are the view's (`AHeroCharacter::SeatMove/SeatLeave`); the hooks only ask, the tick acts.
* Console: `lyud.City.Sit [thing id]`, `lyud.City.Lie [thing id]` (the nearest free one without an id, from anywhere),
  `lyud.City.Sleep <hour>` (lying: sleep until then). Developer mode: `interiors.sit_nearest`, `interiors.lie_nearest`.

### The reading page

An act with `read` opens a text in the reading view (`Private/City/SLyudCityBook.*`, made once, collapsed between texts,
hit-test invisible) instead of its page: what it is (`city.book.kind.<kind>`), the title, one page, `page 2 of 4` and the
keys. E, D or right: next (E on the last page puts it down); A or left: back; Esc, W, S, up, down or Space: shut; walking
2.5 m off, getting up from the seat it was read on, any screen or the game menu shut it too. Standing, his steps are held
while it is up; seated (an act with `pose: sit`: the library's reading pods), the seat's keys shut it. Each page read
(the opening and every page forward) passes the text's `minutes` (the usual smooth jump); leafing back costs nothing. The
page each text was left on is remembered (`b:<text>`); a text read to its end opens at its first page again. Reaching the
last page the first time reads it: the text's `collect` stamp, the HUD's `city.book.read`, the quest event
`read`/<text id>, and the plot it was read in (`r:<text>`), shown in the Read list: under the collections on
`lyud.City.Collections`' page, `city.read.list.*`, per place (`city.plot.<plot>.name`, else its teleport name).

`texts` (any content file; `tools/city/content/reading.json`, words in `strings/reading.json`):

```
"texts": {"<id>": {"title": "<key>", "kind": "book|notice|ledger|newspaper", "minutes": 0..30 (2),
                   "collect": "<set>/<piece>", "gen": "town_paper|paper_archive|cup:<id>|sail:<sheet>|regulars:<plot>" (optional),
                   "pages": ["<key>", {"k": "<key>", <line conditions>}, [<alternatives>], ...]}}
"acts":  {"<act>": {..., "read": {"texts": ["<id>", ...], "rotate": "use|daily"}}}
"acts":  {"sleep_night": {..., "pose": "lie", "sleep": true}}
line condition: {"k": "<key>", "read": "<text id>"}
```

A page is a key, a line with conditions, or a list of alternatives: those whose conditions hold now, one of them by the
days since the game began (the newspaper's second page changes daily; a page with none holding is left out). 1..12 pages,
at least one with no conditions; a notice and a newspaper are drawn on paper. `--check` fails on an unknown text, a text
without pages, a `read` act on another kind, `sleep` without `pose: lie`. Now: six texts (`birds_starlings`,
`library_rules`, `cog_minutes`, `paper_today`, `kids_hedgehog`, `cookbook_soup`) on the library's pods, catalogue and
children's wall, the store's, clinic's, hall's and club's shelves and every daily paper; the set `reading`. Console
`lyud.City.Read <text id>|next|prev|close|list|all|clear`; developer mode `interiors.read_nearest`,
`interiors.read_all` (toggle: every text read / none), `interiors.read_list`.

### Stays

A stay is a voucher for some days at a plot that keeps a regime: the sanatorium «Корона»'s course of cure (stay `san`,
`tools/city/content/x_p_sanatorium.json`, words in `strings/x_p_sanatorium_course.json`). Declared in a content file's
`stays` section, written to `interiors.json` `stays`:

```
"stays": {"<id>": {"plot": "<plot id>", "curfew": [from, to), "act": "<act id> | <line key> | <prefix>.*", "allow": ["<act id>", ...]}}
```

* An act's `stay` (`{"id", "days"}`) starts it when it runs (on one already: the days are added). The model keeps the first
  day (since the game began) it no longer holds: `s:<id>` in the save; `FModel::OnStay`, `StayDaysLeft`, `StartStay` (0 days
  ends it), `GetStays`.
* Lines, pages and topics ask `"stay": "<id>" | "!<id>"`. An act's `needs_stay` sends those without the stay to its `no_stay`
  act (`FModel::ActIndexNow`): words only when it is a `_closed:` act (target `closed`), else a real act with its own price,
  staff and limits (`IsWordsOnly`). So one thing can sell the voucher to those without one and extend it for those on it.
* The curfew: while the hero is on the stay, in its hours every thing of its plot whose act is not lying (`pose: lie`), not
  selling a stay and not in `allow` does the curfew act instead (words only: the duty nurse sends him to bed). Developer
  mode's open-all lifts it.
* A daily act's `once` line stays today's line all day (reading it twice does not skip to tomorrow's part): the dining
  tables' stories, a part a day, end on a plain line that stays.

**The course at «Корона».** The cloakroom window: a 3-day voucher (`san_voucher`, 90 ₽), on one an extension by 4 days
(`san_extend`, 100 ₽, once a day: 7 days in all). The health-resort book `san_course` (9 stamps, only on the voucher): the
springs «Корона-1» at 8, «Янтарная» at 13, «Маячная» at 18 (`san_pump` at the pump room, `h` windows; off the hour no stamp),
the morning exercises (a won rally, 7-9), quartz (the doctor, weekdays), the oxygen cocktail, the health path (`san_walk`,
the route map in the treatment room, 7-21, a fade), quiet hour lying on the couch 14-16 (`san_quiet_hour`), the evening in
the lobby 19-23. The book is read in the treatment room's card index (`san_book`, text `san_course_book`: a page per stamp).
The regime board shows the guest's own day; the other couch is a free night bed on the voucher, the paid night otherwise;
curfew 23-6 (`city.san.curfew.*`; the night bell, the clocks, the radio and the switches still answer). The dining room:
the window table (Gromov, a cosmonaut's backup's backup, and Sonya with her violin: `dining_1_b`) and the chess table
(Tamm and Sazonov and their 1961 game: `dining_2_b`) tell their stories a part a day (nine each) while that pair is in
the town; the guests' own chairs have their things, and the other pairs of guests who take those chairs in turn their own
words (the flags `guest_<name>`: docs/town_life.md "The hero's tables"). The doctor's topics `sand.course` and `sand.discharge` (offered with all nine stamps, once), the nurse's
`sand.curfew`; the quest `sanatorium_course` ends with the discharge and the item `san_diploma`, which, carried, gives a
quarter more air underwater (`ULyudSwimComponent`). citysim plays the whole course on the real data (`CourseChecks`).
The guests are townsfolk (`tools/town/sanatorium_guests.py`, docs/town_life.md "The sanatorium's guests"): they eat at
these chairs, which holds them from the hero while they sit there.

A text with `gen` is set by the game each day (`ULyudTownPaper`, docs/town_paper.md): the daily paper `paper_today`
(`town_paper`) and the library rack's archive `paper_archive`; its own pages show only when the paper's data is missing. The
notice boards (`look_lost`, `look_club`, `look_health`, `look_wallpaper` and the acts like them without lines of their own)
read `notices_<board>` (`tools/city/content/x_notices.json`, written by `tools/paper/paper.py`): dated notices by the calendar.


The course's procedures are played as scenes on the voucher (the pump room, inhalation, the mud bath, the Charcot shower,
massage, the doctor's check, the evening waltz): docs/sanatorium_procedures.md.

### A corridor house: shut leaves, landings, a draft that grows

The ribbon block (P-T4H2, `ribbon_corner_block.py` `_house`, 2026-12-12): every flat door of the corridor house gets a closed
leaf in the shell (4 cm, recessed 10 cm from the corridor face, two faces only: its edges sit against the reveals), a lever
and a white number card; four doors of real residents of `townsfolk.json` (2-01, 3-02, 3-08, 3-10) also a brass plate and
a `door` thing whose act reads the plate, then a sound of the hour from the residents' life data (the pattern of the
stacked boxes' shut doors). The one open flat (3-01) keeps its leaf swung in against the wall. The landings of the glass
drum are ring floors only 0.75 m wide inside a railing: their things face along the ring (yaw = the angle) where a thing
facing the axis could only be reached from beside it (reach audit). The resident's draft is a text whose later pages carry
`did` of the quest's acts (`rcb_m_draft`: a page per landing looked at, the last once typed), so the reading view shows the
quest's progress in her words; the laundry's old serial gets its last page the same way. Citysim `RibbonCornerChecks`.

### A tower's landings by the lift

A tall slab whose storeys are only a shell (the Wave Tower, P-WAVE, `wave_tower._house`, 2026-12-12) gets a few landings
built where the lift stops, not whole storeys: per landing a floor slab and a ceiling slab over the core's plan (between the
inner faces of the facades, `yfi`/`ybi`: each bay's chord moved 0.3 m in), the core's side walls with the flats' doors at
the `B.flat` door points, a wall across the front with the stair's steel door (a `door` thing `to=staff` with words, the
stair is not walkable), the lift's tiled surround on the back wall. The ground lift and every landing's lift are one ring of
stops (`floors` with captions `city.lift.wave.*`, each a chooser of the others). Landings two storeys apart (5, 7, 9)
so no slab is shared. The open flat is built next to its landing the same way (slab extended, its far partition), and its
door is the hole in the core's wall. Citysim `WaveHouseChecks` (`tools/citysim/wavechecks.h`).
Two landings on adjacent storeys (7 and 8, for flats 7-05 and 8-04 one above the other) share a plane: the upper floor
slab's underside and the lower ceiling's underside coincide, so the upper slab is drawn without a bottom when the storey
below is a landing too (`under` in `_landing`). A riser pipe at the same (x, y) in both flats carries a telegraph act each.

### Lifts and storey links

Upper rooms behind solid cores (the shopping street of the unite block at z ~24 m, its flat at ~19 m and roof at ~52 m,
the stacked beam tower's gallery at 32 m, the capsule towers) are reached through door things that link storeys. A door
thing (kind `door`) with a link takes the hero to another thing (normally the door thing on the other floor): one stop
goes at once, several open a chooser on the page (`city.lift.title`, the stops' captions, `▸` on the chosen one,
`city.lift.keys`: 1-9 or A/D and arrows choose, E or Enter go, Esc/W/S/Space stay; his steps are held while it is up).
The trip: a camera fade to black (0.35 s), the hero placed 0.6 m in front of the arrival thing facing away from it (along
its yaw), standing still, 20 game seconds pass, a moment of black, the fade back (0.5 s). The spot: the model gives seven
candidates (0.6 m straight in front, 1 m, 0.6 m and 0.5 m to either side, 0.3 m and 0.75 m to either side, 1.4 m); for each
the game traces down from 0.6 m over the arrival thing's point to 2.6 m under it, believes a floor only 2.5 m under to
0.5 m over that point (`FModel::LiftFloorOk`) and tests the hero's capsule standing on it (`OverlapBlockingTestByChannel`,
`ECC_Pawn`); the first that fits wins, none: he stays where he is and the prompt line says `city.lift.blocked`. The act
still runs first (its `sound`, quest events, stamps); the plot round the hero is asked again on the next tick (a `visit`
when it changed). Not while seated. Townsfolk are not affected. A lift car's door (`FModel::IsLiftCar`: a chooser of two or more
stops, or a door whose own id says `lift`; stairs, ladders, hatches and gangways are not) runs its doors and motor as the
screen goes black (`lift_doors`, `lift_start`) and rings and opens at the other floor (`lift_ding`, `lift_doors`): the
cable car's station lift one-shots, no loop. The stops' chooser is written again on a language switch while it is up.

```
on a door thing (B.thing(..., to=..., floors=..., oneway=...)), on an id rule's props, or on its act:
  "to": "<thing id in the same plot>" | "<plot>/<thing id>"                      one stop: at once
  "floors": [{"k": "<caption key>", "to": "<thing id>" | "<plot>/<thing id>"}, ...]   2..9 stops: the chooser
  "oneway": true                                                                no way back asked (a slide, a hatch)
```

A `to` that names no thing and has no slash keeps its old meaning (the caption word of a plain door: `roof`, `staff`,
`flat`): no link. interiors.py writes `"floors": [{"k"?, "to": "<full thing id>"}]` (+ `"oneway": 1`) on the thing and
`--check` fails on a stop that is no thing, a stop to itself, a chooser stop without a caption or with a caption that is no
string, more than 9 stops, and a stop that cannot bring the hero back through the links (directly or stop by stop) unless
`oneway`. So declare lifts in pairs: the ground floor's door `floors` to the upper doors, each upper door `to` (or `floors`
back to) the ground floor's. Captions are the building's own string keys (`city.lift.<building>.<floor>`). The model
(`FFloor`, `FThing::Floors`/`bOneWay`, `IsLift`, `FindLiftTarget`, `LiftSpots`, `LiftFloorOk`, `LiftReturns`) is checked in
citysim, with a real-data check that every stop has a way back. Console `lyud.City.Go <thing id>` (to any thing, as a lift
would put him there); developer mode `interiors.lift_nearest` (the nearest lift door within reach of the list: its chooser,
or at once). Declared by the unite block, the stacked beam tower, both capsule towers, the cube houses, the wave tower and the lifeguard towers (`lifts: 26 doors` in the interiors.py summary).

**A stair that is a storey link, and a loft reached from below** (the Duboviks' cube, P-T2H1, `cube_houses` `DEEP`): a
stair that cannot be walked through the geometry (the cube's pillar: 8 m of rise in a 3 m hexagon, through the deck slab)
is modelled where it is seen (a steep open flight up the street room's back wall into a dark mouth in the pillar; a hatch
with a hoop rail in the living floor) and linked like a lift: `B.thing("stair_g", "door", ..., to="stair_living")` and back
(`to` naming a thing is a one-stop link: no chooser), with an act of its own words (`t2h1_stair_up`/`_down`, `like:
door_any`). Inside the cube the flight between the living level and the bedrooms is real (open treads in the shell). Its
treads have chamfered nosings (`_tread`): reach_audit counts every near-vertical shell face as a wall, and a square
tread edge two steps up reads as one in the 0.45 m band; the stairwell is 0.2 m wider than the flight on each side and runs
0.25 m past its foot, or its rim and balustrade (grown by a cell) wall off the treads. The nook under the ridge has 1.3 m
of headroom: nobody stands in it, so its things sit at the loft's edge facing the room below (yaw toward the bedroom) and
are reached from the bedroom floor (looked-at and `take` things: up to 2.9 m over the floor), never seats or beds up there.
The same deep home is built a second time on P-T1H1 (the last cube, c5, `DEEP2 = 4`, `STORY = "berzins"`: the sisters
Isla and Marketa Berzins) beside the flatmates' lift cube: one set of functions, the household's own props behind
`STORY` branches, and the thing and spot ids renamed by `_i` (`cu_*` -> `cz_*`, `stair_g` -> `cz_stair_g`) only while
`_deep_house` runs, so the Duboviks' export stays byte-identical and the two homes on one plot never share an id.
The serpentine slab (P-SERPENTINE, 2026-12-12) uses a pair per end lobby the cheap way: no shaft drawn, only steel doors
on the lobby's back wall and on the core's back wall at the first-storey gallery (`serpentine_slab._lift_doors`), the
things `core<c>_lift` (`to: gallery_lift_<c>`) and `gallery_lift_<c>` (`to: core<c>_lift`), one act per pair with its words
(`sp_lift0`, `sp_lift2`, `like: door_any`). The same flat gets a light switch with a numeric radius (`switch=1.5`) beside a
tank whose light is its own `B.lamp(..., fixture=False)` under the hood: E turns the tank's light only, not the room's.

### Reach audit

`python3 tools/city/reach_audit.py [type ...]` (numpy, no bpy; exit 1 on errors) asks of every thing in `interiors.json`
whether the hero can walk to it. The export json has no floors, so it reads the collision shell (`SM_<type>`, the first mesh
of `blender/export/city/<export>.glb`): a 0.2 m grid of vertical hits; a walkable node is an up-facing face with 1.6 m over
it and no wall (near-vertical shell faces, grown by one cell) 0.45-1.7 m over it; virtual ground at the building's z 0 where
the shell has none; nodes join within 0.5 m of height (stairs, ramps, door holes); the street is the grid's border; lift
links (`floors`) carry reachability to the game's seven arrival spots. Per thing: `a` a floor under a standing place 0.6-1.2
m in front (seats: floor within 0.3 m of `pos.z - height`), `b` the place clear, `c` connected to the street, `d` every lift
stop's arrival spot walkable, `e` headroom >= 1.8 m; warnings: `y` reachable only beside/behind (check the yaw), `los` a wall
between the place and the thing, and a glb older than its json (stale shell: rebuild). It cannot see `B.detail` (railings,
ladders, chairs: no collision), ALyudDoor leaves (doorways are open holes), the terrain (flat at z 0) or a real capsule
sweep, so a `c` it reports is a lead to walk-test, not a proof, and a pass is not one either.

`python3 tools/city/place_reach_audit.py [-v]` (a report, always exit 0; ~20 s, most of it `terrain.tracks()`) asks of
the places rather than the things: every place with things has a way in (a street entrance in its export, which
import_city turns into an unlocked ALyudDoor; an open type: kiosk shelter, shell market, fair canopy, lifeguard tower; a
promenade unit's open doorway; a link from another plot: the ship's launch), some thing of it is open some hour of the
week with its staff on shift (quest_audit's `shift_roles`), lift and launch links, teleports, quest visits, dwelling doors
`W#-D###` and plot ids name things that exist, every role of the plan's staff has a duty somewhere in the people's life,
every map place to find and every named plot is mentioned by some string the hero can meet outside that place (a quest,
a notice, the paper, a line, a trail name), and every place of `tools/south.py` can be walked to within its found radius
from the trails, the routed tracks and the beach (a 2 m flood over `world_map.height`, steps up to 44 degrees). 2026-12-05:
four houses were named nowhere (P-SERPENTINE, P-T2H1, P-T3H1, P-UNITE): the town notice board's own lines
`city.look.lost.6..9` (`strings/boards.json`, `tools/paper/paper.py` BOARDS) now point to each.

### After a quest

A finished quest leaves a trace at its place: the `"after"` section of a content file, `{"<quest id>": [{"act": "<act id>"
| "topic": "<staff topic id>", "k": "<line key>", "once": true?}]}`, puts each line at the end of that act's (or staff
topic's) lines with the condition `"quest": "<quest id>.done"` (`interiors.py` `apply_after`): the aquarium shows two fish
once the Head Doctor has a friend, the notice board a thank-you, the cashier's answer remembers who brought the news. The act
must show its lines (no game, procedure, reading view or screen) and should be the quest place's own (an act on things in
other buildings would show the line there too); the line takes its turn in the act's rotation like any other (`"once"`: shown
once per thing, else for good). `"hide": [<line keys of that act>]` makes the lines the quest proved untrue (the clock
that stood still, the empty saucer) wait for `"quest": "!<quest id>.done"`, and `"show": [<line keys>]` makes the lines of a running story that the
quest settles (the sandal back with its owner, the second fish in the tank) wait for `"quest": "<quest id>.done"` instead of
their day of the calendar (their `after`/`before` are dropped): the town answers what the hero did, not the date. An entry
may be `show`/`hide` only, without a line of its own. The quests' traces are in `x_quest_after.json` (words in `strings/x_quest_after.json`);
`--check` fails on an unknown act, topic, quest or string.

### Staff talk

At a counter whose act (or thing) has `topics` and whose staff is on shift, E opens a chooser on the page instead of the
shop or the act's page: the title is the name of the staff member on shift nearest the counter (`UPeopleLifeSubsystem::
GetDisplayName`; `city.talk.speaker` when nobody is drawn), the act's line on top, then numbered entries (`city.talk.entry`,
`city.talk.entry_new` for a topic not heard yet, `▸` on the chosen one) with `city.talk.buy` first when the act sells. 1-9
pick at once, A/D (left/right, up/down) move, E asks, Esc/W/S/Space or walking 2.5 m off leave; the hero's steps are held
while it is up. An answer's lines come one per E (`city.talk.keys_answer`, the last `city.talk.keys_back`), then the chooser
again with the topics of now (a `once` topic heard is gone; a `heard` line or topic may open). A topic is offered only when
its conditions hold and at least one answer line holds now; at most 8 per counter, at most 6 lines per answer. Nobody on
shift, the plot shut (its closed words), a game, a show, a text, sitting or lying, or minutes behind a fade: no chooser,
the act runs as before. `@open` shops without staff never talk. Asking: the lines that hold now (a `once` line only the
first time), the quest event `ask`/<topic id> every time, the topic heard (`h:<topic>` in the save), and the first time
its `collect` stamp (`staff/<trade>`: the collection "Faces behind the counters", 31 pieces).

```
"acts":   {"<act>": {..., "topics": ["<topic id>" | "@<set>" | {topic}, ...]}}     (a rule's "topics" too: its things)
"topics": {"<act id>": [ {topic}, ... ]}                                           (any content file: adds to that act)
"topic_sets": {"<set>": [ {topic}, ... ]}                                          (shared: "@rassvet" = the film topic)
{topic} = {"id": "<trade>.<topic>", "k": "<title key>", "lines": [<line keys or {"k", <line conditions>}>],
           "once": 0|1, "gives": {"collect": "<set>/<piece>"}, <line conditions: the topic is offered only while they hold>}
line conditions (everywhere): h, d, date, after, before, once, every, festival, weather, have, count, read, and
  "did": "<act target>" | "!<target>" (the hero has done it at least once: watched the film, played chess, the telescope),
  "heard": "<topic id>" | "!<topic id>",
  "quest": "<quest>" | "<quest>.<stage>" | "<quest>.done" | "!..." (where ULyudQuests has it now: a topic whose asking is a
           quest's "ask" objective names that stage, so a stamp got before the quest began does not offer it, with its
           thanks and pay, at another stage: market.moons is "jupiter_moons.show")
```

The model (`TalkReady`, `TopicsNow`, `TopicOffered`, `AskTopic`, `ForgetTopics`, `TalkRole`, `HasDone`) is checked in
citysim; `did` is filled by every act run (`w:<target>` in the save; an old save seeds it from its uses). Content:
`tools/city/content/talk.json` with words in `strings/talk.json` (`city.ask.<trade>.<topic>` titles, `.N` lines): 31
trades (the six kiosks, «Тарелка», the library desk, the club buffet and cloakroom, the store's tills and departments, the
market, its bird/bait/tea stalls, fish shop, bakery, «Чайка», dumplings, pasties, beer, the book stall, souvenirs, rentals,
the photo desk, the clinic, the sanatorium, the hall bar, the fair, the sports café, «Шестерня»'s lending desk, the
lifeguards and the keeper), 93 topics, 218 answer lines, ru/en/ja. They point at each other: the film of the day at
«Рассвет» (one topic shared by the buffet and the cashiers), the library's stamp diary, the potter's week at the culture
block, Kesha the parrot, the chess regulars, the morning paper. The four photo quests' topics are in `photo.json` (topic sets
`photo_grandpa`, `photo_pier`, `photo_maru` on the workshop W1-U04, the lighthouse desk and the Cog's cloakroom; each has
a second topic, "I have the print", offered once the first is heard). `--check` fails on an unknown act or topic, a topic without
a plain line, more than 8, an unknown `did` target or `heard` topic, a `quest` naming no quest or stage. Console `lyud.City.Ask <thing id> [topic id] | list |
reset` (from anywhere, whatever the hour and staff); developer mode `interiors.topics` (heard, on the page and the log),
`interiors.topics_reset` (every topic new again), `interiors.ask_nearest`.

### Room tones

Each plot may name a tone: a quiet loop and sparse one-shots. Five times a second (the pick's rate, nothing per frame) the
nearest thing within 10 m on the hero's floor names the plot; its tone (or, while the plot is shut, the tone's `closed`
one) plays; none near, past the town box or a plot without a tone: silence. One 2D `UAudioComponent` (made once with
`UGameplayStatics::CreateSound2D`, kept in a UPROPERTY, never auto-destroyed) plays the loop: a new loop stops the old and
fades in over 1.5 s, the same loop only moves its level, silence fades out over 1 s; a loop asset that does not loop by
itself is started again. Level = the tone's `volume` x the soundscape's master and ambience volumes, kept down to 20 % as
`GetOutdoors()` goes to 1 (an open kiosk). One-shots: a pool id of the soundscape every `every` seconds (random in the
range, the model's dice) via `ULyudSoundscapeSubsystem::PlayEffect` 2-5 m from the hero at `shot_volume`. The loops are
loaded once when the file is adopted (`LoadObject`, a handful).

```
"tones":   {"<id>": {"loop": "<sound id>", "volume": 0..1, "shots": ["<sound id>"], "every": [min, max] s (12..30, 2..600),
                     "shot_volume": 0..1, "closed": "<tone id>", "weather": {"<weather word>": "<tone id>"},
                     "night": "<tone id>", "night_hours": [from, to] (23, 7),
                     "windows": 0..1, "floor": "wood" | "tile" | "lino" | "carpet", "about": "..."}}
"tone_by": {"<plot id>" | "unit:<variant>" | "<building type>" | "<plot kind>": "<tone id>"}     (first match in that order)
"sound_alias": {"<id an act uses>": "<soundscape id>"}                                           (page_turn -> diary_page ...)
```

`sound_alias` covers an act's sound and a tone's loop and shots alike: an id the soundscape cannot play goes to its alias
while one plays, and wins by itself once its own asset is imported (the stand-ins and what is still silent:
docs/sound_backlog.md, `tools/city/silent_sounds_audit.py`).

`night` (docs/audits/sound_places_1222.md): between `night_hours` (23..7 by default) that tone plays instead, before
the weather's (a block of flats: the neighbour's radio off, only a fridge, `flat_night`). `weather` and `windows`
(docs/indoor_weather.md): while open and a weather word holds, that tone plays instead (a full cafe
in the rain, the keeper's radio in the lighthouse); `windows` is how much of the rain on the glass is heard inside
(`ULyudSoundscapeSubsystem::SetNearWindows`, set with each tone, 0 outside). `floor` is what the hero's steps sound on in
the room and how it rings (`SetIndoorFloor`: boards, tiles or stone, linoleum, carpet; docs/sound.md "Indoors"); a room
that says none is linoleum. Every tone names one (citysim checks it).

interiors.py writes `tones` (with the loop's asset path, `/Game/Audio/<Group>/S_<id>_01`) and `plot_tones`. Since
2026-12-23 (docs/audits/sound_places_1223.md): 37 tones on 85 plots, every room with things has one but the fairground's
canopy (outdoors, its own sounds); a tone may have shots and no loop (a kiosk: the till, the punch, the paper); a tone
for a plot kind (`wall_flat`: the sea wall's open flats). `python3 tools/audiosim/map_ear.py` lists every room by day, night,
rain and shut, and the rooms that are silent, one short loop alone, or alike. Before that: ten tones
(`hall_quiet`, `reading_room`, `cafe_room`, `bar_room`, `kitchen_shop`, `shop_room`, `cold_counter`, `empty_room`,
`sport_hall`, `clock_room`) on 50 plots, all from sounds that exist (station hall, restaurant room and kitchen, the
vending hum, diary pages), except `clock_tick` and `ball_bounce` (silent until made). Console `lyud.City.Tone`; developer
mode `interiors.tone`.

### Sound ids

Every act `sound` is checked against the soundscape's pools (`Private/Audio/LyudSoundscape.cpp` `Groups`) and the files
(`audio/sounds.json`, `Content/Audio`): `python3 tools/city/interiors.py` prints the ids that play nothing, `--sounds`
the table. 16 aliases map ids the acts use onto existing ones (`page_turn`/`paper_rustle` -> `diary_page(s)`,
`coin(_drop)` -> `rest_coins`, `cup_clink` -> `rest_clink`, `plate_clink` -> `rest_plate`, `water_pour` -> `rest_pour`,
`purr` -> `cat_purr`, `shop_bell`/`bell_ding`/`bell_ring` -> `rest_bell`, `fridge_hum` -> `vending_hum`, `arcade_blip` ->
`console_game_far`, `pan_sizzle` -> `rest_sizzle`, `aquarium_bubbles`/`water_bubble` -> `swim_bubbles`); the game's own
page turns use `diary_page` (its wav exists under `audio/sfx/diary`, it plays once imported). Still missing (56 ids, no
file anywhere; the acts are silent until they are made):

| group | ids (acts) |
|---|---|
| games and sport | `air_rifle` (gallery), `ball_bounce` (basketball, school), `billiard_click`, `chess_piece` (12 acts), `dart_thud`, `foosball_rattle`, `pingpong_ball`, `ring_clink`, `mat_thud`, `weights_clank`, `bike_whirr`, `footsteps_run`, `whistle_short` |
| rooms and machines | `clock_tick` (8), `radio_tune` (14), `tv_hiss`, `vinyl_crackle` (12), `tape_hiss`, `projector_whirr`, `slide_click`, `jukebox_click`, `washer_hum`, `dryer_hum`, `sewing_rattle`, `wheel_hum`, `phone_dial`, `morse_beep`, `mic_feedback`, `train_clack`, `music_box` |
| hands and paper | `drawer_slide` (10), `pencil_scratch`, `paper_tear`, `stamp_thump`, `ticket_punch`, `scissors`, `chalk`, `brush_strokes`, `plane_wood`, `scale_clunk` (9), `hanger_clink`, `camera_flash`, `sack_rustle` |
| home and weather | `sheets_rustle` (20 beds), `kettle_whistle`, `tap_water`, `water_sip`, `steam_hiss`, `fire_crackle`, `wood_creak`, `wind_soft` (14) |
| music and voices | `piano_chord`, `choir_hum`, `waltz`, `school_bell`, `stage_curtain` |

Also known: the `Fishing` group is in the soundscape's list with no files; `Bikes` and `Railway` are imported but not in
the list (their ids play nothing from an act).

### How to add content (for the furnishing agents)

1. Declare things with `B.thing(id, kind, pos, yaw, **props)`; ids stable and unique in the building; then run
   `python3 tools/city/interiors.py --check` and `python3 tools/city/interiors.py`; read the table for your plot.
2. `shelf`: `topic=` `birds` `sea` `science` `poetry` `kids` `local` (=`history`) `music` `art` `cooking` `travel`
   `chess` `sun` (=`astronomy`) `garden` (=`gardening`) `engineering` `medicine` `poetry_sale` (a bookstall's sale table).
   Anything else reads the generic pages.
3. `board`: `topic=` `timetable` `lost` `club` `wallpaper` (=`school`) `health` `cinema` `prices` (=`market`) `rules`
   `exhibit` `painting` `view` `store` `catalogue` `logbook` `fair` `birds` (the feed-the-birds poster: points to the
   library's guide and the garden department) `garden` `kids` (=`toys`) `local` (=`history`, a case of local things)
   `medicine` `sun` `travel` (=`map`).
4. `machine`/`play`/`sport`/`craft`/`screen` (any kind works): `what=` `piano` `chess` `table_tennis` `billiards`
   `darts` `table_football` `shooting_gallery` `ring_toss` `lottery` `strongman` `fortune` `arcade` `jukebox`
   `record_player` `scales` `eye_chart` `checkup` `photo_booth` `telescope` `binoculars` `payphone` `fountain`
   `pump_room` `haircut` `barbell` `wall_bars` `punching_bag` `exercise_bike` (=`treadmill`) `pool` `basketball` `track`
   `dance` `vaulting_horse` `mats` `easel` `potters_wheel` `workbench` `sewing_machine` `darkroom` `school_desk`
   `study_desk` (homework, no teacher) `cooking` `blackboard` `cinema` `stage` `choir` `microphone` `tv` `aquarium`
   `slide_projector` `stove` `sink` `washing_machine` `radio` (a broadcast set; hall radios declared `jukebox` with
   `radio` in the id get it too) `radio_set` (a radio amateur's station). Some need staff on the plot: `cinema`
   projectionist, `school_desk` teacher, `checkup` doctor, `pool` lifeguard, `haircut` barber, fair games vendor,
   `choir` choir_leader.
5. `counter`: `shop=<id>` (see `counters.json`: `store_*`, `market_*`, `kiosk_news`, `cafe_tarelka`, `pharmacy`,
   `club_buffet`, `hall_bar`, `sport_cafe`, `library_desk`, `sanatorium_kiosk`, `seagull_cafe`, `fish_shop`, `dumplings`,
   `souvenirs`, `bakery`, `book_stall`, `beer_bar`, `pasty_bar`; `stories.json`: `kiosk_icecream`, `kiosk_tobacco`;
   `furnished.json`: `fair_*`, `market_tea`, `store_cafe`,
   `sanatorium_buffet`, `cafe_ice_cream`, `canteen`, `bookshop`, `hardware` (bird feed and feeders), `fabrics`,
   `toy_shop`, `corner_grocery`) and/or `service=` `cashier` `cloakroom` `tickets` `reception` `lending` `bar`
   `butcher` `fishmonger` `rentals` `repair` `pharmacy` `newspapers` `bank` (the savings bank: a talk) `records`
   `shoes`; a fair kiosk says what it sells with `trade=` `coffee` `icecream` `press` `toys` `snacks`. `role=` the staff
   role standing there; a house desk (`service=reception`, `role=concierge|caretaker|janitor`) is a talk that needs no
   staff. A role the plot lacks gets a staff variant (above).
6. `bed`: `rest=night|nap|private` (default by plot: sanatorium night, clinic nap, elsewhere "someone's bed"; a bed in
   a family's home is `private` even if it is a mat). `take`: `item=daily_paper|postcard` (once a day). `door`:
   `to=roof|staff` (a rule may give a caption of its own: the bridge house's lift `door_gallery`).
7. Keep the ids the auto layer uses where the quests rely on them (library `stack_*`/`core_wall_*`/`pod_*`, clinic
   `patient_0..2`, school `seat_*`/`teacher`, `workers_club/seat*`, `cog_club/chess*`, sanatorium `pump_room`), or give
   the new things the same props (e.g. `shelf topic=birds`, `machine what=scales`): the quests wait for `do read_birds`,
   `read_local`, `read_sun`, `cinema`, `chess`, `scales`, `eye_chart`, `checkup`, `photo_booth`, `pump_room`,
   `school_desk`, `blackboard`.
8. New words: add a theme file `tools/city/content/strings/<theme>.json` (ru first, real en and ja), new acts in a new
   content file; never edit generated files. Only existing item ids (new items need paid icons: game-items skill).
9. Stories (`tools/city/content/stories.json`, words in `strings/stories.json` and `strings/homes.json`): per-plot rules
   give one home's or one kiosk's things their own acts (`<plot>/<thing id>`, e.g. `P-T1H2/flat_books_sea` → `holm_log`);
   story acts have their own ids so the home quests (`quests.json` `home_*`) can wait for `do <act>`. Lines
   `city.home.<who>.<object>.<n>`; a building's running story on a board: `city.reg.<building>.<n>` appended to the
   board's generic act (`look_club_cog` keeps `target: look_club`). A refurnished home that renames a thing id breaks its
   rule (the check says which): rename the rule with it.

Rooms on no plot of the town plan are listed in `tools/city/extra_places.json` (front and yaw in Unreal metres and degrees)
and get their things like any plot: `P-HOME`, the hero's room in the club (`docs/hero_room.md`). An act with
`"open": "<screen>"` hands E to another system through `ULyudCityThings::OnOpen` (`books`: the library's classics; `home`:
the places of the hero's room).

### Pieces that come only at some hours

A collection piece can be tied to a line with an hour condition, so that it is earned only when that line can be shown:
Gunnar Okafor's rotator box in the capsule cluster (P-T1H4, `t1h4_dx`, 2026-12-12) gives only a hiss and a hint by day
(`h: [5, 20]`), the dusk line at 20..22, and after 22 one of three far stations, each line with its own
`"collect": "okafor_radio/dx_<station>"`. Lines with hour conditions must still cover every hour together (citysim's
"a line for every hour"). The same house has four shut doors of real neighbours (`door_<flat>`, the plate first, then
the sound of the hour from their life data) on landings with room before them, and the citysim `CapsuleClusterChecks`.

## 3. Game

* `ULyudCityThings` (tickable world subsystem, `Public/City/LyudCityThings.h`, `Private/City/LyudCityThings.cpp`): at world
  begin play `City/interiors.json` is read and parsed on a worker (`UE::Tasks`, bytes straight to the parser; the log says the
  milliseconds) and handed over on the next tick; the things simply appear a moment later (no file: no things, no tick). A
  load that restores the save before then keeps the record and applies it when the model arrives. Five times a second, and
  only while the hero is within 30 m of the box round all things, the model picks the thing in view from a 4 m grid (reach
  2.6 m from the eyes, in front, near the line of sight, on the eye's floor); one trace checks no wall is between; a door in
  view wins (doors poll E too). Not as a bird, on a bike, seated on somebody else's seat (restaurant, train), with a screen,
  shop or menu up (`ULyudInventoryUI::CanOpen`), while the NPC talk has E (`ANpcTalkDirector::IsEngaged`: somebody in front
  to talk to, or a talk going on; one press never both talks and buys), while the clock is running on. The prompt goes
  through `ULyudInventoryUI::SetPrompt` (built only when the thing changes; with a price `city.act.prompt_price`). E
  (polled) runs the act:
  * refused (`city.act.closed|no_money|needs_item|no_staff|daily_done|sit_first`): the reason on the prompt line for 2.5 s;
  * `price` via `ULyudInventory::Spend`, `give` via `Add` (unknown items skipped, logged at load);
  * `lines`: a page (`Private/City/SLyudCityPage.*`, HUD style, hit-test invisible, takes no input) with the title, the
    line and `E — next` / `E — close`; E turns through the lines that hold now once (a `daily` act shows today's one),
    walking 2.5 m away or any screen shuts it;
  * `minutes`: up to 15 pass over about 0.6 s (at most 30 game s a frame: the people's life steps 1 s at a time and must
    not run 900 steps in one frame), the hero's moves held meanwhile; more pass at once (the people's life resettles,
    cheap); with `fade` a camera fade to black, the time, a fade back;
  * `shop`: `ULyudInventoryUI::OpenShop` with the `shops` stock, title = the act's `title` (default `city.shop.title`);
    `needs_staff` is asked of `UPeopleLifeSubsystem::StaffOnShift(plot, role)` (role `*`: anyone); the one on shift says a
    greeting over their head once a visit (`ULyudTownTalkSubsystem::SayEvent(.., "counter_hello")`, sets
    `counter_hello_*` in `Content/Dialogue/town_barks.txt`; only if their body is drawn within 6 m of the counter);
  * `pose` `sit`: `AHeroCharacter::SitOn` on one pooled anchor (an actor at the origin, made again if it went away; the
    seat frame from the thing's point, yaw, `height` and a checked floor trace), a free spot to stand up to, the look cone
    (see "Sitting and lying"). A `height` outside 0.05..1.2 m is not believed (the usual 0.45, a warning): some exports gave
    the height over the building's base. A sitting act on a thing that is not a seat (a chess table, a piano: its point is
    the middle of the furniture) sits him on the nearest free seat of its plot within 1.6 m (1.5 m up or down: its chair,
    its stool; `FModel::SeatFor`); with none, on its `seat` spot when it has one, else it is used standing. `seat`
    (`[x, y, z, yaw, height]`: the cushion's point in cm, the way he faces, metres over the floor) is written by
    interiors.py for a sitting thing that is neither a seat nor a screen show: the nearest export spot of kind `seat` or
    `bench` within 1.6 m across, the thing 0.5 m under to 1.5 m over the spot's floor, not within 0.5 m of a seat thing
    (that one is found at run time and its holds respected), height 0.45 (the kit seats are not exported). `Sit` takes the
    frame from `FModel::SeatFrame`. Now: 29 things have a spot (barber and salon chairs, school desks, club chess and pianos),
    57 sit on a seat thing (the garden chess, sewing and potter's stools are declared seats now), 2 are used standing (two sanatorium treatment machines);
  * `pose` `lie`: he sits on the bed's edge (the body holds there) and the view settles onto a pooled camera at the pillow
    looking toward the room's window or the ceiling (the hero hidden meanwhile); with `fade` the switch is made in the dark;
    once the time has passed he gets up by himself after 2.5 s; any step, Space or E gets him up at once; a `sleep` act
    opens the hour chooser. The view and the hero's visibility come back on every way out (standing up, the hero gone, a
    load, the level ending). No lying animation: none to reuse safely;
  * `read`: the reading view (see "The reading page");
  * `screen`: the show (see the act field), subtitles 2.8..7 s each by length, the minutes in equal shares as they come;
    over at E (`E — stop watching`), at getting up, walking off or any screen;
  * `sound`: `ULyudSoundscapeSubsystem::PlayEffect(id)` (an id without a pool plays nothing; see "Sound ids");
  * `topics` with the staff on shift: the talk's chooser (see "Staff talk");
  * a door with a storey link: the lift (see "Lifts and storey links");
  * quests: `Notify(event or "do", target or act id)` and `Notify("visit", plot)` at every use; also `visit` when the plot
    round the hero changes (the nearest thing within 4 m on his floor, five times a second; walking out between buildings
    keeps the last plot). A quest's last stage should wait for a `do` (or `have`), never a bare `visit`: the quest engine
    takes an event a later stage waits for as a skip-ahead (`errands.json`: `aoki_fitting`, `okonkwo_barber`).
* Default acts when a thing has none: seat sits; bed rests 2 h (`rest_hours`) with a fade; shelf reads 10 min (`read`/topic);
  board looks (`look`/topic); counter needs its `role` (`talk`/role); machine 5 min, play 20, sport 15, craft 30, screen
  30 with a fade (event = the kind's verb, target = `what`); take gives its `item` once a day; door shows a caption. Seats,
  beds and doors ignore the plot's hours; everything else keeps them.
* Rules in `Private/City/CityThingsModel.h` (`LyudCity::FModel`: `Load`, `Pick`, `Check`, `Run`, `NextLine`, `Nearest`,
  `NearestThing`, `ScreenFrom`, `NeedsSeatFirst`, `SeatHeight`, `Subtitles`, `SaveState`/`LoadState`,
  `ResetToday`/`ResetState`; also `IsShut`/`ActIndexNow` (the closed act), `GiveStamp`/`CountStamps`/`GrantSet`/`ClearSet`,
  `FindFree`/`Claim`/`Release`/`ThingsOfPlot`, `WeatherBits`), engine-free; `tools/citysim/run.sh` checks it (278 checks, the mini-games, sitting, sleeping, reading, the staff talk, the room tones and the lifts included) on `tools/citysim/fixture.json`, made-up
  acts in the test itself and the real file when it is built. Save record "CityThings" (pages, daily boards' days, today's
  counts, uses, plots visited); a New Game starts it over.
* Console: `lyud.City.Things` (count, the nearest five), `lyud.City.Do <thing id>` (run it from anywhere; sitting only
  when the hero is within 4 m), `lyud.City.Things.Show 0|1` (labels within 15 m), `lyud.City.Weekday <mon..sun>` (the clock
  on to the next such day, same time), `lyud.City.Collections [grant|clear <set|*>]`, `lyud.City.Sit|Lie [thing id]`, `lyud.City.Sleep <hour>`,
  `lyud.City.Read <text id>|next|prev|close|list|all|clear`, `lyud.City.Ask <thing id> [topic id]|list|reset`, `lyud.City.Tone`, `lyud.City.Go <thing id>`. Developer mode, group `interiors`:
  things nearby, use the nearest, reset today's limits, 500 rub., `interiors.open_all_hours` (toggle: no hours, days or staff
  asked; no closed acts), `interiors.show_things` (toggle: the labels), `interiors.collections` (the collections' page),
  `interiors.collections_all` (toggle: every set complete / cleared), `interiors.game_aim|game_rally|game_duel` (the
  nearest game of that type, from anywhere), `interiors.game_win` (win the game being played), `interiors.regulars` (the
  regulars' page; the log lists each one's style, skill, games, plots), `interiors.sit_nearest`, `interiors.lie_nearest`,
  `interiors.read_nearest`, `interiors.read_all` (toggle), `interiors.read_list`, `interiors.topics`, `interiors.topics_reset`,
  `interiors.ask_nearest`, `interiors.tone`, `interiors.lift_nearest`, `interiors.window_nearest`. Console `lyud.City.Game <thing id>|press [1-3]|win|quit|regulars`. Every city quest stage has a `dev` block written by interiors.py (`quest_dev`): a teleport in front of a thing
  that makes its first objective (`city.q.<quest>.<n>`), the clock an hour after it opens, `lyud.City.Weekday` to a day it is
  open, `Inventory.Earn` for its price, the items a later stage only checks; a stage's own `dev` in
  `tools/city/content/quests.json` wins key by key.
* Modes and exits. One mode at a time; the tick serves the first that is up in this order and returns (nothing else is
  offered, E is that mode's): lift trip, lift chooser, sleep chooser, staff talk, reading view, mini-game, show, page.
  Lying is ticked before them (a page may be up while he lies; the frame he gets up nothing else runs). Seated is a state
  under the others (a page, a show, a game or a text may be up while he sits). E at a thing starts a mode only when none is
  up and nothing else has the keys.

  | mode | starts from | ends on | what it gives back |
  |---|---|---|---|
  | page | E at a thing (idle, seated on our seat: its screen) | E past the last line, Esc, 2.5 m off, any screen, a mode that takes the page | the page widget removed |
  | show | E at a screen (idle or from the seat facing it) | E, Esc, the last subtitle, getting up (seated), 2.5 m off (standing), any screen | the page widget |
  | mini-game | E at a game thing (idle; sits on its chair first when the act sits) | the result, Esc (no result), walking off (standing), getting up (seated), any screen, `quit` | the panel collapsed, the result page |
  | reading view | E at a `read` thing (idle; sits first when the act sits) | E on the last page, Esc/W/S/Space, a step or Space on the seat, getting up, 2.5 m off, any screen or the menu | his steps (standing), the view collapsed |
  | staff talk | E at a counter with topics and staff | Esc/W/S/Space, 2.5 m off, any screen, Buy (the shop), no topics left | his steps, the page |
  | lift chooser / trip | E at a door with a link (idle, standing) | Esc/W/S/Space, any screen; the trip ends by itself | his steps, the fade back |
  | lying | E at a bed (idle) | E, Esc, a step, Space, woken after the time, the seat gone, not the hero | the view, his visibility, the seat |
  | sleep chooser | lying on a `sleep` bed | E (sleep), W/S/Esc/Space (up), getting up | the page; after the sleep the fade back, up, the bed's line |
  | seated | E at a seat, or a sitting act | a step, Space (the seat's hooks while a text or the chooser is up), the anchor gone, another pawn | the cone, collision and walking, the hooks |

  Every mode is also let go by a load (`ResetHeroState`: the fades, the held steps, the pillow's view, the seat) and by the
  level ending (`Deinitialize`). The F10 menu pauses the game: every mode waits under it. A fade to black (a jump of the
  clock, a sleep, a lift) is always followed by its fade back, or stopped by a load.

  Esc: the menu's input preprocessor (`FLyudMenuInput` in `LyudGameMenu.cpp`) sees every key before the game and, in a
  packaged build with the game focused, takes Esc to open the pause menu (in PIE it lets Esc through to the editor). So no
  UI of this game closes on Esc without the menu today: the shop screen, the restaurant, the game screen, the bird guide and
  the fish book poll Esc like we do, and the menu opens over them; they (and we) wait under it and are still up after it.
  Every mode of ours polls Esc as its way out (above) and has a key that is not Esc (W/S/Space, E, a step), so nothing
  depends on it; the menu change that gives Esc to an open mode is under "Open points for other threads".
* E and the NPC talk (`ANpcTalkDirector`, `NpcDialogue.cpp`, read only here). It binds E on its own input component
  (`bConsumeInput = false`) and takes the press in `Interact` when it has somebody in front (`TargetIndex`, found in its
  tick within 2.4 m and 22° of the view, in sight) or a talk going on, unless `PlayerBusy()`: the pawn hidden (lying, the
  ATON OS) or the player at an `AHeroSeat`. Its only public query is `IsEngaged()`; there is no busy or suppress call (the
  restaurant and the shop do not tell it anything either). Our side: the input runs before our tick, so `bTalk =
  IsEngaged()` read in our tick already covers a press the talk took this frame; every E of ours (the thing in view, the
  page, the show, the game, the text, the choosers, lying) is skipped while `bTalk`, so one press never does both. What
  remains: with one of our modes up and somebody stepping in front, E starts the NPC's talk over our page (ours waits).
* Perf ([perf checklist](../README.md)): no per-frame allocation, no actors or components per thing, nothing past the town box,
  the file parsed off the game thread.

### Hook for other systems

`ULyudCityThings::ActHook` (one listener): asked after an act ran (not refused, not a shut plot's words) with the thing, the
act id, the line key and the point; it may replace the page's line (one page then). `GetThingsByAct`, `ActOfThing`, `GiveStamp`
go with it. Used by the records and the radio (`docs/music.md`): jukeboxes, record players, radios and «Волна»'s request box.

### API for townsfolk

For the people's life (a townsperson who sits down in the café, reads at a library shelf, waits at a counter), on
`ULyudCityThings` (`Public/City/LyudCityThings.h`), the logic in the model and checked in citysim:

* `bool FindFreeThing(FName Kind, const FVector& Near, float RadiusCm, FCityThingRef& Out) const`: the nearest thing of
  `Kind` (`seat`, `bed`, `shelf`, ...; None: any kind) within `RadiusCm` of `Near` on about its floor (2.5 m up or down) that
  nobody holds and the hero is not sitting or lying on. Reads only the model's 4 m grid cells round `Near` (no pass over the
  ~1400 things), allocates nothing but the ref's strings.
* `FCityThingRef`: `Id` (`P-CAFE/chair_3`), `Kind`, `Plot`, `Location` (the thing's point, world cm: a seat's cushion), `Yaw`
  (the way it faces: a sitter looks that way), `SeatHeightCm` (a seat's or bed's surface over its floor, 0 otherwise), `bHeld`.
* `bool ClaimThing(const FString& Id, const UObject* Who)`: `Who` (the person's actor or any object that lives as long as the
  hold) takes it; true when it was free or already theirs, false when somebody else holds it or the hero is on it. The hold is
  weak: when `Who` is destroyed it goes by itself (checked five times a second). While held, the hero's E on that seat or bed
  is refused with `city.act.taken` ("Здесь уже сидят"); other acts (a shelf, a counter) are not blocked.
* `void ReleaseThing(const FString& Id, const UObject* Who)`: lets it go (only the holder can).
* `void GetThingsOfPlot(const FString& PlotId, FName Kind, TArray<FCityThingRef>& Out) const`: the plot's things of `Kind`
  (None: all), appended; a table by plot built once at load.
* Holds are not saved (the people's life places everyone again after a load) and survive a New Game of the city's state.
  The things appear a moment after the level starts (parsed on a worker): before that every call finds nothing.

### Open points for other threads

* NPC talk while a mode of ours is up (`NpcDialogue.cpp`, owner: the dialogue thread). `ULyudCityThings::HasModeUp()` is
  public for it; in `ANpcTalkDirector::PlayerBusy()`, after the hidden-pawn check, add (with
  `#include "City/LyudCityThings.h"`):

  ```cpp
  const ULyudCityThings* City = ULyudCityThings::Get(this);
  if (City && City->HasModeUp()) { return true; }
  ```

  Its tick then closes its talk and finds nobody while our page, show, game, text, chooser, lift or bed has the keys;
  seated alone is not a mode (he still talks to the café's waiter from his chair).
* Esc to an open mode instead of the pause menu (`LyudGameMenu.cpp`, `ULyudGameMenuSubsystem::HandleKey`), before
  `Open(false);` (with the same include):

  ```cpp
  const ULyudCityThings* City = bEsc ? ULyudCityThings::Get(World) : nullptr;
  if (City && City->HasModeUp()) { return false; }
  ```

  Esc then reaches the player controller and the mode's own Esc closes it (a second Esc opens the menu). The shop screen
  and the restaurant would want the same line with their own `IsOpen()`.

### How to test in the editor (Mac)

1. Build, run `Lvl_Scene01` (PIE or `-game`); the log says `LogLyudCity: CityThings: N things, M acts, K shops from City/interiors.json (0 unknown items)`.
2. `lyud.City.Things`: the count and the five nearest things with distances.
3. Teleport into a room (developer mode `interiors` teleports, or `BugItGo`), `lyud.City.Things.Show 1`: labels with id and act; the one in view yellow.
4. Look at a shelf: `E — полистать` at the bottom; E: the page, `E — дальше` turns, the clock jumps 10 min.
5. A chair: E sits (the view drops); a step or Space stands up.
6. A bed: E, the screen fades to black and back, the clock is 2 h on.
7. `lyud.City.Do <counter id>` with the staff away: `refused: За стойкой никого нет`; on shift: the shop opens.
8. A paid act with too little money: `Не хватает денег: нужно N руб.`; `lyud.Language en|ja`: no raw `city.*` keys.
9. Save, load: the shelf goes on at the next page (`CityThings: do ... line=` in the log).
10. A notice board twice today: the same notice; `Dev.Do time.plus_day`, again: the next one.
11. A window with a view or the promenade telescope at noon and at 23:00 (`lyud.Birds.Time 23`): sea by day, stars at night.
12. A bed: the screen goes dark, the view from the pillow at the ceiling, the clock on, he gets up by himself; again, and
    press W while lying: up at once, the view back, the hero visible.
13. The cinema (`Dev.Do interiors.open_all_hours`, a hall seat in P-CLUB2): he sits, the dark wide panel, subtitles one after
    another, the clock moving; E stops it. A home TV from standing: `Сначала надо сесть`; sit on the sofa: the TV is offered.
14. A shelf (10 min): the clock runs on over half a second, no hitch (`stat unit`), moves held meanwhile.
15. Talk to somebody in front of a shelf: E only advances the talk.
16. `P-BRIDGEHOUSE/gallery_bench_e1`: sit, stand up: on the gallery floor, not under it.
17. Developer panel, Quests: each city quest's stages jump to the right room, open, with the money.
18. Offscreen: `unreal/scripts/test_city_things.sh` (CITYTEST lines, PASS/FAIL).
19. A holiday (`lyud.Festival.Go new_year`): the club's board shows the holiday notice all day; `Dev.Do time.plus_day`: the
    next ordinary notice. `lyud.Weather.Preset rain`: the cloakroom asks for the wet raincoat.
20. Read two library shelves of different topics: the HUD says «Читательский формуляр: темы полок»: 1 из 15, then 2 из 15;
    `lyud.City.Collections`: the page with every set; save, load, the counts stay.
21. The café at 23:00 (`lyud.Birds.Time 23`): a chair says the chairs are up on the tables (no sitting), the bar is covered;
    with `interiors.open_all_hours` it sits again.
22. Darts (`Dev.Do interiors.game_aim`, or `lyud.City.Game <thing id>`): the panel with the bar, the marker running; E
    in the bright middle: `beat bull` in the log, the clink; five throws, then the result page and `game over on ...`.
23. Table tennis (`interiors.game_rally`): the ball crosses the bar, E as it reaches the window; too early: `beat early`.
    Against a regular the title says who; first to 3.
24. Chess at the club (sit at a board, E; or `interiors.game_duel`): the three moves on keys 1-3, the opponent's look under
    them; win (`interiors.game_win`): the stamp «Соперники за доской» 1 of 6, the regular's last word on the page.
25. `interiors.regulars`: the page of the ten regulars and what they play. Three chess games today, the fourth: the board's
    plain lines.
26. A switch (once a building has one) at night in a lit room: E, the room lamps go out (`switch ...: N lamps off`), again:
    on; walk into another building: back to the hours. A clock: `E — посмотреть на часы`, the page says the time.
24. Sitting (`Dev.Do interiors.sit_nearest`, or `lyud.City.Sit`): seated at the right height, feet on the floor; turn the
    mouse: the view stops about 110° either side of the seat's facing; W: up, beside or behind the chair if a table is in
    front, the view free again. Sit, save, load: standing, walking, not stuck.
25. A hotel or sanatorium night bed: E, the view settles toward the window; the chooser `Проснуться в 07:00`; D twice:
    09:00; E: dark, the clock at 9:00, the window, up, the bed's line. Again, and W in the chooser: up at once.
26. The library's reading pod (`P-LIBRARY/pod_1_01`): E sits and opens «Скворцы»: `стр. 1 из 4`; D, D, A, D, D: the last
    page, `Дочитано`, the stamp «Прочитанное: 1 из 6»; E puts it down; stand up, E again: page 1. A free newspaper: the second page
    differs tomorrow (`Dev.Do time.plus_day`). `lyud.City.Collections`: the Read list says where each was read.
27. The barber (`lyud.City.Go P-UNITE/barber_chair_1`, `interiors.open_all_hours`, E): he sits on the chair's spot facing
    the mirror (`sits on P-UNITE/barber_chair_1` in the log), not in the chair's middle; a garden chess table with no chair
    (`P-T1H1/deck_chess` has one; a garden board has none): the game is played standing.

### A choice among a resident's things (pick scenes at home)

The capsule towers (2026-12-12, `tools/city/content/x_capsule_r3.json`) reuse the payphone's `pick` step for a home's own
choice: Nora's cassette rack (`cap3_cassette`: three tapes, each with its own answer) and Ilmar's transceiver
(`cap3_tune`: three bands). A `scene` proc, `rotate: use`, an act-level `collect` stamp (`capsule_towers/kravets_cassettes`,
`singh_qsl`), so a later line elsewhere can say what the hero heard (`have`: the QSL wall's new card). The neighbours'
shut doors on the lift landings follow "Shut doors of real neighbours" (townsfolk.json residents of storeys 7, 13, 15).
Checked in citysim `CapsuleChecks` (tools/citysim/capsulechecks.h).
### A paid chore at a fixed hour (the pier lantern)

The pier tower's fourth pass (P-PIER, 2026-12-12, `tools/city/content/x_p_pier.json`) adds a chore the hero can do once a
day at dusk: the pier lantern (`pier_lantern`, act `px_lantern`) is a `scene` proc (`say` lower it, `pour` the paraffin to
the mark, `tap` the pump five times, `say` raise it), `daily: 1`, and its three act lines are mutually exclusive by the
weather (`fog`; `rain`/`snow` and `!fog`; only `!words` for the rest, so unknown weather still has a line) and each `pay`s
(25 r in fog, 20 otherwise). The hours come from the thing's rule (`"hours": [17, 24]`), and outside them the rule's
`closed` act (`px_lantern_day`) says when to come back, so a morning visit never spends the day's run. The same pass puts
three looked-at stops on the walkable spiral stair (things on the outer rail at hand height above treads 30, 59, 88:
reach_audit finds them from the treads) and a side quest (`px_evening`) that walks the room's work in order: forecast,
log, flags, lantern. Checked in citysim `PierChecks` (tools/citysim/pierchecks.h).
