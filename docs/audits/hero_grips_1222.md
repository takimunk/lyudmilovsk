# Hero grips, 22 December 2026

Branch `interact-1222-grip`. House rule: the hero's hand and fingers match whatever the hand holds.

## Method

**This check was numeric only.** Blender (bpy) is installed, but the hero's hand skeleton and mesh are not in the
repo here. LFS was skipped and nothing was exported, so no render was made. In its place:

- `tools/gripsim/hand.py` is a copy of HandReach's palm push-back and finger solve (`HandReachCloseFinger`: fold
  steps of 0.04, a 0.9 cm finger skin, a 1.7 cm palm skin, and since this pass a three-step bisection). It runs on
  a model right hand: wrist to middle knuckle 9 cm; ring and pinky are single bones with 5.0 and 4.2 cm tip stubs,
  as in the hero's skeleton. The left hand is the mirror image.
- `tools/gripsim/holds.py` holds every holdable item's shape and its place in the palm, as the code had them
  before this pass and as they are now. Each is judged as follows:
  - **wrong pose / wrong wrist / wrong hand**: the object is on the wrong side of the palm, or held by the wrong
    fingers.
  - **palm N cm in**: the palm's skin is more than 0.3 cm inside the object.
  - **fingers through**: a finger's bone line is more than 0.3 cm inside the object.
  - **floating**: a finger that should touch stops more than 0.6 cm short, or the object hangs off the palm.

  `tools/gripsim/run.sh` prints the table. It exits 1 if any "after" grip is not good.
- Palm frame, used everywhere: X runs along the fingers, Z points out of the palm, Y = Z x X. In Unreal's
  left-handed frame **+Y is the right hand's thumb side** (for the left hand, -Y). Several comments said
  "+Y little finger", which is wrong. The cigarette error came from that.

## Holdable items

### Checked in the grip model (`tools/gripsim/run.sh`)

| Item | Where the grip lives | Before | After |
|---|---|---|---|
| apple / tomato / plain ball food (a cup, a can) | LyudFood PlainGrip, LyudHandUse | palm 1.1 cm in; fingers floating (closing on the bounding box) | good |
| snack pack (chips, cookies) | LyudFood PlainGrip | palm 1.2 cm in; index through | good |
| corn cob / cheese braid (bite stage meshes) | build_food CORN, LyudHandUse | palm 1.2 cm in; floating on the box corners | good |
| candy apple / candy floss stick | LyudFairGoods Grip | palm 0.6 cm in | good |
| sugared nuts paper cone | LyudFairGoods PaperCone | palm 0.6 cm in | good |
| cigarette pack | LyudSmoking PackInPalm | palm 0.8 cm in | good |
| cigarette | LyudSmoking CigInPalm | wrong fingers (between middle and ring) | good |
| fishing rod | LyudFishing RodInPalm / RodPose | palm 1.2 cm in | good |
| kite reel | LyudKite ReelInPalm / ReelPose | palm 3.0 cm in; fingers through the drum | good |
| stunt kite handles | LyudKite ReelInPalm | palm 1.2 cm in; fingers through | good |
| bird feed bag at the hip | BirdTame CarryPose | good | good |
| film camera, right hand | LyudPhoto HoldCamera | good | good |
| film camera, left hand | LyudPhoto HoldCamera | palm 0.9 cm in; three fingers about 1 cm short | good |
| library book, right hand | LyudBooks | floating | good |
| library book, left hand | LyudBooks | palm 1.0 cm in; fingers through | good |
| guitar, fretting (left) hand | LyudInstruments | good | good |
| guitar, strumming (right) hand | LyudInstruments | fingers through the body | good |
| lighter, left fist | LyudSmoking LighterInLeftPalm | palm 1.5 cm in; fingers through | good |
| funfair chain / rail / bar, left hand | LyudFunfair HoldOn | palm 1.3 cm in (fixed fold, no shape) | good |
| funfair chain / rail / bar, right hand | LyudFunfair HoldOn | good | good |

### Fixed by geometry, not in the model

| Item | Before | After |
|---|---|---|
| treat held out to a cat or dog (AnimalFriends) | 1.6 cm into the palm (fixed 2.5 cm lift, whatever the treat) | good: the lift comes from the treat's bounds |
| filling a bottle at a spring or fountain (LyudSouthUses) | wrong pose: fist closed on 6 cm of air with no bottle, 1.3 cm into the palm | good: the bottle is shown in the fist and fills as it goes |
| snowball (LyudWinterPlay) | 2.4 cm into the hand; fist through it | good: on the palm, fingers round it |

### Not changed (verdict from reading the code)

