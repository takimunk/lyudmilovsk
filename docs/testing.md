# Offline checks

Everything that can be checked without Unreal runs on Linux or a Mac in one command:

    tools/run_all_suites.sh            # everything, ~20 min (birdsim alone ~6)
    tools/run_all_suites.sh --quick    # skips the slow rows, ~6 min
    tools/run_all_suites.sh --only peoplesim,check_data

It prints one table (a row per check: PASS, FAIL or SKIP, its time, the last line that says how it went) and exits with
the number of failed rows. Each row's full output is in `Saved/Suites/<row>.log`. Run it before you push anything that
touches the plain-C++ models under `Source/Lyudmilovsk/Private` (people, animals, birds, weather, sea, winter, fishing,
festivals, the railway and the cable car), a generator under `tools/`, or a data file under `Content/**.json`.

Setup: `clang++`, `python3` (PIL for `underwater.bed`), and the two LFS worlds the animal and bird suites read:

    export GIT_LFS_SKIP_SMUDGE=1
    git lfs pull --include=unreal/Lyudmilovsk/Content/AnimalsData/animal_world.bin,unreal/Lyudmilovsk/Content/BirdsData/bird_world.bin

## What it runs

1. **The host suites**, every mode of every `tools/*/run.sh` (each builds the game's own model sources with a small
   driver): animalsim, audiosim, barksim, birdsim, festivalsim, fishing, peoplesim (with and without the gitignored
   railway timetable `Content/Railway/railway_built.json`), railsim, sea, transportsim, underwater, weather, winter.
   They are built with `-Wall -Wshadow -Wunreachable-code-loop-increment -Werror`, the warnings the Mac's Unreal build
   treats as errors, so a shadowed local in a model source fails here before it costs a Mac build. Every `run.sh` takes
   extra flags from `EXTRA_CXXFLAGS` (`EXTRA_CXXFLAGS=-g tools/peoplesim/run.sh test`); `--no-werror` drops `-Werror`.
2. **The generators** whose output is committed and reproducible here: `city_plan.py`, `academ_fountain.py`,
   `academ_wires.py`, `restaurant/seats.py`, `city/plot_perf_audit.py --check` (the perf audit per plot,
   `docs/audits/plot_perf.md`: fails on a hard budget too), `town/town_life.py --addons` (the post-steps over the committed town; the seeded town itself is never made again), `barks/build_barks.py` (and its PROBLEM lines: a
   condition no townsperson can meet), the string scripts (`restaurant/strings.py`, `lobby_strings.py`,
   `smoking_strings.py`, `characters/nao_strings.py`). Each is run and its committed output must not change; a changed
   output means the committed file is stale (or the generator changed and the data was not regenerated). The tree is put
   back as committed afterwards (`--keep` leaves the new output to look at or commit). A row whose output files are
   already modified in your tree is SKIPped, not judged. `railway.py --check` and `transport.py --check` run too.
   Not judged: the generators that read the built terrain (`public_spaces.py`, `people_map.py`, `animal_map.py`,
   `bird_habitats.py`, `europa/europa_site.py`): a terrain built here (`tools/underwater/run.sh bed` writes one to
   `Saved/Underwater/bed`; copy `terrain_in.json` and `terrain_out.bin` to `unreal/Lyudmilovsk/Saved/World/` for them)
   differs from the Mac's by centimetres to a couple of metres, so regenerate those on the Mac.
3. **`tools/check_data.py`**, the cross-checks between data files (exit 1 on a problem; `-v` lists every note):
   - no duplicate ids anywhere (people, places, flats, activities, festivals and their phases, quests with their stages
     and objectives, teleports, map places, dishes, fishing spots, plan plots and spots, counters) and no duplicate key in
     one JSON object (the string tables included: `json.load` would silently keep the last);
   - every reference resolves: friends, households, duties (activity, place), likes and start activities of people;
     counters' sellers (who must have that duty), activities and goods; fair stalls, menu dishes, foods, food stalls;
     activities' place kinds; festival venues; quests' reach/talk/item/festival targets and rewards; teleports' names
     and places; fishing spots' and kitchens' plan plots;
   - items are `LyudInventory.cpp`'s (plus `FishingModel.cpp`'s fish): each has `item.<id>.name`/`.desc` and an icon
     `Content/Inventory/Localized/ru/T_Icon_<id>` (what `ULyudInventoryUI::IconBrush` loads); prices >= 0, counts >= 1;
   - coordinates inside the map (`UI/map.json` frame + 50 m), heights between -80 and 250 m; a seat 0.2..1.3 m over its
     floor (0 only for stand, staff, counter, board, sit_ground, ...);
   - wake/bed and duty hours in the day, no two duties of one person overlapping on a day; festival phases at one venue
     not overlapping; fishing kitchens open before they close;
   - names: `npc.<key>.name` for every person, `place.<id>.name` for every map place and public-space area,
     `festival.<id>.name`, the quests' title/desc/log/obj keys; a story person's model (`mesh`, then `body` once made) is
     a committed `SK_<name>`; a townsperson's body is `Town/R_<key without t_>`, as `town_looks.json` says;
   - voices: every speaker with `line.<speaker>.*` lines has an entry in `localization/voice.json`.
   Add a check here when you add a data file that names ids of another.
