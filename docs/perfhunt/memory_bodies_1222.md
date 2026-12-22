# Memory held by bodies out of reach: birds, animals, residents, the full town (2026-12-22, static review)

Branch `perf-1222-mem-bodies` from `perf-1222-r5b` (610621e07). The question: settled memory went from 20.3 to 22.1 GB at
Epic and from 14.8 to 15.7 GB at Low since 2026-12-05. heap_1222.md (branch `perf-1222-heapengine`) found only tens of
MB outside the sims. This review covers what the bodies load and keep once they are out of reach: birds, animals, the
town's people, and the coming full town of ~940 own models. It was done in a Linux container with no engine, so
nothing was measured. Sizes come from the LFS pointers' `size` lines (editor uassets, which hold more than the cooked
data), from the residents generator's settings and from UE 5 buffer layouts.

## What holds what (code paths)

| Holder | What | Released? |
|---|---|---|
| `ULyudPrefetch::Ready` (singles) | one object (mesh, sound, icon) | only on `Release`, else at world end |
| `ULyudPrefetch::FolderReady(bLetGo=true)` | a bird species' set (skip `_Hero`), an animal breed's set | 10 min after the last ask (`lyud.Prefetch.ForgetFolderMinutes`), except paths that are singles too |
| `ULyudPrefetch::FolderReady(bLetGo=false)` | `/Game/Characters/Humans/Anims` (72 clips), gulls for the train and the cruise, flight sets | world end (the flight's set: `ReleaseFolder`) |
| `UPeopleLifeSubsystem::Bodies[]` | named people's `ANpcBody` (mesh, eye MIDs, eyeballs, held props) | **never**: hidden with `SetShown(false)` |
| `TownBodies` + `TownPool` + `Parked` | townsfolk bodies | parked pool: ceiling 24, spares 8 after 10 s, 3 min age (`lyud.People.ParkedBodies/SpareBodies/ParkedMinutes`) |
| `ABirdLifeRenderer::Bodies` | up to `lyud.Birds.Bodies` (12) `ABirdActor` | destroyed when out of the nearest 12 |
| `AAnimalLifeRenderer::Spare` | hidden `AAnimalActor`s for reuse | **never** (before this branch) |
| MIDs | `ANpcBody` eye MIDs (4, reused), pusher MIDs; `AAnimalActor` body/eye MIDs; one MID per bird species | with their body; per species for the run (30 MIDs, negligible) |

No hard references on CDOs were found for bodies: every body model is a soft path loaded through the prefetch and
`LoadObject`.

## Findings, ranked (estimates)

| # | Finding | Kept out of reach | Fixed |
|---|---|---|---|
| 1 | **Resident models whose body was never made stay held by the prefetch for the run.** `BodyFor` calls `Ready(model)` while a townsperson is among the nearest; the body is made and `Release` called only once the load is in. If the person leaves the nearest 48 (or 110 m) while their ~2 MB mesh loads, nobody releases it. Same for every `ANpcBody::IsModelReady` caller (cable-car riders, friends, yard kids, restaurant, garden, dinghy) whose spawn doesn't happen. A `Release` during the load was also ignored (the arrival held it). | Grows over a session: each abandoned load ~2 MB (a resident) or ~10 MB (a hand-made model). Rough rate: 5-15% of ~500 distinct models met in an evening's walk = 50-150 MB; bound 940 x 2 MB = **~1.9 GB** | yes, 4b714d77f |
| 2 | **Named people's bodies are never destroyed.** A named person drawn once (150 m) keeps a hidden `ANpcBody` with their mesh, 2K base colour + 2K normal, MIDs and eyeballs, for the run. 22 hand-made named models (~8 MB texture with mips if the streamer keeps them cached, ~1.5 MB mesh) + 17 generated (~2 MB, shared atlases). | up to ~22 x 10 + 17 x 2 = **~250 MB** if the hero meets everybody | no: other systems hold `BodyOf()` pointers (talk, quests, friends); not a small change. Textures of hidden bodies go down to the streamer's minimum only under pool pressure |
| 3 | **Animal spare bodies had no cap.** A body handed back went to `Spare` forever; each breed kept as many as it ever had in view at once, and through them the breed's mesh, clips and coats, which defeated `ForgetFolderMinutes`. | 5 breeds' sets: Cat ~49 MB uasset (35 MB coats), dogs 21-28 MB each = ~145 MB uasset, est. **60-100 MB runtime**; plus up to 20 per breed x ~0.2 MB hidden bodies (12-15 UObjects each) | yes, 52a873cb3 |
| 4 | Shared people looks (`Crowd_11..13`, `Girl_a/b`, `Guy_a/b`, `Kid_*`) asked with `Ready` without bLetGo stay held for the run (by design: "a shared look stays held for the next of that look"). | ~10 MB each, ~70-90 MB for the pool looks. With the full town every townsperson has an own model and the pool looks go unused except for people whose model is missing | no (by design; disappears with the full town) |
| 5 | Bird pose meshes (`SM_<Species>_<Pose>`, 406 files, 53 MB uasset) and their plumage materials/textures are singles held for the run. They are the instanced renderer's meshes for all ~1080 birds, so they must stay. | est. 40-80 MB runtime | no (needed) |
| 6 | Train gulls and cruise cormorant/gull folders: `FolderReady` without bLetGo, held after the first ride. | 2-3 species x ~20 MB | no: those systems may stop asking once ready and later spawn with `LoadObject`; making them bLetGo needs their owners to re-ask before every spawn |
| 7 | `/Game/Characters/Humans/Anims` (72 clips, 34 MB uasset; heap_1222.md) held for the run. Held props (`LyudBodyAnim` 1196, 171 files, 12 MB uasset) held as singles once used. | ~15-25 MB + <12 MB | no (needed by every body) |
| 8 | Bird bodies (12 max, destroyed out of reach), bird species sets (let go after 10 min), parked townsfolk bodies (capped 24/8), ANpcBody eye MIDs (4 per body, reused), animal MIDs (die with the body) | bounded | already fine |

## The full town: ~940 own bodies

910 townsfolk (every one has `body = Town/R_<key>`, `mesh` = a pool look) + 17 generated named models (927 looks in
`town_looks.json`). From `docs/residents.md` and `blender/residents/build_residents.py` / `atlases.py`:

- **Textures: none per body.** Every resident uses the four shared atlases `T_Resident_{Skin,Cloth,Hair,Eyes}` (BC7,
  512 px tiles packed on a power-of-two grid: Skin 20 tiles = 4096x2048 = 10.7 MB with mips; Cloth and Hair from
  ~4096x2048 to 8192x4096 = 11-43 MB each; Eyes ~2048^2 = 5.3 MB). **~40-100 MB once**, whoever is drawn. With
  `atlases.py --tile 1024` (the Mac's larger skins) x4: 160-400 MB once.
- **Mesh per body**: 24k triangles LOD0, LOD1-3 11k/4.3k/1.4k (`LOD_Resident`), 56 bones, UV0-2, six face morphs, a
  physics asset, Nanite off.
  - vertices, at ~0.6 per triangle (seams, separate garments, hair cards): 14.4k + 6.6k + 2.6k + 0.8k = ~24.4k
  - static vertex buffers: position 12 + packed tangents 8 + 3 half UVs 12 = 32 B; skin weights (8-bit indices for 56
    bones, 16-bit weights) 12 B at 4 influences, 24 B at 8: 44-56 B a vertex -> **1.1-1.4 MB**
  - index buffers (16-bit): 40.7k triangles x 6 B = **0.24 MB**
  - morph targets (6, head and face only, ~5.6k deltas on LOD0, ~9k with LOD1-3): CPU deltas 28 B each = 0.25 MB if
    kept, GPU compressed ~0.1 MB -> **~0.1-0.35 MB**
  - ref skeleton, physics asset (~27 KB uasset), sections, sampling: **~0.1 MB**
  - with hardware ray tracing on (Epic/Cine): a skeletal mesh BLAS template, ~**+0.5-1 MB**
  - **per body asset: ~1.6-2.1 MB (~2.6-3 MB with ray tracing); take 2 MB**
- **Per drawn body (instance)**: GPU skin cache output (position + tangent, current and previous) at LOD0 ~0.6-0.9 MB,
  less at LOD1-3; the morph buffer while a face morph is active ~0.35 MB; bone buffers, eyeballs (2 sphere
  components + 4 MIDs), anim instance, held prop: ~0.1 MB. **~0.3-1.3 MB by LOD; ~0.5 MB averaged over a street.**

| Case | Meshes loaded | Estimate |
|---|---|---|
| All 940 own models loaded (the leak's bound, or a dev "load all") | 940 x 2 MB + atlases | **~1.9-2.0 GB** (2.5-2.9 GB with RT) |
| Low, `TownBodies` 20 + 8 warm spares | 28 x 2 + 20 x 0.5 + atlases | **~125-170 MB** |
| Medium/High 32 + 8 | 40 x 2 + 32 x 0.5 + atlases | **~140-200 MB** |
| Epic 48 + 8 (parked ceiling 24 at a crowd's edge: +32 MB) | 56 x 2 + 48 x 0.5 + atlases | **~180-240 MB** (up to ~270 MB) |
| Prefetch cache after this branch (`BodyAssetCache` 32, 30 s) | bodyless models in flight | 0-64 MB, ~0 at rest |

**Does the people system release a resident's model when they leave reach?** Yes when a body was made:
`BodyFor` releases the prefetch once the body holds the mesh, `ReleaseBody` parks the body, `TrimParked` destroys it
past 8 spares after 10 s (24 hard), and the garbage collector frees mesh + skin data. No, before this branch, when the
model loaded but no body was made (finding 1): **worst-case growth was every resident model ever loaded without a body,
bounded by ~1.9 GB**. After 4b714d77f it is bounded by `lyud.People.BodyAssetCache` (32 x 2 MB = 64 MB) and drains
within `lyud.People.BodyAssetSeconds` (30 s). The remaining unbounded holder is the named people's bodies (finding 2,
~250 MB at most, fixed set).

## Fixed on this branch

1. **4b714d77f** `World/LyudPrefetch.{h,cpp}`, `People/PeopleLife.cpp`: `ULyudPrefetch::Ready(Ctx, Path, bLetGo)`.
   `BodyFor` asks with bLetGo for a townsperson's own look, `ANpcBody::IsModelReady` always (every caller releases
   once its body holds the model). A bLetGo model not asked for in `lyud.People.BodyAssetSeconds` (30) is let go; past
   `lyud.People.BodyAssetCache` (32) the least recently asked go first, never one asked in the last 2 s (a waiting
   body asks every frame) and never one still loading. A model also asked for without bLetGo (a shared look, a
   named person) stays held as before. `Release` during an in-flight load now stops the arrival from holding it (it
   was held to the end of the world: also the voice and music prefetches). `lyud.People.BodyAssetCache 0` = old
   behaviour. On screen: nothing changes for anyone in reach; a person who comes back after 30 s loads in the
   background again, as on first sight, at the edge of the 110 m town draw distance (their pooled body, if parked,
   still holds the mesh).
2. **52a873cb3** `Animals/AnimalLife.{h,cpp}`: `lyud.Animals.SpareBodies` (6) and `lyud.Animals.SpareSeconds` (120):
   the longest kept spare body is destroyed past the cap or when unused that long, one a frame. Then
   `ForgetFolderMinutes` can free the breed. A new body of the breed loads in the background (bodies appear at
   110 m for cats, 176 m for dogs). Negative cap / 0 s = old behaviour.

Not changed: the parked townsfolk pool is already capped (24/8, 3 min); bird bodies are already destroyed out of the
nearest 12; MIDs die with their bodies (ANpcBody reuses its 4 eye MIDs).

## What the Mac should check

Compile (clang `-Werror -Wshadow -Woverloaded-virtual`): `LyudPrefetch.cpp` (new nested `FLetGo` brace-initialised,
`TArray<TPair<double, FName>, TInlineAllocator<64>>` sort), `AnimalLife.cpp` (`SpareSince` parallel to `Spare`).
`python3 tools/check_unity_names.py`: 0 duplicated; `tools/check_console_names.py`: 0 duplicated.

In a Development build, at the settled point after a 20-30 minute walk through the town at Epic, then at Low:

```
obj list class=SkeletalMesh              # count SK_R_* (residents) and SK_<Named>; expect ~TownBodies + spares + named seen
obj list class=SkeletalMeshComponent     # bodies alive; hidden named bodies included
obj list class=AnimalActor               # <= lyud.Animals.Bodies + 6
obj list class=MaterialInstanceDynamic   # look for growth between two dumps 10 min apart
memreport -full                          # SkeletalMesh resource sizes (-resourcesizesort), RHI totals, texture pool
ListTextures                             # T_Resident_* atlases once; T_<Named>_* of named people seen; streamer's cached mips
stat streaming                           # streaming pool used vs wanted; hidden bodies' textures as cached
log LogTemp Verbose                      # "Prefetch: let go of N body models with no body"
```

A/B: `lyud.People.BodyAssetCache 0` (old) vs 32 over the same walk, `obj list class=SkeletalMesh` count of `SK_R_*`
should stay near TownBodies + spares with 32 and grow with 0. `lyud.Animals.SpareBodies -1` + `SpareSeconds 0` (old) vs
defaults: `obj list class=AnimalActor` and the breed textures in `ListTextures` after leaving the cats' streets for
15 min.
