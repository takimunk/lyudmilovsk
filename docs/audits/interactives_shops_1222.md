# Everyday interactives: shops, food, smoking, counters (audit and fixes, 2026-12-22)

Branch `interact-1222-shops` from main `1659d118`. This is a code-only pass. No engine or compiler exists in the cloud box, so none of it has been
built or seen yet. The section "Must be seen in the engine" says how to check each fix.

The bar used for every interactive:

1. **prompt**: names the action in ru/en/ja and follows the prompt rule (one slot; take it when the line first appears or changes; show it again
   only if `!GetPromptOwner()`; after a language switch rewrite it only while it is ours; E acts only if `PromptAllows(this)`; nothing on E
   while `IsOnBike/IsLeadingBike`).
2. **hand**: the hand really reaches and grips (reach holds with owner and priority, `IsHandTaken` gating).
3. **ease**: things travel, nothing snaps (items to the hand, goods out of a machine, the view into a seat).
4. **sound**: a sound on use, from the pools that really have assets.
5. **response**: something visible happens (coins, steam, food getting smaller).
6. **exit**: a clean cancel (Esc/E/Q/walking away; the hold released, the prompt cleared, the input and the camera back, money refunded).
7. **save**: correct after a save and a load.
8. **words**: all three languages.

A note on sound pools: `Content/Audio/City` has no assets. The `City` pools (`water_sip`, `tap_water`, `sack_rustle`, `fire_crackle`...) play
nothing unless `Content/City/sound_alias.json` points them at a pool that has assets. The fixes below use pools that have imported assets:
`vending_drop`, `rest_*`, `food_*`, `swim_*`, `pack_open`, `lighter_flick`, `cig_putout`, `sail_*`. `rest_sizzle` and `wfair_sizzle` are loops and
must never be played as one-shots.

## The interactives (lines are from main 1659d118)

How often a player meets each one is a guess from where it stands and what it is for: **daily** means every session, **often** means most
sessions, **sometimes** means a visit now and then, **rare** means a region or a season.

