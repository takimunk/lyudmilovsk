# Look round 10 (2026-12-23 night): railway halts weathered, harbour second pass — one Mac session

Branch `look/combined10-1222` (on `look/combined9-1222`, PR #291, which now also carries the street kit). Not compiled.

## Ordered steps
1. Build the editor and game (C++: `Railway/LyudRailTrack.cpp` BuildHalt vertex paint, `Railway/RailMaterials.*`,
   `Railway/LyudTrainPassenger.cpp` ticket box, `Transport/LyudMeshKit.*` optional VertexPaint, `City/LyudPublicSpaces.cpp`
   fake pools reach + street kit colliders).
2. `/Applications/Blender.app/Contents/MacOS/Blender -b -P blender/railway/rail_kit.py`.
3. `sh unreal/scripts/import_railway.sh` (runs TR_KIT=surface, then the new make_railway_materials.py: look for
   "RAILWAY materials: M_RL_Weather, M_RL_WeatherTex built", then the kit import).
4. `blender -b -P blender/city/build_city.py -- hyperboloid_tower`, then `TYPES=hyperboloid_tower unreal/scripts/import_city.sh`
   (editor closed).
5. No level rebuild (halts built at play; harbour placed by import_city).
6. Bench vs batch 9 at Epic and Low (lane, harbour, a halt with a train) + memory.

## Shots
1. `Dev.Tp yellow_arrow_halt` (06:56): nameboard, handrail droppings, chipped green shades, the waiting lane, piles at
   the waterline over the railing; the train arrives ~07:01.
2. `Dev.Tp city.p_pier` by day: deck joints, drains, hazard paint at ladders, bollards, fender piles, head's north corner
   (crates, net heap, drum, puddle), the net on the north rail, lighthouse base (no flicker at its foot); low tide piles.
3. Same at dusk: lantern feet.

## Watch for
- Halts: if the weathering is faint, the vertex colours may have come in linear, not sRGB (RailMaterials comments).
- Harbour stains on the textured deck may read too pale/dark; the 12 mm apron step underfoot.
