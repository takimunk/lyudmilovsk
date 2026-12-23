#!/usr/bin/env bash
# Every offline check of the game in one go (docs/testing.md): the plain-C++ host suites (tools/*/run.sh, built with the
# Mac's warnings as errors), the deterministic data generators (their committed output must not change), the data's
# cross-checks (tools/check_data.py) and the string tables (tools/check_localization.py). Prints one table; the exit code
# is the number of failed rows. Run from anywhere; no engine, no network.
#
#   tools/run_all_suites.sh             everything (~20 min; birdsim alone ~6)
#   tools/run_all_suites.sh --quick     skips the slow rows (birdsim, barksim's en/ja days, peoplesim summary,
#                                       audiosim render, underwater bed, peoplesim sailing, wfair_edges, circles, pursuits'
#                                       week and two weeks, sailfleetsim test): ~6 min
#   tools/run_all_suites.sh --only peoplesim,check_data    rows whose name contains one of these words
#   tools/run_all_suites.sh --keep      leaves a generator's changed output in the tree (default: put back as committed)
#   tools/run_all_suites.sh --no-werror warnings are not errors
#
# Logs: Saved/Suites/<row>.log. Needs clang++, python3 (with PIL for underwater bed). The LFS worlds that animalsim and
# birdsim read (Content/AnimalsData/animal_world.bin, Content/BirdsData/bird_world.bin) must be pulled:
#   git lfs pull --include=unreal/Lyudmilovsk/Content/AnimalsData/animal_world.bin,unreal/Lyudmilovsk/Content/BirdsData/bird_world.bin
# Without them (a checkout without LFS has only pointer files) the rows that need the animals' grid (animalsim, barksim,
# mannersim) are SKIP "needs LFS", not run: some of them would exit 0 having checked nothing.
# Known on main: birdsim test ~6 failures; instrumentsim's cost check (< 60 ms) can fail on a loaded machine;
# check_data and check_localization list data problems. gen.town_life runs town_life.py --addons: the post-steps over the
# committed town, which must leave it as it is. The seeded town under them is not made again (a full town_life.py run
# gives another shuffle of homes, jobs and friends, not even the committed one at the commit that wrote it): never
# commit a full run's output.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 1
LOGS="$ROOT/Saved/Suites"
mkdir -p "$LOGS"

QUICK=0
KEEP=0
WERROR=1
ONLY=""
while [ $# -gt 0 ]; do
	case "$1" in
	--quick) QUICK=1 ;;
	--keep) KEEP=1 ;;
	--no-werror) WERROR=0 ;;
	--only) shift; ONLY="${1:-}" ;;
	-h|--help) sed -n '2,24p' "$0"; exit 0 ;;
	*) echo "unknown option $1 (see --help)"; exit 2 ;;
	esac
	shift
done

export EXTRA_CXXFLAGS="-Wall -Wshadow -Wunreachable-code-loop-increment${EXTRA_CXXFLAGS:+ $EXTRA_CXXFLAGS}"
[ "$WERROR" = 1 ] && EXTRA_CXXFLAGS="$EXTRA_CXXFLAGS -Werror"

CONTENT="unreal/Lyudmilovsk/Content"
RAIL="$CONTENT/Railway/railway_built.json"
NAMES=()
RESULTS=()
TIMES=()
NOTES=()
FAILS=0

wanted() {   # wanted <row> [slow]
	if [ -n "$ONLY" ]; then
		local w
		for w in ${ONLY//,/ }; do
			case "$1" in *"$w"*) return 0 ;; esac
		done
		return 1
	fi
	[ "$QUICK" = 1 ] && [ "${2:-}" = slow ] && return 1
	return 0
}

record() {   # record <row> <PASS|FAIL> <seconds> <note>
	NAMES+=("$1"); RESULTS+=("$2"); TIMES+=("$3"); NOTES+=("$4")
	[ "$2" = FAIL ] && FAILS=$((FAILS + 1))
	printf '%-34s %-4s %5ss  %s\n' "$1" "$2" "$3" "$4"
}