| # | Interactive | Where (code) | Met | Fails the bar on | Rank |
|---|---|---|---|---|---|
| 1 | Vending machine (lobbies, the club) | `VendingMachine.cpp` | daily | 4: no sound at all on buying (`Buy`, :336-384). 3: the goods slide and drop straight onto the tray with no bounce or roll (:428-442). 2: offered while swimming or on a ladder: only the bike is gated (:510), and `Take` then fights the arm's own pose | 1 |
| 2 | Counter trade, T/Y at a staffed counter (shops, kiosks, the market, the stalls, the diner) | `People/CounterTrade.cpp` | daily | 1: T and Y open the shop or sell the catch from the saddle or with a bike led (:230). T and Y have no `PromptAllows` (:261, :297). That is left on purpose: they are not E, and a city counter's E line in front of the same seller can hold the slot the whole time. 4: selling the catch or paying the cook makes no sound (:262-295) | 2 |
| 3 | Counter service (the hello, the handover, the change) | `People/CounterService.cpp` | daily | 4: the change is put on the counter (`ShowChange`, :340) silently, and paying the exact sum makes no sound either. The toast is the only response to the money | 3 |
| 4 | Food in the hand (corn, cheese, buns, the burger) | `Food/LyudFood.cpp`, `Food/LyudHandUse.cpp` | daily | passes (prompt rule, bites shrink it, sounds, Q, the rest saved after every bite). Open: no way to show the hand's line again while another line borrows the slot for long (fine) | - |
| 5 | Table meals with a fork, spoon, chopsticks or cup (restaurant, diner) | `Food/LyudBite.cpp` | often | 6: **no way to stop eating**: seated at a table the meal only ends when the plate is empty, since the restaurant's E is blocked while eating (`LyudRestaurant.cpp` :1976-1980) and nothing reads a key in `ULyudBiteSubsystem::Tick` (:200-310). 1: the meal's line is set once in `BeginMeal` (:85-88): a door or a talk offer that borrows the slot leaves it gone for the rest of the meal, and a language switch leaves the old words | 4 |
| 6 | Cigarettes (the pack, the cigarette, the lighter) | `Smoking/LyudSmoking.cpp` | often | 7: **the cigarette in the hand is lost on save/load** (the known suspect). `OnBeforeSave` only records `bUnlitOut` (:201-209). After a load an unlit one goes back into the pack and a lit one is simply gone, together with its length (:211-226) | 5 |
| 7 | Restaurant «Янтарь»: sit, the menu, order, eat, stand | `Restaurant/LyudRestaurant.cpp` | sometimes | 3: the view snaps to the table on sitting (:1528). 4: ordering and paying makes no sound, only a toast (:1659-1683). Otherwise good (prompt rule, refunds on load) | 6 |
| 8 | Diner «Чайка»: stools and booths, dishes, the coffee urn | `Diner/LyudDiner.cpp` | sometimes | 3: the view snaps onto a stool or into a booth (:1428). 4: paying 8 roubles for the coffee is silent (:1024). 2: the urn is offered with the hands on a led bike's bars (:1109) | 7 |
| 9 | Booth owner (the club, T at his window) | `BoothOwner.cpp` | often (club) | 1: T opens the shop from the saddle or with a bike led (:261). (T is not gated by `PromptAllows`, for the same reason as the counters.) | 8 |
| 10 | Garden bed (dig, sow, water, weed, cover, pick, sell at the scales, rent) | `Garden/LyudGarden.cpp` | sometimes | 4: every action is silent (`Act` :1144-1266, `ActCell` :1269-1362, sowing :1468). 5: the hero does not move at all, only a toast | 9 |
| 11 | Beach hire (the deck chair and the parasol) | `City/LyudBeachHire.cpp` | sometimes (summer) | 3: the set pops into place (:234) and the view snaps into the chair (:256). 4: no sound on setting up | 10 |
| 12 | Spring and fountain to drink from, a bottle to fill, boards to read (the south) | `South/LyudSouthUses.cpp` | sometimes | 4: drinking, filling a bottle and turning a page are silent (`Drink` :207-245, `ShowPage` :249). The bend over the water is there | 11 |
| 13 | Benches and viewers of the south coast | `South/LyudSouthSpot.cpp` | sometimes | 3: the view snaps on sitting and at the viewer (:177, :190) | 12 |
| 14 | Hot spring in the North (wade in, sit, get out) | `North/LyudNorthSpring.cpp` | rare | 4: wading in and out is silent (:314, :343). 3: the view snaps across the water (:323) | 13 |
| 15 | Campfire in the North (light it, put it out) | `North/LyudCampfire.cpp` | rare | 4: lighting and putting out have no sound of their own, only the crackle loop that comes with the flames (`Toggle` :183) | 14 |
| 16 | Kitchen at a stove (Y, the recipes, the pot) | `Kitchen/LyudKitchen.cpp` | rare | 4: tending a step and taking the dish off make no sound (:383-386, :791). The fire's own sound: `pan_sizzle` has no pool, and `steam_hiss` stands in as `banya_ladle`, whose wavs are not imported yet. The only frying sounds, `rest_sizzle` and `wfair_sizzle`, are loops, and the kitchen has no component to attach a loop to. 5: no pot or pan is shown | 15 |
| 17 | Bottles, goods and feed bags as things (shelves, the tray, the hand) | `BottleItem.cpp`, `LyudGoodsItem.cpp`, `BirdFeedItem.cpp` | daily | passes (shared meshes and materials, no tick, no collision). Drinking itself happens in `ULyudInventoryUI::Use` (LyudInventory.cpp, another agent's file) and is silent: noted for its owner | - |
| 18 | Food stalls (the cheese tent, the corn cart) | `Food/LyudStalls.cpp` and CounterTrade | often | trade goes through #2, so its fixes cover them | - |

## The fixes, in rank order (one commit each)

1. **Vending: a coin clink and the machine's clunk on buying.** `rest_coins` as the money goes in and `vending_drop` at the flap.
2. **Vending: the goods drop, bounce and roll onto the tray.** A slide out of the flap, a fall that speeds up, one small bounce, and a bottle
   rolls a little about its long axis as it settles.
3. **Vending: not while swimming or on a ladder.** `IsHandTaken()` replaces the two bike checks (it covers both of them, the water and the rungs).
4. **Counters: T and Y never act from the saddle or with a bike led.** `IsOnBike/IsLeadingBike` clears the line. I tried a
   `PromptAllows` gate on T/Y and took it back, because a city counter's E line can hold the slot in front of the same seller.
5. **Counters: coins on selling the catch and paying for the frying.**
6. **Counter service: coins on the counter.** `rest_coins` where the change is put down, and on the counter's edge for an exact sum.
7. **Booth owner: no trade from the saddle or with a bike led.**
8. **Bite: Q puts the fork, the spoon or the cup down.** In the meal's rest phase Q ends the meal and keeps what is left on the plate. The
   prompt says so in ru/en/ja.
9. **Bite: the meal's line follows the prompt rule.** It is shown again once the slot is free and rewritten after a language switch only while
   it is ours.
10. **Smoking: the cigarette in the hand survives a save and a load.** The save records that a cigarette was out, whether it was lit and how
    much was left. After the load it is back between the fingers with its length (and its ember, lit). If the hand cannot take it, the old
    rule still applies: an unlit one goes back into the pack.
11. **Restaurant: coins on ordering.**
12. **Restaurant: the view eases to the table on sitting down.** It uses a small shared helper, `FLyudLookEase` (`Public/LyudLookEase.h`), that
    turns the control rotation to a target over about 0.45 s with a smooth step and stops at once when it gets there.
13. **Diner: the view eases onto the stool or into the booth.**
14. **Diner: coins for the coffee, and no urn with the hands taken.**
15. **North spring: a splash on wading in and getting out, and the view eases across the water.**
16. **South coast: the view eases onto a bench and to a viewer.**
17. **Beach hire: the set settles onto the sand with a sound, and the view eases into the chair.**
18. **South uses: water sounds on drinking and filling, a page sound on reading.**
19. **Campfire: the lighter on lighting it, a hiss on putting it out.**
20. **Garden: a sound for every action on the bed, and the hero bends down to work it.**
21. **Kitchen: a clink when a step is tended, and a plate (or a hiss) when the dish comes off the fire.**

## Perf

None of the fixes adds per-frame allocations, render-state work or ticking:

- The sounds are one-shots at the moment of an action.
- `FLyudLookEase` is three rotators and a float, run from ticks that already run every frame then (the seats' and spots' own). It stops when done.
- The vending goods' bounce runs in the dispense frames that already moved them.
- The beach set's settle moves one actor for a third of a second in the subsystem's existing tick.
- The garden's bend clears itself in its existing tick.

## Suite results (cloud box, on this branch)

| Suite | Result |
|---|---|
| `python3 tools/check_unity_names.py` | 335 files, 0 duplicated names, 0 shadowed variables |
| `python3 tools/check_localization.py` | 11 problems, the same 11 as main 1659d118 (missing icon pictures for kites, the keeper's whistle and others; none of them touched here) |
| `python3 tools/check_data.py` | 1 problem, the same as main (37 items with no imported icon) |
| `python3 tools/check_console_names.py` | 811 names, 0 duplicated |
| `bash tools/countersim/run.sh` | all ok, counters ok (59 queues, 208 spots) |
| `bash tools/kitchensim/run.sh test` | 388 checks, 0 failed |
| `bash tools/gardensim/run.sh` | all ok |
| `bash tools/beachsim/run.sh` | 1229 checks, 0 failed |
| `bash tools/audiosim/run.sh` | all passed |
| `bash tools/north_sim/run.sh model` | ok |
| `python3 tools/city/silent_sounds_audit.py` | every pool the fixes use has real takes. `steam_hiss` waits for the Winter import |

Nothing was compiled, because the box has no engine or compiler. The C++ copies the patterns of the code around it, and every API used is
already called elsewhere in the module: `PlayEffect`, `SetReachCrouch`, `IsHandTaken`, `GetPromptOwner`, `SetControlRotation`,
`FQuat` composition and `TWeakObjectPtr`.

## Must be seen in the engine

| # | Fix | Where | Press / do | What should happen |
|---|---|---|---|---|
| 1 | Vending sounds | any vending machine (a cable-car station's lobby, the club) | look at it, E | a coin clink as the money goes, then the machine's clunk-and-drop at the flap |
| 2 | Vending drop | same | E, watch the tray | the goods slide out, fall onto the tray, bounce once a centimetre or so and settle. A bottle rolls about 70 degrees about its long axis as it lands, label turning. Then the hand takes it as before. No jitter, no sinking into the tray |
| 3 | Vending, hands taken | a machine, with a bike led up to it (or one by water or a ladder) | stand in front of it leading the bike, in the water, or on the rungs | no "E — buy" line |
| 4 | Counters from a bike | the bakery `city.w1_u07`, the corn cart | ride or lead a bike up to the seller, look at them | no "T — trade" line, T does nothing. Off the bike: the line and T as before |
| 5 | Fish sold, frying paid | the fishmonger (fish in the pocket), the diner's waitress (a fish: Y) | Y | coins heard between him and the seller as the hand goes out |
| 6 | Change on the counter | any staffed counter | T, buy something, close the screen | coins heard where the change is put down. Exact money: coins heard too |
| 7 | Booth owner from a bike | the club's window | come up on a bike | no "T" line |
| 8 | Q at the table | the restaurant (`lyud.Restaurant.Sit`, order) or the diner's counter | LMB on a dish, then Q between bites | the fork or cup goes back, the rest stays on the plate. LMB on it again goes on eating. In the restaurant, E then gets him up. The line reads "· Q — put it down" in ru/en/ja |
| 9 | Meal line | same | eat, then let a talk offer or door line take the slot and go | the meal's line comes back. `lyud.Language en` mid-meal rewrites it in English |
| 10 | Cigarette saved | anywhere: `lyud.Smoke.Give`, take one out (and light it, or not) | `lyud.Save`, then `lyud.Load 0` | after the load the cigarette is between his fingers again, as long as it was. A lit one is still glowing and smoking, and drags work. An unlit one: LMB lights it. The pack still counts one fewer. Log `SMOKE restored after a load` |
| 11 | Restaurant coins | «Янтарь», seated | order on the card | coins heard on the table with the order toast |
| 12 | Restaurant view | «Янтарь» | E by a free chair | the view turns down to the table over about half a second instead of jumping. Space or E gets up without the view being pulled |
| 13 | Diner view | «Чайка» | E at a stool or a booth | same ease to the counter or the table |
| 14 | Diner coffee | the coffee table | E at the urn | coins heard by the tray of mugs. Leading a bike there: no urn line |
| 15 | North spring | `lyud.North.SitSpring 1` (or walk up, E) | wade in, then E | a splash as he wades in, the view turning slowly across the water while he wades. A splash as he gets out |
| 16 | South benches and viewers | the Aton coast's benches and viewers | E | the view eases to the spot's look |
| 17 | Beach hire | `interiors.beach_set` (F7) on the beach | E to set up, E to sit | the set comes down from a hand's height onto the sand in a third of a second, with a cloth flap. Sitting, the view turns to the sea over about 0.6 s |
| 18 | South uses | the spring and the fountain, a board | E (with an empty bottle: fill) | water scooped (a small splash), a pour when filling, paper when a board's page opens or turns |
| 19 | Campfire | the North camp | E by the fire | a strike as it is lit, a hiss as it is put out, before the flames change |
| 20 | Garden | the allotment (F7 action `garden.kit`) | E on cells: dig, water, weed, cover, pick; Y/E at the barrel; sell at the scales | each job is heard (a thud, a pour, a rustle, the fleece's cloth). He bends down for about a second and stands up again. The scales: a clunk and coins |
| 21 | Kitchen | the commune canteen or a hot plate (`lyud.Kitchen.Kit`, `lyud.Kitchen.Cook fried_fish`) | Y when the pot calls, Y when done | a clink when a step is tended, a plate when the dish comes off, a hiss for a burnt one |

Perf to check once: `stat unit` in the restaurant and at a lobby machine, before and after buying and sitting. The frame must stay as on
main: all of the work is one-shots, and the eases only run in ticks that already run every frame.

## Top remaining weaknesses (not fixed here)

- Drinking a bottle from the pocket (`ULyudInventoryUI::Use`, LyudInventory.cpp, another agent's file) has no glug or sip sound.
- The kitchen's fire: frying has no sound (`pan_sizzle` has no pool, and only loops sizzle), boiling waits for the Winter wavs to be
  imported (`steam_hiss` stands in as `banya_ladle`), and no pot or pan is drawn on the stove.
- `Content/Audio/City` has no assets: every `City` pool without an alias is silent (the town's acts too). A batch of real takes, or aliases,
  would wake a lot of the town at once.
- Table meals: the fork's grip at the lips (docs/diner.md "Open") and the residents' cup prop at the soda machines.
- The diner and the restaurant do not ease the body onto the chair: that is `AHeroCharacter::SitOn` (the seats' owner).
- The south coast's drink is a crouch and a toast: no hand to the mouth.
