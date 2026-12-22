# Interactives audit: doors, the town's things, seats, the hand, ladders (2026-12-22)

Branch `interact-1222-core` from main `1659d118`. Scope: doors (`Private/Doors/`, `SwingDoor.cpp`, `CurtainPusher.cpp`),
the town's things (`Private/City/LyudCityThings.cpp`: open, take, sit, lie, switches, taps, windows, mailboxes, lifts),
the public benches (`City/LyudBenchSit.cpp`), the hero's chair and computer (`HeroSeat.cpp`, `AtonComputer.cpp`), the hand
(`HeroReachComponent.cpp`, `HandReach.cpp`), the prompt slot (`LyudInventory.cpp/.h`, logic only), ladders
(`World/LyudLadder.cpp`). Shops, food, vending, smoking, the restaurant, rides, transport, books and instruments belong to
other threads and were not touched. Nothing here was built: there is no engine in the cloud box (see "Must be seen in the
engine").

The bar each interactive was held to: (1) a prompt naming the action in ru/en/ja that follows the prompt rule and the
E gates; (2) the hand reaches and grips; (3) easing, not snapping; (4) a sound on use; (5) a visible response; (6) a clean
cancel and exit; (7) the right state after save and load; (8) all three languages. Plus the perf rule (no per-frame
allocations or render-state churn, tick only while animating).

## The interactives, how often they are met, what failed

Line numbers are main's (`1659d118`). "Met" is a rough estimate for an ordinary hour of play in town.

| # | Interactive | Met | Failed at main | Rank |
|---|---|---|---|---|
| 1 | **Doors** (`ALyudDoor`, every building's doorways; `ASwingDoor`, the club's blast door and partition) | constantly: tens an hour, every interior | (1) no prompt at all: E worked blind (`LyudDoor.cpp` has no `SetPrompt`); (2) no hand (`LyudDoor.cpp:897` only toggles); (3) leaves at constant speed (`LyudDoor.cpp:434` `FInterpConstantTo` straight into `ApplyOpenness`); (4) silent: `OpenSound`/`ShutSound`/`LockedSound` are set by no level, builder or script (`LyudDoor.cpp:201`, `Play` of null); perf: `DoorInView` walks every door with ray tests for each of ~30 callers a frame (`LyudDoor.cpp:263`), and `HeroFreeForDoor` searched components (`:100`) | 1 |
| 2 | **The town's things, standing** (switches, windows, vents, balcony doors, taps, mailboxes, wardrobes, cupboards, kettles, photos, notes, knocks, lift doors) | very often: every room has several | (1) E ran the thing whatever line held the slot (`LyudCityThings.cpp:2140`, no `PromptAllows`); (1) offered and run while climbing a ladder (`:2124` checks bikes, not rungs); (2) the hand never moves for any of them; (4) a window's open and shut both played the restaurant door, whose closing thud lands a second into an opening (`:2662`); (5) windows are not drawn open (no sash) | 2 |
| 3 | **The town's seats and beds** (chairs, stools, sofas, benches indoors, school desks, the reading pods, hotel and sanatorium beds) | often: every visit that sits, reads, eats, watches | (3) the body jumped onto the cushion and spun round (`HeroCharacter.cpp:565`/`KeepSeated`, while the pose eased in over 0.55 s), the view snapped to the seat's yaw and the look cone clamped it to its edge in one frame (`LyudCityThings.cpp:950`); getting up the eyes jumped forward (`HeroCharacter.cpp:610`); (4) silent sit | 3 |
| 4 | **Public benches** (promenade, park, squares) | often outdoors | (3) the view snapped (`LyudBenchSit.cpp:158`), the body jumped (as 3); (4) silent; (1)/(6) seated without a book the line was empty, nothing said how to get up (`:264`) | 4 |
| 5 | **Prompt slot** (`ULyudInventoryUI`) | every offer | a line whose owner was destroyed without clearing it stayed up until some other offer took the slot (`LyudInventory.cpp:1328` clears a stale line only when somebody calls `SetPrompt`) | 5 |
| 6 | **The hero's chair and ATON computer** (the club, every day's start) | daily, a few times | (1) E sat him down whatever line held the slot (`HeroSeat.cpp:90`); (3)/(6) standing up cut the view from the screen to the eyes in one frame (`HeroSeat.cpp:173` `Stop`) | 6 |
| 7 | **The strip curtain** (`ACurtainPusher`, the club's doorway) | every pass through the club door | (3) the strips stuck to the body's exact place and stopped dead with it (`CurtainPusher.cpp:81`); two people crossing traded slots; perf: ticked every frame with nobody near | 7 |
| 8 | **Ladders** (Europa's hatch and shafts, `lyud.Ladder.Spawn`) | rare (Europa) | (1) offered while leading a bike: one E mounted the bike and climbed (`LyudLadder.cpp:636`); (1)/(6) on the rungs nothing said the keys (the grab's line went, `:586`); (3) the body's weight on the rungs ran linear (`:309`, `:360`) | 8 |
| 9 | **The hand** (`UHeroReachComponent`) | under all of the above | no short "touch" (press, grip, back) existed: only Pick/Take/Drink/Eat (which lock look and move) and holds set every frame by their owner | (enabler) |

What already met the bar and was left alone: the doors' save (`bOpen`, `bLocked`, the NPC passage, settling a door saved
waiting on a body in its sweep), the NPCs' door use, the seats' save and recovery (`ResetHeroState`, `RecoverFromSeat`),
lying (its pillow camera blends in 1.6 s and back in 0.5 s), the lift's fade, the ladder's own save spot and grip sounds,
the bench's and the city things' prompt rule (first appearance, free slot, language), every prompt key's three languages
(`check_localization.py`: only icon pictures missing, not in scope).

