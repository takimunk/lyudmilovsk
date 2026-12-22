# Everyday interactives, round 2: the kitchen, drinking and eating, the fair, the ship, the lab, Europa (2026-12-22)

Branch `interact-1222-shops2`, stacked on `interact-1222-shops` (round 1, `docs/audits/interactives_shops_1222.md`). Code only:
no engine or compiler in the cloud box, nothing here has been built or seen yet. No asset was added: every mesh and sound used
is one the game already loads (the restaurant's and the diner's meshes, imported non-loop pools). `interact-1222-core`
(`UHeroReachComponent::Touch/TouchToward`) is not in this stack, so the hands use `SetOverrideHold` / `SetLeftHold` with an
owner and a priority, cleared by that owner, as the bite and the food already do.

The bar is the shared brief's (prompt rule, hand, ease, sound, response, exit, save, words).

## Audit (lines are from the base of this branch, 129b9e8a)

| # | Interactive | Where | Met | Fails the bar on | Rank |
|---|---|---|---|---|---|
| 1 | Kitchen at a stove (Y, the pot on the fire) | `Kitchen/LyudKitchen.cpp` | rare | 5: no pot or pan is drawn ("nothing is drawn", header). 4: the fire's sound is `pan_sizzle` (no pool) or `steam_hiss` (stand-in not imported), and the pot's call is `steam_hiss` (:739-742): silent. 2: tending a step moves nothing of him (:383-391). 7: **the live pot is not emptied before a load**: a game loaded while cooking kept cooking a dish whose things the load had put back (a free dish, or the things back twice from a save made mid-cooking) (`OnWorldBeginPlay` :123-171 has no `OnBeforeLoad`). 1: Y from the saddle (:370). 6: the recipes' page ignores Tab (:571) | 1 |
| 2 | Spring and fountain to drink from (the south) | `South/LyudSouthUses.cpp` | sometimes | 2: a crouch and a toast, no hand to the mouth (`Drink` :207-252); filling a bottle holds nothing. 6: the boards' page ignores Tab (:345) | 2 |
| 3 | Table meals with a fork or a spoon | `Food/LyudBite.cpp` | often | 2: at the lips the fist stays over the handle, the knuckles to the mouth (`PoseHand` :436-444, docs/diner.md "Open") | 3 |
| 4 | Funfair rides (chain swing, boats; the old carousel and wheel) | `City/LyudFunfair.cpp` | sometimes (weekends) | 4: paying, the refund, sitting down and getting off are silent (`Board` :1286-1385, `EndGo` :1387). 2: aboard, the hands do nothing (no hold on the chains or rails; the boat pumps with W/S and the arms hang). 1: `Board` takes no bike check (the city act's E is the only gate). Passes: boarding by `SitOn` (the seats' owner eases), save mid-ride (`HeroAshore`, `HeroFareOwed`, `DropHeroGoForLoad`), exit (Space while it stands) | 4 |
| 5 | Festival lanterns and the wish (sky and floating lanterns, Tanabata) | `Festival/LyudFestival.cpp` | rare | 4: paying and letting the lantern go, tying the wish, are silent (:1716-1745). 2: no hand (`TickHero`). Passes: prompt rule, gates | 5 |
| 6 | Ship poker table | `Cruise/LyudShipPoker.cpp` | rare (cruise) | 4: the whole game is silent: no card, no chip, no buy-in (no `PlayEffect` in the file). Passes: Esc/Tab, save at the table (`BeforeSave`), words | 6 |
| 7 | Aton lab terminal | `AtonLab.cpp` | rare | 7: **a save loaded from the game menu over a terminal in use left the view on the screen and the OS holding the input** (`OnGameLoaded_Implementation` :476). 4: sitting down and getting up are silent (`Use` :289, `OnLeft` :311). Exit is the OS's «Встать», Esc opens the game menu as at the club computer (kept) | 7 |
| 8 | Europa hatches and the airlock console | `Europa/LyudEuropa.cpp` | rare | 1: **E acts without `PromptAllows(this)`** and with a door in view (:1338). 2: opening a lid or pressing the button moves no hand (`Use` :1444-1517). Passes: sounds (hatch, beep), climbs | 8 |
| 9 | Garden bed | `Garden/LyudGarden.cpp` | sometimes | 2: the bend of round 1 is the body only, no hand to the soil (`Work` :1543) | 9 |
| 10 | Campfire in the North | `North/LyudCampfire.cpp` | rare | 2: lighting and putting out move nothing of him (`Toggle` :183) | 10 |
| 11 | Benches and coin viewers of the south coast | `South/LyudSouthSpot.cpp` | sometimes | 4: sitting and the viewer are silent (`Use` :158-198). 2: no hands on the viewer | 11 |
| 12 | Lighthouse stair and keeper's log | `South/LyudLighthouse.cpp` | sometimes | 4: the stair's fade and the log's pages are silent (`Go` :528, `Arrive` :561, `ShowPage` :762). 6: the log's page ignores Tab (:831) | 12 |
| 13 | Fair stalls (hoopla, tin cans, food) | city things' games (`x_wfair.json`), `Food/LyudStalls.cpp` through the counters | sometimes | the games are `ULyudCityThings`' (not this pass's files); the stalls' trade is the counters' (round 1) | - |

## Fixes (one commit each, in rank order)

1. **Kitchen: the pan, the pot or the bowl on the stove, the fire heard, the hand at it when a step is tended.** The dish's vessel
   (the restaurant's `SM_RT_FryPan` / `SM_RT_StockPot`, the diner's `SM_Diner_Bowl` for a cold dish) is spawned onto the stove's
   top, found by a short trace under the stove's point (a flat face from 70 cm over to 30 cm under it; none found or the mesh not
   imported: nothing is shown). It settles onto the ring with a plate's knock, is jostled when a step is tended, and goes when
   the dish comes off. The fire is heard through imported non-loop stand-ins: `cig_drag` (a soft crackle of burning paper, 2.5 s)
   for the pan, `swim_bubbles` (a muffled stream of bubbles, 2 s) for the pot; the pot's call is `cig_putout`'s hiss (a knock,
   `rest_clink`, for a cold dish). Y on a step eases the view to the vessel (`FLyudLookEase`, 0.3 s) and the fist goes to it and
   stirs in a small circle for 0.9 s (an override hold, `Offer`, only with the hand free and within 1.4 m). The live pot is
   emptied before a load (`OnBeforeLoad`). Y does nothing from a bike.
