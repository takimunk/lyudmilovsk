# The first hours, part B: shops, the train, feeding birds (round 10, 2026-12-22/23)

Branch `interact-1222-r10b` from `interact-1222-r9` (7057540b). Code only. There is no engine or compiler in the cloud box, so
nothing here has been built or seen yet. Every API used is already declared on this base and called elsewhere in the module:
`UHeroReachComponent::Touch/TouchToward/SetHold/ClearHold/Take/HoldIsFrom/HoldPalm`, `ULyudHandOff::HeroGives/NpcGives/ShowChange`,
`ANpcBody::ReachTo/ReachToward`, `ULyudSoundscapeSubsystem::PlayEffect/PlaySoundAt/LoadOrStandIn`,
`UInstancedStaticMeshComponent::UpdateInstanceTransform` and `AActor::SetLifeSpan`.

Every sound is an imported one-shot: `rest_coins`, `rest_clink`, `sail_block_click`, `diary_take`, `food_wrap`, `ticket_punch`
(its C++-table stand-in `sail_cleat_snap`) and the drop's own take `S_vending_drop_01`. No new words were added, and no new
keys. Bird feeding is no easier: the pile, its size and the throw's threat are unchanged. Only the moment the food reaches the
birds' world moves, about a second later than before.

## Audit (what a player meets first, ranked)

| # | Piece | Met | Weakest beat on the base (file:line on 7057540b) | Rank |
|---|---|---|---|---|
| 1 | G throws feed (`Birds/CorvidLife.cpp` `ThrowFeed`) | daily for a bird player | **Nothing is seen at all.** The pile exists only in the birds' world: no hand, no seeds, no sound. Birds land on bare ground (:487-530) | 1 |
| 2 | Vending machine (`VendingMachine.cpp`) | daily | The coins and the motor's clunk start in the same frame as E, while the hand hangs at the side. `vending_drop` is a 2.2 s take whose thud lands 0.7 s in (take 01) or 1.9 s in (take 02), and the goods hit the tray at 0.61 s (:384-391). Choosing 1..9 does nothing visible. Walking away mid-dispense sends the hand across the hall | 2 |
| 3 | Change on a counter (`People/LyudHandOff.cpp` `TickCoins`, `People/CounterService.cpp`) | daily | The coins are heard when the shop screen shuts, 1.6 s before any coin is there (CounterService :347). All of them pop up at once, lie for 3.5 s and vanish. The hero never takes them | 3 |
| 4 | Ticket box on a halt (`Railway/LyudTrainPassenger.cpp` `TickBoxes`) | often | E is a jingle and a toast. No hand, no ticket seen (:271-292) | 4 |
| 5 | The conductor's check (same file, `TickConductor`) | often | The hero never shows his ticket. The punch clicks at the hero's feet while the conductor's hands hang down, and only then does the conductor's hand go out (:556-576) | 5 |
| 6 | Feeder pour (`Birds/BirdFeeder.cpp`) | sometimes | E with feed calls `TouchToward`, but the carry hold of the feed bag is already on that hand, so `Touch` refuses. The hand stays at the hip while the seeds go in (:615-625) | 6 |
| 7 | Selling the catch / paying the cook, Y (`People/CounterTrade.cpp`) | sometimes | The money is a jingle halfway between the hero and the seller, with no hand on it (:300-306) | 7 |
| - | F palm offer (`BirdTame.cpp`) | daily | Already the best scene here: the palm comes out, the seeds sit on it, it spills when turned over, the eyes go to the bird. Not changed apart from the throw and the lend | - |
| - | Counter food hand-over (`Food/LyudFood.cpp`) | daily | Good: the giver's hand goes out first and the hand takes the item. It is agent A's file, so it was not touched | - |
| - | Booth owner (`BoothOwner.cpp`) | often (club) | He is not an `ANpcBody`, so he has no hand reach and his trade's hand-over has no giver. Left (see the end) | - |

## Each piece, beat by beat

### 1. G: throwing a handful (`BirdTame.cpp` Toss/UpdateToss, `BirdFeedItem.cpp` Fly/LieScattered, `Birds/CorvidLife.cpp`)

Before: at the G frame the feed left the pocket, the pile went into the sim 3.5 m ahead, and the birds' threat rose. Nothing
else happened.

After (seconds from G):

