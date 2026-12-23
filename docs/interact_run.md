# Interact runs: the Mac's hand lists as one automatic engine run

`lyud.Run.Interact` walks the hero from thing to thing in the running game, uses each one the way the player does (the
same key through the player controller: E, G, R, T, Y, LMB...), and checks in the engine that the hand moved, the sound
played, the visible state changed and the saved result is there. One screenshot per item, one log line per item, one
HTML page for the whole run. The items are data (a json list), so a PR adds lines, not code.

Code: `Private/Dev/LyudInteractRun.cpp` (the driver, compiled out of Shipping), `Public/Dev/LyudSoundLog.h` (a ring
buffer of the last 64 effects the soundscape played, Shipping: nothing), two getters on `UHeroReachComponent`
(`GetTouchOwner` / `GetOverrideOwner` / `GetHoldOwner` / `GetLeftOwner`) and `ULyudCityThings::FindThingLocation`.
Lists: `Content/Dev/interact_run/*.json`. Runner: `unreal/scripts/test_interact_run.sh`. Page:
`tools/interact_run_report.py`. Offline lint: `tools/check_interact_run.py` (in `tools/run_all_suites.sh`).

## Running it on the Mac

    unreal/scripts/test_interact_run.sh run_a                 # the whole list, offscreen, through the UE queue
    unreal/scripts/test_interact_run.sh run_a door_push,bench_sit   # some items only
    open unreal/Lyudmilovsk/Saved/InteractRun/run_a/index.html
    HAND=empty unreal/scripts/test_interact_run.sh run_a      # nothing in the hand before every item -> run_a_empty/
    HAND=bag   unreal/scripts/test_interact_run.sh run_a      # the feed bag in the hand before every item -> run_a_bag/

The script waits for a free slot (`tools/wait_ue_queue.sh`), starts `-game -RenderOffscreen` on `Lvl_Scene01` with the
quiet args, lets the town come up (`WARMUP`, 45 s), runs `lyud.Run.Interact Dev/interact_run/run_a.json ... quit`,
copies the log to `Saved/InteractRun/<run>/run.log` and builds the page. Exit code: the report's (non-zero on any FAIL or
on a run that did not finish). Env: `WARMUP` (s), `TIMEOUT` (s, default 1500), `RES` (1600x900), `EXTRA` (more engine
args), `UE_ROOT`.

