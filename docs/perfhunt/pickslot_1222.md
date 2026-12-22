# PickSlot, 2026-12-22 (branch `perf-1222-pickslot`, on #172 `perf-1222-r5-pr159`)

`FWorld::PickSlot` (PeopleSim.cpp) chooses the slot for a person and an activity: it is asked by `Score` for every
activity still in the running, in `Think` and in `Interrupt`'s rescoring (every 90-150 s per person). The suite
`togethersim.week` (tools/togethersim/run.sh brief: a game week at 2 s steps) took ~270 s, two thirds of it here.

## Profile (before)

togethersim week, gprof (-O2 -pg): 27.0M PickSlot calls, 7.33G SlotFits calls (about 270 slots looked at a call),
2.06G FSlot::Free. PickSlot inclusive 62% of the run: its own loop 32% (walk, variety hash, club-seat string test,
the company scan, the copy of the activity's PlaceIdx), SlotFits 25%, Free 4%; 88% of the calls come through
`Interrupt` -> `Score`. A chrono timer round PickSlot: 179 s of a 269 s run. Callgrind (bench Wed 18:00) showed 80%
of the slots looked at pass SlotFits, so the cost is the number of slots looked at, not any one test.

PR #118's bound (perf-1222-heapsim, 6e0246fcd) is not in this base; it is redone here first.

## What changed (exact: the same slot and minutes every call)

1. 898cafdfd: a slot whose walk less the most the score can take off (company, the weather's pull, the fondness; their
   own club seat and a kid to mind / a meeting at the place excepted) is over the best so far by a metre is passed by
   before SlotFits. Score >= walk - that, so it could not be chosen. (#118's bound.)
2. 84d90182d:
   - `FWorld::SlotsRound`: per place, the circle round its slots' Approach points, worked out lazily; cleared by
     `Index`, `SetRailStop`, `UpdateSnowSlots` (the only writers of `Approach` after loading; a slot-count check
     besides). A place whose circle is too far is passed by whole.
   - Seed: the candidate place nearest by its circle is weighed first, alone; its best score is a score the full look
     reaches too, so it serves as a cutoff from the start. The full look then runs in its usual order with the usual
     strict `<`, so ties go as before.
   - the company scan only once a slot of the place is near enough; PlaceIdx not copied; `bHome` instead of a string
     search; the club-seat kind compared as a `std::string`.

Tried and dropped: a per-place copy of the slots' Approach XY (no gain over 2; the remaining time is per place and in
SlotFits).

## Proof of identical results

- Every PickSlot call over the week hashed (person, activity, slot, minutes): `a21167ad4396fc56`, 26,955,897 calls,
  before, after 1, after 2. (A patched copy of PeopleSim.cpp, not committed.)
- togethersim brief output (all ok, every number) identical, before and after.
- `peoplesim test` output identical except its own timing lines (161 s -> 99 s).
- `peoplesim bench` checksums identical at Wed 0, 8, 12, 18 h, Sat 12 h, Sun 21 h.

## Timings

| | before | after |
|---|---|---|
| SlotFits calls, week | 7.33G | 0.95G |
| PickSlot own time, week (chrono) | 179 s | 68 s |
| togethersim.week, two runs side by side | 269 s | 148 s |
| togethersim.week sim, alone (binary only, no build or data checks) | 248 s | 154 s |

## In the game

`UPeopleLifeSubsystem::Tick` (PeopleLife.cpp) steps `FWorld::Step` on the game thread, one step of the frame's time
at the calendar's time scale 1 (at most 8 steps / 4 ms a frame at a higher scale). PickSlot runs inside Step through
Think (an activity ends) and Interrupt (each person's rescoring every 90-150 s). PickSlot's time per frame, from
`peoplesim bench <day> <hour> 60 60` with a timer round PickSlot summed per step (the 3600 timed frames at 60 Hz;
Linux container, ms):

| hour | mean before | mean after | p99 before | p99 after | max before | max after |
|---|---|---|---|---|---|---|
| Wed 00:00 | 0.0005 | 0.0002 | 0.003 | 0.002 | 0.10 | 0.05 |
| Wed 08:00 | 0.0055 | 0.0020 | 0.24 | 0.09 | 0.87 | 0.35 |
| Wed 12:00 | 0.0045 | 0.0018 | 0.28 | 0.10 | 0.39 | 0.21 |
| Wed 18:00 | 0.0016 | 0.0008 | 0.27 (p99.9) | 0.17 (p99.9) | 0.34 | 0.26 |
| Sun 21:00 | 0.0023 | 0.0014 | 0.17 | 0.07 | 0.61 | 0.36 |

So on average a few microseconds a frame either way; the gain is in the frames where a Think or a rescoring lands:
those cost 2-3x less (worst frame at 08:00 0.87 -> 0.35 ms). At a raised time scale the frame takes up to 8 steps, so
the spikes scale with it.

(`tools/togethersim/run.sh brief` as a whole also runs `check_together.py`, which fails on this base with or without
these commits: the postman's round and his `post_wait` slot on Wed-Fri, 4 clashes; data only, not the sim.)
