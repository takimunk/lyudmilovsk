# The North: what is left to finish

The North (everything north of Y 1450, docs/north.md) went into main on 2026-11-14 building and passing
`test_north` (27 steps), but the first in-game frames show it is not finished. The frames are on the branch
`north-shots`, `shots/north-2026-11-14/` (with a README). This list is the owner's "merge, but record what must be
finished".

## Performance (top item)

0. **The river spot is slow**: the bench of main 877e1f88 (with the North) against 502c3603 measured about 75 ms a
   frame (p95 78) at the North's river spot at Epic 1080p, against about 17 ms at the hot spring and 21 ms at the
   night camp; no regression elsewhere; the North adds about 1 GB of peak memory. Likely the river's water sheet and
   braided channels, the tall-herb patches along the north bank, or the woods there. Results and shots are on the Mac in
   `~/projects/lyudmilovsk-wt/finish_bench/`. Find the cause with the usual perf checklist before any more dressing
   goes on the river.

## Looks wrong in the game

1. **River water**: the water sheet draws as stretched radial streaks (the flow texture's UVs along the ribbon,
   `north.json` `river.water`, the river mesh and its material). Wanted: calm clear water with a slow flow and soft
   edges on the gravel.
   *2026-12-22 (look/views-1222):* the pattern now runs on UV1 in metres (the sheet is 60..420 m wide, so 0..1
   across had stretched every noise cell 20..40 times): near-isotropic swells, glassy where slow, sin-free hash, fine
   ripples faded by pixel footprint, a faint lace where it laps the gravel. Needs the C++ build + `import_north.py river`.
2. **Gravel bars**: at eye level the plain between the channels is one flat brown surface. The braids, bars and
   islands of `tools/north_river.py` do not read: too little relief, one texture, no wet edges, no cobbles. The
   driftwood, boulders, willows and sedge are too few to break it up.
   *2026-12-22 (look/north-river-1222d):* every channel now has a flat bed and steep banks, the braids are 2..6 m wide
   (measured in metres, not noise units) and hold water; the bars rise on convex backs to crests up to ~1.25 m over the
   water, higher at their heads, low and sandy at their tails, with a cut step where the current swings in. Tones by
   the bar's height over the water (new TerrainGen inputs `bar` / `barsand`): pale dry cobbles on the backs, a dark wet
   band at the edge, silt under the water, sand on the tails. The 44 driftwood pieces and 70 boulder groups (same
   counts) moved to where a river leaves them and people look: a step over the water at the bars' edges and heads,
   half within 130 m of the crossing and the delta; islands a little more common (bar willow 467 trees, was 574).
   No cobble photo exists: the Rock layer's is a clay cliff (an open point if it reads wrong up close).
3. **River mouth**: from about (247, 2121) it is a wide empty sand flat with no water in sight; the rowboat reads as a
   dark box. Check the outlet through the beach berm against the tide, the water sheet's reach, and the boat's material.
   *2026-12-22 (look/north-river-1222d):* the sheet lay over high water and reached 45 m past the mouth, out over the
   tidal flat (the tide only falls from the datum: at low water it floated metres over the sand). Now it ends where the
   plain meets the shore, and the last ~330 m are a delta: low sand bars awash, creeks, three distributaries fanning
   to the bay's shore as `river.branches` sheets, the berm lowered to the plain where the delta meets it, a tide
   channel across the flat for each. Wrack driftwood on the bay's beach (perches for the birds). The boat's material
   is not looked at.
