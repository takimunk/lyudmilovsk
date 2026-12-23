# Scenes played through, round 6: cooking at a stove, eating at a table (2026-12-22)

Branch `interact-1222-s6table` from `interact-1222-feel6base` (`d13ffd77`). Files: `Private/Kitchen/`, `Private/Restaurant/`,
`Private/Diner/`, `Private/Food/LyudBite.cpp` and their headers, `tools/city/content/strings/kitchen.json`. Nothing shared
was touched: the hand is driven only through `UHeroReachComponent` (override holds, `TouchToward`) and the view through
`FLyudLookEase`; residents speak only through the town talk's existing moments (`ULyudTownTalkSubsystem::SayEvent`,
`rest_serve`). No new keys, places, activities or assets: every sound named is an imported one-shot pool
(`Content/Audio/{Food,Restaurant}`, `loop: false` in `tools/restaurant/sounds.py` and `tools/food_sounds.py`).

Line numbers below are the base's (`d13ffd77`).

## Audit

| # | Interactive | How often | Failing bar points (base file:line) | Rank |
|---|---|---|---|---|
| 1 | Every meal at a table (restaurant, diner): a bite, the chewing, a sip, the fork on the plate | every meal | (4) **silent**: `ULyudBiteSubsystem::Play` looks up `/Game/Audio/Food/S_<kind>_NN` (`bite_small`, `chew`, `sip`, `gulp`, `clink`, `scoop`), none of which was ever imported; the imported food takes are `S_food_bite_*`, `S_food_chew`, `S_food_swallow` (`LyudBite.cpp:599-622`). The chew, when there was one, was played in the same frame as the bite (`:359-360`) | 1 |
| 2 | Taking up the fork, spoon or cup; putting it down (Q, the plate emptied) | every meal | (3) the cup jumped from its saucer to the hand on the first frame (`BeginMeal` :82-84 starts at `Rest`) and back on the last (`ALyudRestDish::OnMealEnd` `LyudRestaurant.cpp:685`, `ALyudDinerDish::OnMealEnd` `LyudDiner.cpp:374`); (2) the fork appeared in the fist from nowhere and vanished at the end (`SpawnUtensil` :486, `Finish` :561) | 2 |
| 3 | The diner's dish served onto the counter | every order | (4) silent: the order path plays nothing (`LyudDiner.cpp:976-986`), the console's looks up `S_diner_plate_01`, never made (:813); (3) it appears on its place in one frame; (5) the waitress says nothing | 3 |
| 4 | The diner's self-service coffee | sometimes | (4) the mug under the tap and the pour look up `S_clink_01` and `S_diner_pour_01`, never made (:1197, :1218): the urn is silent | 4 |
| 5 | Seated at the diner's counter or in a booth | every visit | (1) "E — stand up" is shown for 3 s after sitting (:1514) and never again: sitting on with no dish looked at, nothing says how to get up | 5 |
| 6 | «Янтарь»: the menu card | every visit | (2) LMB opens the printed menu with the hand idle (`OpenMenu` :1573-1595); (4) put down in silence (`CloseMenu` :1597) | 6 |
| 7 | Kitchen: off the fire | every dish | (3) the vessel vanishes at the top of its lift, 20 cm up in front of his face (`EndLift` `LyudKitchen.cpp:1150`): no cleanup, the pan is not put back | 7 |
| 8 | Kitchen: the dish begun | every dish | (2) the pockets empty into a vessel nobody touches; the view stays where it was (`Start` :808-816) | 8 |
| 9 | Kitchen: a pot walked away from | sometimes | (6) every abandoned pot ends `Burnt`, which stays `Busy`: no other stove opens ("First I take off what is on the fire", `OpenPage` :570, `Start` :729) until he walks back to that one and presses Y | 9 |
| 10 | Kitchen: the recipes' page | every dish | (4) it comes up in silence (`OpenPage` :617-621) | 10 |