## Fixes made (one commit each, in order)

1. **Hand: `Touch` / `TouchToward`.** A short eased reach to press or grip a point in the world: an override in the look's
   frame set every frame (so it stays on the thing while the head turns), refused when the hand is not free (a reach, a
   hold, another override, the bars or rungs), giving way at once when one comes. The enabler for 6 and 9.
2. **Doors: eased swing.** `DoorSwingEase` (ease-in-out) between the openness and the leaves; openness still runs at
   `SwingSpeed`, so `IsPassable`, the sweep and the save are unchanged.
3. **Doors: sounds.** `OpenPool` / `ShutPool` / `LockedPool` (existing pools: a latch, the leaf meeting the frame, a knock)
   play when the `USoundBase` properties are unset; `ASwingDoor` takes the hatch sounds.
4. **Doors: `DoorInView` once a frame.** Cached for the same frame, pawn, eye and view rotation (a destroyed door is looked
   for again); `HeroFreeForDoor` uses the hero's remembered climber.
5. **Doors: the prompt.** `ui.door.open` / `close` / `locked` (ru/en/ja), by the prompt rule, hidden while a talk has the E,
   cleared with the world. (Commit 17 made its words read like the town's other lines.)
6. **Doors: the hand takes the handle.** `ALyudDoor::GetHandleLocation` (the lever on his side of the leaf nearer him,
   where the leaf is now), else the doorway's middle at handle height; a locked handle is tried the same way.
7. **City things: `PromptAllows` on E.**
8. **City things: nothing offered on a ladder.**
9. **City things: the hand goes to the thing** (`TouchThing`: fingers nearly straight for a switch, closed on a latch, tap or
   handle; within an arm, hand free; not seats, games, shows, counters talked across, console runs).
10. **City things: eased view into a seat** (0.5 s smoothstep, the short way round; the look cone set when it is there).
11. **Seats: the body glides onto the seat and turns round with the sit** (`AHeroCharacter::SitOn`/`KeepSeated`, 0.45 s;
    a seat farther than 2.2 m is still taken at once; leaning ride seats unchanged). Every `SitOn` seat gets it.
12. **Benches: eased view, a sound, how to get up** (`ui.bench.up`, ru/en/ja).
13. **City things: a sound as he sits or lies** (wood for chairs, cloth for beds, sofas, armchairs).
14. **Hero seat: `PromptAllows` on E.**
15. **Hero seat: getting up from the computer comes up from a short fade** (only when the seat ends the sequence itself).
16. **Ladder: the climbing line** (`ui.ladder.on`, ru/en/ja).
17. **Ladder: not offered while leading a bike.**
18. **Curtain: damped pushers, stable slots, idle ticks at 5 Hz.**
19. **Ladder: eased weight onto and off the rungs** (smoothstep of the pose weight; the climb and sounds read the raw one).
20. **City things: the window's sounds** (a latch opening, the sash's knock shutting).
21. **Doors: the line's words** match the interiors' "E — ..." form.
22. **Seats: getting up, the view eases after the body** (the eyes' jump fades over 0.35 s in `CalcCamera`).
23. **Prompt: a stale line is taken off** (`ULyudInventoryUI::Tick`, one weak-pointer check a frame).
24. **Docs** (doors.md, ladders.md, city_interiors.md).

Perf: nothing new allocates per frame (the touch and the view turns are a few floats; the door prompt is written only when
it changes; `DoorInView` now costs less, not more; the curtain ticks less). No render state is touched per frame beyond the
door leaves' rotations that already moved while swinging.

## Suites

- `bash tools/citysim/run.sh`: 761 passed, 0 failed.
- `python3 tools/check_localization.py`: 3 languages, 31753 keys, 11 problems, all missing icon pictures that were missing
  before (none of this pass's keys).
- `python3 tools/check_unity_names.py`: 335 files, 0 duplicated names, 0 shadowed variables.
- `python3 tools/check_data.py`: 1 problem (37 items without icon textures: restaurant, cruise, kites; not touched here).
- There is no offline door or ladder suite; `Door.SelfTest` (`unreal/scripts/test_doors.sh`) and
  `EUROPATEST_ONLY=moon unreal/scripts/test_europa.sh` need the editor on the Mac.

## Top weaknesses left

- **Windows are not drawn open**: no sash moves (needs the Blender kit and the importer). The hand and the sounds answer,
  the room's air changes, the glass stays where it was.
- **Getting up is eased for the eyes only**: the body is still put on its feet at once (it has to walk and collide); a short
  root glide out with movement held would read better.
- **Drawers, wardrobe and cupboard doors don't move**: the town's things are points with acts, not hinged meshes; a lid or
  door that swings needs per-thing geometry.
- **Lifts and stair links** play only their act's sound (3 of 26 doors have one); a stair cannot be told from a lift door in
  the data, so no default ding was added.
- **The computer's stand-up** is a fade, not a camera blend: a real one needs the sit sequence to end on a camera cut track
  with an ease, or a Blueprint playing it backwards (`AAtonComputer::OnLeave`).
- **The ASwingDoor's E** still works anywhere in its zone (the old rule), so its line shows while he stands in the doorway
  looking away.
- The ladder still lets him go only with Space (E does not), on purpose: one stray E mid-shaft would drop him.

## Must be seen in the engine

Build on the Mac first (Development Editor). Then, in `Lvl_Scene01` or the town (`tools/play.sh`), with `lyud.Language`
`ru`, `en` and `ja` in turn:

| Fix | Where | What to do | What should happen |
|---|---|---|---|
| 1, 6 Hand on doors | any `ALyudDoor` indoors (a flat, the clinic) | stand 1 m from a shut door, look at it, E | the right hand goes to the lever on your side, fingers half closed, and back within half a second; the door opens. With a bun in the hand (eat something, keep it) the hand does not move, the door still opens. From 2 m: no reach. |
| 2 Eased swing | the same door | E, then E again | the leaf starts slowly off the latch, swings, slows into the stop; shutting slows into the frame; NPCs still walk through (`Door.SelfTest` passes) |
| 3 Sounds | the same; the club's blast door | open, shut, `lyud.Door.Lock <name> 1` and E | a latch click on opening, a wooden knock as it shuts, a knock on a locked one; the blast door plays the Europa hatch sounds. Effects slider in the menu turns them down |
| 4 DoorInView cache | anywhere with doors | `stat game`/Unreal Insights over a minute indoors | `ULyudDoorSubsystem` and the offers' ticks cost no more than main (less); `Door.SelfTest` passes |
| 5, 21 Door prompt | any door | look at it within 2.2 m; open it; lock one; switch language in the menu while looking | "E — открыть дверь" / "E — open the door" / "E：ドアを開ける", then "close", "Заперто/Locked/鍵がかかっている"; the line changes language at once; with a resident talking to you (talk offered) no door line; a bench or thing line beside a door gives way to the door's while the door is in view and comes back after |
| 7 City PromptAllows | a bench beside a city thing, or a thing next to a door | stand where the bench's line shows while a thing is also in view; E | only the bench (the line shown) acts |
| 8 Ladder and things | `lyud.Ladder.Spawn` beside a cupboard or switch | climb, look at the thing, E | nothing of the town's runs, no thing line on the rungs |
| 9 Hand on things | a flat with a switch, a tap, a window (P-T4H1, Lev Markovich's flat; `interiors.window_nearest`) | E on a switch, then on a window, a tap, the wardrobe | the hand goes out: flat fingers on the switch, closed on the latch and the tap; back after half a second; nothing when the thing is out of arm's reach |
| 10, 11, 13 Eased sit | any chair or sofa (`interiors.sit_nearest`, the library's pods) | stand in front of a chair facing it, E | the body steps back onto the seat and turns round over about half a second, the view turns with it (no spin in one frame), then the look is held in the seat's cone; a chair knocks softly, a sofa rustles. `lyud.City.Sit` from across the room still puts him there at once |
| 22 Eased stand | seated anywhere | W or Space | the view rises and moves forward off the seat over a third of a second instead of jumping |
| 12 Benches | the promenade's benches (`lyud.Bench.Sit`) | E — sit; without a library book | eased turn onto the bench's facing, a soft wooden knock, the line "Шаг или пробел — встать" / "A step or Space — get up" / its ja; with a book on loan the read line as before |
| 14 Hero seat E | the club's computer chair | stand in its box with another line up (a thing on the desk if any) and E | sits only while the chair's own line ("Сесть за компьютер") shows |
| 15 Computer stand-up | at the computer | ATON OS menu, "Встать из-за компьютера" | the view comes up from black over half a second at his eyes, not a hard cut |
| 16 Ladder line | Europa (`EUROPATEST_ONLY=moon`) or `lyud.Ladder.Spawn 8 120` | E to take hold | the line becomes "W/S — вверх/вниз, пробел — отпустить"; it goes when he steps off, lets go or reaches the floor |
| 17 Ladder and bike | a spawned ladder, lead a bike (R) up to it | look at the ladder | no ladder line; E mounts the bike only; R stands it, then the ladder is offered |
| 19 Ladder ease | the same | take hold and let go | hands and feet settle onto the rungs and back softly, no dead start or stop |
| 18 Curtain | the club's strip curtain | walk through, and with a resident walk through together | the strips give way and swing back a moment after you; two people crossing don't swap the push between them; with nobody near, `stat game` shows the actor ticking rarely |
| 20 Windows | any window thing (`interiors.window_nearest`) | E to open, E to shut | a latch click opening, the sash's knock shutting (not the restaurant door) |
| 23 Stale prompt | `Inventory.Prompt test` then nothing | — | (a check of a destroyed owner: open a door's line, then `lyud.Door.List` and destroy the door actor in the editor's outliner during PIE) the line goes the next frame |
| Save/load | seated, a door half open, on a ladder | F5 then F9 (or the menu's save/load) | as before: up from the seat at its stand spot, the door settled open or shut, off the ladder at its foot or top; no hand left in the air, no line left over |
