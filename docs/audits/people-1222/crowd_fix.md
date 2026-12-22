# Crowd fix: people standing in each other (people-1222, 2026-12-22)

Not built with UBT and not run in the engine. The engine-free sim was compiled and tested (tools/peoplesim). The PeopleLife.cpp/.h
part was only read through carefully.

## What was wrong (evidence; line numbers are HEAD 1c4f03a2d)

1. **Three people on one point at every standing spot.** Standing slots (`kind: stand`) carry `capacity: 3` in
   `Content/PeopleData/town_places.json`, and the loader default is the same (`PeopleSim.cpp:1705`,
   `Cap = Sl.Kind == "stand" ... ? 3`). A place with no slots gets one 8-person `stand` slot on its portal (`:933`, `:1721`).
   Every user of such a slot was put on the **same point**:
   - The way there ends on `To.Approach` (`WayToSlot` -> `OutdoorWay(From, To.Approach, Out)`, `:3574`; `OutdoorWay`
     sets `Out.back().P = To`, `:3624`).
   - `Arrive` does not move a standing person (`:5050-5080`).
   - A load or a clock jump snaps standers to `Sl.Approach` (`:3867`).
   - `SpotOf` (`:3485`) spreads only double beds and 2-seat benches.

   Sun Square's watch crowd uses `S-SQUARE-AUDIENCE`: 300 points on a 1.15 x 1.30 m grid, 3 to a point. That is what the B6
   renders show: rows of 3-deep piles. In the sim, at sun_day zenith +30 min, **489 of 532 standers were in pairs closer
   than 0.4 m, and the nearest pair was 0.00 m apart** (run.sh festcrowd, before the fix).
2. **No avoidance of any kind for drawn bodies.** `Present` drew each body exactly on the sim point
   (`PeopleLife.cpp:1498`, `FVector At = Loc;`). Nothing kept walkers out of each other or out of people standing.
   The trailer did not cause this. B6 only turned up `lyud.People.TownBodies 250` and the draw distances
   (`trailer/shots/B6_sun_people/job_take7.py`); the positions come from the game.
3. **Two seats per booth bench in the diner, 26 cm apart.** `blender/diner/building.py:689-693` makes two seats per bench
   (`for y in (YI_F + 0.3, BOOTH_Y - 0.25)`) on a bench that is only ~0.8 m long. `tools/people_map.py:1178-1181` copies
   them into `people_places.json` as 24 `booth_seat` slots of capacity 1. Seat reservation is correct
   (`FSlot::Free`), but two reserved seats 0.26 m apart still means two bodies in one another (D6 v2_3). The same kind of
   twin was found in two flats (`W2-D090`, `W3-D016`, `W3-D074`, `W4-D066`: two `kitchen_seat` on one point;
   `W3-D016`/`W3-D074`: an armchair on a bed's point).
   There is no double-booking bug in the reservation code: `run.sh test` "no slot ever holds more people than it has room
   for" stays 0.

## What changed

Sim (`Private/People/PeopleSim.cpp/.h`, engine-free):
- `FWorld::StandSpot(P, Slot)`: each user of a group standing point (stand, capacity 2+, outdoors, no reach/queue/ride
  seat) gets a spot of their own. The first stands on the point; the next two stand a step behind to either side; the
  rest stand beside and one row behind. All spots are level with the point or behind it, so nobody is pushed into the
  rail or the stage. Sizes scale with the room to the place's next point (`FSlot::RoomLat/RoomFwd`, 1.1-1.6 m, worked
  out in `StandRooms()` at Index), plus ±8 cm of per-person jitter so the rows don't look ruled. A spot counts as taken
  if another user stands, or is walking to, within 0.45 m of it.
  `Route` now ends the way on that spot, and the Snap in `Start` uses it too.
- `FWorld::MergeTwinSeats()` (at Index, runs once): two seated slots of one place closer than 0.42 m (|dz| < 0.3) are
  one seat. The later one is closed (capacity 0). A pair of the same kind keeps one seat at their middle, with its
  approach and the end of its way in moved along. A chair on a bed's point is closed; beds are never touched. 48 seats
  were closed:
  - the diner's 12: it now has 12 booth seats, one per bench, centred;
  - 4 kitchen chairs and 2 armchairs in flats (W2-D090, W3-D016, W3-D074, W4-D066);
  - 30 armchairs on berth points on the motor ship.
- `PeoplePursuits.cpp` (one condition): somebody walking to a bite on a **break from a duty** is no longer stopped for
  a chat on the way. That chat had made them set off for the same break twice in 4 minutes. The changed walking times
  exposed it in `run.sh test` ("same break twice", girl_b eat_diner), and it is a real loop.

Game (`Private/People/PeopleLife.cpp`, `Public/People/PeopleLife.h`; your LookAtPoint change kept):
- **`lyud.People.Separate 1`** (default on; 0 = A/B off) and `lyud.People.SeparateRadius 29` (cm, adult; a child gets
  0.72 of it).
  Bodies drawn on their feet outdoors are in scope: Stand/Look/Talk/Walk, Transit 0, not indoors, not off-grid, not on a
  ride seat, not with a bike. Each keeps an offset (cm) from its sim point:
  - `SepPush` pushes it out of whoever it overlaps among **last frame's** drawn bodies. They are found through a 1 m
    spatial hash: 1024 buckets in `SepHead`/`SepNext`, built in `SepBuild()` each frame.
  - Two standing people each take half of the overlap. A walker takes 85% against someone standing, who gives 15%.
    Two on the exact same point part along a fixed angle hashed from their ids.
  - A walker also looks 70 cm ahead and steps round whoever is in front, to the right unless the other is already on
    its right. Someone walking the same way ahead is ignored.
  - The offset grows at `min(1, 10·dt)` of the push per frame. It eases back to the sim point when nothing presses: a
    walker at 1.2/s, someone standing at 0.3/s. It is capped at 90 / 70 cm.
  - A body that has just appeared is pushed out at once.
  - The ground trace uses the offset point, so the feet stay on the ground.

  Cost: O(n) per frame (9-16 cells per body, n = drawn bodies, normally ≤ 48). There are no per-frame allocations after
  warm-up: `SepPrev`/`SepNow` are swapped and `Reset()` keeps their memory, and `SepOffset` only grows with the person id.
  Nothing touches the render state.
