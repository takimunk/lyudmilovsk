# Graphics settings

The player picks a preset (Auto, Low, Medium, High, Epic, Cinematic) or a level per group on the menu's **Graphics**
page (F10 → Settings → Graphics). A level means the same thing everywhere: the menu, `scalability N` and
`sg.ShadowQuality N` in the console, and the benchmark's presets (`tools/bench.sh 0,1,2,3`).

| what | where |
|---|---|
| the levels: the engine's `BaseScalability.ini` with the game's changes and its own `lyud.*` knobs | `Config/DefaultScalability.ini`; phones also `Config/IOS`, `Config/Android` |
| Auto detection, render resolution, TSR history, frame cap, power saving, the saved settings | `Source/.../UI/LyudGraphics.{h,cpp}` (`LyudGraphics::`, `ULyudGraphicsSubsystem`) |
| the Graphics page | `Source/.../GameMenu/SLyudGameMenu.cpp` (`MakeGraphics`), strings `ui.gfx.*` |
| checks and measurements | `tools/check_scalability.py`, `tools/bench_gfx.sh`, `tools/bench.sh` |

The settings are stored in `GameUserSettings.ini`, section `[Lyudmilovsk.Graphics]`: `Levels` (ten groups in the
page's order), `Auto`, `Resolution`, `FrameLimit`, `VSync`, `PowerSaving`, `MotionBlur`, `Brightness`, `FieldOfView`, `DetectedGpu`,
`Window` (`borderless`, `windowed`, `fullscreen`; absent until the player picks one: the engine's own mode then) and
`WindowSize` (`desktop` or `WxH`). The game's own window (not the editor's Play) also keeps the engine's
`UGameUserSettings` in step: levels, VSync, frame limit, window mode and resolution.

## The page

- **Preset**: Auto (this machine's level, shown as "Auto (High)"), Low .. Cinematic, or Custom once a group differs.
  From Custom, ‹ › take the lowest or the highest of its levels for all groups.
- **Resolution**: Auto (by the level and the window, shown with the percentage it comes to now) or a fixed 50, 58,
  67, 75, 85 or 100% of the window.
- **Frame limit**: 30, 60 (the default), 90, 120 or none. **VSync**: off by default.
- **Window**: only in the game's own window on desktops; the editor's Play has the editor's. See [Window and
  screen resolution](#window-and-screen-resolution).
  - Mac: Fullscreen (borderless, the screen's own size) or a window of three quarters of the screen, as before.
  - Windows: Borderless, Fullscreen (exclusive) or Windowed. Linux: Borderless or Windowed.
- **Screen resolution** (Windows and Linux): Native / 3/4 of the screen, then the sizes at the screen's aspect,
  biggest first. Borderless: what TSR upscales to; exclusive: the display mode; a window: its size.
- **Power saving** (on by default): 30 fps while the menu is open over the paused world, 10 fps while the game's
  window is in the background or minimized (`lyud.Gfx.MenuFps`, `lyud.Gfx.BackgroundFps`).
- **Motion blur** (on by default): off sets `r.MotionBlur.Amount` 0 by code over `DefaultEngine.ini`'s 0.15, and the
  engine skips the pass. Turning it on gives the ini's value back. For players who get motion sick, and a little
  GPU time.
- **Brightness**: -4 .. +4 around Default. Each step adds 0.1 to the engine's display gamma (`UEngine::DisplayGamma`,
  the same value the `gamma` console command sets; 2.2 by default, so 1.8 .. 2.6). A higher gamma lifts the darks most:
  for night scenes on dim laptop screens. It also touches the menu and the HUD if the engine's Slate renderer applies
  the display gamma (not checked).
- **Field of view**: the hero's horizontal angle, 75 .. 110 degrees (90 by default, the hero's `Fov`). Looking down
  still widens it by `FovLookDownExtra`; binoculars and the camera zoom from it. Only in runs someone watches:
  tests and the benchmark keep 90. A wider view draws more of the world.
- Below the groups, a note appears when a Plants change has moved `lyud.Forest.Variants` away from what this world's
  forests were laid out with: that part waits for the next start.
- **Details**: each of the ten groups on its own (View distance, Shadows, Global illumination, Reflections, Plants,
  Sky/sea/effects, Post process, Textures, Shading, Anti-aliasing). A press past either end changes nothing (Auto
  stays).
- Below: the pixels drawn now for the window ("1440×810 for a 1920×1080 window"; with a lower borderless resolution
  "1152×648, upscaled to 1920×1080 for a 3840×2160 screen") and the GPU and memory.

## The levels

What the game changes against the engine's levels (everything else is the engine's `BaseScalability.ini`):

