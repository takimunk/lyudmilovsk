# Scenes played through, 2026-12-22: fishing and riding the bike

Branch `interact-1222-s6fishbike` from `interact-1222-feel6base`. Round 6 of the interactives polish (`BRIEF.md`): each scene
is played through in code from the first key to the last, then the gaps between the steps are polished. Earlier rounds
already passed the single steps (`interactives_rides_1222.md`, `interactives_rides2_1222.md`, `activity_arcs_A_1222.md`,
`hero_grips_1222.md`); this one looks at what happens between them.

## Audit

| # | Interactive | How often | Failing bar points (file:line at the base) | Rank |
|---|---|---|---|---|
| 1 | Fishing: a fish on, a bike or the boat in reach | every angler at the pier's bikes and the boat's mooring | 6: E got on a bike (`Bikes/HeroBike.cpp:333`) or into the boat (`Fishing/LyudRowBoat.cpp:801`) mid-fight; the bars took the hand (`IsHandTaken`), the line was reset with no word and the fish was gone (`Fishing/LyudFishing.cpp:1853`) | 1 |
| 2 | Fishing: winding, waiting, the fight | all the time with a rod | 2: the left hand hung at the side while the reel's handle turned by itself (`LyudFishing.cpp:1680`, no left hold anywhere in fishing) | 2 |
| 3 | Fishing: the rod put away (Q, or the hand emptied) | every session | 3/6: the rod vanished in the raised hand in one frame, then the arm dropped (`LyudFishing.cpp:1904`, `:1821` -> `PutAway`); 4: taking it out and putting it away silent | 3 |
| 4 | Fishing: landing, unhooking, into the bag | every fish | 2: the fish hung 75 cm under a tip 2 m up and away (`LyudFishing.cpp:1569`), no hand ever touched it; it vanished there | 4 |
| 5 | Fishing: the line snaps or the fish gets off | often | 3: the blank sprang straight in one frame (bend set from the tension each frame, `LyudFishing.cpp:1669`) | 5 |
| 6 | Fishing: walked away with the line out | sometimes | 5: past 30 m the float vanished, no word, no sound (`LyudFishing.cpp:1946`) | 6 |
| 7 | Bike: let go of a led bike (R) | every lead | 3: the bike snapped from -3 deg onto its stand in one frame, the arms jumped off the bars to the sides (`HeroBike.cpp:254` -> `Release` -> `FeedBody` with weight 0); after getting off the same arm jump (`HeroBike.cpp:783`) | 7 |
| 8 | Bike: a paper round from the saddle | every paper round ridden | 2/5: the paper came out of nowhere: the throw's hand touch is refused on the bars (`Rounds/LyudRounds.cpp:959`, `HeroReachComponent.cpp:905`) | 8 |
| 9 | Bike: riding into a wall, a kerb, the sea's edge | often | 4/5: a dead stop from any speed with no sound and no jolt (`HeroBike.cpp:636`) | 9 |
| 10 | Bike: mount, ride, brake, dismount, lead | most of the time outdoors | passes (rounds 1-5: eased camera, stand clack, keys shown, foot down) | - |
| 11 | Fishing: cast, wait, bite, strike, fight | anglers | passes (prompt per state, sounds, bend, hints) | - |
| 12 | Rowing boat with the rod | anglers | passes (right hand off its oar for the rod, catches "from the boat") | - |

No bell on the bike (none in the model, no key: the brief forbids new keys), no keep/release choice in fishing (every
fish goes into the pocket by design, a small one may be taken by a gull): both noted, nothing added.

## The scenes, step by step (before)

### Fishing

1. **Tab -> rod -> «Взять в руку».** `ULyudFishing::Tick` sees a rod equipped, `TakeOut` (the parked rod reused, hidden). The
   right hand's override hold starts low (look frame 30, 22, -50) and blends up in 0.35 s; at weight 0.6 the rod is put in the
   palm and attached to `hand_r`, shown. Silent. The prompt: the idle line (LMB cast, X bait, Q away).
