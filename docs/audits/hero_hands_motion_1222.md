# The hero's hands and small bodily responses (branch `interact-1222-body`)

Branch `interact-1222-body` from `interact-1222-feelbase` (Mac `integrate-1222` + interactives rounds 3-4). The goal: the
first-person hands and the body's small answers to the world feel alive, calm and with weight. The bar is in
/home/user/wt/BRIEF.md. Two other agents work alongside: the grips and fingers (`HandReach.cpp`, `HeroReachComponent`,
`Private/Hand/`) and the camera's feel (`HeroCharacter.cpp/.h`). This branch owns `HeroAnimInstance`, `HeroShadowMesh`, the
take-out / put-away part of `LyudInventory.cpp`, and the new `HeroBodyFeel`. Residents' bodies and clips (PR 133) are not
touched. Nothing here was compiled: there is no engine in this box.

## Audit (at the start of this branch, file:line on `ffe9e751`)

| Rank | Interactive / response | How often met | Failing bar points | Status |
|---|---|---|---|---|
| 1 | Drinking from the pocket (Tab > a bottle > Use) | daily, every bottle | 3/5: the bottle pops into being in mid-air, 38 cm in front of the eyes (`LyudInventory.cpp:1721`, the reach's `CarryPos`), and the hand then reaches out to it. Nothing comes out of a pocket | fixed |
| 2 | Taking a hand item out / putting it away (feed bag, kite reel, the bird call, an offer to a person) | daily, many times | 3: the hold blends in a straight line from the hanging hand to the hold (`HandReach.cpp:607`, a lerp by SmoothStep), through the edge of the oversized overshirt on the way up and down | fixed: a short arc out and forward |
| 3 | Swapping one hand item for another (Diary or Dev panel: bag > reel) | weekly | 3: the hand slides straight across from one pose to the next in 0.3 s (`HeroReachComponent.cpp:805`, the switch blend), never down to the pocket and back | fixed: down, then up |
| 4 | Walking with a thing held out (feed bag, reel, an offer) | daily | 5: the hand floats at one height. Only the eyes' bob reaches it, smoothed (`HeroReachComponent.cpp:840`). It does not come down when walking or swing with the steps | fixed |
| 5 | Hands at rest | always | 5: the arms are the clips' alone. The shoulders do not breathe (residents' do, `People/LyudBodyAnim.cpp:672`), and a quick turn moves the hanging hands rigidly with the body (`HeroAnimInstance.cpp:218`, no lag) | fixed: the shoulders breathe, the free arms lag behind a turn on a spring |
| 6 | Breath in the cold | every winter day outdoors | 5: nothing, though the weather has the air's temperature (`Weather/LyudWeather.h:91`, `TempC`). The cigarettes' smoke pool already has a breath (`Smoking/SmokingKit.cpp:383`) | fixed: the same pool, its own breath |
| 7 | A railing beside him (promenade, pier, the club's stair) | daily | 5: the hand never touches it. The railings are known: 345 2 m runs in `Content/City/public_spaces.json` (`railing`, `railing_post`), instanced with collision by `ALyudPublicSpaces` | fixed: the near hand rests on the rail and slides along it |
| 8 | Staring into the sun | sunny days | 5: the glare squints and blinks (`Sky/LyudSunGlare.h:21`), but no hand comes up | fixed: the left hand shades the eyes |
| 9 | Out of the sea into cold air or wind | in season | 5: nothing. Swimming is a state (`Sea/LyudSwim.h:94`), and the weather has air and wind. No "wet" or "cold" state exists | fixed: a short shiver, derived from those (no new saved state) |
| 10 | Standing at a lit fire (the North's campfire, a beach bonfire) | evenings | 5: the hands hang. `ALyudCampfire::IsLit` and `ALyudBonfire` exist (the guitar uses them, `Music/LyudInstruments.cpp:985`) | fixed: both palms to the fire |
| 11 | Hands visible in first person | always | no failure. The view is the body's own eyes (`HeroCharacter.cpp:825`). Looking ahead, hanging hands are out of sight as in life; they show looking down, or as soon as they hold, touch or reach (all of the above) | left as is, on purpose |
| 12 | The shadow's copy (`HeroShadowMesh.cpp`) | always | no failure: it copies the body's final pose every frame (`HeroShadowMesh.cpp:52`), so everything here is in the shadow too, and it is hidden with the body | no change |
| 13 | Relaxed fingers at rest | always | the idle and walk clips already carry loose, slightly curled fingers. The finger data belongs to the grip agent (`Private/Hand/`) | left |

## Fixes (one commit each, in order)

1. **Hands: a pocket drink comes out of the pocket** (`bf4dfd1f`, `LyudInventory.cpp` `ULyudInventoryUI::Use`). The bottle used to be made 38 cm in front of the eyes, in mid-air, and the hand went out to it. Now it is made at the right hip (16 cm ahead, 34 cm right, 46 cm under the eyes): just ahead of the overshirt's side, below the view. This is where the reach's `Stow` takes things back in (its `PocketWay`). The reach's own steps then take it there (fingers close), up to the lips, and back into the pocket. Nothing in the reach component changed.
2. **Hands: arcs, the held hand's walk and breath, the swap dip; the shoulders' breath and the arms' lag** (`32c23699`, `HeroAnimInstance.cpp/.h`). All of it is game-thread work in `FHeroAnimProxy::PreUpdate`. There are no new per-frame allocations: the shape moved with the palm is an inline array.
   - *Arc*: while an ordinary hold, an override or a touch blends in or out (`PostureWeight` 0, `0 < Weight < 1`), the palm's target gets `4 (1 - E) A`, with `A` = 6 cm out to the right and 5 cm forward. `ApplyArm` blends by `E = SmoothStep(W)`, so the hand's path bulges by `4 E (1 - E) A`: the full `A` halfway and nothing at either end. The hand comes round the overshirt instead of through its edge, going up and going down. Reaches (`Take`, `Drink`, `Eat`, `PostureWeight` 1) keep their own keyed paths.
   - *Walking with a thing held* (ordinary hold only: overrides place their props in the look's frame and must stay exact):
     - The hand comes down 2.5 cm as the walk builds up (a 0.3 s spring).
     - It dips 1.2 cm at each step and sways 0.8 cm side to side over a stride. The step's phase runs on the distance over the blended walk/jog stride, so it keeps the feet's rhythm. The camera agent's step phase was not exposed in `HeroCharacter.h` at branch time.
     - Standing, it rises and falls 0.45 cm with the breath.
   - *Swap dip*: `ULyudInventory::Equip` now counts a straight swap of one hand item for another (`HandSwaps()`, not saved). For 0.6 s after a swap the palm goes down 22 cm (and a little in and back) on a sine and comes back up. This lies over the reach's own 0.3 s switch blend, so the hand goes down toward the pocket and back up instead of sliding across.
   - *Shoulders*: the clavicles rise with the breath, the way the residents' do (±0.8 degrees, deeper out of breath). Only the clavicles move, so the head, the eyes and the camera keep still.
   - *Turn lag*: the body's yaw rate drives a critically damped spring (`LyudMotion::Damp`, 0.16 s). A 330 deg/s turn leaves the free hanging arms about 6 degrees behind; they catch up without a bounce. Not while seated, swimming, or with the bars, rungs, table or seat taking the arms.
3. **Body: `UHeroBodyFeelSubsystem`** (`651e14b4`, new `HeroBodyFeel.h/.cpp`, a town tickable world subsystem). It feeds `UHeroAnimInstance::Feel` every frame:
   - the breath's clock: 4.2 s at rest, down to 2 s after a run, in quicker than out (the residents' model);
   - whether the right hand is in an ordinary hold;
   - the swap's age;
   - `lyud.Camera.Motion`.

   The setting is read by name through `IConsoleManager`: it scales every sway here, and the arcs and the dip are not scaled. The camera agent's `LyudMotion::CameraMotion()` (1 full, 0.5 reduced, 0 off) is not on this branch yet; once merged the same cvar is found. `lyud.Hero.Feel 0` turns everything here off.
4. **Body: the breath in the cold** (`0b89db92`). Under 7 C, it shows fully at -6 C. It only shows under the open sky (`ALyudSky::IsPlayerOutdoors`, read once a second with the weather's `TempC` and wind) and not in the water. At the start of every breath out, 3-7 faint puffs leave the mouth, slightly down from the look and carried along with his walk. They use the cigarettes' smoke pool, `ALyudSmokeFx`: one of its own, made at the first cold breath, a fixed instanced pool that stops ticking when empty, with the existing `M_Smoke`. No new asset. `lyud.Hero.Feel.AirC -10` forces the cold.
5. **Body: the shiver after a cold swim** (`1dbb7d18`). No wet or cold state exists, so it is derived and not saved:
   - Wet is 1 while swimming. It dries in about 2 minutes outdoors, three times faster indoors or at a fire, and twice as fast in air over 20 C.
   - The shiver is `wet x chill`, where chill comes from the air under 18 C and the wind over 4 m/s, eased over about a second.
   - In the animation the shoulders are pulled up (4 degrees) and tremble (9 and 14 Hz, under a degree, scaled by the motion setting).

   `lyud.Hero.Feel.Wet` makes him wet.
6. **Hands: a hand on the railing** (`79ddc40a`). Once, from `ALyudPublicSpaces`' `Props_railing_*` / `Props_railing_post_*` instanced sets, the handrails are read as world segments: the run's top at 1.09 m, a post's rail at 1.005 m. That is 345 runs: promenade, pier, the club's old stair.
   - Eight times a second the nearest rail is found: 28-62 cm beside him, 80-125 cm over his floor.
   - It starts only when he walks along it (direction within ~45 degrees), not running. It stays as he stops beside it and passes from run to run on the same side.
   - The near free hand goes on top of the rail 10 cm ahead of him, fingers across the rail, curling over (0.5).
     - Right hand: `Touch` renewed every frame, so it lapses 0.3 s after he leaves the rail.
     - Left hand: `SetLeftHold`, placed in the look's yaw frame from the world point.
   - It only uses a free hand: nothing equipped, no reach, no other owner's hold or override, not seated, not on the bars, rungs or in the water.
7. **Hands: against the sun** (`39f3dfd7`). The left hand comes over the brow (palm down, fingers across) in two cases: when he squints into the unadapted star for over a second (`ULyudSunGlare::GetStare` > 1 with `GetSunInEye` > 0.35), and when he is whited out by a flash blind. It stays 1.5 s after. The hold follows the look's pitch only to 20 degrees, so the hand is raised by the rest of the pitch and stays ~21 degrees above the middle of the view, never over it. The adapted eye stops staring, so the hand comes down when the glare fades. With the glare off in Settings, nothing happens.
8. **Hands: warming at a fire** (`cef75f08`). The fire is a lit `ALyudCampfire` (`IsLit`, burning past half) or any `ALyudBonfire` (there only while it burns), found twice a second.
   - He must have stood still 1.2 s, face it within ~50 degrees, and be at the right distance: 70-300 cm for a campfire, 140-500 cm for a bonfire.
   - Both hands must be free. Then both palms go out to the fire: an ordinary hold (Carry) for the right, the left hand's own hold for the left, blending in over 0.9 s.
   - A step (over 45 cm/s) or a turn away ends it.
   - At a fire he dries three times faster and does not shiver.

The hands' answers take one free hand at a time, in the order fire > rail > sun (the sun only with the left one). Whatever this owned and no longer uses is let go at the end of the same frame (`ReleaseUnused`), and all of it is let go when the hero changes, the feel is turned off, or the world ends.

## Notes for the grip agent (APIs this would like on `UHeroReachComponent`)

- **`EndTouch(Owner)`**: end a touch at once. Now `ClearOverrideHold(Owner)` is undone by `TickTouch` until `TouchLeft` runs out (≤ 0.3 s here). If an item is equipped while the hand is on a rail, the rail touch overrides its hold for that long.
- **Whose left hold, or `LeftHoldIsFrom(Who)`**: the left hand is taken here only when `LeftHoldWeight()` is 0. Who owns it cannot be asked.
- **The hold's priority** (`HoldPriorityNow()`): a `Grip` hold (a snagged kite line in the fist) could then be kept still. Now any ordinary hold walks and breathes (a few cm). The kite's line is drawn from the hand's bones, so it follows.
- **`Drink`/`Eat`'s first step from the pocket**: `Begin(It, true)` ignores `bFromPocket`. The first key starts where it ends and only the weight grows. With the item now made at the hip this reads right, but a real "from the pocket" first key (`PocketKey`, then `PocketWay`, then the item) would let the bottle be made inside the pocket, hidden.

## Performance

- **Animation**: one critically damped spring and a phase on the game thread. The clavicles get two extra bone turns, the upper arms two more when a turn lag is on (a parent walk of 4-6 bones each). Nothing is allocated.
- **Subsystem, per frame**: a few comparisons and the feel's write.
- **Subsystem, a few times a second**:
  - the weather's state, once a second (`GetState`, a struct copy);
  - a linear look over the 345 handrails within 3 m, 8 Hz, while rails exist;
  - two actor iterators over a handful of fires, 2 Hz.
- **Breath mist**: up to 7 puffs every ~4 s, only in the cold. The pool ticks only while a puff lives, and it updates only the live instances' range (`BatchUpdateInstancesTransforms`, no render-state rebuild).
- **Off the hot path**: on other pawns (a bird) or with `lyud.Hero.Feel 0` it returns at once. The shadow copy (`HeroShadowMesh`) is unchanged: it already copies the final pose, so everything above is in the shadow at no extra cost.

## Suites

- `tools/check_unity_names.py`: 0 duplicated names, 0 shadowed variables.
- `tools/check_console_names.py`: 823 names, 0 duplicated (3 new: `lyud.Hero.Feel`, `lyud.Hero.Feel.Debug`, `lyud.Hero.Feel.AirC`, plus the command `lyud.Hero.Feel.Wet`).
- `tools/check_localization.py` and `tools/check_data.py`: only the existing missing-icon problems (kites, the restaurant's dishes, the cruise items). This branch adds no text and no data.
- No offline sim covers the hero's animation. Nothing was compiled: there is no engine here.

## Risks

- **Signs and sizes are by reasoning, not seen**:
  - the arc's direction (-X out, +Y forward for the right hand);
  - the clavicles' breath (the residents' signs);
  - the arms' lag direction;
  - the sun hand's frame;
  - the fire's palm normals.

  Each one is small and can be flipped in one number.
- **Rails**: the walk-along test uses the run's direction. On the club stair the posts' rails are short and stepped, so the hand will hop from post to post every ~1.6 m. It stays on through a 0.2 s miss, but it is the least smooth case.
- **Swap dip**: it lies over the hold of whatever system shows the new item. Systems that show their prop only once their hold is up (the feed bag at weight 0.95) are fine. A system that shows its prop at once shows it during the dip's way down.
- **Fires**: any `ALyudBonfire` counts as burning, as the guitar already assumes (`LyudInstruments.cpp:997`).

## Must be seen in the engine

1. **Pocket drink**: Tab, a bottle, Use, looking straight ahead. Nothing should appear in the air. The right hand goes down to the hip, comes up with the bottle to the lips, drinks, and takes it back down. Look down while it starts to see it at the hip.
2. **Take out / put away**: `Inventory.Equip bird_feed`, then `Inventory.Equip none`, a few times. Look slightly down: the hand should come up from the side in a shallow arc, out and forward, not through the shirt, and go back down the same way.
3. **Swap**: with the bag in hand, `Inventory.Equip` another hand item (the kite reel), then back. The hand should dip toward the hip and come back up, not slide across.
4. **Walk with the bag**: walk, then run. The hand should sit a little lower and bob with the footsteps (check the dip lands on the footfalls; if it is half a step off, add 0.25 to the phase in `ShapeReach`). Standing, it should breathe. Set `lyud.Camera.Motion 0`: the bob and breath should stop, while the arcs and the dip stay.
5. **Turn lag**: stand, empty hands, look down at about 50 degrees and flick the mouse left and right. The hanging hands should lag slightly and settle with no wobble. Check the direction: turning right, the left hand goes back.
6. **Cold breath**: `lyud.Hero.Feel.AirC -10` outdoors. A faint mist should come every ~4 s, quicker after a run, and none under a roof or in the water. Check it is faint, not smoke-thick. Then set `lyud.Hero.Feel.AirC -100`.
7. **Shiver**: `lyud.Hero.Feel.Wet` with `lyud.Hero.Feel.AirC 8`. The shoulders should come up and tremble finely, with the camera still, and fade over ~2 minutes. Also swim in the sea on a cool day and come out.
8. **Railing**: walk along the promenade's railing with it on the right, then on the left, then up the club's old stair. The near hand should go onto the handrail and slide along it, stay when you stop, and let go when you step away or run. `lyud.Hero.Feel.Debug 1` shows `rails N on 1 side ±1`.
9. **Sun**: on a clear day, face a low sun with the glare on. After about a second the left hand comes over the brow at the top of the view, then goes down when you look away. Also try with the sun high, looking up.
10. **Fire**: in the North's camp at dusk with the campfire lit (`lyud.North.Fire 1`), stand 1-2 m from it, facing it. After about a second both palms should go out to it; a step back drops them. Also try at a beach bonfire on a festival evening.
