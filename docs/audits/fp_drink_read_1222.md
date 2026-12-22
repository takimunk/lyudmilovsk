# First person: drinking and reading (2026-12-22, branch interact-1222-fpfix)

Engine shots from a build **without** rounds 5-6 showed two faults in the hero's own view:

1. **Drinking** from the pocket (inventory → Use → `ULyudInventoryUI::Use` → `UHeroReachComponent::Drink`, bottle
   `ABottleItem` from `SpawnHeld`): (a) the bottle at the lips is very close to the lens and turns see-through; (b) a dark
   labelled object hangs in the air as the drink starts.
2. **Reading** (`ULyudBookScreen::HoldBook`, `FLyudHeldProp`, the reader `SLyudBookReader`): the open book shows only its
   top edge at the bottom of the view, even looking down 38°.

The view used for every number: `AHeroCharacter::Fov` 90° horizontal (the Graphics page may override, 60-120),
`FovLookDownExtra` only past 40° down, near plane 4 cm (`HeroCharacterNearClip`, set by `r.SetNearClipPlane` in
`BeginPlay`), 16:9 unless said (vertical half-tangent 0.5625). The check is `tools/camfeelsim/fpview_sim.py` (run by
`tools/camfeelsim/run.sh`): the bottle's lathe profile (`BottleItem.cpp`) and the open book (`props.py` book(): two
12.5 x 19 cm halves leaning 12°) placed exactly as the code places them and projected through that lens.

## Audit

| Fault | Where | Cause | Cured by round 5-6? | Rank |
|---|---|---|---|---|
| 1a bottle at the lips see-through | `HeroReachComponent.cpp` `MouthKey` (`MouthPos` 8 cm ahead, 8.5 below the eye; `NeckTipped` -0.25,-0.55,-0.8) | The mouth keys were in the **level** yaw frame while the camera keeps the pitch it had (the look is locked during a reach). Looking 38° down (the shot), the tipped bottle's bottom came **2.6 cm** in depth from the lens, inside the 4 cm near plane: 7% of its glass was cut away, the hollow lathe opened and the scene showed through. At +15° the upright bottle on its way up went 35% behind the near plane. On top of that the glass is translucent (opacity 0.32). | No. #181 moved where the bottle is *made* (the hip), not where it is at the mouth; #179 changed fingers only. | 1 |
| 1a material fade? | `unreal/scripts/import_hall_assets.py` (M_BottleGlass, M_BottleLiquid, M_BottleLabel), `LyudGoodsItem.cpp` (BasicShapeMaterial, M_BottleLabel plate) | Checked: no CameraDepthFade, DepthFade, PixelDepth, DitherTemporalAA or camera-distance node in any of them (grep over unreal/scripts and the C++). Glass is plain translucent 0.32, liquid 0.78, label opaque. **Nothing to change on the Mac.** | n/a | - |
| 1b dark labelled object in the air | `LyudInventory.cpp` `Use` → `SpawnHeld`, `HeroReachComponent.cpp` `AttachHeld` | The bottle was spawned visible and stood there unheld for the reach's first three steps (0.55 + 0.25 + 0.25 s) until `AttachHeld`; only then was it given the hand's lighting channels, so indoors it was drawn on the outdoor channel: dark. Before #181 it was made 38 cm ahead of the eyes (`CarryPos`), right in the middle of the view: the shot. | **Mostly by #181** (bf4dfd1f): it is now made at the hip (16, 34, -46 from the eyes) and is out of a level view. Not fully: pitched 38° down its cap and neck still showed at the bottom right (screen x 0.83, y -0.52), unheld and dark, for about a second. Fixed here. | 2 |
| 1b the same, a friend's treat | `AnimalFriends.cpp` (treat made at `EyeLocation`) | Spawned visible at the eyes; `TickHand` hides it until the hand is there, but a spawn after that frame's tick drew it at the lens for one frame. | No | 4 |
| 1 HandUse drinks (diner tea, coffee) | `LyudHandUse.cpp` | Checked: the thing is hidden from `Hold` until attached and, if `bHiddenTillLips`, until the lips (`SetHidden`): no pop. The lips are a bite point of its own (`LipsPos`, level frame) tuned with the food and the cigarette; left as it is. | n/a | - |
| 2 book shows only its top edge | `LyudBooks.cpp` `HoldBook` | The book is placed in `FLyudHeldProp::LookFrame`, which **follows the look's pitch** (held to -45..20), so looking down cannot bring it up: it sits at the same place on the screen at any pitch. That place, 36 cm ahead and 27 cm below the eyes (seated 37 / 31, round 3 "book lower on a bench"), put it at screen y -0.45..-1.17 against the edge at -0.56: 23% of its face in view standing, 8% seated, 0% on 21:9. | No. Round 3 lowered it further for benches; #179 only re-fitted the fingers. | 1 |
| 2 reader overlay vs 3D book | `SLyudBook.cpp` `OnPaint`, `ComputeSpread` | The reader is a full-screen 0.78 black shade with the spread 86% of the height (screen y +0.50..-0.47, 68% of the width). While it is up the 3D book can only be seen in the strip under the page and while it comes up and goes down. | - | (design) |

