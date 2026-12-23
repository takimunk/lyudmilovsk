# Batch 10 reference branch: review-1222/batch10

Built in the cloud by the review thread, never compiled. It is the ONE branch to land after batches 8 and 9.
Each line below is added when its PRs pass review; the Mac runs the steps at the end, in order.

## What it contains (in merge order)
1. review-1222/trial-night: batch 7b trial + batch 8 (#235 #252 #245 #253 #250 #254 #251-base #256 #226@730ea7a95 #265-#280 #284 #204@f1fb276dc #285) + batch 9 (#258 #281 #282 #283 #262).
2. #286 interactives r10 with the resolved conflicts (review-1222/n3-int-trialmerge; resolutions in its merge commit d4802aa15d) + #292 coin sweep.
3. #251 + #291 + #295 look rounds 8-10 (review-1222/n7-look-trialmerge; hyperboloid_tower export rebuilt with build_city.py).
4. #289 + #293 animals: lids, transitions, generated dogs (review-1222/n5-anim-trialmerge; the two PRs conflict with each other: never merge them separately, use review-1222/n5-anim-bodies-witheyes).
5. Batch 8 extras: #287 (hero seat scan), #288 (no bodies for sanatorium guests), #246 (px_radio not a radio).
6. #296 interiors round 7 + the tail of #256 (wall flats, each owner's look: 392b6e87fd, ba08953a5c) (review-1222/n8-int7-merge; exports rebuilt with build_city.py, interiors.json regenerated; the cloud `--ways` reproduced rooms_ways.json exactly for P-BRIDGEHOUSE, P-T2H2, P-T3H3).
7. #297 look round 11 (review-1222/n9-look11-merge; fixed in the merge: BlockSkins only for blocks that collide, else footsteps report the wrong surface after the first `flush` stone; public_spaces.json = #297's boxes + batch10's bonfire spots).

## Mac steps after the code merge, in order
1. Rooms: `python3 tools/town/town_rooms.py --ways P-SCHOOL` (the .glb shells are not in the cloud; rooms_ways.json was merged by hand), then `python3 tools/town/town_rooms.py`, commit.
2. Look: `unreal/scripts/import_railway.sh` (now also runs make_railway_materials.py: M_RL_Weather, M_RL_WeatherTex), the transport pack (pylons.py -> pack.py -> import_transport.sh for SM_TR_Rope), city import for hyperboloid_tower; follow docs/audits/look_1222_round{8,9,10}_mac.md.
3. Animals (all five breeds; lid bones change every skeleton): copy blender/animals/gen/<Breed>/ue sources in; `Blender -b --python blender/animals/build_animal.py -- <Breed> --gen --previews` for Cat, Laika, Mutt, Shepherd, Maru (dogs also `--sheet`); `collar.py -- Maru`; check the `lids:` log line and lids_half/lids_shut previews; `unreal/scripts/import_animals.sh Cat Laika Shepherd Mutt Maru`; commit animal_bodies.json + LFS assets.
4. City (#296 + #256 tail): `blender -b -P blender/city/build_city.py -- capsule_cluster,capsule_tower,cobogo_house,commune_slab,cube_houses,origami_row,pilotis_curve_slab,ribbon_corner_block,stacked_beam_tower,terrace_riser_housing,unite_block,wall_flat,wave_tower`, then `unreal/scripts/import_city.sh` for them. It must import the new SM_CityPart_wardrobe_leaf_* of the ten wall flats (interiors.json names them), or those wardrobes have no doors.
5. Sea + south (#297): `-run=pythonscript -script=unreal/scripts/make_sea_materials.py`, then `make_underwater_materials.py` (M_SeaRock, M_SeaJelly, motes must compile on Metal); `Blender -b -P blender/academgorodok/build_academgorodok.py -- --no-render --parts=Square` then `STEPS=parts unreal/scripts/import_academgorodok.sh`; `python3 tools/south.py --check && python3 tools/south.py; python3 tools/town/south_people.py; python3 tools/south_uses.py` (commit z-only diffs), `STEPS="place" unreal/scripts/import_south.sh`, `build_scene01.sh`; rerun `tools/public_spaces.py` with the built terrain (diff must be z only).
6. Fonts (batch 8 #235): `unreal/scripts/import_ui_fonts.py`.
7. Residents' own bodies (#284): build/import per its PR body; the 12 sanatorium guests now get no body (#288).
8. Compile editor + game, then the engine tests and the bench as usual.

## Looks to check in the engine
- Sun Square paving and the fountain setts: footsteps sound like stone (BlockSkins fix).
- Underwater by day: motes glow looking TOWARD the sun and the sun disc in Snell's window is on the real sun's side; if both are reversed, flip DirectionalLightDirection in sea_hlsl and the mote code together.
- Bench a dive (fish crowd ~13% larger) and the club-door coast walk, Epic and Low.
- Wall flats: the room switch may now also reach the upper lamp (toys flat: exactly 4.00 m, on the limit).

## Known, not ours
- check_localization 11 problems and check_data 1 problem (37 missing localized icons): on trial-batch7b too.
- mannersim "a grown-up stands by while their child plays" averages ~40% against a 40% bar over 12 seeds, before batch 8 too (the residents thread is changing who minds a child).
