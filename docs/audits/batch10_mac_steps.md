# Batch 10 reference branch: review-1222/batch10

Built in the cloud by the review thread, never compiled. It is the ONE branch to land after batches 8 and 9.
Each line below is added when its PRs pass review; the Mac runs the steps at the end, in order.

## What it contains (in merge order)
1. review-1222/trial-night: batch 7b trial + batch 8 (#235 #252 #245 #253 #250 #254 #251-base #256 #226@730ea7a95 #265-#280 #284 #204@f1fb276dc #285) + batch 9 (#258 #281 #282 #283 #262).
2. #286 interactives r10 with the resolved conflicts (review-1222/n3-int-trialmerge; resolutions in its merge commit d4802aa15d) + #292 coin sweep.
3. #251 + #291 + #295 look rounds 8-10 (review-1222/n7-look-trialmerge; hyperboloid_tower export rebuilt with build_city.py).
4. #289 + #293 animals: lids, transitions, generated dogs (review-1222/n5-anim-trialmerge; the two PRs conflict with each other: never merge them separately, use review-1222/n5-anim-bodies-witheyes).
5. Batch 8 extras: #287 (hero seat scan), #288 (no bodies for sanatorium guests), #246 (px_radio not a radio).

## Mac steps after the code merge, in order
1. Rooms: `python3 tools/town/town_rooms.py --ways P-SCHOOL` (the .glb shells are not in the cloud; rooms_ways.json was merged by hand), then `python3 tools/town/town_rooms.py`, commit.
2. Look: `unreal/scripts/import_railway.sh` (now also runs make_railway_materials.py: M_RL_Weather, M_RL_WeatherTex), the transport pack (pylons.py -> pack.py -> import_transport.sh for SM_TR_Rope), city import for hyperboloid_tower; follow docs/audits/look_1222_round{8,9,10}_mac.md.
3. Animals (all five breeds; lid bones change every skeleton): copy blender/animals/gen/<Breed>/ue sources in; `Blender -b --python blender/animals/build_animal.py -- <Breed> --gen --previews` for Cat, Laika, Mutt, Shepherd, Maru (dogs also `--sheet`); `collar.py -- Maru`; check the `lids:` log line and lids_half/lids_shut previews; `unreal/scripts/import_animals.sh Cat Laika Shepherd Mutt Maru`; commit animal_bodies.json + LFS assets.
4. Fonts (batch 8 #235): `unreal/scripts/import_ui_fonts.py`.
5. Residents' own bodies (#284): build/import per its PR body; the 12 sanatorium guests now get no body (#288).
6. Compile editor + game, then the engine tests and the bench as usual.

## Known, not ours
- check_localization 11 problems and check_data 1 problem (37 missing localized icons): on trial-batch7b too.
- mannersim "a grown-up stands by while their child plays" averages ~40% against a 40% bar over 12 seeds, before batch 8 too (the residents thread is changing who minds a child).