Not failing (checked): the stove's prompt follows the prompt rule (`SetPrompt` :410, `TickPot` :907-949); the page closes on
Esc, Space, Y and Tab, gives the move input back (`ClosePage` :646); a save mid-cooking gives the things back after a load
and a load empties the live pot (`OnBeforeLoad` :250, `OnAfterLoad` :261); the restaurant's sit, stand, menu and bill lines
follow the prompt rule (`SetPrompt` :1349-1410); E is not taken while eating (`TickHero` :1993); Q puts a meal down between
bites; a load refunds what was paid and not eaten (`OnGameSaving` :1693); the waiter's moments (`rest_sit`, `rest_carry`,
`rest_serve`, `rest_bill`, `rest_bye`) are already said by the town talk (`TownTalk.cpp` `TickRestaurant`); the diner's dish
and seat lines follow the prompt rule; bikes keep their hands (the stove, the seats).

## The scenes, step by step (after the fixes)

### Cooking

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| Walk up to a stove in its hours | `NearSpot` found 4x a second | free | his | – | the canteen's cook at her counter (staff talk, `TalkReady`) |
| First stove ever / a whole recipe in the pockets | toast once an approach (`ui.cook.hint_first`, `ui.cook.hint`) | free | his | – | – |
| Y: the recipes' page | `Page` up, move input ignored, `SetExternalScreen` | free | his (the page is a screen) | **the menu card's paper** (`rest_menu`) | – |
| Esc / Space / Y / Tab / the diary | page closed, move input back | – | – | – | – |
| A digit: the dish chosen | `Start`: things out of the pockets (fish with their grams, `PotBack*`), `Begin` | **to the vessel, stirring 0.9 s** (`StartStir`, free hand within 140 cm) | **eased down to the vessel** (0.3 s, within 250 cm) | the vessel set on the ring (`rest_plate` 0.45) | – |
| On the fire | `Cooking`, the prompt "<dish> is on the fire…" | free | his | the fire every 3.5 s (`cig_drag` for a pan, `swim_bubbles` for a pot) | – |
| A step opens | `StepOpened`: the step's line | free | his | the call (`banya_ladle` hiss / `cig_putout` / `rest_clink`) | – |
| Y: tended | `Tend` | to the vessel, stirring 0.9 s | eased to it | the spoon on the pot (`rest_clink`) | – |
| Not tended | `StepUrged` at 3 s: "Quick!", louder; the lid rattles 0.8 s; `StepMissed` at 5 s | free | his | the call x1.3 | – |
| Done / overdone | `Ready` (10 s), `Over`, `Scorching` 7 s before `Burnt` | free | his | the call; the rattle at the smoke | – |
| Y: off the fire | `TakeOffNow`: the dish in the pocket at once | on the vessel as it rises 20 cm toward him (0.75 s) | eased to it | – | – |
| The top of the lift | the dish's beat: result line, the taste 1.3 s on | still on it | – | the plate's knock (`rest_plate`) or the burnt hiss | – |
| Cleanup | **set back on the ring over 0.45 s**, then let go | **on it till it is down** | – | **the pan set down (`rest_plate` 0.35)** | – |
| Walking off | the empty vessel stands there; gone once he is 6 m off | – | – | – | – |
| Leaving mid-way | over 9 m: "still on the fire" once when it calls; **burnt with him away: taken off by itself**, told (`ui.cook.burnt_away`) | – | – | the hiss at the stove | – |
| Interruptions | a talk, the diary, a door: the pot's line waits for the slot (prompt rule); a load: the pot emptied, the things back; a new game: all reset; the hand let go wherever the vessel goes (`HideVessel`) | | | | |