| t | Hand | Eye | Ear | World |
|---|---|---|---|---|
| 0 | the carry hold is let go; the hand goes down to the right hip, palm up and cupped (Gather, 0.25 s blend). The bag at the hip is no longer drawn | - | the bag's paper (`food_wrap` 0.4) | the threat of the throw (+0.25), as before |
| ~0.12 | the palm is up there: a pinch of seeds appears on it, on the hand bone | the heap on the palm | - | - |
| 0.32 | the swing: forward and up, underarm, the palm opening (Swing, 0.16 s blend) | the hand comes into view low right | - | - |
| 0.44 | the seeds leave the open palm | a loose cloud opening along the arc (the actor's scale, nothing rebuilt per frame) | a soft rustle (`food_wrap` 0.25) | - |
| 0.62 | the hand goes back to carrying the bag | - | - | - |
| 0.99 | - | the grains lie scattered over ~14 cm at the same spot as before (one instance rebuild) | - | **now** the pile goes into the corvids' and the birds' worlds, and the first bird comes to grains that are already on the ground |
| later | - | the grains thin as the pile is eaten (checked twice a second, only ever fewer) and are gone when it is empty or expires | - | at most 6 thrown piles are drawn |

If the palm was already held out with seeds (F), that handful is the one thrown. If the hand is not free (a bird on the palm, a
reach, the bars), the feed goes down at once as before, but now the grains are drawn on the ground too.

### 2. The vending machine (`VendingMachine.cpp`)

Before: 1..9 changed only the prompt. On E, coins and clunk played together, the goods slid out (0.9 s) and then the hand took them.

After:

| t from E | Hand | Eye | Ear |
|---|---|---|---|
| (1..9) | a finger to that button (TouchToward, curl 0.8, 0.4 s; out of reach: no hand) | - | a plastic click (`sail_block_click` 0.25) |
| 0 | the fingers go to the coin slot (classic: the red column at 1.32 m; universal: the right panel at 1.14 m) | - | - |
| 0.30 | at the slot | - | the coins drop in (`rest_coins` 0.35, at the slot) |
| 0.60 | back | - | the motor turns: `S_vending_drop_01`, played as one known take |
| 0.69 | - | the goods slide out of the flap | - |
| 1.30 | - | they hit the tray | **the take's thud (0.70 s into it)** |
| 1.6 | the hand dips into the tray and takes them (as before) | the small bounce and roll (as before) | `diary_take` / the item's own |

If he walked more than UseDistance + 40 cm off before the tray, the tray is cleared instead of the hand flying after the goods.
They are in the pocket since E.

### 3. The change on a counter (`People/LyudHandOff.cpp`, `People/CounterService.cpp`)

Before: shop shut, then coins heard at once. At 1.15 s the server's hand reaches, at 1.6 s 1-3 coins pop up, and at 5.1 s they vanish.

After: shop shut. The bought things are handed over first (unchanged). At 1.15 s the server's hand goes down to the counter and stays
over it while the coins are counted out. From 1.6 s one coin every 0.24 s appears, each with a clink (`rest_clink` 0.25, the
last 0.35). 0.5 s after the last coin, if the hero's hand is free and the coins are within 82 cm of the right shoulder, his palm comes
flat over them (Touch, palm down, fingers away from him). They slide into it over 0.3 s and jingle into the pocket (`rest_coins` 0.35).
Hand not free, or out of reach: they lie for their 3.5 s and go. Paying the exact sum: the coins are heard as before.

### 4. Y at the fishmonger and the cook (`People/CounterTrade.cpp`)

The seller's hand comes out for the catch (1.2 s, as before). The money is now counted onto the counter coin by coin (ShowChange with
a new `After` of 2 s, so the reach for the coins starts as the reach for the fish ends: 1 coin per 10 roubles, up to 3) and swept up
by the hero's hand as in piece 3. At the cook's, the hero's own fingers go to the counter (TouchToward) with the coins heard.

### 5. The ticket box (`Railway/LyudTrainPassenger.cpp` TickBuy)

| t from E | Hand | Eye | Ear |
|---|---|---|---|
| 0 | to the coin slot (BoxSlotLocal, 1.36 m) | - | - |
| 0.30 | at it | - | coins in (`rest_coins` 0.6) |
| 0.70 | back | the card starts out of the mouth, lying flat, top first | the box clacks (`sail_block_click` 0.5) |
| 0.70-1.10 | - | pushed out in three little feeds of the rollers | - |
| 1.10 | the hand takes it from the mouth (Take) | - | a card into the pocket (`diary_take` 0.45) |

The fare and the ticket change hands at E (save-safe). One ticket at a time: E is ignored while a card is coming out. Walked off,
the card waits up to 4 s and goes.

