#!/bin/sh
# What each graphics setting at one level costs or saves (docs/graphics.md): the whole route at Epic with every variant
# in turn in ONE process and the whole list twice (docs/benchmark.md, "Forest variants" for why), then each variant
# against "base" (the level as Config/DefaultScalability.ini has it).
#   tools/bench_gfx.sh                       every variant below
#   tools/bench_gfx.sh tsr100 wind0          base and these
#   PRESET=2 tools/bench_gfx.sh              the same at High
#   tools/bench_gfx.sh epicforest            the Epic forest set: Epic's forest against each of Low's differences, one at a
#                                            time, the forest segment only (docs/perfhunt/epic_forest_1222.md; ~30 min)
# Env: PRESET (default 3 = Epic; one level per run, to keep it short: a pass gives its values back after its runs),
#      ROUNDS (default 2), SEGMENTS (default: the whole route), RES (default 1920x1080; 3024x1964 is a fullscreen Retina),
#      SETTLE (s a run stands still before it records; default the bench's 3, the epicforest set 6).
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
variant() {
    case "$1" in
        base)          echo "" ;;
        tsr100)        echo "r.TSR.History.ScreenPercentage 100" ;;
        tsr150)        echo "r.TSR.History.ScreenPercentage 150" ;;
        sp67)          echo "r.ScreenPercentage 67" ;;
        sp100)         echo "r.ScreenPercentage 100" ;;
        wind0)         echo "lyud.Forest.WindDistance 0" ;;
        wind60)        echo "lyud.Forest.WindDistance 60" ;;
        wind250)       echo "lyud.Forest.WindDistance 250" ;;
        fdist70)       echo "lyud.Forest.DistanceScale 0.7" ;;
        noforestshadow) echo "lyud.Forest.Shadows 0" ;;
        fshadow0)      echo "lyud.Forest.ShadowDistance 0" ;;
        fshadow120)    echo "lyud.Forest.ShadowDistance 120" ;;
        nolive)        echo "lyud.Forest.MaxLive 0" ;;
        vsmbias10)     echo "r.Shadow.Virtual.ResolutionLodBiasDirectional -1;r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving -1" ;;
        vsmbias05)     echo "r.Shadow.Virtual.ResolutionLodBiasDirectional -0.5;r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving -0.5" ;;
        smrt4)         echo "r.Shadow.Virtual.SMRT.RayCountDirectional 4" ;;
        shadowlod2)    echo "r.Shadow.LODDistanceFactor 2" ;;
        lodscale125)   echo "r.StaticMeshLODDistanceScale 1.25" ;;
        vdist08)       echo "r.ViewDistanceScale 0.8" ;;
        clouds075)     echo "lyud.Sky.CloudSamples 0.75" ;;
        clouds05)      echo "lyud.Sky.CloudSamples 0.5" ;;
        grass085)      echo "lyud.GrassDensity 0.85" ;;
        floor075)      echo "lyud.ForestFloor.Density 0.75" ;;
        sea1)          echo "lyud.Sea.Quality 1" ;;
        birds8)        echo "lyud.Birds.Bodies 8;lyud.Birds.DrawDistance 550" ;;
        shafts0)       echo "r.LightShaftQuality 0" ;;
        still0)        echo "lyud.Forest.StillTiles 0" ;;
        rigid1)        echo "lyud.Forest.ShadowRigid 1" ;;
        coarse0)       echo "r.Shadow.Virtual.NonNanite.IncludeInCoarsePages 0" ;;
        occl1)         echo "r.InstanceCulling.OcclusionCull 1" ;;
        # --- the Epic forest set (epicforest): each of Low's differences alone at Epic. A whole group (sg.*) is given back
        # after its run and the preset applied again (LyudBenchmark.cpp, BeginRun). What only a start can change
        # (lyud.Forest.Variants, BakeFirstLod, LodDistanceScale) has stand-ins: minlod1, lodlow.
        lowall)        echo "sg.ViewDistanceQuality 0;sg.ShadowQuality 0;sg.GlobalIlluminationQuality 0;sg.ReflectionQuality 0;sg.FoliageQuality 0;sg.EffectsQuality 0;sg.PostProcessQuality 0;sg.AntiAliasingQuality 0;sg.TextureQuality 0;sg.ShadingQuality 0" ;;
        lowallbake)    echo "sg.ViewDistanceQuality 0;sg.ShadowQuality 0;sg.GlobalIlluminationQuality 0;sg.ReflectionQuality 0;sg.FoliageQuality 0;sg.EffectsQuality 0;sg.PostProcessQuality 0;sg.AntiAliasingQuality 0;sg.TextureQuality 0;sg.ShadingQuality 0;lyud.Bench.ForestMinLod 1;r.StaticMeshLODDistanceScale 1.87" ;;
        basestats)     echo "r.Shadow.Virtual.ShowStats 1;r.Shadow.Virtual.Stats 1" ;;
        notrees)       echo "lyud.Bench.ForestHide 1;lyud.Bench.LiveHide 1" ;;
        noshadow)      echo "lyud.Bench.ForestShadows 0" ;;
        vd0)           echo "sg.ViewDistanceQuality 0" ;;
        sh0)           echo "sg.ShadowQuality 0" ;;
        gi0)           echo "sg.GlobalIlluminationQuality 0" ;;
        refl0)         echo "sg.ReflectionQuality 0" ;;
        fol0)          echo "sg.FoliageQuality 0" ;;
        fx0)           echo "sg.EffectsQuality 0" ;;
        pp0)           echo "sg.PostProcessQuality 0" ;;
        aa0)           echo "sg.AntiAliasingQuality 0" ;;
        tex0)          echo "sg.TextureQuality 0" ;;
        shade0)        echo "sg.ShadingQuality 0" ;;
        vds04)         echo "r.ViewDistanceScale 0.4" ;;
        lod14)         echo "r.StaticMeshLODDistanceScale 1.4" ;;
        lodlow)        echo "r.StaticMeshLODDistanceScale 1.87" ;;
        minlod1)       echo "lyud.Bench.ForestMinLod 1" ;;
        vsmbias1)      echo "r.Shadow.Virtual.ResolutionLodBiasDirectional 1;r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving 1" ;;
        smrt0)         echo "r.Shadow.Virtual.SMRT.RayCountDirectional 0;r.Shadow.Virtual.SMRT.SamplesPerRayDirectional 2" ;;
        cloudsh05)     echo "lyud.Sky.CloudShadowRes 0.5;lyud.Sky.CloudShadowExtentScale 0.5;lyud.Sky.CloudShadowSamples 0.5" ;;
        wind75)        echo "lyud.Forest.WindDistance 75" ;;
        wind90)        echo "lyud.Forest.WindDistance 90" ;;
        wvel1)         echo "lyud.Plants.WindVelocity 1" ;;
        wvel0)         echo "lyud.Plants.WindVelocity 0" ;;
        maxlive3)      echo "lyud.Forest.MaxLive 3" ;;
        grass04)       echo "lyud.GrassDensity 0.4" ;;
        floor05)       echo "lyud.ForestFloor.Density 0.5" ;;
        floorsh0)      echo "lyud.ForestFloor.Shadows 0" ;;
        sp50)          echo "r.ScreenPercentage 50" ;;
        fdist90)       echo "lyud.Forest.DistanceScale 0.9" ;;
        fshadow130)    echo "lyud.Forest.ShadowDistance 130" ;;
        rmask0)        echo "r.Shadow.Virtual.UseReceiverMaskDirectional 0" ;;
        # engine switches marked preview or experimental: left out of the set (a crash ends the whole run), run them on their own
        occlq)         echo "r.InstanceCulling.OcclusionCull 1;r.InstanceCulling.OcclusionQueries 1" ;;
        ezp1)          echo "r.EarlyZPass 1" ;;
        *)             echo "?" ;;
    esac
}
ALL="tsr100 sp67 wind0 wind250 fdist70 vsmbias10 smrt4 shadowlod2 lodscale125 clouds075 grass085 sea1"
# The Epic forest set (docs/perfhunt/epic_forest_1222.md): references first (Low as far as one process can make it, no trees,
# no forest shadows), then Low's ten groups one at a time, then the single settings inside the big ones, then the candidate
# fixes that should not show. 45 passes with base, twice: 90 runs of ~23 s (6 s standing + the 16 s walk), ~40 min with the
# start. basestats is base again, traced for Insights (counters: stat initviews / scenerendering / instanceculling, GPU
# passes, the virtual shadow map's page stats) and with the VSM stats on: read its timings apart (tracing costs).
# Every run also records a CSV with per-pass GPU timings and the VSM category (CSV=0: none).
EPICFOREST="basestats lowall lowallbake notrees noshadow vd0 sh0 gi0 refl0 fol0 fx0 pp0 aa0 tex0 shade0 vds04 lod14 lodlow minlod1 fdist90 vsmbias1 smrt0 fshadow120 rigid1 cloudsh05 still0 wind75 wind90 wvel1 wvel0 maxlive3 grass04 floor05 floorsh0 clouds05 sp50 tsr100 vsmbias10 smrt4 shadowlod2 coarse0 rmask0 fshadow130 occl1"
LIST="${*:-$ALL}"
if [ "$LIST" = "epicforest" ]; then
    LIST="$EPICFOREST"
    PRESET="${PRESET:-3}"
    SEGMENTS="${SEGMENTS:-forest}"
    SETTLE="${SETTLE:-6}"
    # ~85 runs: past bench.sh's default 40 min watchdog
    BENCH_TIMEOUT="${BENCH_TIMEOUT:-4200}"; export BENCH_TIMEOUT
    EXTRA="-LyudBenchTracePass=basestats $EXTRA"
    if [ "${CSV:-1}" != 0 ]; then
        EXTRA="-LyudBenchCsv -csvGpuStats $EXTRA"
        SETUP="${SETUP:+$SETUP;}CsvCategory VSM enabled"; export SETUP
    fi
