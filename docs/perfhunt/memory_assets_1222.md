# Memory held by assets (2026-12-22, static review)

Branch `perf-1222-mem-assets` from `perf-1222-r5b` (610621e07). The question: settled memory on the Mac (M5 Max, Metal,
`tools/bench_mem.sh`) is 22.1 GB at Epic and 15.7 GB at Low, against 20.3 / 14.8 GB on 2026-12-05. Which assets hold
memory they do not need, and what was added since 12-05? This was done in a Linux container with no engine and no LFS
content. Sizes come from the LFS pointers' `size` lines (the editor `.uasset`, so source art and editor data, not the
cooked size), from the generator scripts (pixel sizes) and from the import scripts (texture and sound settings). None of
it was measured.

`bench/results` has no `mem/` run (no `bench_mem.sh` output was ever committed), so there is no per-category 12-05 vs
now comparison. That needs the Mac (commands at the end).

## Summary

The assets are not where the extra 1.8 GB (Epic) / 0.9 GB (Low) went. Content grew by 55 MB of `.uasset` since 12-05,
nearly all of it sounds, human clips and icons, which load on demand. The large asset pools are already bounded:

- Streamed textures stay inside `r.Streaming.PoolSize` (300 MB at Low, 700 MB at Epic).
- Music and long sounds are `LOAD_ON_DEMAND`, and the stream cache is 64 MB.
- Voice lines are prefetched and released one by one.
- Code-built meshes do not keep their mesh description or a CPU copy.
- The code's render targets are released when their screen closes.

This branch fixes the only unbounded item worth changing: inventory icons that stay uncompressed in memory. The fix
needs a reimport on the Mac. The rest is listed with estimates.

## What was added since 2026-12-05 (LFS pointer sizes, `.uasset`)

`git log --since=2026-12-05 --diff-filter=A -- unreal/Lyudmilovsk/Content`: 240 files, 54.4 MB. All of Content went from
4300.1 MB (9095 files, at 104d96715) to 4355.5 MB (9335 files).

| Folder | Added | Files | Loaded how |
|---|---|---|---|
| Characters/Humans | +23.2 MB (24.5 MB added, some replaced) | 56 | 45 more human clips (27 -> 72, 11.9 -> 34.3 MB), all held once a body is made (`FolderReady(".../Humans/Anims")`, heap_1222.md) |
| Audio/Funfair | +9.6 MB | 19 | the fair's loops (organ 3.4 MB, crowd 1.6 + 1.4 MB), on demand |
| Audio/Ship | +4.1 MB | 11 | on demand |
| Audio/City | +4.0 MB | 28 | on demand |
| Inventory/Localized | +3.8 MB | 43 | icons (and sketches) of the new items: see item 1 |
| Audio/Festival | +3.7 MB | 12 | on demand |
| Audio/Winter, North, Diary, Rounds | +4.5 MB | 53 | on demand |
| Localization, PeopleData, City json | +1.8 MB | 15 | string tables and data (heap_1222.md) |

Every other folder is unchanged: Birds 1411 MB, Voice 525 MB, Transport 219 MB, Europa 161 MB, Animals 146 MB,
Academgorodok 100 MB. `Content/Scene01` (terrain, sky, the level) is not in git: `build_scene01.sh` builds it on the
Mac, so it cannot be compared here.

No two `.uasset` blobs share an LFS oid, so there are no byte-identical duplicates.

## Items, ranked by memory saved

