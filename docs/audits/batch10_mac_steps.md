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

8. #290 + #294 + #299 interactives r11/r12 (review-1222/n6-int-trialmerge: HeroBike LetGo/StandIt, LetGoFade from the hands' real place, YardGames ForgetHero, LyudTransport fields), #298 r13 + #310 (ui.hint.map allowed), #302 r14 (review-1222/n12-int-merge; 18 one-shot sound conflicts take #298's one-shots, silent_sounds --strict 0).
9. #301 look round 12 (review-1222/n11-look12-merge, no conflicts).
10. #300 yard minding + #309 fixes (review-1222/n10-mind-fix).
11. Animals: #293 ONLY (the coordinator: #293 replaces #289); the animal files equal trial-night + #293.
12. #307 interiors round 8 + #304 feet four bones + #306 halls release models (review-1222/n14-b10-merge; promenade/wave exports rebuilt so #290's things and batch10's moving parts survive; fix in the merge only: LyudStationHall releases every noted model at once, since batch10's ULyudPrefetch::Release handles a model still loading, and the IsModelReady check restarted 2-10 MB loads of freed models).
13. #303 winter looks + #313 (review-1222/n13-winter-merge: town_looks_winter.json regenerated with #288's filter, 928 entries; fixes #318 (guests) and #319 (once a day); conflict with #313 resolved: decided once a game day, swept two bodies a quarter second).
14. #312 speed fixes for batch 10 (halt and sea rock shaders, feet rest pose preload, unity name).