| Item | Verdict | Note |
|---|---|---|
| seeds / feed from the bag (BirdTame) | good | HalfDepth + 1.7 already |
| handing something over (LyudHandOff, shared PalmOf) | floating about 0.8 cm | PalmOf is shared with residents, so I left it |
| bite / diner cutlery, cups, plates | good | placed in the world; the palm push-back takes up any error |
| drink / eat / take from the world | good | world-placed |
| kitchen stir / lift | wrong pose (fist, no spoon shown) | needs a spoon prop to be visible; not a grip-data fix |
| skimming stone (Beach) | wrong pose (stone not shown in the hand) | needs the stone attached; not grip data |
| telescope tube and focus knob | fingers at a fixed fold | no shape given; numbers look plausible, see below |
| funfair generic capsule (z 1.8, r 1.4) | probably good | the real chain radius in the mesh is unknown |
| bikes, ladder, oars, dinghy tiller, ropes | probably good | FBikeRiderPose in LyudBikeRider is shared with residents, so I left it. Radii are plausible (oars 1.8, tiller 1.2, ropes 0.5), but its own solve still has the old overshoot of up to 0.04 per finger |
| campfire, festival, Europa wheel, garden, touches | good | open hands / TouchToward |

## Commits

1. `998ea21b` Left hand: fingers close on the shape the left hand holds (FHeroReachPose `bHasLeftShape / LeftCurl /
   LeftShape`, SetLeftHold copies the shape, ApplyLeftArm pushes the palm out and closes the fingers). This used
   to be a fixed 0.8 x Curl fist.
2. `1a1afd5a` Food, sweets, cigarette pack: `HandUseSkinLift` puts the shape on the palm's skin (worked out once
   per RefreshShape, not every frame).
3. `79b72379` Cigarette: between the index and middle fingers (Y sign fixed).
4. `cdc50372` Fishing rod: the reel seat axis is 1.7 + 1.1 cm out of the palm.
5. `64287153` Kite reel / stunt handles: the handle capsule across the fist, with the drum beside it as its own box.
6. `4010b6a0` Guitar: neck box plus body box in place of one block.
7. `0cafa8e1` Lighter: broad face on the left palm skin, closed on by the new left-hand solve.
8. `3d008444` Round food: an engine sphere becomes a sphere prim, a cylinder a capsule; long meshes become
   capsules.
9. `91fa4793` Pet treat: the lift comes from the treat's bounds.
10. `5c4e503d` Solver: three bisection steps on first touch, so fingertips stop on the surface (they used to
    overshoot by up to about 1 cm).
11. `d218a6cf` Cob / cheese braid as capsules; a cup lid no longer read as a ball.
12. `b83ddd3a` Camera: left curl 0.6 -> 0.85, so the fingers reach the body's front.
13. `dddd06a6` Book: two leaning half-slabs, one under each palm.
14. `df184cd2` Filling a bottle: a real bottle in the fist that fills.
15. `d523db92` Snowball: on the palm, fingers round it.
16. `01cf3bf5` tools/gripsim.

Easing is unchanged. Each grip still closes through the hold's own blend weight, about 0.15–0.25 s, and the
left curl is scaled by the left weight in the same way. The bisection only refines where the finger stops. It
does not change how fast it gets there.

Performance: no new allocations per frame. FReachShape's inline storage holds 4 prims, and the most any hold
uses is 2. The shape lift is computed in RefreshShape, not in Tick. The left solve runs only while LeftWeight > 0.
The bisection adds at most three shape tests per finger, once, on the step where it first touches.

## Suites

- `tools/check_unity_names.py`: 337 files, 0 duplicated names, 0 shadowed variables.
- `tools/gripsim/run.sh`: all 20 "after" grips good.
- `run_all_suites.sh --only ...`: photosim, fishing, booksim (reading, layout), instrumentsim, kitesim and
  winterplaysim pass. animalsim was skipped (it needs LFS). check_data and check_localization fail on 37 / 11
  missing item icons (cruise, kite, restaurant items). These failures were already there before this branch,
  which touches no data.

## Must be seen in the engine

- **Whether it compiles.** No compiler here. Look first at LyudHandUse.cpp (new StaticMesh includes,
  float/double mixes), HandReach.cpp ApplyLeftArm, and LyudSouthUses.cpp (the spawned FillBottle).
- **The Y sign.** The cigarette and the kite reel (roll 90 -> +Y) rely on +Y being the right thumb side. If the
  cigarette shows up between the ring and pinky fingers, flip the sign of CigInPalm Y.
- **Left hand.** Funfair chain, camera, book and lighter: the left fingers now stop on the shape. Check that no
  finger snaps when the left weight blends in.
- **Kite reel.** The drum should sit beside the fist on the thumb side, not on the back of the hand.
- **Filling bottle.** It appears when the hold is more than half blended in. Watch for a pop, and check that
  the water level follows the fill and that the bottle is gone after the drink ends.
- **Book.** The palms lie on the two leaning halves (about 12 degrees each). Check it against the opening
  animation.
- **Guitar strumming hand.** The fingers now brush the soundboard instead of going into it. Check that the
  strum still reads as a strum.
- **Pet treat.** The lift comes from actor-to-bounds. A treat mesh with an odd pivot gets clamped to 0–8 cm.
- **The model hand is not the hero's hand.** Proportions are guessed (9 cm wrist to knuckle). A render on the
  real skeleton would settle the remaining tenths of a centimetre.
