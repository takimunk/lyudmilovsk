# Round 6 2026-12-22: harbour + town by night, on top of look/combined5-1222 (PR #206)

Branches merged cleanly: look/r6-harbour-1222 and look/r6-night-1222. The night branch's M_City_NightGlow on CT_Opal also
answers the harbour's one risk (the new lantern glass would otherwise glow by day). Not compiled or seen in the engine.

## Mac steps (after #206's)
1. C++ build (LyudCityWindows, LyudPublicSpaces).
2. `Blender -b -P blender/city/build_city.py -- all --no-render` after merging this branch (harbour dressing in hyperboloid_tower;
   the outdoor opal slot CT_OpalOut in every type with street-door lamps). One run also covers #203/#206.
3. Materials, headless: `make_city_materials.py` (M_City_WindowGlow, M_City_LampPool, M_City_NightGlow),
   `make_fountain_materials.py`.
4. `import_city.py materials` (room tone in M_City_Window, new MI_CT_OpalOut and CT_Neon on M_City_NightGlow; indoor CT_Opal unchanged), then
   `import_city.py import` for the rebuilt types, then `import_city.py place` (one place run covers all).
5. Checks: `python3 tools/city/check_harbour.py`; optional `python3 tools/public_spaces.py --strict` with the built terrain
   (should reproduce the patched json without kit lamps on the pier; commit if it differs).

## Shots
| # | Place | When | Checks |
|---|---|---|---|
| 1 | `Dev.Tp city.p_pier`, and `Dev.TpMap 201 911` | noon, `lyud.TideOverride -4.5` | fenders, strakes, rings, ladders, algae/barnacle bands on piles, boats on davits/trestles/cradle, fish corner |
| 2 | same | after dark | harbour lanterns lit, not glowing by day in shot 1 |
| 3 | `lyud.Birds.Time 21 30`, `Dev.TpMap -556 425 90` | 21:30 December, clear | W3 lane windows varied (curtains, kitchens, TVs, blinds), pools under lane lamps |
| 4 | `Dev.Tp promenade.evening`, `lyud.Birds.Time 23` | 23:00 | shut shops' window displays, far lamp pools |
| 5 | over the town from the cable car or the cliff | 20:00 | pools on lanes and squares, fountains lit from below |
| 6 | any street door; an open shop's ceiling lamp | noon | street-door opal bowl not glowing; indoor lamp glass as bright as before |
A/B: `lyud.CityWindows.All 1`, `lyud.CityWindows.Pools 0`.
