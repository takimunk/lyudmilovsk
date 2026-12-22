#!/bin/sh
# Numeric check of the hero's grips (tools/gripsim/hand.py: a copy of HandReach's finger solve on a model hand;
# holds.py: every holdable item's shape and palm placement, before and after the 1222 grip pass).
#   tools/gripsim/run.sh   -> the table; exits 1 if any "after" grip is not good
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
exec python3 "$ROOT/tools/gripsim/holds.py" "$@"
