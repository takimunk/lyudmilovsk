# People spacing: the cable car's station halls

The owner: the residents "all stand inside one another". In the seven station halls (`ALyudStationHall`,
`Private/Transport/LyudStationHall.cpp`) the passengers who walk (a step up the counter's line, the served one off to a
table with the cup) went in a straight line from their spot to the new one (`TickWalks`, a lerp): through the seated
people, the tables, the queue, each other, and (the hall is a ring round the tower's railed stairwell, halls.py) straight
across the stairwell when the table was on the other side. Finding 5 of `engine.md`. Branch `people-spacing2-hall` (from
`people-spacing`). Not compiled here: the Mac thread builds it.

## What changed

**`Private/Transport/HallWalk.h/.cpp`** (new, plain C++, namespace `LyudHallWalk`; tested by `tools/hallwalk`):

- `LoadLayout`: the hall's floor from its own data, in the station frame. The room's wall from `vestibules.json`
  `room` (circle in its box; the wing a box), pushed out behind whatever stands against it (`FitWalls`: the halls'
  walls come from the vestibule model, the Aton hall's seats stand 40 cm past `room.box`); the stairwell's opening
  (`floor_hole` + the 12 cm railing), kept 22 cm off any place (Aton's diagram spot is at the opening's edge). The
  furniture as discs and boxes with interior_kit's sizes: every seat and chair, the cafe tables found from their chairs
  (55 cm in front), the standing tables from their spots (70 cm), the magazine rack from the reading spot, the counter
  from the barista's and the customer's places (0.6 x 2.0 m; Aton's lobby coffee bar 2.3 m), the attendant's desk
  (76 cm in front of her), the planters, the vestibule's kept pieces (vending, stove, amber case, aquarium), the route
  diagram's stele (16 x 270 cm). Aton's lost and found shelf is added when the front door is built (`AddObstacle`).
- `FNav::Build`: a 10 cm grid of the floor (8x8 to 12x12 m: 7-15 k cells) with each cell's clearance (cm to the nearest
  furniture or wall, two chamfer passes). The only allocation, once per hall at load (and again for Aton's shelf).
- `FNav::Plan` (A*, slightly weighted): round the furniture (cells under 18 cm clearance closed, under 34 cm dearer) and
  round the people standing and sitting (closed within 46 cm, a seated person's knees within 32 cm, dearer to 74 cm);
  the last 46 cm to a seat may pass furniture as near as it takes (a table chair's sit-down point is at the table).
  Then pulled straight where the floor is as clear as the route was. At most 32 corners kept.
- `FNav::Step`, every frame, each walker in turn among everyone (they see where the walkers before them went this
  frame): slows behind someone going its way (0.75 m back, at their pace); for someone coming the other way keeps to
  the right (or away from the side they are on); waits at a crossing for the one who started first; goes round a
  newcomer standing in the way. Then a hard rule: a step that would bring it nearer than 44 cm to anybody (30 cm to a
  seated person's knees) and closer than it is is not taken; turns of 30-90 degrees are tried, then a slower step, then
  it stops. Held up 0.8 s: a new route round whoever holds it up; 1.5 s face to face with one who walked first: a step
  back; 2.5 s: the later walker steps aside into a free spot off the other's route and waits 2 s; it arrives only when
  nobody is on the place or in the way of sitting down there (the seat, the knees).
- `MaxWalkers` 16, `MaxBodies` 96 in fixed arrays and reserved vectors: **no allocation per frame or per route**
  (the test counts `operator new` inside every `Step` and `Plan`: 0). At most 2 new routes per hall per frame.

**`ALyudStationHall`** (`LyudStationHall.cpp/.h`):

- `Setup` builds the hall's `Nav` (a `TPimplPtr<LyudHallWalk::FNav>`; halls.json and vestibules.json read once as UTF-8
  text for the plain C++ reader `People/MiniJson.h`, as `CablewaySim.cpp` does). A standing place within 50 cm of another
  place, or in the furniture, is left out (two of the data's: **Mayak's** railing spot 36 cm from its diagram spot,
  **Zenit's** railing spot (238, -297) inside the attendant's desk; two people stood in each other there).
- `BuildLine` also wants 28 cm of the walkers' floor's clearance for the line's spots.
- `StartWalk` starts (or, already walking, re-routes) the person's walker; `TickWalks` steps them and drives the body at
  the walker's point and facing (`Walk` above 8 cm/s, else `Stand`), the floor's height from start to place by the way
  gone. The seat's sit-down point 30 cm in front of the seat (`WalkEnd`), the sit-down clip as before.
- `FillWalkBodies`: everyone with a body (walkers where they are, the rest at their places, the seated ones' knees), and
  the hero when he is in the hall (kept off like anybody standing; he is never moved).
- `StepLine`: the served front goes to the nearest free place (a table first) **that can be got to** (`CanWalkTo`, a
  route looked for; three tried), else out to the platform when unseen as before.
- A walker held up for 8 s (`StuckSeconds`) gets another free place it can get to (four routes tried); none for 16 s and
  unseen: out to the platform (as the churn does). The counter's line never does.
- `PickSlot` and the station life's joining the line: nobody appears on a place a walker is passing (90 cm).
- Console: `lyud.Transport.HallWalk 0|1` (0: the old straight walk, to compare), `lyud.Transport.HallWalkDebug 1`
  (each walker's route green, red while held up, a yellow 22 cm circle round them), `Transport.Hall [station]` now ends
  with `walkers: N walking, R routes (F none), A stepped aside, floor K furniture`.

## Tests (`tools/hallwalk/run.sh`, in `tools/run_all_suites.sh` as `hallwalk.test`)

Built with `-Wall -Wextra -Wshadow -Woverloaded-virtual -Werror`. `layout` checks each hall's floor: every place
reachable from the counter's line, none outside the room, the places' nearest pair, the platform's waiting spots.
`test` runs each hall's life at 60 Hz for 120 s per trial (6 trials a hall by default; `run.sh test 30` for more): the
staff, 45-90 % of the places taken, the line full, the line stepping up every 0.5 s, the front served after 3-8 s and off
to one of the near free places, a newcomer joining the line every 4-10 s, a standing passenger crossing the hall to a
random free place every 1.5-4.5 s, someone leaving now and then. Every frame, every walker's distance to everyone.

`tools/hallwalk/run.sh test 30` (7162 walks):

| hall | walks | nearest person | nearest knees | furniture | under 40 cm | in the stairwell | stuck | old straight line through someone or something |
|---|---|---|---|---|---|---|---|---|
| arches (Amber) | 1076 | 44.0 cm | 30.0 | 15 | 0 | 0 | 0 | 162 |
| dome (Academ) | 1074 | 44.0 | 30.0 | 15 | 0 | 0 | 0 | 374 |
| folded (Horizon) | 880 | 44.0 | 31.1 | 15 | 0 | 0 | 0 | 297 |
| lantern (Mayak) | 1433 | 44.0 | 30.0 | 15 | 0 | 0 | 0 | 517 |
| saucer (Zenit) | 1031 | 44.0 | 30.4 | 15 | 0 | 0 | 0 | 358 |
| star (Polar) | 706 | 44.0 | 30.2 | 15 | 0 | 0 | 0 | 122 |
| wing (Aton) | 962 | 44.0 | 34.7 | 15 | 0 | 0 | 0 | 372 |

No walker within 40 cm of anybody (nearest 44.0 cm, the rule); none in the stairwell or out of the room; none stuck
(a few dozen stepped aside or went to another place); "furniture" is the nearest a walker's centre came to furniture
away from its first and last steps. The last column is the same walks done the old way: a straight line from start to
place passing within 30 cm of someone, or leaving the floor (the stairwell): 30 % of them.

Cost (`run.sh bench`): a walker's frame 0.3-0.9 us, a route 90-250 us (a failed one, the whole floor looked at, the
dearest). A hall has a handful of walkers at most; routes come at a walk's start, once a second for a held-up walker,
at most 2 per hall per frame. Flat: no allocation, no growth with time.

**The platforms' waiting spots** (`LyudTransport.cpp` `RiderPose`, 8 spots per line in our branch): on deck 0
(`ALyudCableway::WaitSpot`: x stop_x +-90/160, y +-(edge - 110), edge = track_gap/2 - 1.05 m) they are 930-1090 cm off
the line's middle, outside every hall's room (radius 390-586 cm) and 394-538 cm from the nearest hall place; their
nearest pair is 70 cm. The hall and the platform never share a spot. (Assumed: the hall's frame is deck 0's, as
`PlaceVestibule` puts it; Zenit's second deck is up the tower, a level the hall's people are not drawn at.)

## What the Mac must look at

Build first. New files `Private/Transport/HallWalk.h/.cpp` (std only; `#include "../People/MiniJson.h"`). Watch for:

- `TPimplPtr<LyudHallWalk::FNav> Nav` in the UCLASS (forward-declared `namespace LyudHallWalk { class FNav; }`,
  `Templates/PimplPtr.h`): the same pattern as `ULyudTransportSubsystem::Net`; `MakePimpl` in `Setup`.
- `Nav->` in const members (`WalkerNear`, `Report`): the const `Walker()`, `Layout()`, `IsBuilt()`.
- MSVC's C4458 (a local hiding a member) was looked for by hand: none in the new code.
- `DrawDebugHelpers.h` (`DrawDebugLine`, `DrawDebugCircle`): compiled out in Shipping as everywhere.
- `TickWalks` takes the camera now (`Cam`, `Look`): its only caller is `Tick`.

Then in the game (dev panel F7 or the console; `lyud.Birds.Time <h> [m]` sets the clock):

1. **The morning line at Aton** (front door: the queue, the coffee bar, the lost and found shelf added to the floor):
   `Dev.Do transport.aton`, `lyud.Birds.Time 7 40`, walk into the hall. `lyud.Transport.HallWalkDebug 1`. Watch the
   line step up (85 cm) and the served one walk off with the cup: round the queue (not through the ones behind them),
   round the seated, never through the stairwell's railing. `Transport.Hall 0` (Aton is station 0; the report's last
   part gives the walkers' numbers). Stand in the walker's way: they stop, go round, or step aside, never through you.
2. **Zenit at the evening rush** (saucer: the longest walks, the cafe across the ring from the buffet):
   `Dev.Do transport.zenit`, `lyud.Birds.Time 17 30`. The served walk from the buffet round the ring to the cafe tables a
   quarter of the way round: their routes bend round the stairwell. The railing spot by the attendant's desk is gone (nobody stands
   in the desk).
3. **Amber at 8:00** (arches: four in the line, the rail-back seats facing the attendant's desk 60 cm off): a served one
   should not try for the middle seat of that row while both its neighbours sit (no route: another place is chosen).
4. **Mayak at lunch** (`Dev.Do transport.mayak`, `lyud.Birds.Time 12 30`): the railing spot by the diagram (36 cm off)
   is gone; the cafe corner behind the stove.
5. **Compare**: `lyud.Transport.HallWalk 0` brings back the straight walks (through people and the stairwell); `1` again.
6. **Look for**: a walker turning on the spot (jitter) when two meet in the narrow ring (Polar: 76 cm between the railing
   and its cafe table); the walk clip's speed against the walker's (it slows to 0.75 m behind another, stands
   while held up: `Stand`, not walking on the spot); the sit-down from the point in front of the seat; `stat unit` with
   a full hall (nothing should show: by the bench, well under 0.3 ms a frame for the walkers and their routes).
7. Pass on the numbers: `Transport.Hall` in each hall after a few minutes of rush (routes, none, stepped aside).

## Left as it was

- The walks are only the line's step-ups and the served passenger's walk to a place: people still appear on and vanish
  from their places out of the player's sight (the churn, the station life); nobody walks in from the stair or out to
  the platform door (there is no walk for that in the hall yet).
- The hero is only kept off: a walker gives way to him; he walks through standing people as before (his capsule
  ignores the hall's bodies).
- A seated person's knees come within 30 cm of a walker by design (squeezing past a sitter's knees, the knees' point is
  30 cm in front of the seat); a walker never comes nearer than 44 cm to the person themselves.
