#!/bin/sh
# The hi3d people fixed in place (Dima, 2026-10-29): face painted from the front picture + smoothed
# (face_project.py), rigged (rig_character.py), real eyes fitted (eye_shots.py + eyes.py), imported (import_character.py).
#   tools/characters/fix_hi3d.sh owner guy_a ...      (logs in Saved/FixHi3d/<id>.log)
#   NO_IMPORT=1 tools/characters/fix_hi3d.sh ...      Blender steps only (the glbs), import later in one editor run:
#   UnrealEditor-Cmd <uproject> -run=pythonscript -script="unreal/scripts/import_character.py owner guy_a ..."
# Every Blender job runs at the lowest priority (nice 19, background QoS: the Mac is shared).
cd "$(dirname "$0")/../.."
B="nice -n 19 taskpolicy -b /Applications/Blender.app/Contents/MacOS/Blender"
UE="/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac"; P=$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject
mkdir -p Saved/FixHi3d Saved/EyeShots
# importing a mesh onto SK_Human_Skeleton rewrites the skeleton's reference pose from that mesh, and every shared
# clip then bends the others' arms into their bodies (Owner, 2026-10-29): keep the skeleton as it is
SKEL=unreal/Lyudmilovsk/Content/Characters/Humans/SK_Human_Skeleton.uasset
cp -p $SKEL Saved/FixHi3d/SK_Human_Skeleton.keep
for c in "$@"; do
    L=Saved/FixHi3d/$c.log; : > $L
    echo "== $c"
    python3 - "$c" <<'PY'
import json, sys
c = sys.argv[1]; p = "blender/characters/%s/character.json" % c; d = json.load(open(p))
d["model"] = d.get("model", "model").removesuffix("_face")
# LOD0 budget (2026-12-22): the body's share before the grafted hands (~2 x 2.9k) and the face rig (~3-5k);
# was forced to >= 40k (LOD0 37-69k, every crowd body a 55k mesh). "budget" in character.json overrides.
kid = d.get("height", 1.7) < 1.5
d["faces"] = d.get("budget", 14000 if kid else 20000)
d.setdefault("face_protect", True)
json.dump(d, open(p, "w"), indent=1, ensure_ascii=False)
PY
    if python3 -c "import json,sys; sys.exit(0 if json.load(open('blender/characters/$c/character.json')).get('face_project',{}).get('skip') else 1)"; then
        echo "  face projection off (face_project.skip: glasses)"
    elif $B -b -P blender/characters/face_project.py -- $c >> $L 2>&1 && grep -q "FACEPROJ wrote" $L; then
        python3 -c "
import json; p='blender/characters/$c/character.json'; d=json.load(open(p)); d['model']=d['model']+'_face'; json.dump(d,open(p,'w'),indent=1,ensure_ascii=False)"
        grep "FACEPROJ model" $L
    else
        echo "  face projection skipped: $(grep -E 'RuntimeError|Error' $L | tail -1)"
    fi
    $B -b -P blender/characters/rig_character.py -- $c >> $L 2>&1; grep "RIG wrote" $L || { echo "  RIG FAILED"; continue; }
    python3 tools/characters/feet_rest.py blender/characters/$c/export/human_$c.glb >> $L 2>&1   # Guy_a's feet frames
    if python3 -c "import json,sys; sys.exit(0 if json.load(open('blender/characters/$c/character.json')).get('face',{}).get('eye_open') else 1)"; then
        $B -b blender/characters/$c/export/$c.blend -P blender/characters/eye_shots.py -- $c Saved/EyeShots >> $L 2>&1
        python3 blender/characters/eyes.py $c Saved/EyeShots 2>&1 | grep "^EYE " | tee -a $L
    fi
    [ -n "$NO_IMPORT" ] && continue
    tools/wait_ue_queue.sh 3600 >/dev/null
    rm -f unreal/Lyudmilovsk/Saved/Autosaves/PackageRestoreData.json
    "$UE/UnrealEditor-Cmd" "$P" -run=pythonscript -script="$PWD/unreal/scripts/import_character.py $c" -unattended -nullrhi >> $L 2>&1
    grep -q "CHARACTER done" $L && echo "  imported" || echo "  IMPORT FAILED"
done
cp -p Saved/FixHi3d/SK_Human_Skeleton.keep $SKEL
