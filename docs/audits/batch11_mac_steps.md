# Batch 11 reference branch: review-1222/batch11

Built in the cloud by the review thread on top of batch 10 (f5cce92d95), never compiled. Land it after merge10 is green.

## What it contains (in merge order)
1. Red-row fixes on batch10 (review-1222/n16-red): town_places.json regenerated (dumpling bars' standing tables dropped by #286's merge; the S-ATON-VIEW brow bench); sailing.py uses math.fsum (output no longer depends on the Python version); payday-cafes row measures suppers and seats (cafes full every evening); funfair row accepts "roubles"; P-CAFE kitchen hatch light dropped (24/24).
2. #308 + Pi rename (n17-varied-pi), #314, #317 (review-1222/n17-b11a-merge).
3. #311 (review-1222/n18-quests-merge; two lines held two quest conditions, interiors.py stopped: now shown only at earlier stages; check_quest_walk allow list updated).
4. #316 + doc fix lyud.Winter.Snow 30 (review-1222/n19-look13-merge, n19-look13-snowcvar).
5. #322 lids off on generated dog heads.
6. #315 birds r4, #320 Maru mouth (review-1222/n20-anim-merge; Python/Blender only; birdsim taming/feeding rows byte-identical).
7. #323, #325, #326 (off by default), #328, #332 (review-1222/n21-people-merge) + fixes: #332 called private ULyudSailing::GetDinghies/GetLaunch (moved public, n21-seasights-public); sanatorium grounds ways rebuilt (n21-ways); heroseats sofa probe tries the flat's residents (n21-sofa-probe); belvedere row >= 15 (n21-belvedere-row).
8. #324, #327, #331, #329 (review-1222/n22-ui-merge) + firstdays tool fixes (n22-firstdays), stale allow lines, check_editor_only exception for LyudInteractRun's GEngine->Exec.
9. #321, #330 (review-1222/n23-world-merge).
10. #333 + lids stay off by default after the rebuild (n24-lids-default), #335 + CT_OpalOut street bowls not tied to room lamps (n24-opal-out) (review-1222/n24-merge).
11. Mac compile fixes (review-1222/n25-compile), same names as merge10 where possible: LyudTrainPassenger.cpp extra brace; BirdFeedItem LieScattered Radius -> Spread; LyudInstruments FindBonfire local Best -> BestD2 (the field ULyudInstruments::Best was what clang hit) and its Reach -> BonfireFindReach (NOT FireReach: LyudCampfire.cpp has a file-scope FireReach, check_unity_names flags it; merge10's FireReach line will conflict on one line: take BonfireFindReach). New offline checks tools/check_braces.py and tools/check_member_shadow.py (in run_all_suites.sh): 0 on this branch. RestPelvisZ duplicate is merge10-only.
12. Late: the Bergstroms moved to P-T1H3 1-01, studio 0-01 lamps on Valentina Tadesse's evening 17:00..23:00 (review-1222/n26-studio; data only, ids and household key unchanged); #343 street-pole spots aimed lower so the door under the pole is lit as before; #344 winter path step in 128-patch slices within lyud.Winter.PathBudgetMs 0.4, changed patches composed a few per frame, whole field only past lyud.Winter.PathFullAt 160 (at most once a second).

## Mac steps, in order
1. Compile editor + game. Riskiest new C++: Dev/LyudInteractRun.cpp (#331, dev only), UI/SLyudFade.h (#324), LyudCityBuilding (#335 spots, RemoveAt EAllowShrinking), PeopleLife (#325 #332), LyudWinter (#321), PeopleManners (#308).
2. Engine checks of #286-#327 by #331: `unreal/scripts/test_interact_run.sh run_a`, then `run_b`; open Saved/InteractRun/run_a/index.html (expect to raise a few timeouts after the first run). These replace batch10's hand checks for #286-#302 and the first-hours/fade/stamp play tests.
3. Data on the Mac: `python3 tools/animal_map.py` (animal_world.bin, #321); `python3 tools/firstdays/firstdays.py --player birds --check` (needs the real bird_world.bin).
4. City: `build_city.py` for all city types, then `import_city.sh` (#330 21 types, #335 school, department_store, hero_room, ribbon_corner_block, shell_chapel_hall, twin_cylinder_house incl. new sash meshes, #316 round_sanatorium). Log: "N lamps by their people's hours, M street poles aimed".
5. Look round 13: `-b -P blender/academgorodok/build_academgorodok.py -- --no-render --lint --parts=Square`, `STEPS=parts unreal/scripts/import_academgorodok.sh`; `import_north.py materials` (M_North_River compiles); `import_world.py`, `build_scene01.sh` with forests on.
6. Birds (#315): scan species via tools/birds/morning_run.sh / night_run.sh list; procedural `for s in MuteSwan GreyHeron CommonSwift BlueTit CommonBuzzard; do Blender -b --python blender/birds/build_bird.py -- $s --previews --lint; done`; `tools/birds/import_queue.sh <ids>`.
7. Dogs: Laika, Mutt, Shepherd `build_animal.py -- <Breed> --gen --previews --sheet` (#333; log "lids: shells ..."), then `import_animals.sh Laika Shepherd Mutt`: animal_bodies.json must show `"geometry": true` AND `"lids_off": true`. Maru (#320): head_probe.py then build with head.json, or `--shut-mouth`; without either the build stops at Maru.
8. No reimport for #326 (off by default) or #328/#332.

## Looks and runs owed in the engine
- Dogs' lids stay open by default (`lyud.Animals.Lids 1`). With `lyud.Animals.Lids 2` set before they spawn: Laika, Mutt, Shepherd lids closing mid-blink and fully shut in Sleep on the real bodies (no edge through the brow, no cap look). Good -> `lid_shells_on: True` in anatomy.py, rebuild, import; bad -> `lids: False`. The cat's blink on her real body at Lids 1.
- Winter frame time (#321): `lyud.Weather.Preset snow` (or `lyud.Winter.Snow 0.15`), `lyud.Winter.AutoClearHours 1`, stand at `Dev.TpAt 9500 57000` and `Dev.TpAt 3200 91290`; Insights/stat unit for spikes on game-minute boundaries; log "LyudWinter: snow composed ... in X ms" and "paths ... (N patches)". With #344 the step and the composing are spread over frames: expect no spike over ~0.5 ms on game-minute boundaries; a whole-field compose only on waves over 160 patches, at most once a second.
- #317 underwater shot: dive at the beach and the Europa hatch by day, still from one spot with `lyud.Seabed.Incremental 1` then `0` (identical); against batch10 only the ring's outer edge in the murk may differ, up to 5.6 m. Teleport into the water and look for a hitch.
- #314: A/B `lyud.ForestFloor.IndoorHold 0/10` with `tools/bench_forest.sh floorhold` and `floornoshadow`.
- #335 street poles are downward spots: at night check the pavement 3-5 m along the facade and the door/wall under the pole (with #343 about as bright as under the old point light; floors above dark); a CT_OpalOut door bowl glows with the room lamps off; Serpentine 1-17 lit at 0:30, dark at 2:00; library fixtures dark at 23:00; hero's room desk glow at 20:00 with switches off; bench ~70 extra MIDs.
- #330: open flats at 20:55-21:05: their lamps go off at once at 21:00 (no fade): looks?
- #325: load a December save from an October start: log "townsfolk in their winter looks at once", no visible swap; sleep across 1 December.
- #332: residents on the sea benches turn to gulls and dinghies.
- #324: `Dev.Tp north_fumaroles` (calm), `brook_bridge` at noon, `city.p_school/p_clinic/p_sanatorium` noon and night; shop, restaurant card, bird guide fade out with no flash at 720p/1080p ru/en/ja.
- #316: Akademgorodok ~22:00 globes glow; `Dev.Tp north_river` with `lyud.Winter.Ice 1`, `lyud.Winter.Snow 30`.
- #308: Sun Square weekday 16:00-18:30 friends' dates; glances at walkers within 5 m.
- n26 (studio): after the city import, P-T1H3's studio 0-01 lamps 2/3/5 lit 17:00..23:00 and dark at 2:00; the Bergstroms come home to 1-01 (its windows lit in the evening), nobody sleeps in the studio.

## Open, not fixed (questions)
- mannersim "goes out with the child": fails at SIM_SEED=1 on the people merge (22/278), passes seeds 0 and 2 narrowly; from #323 with #328/#332 together.
- peoplesim town "dogs' owners ... 1 off the hours": one owner ~4 min late off walk_dog (bMidBrowse/bMidSweep hold suspected), only with all people PRs.
- #330/#335: lamps switch at once at hours (no fade).
- yardsim Saturday, the W1-U19 bakery soft lamp flag (25), town_pursuits.py --check (later add-ons rewrite activities.json).
- The Mac's booth-owner row did not reproduce in the cloud with railway_built.json: if it fails again, note the failing value (which break).