fi
PASSES="base="
for V in $LIST; do
    S="$(variant "$V")"
    [ "$S" = "?" ] && { echo "unknown variant $V"; exit 1; }
    PASSES="$PASSES|$V=$(echo "$S" | tr ' ' '+')"
done
# the run's own result only (an older *_gfx.json is not this run's), and bench.sh's exit status
MARK="$(mktemp)"
{ LABEL="gfx" EXTRA="${SEGMENTS:+-LyudBenchSegments=$SEGMENTS} -LyudBenchPasses=$PASSES -LyudBenchRounds=${ROUNDS:-2}${SETTLE:+ -LyudBenchRunSettle=$SETTLE} $EXTRA" \
    "$ROOT/tools/bench.sh" "${PRESET:-3}"; echo $? > "$MARK.rc"; } | grep -E "^bench:|BENCH (start|forests baked|tracing|preset [0-9]+ [^ (]+: )"
RC="$(cat "$MARK.rc" 2>/dev/null || echo 1)"
F=""
for J in $(find "$ROOT/bench/results" -name '*_gfx.json' -newer "$MARK" 2>/dev/null); do
    { [ -z "$F" ] || [ "$J" -nt "$F" ]; } && F="$J"
done
rm -f "$MARK" "$MARK.rc"
if [ -n "$F" ]; then
    python3 "$ROOT/tools/bench_report.py" --passes "$F"
else
    echo "bench_gfx: no new result (bench.sh exit $RC)"
    [ "$RC" -eq 0 ] && RC=1
fi
exit "$RC"