2. **South uses: both hands cupped down into the water and up to the mouth, the fist round the bottle while it fills.** 2.2 s:
   down into the trough side by side, palms up (0-35 %), up to the mouth as he straightens a little (to 55 %), a swallow
   (`food_swallow`) there, then let go. Filling holds the right fist round an upright bottle-sized capsule under the spout.
3. **Bite: the wrist turns at the lips.** Over the plate the fist stays over the handle; on the way up the palm turns up to the
   face, the fingers curl under the handle and the thumb lies along it toward the tines (blended by the phase, in on Up, out on
   Back).
4. **Funfair: no ride boarded from the saddle or with a bicycle led.**
5. **Funfair: the fare heard, the seat's creak on and off, the hands on the chains, the rails or the bar while riding.** A ticket
   is torn paper (`rest_menu`), the old rides' fare coins (`rest_coins`), heard again for a refund; `wfair_creak` as he sits and
   as he gets off. Aboard, both hands hold on, placed from the seat every frame (override `Grip` and left hold): round the
   chains at his sides, on the boat's rails (forward and back with the W/S pump), on the old rides' bar.
6. **Festival: the lantern's fare and wick heard and the hands let it go; the wish's paper tied on with the hand up.**
7. **Ship poker: the cards and the stakes heard at the table.** Cards dealt or drawn: paper. Ante, bets, calls, raises: coins in
   roubles, the matches' light cardboard click (`pack_open`) in matches; a pot raked louder. Once a batch of moves. The buy-in and
   the cash-in are coins.
8. **Aton lab: the terminal heard as he sits down and gets up, and a load gives the view and the keys back.**
9. **Europa: E at the hatches only while their line is the one showing, and not with a door in view.**
10. **Europa: the hand goes to the handwheel or the console's button when E works it** (1.1 s, the wrist turning a little; not
    during a climb).
11. **Pages: the kitchen's recipes, the south coast's boards and the lighthouse's log close on Tab too.**
12. **Garden: the hand goes down into the soil while he is bent over the bed.**
13. **Campfire: he crouches to the logs and his hand goes out over them as he lights it or puts it out.**
14. **South coast: the bench creaks as he sits, the viewer takes its coin and clicks open, and his hands hold its eyepieces.**
15. **Lighthouse: the tower's door as he goes up or down, the iron stair's step on arriving, the log's pages turned.**
16. Review: the south coast's hand locals renamed (`Reach` is a field of both spots: -Wshadow).

## Perf

- One static mesh actor while a dish cooks (no collision, out of distance-field and dynamic indirect lighting), destroyed when it
  comes off. Its settle (0.3 s) and jostle (0.9 s) move it only while they run; nothing per frame otherwise.
