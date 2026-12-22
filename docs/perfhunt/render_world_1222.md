# Render thread at Low outside the forests, 2026-12-22 (branch `perf-1222-r4-world`)

A static review (Linux container, no engine) of what the render thread pays for at Low (VSM + DFAO + SSR, TSR) on the
bench route's overlook, terrace, academ and door segments, outside the forests, grass and trees (another pass). Starting
point (docs/benchmark.md): Low is render-thread bound, route median 15.8 ms, overlook 21.2, terrace 17.4, academ 17.3,
door 16.1; 12-04 counts 5374 static mesh components and 1386 ISMCs.

The module is already well tuned here: the town's buildings and dressing are Nanite (import_city.py), the dress sets,
lobby and halls take `LyudDraw` distances, the birds' ~500 ISMCs register hidden and send only changed instances, people
cast shadows within `lyud.People.ShadowDistance`, the town's room lamps are a pool of 24 shadowless lights, the Academ's
lamps cast shadows only within `lyud.Academ.LampShadowCm`, wires are two merged meshes with draw distances. What was
left is below.

## Fixes

| commit | what | expected effect |
|---|---|---|
| 9034db5a9 | `ALyudDoor`: Academgorodok doors inside the flats (leaf `MI_AC_ILeaf`, 288 of its 312) get the flats' insides' draw distance, 60 m x r.ViewDistanceScale (`lyud.Door.InsideDrawCm`, default 6000 = on, look-neutral: past it the insides are not drawn and the opaque far panes close the windows). New Low knobs, defaults as before: `lyud.Door.DrawCm` (every door), `lyud.Door.HandleShadow`. Applied at BeginPlay and on a cvar change (graphics level switch), never per frame. | Every door is up to five non-Nanite, movable engine-cube primitives (frame ISM when built, leaf, handles ISM per leaf) with no draw distance, each with depth, base and VSM non-Nanite shadow draws. Academ: 369 leaves + 369 handle ISMs = ~740 primitives, ~690 of them inside. Away from the Academ (overlook, terrace, door, flight) they all go; in the academ segment those past 24 m (Low) go. Town: 73 street doors (~150 primitives) go past 80 m with the proposed `lyud.Door.DrawCm`. Guess: 0.3-1 ms render thread where the Academ is in the frustum (overlook, academ), less elsewhere. |
| ad07d8f0e | `ALyudCableway::Furniture` (vestibule chairs, planters, the tower stair's posters and sconces) takes `LyudDraw::InteriorCm` like `LobbyMesh` and the dressed halls. `lyud.City.LampBudget` becomes `ECVF_Scalability` (default 24 kept). | ~50-150 movable shadow-casting components over the 7 stations that were drawn from across the map; small, mainly overlook / flight. The lamp budget lets Low cut the town's point lights. |

Mac clang notes: no header changes; locals do not share names with members (free functions in `namespace LyudDoorDraw`;
the tag local is `DoorAcademTag`, not `AcademTag`, which `AcademToggle.cpp` has at namespace scope and a unity build
would put next to it).

## Proposed ini lines (Config/DefaultScalability.ini, owner's call)

```
[ViewDistanceQuality@0]
lyud.Door.DrawCm=20000        ; 80 m on Low (x0.4): a door is ~10 px tall there
lyud.Door.InsideDrawCm=6000
[ViewDistanceQuality@1]
lyud.Door.DrawCm=30000        ; 180 m (x0.6)
lyud.Door.InsideDrawCm=6000
[ViewDistanceQuality@2]
lyud.Door.DrawCm=0
lyud.Door.InsideDrawCm=6000
[ViewDistanceQuality@3]
lyud.Door.DrawCm=0
lyud.Door.InsideDrawCm=6000
[ViewDistanceQuality@Cine]
lyud.Door.DrawCm=0
lyud.Door.InsideDrawCm=0

[ShadowQuality@0]
lyud.Door.HandleShadow=0
lyud.City.LampBudget=12
[ShadowQuality@1]
lyud.Door.HandleShadow=0
lyud.City.LampBudget=16
[ShadowQuality@2]
lyud.Door.HandleShadow=1
lyud.City.LampBudget=24
[ShadowQuality@3]
lyud.Door.HandleShadow=1
lyud.City.LampBudget=24
[ShadowQuality@Cine]
lyud.Door.HandleShadow=1
lyud.City.LampBudget=32
```

`lyud.Door.DrawCm` at Low is the one with a look cost: a street door culled at 80 m leaves its hole (the Academ's
insides are gone by 24 m on Low anyway). Check from the overlook and from the Academ square before taking it.

## Ranked suspects per segment (not fixed; estimates from the data files)

Confidence: H = counted from the data and the code, M = counted but the cost per primitive is a guess, L = a lead.

### overlook (21.2 ms)
1. Forests (other pass).
2. Academ doors, ~740 primitives, if the Academ is in the frustum (fixed above). M.
3. Cable-car ropes: one movable shadow-casting ISM per line (2), `UpdateInstanceTransform` on every span within 900 m
   whose span moved (`ALyudCableway::UpdateRopes`). Few draws, but every moved instance invalidates its VSM pages each
   frame. Test: `r.Shadow.Virtual.Cache.DrawInvalidatingBounds 1` / `stat VirtualShadowMapCache`; a Low knob to make the
   rope ISM shadowless or to stop rope motion beyond ~200 m would be the fix. M.
4. Cabins: 12 x (Shell, Hanger, InsideParts, DoorLeaf) = 48 movable primitives with no draw distance, moved at 10-20 Hz
   when far (per-primitive transform updates on the render thread), plus up to 24 hull widget planes within 300 m.
   InsideParts could take `InteriorCm` at Low (`lyud.Transport.CabinInsideDrawCm`, not done: 12 primitives). L.
5. The town's 93 masked window-card meshes (`ALyudCityBuilding::Windows`, non-Nanite, LD 1200 m) and the
   ALyudCityWindows pane ISMs: masked non-Nanite in depth + base passes from everywhere in the valley. L.

### terrace (17.4 ms)
1. Forests and grass (other pass).
2. Town street doors (73, ~150 primitives), all beyond 80 m from the terrace: `lyud.Door.DrawCm`. M.
3. Station furniture of the near station (fixed). M.

### academ (17.3 ms)
1. 335 Academ point lights: 40 m max draw distance (lights are not scaled by r.ViewDistanceScale but by
   r.LightMaxDrawDistanceScale), 287 room lamps with shadows within `lyud.Academ.LampShadowCm` (Low 8 m). At night ~25
   lit within 40 m. Low could set `r.LightMaxDrawDistanceScale=0.6`. M.
2. Academ doors: the ~690 inside primitives past 24 m now go (fixed). H for the count, M for the gain.
3. 321 ProceduralPlant beds/hedges + the garden forest (plants pass). L.
4. The 4 `_Inside` + 4 `_InsideGlass` parts (Nanite / translucent), drawn to 24 m at Low: fine.

### door (16.1 ms)
1. The club (level content, not reviewable here without the .umap).
2. Town doors near the club: unchanged within 80 m. L.

## Which Mac counters confirm

- `stat SceneRendering`: "Mesh draw calls", "Visible static mesh elements", "Visible dynamic primitives", and the
  render-thread times "InitViews" / "ComputeViewVisibility" / "GatherDynamicMeshElements". Before/after on the overlook
  and academ segments with `lyud.Door.InsideDrawCm 0` vs `6000` and `lyud.Door.DrawCm 0` vs `20000` at Low.
- `stat ShadowRendering` and `stat VirtualShadowMapCache` (static/dynamic invalidations): doors, handles, ropes.
- `stat InitViews` "Occlusion queries" / "Processed primitives".
- Insights (`-trace=default,gpu`): `FSceneRenderer::ComputeViewVisibility`, `SetupMeshPass`, `BuildRenderingCommands`
  (VSM non-Nanite), `UpdatePrimitiveTransform` (cabins, ropes) on RenderThread.
- `r.VisualizeOccludedPrimitives 1` from inside the Academ shows the doors still drawn through walls.
- `lyud.City.Report` / `lyud.Door.List` give the counts in-game.