# the last line of a log that says how it went (counts), for the table
summary_of() {
	local l
	l="$(grep -aiE 'pass|fail|all ok|problems|error|warning:' "$1" | tail -1)"
	[ -n "$l" ] || l="$(grep -av '^[[:space:]]*$' "$1" | tail -1)"
	printf '%s' "$l" | cut -c1-90
}

# the animals' walk grid is in LFS: a pointer file starts with "version"
ANIMAL_GRID="$ROOT/$CONTENT/AnimalsData/animal_world.bin"
LFS_GRID=1
[ "$(head -c 7 "$ANIMAL_GRID" 2>/dev/null)" = "version" ] && LFS_GRID=0

# grid_suite <row> <slow|-> <command...>: a suite that reads animal_world.bin; SKIP when that is only an LFS pointer
grid_suite() {
	wanted "$1" "$2" || return 0
	if [ "$LFS_GRID" = 0 ]; then
		record "$1" SKIP 0 "needs LFS: animal_world.bin is a pointer (git lfs pull, see the top of this file)"
		return 0
	fi
	suite "$@"
}

# suite <row> <slow|-> <command...>: passes when the command exits 0
suite() {
	local row="$1" slow="$2"
	shift 2
	wanted "$row" "$slow" || return 0
	local log="$LOGS/$row.log" t0=$SECONDS rc
	"$@" > "$log" 2>&1
	rc=$?
	local note
	note="$(summary_of "$log")"
	if [ $rc -eq 0 ]; then
		record "$row" PASS $((SECONDS - t0)) "$note"
	else
		record "$row" FAIL $((SECONDS - t0)) "exit $rc: $note"
	fi
}

# generator <row> <output paths (space separated)> <command...>: passes when the generator runs and its committed output
# does not change. A path that is already modified before the run is skipped (yours to commit), not judged.
generator() {
	local row="$1" outs="$2"
	shift 2
	wanted "$row" || return 0
	local log="$LOGS/$row.log" t0=$SECONDS rc dirty
	# shellcheck disable=SC2086
	dirty="$(git status --porcelain -- $outs)"
	if [ -n "$dirty" ]; then
		record "$row" SKIP 0 "output already modified here: commit or restore it first"
		return 0
	fi
	"$@" > "$log" 2>&1
	rc=$?
	local changed
	# shellcheck disable=SC2086
	changed="$(git status --porcelain -- $outs)"
	if [ $rc -ne 0 ]; then
		record "$row" FAIL $((SECONDS - t0)) "exit $rc: $(tail -1 "$log" | cut -c1-80)"
	elif [ -n "$changed" ]; then
		# shellcheck disable=SC2086
		git diff --stat -- $outs >> "$log"
		record "$row" FAIL $((SECONDS - t0)) "committed output is stale: $(echo "$changed" | wc -l) file(s), see $row.log"
	else
		record "$row" PASS $((SECONDS - t0)) "output unchanged"
	fi
	if [ "$KEEP" = 0 ] && [ -n "$changed" ]; then
		# shellcheck disable=SC2086
		git checkout -q -- $outs 2>/dev/null
		# shellcheck disable=SC2086
		git clean -q -f -- $outs 2>/dev/null
	fi
}

echo "suites: $ROOT (EXTRA_CXXFLAGS=$EXTRA_CXXFLAGS)"
printf '%-34s %-4s %6s  %s\n' "row" "" "time" "result"