4. **`tools/check_localization.py`**: the string tables (same keys and placeholders in ru/en/ja, every item's icon
   source picture).
5. **`tools/check_engine_data.py`**: rules of engine code and data that guard bugs the Mac found (the engine cannot be
   built here): no `ANpcBody::Drive` with a seated clip (Sit, Read, Eat, Computer, Work) at a literal seat height of 0
   (the cook sat on the air at the range), the station halls' seats have a seat's height and the stands none, an
   interior act taken for a radio only by a `*_radio` wildcard is a machine (the radio club's note), the life jacket's
   own Vest slot and every slot's name key.
   **`tools/check_braces.py`** and **`tools/check_member_shadow.py`** (seconds each, over every .cpp/.h of
   `Source/`, tokenized by `tools/cpp_lex.py`: comments, strings incl. raw and `TEXT("…")`, preprocessor lines
   skipped): the first finds a file whose `{ } ( ) [ ]` don't balance (a merge that kept both sides' `}`), with the
   line where the count went wrong and the first `}` indented unlike its opener; the second finds what clang's
   `-Wshadow` stops the Mac on most: in a member function (in the class or `Class::Func`), a parameter, local,
   range-for variable, structured binding or a `[this]` lambda's parameter/local named like a field or a static
   data member of its own class (or of a class it is nested in; static functions: static members only). Like clang it
   leaves constructor parameters, base classes' fields and lambdas without `this` alone (`--with-bases` lists
   inherited names as notes). Accepted exceptions go in its `KNOWN` with a reason.
6. **`tools/city/check_bench_seats.py`**: the town buildings' benches and seats, built in memory (seconds per type): a
   seat surface under every sitting point, a bench's board in the same mesh as its legs (the school's courtyard benches
   had their board in the Detail mesh: two concrete legs and the pupils on air between them in the game), and no
   sitting point in a door's way. Points already known go in `tools/city/bench_seats_known.json` with why.
7. **`tools/check_stairs.py`**: every public stair walked by the hero's numbers (`PlayerMaxStepHeight`,
   `PlayerWalkableFloorDeg` in `CharacterStandard.h`) on the ground the terrain gives (the built `terrain_out.bin` when
   there is one, `--terrain DIR` for another, else `terrain.macro_z`): the old club stair (`public_spaces.json`: no tread
   or landing under the ground, risers, its keep_flat corridor), the cliff stair on the Aton coast (the manifest's
   flights and ramps against the ground), the square's stage steps (their colliders read from `CityKit.cpp` `Stage()`),
   the town's stairs' pitch, and the dev teleports `cliff_stair` (the head of the first flight) and `city.p_pier`
   (outside the tower). **`tools/city/check_harbour.py`**: the harbour's dressing on the pier (`_harbour.py`, built in
   memory): a harbour lamp standard under every pier light of `public_spaces.json` and no kit lamp left there, the
   deck's middle lane clear, no piece on a seat, standing slot, stroll path, kit bench or bin, nothing solid at the
   rowing boat's landing, no dev teleport on a piece. **`tools/check_fire_light.py`**: the open fires' candelas and flame glow against the sky's sun,
   the street lamps and the night's opened exposure (`Public/World/LyudFireLight.h`).