- The holds are a few vector sums a frame while they last (a drink, a step tended, a lantern, a hatch, a bend), and every frame
  of a ride the hero is on (the fair's actor already ticks every frame then). No allocation: `FHeroHoldPose`'s shape is a fixed
  capsule.
- Sounds are one-shots at the moment of an action; the poker's are once per batch of moves, not per seat.
- No new tick: everything runs in ticks that already run then (the kitchen, the spots, the fair aboard, the festival, Europa,
  the garden, the campfire when near).

## Suite results (cloud box, on this branch)

| Suite | Result |
|---|---|
| `python3 tools/check_unity_names.py` | 335 files, 0 duplicated names, 0 shadowed variables |
| `python3 tools/check_localization.py` | 11 problems, the same 11 as round 1 (missing icon pictures; none touched) |
| `python3 tools/check_data.py` | 1 problem, the same as main (37 items with no imported icon) |
| `python3 tools/check_console_names.py` | 811 names, 0 duplicated |
| `python3 tools/city/silent_sounds_audit.py --strict` | exit 0 (every pool used here is imported and of the right kind) |
| `bash tools/countersim/run.sh` | all ok (59 queues, 208 spots) |
| `bash tools/kitchensim/run.sh test` | 388 checks, 0 failed |
| `bash tools/funfairsim/run.sh` | all ok |
| `bash tools/festivalsim/run.sh` | all ok (30 checks) |
| `bash tools/gardensim/run.sh` | all ok |
| `bash tools/lighthousesim/run.sh` | 46 checks, 0 failed |
| `bash tools/pokersim/run.sh` | 2859639 checks, 0 failed |
| `bash tools/atonsim/run.sh` | 1 terminal, 0 problems |

## Must be seen in the engine

- **Kitchen** (`lyud.Kitchen.Kit`, then a canteen's stove or the town hall's kitchen, Y, 2 for fried potatoes, then 1 for ukha):
  a frying pan (then a stock pot) appears on the stove's top, not floating, not in the floor, settling 6 cm; the handle points
  toward him a little to his right (if it points away, the mesh's +X is the other way: turn `VesselYaw` by 180). A soft crackle
  (pan) or bubbles (pot) every 3.5 s; a hiss when a step opens. Y on the step: the view dips to the pan, the right fist goes to
  it and circles for under a second, the pan wobbles. Y off: the pan is gone. A salad shows the diner's bowl. Save while cooking,
  cook something else, load: the pot is empty and the first dish's things are back once. With no restaurant meshes imported
  nothing shows and nothing breaks.
- **South spring** (`lyud.South.Use` at the spring, then the fountain): both hands go down into the trough, come up cupped to
  the mouth, a swallow, then down. Check the palms face up and the hands do not cross. With an empty bottle: the right fist
  closes round nothing bottle-sized under the spout for the fill.
- **Fork at the lips** (the diner, blini or eggs; the restaurant): at the mouth the palm turns up to the face with the thumb
  along the fork toward the tines; over the plate it is the old over-the-handle grip. Look for a wrist flip that is too fast or a
  hand that goes through the face; spoon dishes too.
- **Funfair** (`wfair.open`, `wfair.ticket`, at the chain swing's and the boats' gates): a paper sound as the ticket goes, a creak
  as he sits; both hands round the chains at his sides while it swings (they should stay on the chains when he looks around; the
  arm gives up where it cannot reach), on the boat's rails pulling with W/S. Space before the go: the paper again (ticket back).
  The end of the go: a creak, the hands free. The old carousel and wheel: coins, hands on the bar in front. From a bike: no ride.
- **Lanterns** (`lyud.Festival.Go` to a lantern night, on the beach): coins and a lighter's strike, the open hand up (down to the
  water for a floating one). The Tanabata bamboo: paper, the hand up.
- **Ship poker** (the cruise, the saloon's table): paper at each deal and draw, coins (or a light click in matches) for stakes,
  louder for a pot; never a pile-up of sounds.
- **Aton lab** (`lyud.Aton.Use`): a double beep as the screen takes the keys, a soft one on «Встать». Save at the terminal from
  the game menu, load: back in the hero's view with mouse look, the cursor hidden.
- **Europa** (`lyud.Europa.GoHatch`, `GoRoom`): E on the sea hatch: the fist goes to the wheel; at the console: to the button.
  With a talk offer or another line up, E there does not open the hatch.
- **Garden**: dig, weed, pick: he bends and the hand goes down in front of him to the soil and works there.
- **Campfire** (the North camp): E: he crouches and the hand goes out over the logs for a second.
- **South coast**: a bench creaks as he sits; a coin viewer: coin and click, both hands on the eyepieces while he looks, free on
  leaving.
- **Lighthouse**: going up or down: a door as it darkens, a step on iron as it lightens; the log: paper on each page; Tab closes it.
- **Tab** closes the kitchen's recipes, the boards and the log.

## Remaining weaknesses

- The fire's sounds are stand-ins (a cigarette's crackle for frying, underwater bubbles for the pot). A real `pan_sizzle` one-shot
  and the Winter group's import (`steam_hiss` -> `banya_ladle`) would retire them: swap `CookFirePool` and the call's pool then.
- The vessel's handle direction depends on the restaurant mesh's +X (not checked in Blender here); no food is shown in the pan.
- The hands are poses, not contacts: `Touch/TouchToward` (interact-1222-core) would make the stir, the hatch wheel and the campfire
  hands touch exactly; worth switching once core is merged.
- The funfair's grips are guesses of the chains' and rails' heights in the seat frame (no measures from `funfair.json`); if the
  hands float, read the chair's chain anchors from the kit.
- The lab terminal leaves only by «Встать»; Esc there is the game menu (as at the club's computer), Tab does nothing (the OS has the
  keys): an input preprocessor could make Tab stand up.
- Not ours and still open: the residents' cup prop at the soda machines, the sit-down glide onto the diner's and the restaurant's
  seats (`AHeroCharacter::SitOn`), the bottle's drink from the pocket (`ULyudInventoryUI::Use`), the fair's stall games (city things).