# --- 1. the host suites (tools/*/run.sh), every mode -----------------------------------------------------------------
grid_suite animalsim.test           - bash tools/animalsim/run.sh test
grid_suite animalsim.day            - bash tools/animalsim/run.sh day 6 2
suite atonsim.test                - bash tools/atonsim/run.sh test
suite photosim.test               - bash tools/photosim/run.sh test
suite audiosim.test               - bash tools/audiosim/run.sh test
suite audiosim.fountain           - bash tools/audiosim/run.sh fountain
suite audiosim.weather            - bash tools/audiosim/run.sh weather
suite audiosim.render             slow bash tools/audiosim/run.sh render
suite beachsim.test               - bash tools/beachsim/run.sh test
grid_suite barksim.test             - bash tools/barksim/run.sh
grid_suite barksim.day.ru           - bash tools/barksim/run.sh day ru
grid_suite barksim.day.en           slow bash tools/barksim/run.sh day en
grid_suite barksim.day.ja           slow bash tools/barksim/run.sh day ja
suite townchatsim.test            - bash tools/townchatsim/run.sh
suite birdsim.test                slow bash tools/birdsim/run.sh test
suite festivalsim.test            - bash tools/festivalsim/run.sh test
suite festivalsim.year            - bash tools/festivalsim/run.sh year 2026
suite festivalsim.at              - bash tools/festivalsim/run.sh at 2026-08-15 20.0
suite fishing.test                - bash tools/fishing/run.sh -v
suite booksim.reading             - bash tools/booksim/run.sh reading
suite railsim.test                - bash tools/railsim/run.sh test
suite railsim.table               - bash tools/railsim/run.sh table
suite sailschoolsim.test          - bash tools/sailschoolsim/run.sh
suite sailschoolsim.week          - bash tools/sailschoolsim/run.sh week 2026 7 6
suite sailschoolsim.scenario      - bash tools/sailschoolsim/run.sh scenario
suite sailsoundsim.test           - bash tools/sailsoundsim/run.sh
suite cruisesim.test              - bash tools/cruisesim/run.sh test
suite cruisesim.table             - bash tools/cruisesim/run.sh table
suite pokersim.test               - bash tools/pokersim/run.sh test
suite pokersim.play               - bash tools/pokersim/run.sh play 7 3 ru
suite bandsim.test                slow bash tools/bandsim/run.sh test
suite seascapesim.test            - bash tools/seascapesim/run.sh test
# peoplesim reads the gitignored railway timetable when it is there: once with it, once without
if wanted peoplesim; then
	[ -f "$RAIL" ] || python3 tools/railway.py > /dev/null 2>&1
fi
suite homesim.test                - bash tools/homesim/run.sh
suite circlesim.rules             - bash tools/circlesim/run.sh rules
suite circlesim.data              - bash tools/circlesim/run.sh data
suite lettersim.test              - bash tools/lettersim/run.sh
suite lettersim.story             - bash tools/lettersim/run.sh story ru
grid_suite mannersim.test           - bash tools/mannersim/run.sh
grid_suite mannersim.friends        - bash tools/mannersim/run.sh friends
suite gardensim.test              - bash tools/gardensim/run.sh
suite kitchensim.test             - bash tools/kitchensim/run.sh test
suite peoplesim.test              - bash tools/peoplesim/run.sh test
suite peoplesim.town              - bash tools/peoplesim/run.sh town
suite peoplesim.weather           - bash tools/peoplesim/run.sh weather
suite peoplesim.bookclub          - bash tools/peoplesim/run.sh bookclub
suite peoplesim.sailing           slow bash tools/peoplesim/run.sh sailing
suite peoplesim.wfair             - bash tools/peoplesim/run.sh wfair
suite peoplesim.festcrowd         - bash tools/peoplesim/run.sh festcrowd
suite peoplesim.wfair_edges       slow bash tools/peoplesim/run.sh wfair_edges
suite peoplesim.cruise            - bash tools/peoplesim/run.sh cruise
suite peoplesim.circles           slow bash tools/peoplesim/run.sh circles 14
suite peoplesim.day               - bash tools/peoplesim/run.sh day 6 2
suite peoplesim.summary           slow bash tools/peoplesim/run.sh summary
suite peoplesim.pursuits_rules    - bash tools/peoplesim/run.sh pursuits_rules
suite peoplesim.pursuits.off      - bash tools/peoplesim/run.sh pursuits 1 off
suite peoplesim.pursuits          slow bash tools/peoplesim/run.sh pursuits 7
suite peoplesim.pursuits.weeks    slow bash tools/peoplesim/run.sh pursuits 14
if wanted peoplesim.test.norail && [ -f "$RAIL" ]; then
	mv "$RAIL" "$RAIL.suites"
	trap 'mv -f "$ROOT/$RAIL.suites" "$ROOT/$RAIL" 2>/dev/null' EXIT INT TERM
	suite peoplesim.test.norail   - bash tools/peoplesim/run.sh test
	mv -f "$RAIL.suites" "$RAIL"
	trap - EXIT INT TERM