In a game already running (the editor's PIE or a dev build): the console line `lyud.Run.Interact
Dev/interact_run/run_a.json [only=a,b] [hand=empty|bag] [quit]`, `lyud.Run.Interact stop` stops it. `lyud.Run.Sounds` logs the sound ring
buffer, `lyud.Run.Hand` logs who has the hand now.

**The hand at the start of each item.** A new game starts with the feed bag in the hand while `lyud.StartFeed` is on (5
by default), and so does a real player. With no `hand=` the run leaves the hand as the game has it. `hand=empty` runs
`Inventory.Equip none` before every item, and `hand=bag` gives feed when there is none and runs `Inventory.Equip
bird_feed`, in both cases before the item's own `setup`, so an item that equips something itself still gets it. Items
that `take` the feed get no bag. With the bag, every item with a `hand` `touch` check must also see the bag back in the
hand (a hold owned by `BirdTameSubsystem`) within 4 s of its clean exit, or it FAILs with "the feed bag did not come
back". A deliberate touch (a door, a lamp, a counter, a board) puts the carried bag away for the moment of the touch
(`UHeroReachComponent::Touch`, `bOverCarry`); the railing's touch and the feeder's pour leave it in the hand.

## Output

Per item one line in the log, then a summary:

    InteractRun: door_push PASS hand touch LyudDoor at 0.31 s; sound sail_cleat_snap at 0.27 s; state ok
    InteractRun: bench_sit FAIL hand: no hold/override/touch from LyudBenchSit within 6.0 s
    InteractRun: done run_a 41 items, 38 passed, 3 failed

and a detail line per check (`InteractRun:   door_push check 2 sound ... ok`). Screenshots:
`Saved/InteractRun/<run>/<item>.png` (with the HUD, so the prompt is in the picture). `tools/interact_run_report.py
<log> <list.json> <out dir>` writes `index.html` there: per item the name, the PR, pass/fail, the reason, the picture;
items the run never reached are listed as NOT RUN. It exits 1 on any FAIL or NOT RUN.

## The list format

```json
{
  "run": "run_a",
  "about": "PRs #286, #290, #294: the 'On the Mac, in order' lists and the audits' engine sections",
  "defaults": {"timeout": 12, "settle": 2.5, "wait": 0.5},
  "setup": ["lyud.Language en", "lyud.Weather.Preset clear"],
  "items": [
    {
      "id": "door_push",
      "pr": 286,
      "title": "A door from the push side: hand on the lever, lever down, the click, then the swing",
      "time": "12:00",
      "tp": "sailing.school",
      "aim": {"actor": "LyudDoor", "side": "push", "stand": 140, "z": 100},
      "act": ["E"],
      "checks": [
        {"kind": "hand", "what": "touch", "owner": "LyudDoor"},
        {"kind": "sound", "id": "sail_cleat_snap"},
        {"kind": "state", "cmd": "lyud.Door.List {actor}", "match": "open 1"}
      ],
      "timeout": 6,
      "after": [{"cmd": "lyud.Door.Toggle {actor}"}]
    }
  ]
}
```

### An item, in the order the run does it

| Field | | |
|---|---|---|
| `id` | required | unique in the list, `[a-z0-9_]+`; the screenshot's name |
| `pr` | required | the PR number whose list it comes from (the page groups by it) |
| `title` | required | what must happen, in a line (the page shows it) |
| `skip` | | a reason: the item is listed as SKIP and not run (a thing that needs a mesh first) |
| `weekday` | | `mon`..`sun`: the clock moves on to that weekday (`lyud.City.Weekday`), same time of day |
| `time` | | `"HH:MM"`: the clock is set (after the teleport, whose own `time` it overrides) |
| `weather` | | a preset name for `lyud.Weather.Preset` |
| `money` | | the pocket's roubles are set to this |
| `give` | | `{"item": n}`: the pocket is topped up to n of each |
| `take` | | `["item"]`: these are taken out of the pocket (a "without a ticket" case) |
| `quest` | | `{"id": "<quest>", "stage": "<stage id or number>"}`: `Dev.Quest` jumps there (its `dev` block runs) |
| `setup` | | console lines run before the teleport (`Dev.Do`, `lyud.*`, `Inventory.*`...) |
| `tp` | | a teleport id (`Dev.Tp`: teleports/*.json, map.json places, the city plan's plots, code points) |
| `tp_at` | | `[x, y, z, yaw]` world cm instead; `z` the feet, `null`: onto the ground |
| `settle` | | seconds after the teleport before anything else (streaming, landing); default from `defaults` |
| `aim` | | what to face, below |
| `prep` | | console lines after the aim, before the act; `{actor}` is the aimed actor's name, `{thing}` the thing id |
| `act` | | the steps, below; empty: nothing pressed (the setup or a `cmd` did it) |
| `checks` | | the conditions, below; all must be met within `timeout` seconds of the act |
| `wait` | | the least seconds after the act before the item may pass (a beat that must not come early) |
| `timeout` | | seconds; past it the item FAILs with the checks still unmet and the run goes on |
| `save` | | `true`: once the checks pass, the game is saved to the slot `InteractRun`, loaded, and the checks marked `"saved": true` (or every money/item/stamp/quest/state check when none is marked) are checked again |
| `look` | | for a picture-only item with no `checks` (a text that must fit, a fade): what a person must see in its picture. It logs `LOOK`, not `PASS`, and the page marks it blue |
| `shot` | | when the picture is taken: `"end"` (default: when the checks are met or at the timeout), `"hand"` (the moment the hand check is first met), or seconds after the act |
| `note` | | a remark for whoever reads the list (a guess to confirm on the Mac); not used by the run |
| `after` | | steps after the shot (the clean exit: `"Escape"`, `{"cmd": "lyud.City.Game quit"}`); errors here are logged, not judged |

### `aim`

One target, then where to stand and look:

| Field | |
|---|---|
| `thing` | a city thing id (`Content/City/interiors.json` "things": `P-STORE/f1_cakes`): its point |
| `actor` | a class or actor name part (`LyudDoor`, `LyudBike`, `VendingMachine`): the nearest such actor to the hero (within `radius` cm, default 3000); a door's target is its passage centre, others their bounds' centre |
| `at` | `[x, y, z]` world cm |
| `look` | `[yaw, pitch]` degrees, no target: just turn |
| `pitch` | degrees, with no target: keep the way he faces (the teleport's), only look up or down (a bench's seat) |
| `door` | with `actor`: `shut` (only a shut, unlocked door), `open`, `any` (default) |
| `radius` | with `actor`: cm round the hero to look in (default 3000) |
| `z` | cm added to the target's height (a door's handle height: 100) |
| `stand` | cm: the hero is moved to this horizontal distance from the target (on his floor), then faces it |
| `side` | with `stand`: `push` / `swing` (a door: against or along its swing), `front` / `back` (the actor's forward), default from where he is |

The run waits until the target exists (a thing's data still being read, an actor not yet spawned) up to the item's
timeout. A thing aim also checks the thing is what the hero has in view (the prompt's pick) before the act; when it is
not, the act still runs and the reason says `not in view`.

### `act` steps

A list; a plain string is a key. Each step one of:

- `"E"` or `{"key": "E", "hold": 0.1}`: pressed through the player controller (`APlayerController::InputKey`, the path a
  real key takes), released after `hold` seconds (default one frame). Key names are UE's (`E`, `G`, `R`, `T`, `Y`, `Q`,
  `X`, `N`, `P`, `K`, `F`, `Tab`, `Escape`, `SpaceBar`, `LeftMouseButton`, `One`..`Nine`). `"via": "slate"` sends it
  through Slate instead (`FSlateApplication::ProcessKeyDownEvent`, as the keyboard does: for a page or a screen that reads
  its keys as a Slate widget, the trade screen's rows, the library catalogue).
- `{"cmd": "lyud.City.Game press"}`: a console line (for what has no key, or a dev shortcut that stands in for minutes).
- `{"wait": 1.5}`: seconds.

Checks start counting at the first step (sounds and hands seen during the later steps count).

### `checks`

Each is met once and stays met (a touch that lasted 0.3 s counts). `"not": true` turns one round: it must never be met
during the item (the item then always runs to its `wait`). `"phase": "before"` checks it between the aim and the act
(`prompt`, `thing` checks are `before` by default).

| `kind` | Fields | Met when |
|---|---|---|
| `hand` | `what`: `touch`, `override`, `hold`, `left`, `reach` (a Pick/Take/Drink/Eat runs), `any`; `owner`: a class or object name part (`LyudDoor`, `LyudCityThings`, `VendingMachine`; empty: anyone) | the hero's `UHeroReachComponent` has it from that owner |
| `sound` | `id`: a pool id or a list of them (an asset name `S_<id>_NN` matches its id too) | the soundscape played it (`PlayEffect`/`PlayAt`/`PlaySoundAt`) since the act; a pool with no imported sound does not count |
| `state` | `cmd`: a console line (`{actor}`/`{thing}` filled in), `match`: a regex | a line the command logs matches (asked twice a second, not every frame) |
| `money` | `delta` (from just before the act, after the item's own `money`), `delta_min`/`delta_max` (a price not known: `delta_max: -1`), or `min`/`max` | the pocket's roubles |
| `item` | `id`, `delta` / `delta_min` / `delta_max` / `min` / `max` / `count` | the pocket's count of the item |
| `stamp` | `stamp`: `set/piece` | `ULyudCityThings::HasStamp` |
| `quest` | `quest`, `stage` (a stage id or `done`) | `ULyudQuests::StageId` |
| `prompt` | `owner` (as `hand`); `phase` before by default | the HUD's prompt is up and its owner matches |
| `thing` | `id` (default the aimed thing); before by default | the city things have it in view |
| `seated` | - | the hero is seated (`AHeroCharacter::IsSeated`, a city thing's seat, a park bench) |
| `bike` | `what`: `on` or `leading` | the hero rides or leads a bike |

`money`, `item`, `stamp`, `quest`, `state` are rechecked after the load of a `save` item; `hand` and `sound` are not.

## Rules for adding items

- One item per thing the Mac's list says to look at; the title says what must happen, in the PR's words.
- Prefer a real key over a console shortcut; use `cmd` only for what would take game minutes (a fish to bite) or a
  setup (a fire lit, a bike brought).
- Give every item its own `timeout` when the beat is longer than the default 12 s; keep the whole list under ~15
  minutes (`tools/check_interact_run.py` prints the estimate: per item settle + steps + timeout, plus ~45 s per save).
- `save` costs a level reload (~30-60 s): one or two per list, on the items whose saved result matters most.
- Every name must exist: `tools/check_interact_run.py` checks teleports, things, stamps (collections), items, quests and
  stages, sound ids (an imported `S_<id>_NN`, a sound alias), key names and check kinds, and that each item has a
  timeout (its own or the default).
- The driver is not a fix: an item that fails is a finding for the PR it came from.

## The lists

| List | Items | From |
|---|---|---|
| `run_a.json` | 48 (6 SKIP with the reason what is missing to run them) | #286, #290, #294: the "On the Mac, in order" lists and the audits `first_hours_{a,b,d}`, `interior_touch_r10/r11`, `long_activities_{f,g,h}` |
| `run_b.json` | | #298-#327 |

A SKIP item is a finding too: its reason names what the game lacks for a run to reach it (a name to aim at, a dev step).
