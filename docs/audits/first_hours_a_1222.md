# First hours, part A: doors, sitting, food and drink (round 10, 2026-12-22/23)

Branch `interact-1222-r10a` (base `interact-1222-r9`, 7057540b). Area: doors (`Private/Doors/`, `ALyudDoor`, `ASwingDoor`),
sitting (`AHeroCharacter` seat parts, `HandReach::ApplySit`, `ULyudBenchSit`, the diner's and the restaurant's seats), food and
drink (`ULyudBiteSubsystem` table meals, the diner's serving sounds, the pocket drink's glass). Not touched: vending, counters,
shops, the train, birds (agent B); `LyudCityThings.cpp` and interior data (agent C). Nothing here is compiled: written for
Mac clang (-Wshadow, -Woverloaded-virtual, unity build) and checked by reading, `check_unity_names.py` and the offline sim.

## Audit (before this round; line numbers are the base's)

| Interactive | How often met | Weakest beats (bar point, file:line) | Rank |
|---|---|---|---|
| Table meal (diner, restaurant) | every meal, first hour (the diner is near the start) | **4 sound: completely silent** — `ULyudBiteSubsystem::Play` loaded `/Game/Audio/Food/S_<kind>_NN` (scoop, bite_small/big, chew, sip, gulp, clink) that were never made (`LyudBite.cpp:593`); chew played on the same frame as the bite (`:360`); 5 the plate's food shrank when the fork reached the lips, not when it lifted the load (`:365`); a cup's level dropped at once at the rim; 2/6 a cup jumped from the hand back onto the table when the meal ended (`LyudDiner.cpp:252`, restaurant the same) | 1 |
| Diner serving / coffee | every diner visit | 4 silent: `S_diner_plate_01`, `S_clink_01`, `S_diner_pour_01` never made (`LyudDiner.cpp:813`, `:1197`, `:1218`) | 2 |
| Door (ALyudDoor) | dozens of times an hour | 2 the hand reached the handle 0.24 s after the leaf had started (`LyudDoor.cpp:982` after `Toggle`), its palm fixed in the air while the leaf swung away; the lever never turned; 4 the latch click played on the press, before the hand got there (`:211`); a locked door's rattle on the press too; pulled from the swing side, the leaf swung through the hero's body (and through the camera) (`:473`) | 3 |
| Sitting (bench, chair, stool) | many times an hour | 3 turn, slide and lowering on one curve (`HeroCharacter.cpp:769`, `:363`); the hands reached for the knees from the first frame (`HandReach.cpp:528`); 4 the bench creaked on the press of E (`LyudBenchSit.cpp:168`); the diner's and the restaurant's seats were silent (`LyudDiner.cpp:1437`, `LyudRestaurant.cpp:1524`) | 4 |
| Pocket drink | often | best scene already (bottle level, swallows timed); but 5 a glass (tea, kvass, mors, juice) stayed full to the last sip, and every glass was drawn tea-amber (`LyudGoodsItem.cpp:127`, `LyudInventory.cpp:1781` bottle only) | 5 |
| Pocket food (LyudFood) | often | best scene (bites shrink it, chew after, swallow) — the model the table meal now follows; untouched | — |
| ASwingDoor (club) | the club | its hatch sounds are the whole unlatching and swing: kept as they were (`bLatchBeat` off) | — |
| HeroSeat (the computer chair) | once a day | a Level Sequence cutscene: not code-polishable here | — |

## Doors — before and after

Before (E on a shut door, standing on the push side):
- frame 0: `Toggle`: the leaf starts at once, the latch click (sail_cleat_snap) plays now; `TouchToward` sends the hand to where the handle is *now*.
- 0–0.24 s: the hand blends in toward a point in the air the leaf has already left; the lever never moves.
- 0.5 s: the touch ends, the hand drops back. The leaf settles open, silent.
- Pull side: the leaf swung through his capsule and the camera.

After (`Private/Doors/DoorFeelModel.h`, played by `ALyudDoorBase::TickLever/TickHand/Tick`):
- frame 0: E. The hand goes overhand onto the lever (`GetLeverGrip`: the lever bar's middle as it is turned now, the palm on
  it from above, fingers over it toward the leaf, curl 0.62); out of reach or behind him: the old `TouchToward`; hand busy: none.
- 0.07–0.26 s: the lever turns down 36° (the handle set turned about its spindle by a relative transform — no instance
  touched); the palm goes down with it. The leaf stays shut and still blocks.
- 0.26 s: the latch click lands; the leaf starts (the eased swing as before).
- 0.26–0.62 s: the palm rides the handle into the swing (pushed away, or pulled toward him) and lets go when it leaves his
  reach or at 0.62 s; the lever is held down to 0.42 s and springs back by 0.62 s.
