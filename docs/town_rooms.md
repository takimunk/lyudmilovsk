# Rooms with people in them

The big public buildings used to be "shells" for the townsfolk: somebody who went to the library walked to its door and
vanished till they left, and the librarian was never seen at her desk. The buildings themselves had been furnished long
before (docs/city_interiors.md: seats, counters, desks, shelves in every export). This layer puts the people on that
furniture and gives the staff something to do between customers.

Nine places are walked rooms now: the café (P-CAFE), the department store (P-STORE), the two clubs (P-CLUB2, P-CLUB3),
the clinic (P-CLINIC), the sports hall (P-T3SPORT), the library (P-LIBRARY), the commune's hall (P-HALL) and the
sanatorium (P-SANATORIUM).

## What you see

- **Staff at their posts.** The librarian sits at the desk, the sellers stand behind their counters, the nurse at the
  registry, the receptionist at the sanatorium's desk. A role with more people than posts keeps the rest in the back
  room (hidden, as before).
- **Chores.** Between customers a staffer leaves the post for a minute or two: shelves books, wipes the tables, sorts
  the card index, looks out of the window, checks the notice board, has tea in the corner, walks the hall. The first
  chore comes 1.5 to 8.5 minutes into a shift, later ones every 4 to 12 minutes (each person has their own pace);
  about 1150 chores a day in the whole town, 27 kinds.
- **Service comes first.** A chore is not started while somebody waits (the hero stands at a counter, or a queue has
  somebody at its front), and it is dropped at once when a customer comes: the staffer walks back, to the counter
  where the customer stands if nobody is behind it.
- **Visitors on the furniture.** Readers sit at the reading tables, the café's guests at its tables, patients on the
  clinic's benches, the club's public on its chairs. Only a share of the seats is given to the townsfolk (60 % by
  default, 70 % in the café, all in the clinic and the workers' club), so the hero always finds a free chair. Crowds
  that have no furniture (a full film night) still wait in the back.
- **They walk in.** Everybody goes from the street door to their spot along the room's ways (round the furniture, up
  the stairs), not through the walls.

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

`tools/peoplesim/run.sh rooms` (15 checks): staff stand at posts in every room, chores happen and are of many kinds,
nobody is seen off the ways, nobody sits where there is no seat, no slot holds more than its capacity, the hero at a
counter is served while a chore is on, with `Chores = 0` nobody leaves the post. It prints a table per room and who is
where at 14:00.

## Owed

- A look in the engine on the Mac (the ways were only checked against the collision grid), frame time against main
  with the nine rooms full (docs/perf: bodies inside are new bodies to draw).
- The school and the bridge house are still shells.
- Spots not reached today: see `python3 tools/town/town_rooms.py --summary`.