2. **Choosing a spot.** Walking with the rod: the hold follows the look. The spot is only told by the journal later.
3. **Cast (LMB hold, let go).** Charging: the rod goes back over the shoulder (eased by the charge). Release: Swing, the rod
   comes forward hard, `rod_swish`. Flying: the float arcs out, traced against piers and rocks; landing: `float_plop`.
4. **Waiting.** The rod rests at 24 deg; the float rides the waves. Nibbles dip it. The left hand: at his side (gap).
5. **Bite, strike.** Take: the float goes under, a soft plop, the prompt says strike. LMB: the strike jerk (`Strike`), `fish_splash`.
6. **Fight.** LMB winds (the reel turns, `reel_click` ticks), the tension in the prompt, the rod bends, shakes on a run,
   `reel_drag` on a run. The left hand still at his side while the handle turns (gap).
7. **Landing.** At 1.8 m the fish is lifted to the tip, `fish_splash`; the rod held high.
8. **Unhooking, into the bag.** `Caught`: into the pocket at once, the log, the words; the fish hangs from the tip 2.4 s,
   2 m away and up (gap: nobody touches it), then `fish_bag` and it vanishes there.
9. **Snap / escape.** `line_snap` or "it got off"; the blank springs straight in a frame (gap).
10. **Rod away (Q).** `PutAway`: the rod hidden at once in the raised hand, then the hold cleared and the arm falls (gap). Silent.
11. **From the boat.** Same, seated; the right hand leaves its oar for the rod.
- **Interruptions.** Esc/Tab/a screen: rod hidden, the hold kept off, a held swing dropped, the line kept (bBusy). A talk: the
  talk's screen counts as a screen. Bike or boat E in the middle of a fight: the fish lost silently (gap). Walking 30 m off:
  the line reset silently (gap). Save/load: the level reopens, the fish already in the pocket; a session is not saved (by
  design). Rain/night: only the bite rates. A bird flown: rod put away.
- **Residents.** A fish landed reaches the town's rumours (`fish_caught` -> `ULyudTownRumours`) and the anglers' circle
  (`ULyudCircles` "a fish landed on the pier with the anglers there"); a small fish by the feet may be snatched by a gull.

### Riding the bike

1. **Approach.** `BikeInView` (skipped unless a bike is within 4 m); the line `[E] ride  [R] lead`.
2. **Stand up / lead (R).** `Lead`: the arms ease onto the bars (weight 3/s), the stand eases up, the bike follows on his right.
3. **Mount (E).** 1.7 s choreography: hands to the bars, right leg over, the stand kicks up with its clack; the eye glides.
4. **Pedal, brake, steer.** Tyres, chain, freewheel and brake sounds; the lean; the riding keys for 7 s.
5. **Paper round from the saddle.** LMB throws a paper from the right of the view; the hands keep the bars, so nothing moves
   (the touch is refused on the bars) (gap).
6. **Into a wall.** Speed to 0 in one frame, silent, the view still (gap).
7. **Stop, foot down.** The left foot down, the bike leans onto it.
8. **Dismount (E).** Brakes to a stop, 1.4 s backwards choreography, the stand comes down with its clack; at the end the arms
   jump from the bars to the sides in one frame (gap).
9. **Let go of a led bike (R).** The bike jumps onto its stand and the arms off the bars in one frame (gap).
- **Interruptions.** A screen: no line, keys dead. Esc/Tab: the same. A talk while riding: only one already going on takes
  E. Teleport/cutscene/dev: `DropNow`. Save while riding: the stand-up spot is saved; a load reopens the level.
- **Residents.** Their own bikes are the people sim's; nothing in the town talk reacts to the hero's riding (no hook: left).

## Fixes