- Pulled toward him with him in its way: the leaf stops 2° short of his body (`LeafContactDeg`/`OpenCap`), he steps back
  with the pull (0.6 of a walk) while his hand is on it, and the leaf goes on as soon as he is out of the way. A body the
  leaf has already passed, or one that walks into it, does not hold it (it passes, as before).
- Locked: the lever goes 45% down and stops; the rattle lands on that stop (0.17 s); back up by 0.42 s.
- Shut: the hand pushes or pulls at once; the leaf meets the frame with the knock and the latch catching under it.
- NPCs get the same latch beat (no hand). The club's ASwingDoor keeps its whole-swing hatch sounds (`bLatchBeat = false`).
- The handle's back plate became a small square boss round the spindle (it turns with the lever, under the hand).

## Sitting — before and after

Before: E → the body turned, slid onto the seat and went down on one smoothstep over 0.45–0.55 s; the hands went to the
thighs from the first frame; a bench creaked on the press; a diner stool, a booth, a restaurant chair were silent.

After (`Private/SitFeelModel.h`): the turn leads (done at 0.25 s); the step back follows (from 0.05 s, done at 0.45 s); the
hips start down at 0.15 s, once the turn is three quarters done; the hands come onto the thighs over the last of the way
down (about 0.37–0.62 s); the hips land at about 0.6 s, and then the bench's slats creak, a stool or a restaurant chair
knocks, a booth's vinyl cushion gives a softer one. Seated by 0.7 s. Standing up unchanged.

## Table meals — before and after

Before (a forkful at the diner): Down 0.45 s → Scoop (no sound) → the load appears on the fork → Up 0.5 s → at the lips the
plate's food shrinks, the bite and the chew "play" together — nothing is heard, the assets do not exist → Back. A cup: at
the rim the level drops at once, a "sip" that is never heard. Q or the last sip: the cup jumps onto the table.

After (`Private/Food/BiteBeatsModel.h`):
- the tines go into the food: a soft `rest_clink` on the plate (0.14);
- the load leaves the plate: the plate's food goes down now (the caller's OnBite);
- the fork on its way up: the jaw holds the chew it was about to give (`Expect`);
- at the lips: the bite (`food_bite_soft`, fingers `food_bite_chewy`);
- 0.34 s later the first chew (`food_chew`), more every 1.1 s for as long as the mouthful wants (22 s for a whole dish:
  a small bite two chews, a big one four), then `food_swallow` 0.5 s after the last; the jaw ends after the meal too;
- a cup: nothing at the rim; the level goes down while it is tipped; the swallow at 80% of the tip (a gulp: two);
- Q or the last of it: the cup (a held dish) is carried back down to where it stood (0.5 s), the saucer's clink, then the
  meal ends; the fork is laid down with its clink.
- The diner's plate set down, mug under the tap and pour: `rest_plate`, `rest_clink`, `rest_pour` (all imported one-shots).

## Pocket drink — before and after

Before: a bottle's level went down as he drank (the best scene); a glass from the pocket stayed full and tea-coloured.
After: a glass's drink is the item's own tint and goes down from the top in its holder as he drinks (`ALyudGoodsItem::SetLevel`
from the same OnLevel); a lidded cup or a pack shows nothing, as before. Note for agent B: the Glass look's colour is now the
item's tint on shelves too (it was always amber).

## The unexpected player

| Interactive × disruption | Result |
|---|---|
| Door × E twice before the click | ok: shut again, no click, the lever goes back up from where it was (a013587f) |
| Door × E twice mid-swing | ok: reverses as before; the hand re-takes the handle |
| Door × walk off during the latch | ok: the door opens anyway (it was asked); the hand lets go when the handle leaves his reach |
| Door × Tab / J / Esc / M mid-latch | ok: the diary or a screen takes the override (Book priority): Touch refuses, the hand lets go; the door finishes |
| Door × busy hand (food, bottle, rod, camera) | ok: Touch refuses (a hold or another override): the door works, no hand |
| Door × seated / on a bike / leading a bike / ladder | ok: no door in view (HeroFreeForDoor), unchanged |
| Door × save/load mid-latch or mid-pull | ok: lever, latch, rattle and hand reset in OnGameLoaded; the door loads at rest open or shut |
| Door × pull with a wall behind him | ok: the step back is blocked by the wall; the leaf waits at his body until he moves |
| Door × NPC opens it while the hero stands in its arc | left: the leaf stops at the hero and the NPC waits for it to be passable until he moves (before, it swung through him); see Doubts |
| Door × as a bird | ok: no hand (the pawn is not the hero); the standing hero still holds the leaf, as he held a closing one |
| Door × gamepad | ok: E's path unchanged (UsePressed) |
| Table meal × walk off between scoop and lips | ok: OnEnd(Left) gives the plate back its food (it went down at the scoop) |
| Table meal × walk off during the put-down | ok: the meal ends at once, the caller puts the cup back at Rest |
| Table meal × Q twice / LMB during put-down | ok: ignored while it is carried down |
| Table meal × lyud.Bite.Stop / stand up (EndMeal) | ok: ends at once, as the scripted tests expect |
| Table meal × last mouthful chewing, then a bird | ok: the jaw stops with the hero gone (d29ac303) |
| Sit × Space before the hips land | ok: StandUp; the bench / chair knock is dropped |
| Sit × from one seat onto another | ok: the hips stay down meanwhile (SitAlpha kept), no second lowering |
| Sit × load seated | ok: a far seat is taken at once (glide 1): the hips go down at once |
| Pocket glass × Tab / Esc mid-sip | ok: as before (CutShort); the level stays where it was |

