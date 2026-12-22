# Interactives audit, round 2: getting up, drinking from the pocket, swing doors, lifts, talking (2026-12-22)

Branch `interact-1222-core2`, stacked on `interact-1222-core` (round 1: `docs/audits/interactives_core_1222.md`). Same
area: doors (`Doors/`, `SwingDoor`, `CurtainPusher`), the town's things and seats (`City/LyudCityThings.cpp`,
`City/LyudBenchSit.cpp`), the hero's chair and computer (`HeroSeat.cpp`, `AtonComputer.cpp`), the hero's seat, stand and
hand parts (`HeroCharacter`, `HeroReachComponent`, `HandReach`), the prompt slot and pocket use (`LyudInventory`), ladders
(`World/LyudLadder.cpp`) and talking to people (`NpcDialogue.cpp`, `ANpcTalkDirector`). Nothing was built: there is no
engine in the cloud box (see "Must be seen in the engine"). Line numbers are `interact-1222-core`'s (`67035518`).

## The interactives, how often they are met, what failed

| # | Interactive | Met | Failed at round 1 (bar point, file:line) | Rank |
|---|---|---|---|---|
| 1 | **Getting up** off every `SitOn` seat (chairs, sofas, beds, benches, the diner's booths, trains, cabins) | often: every sit ends in one | (3) the body was put on its feet at once, only the eyes eased (`HeroCharacter.cpp:618-624` teleport, `StandEyeJump`); (4) silent: a seat knocked as he sat and said nothing as he rose (`LyudCityThings.cpp:972`, `LyudBenchSit.cpp:166` sit only) | 1 |
| 2 | **A drink from the pocket** (the diary's "Выпить": water, lemonade, kefir) | often: thirst and the shops | (4) silent: the hand raised the bottle and drank 4.5 s without a sound (`LyudInventory.cpp:1552`); (6) no cancel: the look and the walk held for ~8 s, Tab and Esc did nothing (`HeroReachComponent.cpp:401` has no way out); (1) nothing said how to stop | 2 |
| 3 | **Talking to people** (E on a resident, a club regular, the owner) | very often | (3) the view stayed where it was, often on the speaker's shoulder or past him (`NpcDialogue.cpp:964` starts the talk, no turn); (6) the only ways out were E to the last line or walking off; the voice was cut mid-word with a click (`:1046` `Stop`); (1) another system's line (a bench's, a stall's) stayed up under a talk offer while E talked (`Tick` never touches the slot); a talk could begin with the hand at the lips, the look locked away from the face (`:745` `NoNewTalk`) | 3 |
| 4 | **`ASwingDoor`** (the club's blast door and the hall's partition) | daily, every club visit | (1) E and its line anywhere in the 2.4 x 3 m `Zone`, also looking away along the wall (`SwingDoor.cpp:103`); (2) the hand never went out: the handle is the Zone's edge, 1.2 m away, past `TouchToward`'s reach (`LyudDoor.cpp:364`) | 4 |
| 5 | **Lifts and stair links** (26 lift doors of 43 links) | a few times an hour in the towers | (4) only the act's sound (3 of 26 lift doors have one, the capsule's is a bicycle freewheel); a lift could not be told from a stair in the data (round 1, "weaknesses left"); (8) the stops' chooser stayed in the old language after a switch (`LyudCityThings.cpp:4836` written once) | 5 |
| 6 | **The computer chair** (`AHeroSeat`, ATON OS) | daily | (3) getting up was a dip to black, not a camera move (`HeroSeat.cpp:173`); (4) silent sit and stand | 6 |
| 7 | **Ladders** | rare (Europa) | (3) the climb ran at full speed from the first frame and stopped dead (`LyudLadder.cpp:505`) | 7 |
| 8 | **Wardrobes, cupboards, drawers, windows** | very often | (5) nothing moves; see "Moving parts" below: not fixable without new meshes | 8 (left) |
| 9 | **Pocket use, other kinds** | rare | `Use` on a worn thing ran the eating path: brought to the mouth three times and taken as "eaten" (`LyudInventory.cpp:1476` lets `Wear` through) | 9 |

What already met the bar and was left alone: eating from the pocket (food comes into the hand and is bitten there by
`ULyudFoodSubsystem` with its own bite, chew and swallow pools; not this area's code), the doors' swing, sounds and line,
the city things' touch and their prompt rule, the bench's line, the curtain, the ladder's line and grip sounds, every
save and load path touched here (nothing new is saved: the glide, the turn, the cut and the lift's sounds are a few
seconds long and are dropped by a load).

## Moving parts of wardrobes, cupboards, drawers and windows (target 4)

Checked `blender/city/interior_kit.py` (`wardrobe` :1354, `filing_cabinet` :1375, `bedside_table`, `kitchen_unit` :2011,
the shop and office pieces) and the city kit (`citykit.py`, `buildings/`). Every piece is built into one `Mesh` and
`done()` (:466) appends it to the building's `B.detail`, which is exported as the building's single detail mesh. No door
leaf, drawer or sash exists as a mesh, a socket or a named part, and no sash exists at all (no `sash` anywhere under
`blender/city`). In the game a thing is a point with acts (`interiors.json`: `ue`, `yaw`, `props`), with no geometry of its
own. A part cannot be made a separate component from existing data: a drawn door would have to be cut out of the merged
mesh, or an extra leaf would be drawn over the baked one, so there would be two doors. **Left as it is.** It needs the
kit to emit the leaves and drawers as their own pieces with a hinge pivot (per-piece `B.parts`), an export of those, and
an import. The hand and the sounds still answer (round 1).

## Fixes made (one commit each, in order)

1. **Hero: getting up, the body rises and steps off the seat** on an eased curve. The capsule is still put on its feet
   at once, because it has to walk and collide. The visible mesh, and with it the eyes and the shadow, lags behind it
   and closes the gap over 0.45 s. The hips come up first (eased out), the step forward comes after (eased in and
   out). The two points are kept in the seat base's frame, so a moving car or cabin is not left behind. The step is let
   go when he crouches, mounts a bike, sits again, or is moved more than 1.6 m. A far exit (more than 1.2 m) is still a
   cut, which the eyes ease out of.
2. **Inventory: a drink from the pocket**
   - Four swallows over the drink (`food_swallow`, imported, one-shot, at the lips).
   - A glass knock as the bottle comes out of the pocket (`rest_glass`, 0.2).
   - Tab or Esc, or the menu opening, cuts it short (`UHeroReachComponent::CutShort`). At the lips, the sip ends where it
     is. On the way up, the bottle comes back down once the fingers have it.
   - A cut drink with more than 40 % left goes back into the pocket and does not count as drunk (no "eat" sent, no empty
     bottle).
   - The line "Tab — хватит пить" / "Tab — stop drinking" / "Tab — 飲むのをやめる" (`ui.inventory.drink_stop`) follows
     the prompt rule and goes when the bottle comes down.
3. **Doors: `ASwingDoor` answers E and shows its line only while he looks at the door.** That means a leaf where it
   stands now, or into the doorway's opening (a slab across the Zone's middle). From inside the opening it counts only
   when he looks through it. It works from in or near the Zone. Its own ray helper sits in a named namespace (unity
   build), and the leaf list is a kept static as the base's is.
4. **City: lift cars are told from stairs in the data** (`FModel::IsLiftCar`): a chooser of two or more stops, or a door
   whose own id says `lift`. The ride plays `lift_doors` and `lift_start` as the screen goes black, and `lift_ding` and
   `lift_doors` at the other floor. These are the cable car station lift's imported one-shots. `lift_hum` is a loop and
   is not used. citysim's new check: 27 lift car doors and 16 stairs and ladders, with no stair taken for a car.
5. **Talk:**
   - The view eases to the speaker's face over 0.3 to 0.6 s. The pitch is kept between -40 and 35. A face within 4
     degrees is left as it is. The turn stops if a reach or seat takes the look.
   - Esc ends a talk.
   - When a talk is offered or going on and another system's line is up, the director takes that line once. It then
     says what E does there (talk, next or end) and gives the line back when the talk is over. A system that keeps
     re-setting its line is not fought over. Language switches follow the prompt rule.
6. **Hero seat: getting up from the computer, the view blends back from the screen to his eyes.** A still camera is
   spawned where the sequence left the view and blends to the pawn over 0.7 s (ease in and out). It removes itself 1.5 s
   later. With no view to blend from, the old dip to black is kept.
7. **Seats: getting up off a town chair, sofa, bed or bench, the seat lets go of his weight.** The sound is quieter than
   the sit (wood 0.14 to 0.16, cloth 0.25). It does not play when the pawn went (a bird, a load).
8. **Ladder: the climb starts and stops on the rungs over a fifth of a second** (`ClimbPace`). He does not drift over
   the top or off the bottom when the key is let go. The floor and the top behave as before when the key is held.
9. **Doors: the swing doors' hand goes to the leaf's nearest point** at handle height, not to the Zone's far edge.
10. **Hero: a stand-up step cut short by a teleport in the same frame** (a station's arrival right after `StandUp`) is
    let go in `CalcCamera`, before the eyes are read from it.
11. **City: the lift's stops chooser is written again in the new language** when the language is switched while it is
    up.
12. **Talk: no talk begins while the hand's move holds the look and the walk** (a bottle at the lips, a thing being
    picked up).
13. **Talk: a voice line ends with a 0.18 s fade** instead of being cut mid-word, when the talk moves on, ends, or he
    walks off.
14. **Talk: the box's hint says Esc leaves.** `ui.talk.next` reads "E дальше · Esc уйти" in ru, with its en and ja.
15. **Hero seat: the computer chair knocks softly as he sits down and gets up.** It does not play on a load.
16. **Inventory: using a worn thing puts it on instead of eating it.**
17. **Hero: the standing eye point is not learnt from the body while it is still stepping off a seat.** Things placed
    by `StandingEyeLocation` would have followed the lag.
18. **Docs:** `doors.md` (the swing doors' rule), `city_interiors.md` (the lift cars' sounds, the chooser's language).

Perf: nothing new allocates per frame.
- The stand-up step writes one mesh relative location a frame for 0.45 s after a stand, and nothing otherwise.
- The talk turn is a few floats in a tick that already runs.
- The swing door's look test uses a kept static list, as the base's does.
- The drink's sounds are four one-shots in eight seconds.
- The lift's are four one-shots a ride.
- `UpdatePrompt` writes the slot only when the line changes.

No new tick, no render-state churn, no MIDs.

One file outside the list was touched, by one line: `Bikes/HeroBike.cpp` calls `AHeroCharacter::SettleStandUp()` before
it records the mesh's rest transform. Mounting within 0.45 s of getting up would otherwise keep the step's offset for
the whole ride.

## Suites

- `bash tools/citysim/run.sh`: 762 passed, 0 failed (761 before, plus the new storey links check).
- `python3 tools/check_localization.py`: 3 languages, 31754 keys, 11 problems. All 11 are missing icon pictures that
  were missing before.
- `python3 tools/check_unity_names.py`: 335 files, 0 duplicated names, 0 shadowed variables.
- `python3 tools/check_data.py`: 1 problem (37 items without icon textures), the same as before.
- `bash tools/atonsim/run.sh`: 0 problems. `bash tools/audiosim/run.sh`: all passed. `bash tools/questsim/run.sh`: all ok.
- `python3 tools/city/silent_sounds_audit.py`: every pool used here (`food_swallow`, `rest_glass`, `lift_doors`,
  `lift_start`, `lift_ding`, `sail_bump_wood`, `sheets_rustle`→`sail_sail_roll`) is imported, or is an alias of an
  imported one-shot.

## Weaknesses left

- **Wardrobe doors, drawers, cupboard doors and window sashes don't move.** There are no separate parts (see above).
  It needs kit and export work, then an import.
- **The strip curtain is silent.** No imported one-shot sounds like PVC strips. `sail_sail_roll` lasts 2.5 s, and the
  halyard slap is a rope on a mast. It needs its own short sound.
- **Getting up is drawn behind the capsule, not driven by it.** For 0.45 s the collision is already on the floor where
  the body has not yet arrived. A doorway or a person right in front of the seat meets the capsule first. A real
  root-motion stand would need a stand-up clip.
- **The lift's hum is not heard.** The black lasts only 0.7 s. A longer ride with `lift_hum` through `AttachLoop` would
  need the ride's 20 game seconds to be felt on screen.
- **Talk turn is mouse-overruling** for its 0.3 to 0.6 s, as every eased view turn in the game is.
- **A cut drink comes back full.** The bottle goes back into the pocket as it was and the sip is forgotten. A level per
  item (as `Started` keeps for food) would need a save field.
- **The ladder is still let go with Space only** (on purpose, as in round 1).

## Must be seen in the engine

Build on the Mac first (Development Editor). Then, in `Lvl_Scene01` or the town (`tools/play.sh`), with `lyud.Language`
`ru`, `en` and `ja` in turn:

| Fix | Where | What to do | What should happen |
|---|---|---|---|
| 1, 10, 17 Stand-up step | any chair or bench (`interiors.sit_nearest`, `lyud.Bench.Sit`) | sit, then W, or Space | the body comes up off the cushion and steps forward over about half a second, and the view rises and moves with it. There is no jump, no slide and no double move of the view. Sit on a train seat (`Railway`) while it moves and get up: the same, and the body is not left behind. Get up and press C at once: he crouches cleanly. Get up and E a bike at once: on the bike the body sits right, and after getting off it the body stands on the capsule |
| 1 far exit | the diner's booth (aisle exit) | Space | a cut to the aisle, with the eyes easing in from where they were (as round 1) |
| 2 Drink | have a water (`Inventory.Add water` or buy one), Tab, the diary's "Выпить" | watch, then do it again and press Tab while the bottle rises, and again at the lips | a glass knock as it comes out, then the hand to the mouth and the bottle tipping. There are four soft swallows, and the line "Tab — хватит пить" is shown. Tab on the way up: the fingers close, the bottle comes down, the water is still in the pocket. Tab at the lips: one swallow, the bottle tips back, and it is still in the pocket if under ~60 % was drunk. Esc does the same. The look and walk come back after the stow |
| 3, 9 Swing door | the club's blast door and partition | stand in the doorway looking along the wall; look at the leaf; look through the opening; E | the line shows and E works only while looking at a leaf or through the opening. Looking along the wall from inside the opening: no line, no E. The right hand goes to the leaf's edge near him |
| 4 Lifts | the unite block (`interiors.lift_nearest`), the capsule towers, Serpentine's cores, then a stair link (the Duboviks' cube, P-T2H1 `stair_g`) and a lifeguard ladder | ride each | the lift: doors running and a motor starting as it goes black, and a ding with the doors opening on arrival. The stair and the ladder: only their act's sound, no ding |
| 5, 12, 13, 14 Talk | any resident, a club regular | stand off to one side so he is near the edge of the view; E; E; Esc; switch language mid-talk; a bench beside a resident | the view turns softly onto the face. E moves the talk on, and the voice fades out briefly instead of clicking. Esc ends the talk and the box goes. The hint reads "E дальше Esc уйти". A language switch rewrites the box, the label and the line at once. At a bench with a resident in front: the bottom line reads "[E] Поговорить" while E would talk, and the bench's line comes back when he looks away. With a bottle at the lips, no talk starts |
| 6, 15 Computer | the club's chair | E to sit, then "Встать из-за компьютера" | a soft knock as he sits. Standing up, the view leans back from the screen to his eyes over ~0.7 s, with no dip to black, and there is a quieter knock |
| 7 Seat sounds | a wooden chair, a sofa, a bench | sit, get up | a knock or a rustle as he sits, and a quieter one as he gets up. Nothing plays on F9 load |
| 8 Ladder | `lyud.Ladder.Spawn 8 120` | hold W, let go, tap W | the climb gathers speed and slows over a fifth of a second. He stops on the rung, not dead. A tap moves him a little. At the top with W held he steps off. Let go of W near the top: he stays on the ladder. At the bottom with S he steps off |
| 11 Lift chooser | the wave tower's ground lift (several stops) | E, then change language in the menu while it is up | the chooser's title, stops and keys switch language |
| 16 Wear | `Inventory.Use <a wearable id>` | — | it is put on, not raised to the mouth |
| Save/load | seated, then F5; get up; F9 | — | as before: up from the seat at its stand spot, with no step offset left on the body and no line left over |
