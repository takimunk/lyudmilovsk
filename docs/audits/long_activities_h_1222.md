# Round 12 (h): the allotment, the small jobs, the bike rounds, played start to finish

Branch `interact-1222-r12h` from `interact-1222-r11` (`f5aab040`). Area: the allotment (`Private/Garden/`, docs/allotment.md),
the six small jobs with resident bosses (`tools/city/content/x_jobs.json`, the act system's pay and stamps in
`Private/City/LyudCityThings.cpp`, docs/city_interiors.md "Small jobs"), and the bike rounds as jobs (`Private/Rounds/`,
docs/rounds.md: the doors, the pay; not the throwing or the bike).

Earlier branches read first (BRIEF Round 12 CAUTION): `interact-1222-play` (#111) is already an ancestor of this base. It
gave the rounds their hands and sounds (bell rung by hand, parcels taken and handed with `food_wrap`, the bundle `rest_menu`,
the paper flung) and did not touch `Private/Garden/` or `x_jobs.json`. `arcA`/`arcB`/`s6fishbike`/`s6camfire` are not on
the remote any more and are fishing/photo/fires (not this area). Left alone: everything `play` did on the rounds' bell,
bundle, parcels and throw; the garden's bend crouch and the prompt rule (both older, both kept).

## Start to finish, before

### The allotment (a season)

| # | Beat | Hand | Heard | Seen / kept | Weak |
|---|---|---|---|---|---|
| 1 | Board: rent | none | `rest_coins` | toast, saved | no hand to the book |
| 2 | Board: read the notice | none | silence | page | silent page |
| 3 | Barrel: fill | bend 0.9 s, hand in the soil pose | `rest_pour` | toast | the can held like a weeding hand |
| 4 | Cell: dig | bend 0.9 s | `sail_bump_wood` (a boat's bump) | soil colour | wrong sound, one beat |
| 5 | Cell: sow (chooser 1-9) | bend 0.9 s | `food_wrap` | plant appears | no soil patted over |
| 6 | Cell: water | bend 0.9 s | `rest_pour` | soil darkens | the pour shorter than a can, same "fingers in soil" hand |
| 7 | Cell: weed / clear / compost | bend 0.9 s | `food_wrap` | soil colour | all one beat |
| 8 | Cell: film down / up | bend 0.9 s | `sail_sail_roll` | **film snaps in/out of existence** | snapping |
| 9 | Cell: pick | bend 0.9 s | `food_wrap` | plant re-shaped | ok |
| 10 | Neighbour: six strawberries for jam | **none, she does nothing** | silence | toast | no hand-over |
| 11 | 20 h later: "a jar of jam on the bench" | none | silence | **no jar drawn; it went into the pocket from 6 m off** | never connected (`JarActor` declared, never used) |
| 12 | Market scales: sell | none | `rest_tray` **and** `rest_coins` on the same frame | toast, money | doubled, no order |
| 13 | Market scales: jar for the contest | none | silence | toast | silent |
| 14 | Her morning over (10:30 or rain) | — | — | **her body destroyed in front of him** | pop |

### The small jobs (one shift each)

| Job | First E | During | Pay / stamp | Weak |
|---|---|---|---|---|
| Kiosk 1 papers (fade, 40 min) | **silent** (`sound` none) | black, the clock jumps | "+25 roubles" and the work-book stamp toasted **at the first E, over the black, before the work** | silence, pay before work, no hand |
| Market crates (fade, 30 min) | **silent** | black | same | same |
| Market scales (aim game) | `rest_tray` | hits `rest_clink` | at the end, toast only | pay silent, no boss |
| Lifeguard flag (5 min + talk) | **`wind_soft`: a loop taken out of the acts, plays nothing** | minutes pass | toast at the first E | silent, pay early |
| Lifeguard watch (rally) | — | **hits `wind_soft`: silent whistles** | at the end, toast only | the whistle never heard |
| Lighthouse night log (fade) | `pencil_scratch` | black | toast at the first E | pay early |
| «Tarelka» scoops (aim) | `rest_clink` | `rest_clink` | at the end, toast | pay silent |
| «Rassvet» door (rally) | — | `food_wrap` (paper_tear) | at the end, toast | pay silent |

### The rounds (as jobs)

| Beat | Before | Weak |
|---|---|---|
| Bell rung (play) | hand to the button, `door_bell` | ok |
| The wait, then the door | toast with their words; **no door heard** | a voice out of a shut door |
| Nobody in | toast "a notice in the box" | **no hand, no paper** |
| Rung and ridden off | **the parcel was handed over wherever he was** (Answer ran after the wait, 40 m down the street) | never checked |
| The round's pay | toast | silent |

## What was never connected

- The jar of jam on the bench: `JarActor` was declared and never spawned; `garden.toast.jam_ready` said a jar stood on the bench
  while the jar went straight into the pocket from 6 m away.
- `wind_soft` in two job acts (the flag, the watch's hits): a loop taken out of the act sounds on 2026-12-22 (silent_sounds_1222),
  so both played nothing; the kiosk's papers and the crates never had a sound.
- The job pay's order: earned and toasted at the first E, before the fade's forty minutes; the stamps too.
- The rounds' answer never asked where the hero was.

## After (fixes, top down)

| sha | Fix |
|---|---|
| `758f0b21` | Jobs: the flag's halyard runs through its block (`sail_block_run`), a whistle in time is a whistle (`sail_whistle_short`), the papers rustle (`rest_menu`), the first crate knocks (`sail_bump_wood`); citysim JobChecks: every shift without a game and every job game's hit is heard |
| `26338738` | Jobs: pay and stamp told when the shift is over (`TellPendingPay`: after the fade's black, after the minutes); the boss on shift within 2.6 m holds it out (`ReachToward`), his hand meets hers (`TouchToward`), `rest_coins`; job games the same at their end; a load drops the untold |
| `56ca0c41` | Rounds: the door heard opening (`rest_door`) before the parcel; the notice pushed into the box by hand (`rest_menu`); rung and walked off → the door opens on an empty step behind him, the parcel stays, the flat waits (`StillAtDoor`, roundsim); the pay heard (`rest_coins`); `rounds.gone.*` ru/en/ja |
| `cb9f3dea` | Garden: the neighbour stays at her bed while he is near and looking (rendered in the last 0.25 s), two minutes at most |
| `9c2f480d` | Garden: `GardenBeatsModel.h` — each job its bend length, hand depth/work/curl or a reach, a first and a second sound (dig: `snow_scoop` then `snow_pat`; sow: packet then soil patted; weed/clear: earth off the roots; sell: tray, then coins 0.7 s later; contest/jar: `rest_glass`); the film pulled along the hoops over 0.9 s; the jar drawn on the bench, told when he is by it, taken with E and a stoop (`garden.prompt.jar` ru/en/ja) |

### The allotment, after

| # | Beat | Hand | Heard |
|---|---|---|---|
| 1 | rent | to the committee's book | coins, then the book's page 0.8 s later |
| 2 | read | to the notice | the page |
| 3 | fill | bend 1.4 s, fingers round the can's handle, held still | pour |
| 4 | dig | bend 1.2 s, the spade's push (7 cm) | spade in, spadeful turned 0.6 s later |
| 5 | sow | bend 1.3 s, fingers half open | packet, soil patted 0.75 s later |
| 6 | water | bend 1.6 s, the can held still over the rows | pour |
| 7 | weed / clear / compost | bend 1.0-1.2 s, deep (26 cm) | rustle, then earth (or the sack, then dug in) |
| 8 | film | bend 1.0 s, pulling | roll; the film comes along the hoops over 0.9 s |
| 10 | jam | his hand out halfway to her, hers out for it | the bag |
| 11 | the jar | drawn on the bench; told once by it; E, a stoop | glass |
| 12 | sell | to the pan | tray, then coins 0.7 s later |
| 13 | contest | to the table | glass |
| 14 | her morning over | — | she stays while watched |

## Unexpected player

| Activity × disruption | Result |
|---|---|
| Garden: walk away while bent (any job) | ok: the bend is real-time (≤ 1.6 s), the hand override is ours and cleared when it ends |
| Garden: walk away / Esc before the second sound | ok: it plays once where the job was (the scales, the bed); a new job's press replaces it |
| Garden: E twice fast on the film | ok: the second press is the other need (uncover) and eases back from where it is (gardensim: down then up halfway) |
| Garden: save while the film is still coming down | ok: the model is covered at once; load sets the film as saved, not eased (gardensim) |
| Garden: load or new game with a jar waiting | ok: `JamJars` saved; the jar is shown by `ShowCells`, told again when he is by it |
| Garden: sowing page + Esc / Tab / gamepad B | ok (older: `LyudLeave::Pressed`, Tab, Space) |
| Garden: sowing chooser on a gamepad | left: digits only, as before (no gamepad twin existed) |
| Garden: hands busy (rod, bottle) | ok: no bend or reach (`IsHandTaken`), the job and its sound still happen |
| Garden: on / leading a bike | ok: no prompt (older) |
| Garden: her hours end while he talks jam | fixed `cb9f3dea` |
| Jobs: walk off during a fade job | ok: moves are held through the fade (JumpMinutes); the pay is told when the black lifts |
| Jobs: save during the fade, load | ok: the money is in the saved purse; the untold toast is dropped (ResetHeroState) |
| Jobs: boss not drawn / farther than 2.6 m | ok: the toast and the coins at his hand, no reach |
| Jobs: hand busy when paid | ok: no touch, the boss still reaches |
| Rounds: ring, then ride off | fixed `56ca0c41` (roundsim: 50 of 50 riders find an empty step, 50 of 50 who wait are there) |
| Rounds: ring, then save and load during the wait | ok: the wait is not saved; the flat stays to be rung |
| Rounds: ring from a storey above | ok: `StillAtDoor` wants the door's storey (3 m) |

## Checks

- `tools/gardensim/run.sh`: all ok (new: every job's pools pooled in `LyudSoundscape.cpp`, an imported take, not a loop; the
  second sound inside the bend; every job puts the hand somewhere; the film's ease 54-56 frames, monotone, reversible; a
  save mid-ease keeps the bed covered).
- `tools/roundsim/run.sh`: 397 checks, 0 failed (new: rung and walked off / waited at the door, a storey up).
- `tools/citysim/run.sh`: 909 passed, 0 failed (new: the four shifts without a game are heard; the four job games' hits).
- `tools/firsthourssim/run.sh`: 265, 0 failed (untouched).
- `python3 tools/city/interiors.py --check`: ok (interiors.json regenerated: only the four job acts changed).
- `python3 tools/city/silent_sounds_audit.py --strict`: exit 0. Note: the garden's pools now live in `GardenBeatsModel.h`
  as `const char*`, which the audit does not scan as C++ `PlayEffect` literals; gardensim checks them instead.
- `python3 tools/garden/build_garden.py --check`: 0 problems, 0 stale. `python3 tools/rounds/rounds.py --check`: ok.
- `python3 tools/check_localization.py`: 11 problems, the same 11 as the base (missing icon pictures).
- `python3 tools/check_unity_names.py`: 0 duplicated names (the 1 shadowed variable is the base's LeafX).
- `python3 tools/check_data.py`: 1 problem, the base's (37 icons).

## Must be seen in the engine

1. **The film** (F7 `garden_bed`, `garden.kit`, a cold evening or `lyud.Garden.Grow` until "pull the film down"): E — the film
   comes along the hoops from the bed's far end over ~0.9 s, a little low while it comes, then the full tunnel; E again rolls
   it back. Check the roll end is the far end, not toward him (the bed's local +Y), and that the clear material still reads.
2. **The jar** (give Maarja six strawberries on a weekday morning, `lyud.Garden.Grow 21`, or set JamJars by the contest path):
   a small red jar with a pale lid at the bench's end; within 6 m the toast; "E — take the jar of jam off the bench"; a
   stoop, glass heard, the jar gone, the jam in the pocket. Check its height on the seat (47 cm) and that it is not inside
   the leg.
3. **Dig / sow / weed** at the bed: two sounds each (spade in, earth turned; packet, soil patted), the bend's length per job,
   the can held still while watering (no push and pull), the spade's push while digging.
4. **The market scales**: sell — the hand to the pan, the tray, then the coins 0.7 s later (not both at once).
5. **The neighbour**: ask for jam — his hand out, hers out toward him; at 10:30 stand looking at her: she stays until you
   look away.
6. **Kiosk 1 papers** (Wed-Sun 8-10, Yerlan on shift): E — the sheet's rustle, the black, the jump, the black lifts, *then*
   "+25 roubles" with Yerlan's hand out and his to meet it, coins heard, the work-book stamp note. Same at the market's
   crates (a wooden knock first) and the lighthouse log.
7. **Lifeguard tower 1**: the flag — the halyard heard running; the watch game — each whistle in time is a short whistle.
8. **The post round**: ring and wait — the door heard opening, then their words; ring at an empty flat — the hand to the
   box, a paper sound; ring and ride off at once — a door heard behind, "the parcel is still in the bag", the flat still
   circled on the map.
9. Compile on the Mac: `LyudGarden.h` (`EPrompt::Jar`, `Beat(uint8, const FVector*)`, `AddBox(..., bMovable)`),
   `LyudCityThings.h` (`AnnouncePay(int32, int32 = -1)`, `TellPendingPay`), `RoundsModel.h` (`StillAtDoor`).

## Doubts

- The boss's reach comes from `StaffOnShift(plot, role)` of the thing's own act; a job thing whose act is the closed one at
  that hour (it cannot pay then) is not a case, but a boss drawn by another system (a talk) may not turn to him.
- The film's roll is drawn as the tunnel squashed short and low: no separate roll mesh (no new assets).
- The sowing chooser still has no gamepad route (it never had).
