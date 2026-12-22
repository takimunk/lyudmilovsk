# The kitchen: cook what you grow and catch

Backlog item 34 (docs/interactives_backlog.md). It ties the allotment (docs/allotment.md), fishing (docs/fishing.md) and
food (docs/food.md): the hero cooks at a stove of the town from his own harvest and catch, eats the dish, gives it to a
friend, takes his own jar of jam to the market's contest and sells fresh vegetables to the restaurant's kitchen.

## Where the code and data live

| Part | Where |
|---|---|
| The rules (engine-free C++) | `Source/Lyudmilovsk/Private/Kitchen/KitchenModel.{h,cpp}` (namespace `LyudKitchen`): recipes, the pot, the vegetables' sale |
| The game side | `Public/Kitchen/LyudKitchen.h`, `Private/Kitchen/LyudKitchen.cpp` (`ULyudKitchen`, a tickable world subsystem, saved as "Kitchen") |
| Offline test | `tools/kitchensim/run.sh test` (every recipe against the item table, food.json, icons and the three string tables; the pot's timing and quality; the sale; the taught recipes' stamps, topics, collections and seasons; one-kind fish); `recipes` prints the table |
| Words ru/en/ja | `tools/city/content/strings/kitchen.json` (items, `ui.cook.*`, `cook.diary.*`, the cook's talk, the quest), built by `python3 tools/city/interiors.py` |
| Town content | `tools/city/content/x_kitchen.json`: act `hot_plate`, collection `cook`, the canteen cook's topics, quest `own_supper` |
| Items | `LyudInventory.cpp` (`dish_ukha`, `dish_fried_potatoes`, `dish_fried_fish`, `dish_salad`), `Content/Food/food.json`, icons in `localization/assets.json` |

## Playing it

**Y** is the kitchen's key (E stays the thing's own: the canteen's counter still sells with E).

- **At a stove**, Y opens the recipes' page (its paper heard): each line says what it takes and what the pockets lack. A digit
  puts the dish on the fire: the ingredients leave the pockets ("fish" is the biggest fish of the catch), the vessel is set on
  the ring and the hand goes to it with a stir, the view eased down to it.
- **On the fire** the pot asks for a hand once to three times (the prompt line and a hiss: skim the froth, stir, turn the
  fish, salt): Y within five seconds. When it is done, Y takes it off. He may walk about meanwhile, but a pot that
  calls while he is away gets a toast only.
- **What comes of it:** not a slip: "splendid", and a portion more where the recipe has one; a slip or two: good or
  edible; left ten seconds after it is done: overdone (edible); fourteen more: burnt, nothing but a stamp and a diary line.
- A stove's hint ("Y: to the stove") is a toast once an approach, and only when the pockets hold a whole recipe. The very
  first stove (before any dish) says what Y does there even with empty pockets (`ui.cook.hint_first`), and the first slip
  ever says how long a call waits (`ui.cook.hint_slip`); both once, saved in `TaughtBits`.
- **The pot calls twice.** A step not tended calls again 2 s before it slips (`StepUrged`, `StepUrgeLeft`: "Quick!" before
  the step's line, the hiss 1.3 x louder, the lid rattles on the ring); an overdone dish smokes 7 s before it burns
  (`Scorching`, `ScorchLeft`: `ui.cook.scorching`, the same rattle). The windows (5 s, 10 s, 14 s) are what they were.
  `tools/kitchensim` plays a cook who walks about (answers a call in 1-9 s, a second call in 0.5-2.5 s): steps slipped 53 %
  without the second call, 21 % with it; dishes without a slip 48 % -> 79 %.
- **Off the fire** the vessel is lifted toward him (0.75 s, the hand on it, the view eased to it), then the plate's knock
  and the result line, and 1.3 s later a taste line by how it came out (`ui.cook.taste.<quality>.<n>`; the jam's jar line
  instead). The dish is in the pocket from the press (a save during the lift keeps it). Then the empty vessel goes back down
  onto the ring under the hand (0.45 s, a soft knock) and stands there until he is 6 m off.
- **A pot left to burn** while he is more than 9 m away is taken off by itself, told (`ui.cook.burnt_away`): a burnt pot
  stayed on the fire and kept every other stove from him until he went back to it.
- **After:** the diary's topic `cook` writes the day's dish by name (event `cooked <dish item>`), and the first dish without
  a slip (stamp `cook/fine`) is town talk (rumour kind `cook`, tools/rumours/rumours.py, remarks in
  tools/barks/lines/15_rumours.txt).

| Recipe | Takes | Gives | On the fire | Steps |
|---|---|---|---|---|
| Ukha | a fish, 2 potatoes, 1 dill | 2 bowls (+1) | 40 s | skim, salt |
| Fried potatoes with dill | 3 potatoes, 1 dill | 1 pan (+1) | 30 s | stir, stir |
| Fried fish | a fish | 1 plate | 24 s | turn |
| Salad from the bed | 2 tomatoes, 2 radishes, 1 dill | 1 bowl (+1) | 8 s (no fire) | salt |
| Strawberry jam | 6 strawberries | 1 jar | 45 s, a stove only | skim, stir, skim |
| Okroshka on kefir (June–August) | 1 kefir, 2 radishes, 1 potato, 1 dill | 1 bowl (+1) | 10 s (no fire) | salt |
| Fried smelt (March–May) | 3 smelt | 1 plate (+1) | 22 s | flour, turn |
| Herring with jacket potatoes (August–November) | 2 Baltic herring, 2 potatoes, 1 dill | 2 plates | 36 s | skim, salt |
| Draniki (September–March) | 4 potatoes | 1 plate (+1) | 28 s | grate, turn |
| Carrot and apple salad (all year) | 2 carrots, 1 apple | 1 bowl (+1) | 8 s (no fire) | grate |

The last five are taught by the town (below). A month outside a dish's season puts "(out of season)" after its name on the
page; it still cooks. "smelt" and "herring" are those kinds (`fish_smelt`, `fish_herring`): they leave the catch's bag with
their weight (`ULyudFishingState::TakeOne`), like the "any fish" of the ukha.

## Recipes the town teaches

The first five recipes are known from the start. The other five each have a stamp, `recipes/<id>` (`FRecipe::Learn` in
`KitchenModel.cpp`), and the page lists a recipe only once its stamp is there (`LyudKitchen::Knows`,
`ULyudKitchen::KnowsRecipe`). The page counts the ones still unknown ("ask the cooks and the sellers"). Its digits are
1–9 and 0, so it holds ten recipes (`LyudKitchen::MaxPage`).

The stamps come from staff talk (docs/city_interiors.md "Staff talk"): a topic at a counter whose answer gives the stamp.

| Recipe | Who | Act (topic) |
|---|---|---|
| Draniki | the commune canteen's cook | `buy_canteen` (`canteen.recipe_draniki`, in `x_kitchen.json`) |
| Fried smelt | the fishmonger in the lower town | `buy_fish_shop` (`fish.recipe_fried_smelt`, `talk.json`) |
| Okroshka | the market's dairy stall | `buy_market_dairy` (`dairy.recipe_okroshka`, `talk.json`) |
| Herring with potatoes | the sanatorium's buffet | `buy_sanatorium_buffet` (`sanatorium.recipe_herring_potatoes`, `talk.json`) |
| Carrot salad | the school canteen | `buy_school_canteen` (`school.recipe_carrot_salad`, `talk.json`) |

The collection `recipes` («Рецепты от людей», five pieces) is in `tools/city/content/x_kitchen_recipes.json`, with the
quest and the words in `strings/kitchen_recipes.json`. The collection `cook` has a piece for every recipe (thirteen).

**Quest `kitchen_recipes`** («Поварская тетрадь»): it starts when the canteen's cook explains her draniki. Ask the
fishmonger about smelt, then cook two dishes from taught recipes (`ULyudKitchen` sends `cook learnt` for a recipe with a
`Learn` stamp). Then tell the cook (topic `canteen.recipes`, offered with two `recipes` stamps). The reward is 30 roubles
and a loaf.

## The town cooks

`tools/barks/lines/18_home_cooking.txt`: residents out shopping talk about what they will cook, by the season (spring
smelt, summer okroshka and jam, autumn herring and draniki, winter cod ukha and a jar opened for tea). At the table at home
(`doing = eat_home`) the grown-ups and the children say a word about the meal. These are the same dishes the hero learns.

The stoves are the town's own things, found by their acts (`LyudKitchenImpl::StoveActs`); nothing is placed or drawn:

| Where | Thing | Fire | Hours |
|---|---|---|---|
| The commune houses' canteens (P-T2H2, P-T3H3) | the counter (the cook lets him to the second ring) | stove | 8–19 |
| The sanatorium's dining room | the buffet (the kitchen behind it) | stove | 7–21 |
| The town hall's kitchen, Bauer's and the Unité flat's stoves | the stove | stove | any |
| The lighthouse keeper's room, the cube houses' living rooms | the ring | hot plate (no jam) | any |
| A room of his own | any thing with `what=hot_plate` gets the act `hot_plate` (`"open": "cook"`): E opens the page | hot plate | any |

The hero's own room (backlog item 19, branch `hero-room`) only has to give one of its things `"props": {"what":
"hot_plate"}`.

## What the dishes are for

- **Food:** each is a `Food` item, eaten by hand like the rest (`ULyudFoodSubsystem`, food.json).
- **Gifts:** `tools/friends/content.py` GIFTS lists all nine dishes by the tastes that like them (the jam was there).
- **The jam contest:** a jar he cooked himself sets the garden's jar quality (`ULyudGarden::OwnJam`) to the worse of the
  berries' (his last picking, `HarvestQuality`) and the cooking's, so the market's Sunday contest judges his own jam.
- **The restaurant:** the «Янтарь»'s kitchen door (docs/fishing.md) takes vegetables and berries with the fish, Y there:
  12 things a day, a little over the market scales' best price (strawberries 9, tomatoes 8, dill 6, potatoes 5, radish 5).
- **Collection `cook`** («Поварская книжка», given by the engine): `ukha` `fried_potatoes` `fried_fish` `salad` `jam`
  `okroshka` `fried_smelt` `herring_potatoes` `draniki` `carrot_salad` `fine` (a dish without a slip) `burnt` `veg` (sold to
  the restaurant).
- **Quest `own_supper`** («Ужин своими руками»): ask the canteen's cook about her stove, cook a dish, cook three more,
  cook one without a slip and let her taste it (topic `canteen.taste`, offered with the stamp `cook/fine`).
  Quest events: `cook dish` (any), `cook more` (any after his first) and `cook <recipe id>`.
- **The canteens' cooks.** A counter's topics are offered only while somebody works at its plot (`FModel::TalkReady`:
  `UPeopleLifeSubsystem::StaffOnShift`), and a residential plot has no staff in the city plan (the counter sells as
  `buy_canteen@open`). `tools/town/commune_canteens.py` (an add-on to the generated town, run by `town_life.py`; `--check`)
  makes each commune house's canteen a workplace of the plot's id (`P-T2H2`, `P-T3H3`, kind `canteen`, activity
  `work_canteen`, a shell entered by the canteen's own door) and gives it two cooks from the town's jobless, Mon-Sat
  8-13:30 and 13:30-19. `tools/city/quest_audit.py` reports an `ask` whose topic is only on counters nobody works at.

## Performance

Nothing is spawned or drawn. The subsystem looks for the nearest stove four times a second over a handful of points, steps
the pot once a frame (a few comparisons) and builds strings only when the prompt changes.

## Developer mode

F7 group «Кухня»: `kitchen.kit` (ingredients for every dish once, and the five `recipes` stamps), `kitchen.cook` (what is on the fire is done at once
without a slip; nothing on: cooks the first dish the pockets allow). Console: `lyud.Kitchen.Info`, `lyud.Kitchen.Open`
(the page anywhere), `lyud.Kitchen.Cook <recipe>`, `lyud.Kitchen.Finish`, `lyud.Kitchen.Kit`.

## Not done yet

- The five taught dishes' icons are owed (prompts in `localization/assets.json`, listed in the night's icons list); their
  bite meshes are not made (they are held by their table look).

- The first Mac build of the engine side, a shot of the recipes' page at the commune canteen and of a pot on the fire.
- The four icons: the 2×2 Higgsfield grid is generated and pinned (`localization/icon_grids_kitchen.json`); on the Mac run
  `python3 tools/garden/icons.py --plan localization/icon_grids_kitchen.json`, look at each cell, import, diary sketches.
- A frying sound: `pan_sizzle` has no pool in the soundscape yet (the pan plays `cig_drag`'s crackle, the pot
  `swim_bubbles`, as stand-ins).
- The pot itself is not saved (a load mid-cooking gives back what went into it, `PotBack*`).
- No stove stands in the canteens' or the sanatorium's rooms: the counter is the way to the kitchen behind it.