## What changed (one fix per commit)

1. **Drink: hidden in the pocket until the fingers close on it** (a75ae311). `ULyudInventoryUI::Use` hides the made item
   (`SetActorHiddenInGame(true)`) right after `SpawnHeld`; `UHeroReachComponent::AttachHeld` shows it once it is
   attached to `hand_r` and lit on the hand's channels, only for an item from the pocket (`bPocketItem`, set by
   `Begin(..., bFromPocket)`, which was an unused parameter). The hand still goes to the hip and comes up with it.
2. **Drink: the bottle at the mouth keeps its distance and the head tips up to it** (4569074e). The two mouth keys are
   now in the look's frame (`FKey::Look` > 0 → `LookFrame()`: yaw plus the look's pitch held to -45..20, origin the
   standing eye), the neck 15 cm ahead, 2 right, 10.5 below along the view (`DrinkNeckPos`, 17.6-18.5 cm from the eye),
   tipped back toward the mouth and to the left (`NeckTipped` -0.45,-0.45,-0.75) so its bottom rises ahead, not across
   the lens. While the bottle is at the mouth the view eases from the pitch the drink began at toward +8° (the head
   tipped back), 60% of it on the way up and all of it at the sip, and back down with the bottle, eased with the hand's
   own steps; `lyud.Camera.Motion` scales the tilt (0: the view stays put, the bottle is still safe because it rides in
   the look's frame). A drink cut short (Tab, Esc) sends the remaining keys to the carry (Look 0), so the head comes back
   with it. `Eat` keeps its level-frame bite keys (`Near.Look = 0`).
3. **Tools: `tools/camfeelsim/fpview_sim.py`** (b6b6070f), run by `tools/camfeelsim/run.sh` after `camfeel_sim.py`; exits
   1 if an "after" placement breaks the limits below.
4. **Books: the book stands in the lower part of the view, leaning back to the eyes, both hands under it** (4bc26a02).
   Read standing: 39 cm ahead, 13 below (41 cm away), the pages 62° from the level; seated: 42 / 16 (45 cm), 58°, a
   little lower and flatter with the forearms on the legs. The way up from the hip or the thighs is unchanged. The palms
   moved from 3.5 to 5.5 cm below the book's middle (toward its lower corners): their centres land at screen y -0.49 /
   -0.53, in the strip between the reader's page (-0.47) and the screen's edge (-0.56), so while reading the book's lower
   edge and both hands frame the page from beneath; the rest of it is behind the page, and the whole book is what is seen
   rising and lowering. `tools/gripsim/holds.py` "after" frames moved with the palms (both still "good").
5. **Friends: a treat made at the eyes is hidden until its first placement** (04a50d2e).

## Numbers (tools/camfeelsim/fpview_sim.py)

Drink at the mouth (tilt 0: upright on the way up; 1: tipped, sipping). "view" is the pitch of the camera then.

| | look at start | Camera motion | tilt | view | nearest glass | min depth | neck from eye | in view | behind near plane |
|---|---|---|---|---|---|---|---|---|---|
| before | 0 | - | 1 | 0 | 8.5 cm | 6.3 | 12.3 | 31% | 0% |
| before | -38 | - | 1 | -38 | 8.5 | **2.6** | 12.3 | 66% | **7%** |
| before | +15 | - | 0 | +15 | 10.1 | **-0.1** | 10.8 | 0% | **35%** |
| after | any of 0, -38, +15 | 1 | 1 | +8 | 16.7 | 13.3 | 18.5 | 69% | 0% |
| after | any | 0 | 1 | as it was | 16.7 | 13.3 | 18.5 | 69% | 0% |
| after | any | any | 0 | 60% of the way | 16.7 | 12.6 | 17.6 | 0% (below the view) | 0% |

Book in the hands (the same at pitch 0 and -38: the frame follows the look).

| | distance | pages from the level | face off the eye line | screen y (edge -0.56) | face in view 16:9 | 21:9 |
|---|---|---|---|---|---|---|
| before standing | 45.0 cm | 53° | 0° | -1.17..-0.45 | 23% | 0% |
| before seated | 48.3 | 53° | 3° | -1.27..-0.54 | 8% | 0% |
| after standing | 41.1 | 62° | 9.5° | -0.63..-0.08 | 85% | 69% |
| after seated | 44.9 | 58° | 11.2° | -0.65..-0.15 | 85% | 62% |

The book's middle is at screen y -0.33 standing (-0.38 seated): in the lower third (below -0.19). 19 cm of page at
40 cm cannot fit inside the lower third alone; the bottom ~1.5 cm of it and the heels of the palms run under the edge.

## Suites

- `python3 tools/check_unity_names.py`: 338 files, 0 duplicated names, 0 shadowed variables.
- `bash tools/booksim/run.sh`: 68 checks, 0 failed; `bash tools/booksim/run.sh reading`: 77 checks, 0 failed.
- `bash tools/gripsim/run.sh`: exit 0, both library book hands "good" after the palm move.
- `bash tools/camfeelsim/run.sh`: camfeel_sim passes; fpview_sim "all after placements pass".

## Risks

- The arm's IK, not the key, puts the bottle in the end (it rides on `hand_r` after `AttachHeld`). The key now asks for a
  hand about 21 cm ahead and at eye height at the sip, an easy reach, but only the engine shows where the glass really is.
- The hero's head is hidden in first person, so the neck 7 cm off the lips is not seen; the body's shadow (ShadowBody,
  with the head) may show the hand a little ahead of the mouth.
- The head tilt writes the control rotation while the look is locked. A load in the middle of a drink leaves the view
  where the tilt had it (at most +8°); the look is given back as before.
- On 21:9 the book shows 62-69% of its face (the vertical field is smaller); 4:3 and 16:10 show more.

## Must be seen in the engine

1. **Drink, looking down.** Take a bottle of baikal (vending machine) into the pocket. Look 38° down at the floor, open
   the inventory (Tab), Use the bottle. Expected: nothing appears by the hip until the hand is there; the hand comes up
   with the bottle (lit like the hand, not dark indoors); the view rises smoothly to a little above level as the bottle
   tips; the bottle's neck stays well off the lens, its glass whole (never cut open), the liquid falling; then the view
   eases back down to where it was as the bottle comes down and goes back to the pocket.
2. **Drink, level and looking up**, and with Settings > Comfort > Camera motion **off**: the view does not move, the
   bottle tips in the lower middle, never through the lens.
3. **Drink cut short**: Tab or Esc while the bottle is on its way up and while sipping: the head comes back down with the
   bottle, the look is free afterwards.
4. **Read standing** (a library book on loan; console `lyud.Books borrow <key>` then `lyud.Books read <key>`): the book
   comes up from the hip; read, its lower edge and both hands are seen under the page, the thumbs over the pages; Esc: it
   goes down again. Look down 38° before opening it: the same place on the screen.
5. **Read seated** (Dev teleport `books.park_bench`, action `books.bench`, then E on the reading prompt): the book comes
   off the thighs, a little lower and flatter than standing, hands under it, the lower edge under the page.
6. **Feed a cat or a dog a treat** (AnimalFriends): no flash at the lens as the hand goes out; the treat appears on the
   palm.