fi
suite looksim.test                - bash tools/looksim/run.sh test
suite looksim.weather             - bash tools/looksim/run.sh weather
suite sailsim.quick               - bash tools/sailsim/run.sh quick
suite sailsim.test                slow bash tools/sailsim/run.sh test
suite sailsim.polar               - bash tools/sailsim/run.sh polar
suite sailfleetsim.quick          - bash tools/sailfleetsim/run.sh quick
suite sailfleetsim.test           slow bash tools/sailfleetsim/run.sh test
suite sea.test                    - bash tools/sea/run.sh test
suite skyeventsim.test            - bash tools/skyeventsim/run.sh test
suite sky.foghue                  - bash tools/sky/foghue/run.sh Saved/FogHue/foghue.ppm
suite spacecraftsim.test         - bash tools/spacecraftsim/run.sh
suite spacecraftsim.cabin        - python3 tools/spacecraftsim/cabincheck.py
suite sea.days                    - bash tools/sea/run.sh days
suite sea.field                   - bash tools/sea/run.sh field
suite telescopesim.test           - bash tools/telescopesim/run.sh test
suite transportsim.test           - bash tools/transportsim/run.sh test
suite transportsim.town           - bash tools/transportsim/run.sh town
suite transportsim.board          - bash tools/transportsim/run.sh board
suite hallwalk.test               - bash tools/hallwalk/run.sh test
suite togethersim.data            - bash tools/togethersim/run.sh data
suite togethersim.week            slow bash tools/togethersim/run.sh brief
suite yardsim.rules               - bash tools/yardsim/run.sh rules
suite yardsim.town                slow bash tools/yardsim/run.sh
suite underwater.test             - bash tools/underwater/run.sh test
suite underwater.eco              - bash tools/underwater/run.sh eco -v
suite underwater.bed              slow bash tools/underwater/run.sh bed
suite weather.test                - bash tools/weather/run.sh test
suite weather.climate             - bash tools/weather/run.sh climate
suite weather.days                - bash tools/weather/run.sh days 2026 6 1 3
suite weather.winters             - bash tools/weather/run.sh winters
suite windsim.test                - bash tools/windsim/run.sh test
suite windsim.day                 - bash tools/windsim/run.sh day 2026 7 14
suite winter.test                 - bash tools/winter/run.sh test
suite winter.perf                 - bash tools/winter/run.sh perf
suite winter.images               - bash tools/winter/run.sh images
# (the suites that build with their own strict flags, not EXTRA_CXXFLAGS)
suite booksim.layout              - bash tools/booksim/run.sh
suite cinemasim.test              - bash tools/cinemasim/run.sh
suite citydress.test              - bash tools/citydress/run.sh
suite cityplan.test               - bash tools/cityplan/run.sh
suite citysim.test                - bash tools/citysim/run.sh
suite countersim.test             - bash tools/countersim/run.sh
suite daylog.test                 - bash tools/daylog/run.sh
suite funfairsim.test             - bash tools/funfairsim/run.sh
suite instrumentsim.test          - bash tools/instrumentsim/run.sh
suite kitesim.test                - bash tools/kitesim/run.sh
suite lighthousesim.test          - bash tools/lighthousesim/run.sh test
suite musicsim.test               - bash tools/musicsim/run.sh
suite papersim.test               - bash tools/papersim/run.sh
suite plantsim.test               - bash tools/plantsim/run.sh
suite questsim.test               - bash tools/questsim/run.sh
suite roundsim.test               - bash tools/roundsim/run.sh
suite topi.test                   - bash tools/topi/run.sh test
suite winterplaysim.test          - bash tools/winterplaysim/run.sh

