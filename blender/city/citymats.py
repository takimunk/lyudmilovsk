"""Material slots of the town buildings (blender/city). Plain Python: build_city.py (Blender preview) and
unreal/scripts/import_city.py (game materials) both read this table, so both engines agree.

slot: (base colour sRGB hex, roughness, texture set in textures/academ or textures/city or None, tile metres, what it is)
Texture sets are <set>_D/_N/_R.jpg. UV 0 of every mesh is in metres. In the game the textured slots hang under
M_City_Surface (unreal/scripts/make_city_materials.py): world-space weathering on top of the texture, and on the blue
glazed tile a grout grid (SURFACE_WEATHER there). CT_TileWhite and CT_Cobogo stay flat: sinks, baths and the ship's
canvas use them. The Blender preview shows the texture and tint only.
"""
MATERIALS = {
    # raw concrete
    "CT_Concrete":      ("#A39E95", 0.9, "concrete", 2.0, "raw board-marked concrete (brutalist walls, slabs, shells)"),
    "CT_ConcreteDark":  ("#6F6B65", 0.9, "concrete", 2.0, "weathered dark concrete: plinths, undersides, retaining faces"),
    "CT_ConcreteWhite": ("#E3DFD6", 0.8, "concrete", 2.0, "white-painted concrete (Brazilian modernism, shells)"),
    "CT_Plaster":       ("#EDE8DC", 0.85, "plaster_white", 2.0, "smooth white lime plaster (constructivist walls)"),
    "CT_PlasterGrey":   ("#B8B4AC", 0.85, "plaster_white", 2.0, "grey plaster"),
    "CT_PlasterPink":   ("#D9A79A", 0.85, "plaster_white", 2.0, "faded terracotta-pink plaster"),
    "CT_PlasterBlue":   ("#8FA9B8", 0.85, "plaster_white", 2.0, "faded sky-blue plaster"),
    "CT_PlasterYellow": ("#E3C374", 0.85, "plaster_ochre", 2.0, "warm yellow plaster"),
    "CT_PlasterGreen":  ("#6E9473", 0.85, "plaster_white", 2.0, "faded green plaster (loggia panels)"),
    "CT_PlasterRed":    ("#A8483A", 0.8, "plaster_white", 2.0, "constructivist red (accents, signs, stair towers)"),
    "CT_Brick":         ("#9C5040", 0.85, "brick_red", 1.0, "red brick"),
    "CT_Tile":          ("#3E6D8E", 0.3, "plaster_white", 1.0, "blue glazed tile mosaic (azulejo murals, pilotis cladding)"),
    "CT_TileWhite":     ("#E9EDEE", 0.3, None, 1.0, "white glazed tile"),
    "CT_Cobogo":        ("#D8D2C4", 0.85, None, 1.0, "cement breeze-block screen (cobogó): perforated, opaque core"),
    "CT_Louvre":        ("#CFC9BD", 0.8, "concrete", 1.0, "concrete brise-soleil fins"),
    "CT_Steel":         ("#2E3133", 0.55, None, 1.0, "dark painted steel: railings, frames, canopies"),
    "CT_SteelRed":      ("#A3322A", 0.5, None, 1.0, "red painted steel"),
    "CT_SteelWhite":    ("#E6E6E2", 0.5, None, 1.0, "white painted steel (Shukhov lattice, capsule frames)"),
    "CT_Aluminium":     ("#B4B8BA", 0.35, None, 1.0, "anodised aluminium cladding (capsules)"),
    "CT_Frame":         ("#3A3C3D", 0.5, None, 1.0, "window frames and mullions"),
    "CT_FrameWhite":    ("#ECECE8", 0.5, None, 1.0, "white window frames"),
    "CT_Door":          ("#4A3428", 0.6, "timber_stained", 1.0, "timber doors"),
    "CT_Wood":          ("#8A6544", 0.7, "timber_stained", 1.0, "timber: benches, soffits, decks"),
    "CT_Roof":          ("#3B3B3A", 0.9, "asphalt", 2.0, "flat bitumen roof"),
    "CT_Gravel":        ("#8E887E", 1.0, "concrete", 1.0, "gravel roof / terrace"),
    "CT_Paving":        ("#9B958C", 0.9, "concrete", 1.0, "concrete paving slabs"),
    "CT_Copper":        ("#5E8C7A", 0.6, None, 1.0, "green copper"),
    "CT_Stone":         ("#D9D6CE", 0.8, "stone_cast", 1.0, "white cast stone"),
    "CT_Grass":         ("#4F6B33", 1.0, None, 1.0, "roof garden turf"),
    "CT_Shrub":         ("#34502A", 0.92, None, 1.0, "clipped box and privet: the street's hedges and the vases' shrubs"),
    "CT_Interior":      ("#C9C0B0", 0.9, "plaster_white", 2.0, "inside walls of enterable halls"),
    "CT_Floor":         ("#8B8279", 0.7, "concrete", 1.0, "terrazzo-ish inside floors"),
    "CT_ShipNavy":      ("#111D3A", 0.45, None, 1.0, "deep navy hull paint (motor ship Polden; flags)"),
    "CT_ShipCream":     ("#EAD9AE", 0.5, None, 1.0, "warm cream paint: the ship's funnel, masts, ventilators, trim"),
    "CT_Opal":          ("#FFF4E0", 0.3, None, 1.0, "opal glass of lamp fixtures (glows while the building's lamps burn)"),
    "CT_OpalOpen":      ("#FFF4E0", 0.3, None, 1.0, "the opal fixture of an open-hours lamp (B.lamp kind public): glows with them"),
    "CT_OpalClosed":    ("#FFF4E0", 0.3, None, 1.0, "the opal fixture of a shut room's night lamp (kind closed)"),
    "CT_OpalOut":       ("#FFF4E0", 0.3, None, 1.0, "opal glass of OUTDOOR lamps (street-door bowls, harbour lanterns): dim by day, lit by night"),
    "CT_WoodLight":     ("#B48A5E", 0.6, "timber_stained", 1.0, "light varnished wood: school desks, café tables, counters"),
    "CT_Neon":          ("#FF6A3D", 0.4, None, 1.0, "neon letters / lamp glow (emissive at night)"),
    # interiors (blender/city/interior_kit.py): flat furniture finishes and the picture atlas
    "CT_Brass":         ("#B08D57", 0.35, None, 1.0, "brass: lamp stems, taps, handles, rails"),
    "CT_Lacquer":       ("#17161A", 0.18, None, 1.0, "black lacquer: pianos, TV cabinets, telephones"),
    "CT_Leather":       ("#6B3A24", 0.55, None, 1.0, "brown leather: armchairs, vaulting horse, medical couch"),
    "CT_Baize":         ("#2F6B45", 0.95, None, 1.0, "green baize: billiards, card tables, lamp shades"),
    "CT_Paper":         ("#EDE8DA", 0.9, None, 1.0, "paper and page edges, linen, plaster casts"),
    "CT_Rubber":        ("#2B2B2B", 0.9, None, 1.0, "black rubber: gym mats, tyres, punching bags"),
    "CT_Leaf":          ("#3F7A3A", 0.6, None, 1.0, "waxy house-plant leaves"),
    "CT_Wet":           ("#6A655E", 0.06, None, 1.0, "freshly mopped floor: thin glossy damp streaks (night_kit.wet_floor)"),
    # the picture atlas: UV0 runs 0..1 straight into textures/city/atlas_D.jpg (tools/city/atlas.py), NOT metres;
    # never tinted or tiled (ATLAS_SLOTS below). Cells: blender/city/atlas_cells.json
    "CT_Atlas":         ("#FFFFFF", 0.6, "atlas", 1.0, "picture atlas: book spines, posters, signs, labels, rugs, screens"),
    # windows: one opaque card per window (dark glass by day, a lit room at night); not in the shell
    "CT_Window":        ("#1F2A30", 0.05, None, 1.0, "window card: UV0 0..1 over the pane, UV1 = its light texel"),
    "CT_WindowIn":      ("#DCE8F0", 0.5, None, 1.0, "the same window seen from its room: a daylight pane by day, dark blue at "
                                                    "night (unlit, emissive; UV0 as CT_Window)"),
    "CT_Glass":         ("#2A3A40", 0.05, None, 1.0, "big shop glazing seen from far (opaque, reflective)"),
}


# Slots whose UV0 is a direct 0..1 lookup into one texture (no metre UVs, no tint, no tiling; the UV-stretch lint
# skips them). Blender preview: build_city.material; Unreal: import_city.make_materials -> M_City_Atlas.
ATLAS_SLOTS = {"CT_Atlas"}

# Metallic per flat slot (both engines)
METALLIC = {"CT_Aluminium": 0.6, "CT_Brass": 0.8}
