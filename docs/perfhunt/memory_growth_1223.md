# Memory growth since 2026-12-05: what the code changes create (2026-12-23, static review)

Branch `perf-1223-mem` from main ed2ffacb9. The question: settled memory on the Mac (M5 Max, `tools/bench_mem.sh`, the
editor binary with `-game` on uncooked content) went from 20.3 to ~22 GB at Epic and from 14.8 to ~15.7 GB at Low
since 2026-12-05. Earlier reviews ruled out content (+53 MB of `.uasset`, memory_assets_1222.md on
`perf-1222-mem-assets`), the sims (~30 MB) and the module data (30-40 MB, heap_1222.md). This review reads the
**code and config changes** between the 12-05 main (104d96715, the last main commit of 12-05, after the #79/#81 merge
dfc678581) and ed2ffacb9, looking for runtime state: render targets, transient textures, runtime meshes, instance
buffers, sound caches, pool sizes. It was done in a Linux container with no engine. Nothing was measured.

`git diff --stat 104d96715..ed2ffacb9 -- Source Config`: 355 files, +31.9k / -2.7k lines.

## Summary

**The code since 12-05 creates no new GPU resource of any size.** Counting the APIs that allocate (whole tree,
before -> after):

| API | 104d96715 | ed2ffacb9 |
|---|---|---|
| `UTextureRenderTarget2D` (mentions) | 35 | 35 |
| `CreateRenderTarget2D` / `RenderTargetCube` | 0 / 0 | 0 / 0 |
| `USceneCapture*` | 3 | 3 |
| `CreateTransient` (textures) | 8 | 8 |
| `NewObject<UStaticMesh>` / `BuildFromMeshDescriptions` | 28 / 28 | 28 / 28 |
| `UHierarchicalInstancedStaticMeshComponent>(` | 5 | 5 |
| `UInstancedStaticMeshComponent>(` | 39 | 43 |
| `USkeletalMeshComponent>(` | 16 | 16 |
| `UPointLightComponent>(` / `USpotLightComponent>(` | 30 / 5 | 32 / 5 |
| `SetCastShadow(true` | 22 | 22 |
| `ULyudPrefetch::Ready(` / `ANpcBody::IsModelReady(` | 30 / 9 | 33 / 14 |

The four new ISMs and two lights are the funfair's and the fair goods' (below). The new `Telescope` pictures
(`UTexture2D Pictures[6]`) come from an existing `MakeTexture`, are small and live only while the eyepiece is used. No
code sets an engine cvar (`r.*`, `au.*`); `DefaultEngine.ini` is unchanged; `DefaultScalability.ini` only gained
`lyud.*` knobs (`Transport.RopeSwayM`, `Anim.InterpRate`, `Topi.Motes`, `Winter.Flakes`, `Fluff.Lying`), none of which
sizes a pool. No `r.Streaming.PoolSize`, Lumen, VSM, distance field, Nanite or GPU scene setting changed.

The growth that the code does explain is **prefetched models held to the end of the world**: the leak PR #217 fixes
(`perf-1222-mem`, still open against `perf-1222-r5b`, **not on main**), now reached from more places since 12-05
(yard games, dinghy crew, station halls), plus the station halls' own prefetch since e6a85ad16 (fixed here). At the
bench's fixed terrace spot over 60 s these are tens of MB, not 1.5 GB. **So most of the 1.7 / 0.9 GB is not in
anything the game's code allocates.** The next step is a Mac A/B with the same engine build (commands at the end):
the candidates left are outside the code (editor-side shader maps and Metal PSO caches for new material/vertex-factory
pairs, the editor's per-asset data, the engine/OS build on the Mac since 12-05, Scene01 rebuilt by `build_scene01.sh`,
which is not in git).

## Ranked items

Estimates are settled memory at the bench spot (`Dev.TpMap 0 30 -90`, 60 s) unless "in play" is said.