# --- 2. deterministic generators: their committed output must come out the same ---------------------------------------
# (Generators that read the built terrain - public_spaces, people_map, animal_map, bird_habitats, europa_site, railway,
# transport - give slightly other heights on a terrain built here than on the Mac's, so they are not judged here;
# railway and transport have their own --check.)
generator gen.city_plan       "$CONTENT/City/city_plan.json"                     python3 tools/city_plan.py
generator gen.town_fluff      "$CONTENT/City/fluff_drifts.json"                  python3 tools/town_fluff.py
generator gen.academ_fountain "$CONTENT/Academgorodok/fountain.json"             python3 tools/academ_fountain.py
generator gen.academ_wires    "$CONTENT/BirdsData/wires.json"                    python3 tools/academ_wires.py
generator gen.restaurant_seats "$CONTENT/Restaurant/seats.json"                  python3 tools/restaurant/seats.py
generator gen.plot_perf       "docs/audits/plot_perf.md"                         python3 tools/city/plot_perf_audit.py --check
# (the town's post-steps, build_reading.py and sailing_people.py among them, over the committed town: the pets' and the
# book club's files are their output too, and the sailing school's members in City/sailing.json, which sailing_people.py
# binds to the town it is given. Not the seeded town itself: see "Known on main" at the top)
generator gen.town_life       "$CONTENT/PeopleData $CONTENT/Localization/town $CONTENT/AnimalsData/pets.json $CONTENT/Localization/pets $CONTENT/Reading/reading.json $CONTENT/Localization/reading $CONTENT/City/sailing.json" python3 tools/town/town_life.py --addons
generator gen.barks           "$CONTENT/Dialogue/town_barks.txt $CONTENT/Localization/barks" python3 tools/barks/build_barks.py
generator gen.letters         "$CONTENT/Letters/letters.json $CONTENT/Localization/letters" python3 tools/letters/build_letters.py
generator gen.friends         "$CONTENT/PeopleData/friends.json $CONTENT/Localization/friends" python3 tools/friends/build_friends.py
generator gen.weather_pull    "$CONTENT/PeopleData/weather_pull.json" python3 tools/town/weather_pull.py
generator gen.reading         "$CONTENT/Reading/reading.json $CONTENT/Localization/reading $CONTENT/PeopleData" python3 tools/reading/build_reading.py
generator gen.garden          "$CONTENT/Garden/garden.json $CONTENT/Localization/garden" python3 tools/garden/build_garden.py
generator gen.strings         "$CONTENT/Localization/strings_ru.json $CONTENT/Localization/strings_en.json $CONTENT/Localization/strings_ja.json" \
	bash -c 'python3 tools/restaurant/strings.py && python3 tools/lobby_strings.py && python3 tools/smoking_strings.py && python3 tools/characters/nao_strings.py'
if wanted barks; then
	# build_barks.py prints PROBLEM for a condition no townsperson can meet
	if grep -q '^PROBLEM' "$LOGS/gen.barks.log" 2>/dev/null; then
		record gen.barks.conditions FAIL 0 "$(grep -c '^PROBLEM' "$LOGS/gen.barks.log") PROBLEM line(s), see gen.barks.log"
	else
		record gen.barks.conditions PASS 0 "every condition is met by somebody"
	fi
fi
suite railway.check           - python3 tools/railway.py --check
suite transport.check         - python3 tools/transport.py --check
suite sailing.check           - python3 tools/sailing/sailing.py --check
suite sailing_people.check    - python3 tools/sailing/sailing_people.py --check
suite axis_lamps.check        - python3 tools/axis_lamps_patch.py --check
suite winter_walks.check      - python3 tools/winter/winter_walks.py --check
suite weekend_fair.check      - python3 tools/town/weekend_fair.py --check
suite circles.check           - python3 tools/circles/build_circles.py --check
suite town_circles.check      - python3 tools/town/town_circles.py --check

