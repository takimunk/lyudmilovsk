# People spacing: nobody stands, walks or sits inside anybody else

The people's life (`Private/People/PeopleSim.*`, engine-free) decides where every resident stands; the game draws
`FPerson::Pos` as it is (`ANpcBody`, `PeopleLife.cpp`). So two residents on one point are two bodies in one another.
This page is how the sim keeps them apart, and how it is checked.

## 1. Their own spot at a slot for more than one (`FWorld::LayStands`, `Reserve`, `StandAt`)

`town_places.json` has ~1000 outdoor "stand" slots of capacity 3 (the promenade, the square, the fair, the park, the
bonfire, the sunrise and sunset points, the pier, the stage), the evening promenade's of 4, and the code makes a
capacity-8 "stand" slot at the door of any place given no slots. Everybody at such a slot used to walk to its one point.

`LayStands` (run at the end of `Index`, so once per load) does two things:

1. **Slots on one point.** A standing slot (no seat height, not a bed, queue, ride seat, snow or ice spot, not out of
   sight: `bBack` or a shell) whose point is within 0.42 m of another slot's (a trail walked out and back over the same
   points, a vendor's spot given by two places) is moved a step aside: the first point of the pattern below that is
   clear. Outdoors only (an indoor slot's way in, `Inside`, ends on its very approach).
2. **A spot each.** A standing slot of capacity N > 1 gets up to N - 1 (at most 11) more spots, `FSlot::Stands`, in its
   own frame (its yaw: forward, and right = (-sin, cos)): a row across the way it faces 0.7 m apart (right, left, then
   1.4 m out), a second row 0.7 m behind staggered between the first, wider again, a third row, at last half a step in
   front. A spot is taken only if it is at least 0.62 m from every other point (any visible slot's point, the two halves
   of a bench for two, a double bed's sleepers, the spots laid so far), on the walk grid (the spot and the half way to it:
   `Ground.Walkable`; on a ground patch: inside one) and on the slot's own height (within 0.35 m: no kerb, terrace edge or
   pier side). Indoors, aboard the ship, on a deck or off the grid only the near row (a step to either side) is tried.
   A slot keeps no more capacity than it has spots (`Capacity = min(Capacity, Stands + 1)`), so a crowded fair spot
   takes two where it said three rather than stacking a third into the others.

`Reserve` gives each user the lowest spot not held by another of the slot's users (`FPerson::StandI`: 0 the slot's own
point, K `Stands[K - 1]`), kept till `Unreserve`: nobody's spot changes while they stand there, so nobody pops. A bench
for two stood at (a chat, a look) gives its two halves the same way: each stands before their own half, 0.36 m along.

`StandAt(P, Slot)` is where they stand; `EndAtStand` makes a way that ends at the slot's approach end there instead. It is
called wherever a way to a held slot is made: `Start` (and its snap: `bSnap`, `Resettle`, a load), `Wander` (a walk's
next spot and a round), `Browse`, `Shift`, the company code (`DropCompany`, `Accompany`), and the return from `Away`.
`SpotOf` (seated) uses the spot too for a seat-less slot sat on (the ground). Arriving, the yaw is the slot's (or the sun,
the stage, the place: as before); a `Talk` pose on spot K > 0 turns to the slot's own point.

Queues (`FSlot::Queue/QueueN`, `StepQueues`) and ride seats keep their own logic and points (checked: queue spots are
>= 0.5 m apart except three at P-MARKET, see below).

## 2. Walkers keep out of each other's way (`FWorld::Separate`, `StepAside`)

Every step, everybody drawn out of doors goes into a bucket grid of 1 m cells (4096 hash heads plus a next index per
person, both members reused: no allocation). Half the walkers (by id parity, alternating) then look at whoever is
within 0.9 m and in front of or beside them (-0.3 m .. 1.2 m along, < 0.65 m across):

* **The step aside** (`FPerson::SepSide`, m/s to their right): away from the other's side, weighted by how near across
  and ahead; somebody dead ahead: to the right, so two coming at each other both go right and pass left side to left
  side; two side by side on one line going the same way: the lower id right, the other left. At most 0.9 m/s. Applied
  each step in `Move` and in the walking part of `Doing` (a walk's step between spots), only on outdoor ground ways
  (`Kind 0`) and only onto walkable ground; the walk aims at its next point again, so they are back on the line by it
  and still end exactly on their spot.
* **The yield** (`FPerson::SepPace`): somebody standing just in front (< 0.55 m ahead, < 0.4 m across): 45 % of their
  pace while they get round; somebody slower going the same way just in front: 80 %.
* **Nobody standing is moved.** Followers beside a leader (`bTether`, `Accompany`) and bikes are left out.

A round walk past spots that are taken (`Wander`, `bRound`) goes by each a step to its side instead of over its point.

## 3. Company, huddles, a word in the street

* Followers walk 0.7 m to the leader's side (0.85 m standing), each on their own side (`Accompany`, unchanged).
* A huddle (`JoinHuddle`) is a ring 1.2 m across facing in (then a wider 1.5 m ring, then at the side of the one it
  gathers round). The newcomer takes the place that costs least: one of the ring there (or still walking there) 1000,
  anybody standing there or walking to stand there 10, any spot of the place (a slot's point or one of its `Stands`,
  held or not: somebody may come to it) 10, the wider places 2 more; nothing under 10: no huddle. (A ring whose second
  member left used to put the next one onto the third, and a ring place on a stall's spot had its holder walk into the
  huddler.)
* An ordered activity (`Why == "ordered"`: the game, a test, the console) is not left for a company call (`CanAsk`).
* Two who stop for a word in the street (`StreetMeets`, `Move`) step up to about 1 m apart if they met further off and
  back if nearer.

## The check: `tools/peoplesim/run.sh spacing [minutes] [verbose]`

`spacing_people.h`: the town loaded as the game loads it, played at six hours a camera sees most people (Wednesday noon
and evening, Friday's bonfire, Saturday's fair and promenade, Sunday afternoon; `SPACING_ONLY="Sunday"` picks one), 45
minutes settled, then everybody drawn is looked at every 2 s: two bodies within 0.42 m on one floor are a pair. "Still"
pairs are both standing or sitting (Doing / Settling / Waiting and not in the walk pose): what a camera holds on. The bar:
still <= 1 and all <= 4 a look. `verbose` prints each still pair with both slots, held slots, spots and the walkers' step
aside.

Known remainders (data, not the sim): the diner's booth seats (`people_places.json`, `diner`) come in pairs 0.26 m
apart, two diners at a booth sit in each other (most of what is left: 1-8 pairs a look); P-MARKET's lines 2/3, 6/7 and
10/11 have their third spots 0.2 m apart; P-SANATORIUM and P-CLUB3 have staff and visitor slots on one point indoors.