4. **Hot spring**: the basin is a deep dark pit with a small square of water at the bottom (the water quad is not the
   pool's shape or size); `spring_deck` and `spring_steps` overlap with crossing railings; seated, the hero faces the
   basin wall. Rework the basin (shallower, a lip at the water line), make the water a disc of the pool's radius, and
   choose either the deck or the steps on the entry side.
   *2026-12-22 (look/views-1222):* the cause of the "square": the Spring fumarole stood on the trace at the pool's
   centre, the bottom of the basin, so its water disc was ~1 m down under the terrain's triangles. It now stands at
   the rim (a ring of six traces) minus 15 cm (= north.json surface_z), its water a 32-sided disc with a stone lip
   turning down into it; `spring_steps` dropped (the deck's own two steps are the way in). The "deep dark pit" was
   the terrain generator's rain drops pooling into the pad where it was only partly protected (a moat 1..3 m deep
   2..6 m from the pool, `tools/north_sim/run.sh ground`): `keep_flat` now holds the spring's pad exact to 7 m,
   fading over 9 m, and the pad is 6.5 m. Offline the pool's surroundings are now flat to ~7 m; one gouge ~3 m deep
   remains 7..8 m to the north-west (not the drops' erosion: open). Check the seated view again.
   *2026-12-22 (look/r8-north-1222):* the gouge was TerrainGen's coastal bluff: the steep bank the pad is cut into
   uphill (south, ~0.9 slope at ~11 m) seeded a "face", and the bluff's gullies (up to 4.8 m, every vertex within 25 m
   of a face) skip only fully protected vertices, so they dug 2..4 m single-vertex pits all round the pad's partly
   protected edge. `keep_flat` now holds the spring exact to 12 m (fading over 9): no face, no pits
   (`river_window.py` on the spring: bluff 0 vertices shaped, was 1616; the deepest pit 6..10 m from the pool 3.2 m -> none).
5. **Ranger's hut**: `hut` and `hut_interior` were never imported: a grey placeholder box stands there. Build or
   import the hut model and its interior (an enterable building is rebuilt by us in Blender, per the asset rule).
6. **Woods**: the ridge forest round the Polar brow is thin and sparse, not broad masses; the valley's sides carry
   hundreds of small uniform bare trees. Raise the cover and vary age and size in `north.wood` / `WOOD_DENSITY`, mass
   the trees in groves with open grass between, and check the mixes in the season the game starts in (late October:
   bare birch and larch are right, but pines and spruces should carry the ridge).
   *2026-12-22 (look/north-river-1222d):* cover is now near 0 or 1: the ridge in broad masses with clumps (`MASS`),
   pine-led on the dry rises, spruce-led on the north falls and in hollows (new mixes `ridge_pine` / `ridge_spruce`, the
   town's old forest's species and ages: shared bakes), 14 % deciduous (was 25 %); stone birch in groves with open
   grass between (`GROVE`); sizes spread +-21 % (`ScaleSpread`). Fewer trees than before (13 713 vs 14 654 in the
   woods, 3551 vs 4617 near the trail). Not seen in the engine yet.
   *2026-12-22 (look/r8-north-1222):* the last squares: the shrub belt north of Y 2700 was 130 x 120 m cells of even
   scatter at stepped densities with 40 m staircase holes round the snow, cinder, lava and the camp (a square clearing
   round the fire ring); now thickets with meadow between, drawn by the cover with frayed edges (docs/north.md
   "Woods"). The east's old forest ended on the ruled line Y 1450 over ~400 m (X -800..-1200) and stood double in a
   120 m band X -1160..-1040 from Y 400 to 1450: now a lobed edge short of the line and one density. No tree on the
   trail (a lane along every North track); the Polar glades are lobed, not two circles. Woods 13 713 -> 12 023 trees,
   3551 -> 3221 near the trail (wood_look.py).
7. **Far volcanoes**: the snow shows vertical white stripes (the snow mask's UVs on the cone, `tools/north_far.py`).
   *2026-12-22 (look/views-1222):* not UVs: the snow line followed the curvature of every fine flute of `shape()`
   (up to ~73 round the cone, finer than the mesh's 192 spokes). Now from the height blurred to the mesh's scale: a
   ragged cap, a few long tongues down the broad barrancos, patchy firn under the line. Rerun `tools/north_far.py`.
8. **Polar brow view**: the river valley cannot be seen from the bench at eye height; move the bench to the edge or
   open the view.
   *2026-12-22 (look/r8-north-1222):* the bluff under the bench falls ~50 m to the river in spruce 20..30 m tall
   (cover 0.6..0.96 from 35 to 130 m out), whose crowns stood over every sight line to the valley's floor. A vista
   is thinned down the fall in front of it (`north.VISTA`: 165 m out, ~24 degrees either side of north, lobed; 14 %
   of the cover left as a few young trees). Check from the seat in the engine.
9. **Sea stacks**: the shapes are blocky prisms; the cape viewpoint near (760, 2665) is down on the sand flat, not on
   a cliff. Rework the meshes and check each stack against the real seabed and tide.
   *2026-12-22 (look/views-1222):* columns now built in weathered courses (shifted, pinched joint rings, knocked-off
   corners), a wave-cut notch with a lower ragged salt band, fallen blocks awash round the foot. The viewpoint and
   the seabed check are still open.

## Not verified yet

- **Tall herbs**: meadowsweet, cow parsnip and sedge patches (up to ~580k triangles in a 40 x 40 m patch at full
  detail) have not been looked at or measured in the engine.
- **Birds**: `AddRealTrees` replaces the data's tree sites with real crowns, so the tree birds' share in the North may
  be higher in game than in the offline sim; perch heights on bridges, driftwood, posts and the hut ridge unchecked.
- **People**: the North's people say their place remarks only with `lyud.Barks.Residents 1` (the talk subsystem takes
  townsfolk only); a camper soaking does not reserve a seat in `ALyudNorthSpring`; no rest between repeated soaks.
- **Residents' models** for the five people of the North: `looks.py`, `build_residents.py --only ranger,
  melnikova_anya,ito_ren,savin_gleb,okada_kiyo`, `check_export`, `import_residents.sh --only` the same keys.
- **Voice**: the ranger's lines are unvoiced (a paid generation: needs the owner's go-ahead).
- **Winter**: the North keeps snow in winter by design (audit N4 not done); not looked at in the engine.
  *2026-12-23 (look/r13-north-1222):* the river grows shelf ice at its shallow edges when the sea freezes
  (docs/north.md "The river in winter"); the river's head under the dune is sand, not a ruled seam (docs/north.md).
- `fire_ring` uses `Builder.stone`, whose UVs wrap across atlas tiles on big stones: check its larger stones.