| Commit | Area | Fix |
|---|---|---|
| e44ddedf | Fishing (#1) | While the line is out a bike (`UHeroBikeComponent::UpdateKeys` busy) and the boat (`BoatUseBlocked`) take no E and show no line: the rod's line keeps the slot; wind in, then E. |
| 3cd0f989 | Fishing (#2) | The left hand on the reel's knob from the cast's flight to the line wound in (`ULyudFishing::ReelHand`, `ALyudFishingRod::ReelKnob`): a pinch on the knob's end, going round with the handle as it is wound. The knob is read where last frame's bones put it, in last frame's look frame, so the hand stays on it while the view turns. In the boat the left oar is let go meanwhile (`HandsOnOars` asks `LeftHoldWeight`). |
| 56de2ef7 | Fishing (#3) | Q (or the hand emptied in the pocket with the rod up and the line in) lowers the rod to the hip over 0.32 s, then puts it away; the buttons and the line are off meanwhile; taken again it comes back up; a screen or the bars put it away at once. `reel_click` softly as it comes up and as it goes down. |
| d67fc480 | Fishing (#4) | The catch swings in from under the tip to the left hand in 0.45 s (the fish under the palm across the chest, head toward the rod, the line from its mouth to the tip; the fingers close on a capsule of its thickness), is held while the words show, and goes down to the bag at the left hip over the last 0.4 s, where `fish_bag` is heard. The left hand eases from the reel to the fish (`LeftTo`: the left hold itself jumps to a new target). |
| 1572ae10 | Fishing (#5) | The blank's bend is a spring (about 3 Hz, damping ratio ~0.35): it follows a pull in a tenth of a second and whips back past straight when the line snaps or the fish gets off. |
| 91f93873 | Fishing (#6) | Walking 30 m off with the line out: «Отошёл слишком далеко — леска смотана» (`ui.fish.walked_off`, ru/en/ja), or «Сорвалась…» with a fish on, and the reel's click. |
| d47b9d76 | Bike (#7) | R while leading stands the bike (`StandIt`): 0.4 s with the hands on the bars, the stand eased down (its clack half way), the bars falling to the stand's side, the bike leaning onto it; then let go. After any letting go (that, getting off, sitting down with it) the hands ease off the bars over 0.35 s (`LetGoFade`: the lead pose on the bike just left, fading), not after `DropNow` (a teleport). |
| 38c39309 | Bike (#8) | A paper thrown from the saddle: `ULyudRounds::Throw` asks `UHeroBikeComponent::Fling`: the right hand opens off the bar, out up and right with the palm forward and back onto the bar in 0.5 s (the left keeps the bar); on foot the touch as before. |
| cc52089a | Bike (#9) | Riding into a wall, a kerb or the sea's edge from over 1.5 m/s: a knock (`sail_bump_wood`, by speed) at the front wheel, and the view thrown forward and down over the bars and easing back (scaled by `LyudMotion::CameraMotion`). No rattle when pushing on into it: the speed is 0 after. |
| 1efc495b | docs | `docs/fishing.md`, `docs/bikes.md`. |

Shared hand code: none changed (`HandReach`, `HeroReachComponent`, `HeroCharacter`, `HeroAnimInstance`, `HeroBodyFeel`
untouched). Used as they are: `SetLeftHold`/`ClearLeftHold`, `FBikeRiderPose` hands (the bike's own targets), the existing
`PlayEffect` pools (`reel_click`, `fish_bag`, `sail_bump_wood`: imported, non-looping). Outside my folders: one call in
`Rounds/LyudRounds.cpp` (the throw from the saddle, riding only).

Perf: no allocation per frame (the hold poses are values with inline shapes; the fade and the fling only write the
rider pose already filled every frame); the left hold is set only while the rod is out; the spring is two floats; no
new tick (all in `ULyudFishing::Tick` and `UHeroBikeComponent::HeroTick`, which ran already).

## The scenes after

- **Fishing:** rod up with a click -> cast (the left hand off for the swing) -> the left hand comes to the knob during the
  flight -> waiting with the hand on the handle -> strike -> fight: the hand goes round with the reel, the blank bends and
  springs -> landing -> the fish swings in to the left hand, held, taken down to the bag with its rustle -> the left hand
  goes back to the knob for the next cast or down -> Q: the rod lowered to the hip with a click, then away, the arm free.
  Snap: the blank whips back. Walking off: told. A bike or the boat by him mid-fight: no E.
- **Bike:** lead (arms ease on) -> R: the stand eased down with the hands on, then the hands ease off -> E: mount ->
  ride, a paper flung from the saddle with the right hand -> a wall: a knock and a jolt -> E: off, the hands ease off the bars.

## Suites

`tools/fishing/run.sh`: ALL OK, output identical to the base (catch rates, fights and rods unchanged).
`python3 tools/check_localization.py`: 31837 keys, 11 problems, all present on the base (missing icon pictures); the new
key in all three. `python3 tools/check_unity_names.py`: 0 duplicated names, 0 shadowed. `python3 tools/check_data.py`:
1 problem, present on the base (37 items without icons). No bike suite runs the hero's riding (`tools/bikesim` only makes
the sounds; `tools/peoplesim` bicycles is the residents', untouched).

## Risks

- The left hand on the knob is placed from last frame's rod: at very fast winding the hand may trail the knob by a few
  millimetres; the pinch shape is small, the fingers may close past the knob a little.
- A big fish (salmon, cod over 60 cm) held in one hand under the palm reads stylized.
- `StandIt` keeps `IsLeadingBike` true for 0.4 s more after R (hand taken, E on the bike's rules).
- The spring's whip past straight (to -0.3) bends the blank the other way for a moment: by eye, it may want less.
- Nothing compiled here: Apple clang on the Mac must build it.

## Remaining weaknesses

- No keep/release choice and no bell (neither exists; no new keys).
- The rod still appears in the hand when the hold is 60 % up (the house rule for held things), not drawn from a bag.
- Residents notice a catch through rumours and the anglers' circle only; nothing in town reacts to the hero riding by.
- A fish lost to a ladder or a swim (the hand taken mid-fight by something other than a bike or the boat) is still lost
  without a word (the rod is hidden then; no line to say it on).

## Must be seen in the engine

| What | Where, what to press | What should happen |
|---|---|---|
| Rod up / away | `lyud.Fish.Give`, then Q | Up: the reel clicks softly as it comes into the hand. Q: the rod sinks to the right hip (a third of a second, a click), then goes; the arm falls free. Tab -> the rod again during that: it comes back up. |
| Left hand on the reel | the pier head, cast (LMB hold, let go), RMB held | During the float's flight the left hand comes to the reel's knob; holding RMB it goes round with the handle; the fingers on the knob, not through it. Turn the view fast: the hand stays on the knob. |
| The fight | `lyud.Fish.Hook Cod`, LMB held and let go | Both hands on the rod and reel; the left goes round while winding. |
| The catch | land it | The fish swings in to the left hand at the chest, head toward the rod, the line from its mouth up to the tip; held about 1.5 s; then down to the left hip with a rustle and gone; the left hand comes up again to the reel only after the next cast. |
| Snap | `lyud.Fish.Hook Salmon` on the float rod, LMB held through a run | `line_snap`, the blank whips back past straight and settles in about half a second. |
| Walk off | cast, walk 30 m away | «Отошёл слишком далеко — леска смотана» and a click; with a fish on «Сорвалась…». `lyud.Language en` / `ja`: the same in those. |
| Bike / boat mid-fight | `Bike.Goto club`, cast and hook a fish next to the bike; at the boat's mooring the same | No bike or boat line, E does nothing to them; RMB winds in, then E gets on / boards. |
| From the boat | `lyud.Fish.Boat board`, cast | The left hand leaves its oar for the knob while the line is out, back to the oar after. |
| Standing a led bike | `Bike.Goto club`, R, walk a little, R | The bike stops, the stand comes down with its clack, the bars fall to the side and the bike leans onto the stand while his hands are still on the bars; then the hands come off over a third of a second (no jump). |
| Getting off | E on, ride, E | After the dismount the hands come off the bars gently, not in one frame. |
| Paper from the saddle | start a paper round (`Rounds` in F7), ride, LMB at a door | The right hand leaves the bar, flings out up and right, the paper flies, the hand is back on the bar in half a second; steering continues. |
| Wall | ride at speed into a wall or a kerb | A knock at the front wheel; the view dips forward over the bars and eases back. Settings -> Camera motion off: the knock, no dip. Pushing W into the wall after: no more knocks. |