| # | Item | Added by | Est. MB Epic / Low | Confidence | State |
|---|---|---|---|---|---|
| 1 | Resident and pool models asked through `ULyudPrefetch::Ready` / `ANpcBody::IsModelReady` and never made into a body stay held for the world's lifetime (prefetch singles are a set, held at arrival, freed only by `Release`) | mechanism before 12-05; new callers since: `LyudYardGames` (kids), `LyudDinghyCrew`, `LyudStationHall` (x4), more cabin riders | bench: 10-50 / 5-25. In play: grows, 50-150 per evening, bound ~1.9 GB (memory_bodies_1222.md) | medium | **proposed: merge PR #217** (4b714d77f: `Ready(bLetGo)`, `IsModelReady` always bLetGo, a 32-model / 30 s cache). It no longer merges cleanly with main (`git merge-tree` reports conflicts): rebase it |
| 2 | Station halls: `PrefetchPeople` asks for the staff on shift and every rider in the hall each second from 90 m; `SpawnPerson` asks for each person made one a frame. Only a made body released its model. A hall passed by (cable car, the station streets), a rider who left, a shift change: ~2-11 models held for good, 2-10 MB each | e6a85ad16 (12-22, after the 22 GB measurements) | bench: 0 unless a hall is within 90 m. In play: ~20-100 per hall passed, a few hundred per session | high on the mechanism, low on the size | **fixed 6f98a917e** |
| 3 | Animal spare bodies uncapped; they hold their breed's folder past `ForgetFolderMinutes` | before 12-05 | 60-100 / same (in play) | medium | proposed: PR #217 (52a873cb3) |
| 4 | Inventory icons uncompressed BGRA8, 1 MB each, kept for the session | before 12-05 (+43 new icons since) | 35-100 / same | medium | proposed: PR #217 (83d847219, Mac reimport) |
| 5 | Human clips 27 -> 72 held for the run (`FolderReady(".../Humans/Anims")`, no bLetGo); in the editor each `UAnimSequence` keeps its raw data model beside the compressed data | content since 12-05, held by existing code | +25-35 / same | medium | left (every body needs them; a packaged game drops the raw data) |
| 6 | Funfair built at every start (`ULyudFunfairSubsystem::OnWorldBeginPlay`) and hidden on weekdays: 17 prop kinds, the bulbs' 8 ISMs, the rides' meshes (no CPU copy: `bCommitMeshDescription=false`), 6 point lights, 3 MIDs, ~70 UObjects | the fair, 12-1x | 3-10 / same | medium (the log line `LyudFunfair: %d parts, %d rides, %d lights, %d tris` gives the size) | left: building on the first "out" changes when the plots appear. Worth it only if the log shows > 200k tris |
| 7 | Soundscape pools now load in the background (`lyud.Sound.PoolLoad 1`), the town's after the first seconds' groups, places' and pastimes' groups lazily | perf-sound-1222 (#142) | <= 0 (the same or fewer pools than the old synchronous start; +25 MB of audio content since 12-05, mostly editor raw PCM) | high | nothing to do (`lyud.Sound.PoolLoad 2` would also defer the town's) |
| 8 | Poplar fluff drifts: one ISM, <= 2400 instances x (64 + 8 B custom data), June only | 12-2x | ~0.2 | high | left |
| 9 | Forest floor incremental commits (`lyud.ForestFloor.Incremental`): holes are refilled first and the tail removed, so the instance buffers do not grow | perf-1222-floor (#122) | 0 | high | nothing to do |
| 10 | Trees: `TreeBakeCache` diff is 5 lines (no new kind or LOD); `ProceduralPlant` now skips shaping before BeginPlay (less transient memory); `lyud.Forest.MaxLive` and the grass density unchanged | - | 0 | high | nothing to do |
| 11 | New people systems (circles, pursuits, shifts, browse, friends at the fair, town pursuits): std data inside `LyudPeople::FWorld`, no bodies of their own beyond the town's pool (a bonfire actor per circle at a fire) | 12-1x .. 12-22 | inside the sims' ~30 MB | high | nothing to do |

## What was fixed (6f98a917e)

`Transport/LyudStationHall.{h,cpp}`: the hall notes in `AskedModels` (plain `FString`s) every model it asked for that
was not yet in memory (`AskModel`, used by `PrefetchPeople` and `SpawnPerson`). `ReleaseAskedModels` lets them go
(`ANpcBody::ReleaseModel`) when the hall's people are cleared (`ClearPeople`, also at `EndPlay`) and when the player is
past 1.5 x the prefetch ring (135 m) without having come in. A model still loading stays noted: a release during the
load would be undone by its arrival, which holds it. A model that was already in memory when the hall asked (a shared
look the town holds) is never noted, so the hall never drops a hold it did not make. A body made meanwhile holds its own
mesh. Nothing on screen changes: the next approach asks again in the background, and bodies already waited for their
model (`lyud.Transport.HallBodiesPerFrame`).

With PR #217 merged this becomes a second line of defence: its `IsModelReady` asks with bLetGo, so these models would
also age out of its 30 s cache; the extra `Release` is harmless.

`python3 tools/check_unity_names.py`: 0 duplicated names (the one shadowed variable, `LeafX`, predates this branch).

## Proposed (not changed here)

- **Merge PR #217 after a rebase on main.** It is the only change found that bounds a growing holder (items 1, 3, 4).
- No `DefaultScalability.ini` lines are proposed: no pool was raised since 12-05, so there is nothing to put back.
- The cable car's riders (`LyudTransport.cpp` ~1027, `IsModelReady` per rider in a passing cabin) have the same
  abandon-while-loading pattern as item 2; PR #217's bLetGo covers them, so no separate change.

## Mac commands that would confirm

A/B with the same engine build, same machine, same spot (this is the measurement that decides where the 1.5 GB is):

```
git worktree add /tmp/l1205 104d96715 && (cd /tmp/l1205 && git lfs pull)   # build the editor target there too
SETTLE=120 LABEL=a1205 /tmp/l1205/tools/bench_mem.sh 0,3
SETTLE=120 LABEL=now   tools/bench_mem.sh 0,3
python3 tools/mem_report.py bench/results/<machine>/mem/<a1205>/L{0,3}.json bench/results/<machine>/mem/<now>/L{0,3}.json   # one row per run
```

At the settled point (or by hand in the console), per item:

- Overall split, GPU vs CPU: `rhi.DumpMemory`, `rhi.DumpResourceMemory summary` and `rhi.DumpResourceMemory 50`
  (largest RHI resources by name); `stat memory`, `stat rhi`. If the RHI totals differ by < 200 MB between the two runs,
  the growth is CPU-side or in the Metal driver (shader/PSO caches), not game resources.
- Render targets: `r.DumpRenderTargetPoolMemory` and `obj list class=TextureRenderTarget2D` (should be the same
  count as 12-05: no new code creates them).
- Textures: `ListTextures nonvt` (sort by `Current Size`; `T_Icon_*` for item 4), `ListTextures uncompressed`.
- Items 1-3 (held models): `obj list class=SkeletalMesh` (count against `lyud.People.TownBodies` + spares; every
  `SK_*` / `Town/R_*` without a body is a held prefetch), `obj refs name=<an SK path>` to see `LyudPrefetch` as the
  holder, `lyud.Animals.*` spares after #217.
- Item 5: `obj list class=AnimSequence` (count 72 human clips plus the birds' loaded species), `memreport -full`
  section "Obj List: class=AnimSequence".
- Item 6: the log line `LyudFunfair: ... tris`, `obj list class=StaticMesh` filtered on `SM_Fair`.
- Sounds: `au.Debug.SoundWaves` / `memreport -full` section "Obj List: class=SoundWave", `au.streamcache.DumpPoolInfo`
  (or `au.streamcaching.DumpCacheState`).
- Shader / PSO side (the leading non-code suspect): `memreport -full` sections for `ShaderMap`/`MaterialShaderMap`
  counts, `r.ShaderPipelineCache.*` stats, and `footprint -v <pid>` / `vmmap --summary <pid>` on both runs: compare the
  `IOAccelerator` / `IOSurface` / `MALLOC_*` regions (GPU vs CPU heap) between 12-05 and now.
- The UObject delta (~8k, heap_1222.md): `obj list -countsort` on both runs and diff the top classes.