### Eating at a table: «Янтарь»

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| In by the door, to a free chair | `SeatNearHero`, "E — sit down" (not with a door in view) | free | his | the room, the music (loops of the restaurant) | guests at their tables (`LyudRestaurantGuests`) |
| E: sat | `SitOn`, `SatAt`; bread and water ordered (12 s) | free | eased down to the table (0.45 s) | – | the waiter: `rest_sit` 1.6 s later |
| LMB on the menu card | `OpenMenu` | **a touch toward the card (0.45 s)** | the printed card | the card's paper, **at the card** | – |
| Order / Esc / Tab | money taken, orders due; the card closed | – | – | coins on the table; **the paper put down** | – |
| Waiting | the bread and water come first; anything on the table can be eaten | – | – | the kitchen, the pass's bell | the cook and the waiter: `rest_carry` |
| The waiter brings it | the tray from the pass, each dish set down in an arc | – | – | `rest_plate` / `rest_glass` as each lands | the waiter: `rest_serve` |
| LMB on a dish | `BeginMeal` | **the fork taken from beside the plate (0.5 s, palm down onto it, turning to the grip on the way up); the cup lifted from its saucer** | his | – | – |
| Bites | Down, Scoop, Up, Mouth, Back | the fork to the plate and the lips | his | **the fork in the food (`rest_clink` soft), the bite (`food_bite_soft`/`chewy`, a spoonful `food_swallow`), the jaw 0.3 s later (`food_chew`), a sip or gulp (`food_swallow`)** | – |
| Q, or the plate emptied | **`Lay` (0.45 s): back where it was taken from**, then the meal ends | the fork laid by the plate, the cup on its saucer | his | **the fork on the plate's rim / the cup on its saucer (`rest_clink`)** | – |
| The laid fork | stays by the plate, attached; taken up again by the next LMB on it; goes with the plate onto the waiter's tray when it is cleared | | | | |
| The bill | asked on the card; brought in a folder once all is served | – | – | coins | the waiter: `rest_bill` |
| E: up | `StandHero`, the meal ended, the card closed | – | his | – | the waiter: `rest_bye` |
| Interruptions | walking off mid-bite ends the meal at once (fork gone, as before); a load: the table and orders gone, the refund; a bird's flight: the lines and the card cleared | | | | |

### Eating at a table: «Чайка»

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| A stool or a booth looked at | "E — sit down" (polled 8x a second) | free | his | – | the waitress on shift, customers in the booths |
| E: sat | `SitOn` with the way out found | free | eased to the counter or the table | – | – |
| Sitting on | **"E — stand up" whenever the slot is free** (the prompt rule) | – | – | – | – |
| Ordering | `T` near the waitress: the trade screen; the dish taken out of the pocket | – | – | coins (counter trade) | – |
| Served (5-9 s) | the dish at his place | – | – | **set down from 5 cm and heard landing (`rest_plate` / `rest_glass`)** | **the waitress says `rest_serve` (once in 25 s, near him)** |
| Eating | as at «Янтарь» (the shared bite) | | | | |
| The burger | in the hand (`ULyudFoodSubsystem`), Q puts it away | | | `food_bite_*` | – |
| The coffee urn | E: a mug from the tray, under the tap, the lever pressed | the hand on the mug, then the lever | – | **the mug set under the tap (`rest_clink`), the pour (`rest_pour`)** | – |
| E: up | `SitHero(-1)` | – | his | – | – |
| Left alone | an unfinished dish cleared after 2 min, an empty one after 45 s (a laid fork goes with it) | | | | |

## Fixes (one commit each)

