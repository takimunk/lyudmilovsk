# tools/firstdays: the first three game days, played by a scripted player

`firstdays.py` is the shared driver (docs/audits/first_days_quests_1222.md). It starts a new game (2026-10-20 16:00, a
Tuesday; 100 roubles; quest `awakening`), runs the player until midnight after day 3 (`--days N`), and reports per game
hour: money in/out, purse, the next quest step and whether it can be done at that hour, idle minutes, and the E prompts
within 3 m of where the step happens.

    python3 tools/firstdays/firstdays.py                       # the quest follower (quests.py), summary
    python3 tools/firstdays/firstdays.py --player wander --hours --log
    python3 tools/firstdays/firstdays.py --player birds --check   # the suite's mode: Player.check() problems, exit 1 if any

## The player hook

A player is a module `tools/firstdays/<name>.py` with a class `Player`:

```python
import firstdays as F

class Player:
    name = 'wander'                 # shown in the report

    def begin(self, g):             # optional: once, before the first act
        ...

    def act(self, g):               # required: do ONE thing; every verb below advances g.now
        ...                         # if act() leaves the clock where it was, the driver waits 10 minutes (idle)

    def check(self, g):             # optional: the asserts for --check (the suite row); returns a list of problem strings
        return []
```

The driver puts the hero to bed at 23:00 and wakes him at 08:00 (`F.BED_HOUR`, `F.WAKE_HOUR`) without asking the player.

### What `g` (firstdays.Game) offers

State: `g.now` (datetime), `g.hour` (float), `g.day` (1..3), `g.xy` (map metres), `g.purse`, `g.sim` (the quest
engine, tools/questsim/engine.py Sim: `g.sim.count(item)`, `g.sim.state(quest)`, `g.sim.progress`), `g.w` (the World:
data, below), `g.log`, `g.money`, `g.hours` (the hour rows), `g.found` (findings), `g.unmodelled`, `g.blocked`.

The journal: `g.active()` -> [(QuestDef, Progress)] tracked first; `g.open_objectives(d, p)`; `g.next_step()`.

Where/when: `g.ways(objective[, dt])` -> [Way] for any quest objective; `g.item_ways(item, dt)` (shops, acts that give
it, the owner's booth). A `Way` has `kind` (place, person, buy, booth, do, win, ask, read, visit, feeder, feeder_wait,
tame, call, here, unmodelled), `xy`, `z`, `label`, `open_now`, `why` (when it is shut: its hours, the missing staff),
`price`, `thing` (an interiors.json thing), `person`, `item`, `plot`.

Verbs (each advances the clock and feeds the quest engine the events the game would send):
`g.go(xy, label)` (on foot or by cable car, whichever is quicker; every map place crossed is reached), `g.talk(key)`,
`g.buy(way)` (False if the purse is short), `g.do(way, ev='do'|'win')` (an interiors thing's act: price, give, minutes),
`g.enter(plot)` (the `visit` event), `g.event(ev, target, minutes)` (any other quest event), `g.wait(minutes, why)` (an
idle stretch, reported), `g.advance(minutes)` (busy time that is not idle), `g.sleep()`, `g.say(text)`,
`g.find(kind, text)` (a finding for the report).

The World (`g.w`): `things` (the interiors things inside the map frame; `cruise_things` are the motor ship's),
`acts`, `shops`, `topics`, `texts`, `places` (map.json by lowered id), `people` (key -> duty spots), `person_ways(key,
dt)`, `thing_open(thing, dt)`, `prompts_near(xy, z, r=3, plot=None)`, `route(a, b)`, `resolve(id)` (any id with a
ground position), `booth` (the owner's goods and prices from BoothOwner.h), `text(key, lang)`.

## Owners (night of 2026-12-22/23)

- `firstdays.py`, `quests.py` (the quest follower `Player`, and `Focused`: the same follower taking no offers,
  `--player quests:Focused`; its findings must be explained in `quests_focused_allow.json`), this README: branch
  interact-1222-r16p. Suite rows `firstdays.quests`, `firstdays.quests_focused` (tools/run_all_suites.sh).
- `wander.py` (the wanderer: barks, boards, map markers) and `birds.py` (the bird player): their own agents, on top of
  `origin/interact-1222-r16p`. Extend the driver only by adding methods; keep the verbs' meaning.

## What is not modelled

The birds' real trust (feeder visits and taming are fixed waits: `F.BIRD_*`), residents' free time (only duties place a
person), weather, festivals, fishing luck, the camera's frames, the cruise. Such steps are listed as "steps the
day-player cannot model" in the report; they are never counted as done.