| group | Low | Medium | High | Epic | Cinematic |
|---|---|---|---|---|---|
| View distance: static mesh LODs (x `r.StaticMeshLODDistanceScale`) | 1.4 | 1.2 | 1 | 1 | 1 |
| birds moving as animated bodies, drawn to (bird lengths; `lyud.Birds.Bodies`, `.DrawDistance`) | 4, 400 | 8, 550 | 12, 700 | 12, 700 | 12, 700 |
| people drawn to (m; `lyud.People.DrawDistance`); cats and dogs as bodies, drawn to (m; `lyud.Animals.Bodies`, `.DrawDistance`) | 80; 8, 60 | 110; 12, 85 | 150; 20, 110 | same | same |
| townsfolk drawn at once, to (m; `lyud.People.TownBodies`, `.TownDrawDistance`) (each a skinned body with clothes: memory and render thread) | 20, 60 | 32, 85 | 48, 110 | same | same |
| people's, cats' and dogs' skeletons posed every frame / every second frame to (m, for a person's size; beyond: every third, interpolated; `lyud.Anim.RateScale`) | 10 / 22, all of them | 15 / 34, all of them | 20 / 45, townsfolk and (with `lyud.Anim.Smooth`) the named people; animals every frame | same | same |
| faces' eyeballs drawn to (m; past it only the dark sockets behind the openings; `lyud.People.EyeDistance`, x 90 / field of view) | 12 | 20 | all | all | all |
| skinned meshes start this many LODs down (engine `r.SkeletalMeshLODBias`, unchanged) | 2 | 1 | 0 | 0 | 0 |
| Shadows: the sun's virtual shadow maps (`r.ShadowQuality`, `r.Shadow.Virtual.ResolutionLodBiasDirectional` and `...Moving`, `r.Shadow.Virtual.MaxPhysicalPages`) | half resolution, hard: 3, 1, 1024 pages (engine: no shadows) | 70%, soft: engine's, 0.5, 1024 | engine | engine | engine |
| lights' draw distances x (`r.LightMaxDrawDistanceScale`; the engine's Low 0 turns them off) | 0.5 | engine (0.5) | engine (1) | engine | engine |
| Academgorodok room lamps cast shadows within (m; `lyud.Academ.LampShadowCm`) | 8 | 15 | all | all | all |
| forest tiles cast shadows when their nearest tree is within (m; `lyud.Forest.ShadowDistance`; off past it + 25%, at least 30 m) | 120 | 200 | all | all | all |
| people's bodies cast shadows within (m; `lyud.People.ShadowDistance`; off past it + 10%) | 30 | 50 | all | all | all |
| Global illumination | no Lumen, distance field AO (`r.DistanceFieldAO` 1, `r.AOQuality` 1, `r.SkylightIntensityMultiplier` 1.0; engine: no AO, sky dimmed) | engine (Lumen) | engine | Lumen at the engine's High (the engine's High GI lines, plus the three AO lines) | engine |
| sky light captured in real time (`r.SkyLight.RealTimeReflectionCapture`; engine: off at Low and Medium) | on | on | on | on | on |
| Lumen's surface cache (`r.LumenScene.SurfaceCache.AtlasSize`; ~250 MB at 3584, ~80 MB at 2048) | 2048 (no Lumen) | 2048 | 3584 | 3584 | 4096 |
| mesh distance fields' brick atlas aims at (layers; `lyud.Gfx.DistanceFieldAtlasDepth`, set by code into `r.DistanceFields.BrickAtlasMaxSizeZ`) | 16 (~128 MB) | engine (32, ~256 MB) | engine | engine | engine |
| Reflections | screen-space, `r.SSR.Quality` 1 (engine: sky only) | engine | engine | Lumen at the engine's High (`r.SSR.Quality` 2, `r.SSR.HalfResSceneColor` 1, `r.Lumen.Reflections.*`) | engine |
| Textures | one mip down, `r.Streaming.MipBias` 1 (engine: 16, the smallest mips) | engine | engine | engine | engine |
| streamed textures' pool (MB, `r.Streaming.PoolSize`; engine 400 / 600 / 800 / 1000 / 3000; also the only cap on cached mips; on a Mac the machine's own memory) | 300 | 500 | 600 | 700 | 1200 |
| textures stream for a screen at most this tall (`r.Streaming.MaxEffectiveScreenSize`, 0 the window's) | 720 | 1080 | 0 | 0 | 0 |
| Effects: material quality, detail mode (`r.MaterialQualityLevel`, `r.DetailMode`) | 1 (High), 3 (Epic) | 1, 3 | engine's 1, 3 set here | engine's | engine's |
| clouds' ray-march samples (`lyud.Sky.CloudSamples`: the view, their shadow, the sky light's capture) | 0.5 | 0.7 | 0.85 | 1 | 1 |
| scud under a raining deck (`lyud.Clouds.Scud`: a few ALU per cloud sample in a 0.6 km band under the base, only while it rains; phones off) | off | off | on | on | on |
| sea (`lyud.Sea.Quality`: 0 phone, 1 medium, 2 desktop, -1 the platform's), fish (`lyud.SeaLife.Density`), motes in the water (`lyud.SeaLife.Motes`) | 0, 0.5, off | 1, 0.75, on | -1 (desktop: 2), 1, on | same | same |
| the sun's shafts under the water (`lyud.Underwater.Shafts`: samples a pixel along the ray, only while the camera is under in clear daylight; phones 0) | 0 | 0 | 3 | 4 | 4 |
| rain's roof map: share of its slow refresh re-traced a frame (`lyud.Rain.RoofRefresh`; 64 traces of 180 m at 1 while wet, 16 while dry) | 0.25 | 0.5 | 1 | 1 | 1 |
| first snow of a session reads the world, game-thread ms a frame (`lyud.Winter.TraceMs`) | 3 | 4 | 6 | 6 | 6 |
| the river Ural's motes of light drawn at night, share (`lyud.Topi.Motes`; additive sparks, the rest fold to a point in the material) | 0.5 | 0.75 | 1 | 1 | 1 |
| the town's fake lamp pools on the ground at night (`lyud.CityWindows.Pools`: one additive quad a lamp, lane lamps and the squares' far lamps; no light) | off | on | on | on | on |
| Post process | engine | light shafts on (`r.LightShaftQuality` 1) | engine | engine | engine |
| Plants: grass tufts (`lyud.GrassDensity`), forest floor (`lyud.ForestFloor.Density`), live plants' shaping ms a frame (`lyud.Plants.ShapeBudgetMs`) | 0.4, 0.5, 1 | 0.65, 0.75, 1.5 | 0.85, 1, 3 | 1, 1, 3 | 1, 1, 3 |
| forest floor's logs, stumps, boulders, branches, roots cast shadows (`lyud.ForestFloor.Shadows`) | no | yes | yes | yes | yes |
| lone trees seen baked only from afar (town maples past 35 m): their bake starts at LOD (`lyud.Plants.FarBakeFirstLod`; less memory; 2 casts no shadow) | 2 | 1 | 1 | 1 | 1 |
| forest: fruit trees made live near the camera (`lyud.Forest.MaxLive`, -1 the forest's 10); wind out to (m; `lyud.Forest.WindDistance` 75 / 70 / 80 / 120 / 0 x `r.ViewDistanceScale`) | 3; 30 | 5; 42 | 8; 64 | 10; 120 | 10; everywhere |
| forest: draw distance x (`lyud.Forest.DistanceScale`), trees cast shadows (`lyud.Forest.Shadows`) | 1, yes | 1, yes | 1, yes | 1, yes | 1, yes |
| forest: seeds per species (`lyud.Forest.Variants`, 0 the forest's 3; baked kinds in memory, instanced components drawn), from the next start | 1 | 2 | 3 (the forest's) | 3 | 3 |
| forest kinds bake from LOD (`lyud.Forest.BakeFirstLod`; 1 drops LOD 0, drawn within ~32 m at Low), from the next start | 1 | 0 | 0 | 0 | 0 |
| threads preparing baked tree kinds (`lyud.Plants.BakeWorkers`; x2 after a calendar jump) | 1 | 2 | 3 | 3 | 3 |
| poplar fluff's drifts along the kerbs in June (`lyud.Fluff.Lying`, share laid; docs/festivals.md) | 0 | 0.5 | 1 | 1 | 1 |
| Auto resolution of a 1080p window | 50% | 58% | 67% | 75% | 100% |

- **The CPU at Low and Medium** (2026-12-05, aim: 30 fps on a 4-core / 8-thread laptop at Low; static reading of
  Source, not measured). The engine has no CPU group, so the game's CPU knobs sit where their kind already is: the
  bodies' animation rate in View distance (beside the bodies' numbers and draw distances), the rain's and the snow's
  traces in Effects, the plants' shaping in Plants; the Low preset lowers all of them at once. What they cost and save:
  - `lyud.Anim.RateScale` (0.5 / 0.75 / 1): the engine's update rate optimisations on the people's and animals'
    skeletons, the frames between evaluations interpolated. The townsfolk always had them (every frame within ~20 m,
    every second to ~45 m, every third beyond), and so do the named people under `lyud.Anim.Smooth` (those bands pose
    a body every frame wherever its face can be made out); below High the distances shrink by the scale and cats and
    dogs (and the named people without `lyud.Anim.Smooth`) take them too (at High and up those are posed every frame as
    before; a body a lower level stepped down goes back to every frame). A skipped frame skips the anim instance's game-thread update (the foot traces within
    25 m, the eyes' material parameters, the clip blend) and its worker evaluation: with Low's ~20 townsfolk and the
    named people and animals in view, ~0.3-0.6 ms of game thread and more on the workers. Looks only: where a body
    stands, what it does and every quest's distance come from the simulations, never from a pose. Applied when a body
    is made and to every body when the level changes (settings only, no render state).
  - `lyud.Rain.RoofRefresh` (0.25 / 0.5 / 1): the rain's roof map (64 x 64 cells of 1.5 m round the camera) re-traces
    64 cells a frame while rain falls or the ground shows wet and 16 while dry (a sweep a second / every four seconds),
    for things that move over it; each cell is a line trace of 180 m (up to four past people). The share scales either
    rate; Low's quarter re-traces 16 (4 dry): ~0.2-0.5 ms a frame in town. New ground at the map's edges is traced as before;
    only a moved roof (a cabin, a train) is noticed in ~8 s instead of ~2 s. It feeds the rain mask, the open sky of the
    soundscape and the reading light: looks only.
  - `lyud.Winter.TraceMs` (3 / 4 / 6): while the first snow of a session reads the world, the game thread waits that long
    a frame on the worker threads' traces (a `ParallelFor`): 6 ms is a fifth of a 30 fps frame on a weak CPU, for the
    seconds the read takes. Low's 3 makes it take twice as long; the snow settles that much later.
  - `lyud.Plants.ShapeBudgetMs` (1 / 1.5 / 3, was 1.5 / 2 at Low and Medium): the live plants' re-shaping while one
    walks through a garden or a park; ~0.5 ms a frame less there at Low, the trees taking their full shape a little later.
  - Checked and left: the birds' simulation is tiered already (near / 40 m / 160 m / 500 m: thinking at 0 / 0.12 / 0.5 /
    2 s, the far ones moved in 0.1 / 0.5 s steps and drawn extrapolated) and costs ~0.014-0.1 ms a step for ~1100 birds
    outside the engine (docs/bird_life.md), the murmuration's 25 Hz flock ~0.1 ms; their renderer writes instances only
    when something moved, and their bodies are `lyud.Birds.Bodies`. The people's and animals' simulations are tiered and
    cheap (the people's under 0.001 ms a step outside the engine, docs/people.md); the townsfolk bodies (`lyud.People.TownBodies`), sea life (`lyud.SeaLife.Density`) and the forests'
    live trees already scale. Throttling any simulation itself (bird ids, positions in saves, quest distances) was left
    alone: the costs are in the bodies and the traces, which the knobs above take.
  - To measure once Unreal runs: `stat game`, `stat anim` and `stat collision` (the `LyudRainRoof` and `PeopleGround`
    scene-query stats) at Low against High on the town route, with `lyud.Anim.RateScale 1` / `lyud.Rain.RoofRefresh 1`
    to isolate each.
- **Skinned bodies at Low and Medium (render thread, 2026-12-05; static reading of Source, not measured).** What a
  person costs: one `USkeletalMeshComponent` (clothes, skin and hair are one generated mesh, `MI_<Id>_body`: there are no
  separate clothing components, so no leader-pose followers to add) with its own `ULyudBodyAnimInstance`, plus, on a
  face with real eyes, four movable sphere components on the head bone (two balls, two dark sockets;
  docs/characters.md "Real eyes"), moved every time the pose is; held items and props are static components hidden
  until used. Already in place: `OnlyTickPoseWhenRendered` on every body (people, placed people, cats, dogs, birds,
  waiters, passengers), update-rate bands (`lyud.Anim.RateScale`), four LODs per person (`LOD_HumanPeople`) which the
  engine's own `r.SkeletalMeshLODBias` (2 at Low, 1 at Medium) already pushes down, no GPU skin cache (the project does
  not compile it: skinning stays in the vertex shader, no recompute tangents), and the cats' and dogs' shadows only at
  their nearest tier. Added:
  - `lyud.People.ShadowDistance` (Shadows: 30 / 50 / 0 m): every `ANpcBody` (the life's, the trains', the diner's, the
    guests'...) casts a shadow only near the camera, checked four times a second with the townsfolk pick
    (`UPeopleLifeSubsystem::ShadeBodies`), `SetCastShadow` only on a crossing (10% margin). The same decision covers
    every primitive attached to the body's mesh: the hand prop, the easel, the chess board, the snow pusher, the
    blanket, the gamepad, a crew's life jacket (`ANpcBody::ApplyShadowNear`; a child that never cast, the eyeballs,
    is left alone: only the ones it put out carry the `LyudShadowFar` component tag and are put back; a child made
    while far is put out on the next pass). Hidden bodies (parked, away) are skipped; as one is shown
    (`ANpcBody::SetActorHiddenInGame`) its shadow is decided for where it stands before the scene gets it back, so a
    body shown far off never casts for a moment and one shown near casts at once. It runs in any game map: with the
    life running from its present pass, otherwise (another map, `lyud.People 0`) from the subsystem's own tick, the
    same 4 Hz pass and nothing else. Between crossings a pass only compares flags. A moving skinned body
    redraws its virtual shadow map pages every frame: with Low's ~20 townsfolk and the named in view, perhaps half of
    them are past 30 m, ~10-20 fewer dynamic shadow casters (render-thread draw commands and GPU shadow raster).
  - `lyud.People.EyeDistance` (View distance: 12 / 20 / 0 m): past it the two balls of a face are hidden (no scene
    proxies, no gaze writes) and the sockets, which cover the openings, stay: 2 of the 4 eye primitives of every far
    face leave the scene, ~40 fewer movable primitives with a full crowd at Low. Checked in the face's own update (it
    only runs for a body in view), visibility changed only on a crossing (15% margin); a narrower field of view
    (binoculars, the camera's zoom) pushes the distance out.
  - Left: fixed skeletal bounds (`bComponentUseFixedSkelBounds`): the reference pose's box does not hold a sitting,
    lying or swimming body, which would then cull too early; morph targets (blink, lips) are only active while their
    weights are non-zero (a blink ~5% of the time, lips while talking), so a far face costs nothing there already.
  - Together perhaps 0.2-0.5 ms of render thread at Low in a crowd. To measure: `stat scenerendering` (dynamic
    primitives, shadow draws), `stat initviews`, with the two knobs at 0 to isolate them.
- **Whole instanced components (render thread at Low, 2026-12-05; static reading of Source, not measured).** The
  benchmark at Low (M5 Max, 1280x720) is bound by the render thread: 4-5 ms of its own work, ~3.8 ms waiting on the
  occlusion queries' fence and ~1.6 ms on the visibility tasks (turning the occlusion queries off gave no gain in
  the 2026-12-05 `bench_mem` run: see "Measured: memory and GPU" below). An instance's end cull (`SetCullDistances`) is applied
  only after the render thread's per-primitive work: a component with no draw distance of its own is frustum-tested,
  occlusion-queried, given its draw commands in the main and the shadow views every frame from anywhere on the map,
  and the GPU then culls every instance. What the code makes at run time, by count:
  - forests: one plain instanced component per tile x species x age x seed: 345 tiles of ~260 x 240 m (a radius of
    ~180 m), ~4-12 kinds each at Low's one seed, so ~1.5-4k components (2-3x that at High and up), all of them with
    shadows; their trees end at 500 m x `r.ViewDistanceScale` (200 m at Low);
  - birds: ~500 instanced components (36 species x 7 poses x 2 sets), most empty (no scene proxy); town-wide bounds, so
    left without a distance;
  - grass: 87 tuft patches x 2 rings (near 35 m, far 90 m x the species' scale x the view scale: 14 / 36 m at Low) and
    79 herb patches x 2 seeds (built only near the camera); no shadows;
  - the forest floor (one actor round the camera, a component per kind within its reach), vines (4 leaf buckets and
    berries each), lone plants (leaves, litter, fruit, blossoms), the seabed (round the camera), the town's prop sets
    (`ALyudPublicSpaces`, one per kind spread over the town), the city windows (a few town-wide sets, seen from afar).
  - far birds (`ABirdLifeRenderer`, ~500 species x pose x plumage components, mostly empty): hidden while empty
    (shown on the first bird, hidden after 2 s without one; render state made again only on the change), spare
    instances parked at a bird of the pose rather than the origin so bounds are the birds' own (docs/bird_life.md).
  `LyudDraw::FitInstanced` (`World/LyudDrawDistance.h`) gives an instanced component its own draw distance from its
  instances' end cull: the engine measures a primitive's distance from its bounds' middle and multiplies its draw
  distance by `r.ViewDistanceScale`, so the distance is end cull + bounds radius / the scale, and the component goes
  exactly when its nearest instance would. Called after the instances go in and after every `SetCullDistances`
  (forests' kinds, their quality changes and rebakes; grass rings and herb patches; vine leaves and berries; lone
  plants' blossoms; the town's prop and hi3d sets); the component is tagged `LyudFitCull`, and the View distance
  resend (`lyud.Gfx.RefreshInstances`, spread over frames) fits tagged components again for the new scale. It moves
  only the draw distance (`SetCachedMaxDrawDistance`: no render state is made again), never per frame. At Low a
  forest kind now draws within ~380 m of its tile's middle: ~7-10 of the 345 tiles round the camera instead of every
  tile in the frustum (~a quarter of them), so some hundreds of components fewer to occlusion-query and to draw in
  the main and shadow views; grass patches go past ~80 m. Expected: ~0.5-1.5 ms of render thread and fewer occlusion
  queries at Low, less at Epic (680 m). The town's prop sets had the plain cull distance as the component's (150 m,
  60 m at Low, from the town's middle): if the engine's distance is from the bounds' middle, as read, whole sets of
  benches and lamps vanished far from the middle; they now go by their nearest prop (more drawn there, correctly).
  Not done: merging the grass rings, the birds' town-wide sets (forest shadows by distance: see the next item). To measure:
  `stat initviews` (Processed / Frustum / Occluded / Distance culled primitives, occlusion queries) and
  `stat scenerendering` (mesh draw calls) at Low on the bench route, with `r.ViewDistanceScale` moved and back to
  check the refit (the log's "instanced meshes resent"), and Low's screenshots of the forest edge at 200 m (no gap
  between tiles) and the town's benches from the edge of the town.
- **Forest shadows by distance (render thread and shadow pass at Low and Medium, 2026-12-05; not measured).** Every
  kind of every forest tile within the draw distance (~7-10 tiles at Low, each ~4-12 instanced components) was also a
  shadow caster: the virtual shadow map's views take its per-primitive work and draws, casters behind the camera
  included, and a tile's kinds within the wind distance invalidate their cached pages every frame. `lyud.Forest.ShadowDistance`
  (Shadows group: 120 m at Low, 200 m at Medium, 0 = every tile from High on): a tile whose nearest tree's foot (its
  trees' box) is farther than that from the camera turns `SetCastShadow` off on its kinds; its trees still draw. A tile
  goes off only past the distance + 25% (at least 30 m) and back on within the distance, so the camera on the line
  does not flick it; a tile looks twice a second or when the camera moved 20 m (`AProceduralForest::UpdateShadowDistance`,
  in the forest's tick), and at most 2 tiles change in a frame across the world (each change re-creates its kinds'
  render state and drops their cached shadow pages; a tile waiting for its frame ticks every frame till then). In a
  game with a distance set a forest starts without shadows: the few near ones turn on in the first frames, the far
  ones are never touched. At Low the shadow-casting forest drops from ~7-10 tiles to the ~3-6 round the camera
  (roughly half the forest's shadow casters). The look: past 120 m the trees stand without shadows, the ground under
  them lit; a tile's shadows appear as the camera comes within the distance of its nearest tree (a tile is ~260 m
  across, so its far trees cast from up to ~350 m). A tile's components carry the engine's automatic
  `ShadowCacheInvalidationBehavior`: trees past the wind distance have no vertex motion and stay cached, nearer ones
  sway and must re-draw, so a Static or Rigid setting would freeze swaying shadows. Since 2026-12-22 a tile out of the wind's reach (the
  wind distance, at most the material's own 90 m fade, + 30 m) also turns `bEvaluateWorldPositionOffset` off on its
  kinds (`lyud.Forest.StillTiles`, every level, nothing on screen changes), and `lyud.Forest.ShadowRigid` (proposed for
  Low) freezes the near trees' shadows instead of redrawing them: see [perfhunt/render_forest_1222.md](perfhunt/render_forest_1222.md). To measure: `stat initviews` and
  `stat gpu` (ShadowDepths) at Low on the bench route, `tools/bench_gfx.sh fshadow0` with `PRESET=0`, and screenshots
  from the club's upland over the forest at dusk (long shadows show the line most).
- Material quality stays High and detail mode Epic at every level: the game's materials have no quality switches,
  and a change of either would cost seconds of a frozen menu (every material's shaders cached again, every
  component sent to the renderer again) for nothing visible.
- A level change reaches the game's plants without a stall: one forest and one grass patch a frame take it (one
  waiting for its frame does nothing else), a lighter level sends the farthest live plants back to their bakes at
  once, and a View distance change resends the world's instanced meshes 20000 instances a frame.
- **Measured: memory and GPU at Low against Epic** (2026-12-05, `tools/bench_mem.sh 0,3` at 0fff37b2, M5 Max,
  offscreen 1280x720, the hero on the bench route's terrace). Process physical memory (memreport): Low 11.6 GB, Epic
  11.4 GB, so the levels hardly move the process's memory: most of it is what every level holds. The GPU's targets do drop: the render-target pool 422 MB at Low against 1326 MB at Epic, UAVs 392 against
  980 MB. GPU time on the terrace 5.9 ms at Low against 8.2 ms at Epic. Occlusion queries turned off gave no gain.
  An offscreen run starts at the default level (Epic) and `bench_mem` then sets Low, so Low's figure may hold Lumen's
  targets from those first frames (see "Lumen's memory after a drop" below; not checked); a real window's targets are
  bigger than 720p's.
- **Memory at Low and Medium.** The streamer sizes a texture's mips by the window's height, not by the pixels drawn,
  so a fullscreen Retina Mac at Low (1964 rows, ~790 drawn) held mips for 1964 rows: `r.Streaming.MaxEffectiveScreenSize`
  720 at Low drops one to one and a half mips there (a quarter to an eighth of a close texture's memory) and nothing
  in a 720p window; Medium's 1080 changes only windows taller than 1080p. The pools are a cap: where the textures in
  view want more, the farthest drop mips. Lumen's surface cache at Medium is 2048 texels square (all its layers ~80 MB,
  ~250 MB at High's 3584), and fewer cards are captured a frame. At Low the distance fields' brick atlas aims at half the engine's size; past it
  the farthest meshes keep coarser mips, which distance field AO (all Low reads of them) hardly shows; the engine's
  variable takes no scalability lines (no `ECVF_Scalability`), so the game sets it by code from the level's
  `lyud.Gfx.DistanceFieldAtlasDepth` (a console variable sink, only when the value moves; 0 gives it back). A baked tree kind being prepared holds its four LODs'
  mesh descriptions (hundreds of MB for a grown tree) until the game thread takes it, and up to twice the workers'
  number wait so: Low's one worker and Medium's two lower that peak at the start and after a calendar jump (the
  forests fill in more slowly there) and leave a weak CPU's cores to the game. All of these take at once on a change
  of level (the streamer and Lumen resize their pools; the bake workers at the next launch). The forests' baked meshes
  are built at runtime (`UStaticMesh::BuildFromMeshDescriptions`, which makes no mesh distance field or Lumen cards),
  so the 108k trees should cost nothing in distance field AO or Lumen's scene at any level (not yet checked in the
  engine: `r.DistanceFields.LogAtlasStats 1` and `r.Lumen.Visualize.CardPlacement 1` would show them).
- **Memory, round 2 (static reading of Source, not measured).** At Low the forests' kinds bake without LOD 0
  (`lyud.Forest.BakeFirstLod` 1): LOD 0 (every leaf at a stride of 2, branches to the third order) is about 60% of a
  kind's triangles and Low's LOD scale draws it only within ~32 m, where a tree now shows LOD 1 (a sixth of the leaves,
  larger, no twigs). With Low's one seed per species that is a few hundred MB of tree meshes. The winter's grids over
  the whole map (cover, shelter and drift factor at 2 m, field and paths at 1 m, ice at 3 m: ~0.35 GB) and its three
  render targets used to stay from the first snow of a session until the world ended; from April to October, with no
  snow, ice or snowfall and the near snow gone, they go after `lyud.Winter.ReleaseSeconds` (600 s of real time, every
  level: 0 keeps them) and the next snow reads the world again, as the first winter of a session does. Copies kept for
  nothing beside them (the 1 m roof read, the replaced drift factor and ice distances, ~30 MB) are dropped at once.
  Checked and left: every runtime `BuildFromMeshDescriptions` passes `bCommitMeshDescription = false` and no
  `bAllowCpuAccess` (the sleeper's blanket now too); the plants' instanced components have no collision, navigation,
  distance field or dynamic indirect lighting; no hardware ray tracing; sounds load on demand (the engine's default)
  with a 64 MB stream cache; the code's render targets are small (cabin posters, diary pages, photo prints). Not yet
  known and worth one look in the engine: whether 5.8's `UStaticMesh::BuildFromMeshDescription` keeps a CPU copy of
  every LOD's vertex buffers in a cooked game (`memreport -full`, the tree meshes' resource sizes against their
  triangles); if it does, the baked trees cost twice what their GPU buffers do.
- **Lights at Low and Medium.** The engine's Low sets `r.LightMaxDrawDistanceScale` 0, and a scaled draw distance of 0
  means no limit (SceneVisibility; the engine's Low expected no local shadows, so it hardly mattered there): at Low
  every light with a draw distance lit the frame from anywhere, the Academgorodok's ~300 lamps (40 m each) among them.
  Low takes Medium's 0.5 (the lamps go out past 20 m, fading over 5). Up to ~25 of those lamps burn at night and cast
  shadows as placed (no light through the partitions), each a point light's six virtual shadow map faces drawn and
  then sampled per pixel: at Low only those within 8 m of the player keep them, at Medium 15 m (the room one stands
  in and its neighbours; `lyud.Academ.LampShadowCm`, checked twice a second, set on a lamp only when it changes).
  Farther lamps light their rooms without shadows; from outside the walls hide the difference, from inside a far
  lamp can light through a partition.
- **The sky light at every level.** The sky light (`ALyudSky`, a captured scene, real-time) captures the sky once,
  when it is made, if `r.SkyLight.RealTimeReflectionCapture` is off, and the engine's Low and Medium turn it off: a
  game started at noon kept the noon sky's ambient through the night, one started at night dark days. It is on at every
  level now: the engine spreads the capture and its convolution over several frames
  (`r.SkyLight.RealTimeReflectionCapture.TimeSlice`, on by default), and the clouds marched into it take the level's
  `lyud.Sky.CloudSamples` (`ReflectionViewSampleCountScaleValue`; before, 1 at every level). Costs a little at Low
  and Medium (a small cube of sky and clouds a few frames apart; not measured).
- `lyud.Forest.Variants` is read when a forest lays out its trees (its start), so a change of level reaches the forests'
  seeds at the next start of the world: laying every forest out again at once would freeze the game for seconds. The
  townsfolk's pools only grow: a lower level draws fewer at once, but bodies a higher level spawned stay parked, hidden.
- `r.ViewDistanceScale` (the engine's 0.4 / 0.6 / 0.8 / 1 / 10) also scales every draw distance: the forests' 500 m
  becomes 200 m at Low, 300 at Medium, 400 at High, 5 km at Cinematic. The wind distances in the table already
  include it (`lyud.Forest.WindDistance` 75 / 70 / 80 / 120 / 0 x the scale). Trees past the wind distance stand
  still, so the virtual shadow map keeps their shadows cached.
- **Every key a level sets is set at all five levels** (here or in the engine's file). Scalability only sets the
  keys a level lists, so a key missing at one level keeps whatever the level before left there (Epic's shadows
  would stay on Low until a restart).
- **The game's own knobs carry `ECVF_Scalability`** where Source defines them (all 47 `lyud.*` keys the levels set
  do, 2026-12-22). The engine drops a scalability line
  for any variable without the flag (an ensure, and the value is ignored: `UE::ConfigUtilities::OnSetCVarFromIniEntry`);
  until 2026-11-07 eleven of the sixteen `lyud.*` knobs lacked it, so the birds, people, animals, forest floor, sea,
  sea life, clouds and plant-shaping lines did nothing.

`tools/check_scalability.py` checks both against the engine and Source:

```sh
tools/check_scalability.py                                   # the engine at $UE_ROOT
tools/check_scalability.py --cvars <DumpCVars output>        # also: every key is a console variable of this engine
```

### Every key the levels set

As `Config/DefaultScalability.ini` has it on 2026-12-05; `-` is not set there (the engine's `BaseScalability.ini`
value). Besides these, 47 more keys at Epic: the engine's High Lumen settings, 39 in `[GlobalIlluminationQuality@3]`
(`r.Lumen.*`, `r.LumenScene.SurfaceCache.Card*`, `r.LumenScene.DirectLighting.*`, `r.LumenScene.Radiosity.*`,
`r.RayTracing.*`, `r.MeshCardRepresentation.SkeletalMesh`) and 8 in `[ReflectionQuality@3]` (`r.Lumen.Reflections.*`,
`r.Lumen.ScreenProbeGather.MaxRoughnessToEvaluateRoughSpecularForFoliage`, `r.Lumen.TranslucencyReflections.FrontLayer.*`).
Phones change some of these (see Phones). When the ini changes, change this table with it.

| group | key | Low | Medium | High | Epic | Cinematic |
|---|---|---|---|---|---|---|
| ViewDistance | `r.StaticMeshLODDistanceScale` | 1.4 | 1.2 | 1 | 1 | 1 |
| ViewDistance | `lyud.Birds.Bodies` | 4 | 8 | 12 | 12 | 12 |
| ViewDistance | `lyud.Birds.DrawDistance` | 400 | 550 | 700 | 700 | 700 |
| ViewDistance | `lyud.People.DrawDistance` | 80 | 110 | 150 | 150 | 150 |
| ViewDistance | `lyud.Animals.Bodies` | 8 | 12 | 20 | 20 | 20 |
| ViewDistance | `lyud.Animals.DrawDistance` | 60 | 85 | 110 | 110 | 110 |
| ViewDistance | `lyud.People.TownBodies` | 20 | 32 | 48 | 48 | 48 |
| ViewDistance | `lyud.People.TownDrawDistance` | 60 | 85 | 110 | 110 | 110 |
| ViewDistance | `lyud.Anim.RateScale` | 0.5 | 0.75 | 1 | 1 | 1 |
| ViewDistance | `lyud.People.EyeDistance` | 12 | 20 | 0 | 0 | 0 |
| ViewDistance | `lyud.Transport.RopeSwayM` | 300 | 400 | 900 | 900 | 900 |
| ViewDistance | `lyud.Anim.InterpRate` | 3 | 4 | 4 | 4 | 4 |
| ViewDistance | `lyud.Door.InsideDrawCm` | 6000 | 6000 | 6000 | 6000 | 0 |
| Shadow | `r.ShadowQuality` | 3 | - | - | - | - |
| Shadow | `r.Shadow.Virtual.MaxPhysicalPages` | 1024 | 1024 | - | - | - |
| Shadow | `r.Shadow.Virtual.ResolutionLodBiasDirectional` | 1 | 0.5 | - | - | - |
| Shadow | `r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving` | 1 | 0.5 | - | - | - |
| Shadow | `r.LightMaxDrawDistanceScale` | 0.5 | - | - | - | - |
| Shadow | `lyud.Academ.LampShadowCm` | 800 | 1500 | 0 | 0 | 0 |
| Shadow | `lyud.Forest.ShadowDistance` | 120 | 200 | 0 | 0 | 0 |
| Shadow | `lyud.People.ShadowDistance` | 30 | 50 | 0 | 0 | 0 |
| Shadow | `lyud.Door.HandleShadow` | 0 | 0 | 1 | 1 | 1 |
| Shadow | `lyud.City.LampBudget` | 16 | 24 | 24 | 24 | 24 |
| Shadow | `lyud.Forest.ShadowRigid` | 1 | 0 | 0 | 0 | 0 |
| Shadow | `lyud.Sky.CloudShadowRes` | 0.5 | 1 | 1 | 1 | 1 |
| Shadow | `lyud.Sky.CloudShadowExtentScale` | 0.5 | 1 | 1 | 1 | 1 |
| Shadow | `lyud.Sky.CloudShadowSamples` | 0.5 | 1 | 1 | 1 | 1 |
| Shadow | `lyud.Sky.CloudShadowIndoors` | 0 | 0 | 1 | 1 | 1 |
| GlobalIllumination | `r.DistanceFieldAO` | 1 | - | - | 1 | - |
| GlobalIllumination | `r.AOQuality` | 1 | - | - | 1 | - |
| GlobalIllumination | `r.SkylightIntensityMultiplier` | 1.0 | - | - | 1.0 | - |
| GlobalIllumination | `r.LumenScene.SurfaceCache.AtlasSize` | 2048 | 2048 | 3584 | 3584 | 4096 |
| GlobalIllumination | `lyud.Gfx.DistanceFieldAtlasDepth` | 16 | 0 | 0 | 0 | 0 |
| GlobalIllumination | `r.SkyLight.RealTimeReflectionCapture` | 1 | 1 | 1 | 1 | 1 |
| Reflection | `r.SSR.Quality` | 1 | - | - | 2 | - |
| Reflection | `r.SSR.HalfResSceneColor` | - | - | - | 1 | - |
| Reflection | `lyud.Rain.Sheen` | 1 | 1 | 0 | 1 | 1 |
| Texture | `r.Streaming.MipBias` | 1 | - | - | - | - |
| Texture | `r.Streaming.PoolSize` | 300 | 500 | 600 | 700 | 1200 |
| Texture | `r.Streaming.MaxEffectiveScreenSize` | 720 | 1080 | 0 | 0 | 0 |
| Effects | `r.MaterialQualityLevel` | 1 | 1 | - | - | - |
| Effects | `r.DetailMode` | 3 | 3 | 3 | - | - |
| Effects | `lyud.Sky.CloudSamples` | 0.5 | 0.7 | 0.85 | 1 | 1 |
| Effects | `lyud.Clouds.Scud` | 0 | 0 | 1 | 1 | 1 |
| Effects | `lyud.Sea.Quality` | 0 | 1 | -1 | -1 | -1 |
| Effects | `lyud.SeaLife.Density` | 0.5 | 0.75 | 1 | 1 | 1 |
| Effects | `lyud.SeaLife.Motes` | 0 | 1 | 1 | 1 | 1 |
| Effects | `lyud.Underwater.Shafts` | 0 | 0 | 3 | 4 | 4 |
| Effects | `lyud.Rain.RoofRefresh` | 0.25 | 0.5 | 1 | 1 | 1 |
| Effects | `lyud.Winter.TraceMs` | 3 | 4 | 6 | 6 | 6 |
| Effects | `lyud.Winter.Flakes` | 0.5 | 0.75 | 1 | 1 | 1 |
| Effects | `lyud.Topi.Motes` | 0.5 | 0.75 | 1 | 1 | 1 |
| Effects | `lyud.CityWindows.Pools` | 0 | 1 | 1 | 1 | 1 |
| PostProcess | `r.LightShaftQuality` | - | 1 | - | - | - |
| Foliage | `lyud.GrassDensity` | 0.4 | 0.65 | 0.85 | 1 | 1 |
| Foliage | `lyud.ForestFloor.Density` | 0.5 | 0.75 | 1 | 1 | 1 |
| Foliage | `lyud.ForestFloor.Shadows` | 0 | 1 | 1 | 1 | 1 |
| Foliage | `lyud.Plants.ShapeBudgetMs` | 1 | 1.5 | 3 | 3 | 3 |
| Foliage | `lyud.Plants.FarBakeFirstLod` | 2 | 1 | 1 | 1 | 1 |
| Foliage | `lyud.Forest.MaxLive` | 3 | 5 | 8 | -1 | -1 |
| Foliage | `lyud.Forest.WindDistance` | 75 | 70 | 80 | 120 | 0 |
| Foliage | `lyud.Forest.DistanceScale` | 1 | 1 | 1 | 1 | 1 |
| Foliage | `lyud.Forest.Shadows` | 1 | 1 | 1 | 1 | 1 |
| Foliage | `lyud.Forest.Variants` | 1 | 2 | 0 | 0 | 0 |
| Foliage | `lyud.Forest.BakeFirstLod` | 1 | 0 | 0 | 0 | 0 |
| Foliage | `lyud.Plants.BakeWorkers` | 1 | 2 | 3 | 3 | 3 |
| Foliage | `lyud.Fluff.Lying` | 0 | 0.5 | 1 | 1 | 1 |
| Foliage | `lyud.Forest.LodDistanceScale` | 0.75 | 1 | 1 | 1 | 1 |
| Foliage | `lyud.Plants.WindVelocity` | 1 | 2 | 2 | 2 | 2 |

## Phones

Phones get their levels from the device profile and never Cinematic: in 5.8 iPhone 13 and 15 Pro .. 18 Pro are Epic,
iPhone 8 .. 11 High, the first iPhone SE Low; Android goes by its GPU (Low .. Epic). The engine's
`IOSScalability.ini` and `AndroidScalability.ini` tune shadows, reflections and post process for the mobile renderer.
`Config/IOS/IOSScalability.ini` and `Config/Android/AndroidScalability.ini` give back the engine's phone values for what
the project raised for desktops: no shadows, AO or screen-space reflections at Low, Low's small texture mips, the
engine's material quality and detail mode and light shafts (on iOS at Epic only), and the phone's own sea at every
level.
What the project sets for phones (docs/platforms.md has the full list and what is untested):

- **The mobile renderer** on both, not the desktop renderer on iOS (`bSupportsMetalMRT=False`). It has no Lumen, no
  virtual shadow maps and no distance field AO, so `r.DynamicGlobalIlluminationMethod`, `r.ReflectionMethod`,
  `r.Shadow.Virtual.Enable` and the Lumen lines of the levels do nothing there. A phone's Low is the engine's phone
  Low with the game's own knobs below the desktop's Low (the table below): the two files above also take back every
  desktop-only raise at Low (shadows, AO, SSR, texture mips, material quality, detail, the sea).
  Exactly: Low `r.ShadowQuality` 0, `r.DistanceFieldAO` 0, `r.AOQuality` 0, `r.SkylightIntensityMultiplier` 0.8,
  `r.SSR.Quality` 0, `r.Streaming.MipBias` 16; `r.MaterialQualityLevel` 0 at Low and 2 (Medium) at Medium;
  `r.DetailMode` 0 at Low, 1 at Medium and High; `r.LightShaftQuality` at Medium 0 on iOS, 1 on Android (the desktop's);
  `lyud.Sea.Quality` -1 at every level. The only difference between the two files is that light shaft line.
- Android: Vulkan only (no OpenGL ES), arm64, ASTC textures only. iOS: Metal, ASTC (the engine's only iOS format).
- `Config/DefaultDeviceProfiles.ini`: a texture streaming pool of 800 MB on iOS, and 500 MB on Android (250 / 400 /
  700 on `Android_Low` / `_Mid` / `_High`). The desktops keep the engine's 1000 MB. A device profile of the engine's
  that names its own pool wins over these.
- **The game's own knobs** (every `lyud.*` key `DefaultScalability.ini` sets, at all five levels) a notch below the
  desktop's: a phone's Epic is the desktop's Medium, its High between the desktop's Low and Medium, its Medium the
  desktop's Low, its Low below that; Cinematic (never a phone's) repeats Epic. Same values on iOS and Android.
  A platform file's section merges into `DefaultScalability.ini`'s key by key (the config hierarchy), so a key the
  phone file leaves out keeps the desktop's value; the phone files set each of these at every level anyway.

  | knob | Low | Medium | High | Epic |
  |---|---|---|---|---|
  | birds: bodies, draw distance (lengths) | 2, 300 | 4, 400 | 6, 475 | 8, 550 |
  | animals: bodies, draw distance (m) | 4, 45 | 8, 60 | 10, 70 | 12, 85 |
  | townsfolk: bodies, draw distance; people's draw distance (m) | 12, 45; 60 | 20, 60; 80 | 26, 70; 95 | 32, 85; 110 |
  | `Anim.RateScale`, `People.EyeDistance` (m) | 0.35, 8 | 0.5, 12 | 0.6, 16 | 0.75, 20 |
  | shadows: Academ lamps (cm), forest tiles, people (m) | 1 (none), 80, 20 | 500, 120, 30 | 800, 160, 40 | 1500, 200, 50 |
  | `Gfx.DistanceFieldAtlasDepth` | 0 | 0 | 0 | 0 (no distance fields on the mobile renderer) |
  | clouds' samples, fish, motes | 0.35, 0.35, off | 0.5, 0.5, off | 0.6, 0.6, on | 0.7, 0.75, on |
  | `Rain.RoofRefresh`, `Winter.TraceMs` | 0.125, 2 | 0.25, 3 | 0.35, 3 | 0.5, 4 |
  | grass, forest floor, floor shadows | 0.25, 0.35, off | 0.4, 0.5, off | 0.5, 0.6, off | 0.65, 0.75, on |
  | `Plants.ShapeBudgetMs`, `FarBakeFirstLod`, `BakeWorkers` | 0.75, 2, 1 | 1, 2, 1 | 1, 2, 1 | 1.5, 1, 2 |
  | forest: MaxLive, WindDistance (m), DistanceScale, Shadows | 2, 50, 0.7, off | 3, 60, 0.8, on | 4, 65, 0.9, on | 5, 70, 1, on |
  | forest: Variants, BakeFirstLod | 1, 1 | 1, 1 | 1, 1 | 2, 0 |

  The sea stays the phone's own (-1) at every level. None of this is measured on a phone: these are guesses from the
  desktop's levels, to be tuned per device profile once one runs.
- Nothing above makes the world fit: on the M5 Max it held a ~17 GB footprint even at Low (2026-12-04, Auto's
  comment in `LyudGraphics.cpp`) and 11.6 GB of process physical memory at Low offscreen at 720p (2026-12-05,
  `bench_mem`), and a phone has 4-12 GB. The knobs above
  shrink the crowds and the forests' baked kinds (a third of the seeds at Low .. High), not the world itself.

Auto on a phone takes the device profile's level for each group (its `sg.*` values), without the desktops' memory
cap, and Auto resolution there is the device profile's (`r.MobileContentScaleFactor`); only a fixed share on the page
changes it. `tools/check_scalability.py --platform IOS` (or `Android`) checks a phone's levels. Nothing of it has run
on a phone yet.

## Auto

A new install, or settings that came from another machine (`DetectedGpu` differs), picks the level for this one:

| machine | level |
|---|---|
| Apple M Max, Ultra | Epic (the M5 Max: ~20-25 ms on the benchmark route at 1080p) |
| Apple M Pro | High; Epic from the M4 Pro on |
| Apple M (plain) | Medium; High from the M5 on |
| other desktops | the engine's quick CPU and GPU test (`Scalability::BenchmarkQualityLevels`), the lowest of shadows, GI, post process |
| other desktops: by the GPU's own memory (the test knows nothing of it) | under 5 GB (2-4 GB cards) Low, under 7 GB (6 GB) at most Medium, under 11 GB (8 GB) at most High |
| other desktops: an integrated GPU (Intel, AMD APUs; it shares the system's memory) | Low (no Lumen) |
| iOS, Android | what the device profile chose, group by group (no memory cap) |
| desktops under 24 GB of memory / 16 GB and less | at most Medium / Low (the world's footprint was ~17-19 GB on 2026-12-04: Low 17.3, Medium 17.7, High 18.2, Epic 19.0; `bench_mem` on 2026-12-05 read 11.6 / 11.4 GB process physical at Low / Epic offscreen; Low holds the fewest townsfolk bodies and baked forest kinds) |

The log says what Auto saw off a Mac: `Graphics: Auto: level N (benchmark: shadows .., GI .., post ..), M MB video
memory[, integrated]`. Auto runs again only when the GPU's name changes, so a machine that picked before keeps its levels.

## Window and screen resolution

Code: `LyudGraphics::WindowMode`, `WindowSizes`, `ApplyWindow`, `UpdateOutputScale` in `LyudGraphics.cpp`.

| mode | window | TSR's output | screen resolution picks |
|---|---|---|---|
| Borderless (`EWindowMode::WindowedFullscreen`) | the screen's size | the size picked: the window x `r.SecondaryScreenPercentage.GameViewport` (set by code), then a spatial upscale to the window | Native, or a size at the screen's aspect below it |
| Fullscreen, exclusive (`EWindowMode::Fullscreen`, Windows only) | the display switches to the mode picked | the window | Native, or a display mode (`RHIGetAvailableResolutions`) at the screen's aspect |
| Windowed | the size picked | the window | 3/4 of the screen (default), or a size smaller than the screen both ways |
| Mac | as before: borderless at the screen's size or a 3/4 window | the window | none |

The list: the display's modes (`RHIGetAvailableResolutions`, asked once a run) and, but for exclusive, the common
heights 720 .. 2880 at the screen's aspect (a driver that lists no modes still gets choices); within 2% of the
screen's aspect, at least 720 tall, one per height. A stored size the screen no longer offers (another monitor)
counts as Native / 3/4. Changing the mode keeps the size when the new mode offers it. In exclusive fullscreen the
desktop reads as the mode the game switched to, so the screen's own size is then the biggest display mode.

**Why borderless at a lower resolution.** TSR and everything after it (bloom, tonemapping, the UI composite) run at
TSR's output size, not at the render resolution: a weak GPU in a 4K borderless window pays for a 3840x2160 output
whatever the render share. Picking 1920x1080 there makes TSR output 1920x1080 and the engine's secondary upscale
(cheap) takes it to the window; the HUD and menus stay sharp at the window's size. Exclusive fullscreen at 1080p does
the same through the display's scaler, with the usual alt-tab cost.

**Auto resolution goes by TSR's output.** The sqrt(1080 / height) rule and TSR's history use the output's height
(`OutputSize`: the viewport x the secondary fraction), so a 4K screen at a 1080p borderless output gets 1080p's
shares (Low 50%: 960x540), not 4K's (Low 40% of 4K: 1536x864); in exclusive fullscreen the viewport is the mode
itself. The page's "rendering .. for .." line shows both sizes.

**First start on a PC.** Nothing stored: the engine's default, borderless at the screen's size
(`UGameUserSettings::GetDefaultWindowMode`; not seen on a PC). Auto picks the level; Auto resolution then follows the
screen's height: a 4K desktop at Low renders 40% (1536x864) and at Medium 50% (1920x1080), TSR upscaling to 4K;
1440p at Low 43%, Medium 50%. That keeps the render cost down but not TSR's 4K output: a weak GPU on a desktop above
1440p is better off at Borderless 1920x1080 (or 2560x1440), which the player picks on the page; the game does not
pick it on its own.

**High-DPI screens (Windows).** The game sets nothing: the engine's default makes a Windows game process DPI aware,
so a 4K laptop at 150% scaling reports its 3840x2160 pixels (`UGameUserSettings::GetDesktopResolution`, physical),
borderless is 3840x2160, the 3/4 window 2880x1620 pixels (three quarters of the screen, as on a Mac), and Auto goes
by 2160. If the process were not DPI aware (an engine change, `-nohighdpi`), Windows would report 2560x1440 and
stretch the window: every size the game uses comes from the same report, so the window still covers 3/4 of the
screen and Auto goes by 1440, only blurrier. `bAllowHighDPIInGameMode` (UserInterfaceSettings) and `r.HiDPI` are not
set by the project. The start log says which it is: `Graphics: borderless window 3840x2160 on a 3840x2160 screen, DPI
scale 1.50` (`lyud.Gfx` prints `window .. screen .. dpi .. output ..` too). Not verified on a PC.

## Render resolution and TSR's history

Auto renders at the level's share of a 1080p window and, in taller windows, at that share x sqrt(1080 / height)
(`lyud.Gfx.AutoResolution.RefHeight`): the pixels drawn grow with the window's height, not with its area. At least
40% at Low, 50% above it; Cinematic always 100%. TSR upscales to the window (to the screen resolution picked for
a borderless window, whose height is then the one the rule uses: see above).

| window | Low | Medium | High | Epic | Epic, TSR history |
|---|---|---|---|---|---|
| 1280x720, 1920x1080 | 50% | 58% | 67% | 75% (1440x810) | 200% |
| 2560x1440 | 43% | 50% | 58% | 65% (1664x936) | 173% |
| 3024x1964 (fullscreen Retina) | 40% | 50% | 50% | 56% (1693x1100) | 148% |
| 3840x2160 | 40% | 50% | 50% | 53% (2035x1145) | 141% |

TSR keeps its history at the window's size x `r.TSR.History.ScreenPercentage`: the engine's Epic and Cinematic
200% is four times the window's pixels, a 6048x3928 history on a fullscreen Retina Mac. Windows taller than 1080 get
the level's value x sqrt(1080 / height), at least 100% (`lyud.Gfx.AutoTSRHistory 0`: the level's own). The game sets
it only while it wants less than the level's and gives it back to the scalability after.

## What runs where

- **The game** (a window someone watches): all of the above. The levels (stored, `-LyudSafe`'s or Auto's pick)
  apply at engine init (`FCoreDelegates::OnPostEngineInit`, `LyudGraphics::ApplyBeforeFirstFrame`), before
  `GEngine->Start()` loads the first map, so the first frame already renders at them; the window, resolution and frame
  cap follow when the first world begins (`ApplySaved`). `UGameUserSettings` is saved with the same levels there too
  (also when Auto picks), so the next start's `FEngineLoop::PreInit` begins at them. The log says
  `Graphics: the player's levels applied before the first map (the engine had started at ..)` when they differed.
- **The editor's Play**: the settings stored in the editor's `GameUserSettings.ini` apply (set them on the page in
  Play); without stored levels Play keeps the editor's levels (the page shows them, not Auto, and a frame limit or a
  resolution set there is stored without making them the player's), and still gets Auto resolution and the 60 fps
  limit. When Play
  stops the editor gets its levels and VSync back, and the resolution, TSR history and frame cap go back to the
  editor's own values with their own priorities (`IConsoleVariable::Unset`). The same goes for motion blur and the
  display gamma (brightness).
- **Offscreen and unattended runs** (`-RenderOffscreen`, `-unattended`, a fixed time step, commandlets): at the first
  world's start they go to the default levels (the device profile's, Epic where it sets none) and drop a frame limit
  the engine took from `GameUserSettings.ini`. The engine applies that file's `[ScalabilityGroups]` and frame limit
  before any game code (`FEngineLoop::PreInit`, `UGameEngine::Init`) and every `-game` run saves its levels back there
  when it exits (`UGameEngine::PreExit`), so without this an offscreen test would render at the level of the last run
  of the checkout that changed it, windowed or a test's own `scalability 1`. `-ExecCmds` run at the first tick, after
  this, so a test's own levels still apply. `-LyudLevel=<0..4>` on such a run's command line starts it at that level
  at every group instead, applied already at engine init like a player's levels, so no frame is drawn at Epic
  (`tools/bench_mem.sh` passes it, docs/benchmark.md). Not the page's stored levels either (they share the checkout's
  `GameUserSettings.ini` with Play);
  `r.ScreenPercentage=75` of `DefaultEngine.ini`, their own `t.MaxFPS` and vsync. `lyud.Gfx.*` commands still change
  the run's levels, and `GameUserSettings.ini` is not written.
- **The benchmark** (`-LyudBench`): its own presets, Auto resolution by them like a player whatever the player
  stored (offscreen draws 1280x720: 50 / 58 / 67 / 75%), no frame cap; a pass's `r.ScreenPercentage` or
  `r.TSR.History.ScreenPercentage` from the console wins, and after the pass `Unset` of the console's priority gives
  them back to the game's code (the engine keeps every priority's latest value, also one it refused).

## The engine's ways (UE 5.8, Mac)

- **Priorities.** A console variable takes a value only from a source at least as strong as the one that set it:
  constructor < scalability < game setting < project settings < `[SystemSettings]` of an ini < device profile < ... <
  code < console. `r.ScreenPercentage=75` in `DefaultEngine.ini` beats every scalability level, so **the benchmarks from
  cdeeade0 (2026-10-31) until this page ran every preset at 75%**. The game sets the resolution, the history and the
  frame cap by code, so `scalability N` from the console logs one "ignored as it is lower priority" warning for the
  resolution per change (the page gives its values back while it applies the levels: no warning).
- **View distance and instanced meshes.** The engine multiplies the instances' cull and wind distances by
  `r.ViewDistanceScale` only when a component is sent to the renderer; a change of the scale alone resends nothing.
  Two frames after the scale changes the game resends every instanced mesh of the world once, a budget a frame
  (`lyud.Gfx.RefreshInstances`, `.PerFrame`), else a View distance change would only show after a restart.
- **Instance LODs.** Plain instanced meshes pick their LOD per instance on the GPU, by `r.StaticMeshLODDistanceScale`;
  `foliage.LODDistanceScale` only reaches hierarchical ones (they add a CPU walk per view), which only the herb
  patches, the forest floor, the vines' leaves and the railway's sleepers and masts use (every other instanced mesh
  of the game is a plain one). Shadows of non-Nanite meshes take the camera's LOD; `r.Shadow.LODDistanceFactor` is the only lever.
- **The sky light.** `r.SkyLight.RealTimeReflectionCapture` is read when the sky light's render state is made
  (`USkyLightComponent::IsRealTimeCaptureEnabled`; its help text says it cannot change at runtime): the game sets it on
  at every level, so a level change never moves it.
- **Play in the editor.** A positive `r.ScreenPercentage` wins over the editor viewports' own Play resolution
  (`r.Editor.Viewport.OverridePIEScreenPercentage`, LegacyScreenPercentageDriver.cpp).
- **Lumen's memory after a drop to a level without it.** Once a view has rendered with Lumen, going to GI and
  Reflections levels that turn it off (Low at least) does not release the view state's Lumen targets
  (~80 MB on the Mac: radiance cache, screen probe gather, reflections) until the game restarts. The engine's test
  is wrong: `IndirectLightRendering.cpp` ~1266 (UE 5.8) has `bLumen = DiffuseIndirectMethod == Lumen ||
  ReflectionsMethod != Lumen`, the second test should be `==`; and `r.ResetViewState` does not free them
  (`FSceneViewState::ReleaseRHI` skips Lumen's state). The game therefore applies the player's levels before the first
  frame (see What runs where); a drop on the page from Epic to Low mid-game holds the ~80 MB until the next start (the
  page does not say so). The benchmark warms up at Epic, so its Low and Medium memory figures include them.
- No MetalFX upscaler and no async compute on Metal in 5.8; hardware ray tracing is compiled in but off
  (`r.RayTracing=0`). TSR is the upscaler.

## Texture streaming and memory

Mac memreports (2026-12-04, Epic, 36 GB M-series) from minute 1 to minute 19 of play: Texture2D 454 -> 655 MB, of it
the streamer's cached mips 236 -> 447 MB and `TEXTUREGROUP_Character` 211 -> 355 MB; the Metal buffer heap 6.7 ->
10.3 GB virtual with ~5 GB of it unused and never given back (~1.7 GB of slack already right after an Epic start).

- **Cached mips** are mips no view wants any more. The streamer keeps them while the pool has room and drops them
  first when wanted mips need it, so the pool size (`r.Streaming.PoolSize`, scalability-flagged, set per Texture level
  in `DefaultScalability.ini`) is the cap on them. The engine's pools left 400-800 MB of room to fill; the game's
  (table above) leave the ~210 MB the rest needed more than twice over. Too small shows as blurry textures and
  "TEXTURE STREAMING POOL OVER BUDGET" in `stat streaming`.
- `r.Streaming.PoolSizeForMeshes` stays -1 (mesh LOD streaming shares the texture pool) and
  `r.Streaming.LimitPoolSizeToVRAM` stays 0: on Apple silicon the GPU's memory is the unified memory, so the limit
  would change nothing there, and the pools fit a 2 GB discrete card elsewhere.
- `r.Streaming.DropMips 1` (a debug switch: drop cached mips even when the pool has room) shows from the console how
  much of the pool cached mips hold and whether anything goes blurry without them; not set in any ini.
- The Metal heap's slack is not the texture pool's: it is the Metal RHI's own buffer/heap allocator, which keeps freed
  memory for reuse. No setting for it is committed: none of the candidate names below could be confirmed for UE 5.8.

To try on the Mac (memory, not committed):

- `stat streaming` and `memreport -full` at each Texture level at minute 1 and minute 19: the cached mips must stop
  at the new pools, and `stat streaming` must not report the pool over budget at Epic or High.
- `DumpCVars rhi.Metal` and `DumpCVars mtl` in the console (or a search of `Engine/Source/Runtime/Apple/MetalRHI` for
  `TAutoConsoleVariable` / `FAutoConsoleVariableRef`): list the Metal RHI's real knobs of 5.8 for its buffer pool and
  heaps (names on the lines of a heap/buffer pool size, a purge or a "release unused" switch) before any goes in an ini.
  Each candidate goes in `[SystemSettings]` of `Config/Mac/MacEngine.ini` only after a memreport shows the heap's
  unused part shrinking without hitches.
- `TEXTUREGROUP_Character` growing 211 -> 355 MB: the townsfolk's pools only grow (see above), so the people's textures
  stay resident with their parked bodies; a `LODGroup`/max size for the characters' textures, or a cap on parked
  bodies, may do more than the pool.

## Old and weak hardware

Only Macs have run the game; this is what keeps other machines starting (DefaultEngine.ini, `LyudGraphics.cpp`).

| platform | shaders cooked | a GPU without the first |
|---|---|---|
| Windows | DX12 SM6 and SM5; D3D11 SM5 | DX12 runs SM5 on a GPU without SM6 (SM5 is cooked for D3D12 too since 2026-12-05: players of other UE5 games with DX12 GPUs that lack SM6, such as some Intel UHD, got "SM6 shader format not supported" and no fallback when only SM6 was cooked for DX12; not verified on a PC; `-dx11` on the command line always works); SM5 runs without Nanite and virtual shadow maps where the driver lacks 64-bit atomics: the meshes' fallbacks and ordinary shadow maps |
| Linux | Vulkan SM6, Vulkan SM5 | Vulkan SM5 (`-sm5` forces it). Until 2026-12-04 SM6 only: no shaders for an older GPU or Mesa, no start |
| Mac | Metal SM6 | none: a Mac whose GPU lacks Metal SM6 (older Intel Macs) does not start; left so, the game is made for Apple silicon |

Hardware ray tracing is off (`r.RayTracing` is never turned on); Lumen is software (mesh distance fields), and Low
runs without Lumen at all.

**Safe mode**: `-LyudSafe` on the game's command line sets Low at every group with Auto resolution and stores it as
the player's preset, so a machine that crashes or crawls at what Auto picked (or what came over from another machine)
gets in; the next start without the flag stays at Low until the page changes it. The RHI is chosen by the engine
before any game code, so on such a machine add `-dx11` (Windows) or `-sm5` (Linux) next to it.

## Console

| command | what |
|---|---|
| `lyud.Gfx` | prints the settings and what they come to now (resolution, history, view distance, frame cap, detection) |
| `lyud.Gfx.Preset auto` / `0..4` | sets and stores the preset as the page does |
| `lyud.Gfx.Group <group> <0..4>` | one group: `view_distance shadow gi reflection foliage effects post_process texture shading anti_aliasing` |
| `lyud.Gfx.Resolution 0` / `30..100` | Auto or a fixed share |
| `lyud.Gfx.FrameLimit <fps>` | 0 is none |
| `lyud.Gfx.Window borderless` / `windowed` / `fullscreen` | the window as the page sets it (`fullscreen` is exclusive, Windows only); without an argument lists the modes and the resolutions offered now |
| `lyud.Gfx.WindowSize desktop` / `WxH` | the screen resolution (Windows, Linux); only a size `lyud.Gfx.Window` lists takes |
| `lyud.Gfx.MotionBlur 0` / `1` | motion blur off or on |
| `lyud.Gfx.Brightness -4..4` | brightness (display gamma 2.2 + 0.1 a step) |
| `lyud.Gfx.Fov 0` / `60..120` | the hero's field of view; 0 is the hero's own (90) |
| `lyud.Gfx.MenuFps`, `lyud.Gfx.BackgroundFps` | the power-saving caps (30, 10) |
| `lyud.Gfx.Governor` | the power-saving caps: 1 on, 0 off, -1 (default) only in a window someone watches (off with `-RenderOffscreen`, `-unattended`, `-LyudBench`) |
| `lyud.Gfx.AutoResolution.RefHeight` (1080), `lyud.Gfx.AutoTSRHistory` (1), `lyud.Gfx.RefreshInstances` (1), `.PerFrame` (20000) | see above |
| `lyud.Gfx.DistanceFieldAtlasDepth` | a level knob (Global illumination: 16 at Low, 0 the engine's), set by code into `r.DistanceFields.BrickAtlasMaxSizeZ` |

`scalability N` and `sg.<Group>Quality N` work as in any Unreal game; the page shows its stored settings, which
the console does not change. The game's knobs in the levels: `lyud.Birds.Bodies`, `lyud.Birds.DrawDistance`,
`lyud.People.DrawDistance`, `lyud.People.TownBodies`, `lyud.People.TownDrawDistance`, `lyud.Animals.Bodies`,
`lyud.Animals.DrawDistance`, `lyud.Sky.CloudSamples`, `lyud.Sea.Quality`, `lyud.SeaLife.Density`,
`lyud.SeaLife.Motes`, `lyud.Underwater.Shafts`, `lyud.GrassDensity`, `lyud.ForestFloor.Density`, `lyud.ForestFloor.Shadows`,
`lyud.Plants.ShapeBudgetMs`, `lyud.Plants.FarBakeFirstLod`, `lyud.Plants.BakeWorkers`, `lyud.Forest.MaxLive`,
`lyud.Forest.WindDistance`, `lyud.Forest.DistanceScale`, `lyud.Forest.Shadows`, `lyud.Forest.ShadowDistance`, `lyud.Forest.Variants`,
`lyud.Forest.BakeFirstLod`,
`lyud.Gfx.DistanceFieldAtlasDepth`, `lyud.Academ.LampShadowCm`, `lyud.Anim.RateScale`, `lyud.People.EyeDistance`, `lyud.People.ShadowDistance`, `lyud.Rain.RoofRefresh`,
`lyud.Winter.TraceMs`, `lyud.Topi.Motes`, `lyud.Winter.Flakes`, `lyud.CityWindows.Pools` (all 37, the same list as the table above). Not in the levels: `lyud.Winter.ReleaseSeconds`
(600; the winter's grids let go out of season, 0 keeps them) and the start queue's `lyud.Startup.Defer`, `.BudgetMs`,
`.MenuBudgetMs`, `.NearM` ([startup.md](startup.md), Finding 2).

## Measuring

- `tools/bench.sh 0,1,2,3`: the route at each level as the page sets it. The JSON's `screen_percentage` is what was
  drawn and `tsr_history_percentage` is TSR's history.
- `tools/bench_gfx.sh [variant ...]`: one level (`PRESET=`, Epic by default) with each setting changed in turn, in one
  process, twice, against `base`: `tsr100` `tsr150` `sp67` `sp100` `wind0` `wind60` `wind250` `fdist70`
  `noforestshadow` `fshadow0` `fshadow120` `nolive` `vsmbias10` `vsmbias05` `smrt4` `shadowlod2` `lodscale125` `vdist08` `clouds075`
  `clouds05` `grass085` `floor075` `sea1` `birds8` `shafts0`. See [benchmark.md](benchmark.md).
- `-LyudBenchShots` in `EXTRA=` takes a screenshot per segment: compare the levels' looks.
- `unreal/scripts/test_graphics.py`: the page in Russian, English and Japanese and the `lyud.Gfx.*` commands in an
  offscreen game, a screenshot of the page at each step (`lyud.Menu graphics` opens it) and a `GFXTEST` line per command;
  motion blur, brightness and FOV set, clamped and put back, with `GFXTEST check` lines.
- `tools/bench_mem.sh [levels]`: memory (footprint, texture pool, Lumen / VSM / distance-field resources) and frame
  times per level at one spot. See [benchmark.md](benchmark.md), "Memory per level".
- `unreal/scripts/check_low_firstframe.sh [worktree] [--from-epic]` (on the Mac, in a real 1280x720 window for ~30 s):
  that a Low stored by the page applies before the first frame (`ApplyBeforeFirstFrame` at `OnPostEngineInit`). It
  backs up `Saved/Config/MacEditor/GameUserSettings.ini`, writes `[Lyudmilovsk.Graphics] Levels=0,...` with
  `Auto=False` and `[ScalabilityGroups] sg.*=0` (`--from-epic`: `sg.*=3`, so the engine starts at Epic and the log must
  say "the player's levels applied before the first map"), runs the game through the queue and the watchdog without
  `-RenderOffscreen`/`-unattended` (an offscreen run is not `Interactive()` and skips the stored levels), and after 20 s
  (`WAIT=`) logs `r.DumpRenderTargetPoolMemory` and `lyud.Gfx` (`unreal/scripts/low_firstframe_probe.py`) and quits.
  PASS: applied (or already matched) and no `Lumen.` target in the pool; prints the pool's total. The ini is put back
  in any case.

## Open (2026-12-05)

Measured so far on this branch: `bench_mem` at Low and Epic (above). Owed, on the Mac unless named:

- **Screenshots of each level** (`-LyudBenchShots`): Low's 200 m forests and the forest edge (no gap between tiles),
  the forest shadows' line from the club's upland at dusk, the town's benches from the edge of the town, far faces
  without eyeballs.
- **`stat gpu` at Low and Medium**: ShadowDepths with `lyud.Forest.ShadowDistance` and `lyud.People.ShadowDistance` at
  0 and back; a night in the Academgorodok, the lights' pass before and after `lyud.Academ.LampShadowCm 0`; the sky
  light from a noon start through dusk (it must darken; "CaptureConvolveSkyEnvMap" is the capture's cost). With them
  `stat initviews`, `stat scenerendering`, `stat game` / `stat anim` / `stat collision` as the items above say.
- The four levels on the route at 1080p and at the Retina size, against the 2026-10-31 numbers (those ran at 75% at
  every level); `bench_gfx.sh` at Epic (the TSR history, the wind distance, the VSM bias, the clouds, the grass), then
  tune Epic and High by it; Medium in `bench_mem`.
- `unreal/scripts/test_graphics.py`: the page and the `lyud.Gfx.*` commands in an offscreen game.
- **Startup time**: the log lines and the A/B listed in [startup.md](startup.md) ("What to measure"), a cold and a
  warm start.
- **A PC with a GPU without SM6** (an Intel UHD 6xx/7xx laptop): DX12 must start at SM5; also the Window and screen
  resolution checks ([platforms.md](platforms.md), Untested).
- **A phone**: anything at all; the phone levels are guesses ([platforms.md](platforms.md)).

For Dima to decide ([platforms.md](platforms.md)): the bundle and package id (`com.takimunk.lyudmilovsk` is a
placeholder), the minimum iOS version and Android min / target SDK (the engine's defaults now), and whether phones are
a target at all.
