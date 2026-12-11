# Rooms with people in them

The big public buildings used to be "shells" for the townsfolk: somebody who went to the library walked to its door and
vanished till they left, and the librarian was never seen at her desk. The buildings themselves had been furnished long
before (docs/city_interiors.md: seats, counters, desks, shelves in every export). This layer puts the people on that
furniture and gives the staff something to do between customers.

Thirteen places are walked rooms now: the café (P-CAFE), the department store (P-STORE), the two clubs (P-CLUB2,
P-CLUB3), the clinic (P-CLINIC), the sports hall (P-T3SPORT), the library (P-LIBRARY), the commune's hall (P-HALL), the
sanatorium (P-SANATORIUM), the school (P-SCHOOL), the bridge house's lobby (P-BRIDGEHOUSE) and the two commune
canteens (P-T2H2, P-T3H3).

## What you see

- **Staff at their posts.** The librarian sits at the desk, the sellers stand behind their counters, the nurse at the
  registry, the receptionist at the sanatorium's desk. A role with more people than posts keeps the rest in the back
  room (hidden, as before).
- **Chores.** Between customers a staffer leaves the post for a minute or two: shelves books, wipes the tables, sorts
  the card index, looks out of the window, checks the notice board, has tea in the corner, walks the hall. The first
  chore comes 1.5 to 8.5 minutes into a shift, later ones every 4 to 12 minutes (each person has their own pace);
  about 3300 chores a day in the whole town, 30 kinds (1150 in the first nine rooms; the school's pupils and the
  bridge house's twelve clerks make most of the rest).
- **Service comes first.** A chore is not started while somebody waits (the hero stands at a counter, or a queue has
  somebody at its front), and it is dropped at once when a customer comes: the staffer walks back, to the counter
  where the customer stands if nobody is behind it.
- **Visitors on the furniture.** Readers sit at the reading tables, the café's guests at its tables, patients on the
  clinic's benches, the club's public on its chairs. Only a share of the seats is given to the townsfolk (60 % by
  default, 70 % in the café, all in the clinic and the workers' club), so the hero always finds a free chair. Crowds
  that have no furniture (a full film night) still wait in the back.
- **They walk in.** Everybody goes from the street door to their spot along the room's ways (round the furniture, up
  the stairs), not through the walls.

- **The school.** A teacher stands at the board of the classroom, of the biology room and of the music room, one has
  the gym and one the canteen's counter; the director is in the staff room, the janitor at the watch desk. They wipe
  the board (`board`), water the plants (`water`), read the rota and the journal, watch the yard; the janitor mops,
  tidies and keeps the cloakroom. The pupils are the school's own (`school_town`, slots tagged `pupil`): four in five
  of the desks, the canteen's and the court's benches and the class chess are theirs, the rest of the 600 places are
  the classes out of sight (a back slot, as the shell was). A pupil goes to look at the hamster, the microscope, the
  pendulum, the weather board, the bird feeder, or to the ping-pong table (`look`).
- **The bridge house.** A clerk at the lobby's desk and one by the radio behind it, the other ten in the offices
  upstairs (back); at 18:00 the guard takes the desk (the same spot, a slot of his own). Clerks water the plants, sort
  the mail, put the swap shelf in order, read the lost-and-found board; the guard walks to the switch and the map.
  A pensioner comes to the desk's counter (`pension_office`). The gallery and Hargreaves's flat are not the lobby's.
- **The commune canteens.** The cook stands behind the counter (the place was a shell that only kept the counter's
  talk open: tools/town/commune_canteens.py, which now leaves a canteen a room once it is one), wipes the six tables,
  looks to the samovar and the bread. The kind `canteen` has no visitors' activity yet.

## How it is made

`tools/town/town_rooms.py` (the last step of `tools/town/town_life.py`; idempotent, `--check`, `--summary`):

1. `--ways` (needs numpy and the buildings' collision glb: `pip install bpy`, then
   `python3 blender/city/build_city.py -- <types,comma> --no-render`) walks every room on the reach audit's 0.2 m grid
   (`tools/city/reach_audit.py`) from the point inside the street door to every spot the room uses, keeping off the
   walls, and writes the tree of ways to `tools/town/rooms_ways.json` (in the building's own frame, committed). Run it
   again when a building's furniture moves; the plain run says so (`the ways are older than the buildings`).
2. The plain run needs only the standard library. For every room in its `ROOMS` table it replaces the shell place in
   `Content/PeopleData/town_places.json` by a walked one and then lets `counters.py` add the queues:
   - `"path": [root]` and `"ways": [[x, y, z, parent], ...]`: the room's tree of way points (parent -1 is the root);
   - slots with `"via": n` (the way point they are reached from; the game walks root .. n, then to the slot);
   - `"back": 1` slots: hidden, as in a shell (staff without a post, crowds);
   - `"kind": "chore"` slots: `"tag": "role1,role2"` (who does it), `"chore": word` (what it is), facing the thing;
   - seats carry `height`, the approach and the hero's seat `thing`, so a resident and the hero never share a chair.
3. It also keeps seven rows of `Content/PeopleData/manners.json` (`"from": "town_rooms"`; before the cruise's rows).

The `ROOMS` table says per plot: which spots are whose posts (by spot name pattern, or `t:<thing>`), the back room's
point, which spots are chores of which roles, the share of seats. `VISITORS` says per place kind which spots take the
visitors of which activity. To make another building a room: add it to `ROOMS`, build its glb, `--ways`, run.

More keys of a `ROOMS` entry, made for the school, the bridge house and the canteens: `counts` (how many of a role the
place holds when the city plan does not say; a role named here and not among the place's roles, the pupils, gets its
slots too), `seated` (the roles that sit on the seats among their posts: the townsfolk's share of them, each holding
the hero's seat thing), `things` (`{thing id: floor z}`: the floor by any thing as a point `x:<thing id>`, for a post
or a chore: a blackboard, a samovar), `door` (the street entrance the room is come into by when it is not `main`),
`shared_posts` (a post two roles name is a slot of each: shifts that never meet), `post_capacity` (two cooks, one
counter). A plot with an export of its own (`commune_slab__p_t2h2`) is found by `town_activities.export_name`.

Spots the walk does not reach are listed by `--summary` (a spot behind a closed counter, an outdoor bench) and left out.

## The model

`Private/People/PeopleShift.cpp` (part of `LyudPeople::FWorld`, plain C++; every `tools/*/run.sh` that compiles
`PeopleSim.cpp` lists it).

- `FWorld::Shift(P)` runs for staff on duty in a place that has chores (`FPlace::bChores`). States (`FPerson::Chore`):
  0 at the post, 1 walking to a chore, 2 at it, 3 walking back.
- `FWorld::WantedPost(P)`: the free post of the person's role within 3 m of a waiting customer that has nobody behind it.
- `FWorld::ChoreOf(P)`: the word of the chore being done now ("" otherwise). Manners and town talk read it.
- `FOptions::Chores` scales how often (0 turns them off).
- Nothing is saved: a loaded game starts everybody at the post.

Manners (docs/town_manners.md): rows may carry `"chore": [words]`, which fits only while that chore is being done.
Three new gestures: `shelve` (a book lifted to the shelf), `wipe` (the cloth over the table), `sort` (hands going
through a drawer). Tea uses `drink`, the window and the rounds `hands_back` / `fold_arms`, the floor `mop`.

Town talk: `tools/barks/lines/22_room_chores.txt` (`manner = shelve` and the like: a librarian says where a book
belongs, a waiter mutters about crumbs).

## Tests

`tools/peoplesim/run.sh rooms` (19 checks): staff stand at posts in every room, the pupils sit at the desks in sight
and the rest are in the classes beyond, a teacher wipes the board, the bridge house's desk is manned, the canteens'
cooks wipe the tables, chores happen and are of many kinds,
nobody is seen off the ways, nobody sits where there is no seat, no slot holds more than its capacity, the hero at a
counter is served while a chore is on, with `Chores = 0` nobody leaves the post. It prints a table per room and who is
where at 14:00.

## Owed

- A look in the engine on the Mac (the ways were only checked against the collision grid), frame time against main
  with the thirteen rooms full (docs/perf: bodies inside are new bodies to draw; the school shows up to some forty
  people at once, the bridge house seven).
- The school, the bridge house and the canteens were never looked at in the engine either: where the teacher stands
  against the board, whether a pupil's chair height (0.45 m, the class seats have no seat thing) fits the desks, the
  cook and the hero's `buy_canteen` at the same counter.
- The lighthouse (P-PIER, `hyperboloid_tower`, 20 spots) is the last furnished shell.
- A pupil leaves the desk for a look every 4 to 12 minutes like any staffer (there is one pace for all chores:
  `FOptions::Chores`); only eight `look` spots keep it to eight pupils out at a time. A pace per role would be better.
- The bridge house's upper floors (the gallery at 32.4 m, lift only) are not reached by the walk; `lobby_board_stand`
  neither (see `--summary`).
- The canteens have no diners among the townsfolk (no activity goes to the kind `canteen` but the cook's).
- Spots not reached today: see `python3 tools/town/town_rooms.py --summary`.
