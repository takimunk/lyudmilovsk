#!/bin/sh
# Imports the town's buildings (blender/export/city, built by blender/city/build_city.py) into /Game/City, then places
# them on the town plan's plots in Lvl_Scene01 (unreal/scripts/import_city.py). Headless; this checkout's own editor
# must be closed. One process per step, 12 types per process (CITY_MULTI=0: one per type, the old way). TYPES=capsule_tower,serpentine_slab limits the import.
set -e
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
HERE="$(cd "$(dirname "$0")" && pwd)"
PROJ="$HERE/../Lyudmilovsk/Lyudmilovsk.uproject"
# Interchange imports only the first glb of a process: one process per type
[ -z "$TYPES" ] && TYPES=$(ls "$HERE/../../blender/export/city/" 2>/dev/null | sed -n 's/\.glb$//p' | tr '\n' ',')
run() {
    nice -n 19 taskpolicy -b "$HERE/../../tools/ue_run.sh" "$UE/Engine/Binaries/Mac/UnrealEditor-Cmd" "$PROJ" -run=pythonscript \
        -script="$HERE/import_city.py $1" -unattended -nosplash -stdout 2>&1 \
        | grep -E "CITY|Python: Error|Error:|Traceback|  File" | grep -v LogInit || true
}
for step in ${STEPS:-import place}; do
    if [ "$step" = import ]; then
        if [ "${CITY_MULTI:-1}" = 1 ]; then
            # 12 types per editor process (import_city.py interchange_glb: a synchronous AssetImportTask), the parts with the last
            CH=$(echo "$TYPES" | tr ',' '\n' | grep . | xargs -n 12 echo | tr ' ' ','); N=$(echo "$CH" | wc -l); I=0
            for c in $CH; do I=$((I + 1)); if [ $I -lt $N ]; then NP=1; else NP=0; fi; CITY_MULTI=1 CITY_NO_PARTS=$NP run "import $c"; done
        else
            for t in $(echo "$TYPES" | tr ',' ' '); do run "import $t"; done
        fi
    else
        run "$step"
    fi
done
