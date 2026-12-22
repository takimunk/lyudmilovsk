#!/bin/sh
# Topi's props into this checkout's project (docs/topi.md): build them first (python3 blender/topi/props.py needs `pip install bpy`, or run it
# in Blender -b --python; python3 tools/make_topi_signs.py), then the textures and materials, then each mesh in a process of its own
# (Interchange skips a second scene import in one process). Waits for other offscreen games and commandlets first.
set -e
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
PROJ="$ROOT/unreal/Lyudmilovsk/Lyudmilovsk.uproject"
CMD="$UE/Engine/Binaries/Mac/UnrealEditor-Cmd"
QUIET="-unattended -nosplash -nosound"
ALL="textures SM_Topi_WarnSign SM_Topi_UralSign SM_Topi_Towel_A SM_Topi_Towel_B SM_Topi_Towel_C SM_Topi_Stake SM_Topi_Stake_A SM_Topi_Stake_B SM_Topi_Stake_C SM_Topi_Stake_D"
# TOPI_STEP=textures (or a comma list of steps) runs only those; unset or "all": every step, as before
STEPS="${TOPI_STEP:-all}"; [ "$STEPS" = all ] && STEPS=$ALL
for STEP in $(echo "$STEPS" | tr ',' ' '); do
	"${WAIT:-$ROOT/tools/wait_ue_queue.sh}" 7200
	TOPI_STEP=$STEP "$HERE/../../tools/ue_run.sh" "$CMD" "$PROJ" -run=pythonscript -script="$HERE/import_topi.py" $QUIET -stdout | grep -E "TOPI|Error" | grep -v LogInit || true
done