8. **`tools/check_packaging.py`**: what a cooked, staged build will lack that the editor forgives (about a second, no
   content needed): every run-time read under `Content` is in a staged folder and in git with that letter case, every
   path-loaded asset folder is always-cooked, no read outside `Content`, no write under it, `#include` case, backslashes,
   ru/en/ja complete, the ICU preset. `--strict` on the cooking machine: the per-checkout files (built json, books,
   films, the forest mask) must be there too. `tools/check_package_paths.py` is its slower companion that also lists
   the assets an import script must make (docs/packaging.md).
9. **`tools/check_ui_glyphs.py`**: every character in the ru/en/ja string tables and the source's `TEXT("…")` literals has
   a glyph in the interface's font (M PLUS 1p for the ranges `Private/UI/LyudFonts.cpp` sends to it, else the engine's
   Roboto by a conservative list; ₽ is the restaurant card's own). Standard library only, under a second.
10. **`tools/check_unconnected_sounds.py`**: every sound id or `/Game/Audio` path the C++ names (any literal in a sound
   call's argument, a file's own wrappers, the names it reads, model headers, path templates) and the town's data
   (`Content/City/interiors.json`, sound points) plays: an imported pool, a C++ table stand-in, a lazy pool; and of the
   right kind (no loop through `PlayEffect`, no one-shot through `AttachLoop`). `tools/check_dead_fades.py`: a Slate
   `OnPaint` that ignores its `FWidgetStyle` under a fade (`SetRenderOpacity` on it, an `SLyudFade` around it), an audio
   fade of 0 s, a material parameter no builder names. Both have an allow-list (`tools/check_*_allow.json`, a reason per
   line; a stale line fails). `tools/city/silent_sounds_audit.py --strict` (the full report) also runs.
11. **What was written but never connected** (docs/audits/unconnected_j_1222.md; each exits 1 on an error, with an
   allow-list of reasons inside): `tools/check_event_wiring.py` (every event a quest, the diary, a rumour or a circle
   listens for is sent by the code or the data with that kind and target; `--orphans` lists events nobody hears),
   `tools/check_save_roundtrip.py` (a model's saved keys are read back and its read keys written, save records written
   and read under one key, saved structs' members flagged SaveGame, game-instance fields cleared on a load),
   `tools/check_unused_lines.py` (a word of a family the code says key by key that nothing ever says).

## Tonight's features together (tools/togethersim)

`tools/togethersim/run.sh` plays one game week, Monday 7 to Sunday 13 June 2027, with everything of the 2026-11-20 night on
at once: Big Sun Day on the Saturday (a day off, the eve on Friday), the children's kites in the calendar's wind, the three
cups, the small jobs, the post round, the allotment's neighbour, the hero on the sanatorium's course. The week runs on the
real people's life, festivals, city things and cups (`togethersim.cpp`) and checks, minute by minute, that a job with hours
of its own has its boss really at work, that a cup's bracket seats nobody at work, at school, asleep or at a festival, that
the postman and the neighbour are free in their hours, and that the day off does what the others assume.
`check_together.py` (`run.sh data`, seconds) checks the data side: nobody named by two systems for the same hours, the
boards' jobs staffed by the shifts, a planned week of the hero that holds all of it with the walks between, no selling at a
profit, the week's pay against what tonight's things cost, the icons pinned, the quests' events sent by code.
`run_all_suites.sh` runs both (`togethersim.data`, and `togethersim.week` outside `--quick`: about four minutes).

## Children's games in the yards (tools/yardsim)

`tools/yardsim/run.sh` (docs/yard_games.md) checks that the generated yard data is up to date (`tools/yard/yard_areas.py
--check`), plays each game's rules from a script (hopscotch turns and misses, rope swaps, hide-and-seek rounds, goals,
tags, leaving, the end), the hero hiding and seeking, then a Monday and a Saturday afternoon (13:00–20:30) of the real
town's children on the real people's life: they go out to the yards, games start and end, roles hold, nobody is in two
games. `run.sh rules` is the seconds-long part; `run_all_suites.sh` runs it as `yardsim.rules`, and the whole thing as
`yardsim.town` outside `--quick` (about a minute).

Known failures on main (2026-11-13): `audiosim.test` (2: thunderstorm peak, far-storm rumble), `check_data` and
`check_localization` (the fishing gear, the fish, the diner's fish and the restaurant's dishes have no imported icon).

## In the engine

The engine's own tests are not part of this (they need the Mac): `unreal/scripts/test_*.sh` run offscreen plays
(see each script's header), and the developer mode (`docs/dev_mode.md`) jumps to any quest step, place or time to look.