- **`lyud.People.Overlaps [cm]`**: logs how many people are drawn on their feet outdoors, how many pairs of them are
  closer than `cm` (45), and the nearest pair (keys).
- docs/people.md, "How it works": a paragraph "Nobody in anybody".

Tests: `tools/peoplesim/fest_people.h` (`run.sh festcrowd`) now checks:
- no two open seats of a place a hand apart;
- among the standers at the zenith and the concert, at most 2% of them in pairs closer than 0.4 m. After the fix it is
  ≤2 pairs of ~500 (nearest 0.38-0.43 m); one 0.01 m pair remains in the City Day jump, from the over-full fallback.

`peoplesim.cpp`: the "same break" failure message now names the activity and the gap.

## Sim test results (all with these changes)

- `run.sh festcrowd`: all ok.
  - Twin seats: 0 open pairs a hand apart.
  - Standers in pairs closer than 0.4 m: before 489/532, 425/490, 249/287 and 258/309 (nearest 0.00 m). After 2/527,
    0/484, 1/269 and 1/291.
- `run.sh test`: all ok. Before the PeoplePursuits fix, girl_b's break chat loop failed it.
- `run.sh cruise`, `wfair`, `pursuits_rules`, and `tools/mannersim/run.sh`: all ok.
- `run.sh promenade`: 1 FAIL, "a July Friday: the dancers are 15 to 45 ...". It fails the same way on HEAD without my
  changes, so it is not mine.
  The "benches fill" check is chaotic. It passed at 3938/2628 and 3689/2563 in two variants, and failed once at
  3017/2588 before the bOnBreak fix; it passes in the final run.

## How to check in the engine

Sun Square, the sun_day crowd (as in B6):
1. `Dev.TpAt 1634 91290` (the square, cm; or B6's view), then `lyud.Festival.Go sun_day zenith`, and wait ~50 s.
2. `lyud.People.Overlaps`. Expect a handful of pairs < 45 cm among ~48 drawn (residual pushes settle within ~1 s).
3. `lyud.People.Separate 0`, then `lyud.People.Overlaps`. The sim spread alone still keeps standers ~0.5 m apart. For
   the old look you would need the old sim (StandSpot has no cvar: the stacking was a data/sim bug).
4. To see the walker avoidance: `lyud.People.Separate 0` / `1` and watch people walk into the crowd toward their spot.
   With 1 they shoulder in sideways; with 0 they walk through.
5. Trailer density: `lyud.People.TownBodies 250|lyud.People.TownDrawDistance 300|lyud.People.DrawDistance 300`, then
   `lyud.People.Overlaps`.
6. Look at: nobody's head or shoulder inside another's, at children next to grown-ups, and at feet. Separated bodies
   slide a little while standing; a standing body is not given steps. Also check nobody is pushed into the bandshell
   or the rail (cap 70 cm).

Promenade walkers: an evening, 19-21 h, warm (`Dev.Tp` to the promenade). Walkers pass people standing at the rail
points (`S-RAIL-*`, 1.2 m apart, 3 to a point: now a small group, not a pile) and each other, stepping aside.

Diner: `lyud.Diner.Open 1`, an evening. People who eat at the diner (`eat_diner`) are one per bench. Force one with
`lyud.People.Order <key> eat_diner diner`.

## Not fixed / open

- **"Sitting on the table edge" in the diner (D6 v2_3).** The seat point is 0.33 m from the bench back, and the table
  edge is 0.62 m from it (`blender/diner/seating.py:333-352`: BENCH_DEPTH 0.56, table from xa+0.62). So a body whose
  pelvis is on the seat point has its knees under the table. In the render the pelvises are ~0.25-0.3 m forward of the
  seat. That looks like the seated/Eat clip's lead (`ANpcBody::Drive` SeatLead/LeadCm 30 cm) not being taken back, or
  the Eat clip's own root offset. I did not touch the anim files (yours); please check one `eat_diner` sitter in the
  engine.
- `blender/diner/building.py` still writes two seats per bench, and `people_map.py` copies them. The sim merges them at
  load, so regenerating is harmless. The generator could write one seat at the bench's middle.
- The banya's four shelves all sit on its door point (capacity 3 each), but it is a shell, so nobody there is drawn.
  The motor ship's cabins (`ship_places.json`) list each berth twice on one point (one copy with a `thing`) plus an
  armchair on that point. MergeTwinSeats closes the armchairs (30) but leaves beds alone, so two people could still be
  put in one ship berth. That needs a look at the cabin generator (`run.sh cruise` passes).
- Separation is per drawn body only. Undrawn sim people still share points where the data says so, which is invisible.
- Friends (LyudFriends) / yard games bodies placed by other systems are not in the separation set.
