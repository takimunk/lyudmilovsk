#!/bin/sh
# Builds and runs the sky events' model outside the engine (Private/Sky/SkyEventsModel.cpp, docs/sky_events.md).
#   tools/skyeventsim/run.sh test                     the checks (the model's, then the boards' sky notices against it)
#   tools/skyeventsim/run.sh year [YYYY MM DD [days]]  what the sky does from a date (default: the game's first year)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
WERROR="-Werror"
if [ "$1" = "--no-werror" ]; then WERROR=""; shift; fi
mkdir -p "$ROOT/Saved/SkyEvents"
SKY="$ROOT/unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Sky"
clang++ -std=c++17 -O2 -Wall -Wshadow -Wunreachable-code-loop-increment $WERROR $EXTRA_CXXFLAGS -I"$SKY" \
  -o "$ROOT/Saved/SkyEvents/skyeventsim" "$HERE/skyeventsim.cpp" "$SKY/SkyEventsModel.cpp" "$SKY/TelescopeModel.cpp"
if [ "${1:-test}" = "test" ]; then
	RC=0
	"$ROOT/Saved/SkyEvents/skyeventsim" test || RC=1
	python3 "$HERE/check_notices.py" "$ROOT/Saved/SkyEvents/skyeventsim" || RC=1
	exit $RC
fi
exec "$ROOT/Saved/SkyEvents/skyeventsim" "$@"
