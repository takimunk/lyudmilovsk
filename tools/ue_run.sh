#!/bin/sh
# Runs an UnrealEditor(-Cmd) command line with its output in a file, then prints the file (Mac 2026-12-22).
# "UnrealEditor-Cmd ... -stdout | grep" hung for good after the engine had quit: a process it leaves running (zenserver,
# a trace server) inherits the pipe, so grep never saw its end and the import script stood still for an hour. Here such a
# child inherits the file instead, and the pipe ends when this script does. Output comes at the end, not as it goes.
# UE_RUN_TIMEOUT (seconds, default 10800): a hung engine is ended (TERM, then KILL after 30 s); the exit code is then 124.
#   tools/ue_run.sh "$UE/Engine/Binaries/Mac/UnrealEditor-Cmd" "$PROJ" -run=pythonscript ... -stdout | grep ...
OUT=$(mktemp -t ue_run) || exit 1
trap 'rm -f "$OUT"' EXIT
trap 'kill "$P" 2>/dev/null; exit 1' INT TERM HUP
"$@" > "$OUT" 2>&1 < /dev/null &
P=$!; T=0; LIM=${UE_RUN_TIMEOUT:-10800}; R=
while kill -0 "$P" 2>/dev/null; do
    sleep 2; T=$((T + 2))
    if [ "$T" -ge "$LIM" ]; then
        echo "ue_run: still running after $T s, ending $P" >&2
        kill "$P" 2>/dev/null; sleep 30; kill -9 "$P" 2>/dev/null; R=124; break
    fi
done
wait "$P"; RC=$?
cat "$OUT"
exit "${R:-$RC}"
