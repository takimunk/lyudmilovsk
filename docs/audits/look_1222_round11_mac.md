# Look round 11 (2026-12-23 night): a new player's first hour outdoors + underwater — one Mac session

Branch `look/combined11-1222` (on `look/combined10-1222`, PR #295). Nothing compiled or seen in Unreal.

## Ordered steps
1. Build the editor and game (C++: `City/LyudPublicSpaces.cpp` box `cell`/`flush` keys, `Sea/LyudSeabed.cpp` scatter,
   `Sea/SeaLifeMeshes.cpp` cut rocks + shells, `Sea/FishModel.*` spawn ring).
2. Materials: `UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_sea_materials.py -unattended`, then
   `... -script=unreal/scripts/make_underwater_materials.py -unattended`.
3. Academgorodok square part: `/Applications/Blender.app/Contents/MacOS/Blender -b -P blender/academgorodok/build_academgorodok.py -- --no-render --parts=Square`,
   then `STEPS=parts unreal/scripts/import_academgorodok.sh`.
4. Coast: `python3 tools/south.py --check && python3 tools/south.py`; `python3 tools/town/south_people.py`;
   `python3 tools/south_uses.py` (both rewrite their json with the Mac's terrain: only z should change; commit them);
   `STEPS="place" unreal/scripts/import_south.sh`.
5. `unreal/scripts/build_scene01.sh` (import_world re-spawns the grass bands and the coast's plants), then optionally
   `python3 tools/people_map.py` for the forecourt benches.
6. public_spaces.json was patched in the cloud (only the square/promenade boxes); rerunning `tools/public_spaces.py`
   with the built terrain reproduces it — do so and check `git diff` is empty or z-only.
7. Bench vs batch 10 (Epic + Low, the club door path, the town square, a dive) + memory.

## Shots (20 October 16:00 and a July midday)
1. Out of the club door along the alley: one seamless lawn (no 60 m squares or species seams).
2. Round the station to the brow, then the brow bench (-85.6, 173.8): first open view of the town; bench sits flat?
3. Shoulder crest half way down (junipers, cobbles), `aton_descent`, `brook_bridge`, `south_stele`.
4. `Transport.Ride aton academ` down onto the Academgorodok; `Dev.TpMap -259.1 533.7` forecourt, `Dev.TpMap -253.5 541.5` crossing.
5. Sun Square `Dev.TpAt 7100 91290` and the fountain ring `Dev.TpAt 3200 91290`: granite sun rays, setts disc, no holes.
6. Promenade `Dev.TpAt 9500 57000` looking north: granite bands at the maples.
7. Underwater at high water: `lyud.TideOverride 0`, `Dev.TpMap 300 100`, swim: shells, pebbles, drift weed;
   `Dev.TpMap 573 100` dive 6-11 m round the hatch; stones by a reef with the sun behind; motes out to ~7 m.

## Watch for
- Coast grass: the bands are full to ~22 m off the trails; 15-30 m off them now has less grass than the old squares
  (79 % -> 38 % cover): if it reads as a ribbon, widen SWARD/BAND width in tools/south.py.
- Headland lawn is one species now: not too uniform?
- Mote/alga/jelly material nodes were not compile-checked (ViewToClip, ViewSizeAndInvSize, DirectionalLightDirection).
- Forecourt vs station podium joint; the zebra may look glossy.
- Open: the cable car's sight line through the forest still has stepped 40 m-cell edges (world_map._carve).
