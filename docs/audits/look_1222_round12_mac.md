# Look round 12 (2026-12-23): Mac steps

On top of round 11 (look/combined11-1222, PR #297). Nothing here was compiled; no C++ changed.

## What is in it
1. **Cable car sight line to the Akademgorodok** (tools/world_map.py `academ_view_cover`, `cabin_clear`, `_view_merged`):
   the three 48 m alder tiles cut square by `_carve` are now one tile and the gap is drawn by the forest cover mask,
   with a lobed edge, alders thinning toward the line and a few lone ones. Trees within 14 m of the rope are cleared wherever
   the cabin's belly is under 31 m up. `tools/world_map_strip_compare.py` proves nothing changes outside a 140 m strip:
   forests() 324 other tiles identical, forest_cover 205701 samples outside the strip 0 different, heights/keep_flat
   133371 samples 0 different, trails, plots, grass, cable car identical. Forest actors 3 -> 1, trees 37 -> 32 in the strip.
2. **Coast grass 15-30 m off the trails** (tools/south.py): each band widens by up to 15 m where that ground is seen from
   the trail (eye 1.7 m over world_map.height). Cover 15-30 m: 81 % before round 11, 40 % after it, 79 % now.
   Tufts 361k (old squares) -> 134k (round 11) -> 195k. Bare trodden track unchanged (5 %). Tune: `SWARD_SEEN_EXTRA`
   (13.5 gives 76 % at 189k). New estimate script tools/south_grass_estimate.py.
3. **Mote material**: the pixel-stage code (MOTE_COLOUR) reads `View.` instead of `ResolvedView.` (only proven in WPO code here).
   Jelly fade and alga still-out-of-water nodes were read against existing nodes (CameraPositionWS, MPC "Sea", FadeNear set by
   LyudSeabed.cpp): no change needed.

## Steps
1. `git pull` the branch.
2. `python3 tools/forest_cover.py` (import_world writes the mask anyway).
3. `unreal/scripts/import_world.py`, then `build_scene01.sh`, forests on. Forest_NN labels after the south tiles shift by 2.
4. Rebuild the underwater materials: `make_underwater_materials.py` (M_SeaMotes). Check the material compiles with no errors.
5. Look: ride the cable car from Aton toward the Akademgorodok and watch the brook under the first span; walk the town trail
   from the headland brow down the shoulder, then the spring and hide trails (Dev teleports aton_descent, south_stele,
   bird_hide, south_spring); dive and look for motes 3-6 m away.
6. Bench at the coast walk vs round 11 base: grass is +61k tufts over round 11 but well under main. If it costs, lower SWARD_SEEN_EXTRA.

## Risks
- Re-running bird_habitats.py moves 44 of 7258 sites (shared random stream); animal_map.py changes cells in the strip only.
- The sight test uses world_map.height, not the built landscape.
- First call of world_map.grass_patches() takes 1-3 s more (also inside the import).