| # | Item | Est. MB saved (Epic / Low) | Confidence | State |
|---|---|---|---|---|
| 1 | Inventory icons: 272 `T_Icon_*`, 512 px, uncompressed BGRA8, no mips, never streamed, kept by `ULyudInventoryUI::Icons` for the session | 0.83 MB per icon shown: ~35-100 / same (40-120 icons in a session), up to 226 if all are shown | medium (how many are shown is not known) | script changed on this branch; **Mac reimport** |
| 2 | Editor-only data counted by the measurement (`bench_mem.sh` runs `UnrealEditor -game`): skeletal meshes' `ImportedModel` (64 human SK, 469 MB of `.uasset`; 72 bird SK, 641 MB) and AnimSequences' raw tracks (585 bird clips, 246 MB; 72 human clips, 34 MB) | not a saving in a packaged game; could be several hundred MB of the editor's figure | low-medium | left; measure (below) |
| 3 | `T_EuropaRelief` (`import_sky.py`): 4096 x 2048, uncompressed (VectorDisplacementmap), with mips, NeverStream, always in the sky | ~45 total; BC5 normals + BC4 height would save ~34 | high on size | left: the shader's shadow march reads the height, so this is a look change |
| 4 | Plant textures made in code (`PlantMeshes::MakeTexture`): the CPU copy of every mip stays after upload (the code says so) | about the GPU size of the shared bark, leaf, blossom and fruit textures: tens of MB | medium | left: `BULKDATA_SingleUse` breaks any later `UpdateResource`, and level changes can trigger one. Plants are owned elsewhere |
| 5 | Vines (`ProceduralVine::EnsureMeshes`): each of the 10 vines paints its own 256 x 512 bark albedo and normal with mips (BGRA8, plus the CPU copy) | ~28 | high | left: the bark depends on each vine's seed, so sharing it is a look change |
| 6 | Telescope eyepiece mask `T_LyudEyepieceMask`: 1024 x 1024 BGRA8 plus its CPU copy, kept after the first use | ~8 | high | left (small) |
| 7 | `T_Binoculars`: 1920 x 1080, TC_EditorIcon (BGRA8), no mips | ~8 (BC4 alpha mask: ~6 saved) | high | left (small) |
| 8 | `T_WorldMap`: ~2080 x 4080, DXT1, no mips | ~4 | high | left |
| 9 | Distance fields: `r.GenerateMeshDistanceFields=True` for every static mesh, small props included | unknown; the atlas is capped by `lyud.Gfx.DistanceFieldAtlasDepth` | low | left: Lumen software tracing uses them, so removing them is a look change. List them on the Mac |
| 10 | Nanite fallback at 100% triangles (`import_city.py`, `import_academgorodok.py`, `import_restaurant.py`, `import_scene01.py`): classic buffers at full resolution beside the Nanite data | unknown; up to the size of the classic buffers of the city and Academ meshes | low | left: the scripts say collision is built from the fallback |
| - | Sounds | ~0 | high | nothing to do: music is `LOAD_ON_DEMAND` (`import_audio.py`), the largest SFX is 3.8 MB, voice is `Ready`/`Release` per line, the stream cache is 64 MB |
| - | `bAllowCpuAccess` in code-built meshes | 0 | high | already checked (graphics.md, memory round 2); every `BuildFromMeshDescriptions` passes `bCommitMeshDescription = false` |
| - | Runtime render targets (photo, diary pages, winter, widget components) | 0 | high | already released: `PagePrints` and `Pictures` reset on close; winter after `lyud.Winter.ReleaseSeconds` |
| - | Hard references from class defaults | 0.4 | high | only 16 `FObjectFinder`s, all materials, an MPC and a render target |

### 1. Inventory icons (changed on this branch, reimport on the Mac)

`import_hall_assets.py` imported every `icon_<id>.jpg` as `TC_EDITOR_ICON` (uncompressed B8G8R8A8), `TMGS_NO_MIPMAPS`,
`NeverStream`, `TEXTUREGROUP_UI`.

- The pictures are 512 x 512 opaque JPEGs (`tools/icons_from_sheets.py`, `SIZE = 512`; all 272 pointers are under
  100 KB, which fits 512 px at q90). Each is 1 MB in memory.
- `ULyudInventoryUI::IconBrush` loads an icon the first time it is drawn, and the `Icons` map (UPROPERTY) keeps it until
  the world ends. The fish book prefetches all 28 fish icons (in the current language and in ru) once the book is in the
  pocket.
- They are drawn at 46 px (restaurant menu), 72 px (hotbar), 64-190 px (diary sketches fall back to the icon) and on the
  labels of held goods. Without mips, every small draw skips texels.

