# Look round 9 (2026-12-23 night): streets, cable car, yachts, Europa island + the lamp pools — one Mac session

Branch `look/combined9-1222` (on `look/combined8-1222`, PR #251). Nothing here compiled or seen in Unreal.

## Ordered steps
1. Build the editor through `tools/wait_ubt_queue.sh` (C++: `World/LyudCityWindows.cpp` pools hidden whole,
   `Transport/LyudCableway.cpp` rope mesh, `Transport/LyudStationBuild.cpp` turn wheel, `TransportKit.h` rope colour,
   `Sailing/LyudDinghyBuild.cpp` + `LyudDinghyImpl.h` wake).
2. Cable car: `Blender -b -P blender/transport/pylons.py`, then `Blender -b -P blender/transport/pack.py` (picks up the
   new `SM_TR_Rope`; do NOT rerun optimize.py), then `unreal/scripts/import_transport.sh`.
3. Sailing: `UnrealEditor-Cmd <uproject> -run=pythonscript -script="unreal/scripts/import_sailing.py materials" -unattended`
   (M_Sail_Cloth normal, M_Sail_Hull wet line; meshes unchanged).
4. Europa: `python3 tools/europa/europa_textures.py planet`, then `unreal/scripts/import_europa.sh`; commit
   `textures/europa/T_EU_planet_C.png` (and T_EU_clouds.png if it differs) to LFS.
5. Streets: rebuild the world glb as for round 4 (world_mesh build; `tools/city_mesh.py` changed), then
   `unreal/scripts/import_world.py` (also reruns make_city_materials.world_surfaces), then save Lvl_Scene01.
6. Bench vs batch 8 at Epic night (corridor, door, town) and Low; plus memory. A/B for the pools:
   `SETUP="lyud.CityWindows.Pools 0"` vs 1 on the same build.

## Shots
1. Any W2..W5 lane by day (W3 near map Y 420-520; Y 905 for the grand stair): footway flags, gas main, risers,
   downpipes, window bars, doorsteps, numbered lamp poles.
2. `Transport.Ride aton academ`: pylon heads passing the window (walkways, sheave batteries, ladder cages, rope sheen).
3. `Transport.Goto polar platform`: the spoked turn wheel under its canopy.
4. July 15:00 sun: `lyud.Sail.Season 1`, `lyud.Sail.Fleet 22`, `lyud.Sail.Board luch`: sail shading close-hauled and
   luffing, the wet band at the hull, the V wake at speed; boats ashore unchanged.
5. `lyud.Europa.GoEuropa` with Europa over the horizon: tighter reef edge, turquoise east lagoon, darker SW forest.

## What to watch for
- Street detail costs memory: lane chunks 41k -> 168k triangles (~+6 MB GPU geometry + their complex collision). If
  the memory budget says no, drop the window grilles first (`_wall_pipes`, `if h % 3 == 1` block, ~20k triangles).
- Sail shading inverted? flip the sign of `dfds` in SAIL_NORMAL (make_sailing_materials.py).
- The rope catcher at pylons may touch the cabin hanger on one side; look on the first ride.
- Footway pops in with its chunk at ~220 m.