## Checks

- `bash tools/firsthourssim/run.sh` (new): 243 checks, 0 failed — the door's ease and its inverse, the lever (down at the
  click, held, back), the latch after the hand's blend, the locked try's stop, the leaf meeting a body (push side never,
  pull side part way, stopped short, opens after the step back, never swings back, a body that walked in does not hold it);
  the jaw (chew after the bite, never within 0.2 s of one while eating on, the swallow after the last chew, big bites chew
  longer, a sip's one and a gulp's two swallows while tipped, a sip while chewing); sitting (turn before the hips, hands
  after, the creak as the hips land, seated within 0.85 s). `run.sh trace` prints the beats frame by frame.
- `python3 tools/check_unity_names.py`: 0 duplicated, 1 shadowed (pre-existing, LyudTrain/ForestFloor, same on the base).
- `python3 tools/city/silent_sounds_audit.py --strict`: exit 0; literal /Game/Audio paths 56 → 53 (the three diner ones gone).
- `python3 tools/check_localization.py`: 11 problems, the same as the base (missing icons). No words were added.
- `python3 tools/check_data.py`: 1 problem, the same as the base.

## Must be seen in the engine (top items)

1. **A flat's door, push side** (any ALyudDoor: the station, the sailing site; `lyud.Door.List`): face it 1.5 m off, E.
   The right hand lands on the lever from above, the lever goes down under it, the click, then the leaf swings away with
   the hand on it a moment. Check the lever turns *down* (not up) on both faces and both hinges, and the palm sits on the bar.
2. **The same door from the swing side, close (60 cm)**: E. The leaf comes toward him and stops short of his body, he steps
   back with it, then it opens fully. The camera must not go through the leaf.
3. **A locked door** (`lyud.Door.Lock <name> 1`): E — the lever half down, the rattle on its stop, back up.
4. **The diner**: sit at the counter (a stool knocks as he lands), order, eat with LMB clicks and a hold: the clink as the
   fork goes in, the plate's food going down as the fork lifts, the bite at the lips, the chews after, the swallow. Tea:
   the level going down while tipped, the swallow then; Q: the glass carried back down to its place with the clink.
5. **A bench in the park**: E — he turns, steps back, lowers, the hands settle on the thighs as he lands, the slats creak then.
6. **A glass of tea or kvass from the pocket** (Tab, use): the drink's colour, its level going down as he drinks.
7. **The handle's new boss** (a square 5.5 cm plate round the spindle, was a tall plate): looks right on the leaf; a door with
   its own LeafMesh still gets the cube handle, as before.

## Doubts

- The pull: the leaf now waits at the hero's body. An NPC wanting through a door the hero blocks waits until he moves
  (`RequestPassage` keeps asking); if residents' walking code gives up after a while it was never tested with this.
- The step back with the pull is `AddMovementInput` along the door's normal (0.6 for up to ~0.4 s): mild, but it is the
  door moving the player; with W held toward the door the two cancel and the leaf simply waits.
- The lever's sign (down, not up) is derived, not seen: `FQuat(X, -YSign·angle)` with the lever pointing toward the hinge.
- Doors placed in a level and saved before this keep their old handle instances (the tall plate) until re-saved; it turns
  with the lever there. Doors spawned at run time (stations, the sailing site) get the boss.
- The latch adds 0.26 s before a door opens (for everyone). The engine door test waits 2.5 s, so it still passes.
- `FLyudMeal::OnBite` is now called more often (at the scoop, at the lips, every frame of a sip): the diner's and the
  restaurant's SetLeft are cheap (a scale; the restaurant's stage mesh only when the stage changes).
- The city's own doors (`LyudCityThings.cpp` "door" things, agent C's) are not ALyudDoor and keep their own beat.