The change: `TC_DEFAULT` (BC1, since the JPEGs have no alpha) with `TMGS_SIMPLE_AVERAGE` mips, still UI and never
streamed. That is 0.17 MB an icon, a sixth. The small draws now read a mip that fits them. `import_corvid_items.py`
imports the `T_Icon_find_*` icons too, and it gets the same settings. `ICONS=all` is new: it reimports every icon and
skips the labels and the bottle materials.

On the Mac, with the editor closed:

```
git lfs pull --include="textures/localized/*/icon_*.jpg"
ICONS=all "$UE/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor-Cmd" unreal/Lyudmilovsk/Lyudmilovsk.uproject \
    -run=pythonscript -script=unreal/scripts/import_hall_assets.py
```

This reimports `/Game/Inventory/Localized/{ru,en,ja}/T_Icon_*`: 236 ru, 18 en and 18 ja assets. ru has 262 icon JPEGs
against 236 assets, so 26 new items' icons come in with the same run. `T_Sketch_*` is not touched: those are 256 px
pencil lines with alpha, kept exact. Commit the changed `.uasset`s.

Check that the hotbar, the diary's 190 px item page, the fish book and a held goods label look the same or smoother.
Text on an icon (the localized ones carry words) should still read at 72 px. If BC1 blocks show on the 190 px page, use
`TC_BC7` in both scripts instead: 0.33 MB an icon, still a third.

### 2. What the Mac measurement counts

`bench_mem.sh` runs the editor binary with `-game` on uncooked content. A packaged game does not have the editor-only
data that the editor loads with each package:

- the skeletal meshes' `FSkeletalMeshModel` (every LOD's soft-skin vertices with full weights);
- the animations' raw data model;
- the textures' and meshes' source bulk data, which is loaded lazily and so is usually not resident.

The people (55-70k triangles each, four LODs, `lod_people.py`) and the birds' 585 clips per loaded species folder are
where this weighs most. It does not explain the change since 12-05 (the human clips are +22 MB of `.uasset`). But part
of the absolute 22.1 GB is editor data. One packaged (`-cook`) run of the same spot would separate the two.

## Mac commands that confirm

At the settled point of a `tools/bench_mem.sh 0,3` run (each level, after `SETTLE`), or by hand in the console:

- `memreport -full`: compare these sections against a 12-05 run (check out 104d96715 and run `bench_mem.sh` the same
  way). `tools/mem_report.py` already reads ListTextures, the RHI dumps and the RT pool:
  - `ListTextures` (all textures, sorted by size, with their streaming state);
  - `obj list -resourcesizesort` (per class);
  - `rhi.DumpResourceMemory`;
  - `r.RenderTargetPool` (via `DumpRenderTargetPoolMemory`);
  - `ListSounds`.
- `ListTextures nonstreaming` (or the full list filtered by `Streaming: NO`): the resident set outside the pool. Before
  the reimport, every `T_Icon_*` shown appears as `B8G8R8A8 512x512 1024 KB`; after it, as `DXT1`, ~171 KB. Any other
  large NO row there (NPOT generated pictures cannot stream and have no mips) is the next candidate.
- `obj list class=Texture2D -resourcesizesort`: counts the transient ones (`T_CityLights_*`, plant textures,
  `T_LyudEyepieceMask`, photo prints).
- `obj list class=SkeletalMesh` and `obj list class=AnimSequence`: NumKB (everything serialized, editor data included)
  against ResExcKB (render data). The difference is item 2. Also check that `SKM_Manny` / `SKM_Quinn` (the template's
  mannequins, 4k textures) are not loaded.
- `obj list class=SoundWave` plus `au.streamcache.DisplaySummary 1` (check the name with `help au.streamcache`, it
  differs between versions) or `stat audio`: sounds should be a few MB plus the 64 MB cache.
- `r.DistanceFields.LogAtlasStats 1`: the distance-field atlas and the meshes in it (item 9).

## Files changed

- `unreal/scripts/import_hall_assets.py`: the icons are BC1 with mips; `ICONS=all` reimports only the icons.
- `unreal/scripts/import_corvid_items.py`: the find icons get the same settings.
- `docs/perfhunt/memory_assets_1222.md`: this file. `docs/perfhunt/README.md` links it.

No C++ and no `.ini` were changed.
