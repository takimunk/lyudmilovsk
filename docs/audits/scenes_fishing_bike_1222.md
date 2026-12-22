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