| Commit | Area | What |
|---|---|---|
| 279110bb | Table, sound | `ULyudBiteSubsystem::Play`: when no `S_<kind>` take exists, the soundscape's imported pools: `food_bite_soft` / `food_bite_chewy` (a spoonful: `food_swallow`), `food_chew` (none for a spoon), `food_swallow` for a sip (0.7) or a gulp, `rest_clink` for the scoop (0.6) and the clink; the mouth's at the mouth, the cutlery's at the plate. The chew 0.3 s after the bite. |
| 16e6067f | Table, hands | `EPhase::Take` (0.5 s) and `EPhase::Lay` (0.45 s): the cup from where it stands, the fork from beside the plate (its size and the table's height from the dish's bounds) or from where it was laid; palm down onto a flat handle, turning to the held grip on the way up. Q and the emptied plate lay it back before the meal ends; a laid fork stays by the plate (tag `LyudBiteLaid`, attached, destroyed with the plate through `OnDestroyed`). A click during Take is the first bite. |
| 68863624 | Table, diner | `ALyudDinerDish::SetDown` (5 cm, 0.3 s, `rest_plate` / `rest_glass` on landing) for every served dish; `ALyudDiner::Served`: the waitress on her `work_diner` shift within 12 m says `rest_serve` (once in 25 s). |
| 78b7b23f | Table, diner | The urn: `LyudDiner::PlayOr` plays the diner's own take when it exists, else `rest_clink` / `rest_pour`. |
| c989d81b | Table, diner | "E — stand up" while seated by the prompt rule (put up as he sits, again whenever the slot is free, rewritten on a language switch only while ours); cleared on a bird's flight whenever it is ours. |
| 7207dbc6 | Table, «Янтарь» | `OpenMenu`: `TouchToward` the table's card (0.45 s, within 85 cm, hand free), the paper at the card; `CloseMenu`: the paper again (0.4) while still at the table. |
| 7f49adc9 | Kitchen, sound | The recipes' page plays `rest_menu` as it comes up (not on a language rebuild). |
| 324aa1f1 | Kitchen, hands | `Start` runs `StartStir` once: the hand to the vessel and the view eased to it as the things go in; a vessel still loading gets it when shown. |
| 0027fe36 | Kitchen, cleanup | `EndLift` no longer hides the vessel: the top of the lift is the dish's beat, then `LowerT` sets it back on the ring (0.45 s, hand on it, `rest_plate` 0.35), `bVesselCold` keeps it there till he is 6 m off; `HideVessel` lets go of the hand. |
| d0a33a17 | Kitchen, leaving | A pot `Burnt` with him over 9 m off (no page up) is taken off by itself (`TakeOffNow(&Gone)`), told `ui.cook.burnt_away` (ru/en/ja). |
| 17d3df17 | Table, diner | A dish eaten during its settle is put on its place first. |