## Mac steps after the code merge, in order
1. Rooms: `python3 tools/town/town_rooms.py --ways P-SCHOOL` (the .glb shells are not in the cloud; rooms_ways.json was merged by hand), then `python3 tools/town/town_rooms.py`, commit.
2. Look: `unreal/scripts/import_railway.sh` (now also runs make_railway_materials.py: M_RL_Weather, M_RL_WeatherTex), the transport pack (pylons.py -> pack.py -> import_transport.sh for SM_TR_Rope), city import for hyperboloid_tower; follow docs/audits/look_1222_round{8,9,10}_mac.md.
3. Animals (all five breeds; lid bones change every skeleton): copy blender/animals/gen/<Breed>/ue sources in; `Blender -b --python blender/animals/build_animal.py -- <Breed> --gen --previews` for Cat, Laika, Mutt, Shepherd, Maru (dogs also `--sheet`); `collar.py -- Maru`; check the `lids:` log line and lids_half/lids_shut previews; `unreal/scripts/import_animals.sh Cat Laika Shepherd Mutt Maru`; commit animal_bodies.json + LFS assets.
4. City (#296 + #256 tail): `blender -b -P blender/city/build_city.py -- capsule_cluster,capsule_tower,cobogo_house,commune_slab,cube_houses,origami_row,pilotis_curve_slab,ribbon_corner_block,stacked_beam_tower,terrace_riser_housing,unite_block,wall_flat,wave_tower`, then `unreal/scripts/import_city.sh` for them. It must import the new SM_CityPart_wardrobe_leaf_* of the ten wall flats (interiors.json names them), or those wardrobes have no doors.
5. Sea + south (#297): `-run=pythonscript -script=unreal/scripts/make_sea_materials.py`, then `make_underwater_materials.py` (M_SeaRock, M_SeaJelly, motes must compile on Metal); `Blender -b -P blender/academgorodok/build_academgorodok.py -- --no-render --parts=Square` then `STEPS=parts unreal/scripts/import_academgorodok.sh`; `python3 tools/south.py --check && python3 tools/south.py; python3 tools/town/south_people.py; python3 tools/south_uses.py` (commit z-only diffs), `STEPS="place" unreal/scripts/import_south.sh`, `build_scene01.sh`; rerun `tools/public_spaces.py` with the built terrain (diff must be z only).
6. Fonts (batch 8 #235): `unreal/scripts/import_ui_fonts.py`.
7. Residents' own bodies (#284): build/import per its PR body; the 12 sanatorium guests now get no body (#288).
   Winter looks (#303): `RES_SEASON=winter unreal/scripts/import_residents.sh` from the 928-entry json (no `--prune` with RES_SEASON). Until imported, everyone keeps the October look quietly.
   Rooms (r11): `python3 tools/town/town_rooms.py --ways P-LIBRARY,P-SCHOOL` on the Mac's own .glb (the cloud run made a 13-line change), then `town_rooms.py`, commit if changed.
   City (r11 + #307): `blender -b -P blender/city/build_city.py -- capsule_library,pilotis_curve_slab,promenade_unit,stacked_boxes,wave_tower` and import (promenade bakery, barber, cafe, pasty, souvenirs, photo studio, workshop).
   World (#301): `python3 tools/transport.py` first if Content/Transport/network_built.json is missing or stale (cabin_clear reads it), then `python3 tools/forest_cover.py`, `unreal/scripts/import_world.py`, `build_scene01.sh`. Do NOT rerun bird_habitats.py. Rerun make_underwater_materials.py (M_SeaMotes reads View.*). Optional: tools/ui_map.py + import_ui_assets.py, tools/animal_map.py.
8. Compile editor + game, then the engine tests and the bench as usual.

## Looks to check in the engine
- Sun Square paving and the fountain setts: footsteps sound like stone (BlockSkins fix).
- Underwater by day: motes glow looking TOWARD the sun and the sun disc in Snell's window is on the real sun's side; if both are reversed, flip DirectionalLightDirection in sea_hlsl and the mote code together.
- Bench a dive (fish crowd ~13% larger) and the club-door coast walk, Epic and Low.
- Wall flats: the room switch may now also reach the upper lamp (toys flat: exactly 4.00 m, on the limit).

- Feet (#304, lyud.Anim.Fix 128): standing townsfolk rest their feet on the ground as on batch10.
- Station hall (#306): ride past without going in, go >135 m, come back: people appear as before; after GC the hall's models are freed; no load spikes.
- P-CAFE at night: 25 lamps within reach of a 24-lamp pool (soft flag); photo studio and workshop new lamps.
- Winter (#303): `lyud.People.WinterDress 1` swaps only off screen, `0` back, `-1` with a December date = winter; `lyud.People.OwnBodies 0` = pool looks. Loading a winter save: people in sight keep October clothes until they leave the view (design question).
- #302: a small job's pay and items arrive when its fade ends; save mid-fade + load = no pay, no stamp, job doable again. Leaving the cinema during the newsreel keeps the film stamp (by the PR's design; an alternative is ready on review-1222/n15-cinema, unpushed).
- #298: a mini-game played out gives its corner stamp; Esc before the first move gives none; a crow's find shows its own mesh.
- #301: from the cable car down from Aton, the alder opening over the brook has a soft edge and no tree reaches a cabin; bench the coast walk (grass ~195k tufts, +61k over round 11; knob SWARD_SEEN_EXTRA in tools/south.py).

## Known, not ours
- Now 0 problems in check_data, check_localization, check_engine_data, check_packaging on this branch.
- Red on batch10 before tonight's PRs too: funfairsim `paper.wfair.fri.3` (en "4 roubles" vs "4 rub."), gen.town_life (`town_life.py --addons` rewrites town_places.json), sailing.check (sailing.json stale), peoplesim days "payday's evening fills the cafes", peoplesim town "the old play dominoes at the sanatorium", mannersim per-person cost row (cloud CPU).
- yardsim Saturday "games start in the afternoon" (needs 4 kinds) sits at its edge: fails 3 of 7 Saturdays with r11's library slots, 1 of 7 on batch10.
- mannersim "a grown-up stands by while their child plays" averages ~40% against a 40% bar over 12 seeds, before batch 8 too (the residents thread is changing who minds a child).