# --- 3. the data's cross-checks and the string tables -----------------------------------------------------------------
suite check_data              - python3 tools/check_data.py
suite check_localization      - python3 tools/check_localization.py
suite check_console_names     - python3 tools/check_console_names.py
# the engine runs' item lists (docs/interact_run.md): every teleport, thing, sound, stamp, quest, key and command exists
suite check_interact_run      - python3 tools/check_interact_run.py
suite check_engine_data       - python3 tools/check_engine_data.py
# what the Mac's compile would stop on first (docs/testing.md): a merge's extra or lost brace, a local or a parameter named
# like a field of its own class (clang -Wshadow)
suite check_braces            - python3 tools/check_braces.py
suite check_member_shadow     - python3 tools/check_member_shadow.py
suite check_bench_seats       - python3 tools/city/check_bench_seats.py
# every public stair walkable by the hero's step and slope, none buried in the ground; the dev teleports to them
suite check_stairs            - python3 tools/check_stairs.py
# the harbour on the pier (blender/city/buildings/_harbour.py): lamp standards under the pier lights, the walk lane,
# seats, the rowing boat's landing and the dev teleports kept clear
suite check_harbour           - python3 tools/city/check_harbour.py
# the open fires' light and flames on the sky's exposure scale (Public/World/LyudFireLight.h)
suite check_fire_light        - python3 tools/check_fire_light.py
suite check_packaging         - python3 tools/check_packaging.py
suite check_ui_glyphs         - python3 tools/check_ui_glyphs.py
suite check_unconnected_sounds - python3 tools/check_unconnected_sounds.py
suite check_dead_fades        - python3 tools/check_dead_fades.py
suite silent_sounds.strict    - python3 tools/city/silent_sounds_audit.py --strict
# what was written but never connected (docs/audits/unconnected_j_1222.md): events listened for that nobody sends, saved
# values never read back or never cleared, words written and never said
suite check_event_wiring      - python3 tools/check_event_wiring.py
suite check_save_roundtrip    - python3 tools/check_save_roundtrip.py
suite check_unused_lines      - python3 tools/check_unused_lines.py
suite check_item_icons        - python3 tools/check_item_icons.py
suite check_reward_gates      - python3 tools/check_reward_gates.py
# every quest walked as a player: endings, steps before/out of order, save/load mid-quest, hints, calendar windows
# (docs/audits/quest_walk_1222.md)
suite check_quest_walk        - python3 tools/check_quest_walk.py
# the first three game days played by the quest follower, all offers taken and none (docs/audits/first_days_quests_1222.md)
suite firstdays.quests        - python3 tools/firstdays/firstdays.py --player quests --check
suite firstdays.quests_focused - python3 tools/firstdays/firstdays.py --player quests:Focused --check
# the bird-only player over the same days in the game's bird life (docs/audits/first_days_birds_1222.md): locks today's
# feed balance (first bird on the palm, friends, handfuls a day, shy species off the palm) and the bird hints; needs bird_world.bin
suite firstdays.birds         slow python3 tools/firstdays/firstdays.py --player birds --check
# the first three game days played by one who wanders: every first-days activity pointed at by something he meets, no
# crowded aim and no idle stretch over two hours (docs/audits/first_days_wander_1222.md, allow-list wander_allow.json)
suite firstdays.wander        - python3 tools/firstdays/wander.py --check

# --- the table ----------------------------------------------------------------------------------------------------------
echo
echo "=================================================================================================="
printf '%-34s %-4s %6s  %s\n' "row" "" "time" "result"
for i in "${!NAMES[@]}"; do
	printf '%-34s %-4s %5ss  %s\n' "${NAMES[$i]}" "${RESULTS[$i]}" "${TIMES[$i]}" "${NOTES[$i]}"
done
echo "=================================================================================================="
echo "${#NAMES[@]} rows, $FAILS failed (logs: Saved/Suites/)"
exit $FAILS
