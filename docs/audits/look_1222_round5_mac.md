# Round 5 2026-12-22: on top of look/combined4-1222 (PR #203)

Re-rated everything below 6.5 and took the two weakest:
- Railway halts 4/10 (harbour 5, cable-car ride 6): look/r5-a-1222
- Market hall (shell_market) 5/10 (yachts 6.5, Europa 6.5): look/r5-b-1222
Not compiled or seen in the engine.

## Mac steps (after #203's steps)
1. C++ build (LyudRailTrack.cpp BuildHalt, LyudTrainPassenger.cpp BuildTicketBox).
2. `Blender -b -P blender/railway/rail_kit.py -- --strict` (new shelter, nameboard; car unchanged), then `unreal/scripts/import_railway.sh`.
3. `python3 blender/city/build_city.py -- shell_market` (custom normals on round goods; if build_city all is run for #203 after
   merging this branch, it already covers it), then `import_city.py import shell_market`. No re-place.
   Check Interchange keeps the imported normals (goods must look smooth, not faceted).
No level rebuild: halts and ticket boxes are built at play.

## Shots
| # | Place | When | Checks |
|---|---|---|---|
| 1 | `Dev.Tp yellow_arrow_halt` (beach halt) | day, from the beach and from the water | deck fascia, headstocks, braces, railing, shelter inside, ticket machine, nameboard |
| 2 | same | dusk (~18:00 winter) | enamel-shade lamps lit; far lamp beside the shelter, not inside |
| 3 | island halt (`lyud.Railway.Next island`) | day | same build on the island |
| 4 | `city.p_market` | day | fruit pyramids (counters 1, 14), veg crates (9), dairy (2, 10), fish (6, 11), bread (4, 12), sagging awnings with scalloped valances |
