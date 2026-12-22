# People spacing: the engine side (bodies drawn for the sim's people)

The owner: the residents "all stand inside one another, glitch insanely". Most of the standing inside one another is the
life's own placing (several people on one slot point, walkers through each other): that is the sim's audit
(`PeopleSim.cpp`, the other branch). This one covers what turns a sim person into a visible body, and the features that
place bodies themselves. Branch `people-spacing-engine` (from `people-spacing`). Not compiled here: the Mac thread builds it.

Paths are under `unreal/Lyudmilovsk/Source/Lyudmilovsk/`; line numbers are this branch's.

## Findings, by how visible they are

| # | Where | What happens in the world | Cause | Severity | Fixed |
|---|---|---|---|---|---|
| 1 | `Private/People/PeopleLife.cpp:4407` `ANpcBody::Drive`, `:3478` `SetActorHiddenInGame`, `:1123` `BodyFor` | A person appearing (a new body, a body from the pool, someone stepping out of a building or off a train) stands for a frame or two in the **bind pose (a T, arms out, through whoever is beside them)** or in the **last wearer's last pose** (seated on the pavement, mid-stride in a queue), then snaps into their own clip. In a street where the nearest 48 change four times a second this is a steady flicker of wrong poses: the "glitch". | The mesh ticks its pose only when rendered (`OnlyTickPoseWhenRendered`). A hidden or new body worked out no pose; `Drive` started the clip (the life ticks after the tick groups), but the frame was drawn with the old bones. The animals and birds already pose a new body at once (`AnimalLife.cpp:1325`, `BirdLife.cpp:2832`); the people did not. | High | Yes: `Drive` poses the body at once (`TickAnimation(0)` + `RefreshBoneTransforms`) the first time it is placed and the first `Drive` after being shown again (`bPoseStale`, set in `SetActorHiddenInGame`). At most 4 a frame (cost review, PR #132: each is posed twice that frame). Covers every caller of `Drive`: the life, the cable car, the station halls, the yard games, the tea host, the garden neighbour, the restaurant, the trains, the sailing crews. |
| 2 | `Private/Transport/LyudTransport.cpp:668` `RiderPose` | Two of the town's people waiting on the same cable car platform for the same line **stand on one spot, one inside the other**, for the whole wait (minutes at a quiet hour). | The spot was `WaitSpot(.., rider number % 6)`: any two riders whose numbers are 6 apart share it. | High where it happens (Aton, Academ, Zenit platforms at the morning and evening rush) | Yes: the town's waiters at that platform and line take spots in rider-number order, each its own of 8 (its own number's if free, else the next free one); only a collision moves anybody. Same extent along the platform as before (±160 cm of the stop mark). |
| 3 | `PeopleLife.cpp:2105` `PickTownBodies`, `:1466` | In a dense crowd (the weekend fair, the promenade dances, a festival) with more than `lyud.People.TownBodies` (48) townsfolk within the draw distance, people **vanish and appear** a few metres from the camera as the nearest-48 order changes. | A hard cap with a 25 % keep bonus (`D *= 0.75` for whoever has a body); a body released is hidden at once (no fade). | Medium (crowd scenes, trailer shots of the fair) | Yes (branch `people-spacing2-fade`): the pick keeps whoever is drawn in sight, swaps out of sight, a budget for pops in sight, an optional dither (`lyud.People.FadeBodies`, needs a `BodyFade` material param); `lyud.People.PopStats` measures. See `body_fade.md`. |
| 4 | `PeopleLife.cpp:1710` | Past 50 m (or out of sight) a body is placed every third frame. Through a long lens from afar (the trailer's drone shots over the promenade and the cable car) walkers **step at 20 Hz**. | Perf: placing the actor moves its mesh and its parts. | Medium for the trailer, nil in play | Dev hook added: `lyud.People.DriveEveryFrame 1` places every drawn person every frame (captures only; default 0, no cost). Pair it with `a.URO.Enable 0` (the engine's own every-third-frame pose far off) and `lyud.Anim.RateScale 1`. |
| 5 | `Private/Transport/LyudStationHall.cpp:1876` `TickWalks` | In a station hall a passenger going to a seat, the counter or one step up the line **walks in a straight line through seated people, tables and the queue**. | The hall's walk is a lerp from the old spot to the new (`:1900`), no path, no look at who is in the way. | Medium (inside the halls, near the camera) | Yes, branch `people-spacing2-hall`: routes on the hall's floor round the stairwell, the furniture and the people, kept 44 cm from everyone every frame (`Private/Transport/HallWalk.h`, `tools/hallwalk`; station_hall.md). |
| 6 | `Private/People/LyudFriends.cpp:1011` `DriveHostBody` | When the tea begins the host's life body (wherever the life had them, maybe walking in the room) **vanishes and a new body is in the host chair** the same frame. | Take-over by spawning at the chair, the life's body hidden by `SetPresentedExternally`. | Low-medium (once per tea, near the hero) | No (a walk to the chair first is the friends feature's). |
| 7 | `Private/Transport/LyudTransport.cpp` `DrawLifeRiders` / `LyudStationHall.cpp:621` `Unpresent` | The same station-life rider can be **drawn twice for a moment**: seated in the cabin while their hall body still waits to go unseen (the comment at `Unpresent` says so). | Two features each with its own body for one person; the count only keeps the life's body hidden. | Low (rare, a few seconds) | No. `lyud.People.Unique` lists anyone seen twice. |
| 8 | `PeopleLife.cpp:1565` the ground trace | A walker's height comes from a Visibility trace from 120 cm above the life's point. Where the life's point passes under something within 1.2 m (a café table, a bench edge, a low sign, a parked thing that blocks Visibility) the body **pops up onto it** for a few frames; on terraces where the life's Z is a level off, the trace can find the terrace below. | No filter on what is hit (only the body itself ignored). | Low-medium; unverified (needs the map) | No: look on the Mac first (see below). |
| 9 | `PeopleLife.cpp:4515` the spring | A body follows the life's point 0.2 s behind (walk), so a corner is rounded by ~0.5 m and a walker who has just been stepped round somebody by the sim still **brushes through** them for a few frames. Two walkers passing keep their spacing (both lag alike). | `LyudMotion::Damp` smooth time 0.2 s on the flat. | Low (only noticeable once the sim keeps people apart) | No. If the sim's walker spacing lands and passing still shows contact, try 0.14 s for walkers. |
| 10 | Yard games `LyudYardGames.cpp:1008`, garden `LyudGarden.cpp:1573`, restaurant waiter/cook, sailing crews | Features that take a person over spawn their own body; the yard kids start where the life had them (`:645`), the garden neighbour only while the life has her indoors (good). Fixed points (the waiter's bar spot, the cook's stove) are the features' own rooms where the town's life puts nobody else. | - | None found | - |
| 11 | Trains `PeopleLife.cpp:582` `PresentTrainRider`, cable cabins `ALyudCabin::Seat`, fair ride seats (`SeatCarriers`) | Seats are distinct: the train picks a free seat (and not the hero's), the cabins use `FreeSeat` (capacity 4, 4 seats), every fair `seat` slot has capacity 1 (checked `town_places.json`: 26 seat slots, none shared). | - | None found | - |
| 12 | Features driving the life's own bodies | None move a life body themselves: every `GetShownBody` user (kites, pets, circles, counters, rounds, winter play, ...) only looks, gestures or speaks. No two-mover jitter. | - | None found | - |

## What the Mac thread must look at

Build first: the changes are in `PeopleLife.cpp` / `PeopleLife.h` (`ANpcBody::Drive`, `SetActorHiddenInGame`, a new member
`bPoseStale`, a new cvar) and `LyudTransport.cpp` (`RiderPose`). Watch for:
- `ON_SCOPE_EXIT` (needs `Misc/ScopeExit.h`, included) inside `ANpcBody::Drive`; two function statics inside it.
- `GetSkeletalMeshAsset()`, `TickAnimation(0.f, false)`, `RefreshBoneTransforms()` on `USkeletalMeshComponent` (the same calls
  `AnimalLife.cpp` and `BirdLife.cpp` make).
- the lambda `WaitsHereForLine` in a const member (`Net` read only).

Then in the game (dev panel F7 or the console):
1. **First-frame pose (finding 1).** `Dev.Tp promenade.evening` (20:00), stand still, turn slowly along the street; then
   step indoors and out (or `Dev.Tp wfair.lane` 12:00 and walk the lane). Watch people appearing at the edge of the crowd and
   at doors: no T-pose, no seated pose standing. Compare with `lyud.People.TownBodies 8` (lots of hand-outs): before the fix
   each swap showed a wrong pose for a frame; now none. Check `stat unit` for a spike when a whole street appears (`Dev.Tp`
   across the town): there is a cap of 12 poses a frame.
2. **Cable car platforms (finding 2).** `Dev.Do transport.aton` (or academ / zenit) at 07:30-09:00 or 17:00-19:00; stand on
   the platform: everyone waiting has their own spot, none inside another. `Transport: person N rides` lines in the log say
   who is coming. Look also whether the station hall's own passengers stand on the same spots as the town's waiters
   (the hall and `WaitSpot` do not know each other): if so, note the spots.
3. **Crowd popping (finding 3).** `Dev.Tp wfair.evening` (20:30) or `promenade.dances` (20:30): count pops near the camera
   with the default 48, then `lyud.People.TownBodies 80` and `stat unit`. Tell the owner what 80 costs.
4. **Far stepping (finding 4).** A long-lens camera (Sequencer or `fov 15`) on the promenade from the cliff: with
   `lyud.People.DriveEveryFrame 0` vs `1` (plus `a.URO.Enable 0`).
5. **Station hall walks (finding 5).** Any hall at the evening rush, a passenger walking to a seat: through others?
6. **The ground (finding 8).** `Dev.Tp street.kvass` (14:00), `street.dominoes` (19:00), the cafés' outdoor tables: walkers
   bobbing up by tables, benches and signs; the terraces' stairs (south, north): somebody on the wrong level for a moment.
   `lyud.Anim.Probe 5` logs the nearest bodies' place and feet each frame (`ANIMPROBE`, `tools/anim_probe.py` plots jumps).
7. **Doubles (finding 7).** `lyud.People.Unique` at a cable car station when a cabin leaves: anyone seen twice.

Other hooks: `lyud.People.Report [key]`, `lyud.People.Who <key>`, `lyud.People.Order <key> <activity> [place]` (send people
to one spot to test spacing), `lyud.People.TownDrawDistance`, `lyud.People.SpawnsPerFrame`, `lyud.Anim.Smooth 0` (the
spring off: tells the sim's placing from the body's), `Dev.Where` (paste the spot into a report).
