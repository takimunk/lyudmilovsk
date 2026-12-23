# The harbour on the pier

The pier (`tools/city_mesh.py pier()`: a 12 m concrete deck from the seawall's top out 165 m on pairs of piles every
7 m, a 26 m square head for the lighthouse) is furnished by the public spaces (`tools/public_spaces.py`: railings,
benches, the lamps' lights) and, as a working harbour, by the lighthouse building: `blender/city/buildings/_harbour.py`,
called from `hyperboloid_tower.py build()`, so it is in `SM_hyperboloid_tower` (collides) and `_Detail` (Nanite, no
collision) with the town kit's CT_* slots. No new textures, materials, lights, actors or ticks.

| What | Where | Mesh |
|---|---|---|
| Timber fender piles (CT_Door, every 3.5 m) and a rubbing strake (wale) | both deck sides, the head's north, south and landward faces; not its seaward edge (the motor ship's landing stage, `_shipkit.pier_landing`) | detail |
| Iron mooring rings on the wale | every ~10 m | detail |
| Waterline weathering | every concrete pile and fender pile: black lichen at the high water of springs (CT_Rubber, a ragged top), green algae (CT_Shrub), weed lower (CT_Baize), a pale barnacle line on the concrete | detail |
| Steel ladders to the bed, grab hoops over the railing | `harbour_layout.LADDERS`: south 22 (the hired rowing boat's landing, `Fishing/fishing.json`), north 60, south 118, north 132 | detail |
| At each ladder: a cast bollard (+1.5 m), a cleat (-0.9), a life-buoy stand (-2.2), a rope coil, two tyre fenders on ropes | inside the railing, u = +-(5.0..5.6) | bollard and stand: detail + a hidden low collider in the shell |
| Harbour lamp standards (fluted cast post, glazed lantern, CT_OpalOut: dim by day) | `harbour_layout.lamp_points()`: the same points as the public spaces' pier lights (`L.lamp(..., standard=False)`: the light stays in the pool, no kit lamp) | detail + collider |
| Boats out of the water (the tide falls 4.5 m: a static boat afloat would hang in the air at low water) | a rowing boat in two davits on the head's north side; one upturned on trestles (north, d 47); a small fishing boat (navy, cream wheelhouse) on a cradle for painting (south, d 89) | davits, upturned and cradle boat: shell (they collide); the hoisted boat: detail |
| The fishermen's corner | head, north-seaward rim (fish boxes with hand-holes, slatted crates on a pallet, a lumpy net heap with its float line, a coil, a lobster pot, a green diesel drum by the rail); a smaller stack with a red drum at the south-seaward rim; a net drying over the north rail as a roll and an open lattice of meshes (the sea shows through), floats and leads on its feet | detail |
| The deck's wear (`deck_marks`, round 10) | tarred joints over every bent (7 m); a ragged grime band at the kerb's foot; drain gratings by the kerb every 14 m, sides alternating, each in a damp stain; yellow/black hazard paint on the kerb at each ladder; rust under the bollards; a dark ring and gull droppings under each lantern; a puddle (CT_Glass) where the fish boxes drain; antifouling drips under the cradle boat | detail, flat (2-7 mm over the deck), no collision |
| Wear on the iron and the timber (round 10) | bollards: the waist polished by the lines, rust at the foot and the bolts; fender piles: a galvanised cap, a through-bolt with a washer on the wale and a rust run under it | detail |
| The piles' tide bands (round 10) | lichen, algae, weed each with a ragged top (6 steps a concrete face), each lower band a few mm proud and running up under the next, so every boundary is ragged; a broken barnacle crust under the algae's top; rust streaks bled from the deck down 1-3 faces of each concrete pile | detail |
| The lighthouse base (`hyperboloid_tower.py base_dress`, round 10) | a dark plinth with a cast-stone cap, cast-stone pilasters at the 16 corners, a cornice with a drip under the deck, soft weather runs under it, a steel hood over the door on tie rods; the apron slab 12 mm proud of the head's deck (they z-fought at 0) | detail (the apron: shell) |

Frame: u = metres north of the pier's axis, d = metres out from the seawall's top, z over T0 (the head's deck);
`Pier` in `_harbour.py` maps it to the building frame through the plot's front and yaw (`tools/city/interiors.py
local_to_world` inverted). The layout constants both sides read are in `tools/city/harbour_layout.py`.

Checks: `python3 tools/city/check_harbour.py` (in `run_all_suites.sh`): a harbour standard under every pier light and
no kit lamp left there, the deck's middle 4 m clear, nothing on a seat, standing slot or stroll path (S-PIER-HEAD's
rail slots, S-PIER-SUNRISE, the benches), on a kit bench or bin, nothing solid at the rowing boat's landing, no dev
teleport on a piece. `tools/city/check_bench_seats.py hyperboloid_tower` and `tools/check_stairs.py` stay green.

Previews: `python3 blender/city/preview_harbour.py -- [--samples N] [--res WxH] [--shots overview,...]` (pip's bpy,
Cycles; round 10 added the shots bollard_close, corner_close, pile_close, base_door) builds the tower with a stand-in of the deck, piles, railings, the bed and the sea at a chosen tide.

Mac: `blender -b -P blender/city/build_city.py -- hyperboloid_tower`, then the town import (`unreal/scripts/import_city.py`)
for that type, and `python3 tools/public_spaces.py --strict` with the built terrain (it now writes no kit lamp on the
pier; the committed `public_spaces.json` was patched by hand to match).