### 6. The conductor's check (same file, TickConductor + `ULyudHandOff::HeroGiveStage`)

Before: "your ticket?", then 2.6 s later the click at the hero's feet, the conductor's hand out, and the punched ticket given into the hero's hand.

After: at "your ticket?" the hero's hand brings his ticket out and holds it out (`HeroGives`, palm up). The conductor's hand comes for
it and it passes into his palm. The verdict waits until then (`HeroGiveStage` >= 3, at most 3.5 s past the question). The punch then
clicks in the conductor's hand, between them at chest height, and 1.5 s later the punched ticket comes back into the hero's hand
(`NpcGives`, as before). Hand busy or no body: the old reach and click.

### 7. The feeder pour (`Birds/BirdFeeder.cpp`, `BirdTame.cpp` LendHand)

E with feed: `UBirdTameSubsystem::LendHand(0.85)` lets the carry hold go in that very frame. The feeder's TouchToward then gets the hand.
The bag stays on the hand bone, goes to the tray in the hand while the seeds rustle in, and the carry comes back after.

## Unexpected player (what was walked through in code)

| Piece × disruption | Result |
|---|---|
| Vending: E twice fast | ok: Paying/Dispensing/Taking states skip the idle branch |
| Vending: walks off mid-pay | fixed in 85a177c4: the tray is cleared, no hand across the hall (the goods were in the pocket) |
| Vending: 1..9 with food or a book in the hand | ok: Touch refuses (a hold is on), only the click |
| Vending: led bike, ladder, water | ok: `IsHandTaken` gate as before |
| Vending: save/load mid-pay | ok: money and item already moved at E; the beats just play on |
| Change: hand full (food equipped, rod) | ok: no sweep; the coins lie 3.5 s and go |
| Change: walks off | ok: out of reach, no touch, the coins go |
| Change: a second purchase before the sweep | ok: `ShowChange` clears the old coins and starts again |
| Change: hand-off queue busy (a quest's give) | ok: the sweep waits for `Gives` to empty, then times out |
| Fish: rod in the hand | ok: the coins are counted down, no sweep |
| Ticket box: E twice | fixed in 0dc14b53: E ignored while a card is coming out |
| Ticket box: walks off / boards the train before taking | ok: the card waits 4 s and goes; the ticket is in the pocket |
| Ticket box: bike led, seated | ok: TickBoxes gate as before |
| Ticket box: food in the hand | ok: no slot touch; the Take runs over the hold and gives it back |
| Conductor: hand busy (eating) | ok: `HeroGives` waits 4 s then drops (stage -1), the verdict goes on with the old reach |
| Conductor: walks down the car mid-pass | ok: hand-off ends past 2×NearCm, the verdict follows |
| Conductor: becomes a bird | ok: EndConductor as before (`bTicketHeldOut` reset) |
| G twice fast | fixed in 367a43f0: no second handful while one is in the air (the feed is not taken) |
| G with a bird eating from the palm | ok: Toss refuses, the feed goes down at once with grains drawn |
| G then Tab/J/M | ok: the throw plays on (0.6 s), nothing waits on input |
| G: the bird life restarts (a load) | ok: ClearThrown with the old world's piles; a throw in the air lands into the new world |
| G: `lyud.Tame 0` mid-throw | ok: Reset → EndToss (the grains in the air go) |
| Feeder: E twice | ok: second LendHand refuses (no carry hold), TouchToward again by the same owner |
| Feeder: out of the arm's reach | ok: the carry comes back after 0.85 s, the bag in the hand at the side meanwhile |

## Checks (cloud box, this branch)

| Suite | Result |
|---|---|
| `python3 tools/check_unity_names.py` | 336 files, 0 duplicated names, 1 shadowed variable: `LeafX` (LyudTrain.cpp/ForestFloor.cpp), not from this branch (two of mine, `Seeds` against the garden's `using namespace`, were renamed) |
| `bash tools/countersim/run.sh` | all ok, counters ok (59 queues, 205 spots), **first-hours beats: 18 checks, 0 failed** (new) |
| `python3 tools/countersim/beats_check.py` with `VendThudIn` set to 0.9 | 1 failed, as it should (the take's loudest moment is 0.70 s) |
| `python3 tools/city/silent_sounds_audit.py --strict` | exit 0. `S_vending_drop_01` is in git |
| `python3 tools/check_localization.py` | 11 problems: the same 11 as the base (missing icon pictures); no words added |
| `python3 tools/check_data.py` | 1 problem: the same as the base (37 items with no icon) |
| `python3 tools/check_console_names.py` | 832 names, 0 duplicated |

New offline check: `tools/countersim/beats_check.py`, called by `tools/countersim/run.sh`. It reads the timing constants of the
five scenes and checks that each beat comes in order and meets the next. The goods land on the thud, and with the wav checked out
it also measures where the take's thud really is. The coins are heard once the fingers are at a slot. Three coins are laid and
swept within their stay. The fish's coin reach starts after the fish reach. The ticket is out before the hand comes, and the card
is not given up before a Take can finish. The conductor never waits for ever. The seeds leave the palm inside the swing, and their
flight is short but visible.

## Must be seen in the engine (top items)

| # | Where | Do | Must happen |
|---|---|---|---|
| 1 | a park with sparrows/pigeons, feed bought (vending slot 5), Tab "take in hand" | G | the hand dips to the hip, swings forward underarm, a small cloud of seeds flies ~3.5 m in an arc and lies as a scatter of grains. Birds come to the grains, which thin as they eat. Check: the grains are on the ground (not floating or sunk), the palm is up at the pinch, no bag drawn on the swinging hand |
| 2 | same, F first (palm out with seeds) | G | that very heap flies off the palm; the hand then carries the bag |
| 3 | a lobby's machine (universal) and the club hall's (classic) | 1..9, then E | a finger on the pressed button with a click; the fingers on the coin slot (right panel at 1.14 m / red column at 1.32 m); coins, then the motor, and **the goods hit the tray exactly on the thud**; the hand dips into the tray. If the slot or button positions are off on either model, fix `CoinSlot()`/`ButtonAt()` |
| 4 | the same, walk off right after E | - | the goods appear on the tray and vanish; no arm flung across the hall; the item is in the pocket |
| 5 | any staffed counter (bakery) | T, buy for more than the exact sum, close | the server's hand goes down; coins appear one by one with a clink each; then the hero's palm comes flat over them and they slide into it with a jingle. Too far from the counter: no hand, the coins go after 3.5 s |
| 6 | the fishmonger, fish in the pocket | Y | the seller's hand out for the fish, then the coins counted onto the counter and swept up |
| 7 | a halt's ticket box | E | the fingers to the slot, coins, a clack, the card fed out of the mouth in three steps, then taken into the pocket |
| 8 | a car of the sea railway, ticket bought (`lyud.Rail.Conductor`) | wait for "your ticket?" | the hero's palm holds the ticket out, the conductor takes it, the punch clicks in his hand, and the punched ticket comes back to the hero's hand. Without a ticket: the old warning or fine |
| 9 | a feeder (`lyud.Feeder.Place`), feed carried at the hip | E | the hand takes the bag to the tray while the seeds go in, then back to the hip |

Perf to check once: `stat unit` while throwing seeds in a park with six piles down, and at a counter while the coins are
swept up. There are no per-frame allocations. Only a few actors move for a fraction of a second: one seed actor in flight, up to
three coins sliding, one ticket. The instances are rebuilt once per landing. The thrown piles are polled twice a second, and only
while any exist.

## Doubts and left for others

- **The touch poses are untested on the body.** The throw's Gather and Swing poses, and the palm-down sweep over the coins, are new
  poses. They may need a few cm or a curl changed once seen. The classic machine's button and slot spots come from
  `blender/props/build_small.py` (UE Y = −blender x), and those of the universal machine from `blender/transport/lobby_props.py`.
- **The bag disappears from the hip during the throw** (0.6 s). A left hand holding it open (SetLeftHold) would be better, but it
  was not tried blind.
- **Tests that call `ThrowFeed` and look for the pile at once** now find it about 1 s later, when a hero hand is free. With no
  hero hand it is immediate, as before.
- **A throw in the air when the game is saved** lands into the loaded world. A thrown pile is never saved anyway.
- **Booth owner (the club)**: he is not an `ANpcBody`, so the trade's hand-over has no giver's hand and his window ledge is not a
  counter point. That needs `ULyudCounterService::RegisterBody` plus a reach of his own (BoothOwner.cpp is in this area, but
  it is a bigger change than a night's polish).
- **The counter's food hand-over** (`Food/LyudFood.cpp`, agent A) is already good. A small "slide across the counter" before the
  Take would be the next step there.
- `vending_drop` take 02 thuds at ~1.9 s, which is why the machine now plays take 01 by path. If the pool is regenerated, re-run
  `beats_check.py` with the wav pulled from LFS.
