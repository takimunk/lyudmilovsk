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

## 4. Groups that look natural (`LayStands`, `StandTurnOf`, `StandBy`, `EndAtStand`, `Separate`)

Nobody stands on one point any more; this is how a group stands so it doesn't look like a ruled row.

* **Spots are rolled, not ruled.** Each standing slot of more than one rolls its spots once from its own index (the same
  at every load: nobody's spot moves), in one of three shapes:
  * *a row* (the rail, a lookout, the square): across the way it faces, 0.68-1.05 m apart, a little in front of or
    behind the line, then a looser row behind; the far ones turned 3-12 degrees to the middle;
  * *an arc*: somebody who serves (a `staff` slot) faces back at the slot from 1-4.5 m in front (a stall's seller, a
    ride's operator, a barker): the spots go round them at the slot's own distance, each turned to them, then an arc behind;
  * *a walk's spot* (the next spot of its place is straight ahead or behind: the strolls, the evening round
    `S-PROM-EVENING`, the fair's lane): the slot itself moves 0.8 m off the walk to one side, its people a loose line
    along the walk beside it, turned 35-80 degrees out from it. Walkers go by, not through.
  Every spot (and a one-person `stand` / `*_spot` slot, not a game's, a photo's or a staff post) has its own few degrees
  (`FSlot::StandTurn`); `StandTurnOf` adds them and each person's own +-4 degrees on arrival (`Arrive`, `YawAt`, a walk's
  pause). Looking at the sun or the sunset: only the person's own degrees. The facing is set as they arrive, never after.
* **Into a group from behind.** `EndAtStand`: a way whose last stretch would cross another spot of the slot comes to
  theirs from a step behind it (0.9 m back along its facing, if walkable and clear).
* **Their own together.** `Reserve` gives one of a household (or the one they walk with, came to meet, were called by)
  the free spot nearest theirs. A family's walk (`Wander`, outing / family / date / plan) goes to the leader's very slot
  when it has room, and counts as "with them" only within 3 m (it was 25).
* **Company stood** (`StandBy`, once as the leader stops, kept till they walk on: `FPerson::bStood`, `StoodAt`,
  `StoodTurn`): a couple 0.5-0.6 m, a child 0.55-0.67 m by their grown-up and a hand behind, a friend 0.72-0.97 m; on the
  side they walked on, else the other, else a little behind; never within 0.6 m of anybody else standing there or
  walking to stand there. Turned 6-16 (a couple) or 12-30 degrees to the leader, the leader 3-8 to them; a word now and
  then fully to them. Walking: 0.7 m beside, or one behind a little to the side where there is no ground beside.
* **Gatherings' rings** (`JoinHuddle`) are jittered a hand's width per place.
* **Round a group, not through it** (`Separate`): a walker more than 2.5 m from their end with two people standing
  within 1.5 m of each other on either side of their line just ahead goes round the side the group leans less to, at
  70 % pace.
* Nobody sent somewhere by the game (`Why == "ordered"`) falls in with a walker or stops for a chat (`JoinWalk`,
  `JoinHuddle`; `CanAsk` already kept them).

### The check: `tools/peoplesim/run.sh groups [minutes]`

The weekend fair at Saturday noon, Saturday evening (the fair lit, the evening walk, the dances) and Sunday's sea front,
with the street's conditions on (`spacing_people.h`, `Spacing(..., bGroups)`); the same bar on bodies in each other, plus
per scene for everybody standing at a promenade's or a fair's place: the share between two at one distance across, the
busiest 4 cm of nearest-neighbour distances, how many neighbours face the very same way, the company's distances, the
rings, the talk's facing, and walkers cutting through a group. `GROUPS_VERBOSE=1` lists who stands clustered where;
`GROUPS_DUMP=file` writes the area, `python3 tools/peoplesim/groups_png.py file out [x0 y0 size] [scene]` draws it.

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

## The soak: `tools/peoplesim/run.sh soak [part]`

`soak_people.h`: the bodies over a long stretch of the game, not six chosen hours. A week of each season (January with
the rink and the snow, April with the subbotnik, July's heat with the beach, October with the Sea Festival), each in two
halves of 84 h, the festival days of `festivals.json` in 2027 (four parts), and a November storm (pouring, a gale) with
the amber morning after it. Each day has its own weather (warmest, coldest, wind, cloud, a spell of rain or snow) and the
game's conditions for it: `LyudStreet::Conditions` (the weekend fair Friday to Sunday, the promenade's evenings and dances,
the hall's dances, the barrel), the winter's (rink, walrus, banya) and the festivals' gatherings as
`ULyudFestivalSubsystem` sends them. Played at 1 s steps, looked at every 15 s after a second at 10 Hz:

* **overlap**: two drawn bodies within 0.42 m on one floor (as `spacing`), a look; still pairs; the most in one look;
* **furniture**: somebody on their feet within 0.25 m of a seat's, a bench's, a bed's point that is not theirs (the seat
  clips stand 0.3 m in front of the seat, `SeatApproach`);
* **two in one seat**: a seat for one with two sitting at it, or two sitting bodies within 0.4 m;
* **crowds let out**: 10 ending what they did at one place within two minutes (a film at P-CLUB2-CINEMA, the dances at
  P-HALL-DANCE, a class; a holiday's gathering over the places of its kind), or 6 off one train or cable car: the most
  pairs with one of them in it over the next 5 minutes.

Each part prints its worst places and kinds and ends with `SOAK <part> <metric> <value>` rows;
`python3 tools/peoplesim/soak_table.py DIR [DIR2]` makes a table of a directory of outputs (two: before → after). A part
takes 2-7 minutes; `SOAK_SPAN=2027-01-15,18,5 run.sh soak span` plays a span of one's own, `SOAK_PLACE=<id>` prints each
pair at a place with where both stand against their spots.

What it found and what was done at the source:

* a standing slot for three off the walk grid (on a deck, on the ice) kept its capacity with no spots of its own laid:
  three stood on one point (the bonfire's 29 spots, the ice hole's deck). `LayStands` holds such a slot to the spots it
  has; the ice hole's deck has a spot a body (`tools/winter_play/winter_play.py`, three staggered rows);
* a talk's partner walked up to a point a metre from the other, onto whoever stood there (a holiday's mingling crowd):
  `TalkPairs` takes the first point round the other that nobody stands on, is going to, or sits at (`TalkSpotTaken`);
* the promenade's kerb seats, the pond's, the yards' and the kiosks' benches had no approach: a walk's stop stood on the
  seat's point. `SeatApproach` gives every outdoor bench the step in front;
* one bench, two places (the sanatorium's lobby bench and the cure's waiting seat on it): `LinkSameSeats` links seats
  of two places on one seat, one taken takes the other (`FSlot::SameSeat`, `Blocked`);
* two passengers whose ids fell on one boarding point waited in each other: `ToFreeBoarding` sends the second along the
  platform to a free point;
* a standing activity at an indoor chair (sheltering from the rain in the hall, whose seats are its visit slots) stood at
  its approach, in the row behind among the sitters: `PoseAt` sits them on it.
* two waiting for a train at one door: the doors along the platform (`ToFreeBoarding`) are tried 0.7 m apart, not only
  the halt's eight boarding points;
* the talk's walk-up point also keeps off the seats' and the standing spots of both places, so a talker does not take
  the spot somebody is about to come to;
* a walk called off on the way left the partner talking to nobody, standing on the spot it had walked up to: the
  partner is let go (`TalkEnd`), as `unique` expects.

Left: walkers brushing past standers at the fair and in the square's audience (moving pairs, 0.3-1 a look on a holiday),
skaters on the rink (~0.1), the diner's booth seats, the ship's bunks (one point for two berths, left out). The film and
the dances end per person (a film's length is drawn for each), so the club lets nobody out as one crowd.

origin/main → this branch (the same harness on both, per look):

| part | overlap | overlap_still | overlap_max | furniture_stand | furniture_walk | seat_twin | seat_close | releases | release_max | release_mean |
|---|---|---|---|---|---|---|---|---|---|---|
| winter1 | 2.416 → 0.253 | 2.113 → 0.111 | 481 → 11 | 0.101 → 0.015 | 0.618 → 0.225 | 0.0000 → 0.0000 | 0.0014 → 0.0000 | 70 → 68 | 465 → 11 | 28.83 → 1.01 |
| winter2 | 2.080 → 0.687 | 1.332 → 0.203 | 364 → 11 | 0.065 → 0.005 | 0.747 → 0.266 | 0.0000 → 0.0000 | 0.0001 → 0.0000 | 73 → 68 | 351 → 10 | 17.30 → 1.01 |
| spring1 | 0.913 → 0.260 | 0.642 → 0.120 | 408 → 6 | 0.394 → 0.097 | 0.478 → 0.189 | 0.0000 → 0.0000 | 0.0528 → 0.0000 | 36 → 30 | 406 → 5 | 55.22 → 0.63 |
| spring2 | 1.444 → 0.670 | 0.638 → 0.126 | 406 → 15 | 0.351 → 0.092 | 0.544 → 0.218 | 0.0000 → 0.0000 | 0.0075 → 0.0000 | 47 → 51 | 406 → 4 | 25.77 → 0.63 |
| summer1 | 1.299 → 0.348 | 0.990 → 0.145 | 408 → 8 | 1.258 → 0.229 | 0.490 → 0.230 | 0.0000 → 0.0000 | 0.0653 → 0.0000 | 43 → 37 | 406 → 4 | 41.58 → 0.49 |
| summer2 | 1.491 → 0.975 | 0.431 → 0.115 | 468 → 14 | 0.494 → 0.205 | 0.831 → 0.443 | 0.0000 → 0.0000 | 0.0076 → 0.0000 | 77 → 76 | 465 → 4 | 16.68 → 0.58 |
| autumn1 | 1.295 → 0.309 | 1.008 → 0.174 | 437 → 7 | 0.328 → 0.076 | 0.435 → 0.177 | 0.0000 → 0.0000 | 0.0434 → 0.0000 | 45 → 41 | 435 → 3 | 44.07 → 0.63 |
| autumn2 | 1.699 → 0.552 | 1.066 → 0.116 | 437 → 15 | 0.336 → 0.102 | 0.530 → 0.207 | 0.0000 → 0.0000 | 0.0000 → 0.0000 | 57 → 52 | 435 → 3 | 21.63 → 0.67 |
| storm | 1.694 → 0.158 | 1.493 → 0.036 | 211 → 4 | 0.006 → 0.000 | 0.127 → 0.064 | 0.0000 → 0.0000 | 0.0000 → 0.0000 | 26 → 36 | 210 → 2 | 13.23 → 0.53 |
| fest1 | 11.915 → 1.168 | 10.662 → 0.107 | 175 → 15 | 0.775 → 0.153 | 0.857 → 0.394 | 0.0000 → 0.0000 | 0.0000 → 0.0000 | 120 → 147 | 171 → 3 | 4.15 → 0.47 |
| fest2 | 11.585 → 1.553 | 9.449 → 0.161 | 147 → 21 | 1.666 → 0.162 | 0.683 → 0.248 | 0.0000 → 0.0000 | 0.0225 → 0.0001 | 118 → 124 | 136 → 6 | 3.75 → 0.90 |
| fest3 | 7.572 → 0.606 | 6.716 → 0.142 | 154 → 13 | 1.474 → 0.146 | 0.616 → 0.258 | 0.0000 → 0.0000 | 0.0000 → 0.0000 | 74 → 67 | 136 → 6 | 9.31 → 0.73 |
| fest4 | 8.063 → 1.481 | 6.120 → 0.084 | 164 → 17 | 1.428 → 0.113 | 0.733 → 0.383 | 0.0000 → 0.0000 | 0.0057 → 0.0000 | 151 → 179 | 153 → 7 | 2.87 → 0.72 |