Balance: unchanged (the kitchen's windows, the restaurant's prices and waits, the diner's prices). The only rule change is
the burnt pot taken off by itself: it was a dead end (no dish to save), and the burnt count, stamp and diary line it gives
are what Y on it gave.

## Performance

- No new tick. The Take and Lay phases run in the bite subsystem's tick, which runs only during a meal; the settle runs in
  the diner dish's existing tick (a branch while `SettleT >= 0`); the kitchen's lowering and the cold vessel's distance check
  run in `TickVessel`, which already ran every frame of the kitchen's tick (one `Dist2D` while a cold vessel stands).
- Allocations: `BeginMeal` asks the dish's attached actors and bounds once a meal; `Served` looks the diner's staff up once
  a dish (`GetPerson` builds strings: three people, once per order); a laid fork is an actor that already existed. Nothing
  per frame. No render-state work beyond `SetActorLocation` on one small transient actor while it moves.

## Suites

| Suite | Result |
|---|---|
| `bash tools/kitchensim/run.sh test` | 393 checks, 0 failed (as base) |
| `python3 tools/check_unity_names.py` | 338 files, 0 duplicated, 0 shadowed |
| `python3 tools/check_localization.py` | 31837 keys, 11 problems (base: 31836 keys, the same 11: missing icon pictures) |
| `python3 tools/check_data.py` | 1 problem (37 items without icons, as base) |
| `bash tools/gripsim/run.sh` | all good (exit 0) |
| `bash tools/camfeelsim/run.sh` | 0 failures |
| `python3 tools/restaurant/seats.py` | `seats.json` written the same (32 seats, 12 the hero's) |
| `python3 tools/city/interiors.py` | only `ui.cook.burnt_away` added to the three city tables |

There is no offline restaurant or diner simulation; `unreal/scripts/test_restaurant.sh` and `test_diner.sh` need the engine.

## Risks

- The laid fork's place comes from the dish's bounds: a dish whose bounds include something wide (the restaurant's saucer
  under a cup is not a fork's dish; a bowl on its plate is) puts it at most 19 cm right of the middle. The palm-down pickup
  is a blend of the hold's frame, not a new pose: its look must be seen.
- `OnDestroyed.AddUniqueDynamic` on a dish: a dish destroyed by the end of the level takes its fork; a laid fork whose plate
  is only hidden (never in this code) would stay.
- The diner's waitress speaks a restaurant waiter's line set (`rest_serve`: "Enjoy your meal!", "Careful, it's hot", "Your
  order", one about the cook and the sunset). None names «Янтарь».
- The kitchen's empty vessel stays on the ring while he stays near (a canteen visit could leave it a minute); it is
  transient, never saved.

## Remaining weaknesses

- The taste after a dish is a toast: no spoon to the lips (no spoon prop at a stove, no new assets).
- At the diner, ordering is the trade screen at the counter (T near the waitress); seated in a booth he must get up to order.
- The waiter's and the waitress's own hands are residents' code (not touched); the diner's waitress does not carry the dish.
- Walking off mid-bite still ends the meal at once (the fork vanishes): an interruption, not the normal end.
- The steak's knife (left hand) still appears with the fork and goes with it.
- No tip exists in either place (none added: no new activities).

## Must be seen in the engine

1. **The fork taken and laid** (`lyud.Restaurant.Sit`, `lyud.Restaurant.Order rs_pelmeni`, wait or `lyud.Restaurant.WaitScale
   0.1`): LMB on the plate. The right hand should go down to a fork lying flat to the right of the plate, palm down on its
   handle, and bring it up turning into the usual grip over half a second; a quick click also takes the first bite once it is
   up. Q between bites: the fork goes back down beside the plate and stays there; LMB again picks up the same fork. Eat the
   plate up: the fork is laid, and when the waiter clears the plate the fork rides on the tray with it.
2. **The cup** (order `rs_coffee` or drink the water; at the diner a tea): the cup rises from its saucer into the hand and
   goes back down onto it at Q, with a soft clink, instead of jumping.
3. **Heard while eating**: each bite a soft bite sound, the chewing a moment after, a spoon of soup a swallow, a sip a
   swallow; the fork in the food a faint clink. The burger in the hand keeps its own sounds.
4. **The diner's plate** («Чайка», a waitress on shift, `T` at the counter, buy blini): 5-9 s later the plate drops gently onto
   the counter at his place with a plate's knock; the waitress nearby says one of the waiter's serving lines over her head.
5. **The urn** (E at the coffee table): a clink as the mug goes under the tap, then the pour.
6. **Seated at the diner**: "E — stand up" stays on the line; looking at a dish shows its line instead, looking away brings
   "stand up" back. Switch the language while seated: the line follows.
7. **«Янтарь»'s card**: LMB on the closed card. The right hand reaches toward it as the printed menu opens, paper heard at the
   table; Esc: paper again.
8. **Kitchen** (`lyud.Kitchen.Kit`, a canteen counter in its hours or the town hall's kitchen, Y): the page comes up with a
   paper sound. 2 (fried potatoes): the pan settles on the ring with a knock, the hand goes to it and stirs, the view eases
   down to it. Cook it out; Y on "Done!": the pan rises toward him, the result and the plate's knock at the top, then it goes
   back down onto the ring under the hand with a softer knock and stays there. Walk 6 m off: it is gone when he looks back.
9. **Kitchen, walked away**: put ukha on, walk 10 m off and wait about a minute: "Ukha burnt on the fire while I was away.
   I'll scrape the pan later.", a hiss far off; at another stove Y opens the page at once (it said "First I take off what is on the fire" before).
