"""Wall flat: the rooms of an open flat in the terrace walls W2..W5 (docs/wall_flats.md, docs/city_plan.md).

The retaining walls between the terraces hold 520 two-storey flats (city_plan.json wall_dwellings, a 7.5 m bay each: a
door and a window below, two windows above; tools/city_mesh.py draws the face). Ten of them are open
(city_plan.WALL_FLATS: dwelling id -> variant): their doorway is a hole in the face, their windows are see-through, and
this type is the rooms behind, placed by unreal/scripts/import_city.py at the dwelling's "front" (the bay's middle on the
face, the lane's level) with the dwelling's yaw, like a promenade unit.

  * the frame: x along the face (to the right of someone in the lane looking at it), y into the wall, z 0 = the lower
    terrace. The wall's face is y 0, its reveals 0.28 deep: the front wall stands behind them (y 0.28..0.40) with the
    same holes, door x 1.45..2.55 (2.2 high), window x -2.4..-0.8 (sill 0.9), upper windows x -2.4..-0.8 and 1.1..2.7
    (sill 4.4, head 5.8).
  * inside 6.9 x 4.65 m a storey (x -3.45..3.45, y 0.40..5.05): the landscape's pocket under an open flat ends 6.4 m
    behind the face (city_plan.FLAT_RAMP_START), and its 1 m cells need 1.2 m of that. Ground floor: floor top 0.05 (the
    lane's asphalt), ceiling 3.05; upper floor 3.40, ceiling 6.25, slab to 6.50 under the block's top at 7.02.
  * ground floor: a hall behind the door (a stub of wall, a hat stand, shoes), the kitchen along the left wall, the table
    at the window, the living room in the middle; upper floor: the bedroom on the left, a second room on the right
    (a study, a child's room, a workshop: the home's own). The stair runs along the back wall from the hall up to the
    left (20 risers of 0.1675), behind a solid sloped parapet; a nook under its landing.

VARIANTS: one home each (the resident is the townsperson who lives at that door, Content/PeopleData/townsfolk.json):
clocks, bosun, doctor, toys, photo, fisher, writer, piano, coder, keeper -> wall_flat__<variant>.json/.glb.
Each: things for the hero (B.thing, ids "<variant>_<what>": rules name them wall_flat/<id>), spots for the life sim
(beds, the sofa, an armchair, a desk seat, kitchen seats; "way_*": the way in and up the stair; "<spot>__via<n>": a
seat's own way on; tools/town/wall_flats.py makes the home a walked place from them), two real lamps (one a storey:
the owner's own fixture, colour and strength; the watchmaker's upstairs light is his bench lamp, the columnist's her desk
lamp), dressing sets (docs/city_dress.md).
THE OWNER'S LOOK (LOOK, _surfaces, LIFE): every home has its own wall finishes (paint, a dado, boarding, wallpaper from
atlas cells), floors (boards, herringbone, lino), textiles (sofa, bedspread, throw, curtains, rug), lamp and wear (worn
paths, stains, salt, boot marks), all in B.detail with the materials the variant already used (_wallflatkit.py).
Collision: the shell (floors, walls, the stair, its parapet) and the kit's hidden cores.
"""
import math
import os

from citykit import box
import dress_kit as dk
import geom
import interior_kit as kit
from interior_kit import _P, WOOD, WOODL, STEEL, ALU, BRASS, LAQ
import _homekit as hk
import _wallflatkit as wk

INFO = {
    "name_ru": "Квартира в подпорной стене", "name_en": "Wall flat",
    "style": "1960s-70s flats built into a terrace's retaining wall", "use": "residential",
    "inspired_by": "terrace housing dug into hillsides (Japanese danchi balconies, Black Sea retaining-wall flats)",
}

VARIANT = "clocks"
VARIANTS = {v: {"VARIANT": v} for v in ("clocks", "bosun", "doctor", "toys", "photo", "fisher", "writer", "piano", "coder",
                                        "keeper")}

XL, XR = -3.45, 3.45          # inside faces of the side walls
YF, YB = 0.40, 5.05           # inside faces of the front and back walls
REVEAL = 0.28                 # the wall's reveals (tools/city_mesh.py REVEAL): the rooms start behind them
FL = 0.05                     # ground floor top: the lane's asphalt (tools/city_mesh.py lanes)
C1 = 3.05                     # ground ceiling
F2 = 3.40                     # upper floor top
C2 = 6.25                     # upper ceiling
TOP = 6.50
DOOR = (1.45, 2.55, 2.2)      # x0, x1, head (city_plan.DWELLING_OPENINGS door: u -2.0, 1.1 wide; x = -u)
DOOR_X = 2.0
WIN_G = (-2.4, -0.8, 0.9, 2.3)
WIN_U = ((-2.4, -0.8, 4.4, 5.8), (1.1, 2.7, 4.4, 5.8))
# the stair along the back wall, climbing toward -x
SY0, SY1 = 4.10, YB           # its strip
SX0 = 2.45                    # the first riser
RISERS = 20
GOING = 0.25
RISE = (F2 - FL) / RISERS
SX1 = SX0 - GOING * (RISERS - 1)     # -2.30: the upper floor's edge
HOLE_X1 = 1.45                # the slab is open over the flight from SX1 to here
PAR_T = 0.06                  # the parapet's thickness (y SY0..SY0+PAR_T)
NOOK_X, NOOK_TX = -2.875, -2.625     # the nook under the stair's upper end (open toward the room, -y): its middle, its things
CT_Y = 2.3                           # the low table's middle
STUB = (1.15, 1.25, 1.60)     # the hall's stub of wall: x0, x1, its end y
UP_STUB = (0.30, 0.40, 2.30)  # the upper partition between the bedroom and the second room

# per variant: the shell's walls (the stair's parapet, the hall's stub, the stairwell: under the finishes everywhere
# else), ground floor, upper floor (under the floor finishes), kitchen fronts
STYLE = {
    "clocks": ("CT_PlasterGreen", "CT_PlasterYellow", "CT_Floor", "CT_Wood", "CT_TileWhite"),
    "bosun": ("CT_Plaster", "CT_PlasterBlue", "CT_Floor", "CT_Wood", "CT_PlasterBlue"),
    "doctor": ("CT_Plaster", "CT_PlasterYellow", "CT_Floor", "CT_WoodLight", "CT_TileWhite"),
    "toys": ("CT_PlasterPink", "CT_Plaster", "CT_Floor", "CT_WoodLight", "CT_PlasterYellow"),
    "photo": ("CT_PlasterGrey", "CT_Plaster", "CT_Floor", "CT_Wood", "CT_SteelRed"),
    "fisher": ("CT_PlasterBlue", "CT_Plaster", "CT_Floor", "CT_Wood", "CT_PlasterGreen"),
    "writer": ("CT_Plaster", "CT_PlasterGreen", "CT_Floor", "CT_WoodLight", "CT_PlasterGreen"),
    "piano": ("CT_Plaster", "CT_PlasterPink", "CT_Floor", "CT_WoodLight", "CT_TileWhite"),
    "coder": ("CT_PlasterGrey", "CT_PlasterGreen", "CT_Floor", "CT_Wood", "CT_PlasterYellow"),
    "keeper": ("CT_Plaster", "CT_PlasterBlue", "CT_Floor", "CT_Wood", "CT_TileWhite"),
}

# The owner's look (the round-6 pass: the ten homes must not read as one flat with other props). Walls: g = the ground
# floor, b = the bedroom side upstairs, r = the second room; each (lower, upper, dado, rail) with lower/upper a CT_
# colour or an atlas cell (wallpaper), or board=(mats, width) for boarding under the dado. Floors: gf / uf (kind, args).
# splash: the kitchen's splashback cell. Textiles: sofa, armchair, blanket, spread (an atlas cell over the bed), throw (a
# blanket over the sofa's back), curtains, rug (the living room's). Light: lamp_g (the living room), lamp_u (upstairs),
# kpend (the kitchen's unlit shade). Every material here is one the variant's detail already had (no new slot).
# Round 9 (light by the hour): the game's lamps cast no shadow and the home's burn all day (6..24), so 1100-1500 lm at
# radius 7 washed every wall white by morning and evening alike and lit the other storey through the floor: the lamps
# are lower, warmer and shorter (radius 4-5: a pool, dusky corners, the low sun readable in the morning). when="stair"
# (citykit.lamp kinds) burns a lamp from dusk to dawn instead of the home's hours: the fisherman's bulb (up at half past
# three for the boats) and the keeper's landing lantern (he leaves at 23:30 for the light); off by day.
LOOK = {
    # an old watchmaker and his knitting wife: olive check paper over dark boarding, a worn herringbone, a green silk
    # shade, a Persian carpet on the bedroom wall, his hard white bench lamp upstairs
    "clocks": dict(
        g=("CT_Leather", "fabric_2", 1.05, WOOD), board=((WOOD, WOOD, WOOD, "CT_Lacquer"), 0.19), tile=0.5,
        b=("CT_PlasterYellow", "fabric_3", 0.9, WOOD), r=("CT_PlasterGreen", "CT_PlasterYellow", 0.9, WOOD),
        gf=("herring", dict(mats=(WOOD, WOOD, WOOD, WOODL), border=WOOD, bl=0.8, bw=0.2)), kf=("lino", dict(cell="tile_2", tile=0.7)),
        uf=("boards", dict(mats=(WOOD, WOOD, WOODL), w=0.16)),
        splash="tile_4", sofa="CT_Leather", armchair="CT_PlasterRed", blanket="CT_PlasterRed", spread="rug_1",
        curtains="CT_PlasterGreen", rug="rug_0", wardrobe=("CT_Leather", 2.05),
        lamp_g=("abazhur", dict(mat="CT_PlasterGreen", fringe="CT_PlasterYellow", lumens=600, colour="#FFAA5C", radius=4.6,
                                drop=1.0)),
        lamp_u=("opal", dict(light=False)), kpend="opal"),
    # a retired boatswain and his dog: a cabin's white-painted boarding, navy and cream ticking above, deck boards,
    # a brass bulkhead lamp, a ticking throw and a grey navy blanket
    "bosun": dict(
        g=("CT_SteelWhite", "fabric_1", 1.2, "CT_PlasterBlue"), board=(("CT_SteelWhite", "CT_SteelWhite", "CT_TileWhite"), 0.1),
        b=("CT_SteelWhite", "CT_PlasterBlue", 1.2, "CT_PlasterBlue"), r=("CT_PlasterBlue", "CT_SteelWhite", 1.0, WOOD),
        gf=("boards", dict(mats=(WOODL, WOODL, WOOD), w=0.13, along="x", seg=(2.0, 3.5))),
        uf=("boards", dict(mats=(WOODL, WOOD), w=0.13, along="x", seg=(2.0, 3.5))),
        splash="tile_1", sofa="CT_PlasterGrey", armchair="CT_Leather", blanket="CT_PlasterBlue", spread="fabric_1",
        throw="fabric_1", curtains="CT_PlasterBlue", rug="rug_7", wardrobe=(WOODL, 1.9),
        lamp_g=("bulkhead", dict(lumens=560, colour="#FFC98A", radius=4.8, drop=0.45)),
        lamp_u=("bulkhead", dict(lumens=400, colour="#FFDDB0", radius=4.2, drop=0.4)), kpend="cone"),
    # a young doctor and his boy: clean sky-blue paint under white, a terrazzo lino, a cool opal globe; the boy's room
    # in blue spots with a red-spotted bedspread
    "doctor": dict(
        g=("CT_PlasterBlue", "tile_1", 1.3, "CT_SteelWhite"), tile=0.75,
        b=("CT_PlasterBlue", "CT_Paper", 1.0, "CT_SteelWhite"), r=("CT_PlasterYellow", "tile_0", 1.0, "CT_SteelWhite"),
        gf=("lino", dict(cell="tile_7", tile=1.1)), uf=("boards", dict(mats=(WOODL, WOODL, WOOD), w=0.16)),
        splash="tile_2", sofa="CT_PlasterBlue", blanket="CT_PlasterGreen", spread=None, kid_spread="fabric_0",
        curtains="CT_TileWhite", rug="rug_6", wardrobe=("CT_TileWhite", 1.95),
        lamp_g=("opal", dict(lumens=620, colour="#EEF0FF", radius=4.8)),
        lamp_u=("lantern", dict(lumens=420, colour="#FFD09A", radius=4.2, mat="CT_PlasterYellow")), kpend="cone"),
    # a young toymaker, up late: pink gingham paper, a painted pale floor strewn with scraps, a patchwork throw, a big
    # paper lantern; upstairs her workroom in red polka dots with the cutting table under an enamel shade
    "toys": dict(
        g=("CT_PlasterPink", "fabric_4", 0.85, "CT_TileWhite"),
        b=("CT_PlasterPink", "fabric_0", 0.9, "CT_TileWhite"), r=("CT_PlasterYellow", "tile_5", 0.9, "CT_TileWhite"),
        gf=("boards", dict(mats=("CT_TileWhite", "CT_TileWhite", "CT_Paper"), w=0.15)),
        uf=("boards", dict(mats=("CT_PlasterYellow", "CT_PlasterYellow", "CT_PlasterYellow", "CT_TileWhite"), w=0.15)),
        splash="tile_5", sofa="CT_PlasterRed", blanket="CT_PlasterPink", spread="fabric_3", throw="rug_5",
        curtains="CT_PlasterRed", rug="rug_5", wardrobe=("CT_PlasterYellow", 1.8),
        lamp_g=("lantern", dict(lumens=700, colour="#FFC79E", radius=5.0, r=0.32)),
        lamp_u=("cone", dict(lumens=650, colour="#FFF0D8", radius=4.0, at=(1.9, 1.0), drop=0.9)), kpend="opal"),
    # a photographer: a charcoal gallery wall, grey paint, pale boards, black frames, a neutral enamel cone, a red
    # safelight under the landing; upstairs bare white with a bare bulb
    "photo": dict(
        g=("CT_PlasterGrey", "CT_TileWhite", 1.0, "CT_Lacquer"), gfront=("CT_Steel", None, 3.0, None),
        b=("CT_Steel", "CT_PlasterGrey", 1.0, "CT_Lacquer"), r=("CT_Steel", "CT_TileWhite", 1.0, "CT_Lacquer"),
        gf=("boards", dict(mats=(WOODL, WOODL, "CT_PlasterYellow"), w=0.2, seg=(2.0, 3.4))),
        uf=("boards", dict(mats=("CT_PlasterGrey", "CT_TileWhite", "CT_PlasterGrey"), w=0.2, seg=(2.0, 3.4))),
        splash="tile_2", sofa="CT_Steel", blanket="CT_TileWhite", spread=None, curtains="CT_Lacquer", rug="rug_3",
        wardrobe=("CT_TileWhite", 1.9),
        lamp_g=("cone", dict(lumens=480, colour="#F6F1EA", radius=4.5, drop=0.75)),
        lamp_u=("bulb", dict(lumens=320, colour="#FFE8C8", radius=4.0)), kpend="bulb"),
    # a fisherman: tarred boards to the shoulder, faded limewash above, worn grey boards salted by the door, a bare
    # bulb on a flex, the oilskin yellow
    "fisher": dict(
        g=("CT_Leather", "CT_PlasterBlue", 1.5, "CT_Lacquer"), board=((WOOD, WOOD, "CT_Lacquer"), 0.16),
        b=("CT_Plaster", "CT_PlasterBlue", 0.9, WOOD), r=("CT_PlasterBlue", "CT_Plaster", 0.9, WOOD),
        gf=("boards", dict(mats=(WOOD, "CT_PlasterGrey", "CT_PlasterGrey", WOODL), w=0.2, seg=(1.2, 2.2))),
        uf=("boards", dict(mats=(WOOD, WOOD, WOODL), w=0.2)),
        splash="fabric_5", sofa="CT_PlasterBlue", armchair="CT_PlasterYellow", blanket="CT_PlasterYellow", spread="rug_3",
        throw=None, curtains="CT_PlasterYellow", rug="rug_4", wardrobe=(WOOD, 1.9),
        lamp_g=("bulb", dict(lumens=520, colour="#FFBE72", radius=4.2, drop=0.9, when="stair")),
        lamp_u=("cone", dict(lumens=450, colour="#FFD9A8", radius=4.5)), kpend="bulb"),
    # a columnist and her boy: cream floral paper over a green dado, ox-blood painted floorboards, a three-arm tulip
    # chandelier, books; upstairs she writes at night by the desk lamp (the upstairs light)
    "writer": dict(
        g=("CT_PlasterGreen", "fabric_3", 0.95, WOODL),
        b=("CT_PlasterGreen", "CT_PlasterYellow", 0.95, WOODL), r=("CT_PlasterGreen", "fabric_3", 0.95, WOODL),
        gf=("boards", dict(mats=("CT_Leather", "CT_Leather", "CT_PlasterRed"), w=0.13)),
        uf=("boards", dict(mats=("CT_Leather", "CT_Leather", WOOD), w=0.13)),
        splash="tile_5", sofa="CT_PlasterYellow", blanket="CT_PlasterGreen", spread=None, throw="rug_3",
        curtains="CT_PlasterRed", rug="rug_0", wardrobe=(WOODL, 1.9),
        lamp_g=("tulip", dict(lumens=750, colour="#FFCC90", radius=5.0)),
        lamp_u=("opal", dict(light=False)), kpend="cone"),
    # a music teacher: warm cream over a rose dado and a pale panelled rail, light herringbone, a rose silk shade, lace,
    # a rug under the piano worn where she sits
    "piano": dict(
        g=("CT_PlasterPink", "CT_PlasterYellow", 0.9, WOODL),
        b=("CT_PlasterPink", "CT_PlasterYellow", 0.9, WOODL), r=("CT_PlasterYellow", "CT_Paper", 0.9, WOODL),
        gf=("herring", dict(mats=(WOODL, WOODL, WOOD), border=WOOD)), kf=("lino", dict(cell="tile_7", tile=1.0)),
        uf=("boards", dict(mats=(WOODL, WOODL, WOOD), w=0.14)),
        splash="tile_1", sofa="CT_PlasterGreen", blanket="CT_PlasterPink", spread="fabric_4", throw=None,
        curtains="CT_TileWhite", rug="rug_7", wardrobe=("CT_TileWhite", 1.9),
        lamp_g=("abazhur", dict(mat="CT_PlasterRed", fringe="CT_Paper", lumens=600, colour="#FFBF88", radius=4.6,
                                drop=0.95)),
        lamp_u=("tulip", dict(lumens=420, colour="#FFD9A8", radius=4.2, arms=2)), kpend="opal"),
    # an old programmer and a researcher: cold grey-blue paint, a 1970s hex paper in his machine room, grey lino, a
    # cheap bright zigzag rug, cold light, cables on the floor
    "coder": dict(
        g=("CT_PlasterGrey", "CT_PlasterBlue", 1.1, "CT_Aluminium"),
        b=("CT_PlasterGrey", "CT_PlasterBlue", 1.0, "CT_Aluminium"), r=("CT_PlasterBlue", "tile_8", 1.0, "CT_Aluminium"),
        gf=("lino", dict(cell="tile_2", tile=0.8)), uf=("boards", dict(mats=("CT_PlasterGrey",), w=0.9,
                                                                       seg=(1.8, 2.4))),
        splash="tile_8", sofa="CT_PlasterGrey", armchair="CT_PlasterRed", blanket="CT_PlasterBlue", spread=None,
        throw="rug_2", curtains="CT_PlasterYellow", rug="rug_2", wardrobe=("CT_SteelWhite", 1.95),
        lamp_g=("opal", dict(lumens=500, colour="#E0E8FF", radius=4.6)),
        lamp_u=("bulb", dict(lumens=320, colour="#D8E2FF", radius=3.8)), kpend="cone"),
    # the lighthouse keeper (asleep by day) and a musician: lighthouse red under white below, a red-caged lantern,
    # pale scrubbed boards with boot marks; upstairs the dark blue night bedroom under a wave-patterned bedspread
    "keeper": dict(
        g=("CT_PlasterRed", "CT_TileWhite", 1.0, "CT_TileWhite"),
        b=("CT_PlasterBlue", "CT_PlasterBlue", 0.9, WOOD), r=("CT_PlasterYellow", "CT_TileWhite", 0.9, WOOD),
        gf=("boards", dict(mats=(WOODL, WOODL, "CT_PlasterYellow"), w=0.18)),
        uf=("boards", dict(mats=(WOOD, WOOD, WOODL), w=0.18)),
        splash="tile_3", sofa="CT_PlasterBlue", armchair="CT_PlasterYellow", blanket="CT_PlasterBlue", spread="fabric_5",
        throw="rug_7", curtains="CT_Lacquer", rug="rug_4", wardrobe=(WOOD, 1.9),
        lamp_g=("bulkhead", dict(mat="CT_SteelRed", lumens=700, colour="#FFBC70", radius=5.0, drop=0.6)),
        lamp_u=("lantern", dict(lumens=170, colour="#FFC890", radius=3.8, mat="CT_Paper", when="stair")), kpend="opal"),
}
KITCHEN = "cupboard,sink,stove,fridge"      # along +y on the left wall (yaw 90): the fridge by the nook
KITCHEN_Y = 2.80


# ------------------------------------------------------------------------------------------------ the shell
def _shell(B, wall1, wall2, floor1, floor2):
    m, d = B.m, B.detail
    x0, x1 = XL - 0.15, XR + 0.15
    yb = YB + 0.15
    box(m, floor1, x0, x1, REVEAL, yb, -0.2, FL, faces="Z")
    # the slab between the storeys, open over the flight
    for a, b, ya, yb_ in ((x0, x1, REVEAL, SY0), (x0, SX1, SY0, yb), (HOLE_X1, x1, SY0, yb)):
        box(m, "CT_Plaster", a, b, ya, yb_, C1, F2 - 0.01, faces="zxXyY")
        box(m, floor2, a, b, ya, yb_, F2 - 0.01, F2, faces="Z")
    box(m, "CT_Plaster", x0, x1, REVEAL, yb, C2, TOP, faces="z")
    # side and back walls, a storey each (their colours differ)
    for z0, z1, wall in ((FL, C1, wall1), (F2, C2, wall2)):
        box(m, wall, x0, XL, REVEAL, yb, z0, z1, faces="X")
        box(m, wall, XR, x1, REVEAL, yb, z0, z1, faces="x")
        box(m, wall, XL, XR, YB, yb, z0, z1, faces="y")
    # the stairwell's walls between the storeys (seen from the flight)
    box(m, wall2, XL, XR, YB, yb, C1, F2, faces="y")
    box(m, wall2, x0, XL, SY0, yb, C1, F2, faces="X")
    # the front wall behind the face's reveals, a storey each
    g = [(DOOR[0] - x0, DOOR[1] - x0, 0.0, DOOR[2]), (WIN_G[0] - x0, WIN_G[1] - x0, WIN_G[2], WIN_G[3])]
    B.facade((x0, REVEAL), (x1, REVEAL), 0.0, F2, wall1, holes=g, depth=YF - REVEAL, reveal_mat=wall1, back=True)
    u = [(w[0] - x0, w[1] - x0, w[2], w[3]) for w in WIN_U]
    B.facade((x0, REVEAL), (x1, REVEAL), F2, TOP, wall2, holes=u, depth=YF - REVEAL, reveal_mat=wall2, back=True)
    # the inner sills and the threshold (the wall's own threshold is 3 cm under the lane: this strip covers it)
    for w in (WIN_G,) + WIN_U:
        box(d, WOOD, w[0] - 0.05, w[1] + 0.05, REVEAL, YF + 0.08, w[2] - 0.04, w[2] + 0.005, faces="yYxXZ")
    box(m, "CT_ConcreteDark", DOOR[0], DOOR[1], 0.0, YF, -0.04, FL + 0.002, faces="Zy")
    # skirting boards
    for z in (FL, F2):
        for a, b in ((XL, WIN_G[0] - 0.2), (WIN_G[1] + 0.2, DOOR[0]), (DOOR[1], XR)) if z == FL else ((XL, XR),):
            box(d, WOOD, a, b, YF, YF + 0.012, z, z + 0.08, faces="YZ")
        box(d, WOOD, XL, XL + 0.012, YF, SY0 if z == FL else YB, z, z + 0.08, faces="XZ")
        box(d, WOOD, XR - 0.012, XR, YF, YB, z, z + 0.08, faces="xZ")
    # the hall's stub of wall and the upper partition
    box(m, wall1, STUB[0], STUB[1], YF, STUB[2], FL, C1, faces="xXY")
    box(m, wall2, UP_STUB[0], UP_STUB[1], YF, UP_STUB[2], F2, C2, faces="xXY")
    _stair(B, wall1)
    B.entrance("door", (DOOR_X, 0.0, 0.0), 0.0, width=DOOR[1] - DOOR[0], height=DOOR[2], kind="street", leaves=1)
    B.footprint = [(x0, 0.0), (x1, 0.0), (x1, yb), (x0, yb)]
    B.height = TOP


def _stair(B, wall):
    """The flight (solid to the floor, wooden treads), its sloped parapet toward the room and the upper floor's rail."""
    m = B.m
    ya = SY0 + PAR_T
    for i in range(1, RISERS):
        xa, xb = SX0 - GOING * i, SX0 - GOING * (i - 1)
        zt = FL + RISE * i
        box(m, "CT_Wood", xa, xb, ya, SY1, zt - 0.04, zt, faces="xXZ")
        box(m, wall, xa, xb, ya, SY1, FL, zt - 0.04, faces="X")
    # the mass under the flight ends over the nook
    box(m, wall, SX1, SX1 + 0.02, ya, SY1, FL, F2 - 0.35, faces="x")
    # the parapet: from the floor up to 0.95 over the treads, and 0.95 over the upper floor along the hole
    rail = 0.95
    slope = (F2 - FL) / (SX0 - SX1)
    xs = SX0 - (F2 - FL - rail) / slope      # where the sloped top meets the upper floor
    prof = [(SX0, FL), (SX0, FL + rail), (xs, F2), (HOLE_X1, F2), (HOLE_X1, F2 + rail), (SX1, F2 + rail), (SX1, FL)]
    geom.extrude_profile(m, wall, wall, [(-x, z) for x, z in prof], SY0, ya, lambda u, v, t: (-u, t, v))
    # a wooden handrail cap on it
    d = B.detail
    box(d, WOOD, SX1, HOLE_X1, SY0 - 0.015, ya + 0.015, F2 + rail, F2 + rail + 0.03)
    p = _P(B, 0.0, 0.0, 0.0, 0.0, "handrail")
    p.kind = "prop"
    p.rod(WOOD, (SX0, SY0 + PAR_T / 2, FL + rail + 0.015), (xs, SY0 + PAR_T / 2, F2 + 0.015), 0.05, 4, caps=True)
    p.done()
    # the hole's end and a newel
    box(m, wall, HOLE_X1, HOLE_X1 + PAR_T, ya, SY1, F2, F2 + rail, faces="xXZ")
    box(d, WOOD, HOLE_X1 - 0.015, HOLE_X1 + PAR_T + 0.015, ya, SY1, F2 + rail, F2 + rail + 0.03)


# ------------------------------------------------------------------------------------------------ the owner's surfaces
FIN = 0.004            # floor finishes over the slab (their dark under-layer 2 mm lower)
KX = -0.75             # where a kitchen's own floor meets the living room's (a brass-coloured threshold strip)
XS = SX0 - (F2 - FL - 0.95) / ((F2 - FL) / (SX0 - SX1))      # where the parapet's sloped top meets the upper floor


def _walls(m, spec, segs, z0, z1, board=None, seed=0, tile=0.6):
    lower, upper, dado, rail = spec
    for a, b, holes, top in segs:
        wk.wall(m, a, b, z0, z1, lower=None if board else lower, upper=upper, dado=dado, rail=rail, holes=holes, top=top,
                board=board, seed=seed, tile=tile)


def _floor(m, spec, rects, z, seed):
    kind, kw = spec
    for k, r in enumerate(rects):
        if kind == "herring":
            wk.herringbone(m, r, z, seed=seed + k, **kw)
        elif kind == "lino":
            wk.lino(m, r, z, **kw)
        else:
            wk.boards(m, r, z, seed=seed + k, **kw)


def _surfaces(F):
    """The owner's wall finishes and floors (B.detail), storey by storey; the shell stays under them."""
    B, L = F.B, F.look
    m = B.detail
    # ground floor: the front wall (window, door), the right wall, the back wall each side of the flight, the left wall,
    # the hall's stub (both faces), the stair's parapet (its sloped top) and the mass's end over the nook
    h = FL
    g_front = [((WIN_G[0] - XL, WIN_G[1] - XL, WIN_G[2] - h, WIN_G[3] - h)), (DOOR[0] - XL, DOOR[1] - XL, -1.0, DOOR[2] - h)]
    segs = [((XL, YF), (XR, YF), g_front, None), ((XR, YF), (XR, YB), (), None),
            ((XR, YB), (XL, YB), [(XR - SX0, XR - SX1, -1.0, 9.0)], None),
            ((XL, YB), (XL, YF), [(YB - KITCHEN_Y - 1.2, YB - KITCHEN_Y + 1.2, -1.0, 1.5)], None),
            ((STUB[0], YF), (STUB[0], STUB[2]), (), None), ((STUB[1], STUB[2]), (STUB[1], YF), (), None),
            ((SX0, SY0), (SX1, SY0), (), (0.0, 0.95, SX0 - XS, F2 - FL)),
            ((SX1, SY0 + PAR_T), (SX1, YB), [(0.0, 9.0, F2 - 0.35 - FL, 9.0)], None)]
    if L.get("gfront"):
        _walls(m, L["gfront"], segs[:1], FL, C1)
        segs = segs[1:]
    _walls(m, L["g"], segs, FL, C1, board=L.get("board"), seed=F.rnd_seed, tile=L.get("tile", 0.6))
    # the kitchen's splashback between the worktop and the wall cupboards (the fridge's end left plain)
    if L.get("splash"):
        wk.wall_band(m, (XL, KITCHEN_Y + 0.6), (XL, KITCHEN_Y - 1.2), FL, 0.9, 1.5, L["splash"], off=0.009, tile=0.4)
    # upper floor: the bedroom (left of the partition) and the second room
    h = F2
    hole = lambda w: (w[0] - XL, w[1] - XL, w[2] - h, w[3] - h)
    bed = [((XL, YF), (UP_STUB[0], YF), [hole(WIN_U[0])], None), ((UP_STUB[0], YF), (UP_STUB[0], UP_STUB[2]), (), None),
           ((XL, YB), (XL, YF), (), None), ((0.35, YB), (XL, YB), (), None)]
    room = [((UP_STUB[1], YF), (XR, YF), [(WIN_U[1][0] - UP_STUB[1], WIN_U[1][1] - UP_STUB[1], WIN_U[1][2] - h, WIN_U[1][3] - h)], None),
            ((XR, YF), (XR, YB), (), None), ((XR, YB), (0.35, YB), (), None), ((UP_STUB[1], UP_STUB[2]), (UP_STUB[1], YF), (), None)]
    _walls(m, L["b"], bed, F2, C2, seed=F.rnd_seed + 1, tile=0.7)
    _walls(m, L["r"], room, F2, C2, seed=F.rnd_seed + 2, tile=0.7)
    # the upper parapet along the stair's hole, painted like the bedroom's dado
    wk.wall_band(m, (HOLE_X1, SY0), (SX1, SY0), F2, 0.0, 0.95, L["b"][0] if L["b"][0].startswith("CT_") else "CT_Plaster")
    # floors: the ground floor less the flight, the upper floor less the hole
    if L.get("kf"):            # a kitchen floor of its own (lino) to the left of the table, the living floor beyond
        _floor(m, L["kf"], [(XL, YF, KX, SY0), (XL, SY0, SX1, YB)], FL + FIN, F.rnd_seed)
        _floor(m, L["gf"], [(KX, YF, XR, SY0), (SX0, SY0, XR, YB)], FL + FIN, F.rnd_seed)
        box(m, "CT_Aluminium", KX - 0.012, KX + 0.012, YF, SY0, FL + FIN, FL + FIN + 0.003, faces="xXZ")
    else:
        _floor(m, L["gf"], [(XL, YF, XR, SY0), (XL, SY0, SX1, YB), (SX0, SY0, XR, YB)], FL + FIN, F.rnd_seed)
    _floor(m, L["uf"], [(XL, YF, XR, SY0), (XL, SY0, SX1, YB), (HOLE_X1 + PAR_T, SY0, XR, YB)], F2 + FIN, F.rnd_seed + 7)


def _hang(F, spec, x, y, ceiling, light=True):
    """The variant's hanging lamp at (x, y) under `ceiling`: spec (kind, args); args light=False: decor only."""
    kind, kw = spec
    kw = dict(kw)
    kw.pop("at", None)
    light = kw.pop("light", light)
    when = kw.pop("when", None)            # round 9: the lamp's hours (citykit.lamp kind), default "public"
    n0 = len(F.B.lamps)
    lk = dict(lumens=kw.pop("lumens", 1100), colour=kw.pop("colour", "#FFD9A8"), radius=kw.pop("radius", 7.5))
    if kind in ("opal", "cone"):
        r = kit.pendant(F.B, x, y, ceiling, drop=kw.get("drop", 0.6), kind=kind, light=light, **lk)
    else:
        fn = {"abazhur": wk.abazhur, "bulb": wk.bare_bulb, "lantern": wk.paper_lantern, "bulkhead": wk.bulkhead,
              "tulip": wk.tulip_chandelier}[kind]
        r = fn(F.B, x, y, ceiling, light=light, **kw, **lk)
    if when:
        for l in F.B.lamps[n0:]:
            l["kind"] = when
    return r


# ------------------------------------------------------------------------------------------------ helpers
class _Flat:
    """The furnishing wrapper of one home: pieces by storey, things with the variant's prefix, spots with their ways."""

    def __init__(self, B, v):
        self.B, self.v = B, v
        self.rnd_seed = sum(ord(c) for c in v)
        self.look = LOOK[v]

    def z(self, up):
        return F2 if up else FL

    def f(self, fn, x, y, yaw=0.0, up=False, dz=0.0, **kw):
        return fn(self.B, x, y, self.z(up) + dz, yaw, **kw)

    def thing(self, tid, kind, pos, yaw=0.0, **props):
        self.B.thing("%s_%s" % (self.v, tid), kind, pos, yaw, **props)

    def seat_thing(self, tid, r, i=0, **props):
        s = r["seats"][i]
        self.B.thing("%s_%s" % (self.v, tid), "seat", (s[0], s[1], s[2]), s[3], height=round(r.get("height", 0.45), 2), **props)

    def spot(self, sid, kind, x, y, yaw, up=False, via=()):
        """A place of the resident: on the floor of its storey; via: its own way on from the room's way in
        (floor points [(x, y)]), walked before the seat."""
        z = self.z(up)
        self.B.spot(sid, kind, (x, y, z), yaw)
        for k, (vx, vy) in enumerate(via):
            self.B.spot("%s__via%d" % (sid, k + 1), "way", (vx, vy, z), 0.0)


def _ways(B):
    """The way in (past the hall's stub) and up the stair: the life sim walks these as lines."""
    B.spot("way_in", "way", (DOOR_X, 2.15, FL), 180.0)
    B.spot("way_stair_foot", "way", (SX0 + 0.5, (SY0 + SY1) / 2 + 0.03, FL), 270.0)
    B.spot("way_stair_top", "way", (SX1 - 0.45, (SY0 + SY1) / 2 + 0.03, F2), 270.0)
    B.spot("way_up", "way", (SX1 - 0.55, 3.55, F2), 0.0)


# ------------------------------------------------------------------------------------------------ own pieces
def grandfather_clock(B, x, y, z=0.0, yaw=0.0, mat=WOOD):
    """[wall] A long-case clock 0.5 x 0.3 x 2.05: a hood with the dial, a trunk with a glazed door and a pendulum, a plinth."""
    p = _P(B, x, y, z, yaw, "grandfather_clock")
    p.kind = "wall"
    p.bev(mat, -0.25, 0.25, -0.3, 0.0, 0.0, 0.42, 0.012)
    p.bev(mat, -0.19, 0.19, -0.26, 0.0, 0.42, 1.5, 0.008)
    p.bev(mat, -0.25, 0.25, -0.3, 0.0, 1.5, 2.0, 0.012)
    p.bev(mat, -0.28, 0.28, -0.32, 0.0, 2.0, 2.05, 0.01)
    kit._round_dial(p, "clock_1", 0.0, 1.76, 0.17, -0.304)
    p.box(LAQ, -0.12, 0.12, -0.262, -0.26, 0.55, 1.4, f="y")                # the trunk's dark window
    p.rod(BRASS, (0.0, -0.27, 1.38), (0.04, -0.27, 0.78), 0.012, 4)
    p.cyl(BRASS, 0.04, -0.27, 0.68, 0.685, 0.07, 10)
    p.core(-0.2, 0.2, -0.26, -0.02, 0.05, 1.95)
    return p.done(solid=True, top=2.05)


def basket(B, x, y, z=0.0, yaw=0.0, r=0.3, h=0.2, mat="CT_WoodLight", pad=None, balls=()):
    """A low round wicker basket: a dog's bed (pad = the cushion's material) or a knitter's (balls = wool colours)."""
    p = _P(B, x, y, z, yaw, "basket")
    p.lathe(mat, 0, 0, [(r * 0.85, 0.0), (r, h * 0.5), (r * 0.97, h), (r * 0.9, h), (r * 0.86, 0.04), (0.0, 0.04)], 12)
    if pad:
        p.lathe(pad, 0, 0, [(r * 0.84, 0.04), (r * 0.8, 0.1), (r * 0.5, 0.12), (0.0, 0.12)], 12)
    for k, mt in enumerate(balls):
        a = 2.4 * k + 0.5
        bx, by = r * 0.42 * math.cos(a), r * 0.42 * math.sin(a)
        p.lathe(mt, bx, by, [(0.0, 0.05), (0.06, 0.07), (0.085, 0.13), (0.06, 0.19), (0.0, 0.21)], 8)
    return p.done(top=h)


def ball(B, x, y, z=0.0, yaw=0.0, r=0.06, mat="CT_PlasterRed"):
    """[prop] A small ball."""
    p = _P(B, x, y, z, yaw, "ball")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.0, 0.0), (r * 0.7, r * 0.3), (r, r), (r * 0.7, r * 1.7), (0.0, r * 2)], 8)
    return p.done()


def sea_chest(B, x, y, z=0.0, yaw=0.0, w=0.9, mat=WOOD):
    """A sailor's chest with brass corners, rope handles and a curved lid."""
    p = _P(B, x, y, z, yaw, "sea_chest")
    d, h = 0.45, 0.42
    p.bev(mat, -w / 2, w / 2, -d / 2, d / 2, 0.02, h, 0.01)
    p.hexa(mat, [(-w / 2, -d / 2, h), (w / 2, -d / 2, h), (w / 2, d / 2, h), (-w / 2, d / 2, h)],
           [(-w / 2 + 0.02, -d / 2 + 0.07, h + 0.09), (w / 2 - 0.02, -d / 2 + 0.07, h + 0.09),
            (w / 2 - 0.02, d / 2 - 0.07, h + 0.09), (-w / 2 + 0.02, d / 2 - 0.07, h + 0.09)], f="xXyYZ")
    for sx in (-w / 2, w / 2 - 0.05):
        p.box(BRASS, sx - 0.004, sx + 0.054, -d / 2 - 0.004, -d / 2, 0.02, h, f="y")
    p.box(BRASS, -0.05, 0.05, -d / 2 - 0.012, -d / 2, h - 0.1, h + 0.02, f="xXyZz")
    for s in (-1, 1):
        p.tube("CT_WoodLight", [(s * (w / 2 + 0.005), -0.1, h - 0.12), (s * (w / 2 + 0.05), 0.0, h - 0.2),
                                (s * (w / 2 + 0.005), 0.1, h - 0.12)], 0.02, 4)
    p.core(-w / 2 + 0.03, w / 2 - 0.03, -d / 2 + 0.03, d / 2 - 0.03, 0.05, h)
    return p.done(solid=True, top=h + 0.09)


def bottle_ship(B, x, y, z=0.0, yaw=0.0):
    """[prop] A ship in a bottle on a wooden cradle (the bottle lies along x)."""
    p = _P(B, x, y, z, yaw, "bottle_ship")
    p.kind = "prop"
    for sx in (-0.09, 0.09):
        p.box(WOOD, sx - 0.012, sx + 0.012, -0.05, 0.05, 0.0, 0.035)
    kit._ax(p, "CT_Glass", (0.0, 0.0, 0.085), "x", -0.14, 0.1, 0.055, segs=8)
    kit._ax(p, "CT_Glass", (0.0, 0.0, 0.085), "x", 0.1, 0.2, 0.055, 0.018, segs=8, caps=False)
    kit._ax(p, WOODL, (0.0, 0.0, 0.085), "x", 0.2, 0.225, 0.02, segs=6)
    p.box(LAQ, -0.09, 0.05, -0.012, 0.012, 0.05, 0.068)                       # the hull
    for sx in (-0.05, 0.01):
        p.rod(WOODL, (sx, 0.0, 0.068), (sx, 0.0, 0.125), 0.004, 3)
        p.face("CT_Paper", [(sx, -0.001, 0.078), (sx + 0.035, -0.001, 0.085), (sx, -0.001, 0.12)])
        p.face("CT_Paper", [(sx, 0.001, 0.078), (sx, 0.001, 0.12), (sx + 0.035, 0.001, 0.085)])
    return p.done(top=0.14)


def knot_board(B, x, y, z=0.0, yaw=0.0, zc=1.55, w=0.8, h=0.55):
    """[wall] A varnished board of sailor's knots: rows of short rope ends tied in loops and eights, a brass plate."""
    p = _P(B, x, y, z, yaw, "knot_board")
    p.kind = "wall"
    p.bev(WOOD, -w / 2, w / 2, -0.02, 0.0, zc - h / 2, zc + h / 2, 0.006)
    for r in range(2):
        for c in range(4):
            cx = -w / 2 + 0.12 + c * (w - 0.24) / 3
            cz = zc + (0.11 if r == 0 else -0.12)
            k = r * 4 + c
            n = 9
            pts = []
            for i in range(n + 1):
                a = 2 * math.pi * i / n * (1 if k % 2 == 0 else 2)
                rr = 0.045 if k % 3 else 0.035
                pts.append((cx + rr * math.cos(a) * (1.0 if k % 2 == 0 else 1.3), -0.026 - 0.004 * (i % 2),
                            cz + rr * math.sin(a) * (1.0 if k % 2 else 0.8)))
            p.tube("CT_WoodLight", pts, 0.012, 3)
            p.rod("CT_WoodLight", (cx - 0.06, -0.026, cz - 0.05), (cx + 0.06, -0.026, cz - 0.05), 0.012, 3)
    p.box(BRASS, -0.1, 0.1, -0.024, -0.02, zc - h / 2 + 0.02, zc - h / 2 + 0.05, f="y")
    return p.done()


def teddy(B, x, y, z=0.0, yaw=0.0, mat="CT_WoodLight", eyes=True, s=1.0):
    """[prop] A sitting soft bear ~0.32 m: body, head, ears, limbs (eyes=False: the face is not finished yet)."""
    p = _P(B, x, y, z, yaw, "teddy")
    p.kind = "prop"
    k = s
    p.lathe(mat, 0, 0, [(0.0, 0.0), (0.075 * k, 0.015 * k), (0.085 * k, 0.08 * k), (0.06 * k, 0.16 * k), (0.0, 0.18 * k)], 8)
    p.lathe(mat, 0, 0, [(0.0, 0.16 * k), (0.055 * k, 0.185 * k), (0.065 * k, 0.235 * k), (0.045 * k, 0.285 * k), (0.0, 0.3 * k)], 8)
    for sx in (-1, 1):
        p.lathe(mat, sx * 0.05 * k, 0.0, [(0.0, 0.275 * k), (0.022 * k, 0.285 * k), (0.022 * k, 0.31 * k), (0.0, 0.32 * k)], 6)
        p.rod(mat, (sx * 0.06 * k, -0.02 * k, 0.03 * k), (sx * 0.085 * k, -0.13 * k, 0.025 * k), 0.05 * k, 5, caps=True)
        p.rod(mat, (sx * 0.075 * k, -0.01 * k, 0.14 * k), (sx * 0.11 * k, -0.07 * k, 0.07 * k), 0.04 * k, 5, caps=True)
    p.lathe("CT_Paper", 0.0, -0.055 * k, [(0.0, 0.2 * k), (0.022 * k, 0.21 * k), (0.022 * k, 0.235 * k), (0.0, 0.245 * k)], 6)
    if eyes:
        for sx in (-1, 1):
            p.rod(LAQ, (sx * 0.025 * k, -0.058 * k, 0.255 * k), (sx * 0.025 * k, -0.066 * k, 0.255 * k), 0.012 * k, 4, caps=True)
    return p.done(top=0.32 * k)


def print_line(B, x0, y0, x1, y1, z, cells, sag=0.06):
    """A cord from (x0, y0) to (x1, y1) at height z with prints pegged on it (atlas cells), sagging in the middle."""
    L = math.hypot(x1 - x0, y1 - y0)
    yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
    p = _P(B, (x0 + x1) / 2, (y0 + y1) / 2, z, yaw, "print_line")
    p.kind = "ceiling"
    n = 8
    pts = [(-L / 2 + L * i / n, 0.0, -sag * (1 - (2 * i / n - 1) ** 2)) for i in range(n + 1)]
    p.tube("CT_Paper", pts, 0.006, 3)
    for k, cn in enumerate(cells):
        u = -L / 2 + L * (k + 0.5) / len(cells)
        zz = -sag * (1 - (2 * u / L) ** 2)
        w = 0.2
        h = w * 0.75
        p.card(cn, (u - w / 2, -0.004, zz - h - 0.02), (u + w / 2, -0.004, zz - h - 0.02), (u + w / 2, -0.004, zz - 0.02),
               (u - w / 2, -0.004, zz - 0.02))
        p.face("CT_Paper", [(u - w / 2, 0.004, zz - h - 0.02), (u - w / 2, 0.004, zz - 0.02), (u + w / 2, 0.004, zz - 0.02),
                            (u + w / 2, 0.004, zz - h - 0.02)])
        p.box(WOODL, u - 0.008, u + 0.008, -0.008, 0.008, zz - 0.04, zz + 0.012)
    return p.done()


def darkroom_bench(B, x, y, z=0.0, yaw=0.0, w=1.0):
    """[wall] A home darkroom's bench: three trays, a bottle, tongs, an enlarger on a column, a red safelight on the wall."""
    p = _P(B, x, y, z, yaw, "darkroom_bench")
    p.kind = "wall"
    d, h = 0.6, 0.85
    p.bev(WOODL, -w / 2, w / 2, -d, 0.0, h - 0.04, h, 0.008)
    for sx in (-w / 2 + 0.05, w / 2 - 0.05):
        for sy in (-d + 0.05, -0.05):
            p.box(WOODL, sx - 0.025, sx + 0.025, sy - 0.025, sy + 0.025, 0.0, h - 0.04)
    p.box(WOODL, -w / 2 + 0.05, w / 2 - 0.05, -d + 0.05, -0.05, 0.25, 0.27)
    for k, mt in enumerate(("CT_SteelRed", "CT_TileWhite", "CT_PlasterYellow")):
        a = -w / 2 + 0.06 + k * 0.2
        p.box(mt, a, a + 0.18, -d + 0.06, -d + 0.3, h, h + 0.04, f="xXyY")
        p.box("CT_Glass", a + 0.01, a + 0.17, -d + 0.07, -d + 0.29, h + 0.01, h + 0.025, f="Z")
    xe = w / 2 - 0.2
    p.box(WOOD, xe - 0.16, xe + 0.16, -0.36, -0.06, h, h + 0.02)
    p.rod(STEEL, (xe, -0.09, h + 0.02), (xe, -0.09, h + 0.62), 0.025, 4)
    p.bev(LAQ, xe - 0.07, xe + 0.07, -0.28, -0.12, h + 0.42, h + 0.58, 0.01)
    p.cyl(LAQ, xe, -0.2, h + 0.34, h + 0.42, 0.035, 8)
    p.box("CT_SteelRed", -w / 2 + 0.1, -w / 2 + 0.28, -0.1, 0.0, 1.75, 1.87)       # the safelight
    p.core(-w / 2 + 0.03, w / 2 - 0.03, -d + 0.03, -0.03, h - 0.035, h - 0.008)
    return p.done(solid=True, top=h)


def paper_basket(B, x, y, z=0.0, yaw=0.0, full=True):
    """A wire waste-paper basket with crumpled sheets."""
    p = _P(B, x, y, z, yaw, "paper_basket")
    p.lathe(STEEL, 0, 0, [(0.11, 0.0), (0.15, 0.3), (0.14, 0.3), (0.1, 0.01), (0.0, 0.01)], 10)
    if full:
        for k in range(5):
            a = 1.9 * k
            rr = 0.05 if k else 0.0
            p.lathe("CT_Paper", rr * math.cos(a), rr * math.sin(a),
                    [(0.0, 0.2 + 0.03 * (k % 3)), (0.04, 0.22 + 0.03 * (k % 3)), (0.045, 0.27 + 0.03 * (k % 3)), (0.0, 0.31 + 0.03 * (k % 3))], 5)
    return p.done(top=0.3)


def paper_ball(B, x, y, z=0.0, yaw=0.0):
    """[prop] A crumpled sheet on the floor."""
    p = _P(B, x, y, z, yaw, "paper_ball")
    p.kind = "prop"
    p.lathe("CT_Paper", 0, 0, [(0.0, 0.0), (0.035, 0.012), (0.045, 0.04), (0.03, 0.07), (0.0, 0.08)], 5)
    return p.done()


def metronome(B, x, y, z=0.0, yaw=0.0):
    """[prop] A wooden pyramid metronome with its arm to one side."""
    p = _P(B, x, y, z, yaw, "metronome")
    p.kind = "prop"
    p.hexa(WOOD, [(-0.055, -0.055, 0.0), (0.055, -0.055, 0.0), (0.055, 0.055, 0.0), (-0.055, 0.055, 0.0)],
           [(-0.02, -0.02, 0.2), (0.02, -0.02, 0.2), (0.02, 0.02, 0.2), (-0.02, 0.02, 0.2)], f="xXyYZ")
    p.rod(BRASS, (0.0, -0.045, 0.03), (0.035, -0.035, 0.19), 0.006, 3)
    p.box(BRASS, 0.012, 0.036, -0.047, -0.037, 0.11, 0.13)
    return p.done(top=0.2)


def glass_jar(B, x, y, z=0.0, yaw=0.0, fill=0.0, mat="CT_PlasterRed"):
    """[prop] A glass sweet jar with a lid; fill 0..1 = how full of sweets."""
    p = _P(B, x, y, z, yaw, "glass_jar")
    p.kind = "prop"
    p.lathe("CT_Glass", 0, 0, [(0.06, 0.0), (0.07, 0.02), (0.07, 0.15), (0.05, 0.18)], 10, top=False, bottom=True)
    p.cyl(BRASS, 0, 0, 0.18, 0.195, 0.055, 10)
    p.cyl(BRASS, 0, 0, 0.195, 0.215, 0.015, 6)
    if fill > 0.0:
        p.cyl(mat, 0, 0, 0.004, 0.004 + 0.14 * fill, 0.062, 10)
    else:
        p.lathe(mat, 0.02, 0.01, [(0.0, 0.004), (0.014, 0.01), (0.014, 0.022), (0.0, 0.028)], 5)     # the last sweet
    return p.done(top=0.215)


def terminal(B, x, y, z=0.0, yaw=0.0, screen="screen_arcade_2"):
    """[prop] A desk terminal: a grey case with a tube screen (atlas cell) and a keyboard in front."""
    p = _P(B, x, y, z, yaw, "terminal")
    p.kind = "prop"
    p.bev("CT_PlasterGrey", -0.22, 0.22, -0.12, 0.22, 0.0, 0.34, 0.015)
    p.card_front(screen, -0.16, 0.16, 0.07, 0.3, -0.124)
    p.hexa("CT_PlasterGrey", [(-0.2, -0.36, 0.0), (0.2, -0.36, 0.0), (0.2, -0.17, 0.0), (-0.2, -0.17, 0.0)],
           [(-0.2, -0.36, 0.02), (0.2, -0.36, 0.02), (0.2, -0.17, 0.045), (-0.2, -0.17, 0.045)], f="xXyYZ")
    for r in range(3):
        for c in range(9):
            kx = -0.17 + c * 0.0375
            ky = -0.34 + r * 0.05
            kz = 0.02 + (ky + 0.36) / 0.19 * 0.025
            p.box(LAQ if (r + c) % 5 else "CT_SteelRed", kx, kx + 0.028, ky, ky + 0.035, kz, kz + 0.012, f="xXyYZ")
    return p.done(top=0.34)


def listing(B, x, y, z=0.0, yaw=0.0, w=0.3, top=0.75):
    """A fan-fold printout running off the back of a desk (its edge at y, height top) down to a pile on the floor."""
    p = _P(B, x, y, z, yaw, "listing")
    p.kind = "prop"
    pts = [(0.0, top + 0.004), (0.12, top + 0.004), (0.2, top - 0.15), (0.22, 0.4), (0.3, 0.08)]
    for (y0, z0), (y1, z1) in zip(pts, pts[1:]):
        q = [(-w / 2, y0, z0), (w / 2, y0, z0), (w / 2, y1, z1), (-w / 2, y1, z1)]
        p.face("CT_Paper", q)
        p.face("CT_Paper", [(a, b + 0.002, c - 0.002) for a, b, c in q][::-1])
    for k in range(6):
        p.box("CT_Paper", -w / 2, w / 2, 0.24 + 0.012 * (k % 2), 0.48 + 0.012 * (k % 2), 0.012 * k, 0.012 * k + 0.01, f="xXyYZ")
    return p.done()


def thermos(B, x, y, z=0.0, yaw=0.0, mat="CT_SteelRed"):
    """[prop] A steel thermos with a cup for a cap."""
    p = _P(B, x, y, z, yaw, "thermos")
    p.kind = "prop"
    p.lathe(mat, 0, 0, [(0.042, 0.0), (0.045, 0.01), (0.045, 0.22), (0.035, 0.25)], 10, top=False, bottom=True)
    p.cyl(ALU, 0, 0, 0.25, 0.31, 0.036, 10)
    return p.done(top=0.31)


def violin_case(B, x, y, z=0.0, yaw=0.0):
    """A black violin case lying on the floor or a chest (its length along x), with brass clasps."""
    p = _P(B, x, y, z, yaw, "violin_case")
    p.kind = "prop"
    out = [(-0.4, -0.08), (-0.2, -0.13), (0.1, -0.13), (0.3, -0.1), (0.4, -0.05), (0.4, 0.05), (0.3, 0.1), (0.1, 0.13),
           (-0.2, 0.13), (-0.4, 0.08)]
    p.loft(LAQ, [[(a, b, 0.0) for a, b in out], [(a, b, 0.11) for a, b in out], [(a * 0.96, b * 0.9, 0.125) for a, b in out]])
    for sx in (-0.15, 0.15):
        p.box(BRASS, sx - 0.02, sx + 0.02, -0.136, -0.13, 0.05, 0.08, f="xXyZz")
    p.tube(LAQ, [(-0.06, -0.135, 0.06), (0.0, -0.17, 0.06), (0.06, -0.135, 0.06)], 0.014, 4)
    return p.done(top=0.125)


def barometer(B, x, y, z=0.0, yaw=0.0, zc=1.6):
    """[wall] An aneroid barometer: a brass case on a round wooden plate, a dial."""
    p = _P(B, x, y, z, yaw, "barometer")
    p.kind = "wall"
    kit._ax(p, WOOD, (0.0, 0.0, zc), "y", -0.02, 0.0, 0.15, segs=12)
    kit._ax(p, BRASS, (0.0, 0.0, zc), "y", -0.05, -0.02, 0.115, segs=12)
    kit._round_dial(p, "clock_3", 0.0, zc, 0.1, -0.053)
    return p.done()


def watch_parts(B, x, y, z=0.0, yaw=0.0):
    """[prop] A pocket watch opened on a cloth: its case, the dial beside it, three wheels."""
    p = _P(B, x, y, z, yaw, "watch_parts")
    p.kind = "prop"
    p.box("CT_PlasterGreen", -0.16, 0.16, -0.11, 0.11, 0.0, 0.004, f="Z")
    p.cyl(BRASS, -0.07, 0.0, 0.004, 0.018, 0.04, 10)
    p.cyl("CT_TileWhite", 0.04, 0.04, 0.004, 0.008, 0.032, 10)
    for gx, gy, r in ((0.05, -0.05, 0.016), (0.1, -0.02, 0.011), (0.11, 0.06, 0.008)):
        p.cyl(BRASS, gx, gy, 0.004, 0.007, r, 6)
    return p.done()


def music_stand(B, x, y, z=0.0, yaw=0.0):
    """A folding music stand with a sheet on its desk (the player stands at -y)."""
    p = _P(B, x, y, z, yaw, "music_stand")
    for k in range(3):
        a = math.radians(90 + k * 120)
        p.rod(STEEL, (0.0, 0.0, 0.3), (0.26 * math.cos(a), 0.26 * math.sin(a), 0.0), 0.014, 3)
    p.rod(STEEL, (0.0, 0.0, 0.3), (0.0, 0.0, 1.15), 0.016, 4)
    p.slab(STEEL, (-0.24, -0.02, 1.1), (0.24, -0.02, 1.1), (0.24, 0.1, 1.42), (-0.24, 0.1, 1.42), 0.008)
    p.box(STEEL, -0.24, 0.24, -0.06, -0.02, 1.09, 1.105)
    p.card("paper_typed", (-0.2, -0.026, 1.115), (0.0, -0.026, 1.115), (0.0, 0.086, 1.4), (-0.2, 0.086, 1.4))
    p.card("paper_typed", (0.0, -0.026, 1.115), (0.2, -0.026, 1.115), (0.2, 0.086, 1.4), (0.0, 0.086, 1.4))
    return p.done(footprint=(-0.1, 0.1, -0.1, 0.1))


def fish_line(B, x0, y0, x1, y1, z, n=6):
    """A cord with small fish drying on it (a kitchen in autumn)."""
    L = math.hypot(x1 - x0, y1 - y0)
    yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
    p = _P(B, (x0 + x1) / 2, (y0 + y1) / 2, z, yaw, "fish_line")
    p.kind = "ceiling"
    p.tube("CT_Paper", [(-L / 2, 0.0, 0.0), (0.0, 0.0, -0.04), (L / 2, 0.0, 0.0)], 0.006, 3)
    for k in range(n):
        u = -L / 2 + L * (k + 0.5) / n
        zz = -0.04 * (1 - (2 * u / L) ** 2)
        for s in (1, -1):
            q = [(u - 0.03, s * 0.003, zz - 0.02), (u + 0.03, s * 0.003, zz - 0.02), (u + 0.012, s * 0.003, zz - 0.2),
                 (u + 0.03, s * 0.003, zz - 0.25), (u - 0.03, s * 0.003, zz - 0.25), (u - 0.012, s * 0.003, zz - 0.2)]
            p.face("CT_Aluminium", q if s < 0 else q[::-1])
    return p.done()


def tackle_box(B, x, y, z=0.0, yaw=0.0):
    """[prop] An open green tackle box: trays of floats and lures, one cell empty."""
    p = _P(B, x, y, z, yaw, "tackle_box")
    p.kind = "prop"
    p.box("CT_PlasterGreen", -0.17, 0.17, -0.1, 0.1, 0.0, 0.09, f="xXyY")
    p.box("CT_PlasterGreen", -0.165, 0.165, -0.095, 0.095, 0.0, 0.012, f="Z")
    p.slab("CT_PlasterGreen", (-0.17, 0.1, 0.09), (0.17, 0.1, 0.09), (0.17, 0.16, 0.27), (-0.17, 0.16, 0.27), 0.012)
    for c in range(4):
        cx = -0.125 + c * 0.083
        p.box("CT_PlasterGreen", cx + 0.038, cx + 0.044, -0.095, 0.095, 0.012, 0.07, f="xXZ")
        if c == 2:
            continue                                                             # the empty cell: the lost spoon
        mt = ("CT_SteelRed", "CT_PlasterYellow", "CT_Aluminium", "CT_Brass")[c]
        p.lathe(mt, cx, -0.04, [(0.0, 0.014), (0.016, 0.03), (0.01, 0.06), (0.0, 0.075)], 6)
        p.box("CT_Aluminium", cx - 0.02, cx + 0.02, 0.02, 0.07, 0.014, 0.02, f="xXyYZ")
    return p.done(top=0.09)


# ------------------------------------------------------------------------------------------------ the rooms every home has
def _hall(F, mirror=True, hooks_mat=None):
    B = F.B
    F.f(kit.hat_stand, 3.10, 0.82)
    F.f(kit.shoe_rack, XR, 2.05, 270.0, seed=F.rnd_seed)
    if mirror:
        F.f(kit.mirror, STUB[1], 1.0, 90.0, zc=1.45, w=0.5, h=1.0)
    hk.switch(B, "%s_switch" % F.v, DOOR[1] + 0.25, YF, 180.0, z=FL)
    with B.dress("%s_coats" % F.v, season="cold_months"):
        dk.wall_hooks(B, XR, 3.25, FL, 270.0, w=1.2, coats=0.7, season="winter", seed=F.rnd_seed)
    with B.dress("%s_rain" % F.v, weather=("rain", "wet")):
        dk.umbrella_open(B, 2.62, 3.1, FL, 30.0, seed=F.rnd_seed)
        dk.doormat_wet(B, DOOR_X, 0.85, FL)
        dk.boots(B, 2.75, 1.35, FL, 80.0, kind="rubber", seed=F.rnd_seed)


def _kitchen(F, front, seats=(1, 1, 0, 1), cloth=None, note=True):
    """The kitchen run on the left wall and the table at the window; returns the table's dict."""
    B = F.B
    F.f(kit.kitchen_unit, XL, KITCHEN_Y, 90.0, modules=KITCHEN, mat=front)
    hk.cupboard_thing(B, "%s_cupboard" % F.v, XL, KITCHEN_Y, 90.0, z=FL, modules=KITCHEN, k=0)
    hk.kettle(B, "%s_kettle" % F.v, XL, KITCHEN_Y, 90.0, z=FL, modules=KITCHEN)
    hk.tap_thing(B, "%s_tap" % F.v, XL, KITCHEN_Y - 0.3, 90.0, z=FL)
    tx, ty, tw, td = -1.45, 1.30, 1.1, 0.75
    t = F.f(kit.table, tx, ty, 0.0, w=tw, d=td)
    cs = kit.around_table(B, tx, ty, tw, td, 0.0, z=FL, per_side=seats)
    for k, c in enumerate(cs):
        s = c["seats"][0]
        F.spot("kitchen_%d" % (k + 1), "kitchen_seat", s[0], s[1], s[3], via=[(-0.35, 2.25)])
    F.seat_thing("kitchen_seat", cs[-1])
    if note:
        hk.note_left(B, "%s_note" % F.v, tx + 0.3, ty - 0.1, t["top"], 90.0)
    _hang(F, (F.look.get("kpend", "cone"), dict(drop=0.9 if F.look.get("kpend", "cone") != "bulb" else 1.0)), tx, ty, C1,
          light=False)
    return t


def _living(F, sofa_mat, rug_name, seats=3, tv="screen_tv_sea", armchair=None, sofa_x=0.1, tv_piece=True):
    """Sofa against the stair's parapet, a low table on a rug, the TV between the window and the hall, the lit pendant."""
    B, L = F.B, F.look
    sofa_mat, rug_name, armchair = L.get("sofa", sofa_mat), L.get("rug", rug_name), armchair and L.get("armchair", armchair)
    so = F.f(kit.sofa, sofa_x, 3.64, 0.0, seats=seats, mat=sofa_mat)
    if L.get("throw"):
        wk.throw_card(B, sofa_x + (seats * 0.62 + 0.3) / 2 - 0.5, 3.64 + 0.33, FL + 0.825, 0.0, 0.62, 0.2, L["throw"], fold=0.32)
    F.seat_thing("sofa", so, 1 if seats > 2 else 0)
    s = so["seats"][0]
    F.spot("sofa", "sofa", s[0], s[1], s[3], via=[(1.0, 2.9)])
    s2 = so["seats"][-1]
    F.spot("sofa_2", "sofa", s2[0], s2[1], s2[3], via=[(1.0, 2.9)])
    ct = F.f(kit.coffee_table, sofa_x, CT_Y)
    F.f(kit.rug, sofa_x, 2.55, 90.0, w=1.5, d=2.3, name=rug_name, dz=FIN)
    if tv_piece:
        F.f(kit.tv_set, 0.15, 0.68, 180.0, screen=tv)
    if armchair:
        a = F.f(kit.armchair, -1.72, 3.28, 90.0, mat=armchair)
        s = a["seats"][0]
        F.spot("armchair", "armchair", s[0], s[1], s[3], via=[(-0.35, 2.25), (-0.9, 2.45)])
    _hang(F, L["lamp_g"], sofa_x, 2.5, C1)
    return so, ct


def _bedroom(F, blanket, size="double", wardrobe=True, curtains="CT_PlasterYellow", open_=0.55, second=None):
    """The bedroom on the upper floor's left: the bed's head on the left wall, a bedside table with the home's photo, a
    wardrobe on the partition, curtains. second: a blanket colour = a second single bed along the front wall."""
    B, L = F.B, F.look
    blanket, curtains = L.get("blanket", blanket), L.get("curtains", curtains)
    if size == "double":
        bx, by = XL + 1.07, 1.50
        b = F.f(kit.bed, bx, by, 90.0, up=True, size="double", blanket=blanket)
        if L.get("spread"):
            wk.spread(B, bx + 0.435, by, F2 + 0.515, 90.0, 1.75, 1.21, L["spread"], side=blanket)
        F.spot("bed_1", "bed", bx, by - 0.4, 90.0, up=True, via=[(-1.9, 2.9)])
        F.spot("bed_2", "bed", bx, by + 0.4, 90.0, up=True, via=[(-1.9, 2.9)])
        ty = by + 1.1
    else:
        bx, by = XL + 1.05, 2.05
        b = F.f(kit.bed, bx, by, 90.0, up=True, size="single", blanket=blanket)
        if L.get("spread"):
            wk.spread(B, bx + 0.435, by, F2 + 0.515, 90.0, 1.05, 1.21, L["spread"], side=blanket)
        F.spot("bed_1", "bed", bx, by, 90.0, up=True, via=[(-1.9, 3.1)])
        ty = by + 0.75
        if second:
            F.f(kit.bed, XL + 1.05, 1.06, 90.0, up=True, size="single", blanket=second)
            F.spot("bed_2", "bed", XL + 1.05, 1.06, 90.0, up=True, via=[(-1.9, 3.1), (-1.0, 1.5)])
    F.thing("bed", "bed", (bx, by, F2 + 0.5), 90.0, height=0.5)
    F.f(kit.bedside_table, XL + 0.24, ty, 90.0, up=True)
    hk.photo_frame(B, "%s_photo" % F.v, XL + 0.24, ty, 90.0, z=F2)
    if wardrobe:
        wm, wh = L.get("wardrobe", (WOOD, 2.0))
        F.f(kit.wardrobe, UP_STUB[0], 1.25, 270.0, up=True, mat=wm, h=wh)
        hk.wardrobe_thing(B, "%s_wardrobe" % F.v, UP_STUB[0], 1.25, 270.0, z=F2)
    F.f(kit.curtains, (WIN_U[0][0] + WIN_U[0][1]) / 2, YF, 180.0, up=True, w=1.7, h=2.55, mat=curtains, open_=open_)
    lu = L["lamp_u"]
    at = lu[1].get("at", (0.35, 3.1))
    _hang(F, lu, at[0], at[1], C2)
    if at != (0.35, 3.1):
        _hang(F, ("opal", dict(light=False)), 0.35, 3.1, C2)
    return b


def _desk_room(F, typewriter=True, phone=False, papers=True, mat=WOOD, lamp=True):
    """A desk at the right upper window with its chair (the worker looks out); returns the desk's dict."""
    dx, dy = 1.9, 0.80
    d = F.f(kit.office_desk, dx, dy, 0.0, up=True, typewriter_on=typewriter, phone=phone, papers=papers, mat=mat, seed=F.rnd_seed)
    cx, cy, _, cyaw = d["chair"]
    c = F.f(kit.chair, cx, cy, cyaw, up=True)
    s = c["seats"][0]
    F.spot("desk", "desk_seat", s[0], s[1], s[3], up=True, via=[(-0.6, 3.2), (1.6, 2.6)])
    if lamp:
        kit.table_lamp(F.B, dx + 0.5, dy + 0.12, d["top"], 0.0)
    return d, c


# ------------------------------------------------------------------------------------------------ the ten homes
def clocks(F):
    """W2-D025: Bence Zhuravlyov, a watchmaker of 81 who still mends the street's clocks, and Milagros Colombo, who knits."""
    B = F.B
    _hall(F)
    t = _kitchen(F, STYLE[F.v][4])
    sm = kit.samovar(B, -1.75, 1.42, t["top"])
    F.thing("samovar", "machine", (-1.75, 1.3, t["top"] + 0.25), 270.0, what="samovar")
    _living(F, "CT_PlasterGreen", "rug_2", seats=2, armchair="CT_PlasterRed", tv_piece=False, sofa_x=0.25)
    # no television: a valve radio on a shelf, and the wall of clocks over the shoes
    sh = F.f(kit.wall_shelf, 0.15, YF, 180.0, w=0.9, zt=1.1, props=False)
    kit.radio(B, 0.15, YF + 0.12, sh["top"], 180.0)
    F.thing("radio", "machine", (0.15, YF + 0.3, FL + 1.25), 180.0, what="radio")
    for k, (yy, zz, r, face) in enumerate(((0.95, 1.75, 0.17, "clock_0"), (1.45, 2.15, 0.13, "clock_2"), (1.9, 1.7, 0.15, "clock_3"),
                                           (1.4, 1.45, 0.1, "clock_1"), (2.3, 2.1, 0.12, "clock_0"))):
        F.f(kit.wall_clock, XR, yy, 270.0, zc=zz, r=r, face=face)
    F.thing("wall", "board", (XR - 0.06, 1.6, FL + 1.8), 270.0, what="clock")
    # the long-case clock that stopped, in the nook's mouth, and her wool by the armchair
    F.f(grandfather_clock, NOOK_X, YB, 0.0)
    F.thing("longcase", "board", (NOOK_TX, YB - 0.42, FL + 1.5), 0.0, topic="longcase")
    F.f(basket, -1.0, 3.72, r=0.22, h=0.2, balls=("CT_PlasterRed", "CT_PlasterBlue", "CT_PlasterYellow"))
    F.thing("wool", "board", (-1.0, 3.72, FL + 0.3), 0.0, topic="wool")
    # upstairs: their bed, and his bench at the window: a desk with a lamp, tools, a clock in pieces
    _bedroom(F, "CT_PlasterRed", curtains="CT_PlasterYellow")
    d, _ = _desk_room(F, typewriter=False, papers=False, lamp=False)
    wk.work_lamp(B, 2.45, 0.62, d["top"], 230.0, light=True, lumens=650, colour="#EEF2FF", radius=3.0)
    kit.tools(B, 1.55, 0.72, d["top"], 15.0)
    watch_parts(B, 2.15, 0.85, d["top"], 10.0)
    F.thing("bench", "craft", (1.9, 0.9, F2 + 0.85), 180.0, what="watch_bench")
    F.f(kit.bookshelf, 2.45, YB, 0.0, up=True, w=1.6, topic="old", seed=4)
    F.thing("books", "shelf", (2.45, YB - 0.3, F2 + 1.2), 0.0, topic="clockwork")
    F.f(kit.wall_clock, XR, 2.4, 270.0, up=True, zc=1.9, r=0.2, face="clock_2")
    with B.dress("clocks_tea", hours=(16.0, 19.0)):
        dk.tea_in_holder(B, -1.3, 1.1, t["top"], seed=1)
        dk.tea_in_holder(B, -1.05, 1.5, t["top"], seed=2)
    with B.dress("clocks_specs", chance=0.6):
        dk.spectacles(B, 1.45, 0.95, d["top"], 30.0)
    with B.dress("clocks_knit", months=(10, 11, 12, 1, 2, 3)):
        dk.mitten_pair(B, -1.72, 3.05, FL + 0.46, 20.0, seed=3)


def bosun(F):
    """W2-D090: Tigran Gritsenko, 68, a retired boatswain, and his dog."""
    B = F.B
    _hall(F)
    F.f(kit.lifebuoy, XR, 2.0, 270.0, zc=1.75)
    F.thing("lifebuoy", "board", (XR - 0.1, 2.0, FL + 1.75), 270.0, topic="lifebuoy")
    t = _kitchen(F, STYLE[F.v][4], seats=(1, 0, 0, 1))
    _living(F, "CT_PlasterBlue", "rug_5", seats=2, armchair="CT_Leather", tv="screen_tv_sea", sofa_x=0.25)
    # the dog's basket by the armchair, the chewed ball in it
    F.f(basket, -1.0, 3.72, r=0.3, h=0.16, pad="CT_PlasterRed")
    F.thing("basket", "board", (-1.0, 3.72, FL + 0.25), 0.0, topic="dog_basket")
    # the chest under the landing, the ship in a bottle on it, a coil of rope
    ch = F.f(sea_chest, NOOK_X, 4.6, 0.0)
    bottle_ship(B, NOOK_X, 4.6, ch["top"], 0.0)
    F.thing("chest", "board", (NOOK_TX, 4.25, FL + 0.55), 0.0, topic="sea_chest")
    F.f(kit.rope_coil, XL + 0.45, 4.25 + 0.0, 0.0)
    F.f(knot_board, -0.6, YF, 180.0, zc=1.6)
    F.thing("knots", "board", (-0.5, YF + 0.08, FL + 1.6), 180.0, topic="knots")
    # upstairs: a narrow bunk like a berth, the chart of the coast, a spyglass at the window
    _bedroom(F, "CT_PlasterBlue", size="single", curtains="CT_PlasterBlue")
    F.f(kit.wall_map, XL, 3.3, 90.0, up=True, w=1.3, h=1.0, zc=1.6, name="map_coast")
    F.thing("chart", "board", (XL + 0.08, 3.3, F2 + 1.6), 90.0, topic="bosun_chart")
    sc = F.f(kit.telescope, 1.9, 1.15, 180.0, up=True)
    F.thing("spyglass", "machine", (1.9, 1.35, F2 + 1.4), 180.0, what="spyglass")
    F.spot("desk", "desk_seat", 1.9, 1.95, 180.0, up=True, via=[(-0.6, 3.2), (1.6, 2.9)])
    F.f(kit.bookshelf, 2.45, YB, 0.0, up=True, w=1.6, topic="old", seed=9)
    F.thing("books", "shelf", (2.45, YB - 0.3, F2 + 1.2), 0.0, topic="sea")
    F.f(kit.armchair, 2.85, 2.9, 250.0, up=True, mat="CT_PlasterGreen")
    F.f(kit.picture, XR, 1.9, 270.0, up=True, name="painting_sea_storm", w=0.9, zc=1.65)
    F.thing("picture", "board", (XR - 0.05, 1.9, F2 + 1.65), 270.0, topic="bosun_ship")
    with B.dress("bosun_ball", chance=0.7):
        ball(B, -0.55, 3.15, FL, 0.0)
    with B.dress("bosun_boots", weather=("rain", "wet", "snow")):
        dk.boots(B, 3.1, 1.45, FL, 95.0, kind="rubber", seed=5)
    with B.dress("bosun_tea", hours=(6.0, 9.0)):
        dk.tea_in_holder(B, -1.3, 1.15, t["top"], seed=4)
        dk.plate_crumbs(B, -1.55, 1.4, t["top"], seed=4)


def doctor(F):
    """W2-D100: Laszlo Szabo, 26, a doctor at the sanatorium, and his son Nigel, 8."""
    B = F.B
    _hall(F)
    F.f(kit.eye_chart, XR, 2.0, 270.0, zc=1.6)
    F.thing("chart", "board", (XR - 0.08, 2.0, FL + 1.6), 270.0, topic="home_eye_chart")
    F.thing("marks", "board", (STUB[0] - 0.03, 1.2, FL + 1.25), 270.0, topic="height_marks")
    for k in range(5):                                                           # pencil marks of a growing boy
        box(B.detail, "CT_Lacquer", STUB[0] - 0.003, STUB[0], 1.12, 1.26, FL + 1.02 + k * 0.06, FL + 1.024 + k * 0.06, faces="x")
    t = _kitchen(F, STYLE[F.v][4])
    _living(F, "CT_PlasterYellow", "rug_1", seats=3, tv="screen_tv_news")
    F.f(kit.bookshelf, -1.6, SY0, 0.0, w=1.0, h=1.6, levels=4, topic="encyclopaedia", seed=2)
    F.thing("books", "shelf", (-1.6, SY0 - 0.35, FL + 1.0), 0.0, topic="medicine")
    F.f(kit.first_aid_box, NOOK_TX, YB, 0.0, zc=1.6)
    F.thing("aid", "board", (NOOK_TX, YB - 0.72, FL + 1.5), 0.0, topic="home_aid")
    F.f(kit.washing_machine, NOOK_X, 4.7, 0.0)
    # upstairs: the father's bed; the boy's room: a bed, a desk with his nature diary, toys, a plane from the ceiling
    _bedroom(F, "CT_PlasterGreen", size="single", curtains="CT_PlasterGreen")
    F.f(kit.bed, XR - 0.5, 1.45, 180.0, up=True, size="single", blanket="CT_PlasterRed")
    wk.spread(B, XR - 0.5, 1.45 + 0.435, F2 + 0.515, 180.0, 1.05, 1.21, F.look["kid_spread"], side="CT_PlasterRed")
    F.spot("bed_2", "bed", XR - 0.5, 1.45, 180.0, up=True, via=[(-0.6, 3.2), (2.0, 3.0)])
    d = F.f(kit.school_desk, 1.3, 0.75, 180.0, up=True)
    F.thing("diary", "craft", (1.3, 0.95, F2 + 0.8), 180.0, what="nature_diary")
    F.spot("desk", "desk_seat", 1.05, 1.3, 180.0, up=True, via=[(-0.6, 3.2), (1.4, 2.6)])
    F.f(kit.toy_bin, 0.85, 3.2, 0.0, up=True, seed=3)
    F.f(kit.toy_house, 2.0, 3.45, 200.0, up=True)
    F.thing("toys", "board", (1.2, 3.3, F2 + 0.4), 0.0, topic="home_toys")
    F.f(kit.model_plane, 2.0, 2.3, 40.0, up=True, top_z=C2 - F2)
    F.thing("plane", "board", (2.0, 2.3, F2 + 1.9), 0.0, topic="model_plane")
    F.f(kit.poster, XR, 2.9, 270.0, up=True, name="kids_1", w=0.5, zc=1.5)
    F.f(kit.poster, UP_STUB[1], 1.3, 90.0, up=True, name="chart_birds", w=0.6, zc=1.55)
    F.f(kit.bookshelf, 2.45, YB, 0.0, up=True, w=1.6, h=1.4, levels=3, topic="kids", seed=6)
    F.thing("kids_books", "shelf", (2.45, YB - 0.3, F2 + 0.9), 0.0, topic="kids")
    with B.dress("doctor_bag", weekdays=(0, 1, 2, 3, 4), hours=(14.0, 21.5), months=(9, 10, 11, 12, 1, 2, 3, 4, 5)):
        dk.school_bag(B, 1.5, 1.85, FL, 20.0, seed=2)
    with B.dress("doctor_breakfast", hours=(7.0, 9.5)):
        dk.plate_crumbs(B, -1.6, 1.45, t["top"], seed=7)
        kit.cup(B, -1.25, 1.1, t["top"])
    with B.dress("doctor_sledge", weather=("snow",)):
        dk.sledge(B, 0.75, 1.0, FL, 5.0)


def toys(F):
    """W3-D016: Alesya Amada, 30, sews soft toys by day and sells them at the fair in the evening."""
    B = F.B
    _hall(F)
    t = _kitchen(F, STYLE[F.v][4], seats=(1, 0, 0, 1))
    so, ct = _living(F, "CT_PlasterRed", "rug_3", seats=2, tv_piece=False, sofa_x=0.25)
    teddy(B, 0.25, CT_Y, ct["top"], 5.0, eyes=False)
    F.thing("bear", "board", (0.25, CT_Y, ct["top"] + 0.2), 0.0, topic="bear")
    # her machine at the light, the bolts of cloth in the nook, the box for the fair by the door
    sw = F.f(kit.sewing_table, 0.2, 0.72, 180.0)
    F.thing("machine", "craft", (0.2, 0.9, FL + 0.85), 180.0, what="toy_sewing")
    c = F.f(kit.stool, 0.2, 1.3, 180.0)
    F.spot("desk", "desk_seat", 0.2, 1.3, 180.0, via=[(1.0, 2.2)])
    F.f(kit.shop_shelf, NOOK_X, YB, 0.0, w=0.9, h=1.9, goods="fabric", seed=3)
    F.thing("cloth", "board", (NOOK_TX, YB - 0.6, FL + 1.1), 0.0, topic="cloth")
    F.f(kit.cardboard_box, 3.05, 3.3, 10.0, w=0.5, d=0.4, h=0.35)
    teddy(B, 3.05, 3.3, FL + 0.35, 200.0, mat="CT_PlasterYellow", s=0.8)
    F.thing("box", "board", (3.0, 3.25, FL + 0.5), 270.0, topic="fair_box")
    # upstairs: her bed, and the shelf of finished ones, patterns pinned over the cutting table
    _bedroom(F, "CT_PlasterPink", size="single", curtains="CT_PlasterRed")
    F.f(kit.shop_shelf, 2.45, YB, 0.0, up=True, w=1.6, h=1.9, goods="toys", seed=5)
    F.thing("shelf", "board", (2.45, YB - 0.5, F2 + 1.2), 0.0, topic="toy_shelf")
    tb = F.f(kit.table, 1.9, 0.9, 0.0, up=True, w=1.4, d=0.8)
    kit.newspaper(B, 1.6, 0.9, tb["top"], 12.0, cellname="paper_drawing")
    kit.paint_jars(B, 2.35, 1.05, tb["top"], 0.0, n=3, seed=2)
    for k, cn in enumerate(("paper_drawing", "fabric_1", "fabric_5")):
        F.f(kit.poster, XR, 1.5 + k * 0.6, 270.0, up=True, name=cn, w=0.42, zc=1.55)
    F.thing("patterns", "board", (XR - 0.05, 2.1, F2 + 1.55), 270.0, topic="patterns")
    F.f(kit.toy_bin, 0.9, 3.3, 0.0, up=True, mat="CT_PlasterBlue", seed=8)
    with B.dress("toys_threads", chance=0.75):
        ball(B, 0.55, 0.7, FL + 0.75, 0.0, r=0.03, mat="CT_PlasterBlue")
        ball(B, 0.62, 0.8, FL + 0.75, 0.0, r=0.03, mat="CT_PlasterYellow")
    with B.dress("toys_fair_day", weekdays=(4, 5, 6), hours=(8.0, 16.0)):
        teddy(B, 1.75, 0.95, tb["top"], 190.0, mat="CT_PlasterPink", s=0.7)
        teddy(B, 2.05, 0.75, tb["top"], 170.0, mat="CT_WoodLight", s=0.7)
    with B.dress("toys_late", hours=(22.5, 2.0)):
        kit.cup(B, -1.2, 1.2, t["top"])
        dk.book_face_down(B, 0.3, CT_Y, ct["top"], 20.0, seed=1)


def photo(F):
    """W3-D074: Taras Owusu, 29, the photographer of the studio on the promenade; up before the sun for the light."""
    B = F.B
    _hall(F, mirror=False)
    F.f(kit.picture, STUB[1], 1.0, 90.0, name="painting_dunes", w=0.5, zc=1.5)
    t = _kitchen(F, STYLE[F.v][4], seats=(1, 0, 0, 1))
    so, ct = _living(F, "CT_PlasterGrey", "rug_6", seats=2, tv_piece=False, sofa_x=0.25)
    # prints drying across the room, the darkroom bench under the landing, the travel magazines on the low table
    print_line(B, -2.6, 2.3, 1.0, 3.0, FL + 2.25, ("painting_sea_calm", "painting_dunes", "painting_lighthouse", "painting_pines",
                                                    "painting_sea_night"))
    F.thing("line", "board", (-0.8, 2.65, FL + 2.0), 0.0, topic="print_line")
    F.f(darkroom_bench, NOOK_X, YB, 0.0, w=0.9)
    F.thing("trays", "craft", (NOOK_TX, YB - 0.75, FL + 0.95), 0.0, what="home_darkroom")
    kit.books_stack(B, 0.0, CT_Y, ct["top"], 20.0, n=3, seed=3)
    F.thing("mags", "shelf", (0.0, CT_Y, ct["top"] + 0.1), 0.0, topic="photo_mags")
    for k, cn in enumerate(("painting_portrait", "painting_sea_storm", "painting_still_life")):
        F.f(kit.picture, -0.55 + k * 0.62, YF, 180.0, name=cn, w=0.5, zc=1.6 + 0.12 * (k % 2), frame=LAQ)
    F.thing("wall", "board", (0.07, YF + 0.06, FL + 1.65), 180.0, topic="photo_wall")
    F.f(kit.wall_shelf, 0.15, YF, 180.0, w=1.2, zt=0.95, props=False)
    kit.radio(B, 0.15, YF + 0.12, FL + 0.95, 180.0)
    # upstairs: the bed, the big camera on its tripod aimed out of the window, a cabinet of negatives
    _bedroom(F, "CT_PlasterGrey", size="single", curtains="CT_PlasterGrey", open_=0.75)
    F.f(kit.camera_tripod, 1.9, 1.25, 180.0, up=True)
    F.thing("camera", "machine", (1.9, 1.45, F2 + 1.4), 180.0, what="home_camera")
    F.f(kit.filing_cabinet, 3.1, YB, 0.0, up=True, mat="CT_PlasterGrey")
    F.f(kit.filing_cabinet, 2.58, YB, 0.0, up=True, mat="CT_PlasterGrey")
    F.thing("negatives", "shelf", (2.84, YB - 0.75, F2 + 0.9), 0.0, topic="negatives")
    d = F.f(kit.table, 2.85, 2.5, 90.0, up=True, w=1.2, d=0.7)
    kit.newspaper(B, 2.85, 2.3, d["top"], 80.0, cellname="mag_3")
    kit.slide_projector(B, 2.85, 2.8, d["top"], 90.0)
    c = F.f(kit.chair, 2.2, 2.5, 270.0, up=True)
    F.spot("desk", "desk_seat", 2.2, 2.5, 270.0, up=True, via=[(-0.6, 3.2), (1.2, 2.9)])
    F.f(kit.picture, XR, 1.35, 270.0, up=True, name="painting_lighthouse", w=0.8, zc=1.65, frame=LAQ)
    F.thing("lighthouse", "board", (XR - 0.05, 1.35, F2 + 1.65), 270.0, topic="photo_lighthouse")
    with B.dress("photo_early", hours=(4.5, 7.5)):
        kit.cup(B, -1.2, 1.15, t["top"])
        thermos(B, -1.6, 1.45, t["top"])
    with B.dress("photo_film", chance=0.5):
        kit.cardboard_box(B, 0.45, CT_Y + 0.05, ct["top"], 15.0, w=0.12, d=0.09, h=0.05)
    with B.dress("photo_wet", weather=("rain", "wet")):
        dk.towel_hat(B, 2.9, 0.95, FL, seed=3)


def fisher(F):
    """W3-D103: Giuseppe Bautista, 58, out with the boats at four, home by noon, dominoes in the yard after."""
    B = F.B
    _hall(F, mirror=False)
    t = _kitchen(F, STYLE[F.v][4], seats=(1, 1, 0, 1))
    tackle_box(B, -1.75, 1.45, t["top"], 15.0)
    F.thing("tackle", "board", (-1.75, 1.45, t["top"] + 0.12), 270.0, topic="tackle")
    _living(F, "CT_PlasterGreen", "rug_4", seats=2, armchair="CT_PlasterBlue", tv="screen_tv_sea", sofa_x=0.25)
    # rods and waders under the landing, the tide table by the door, the net he is mending over the sofa's arm
    F.f(kit.rod_rack, XL + 0.6, YB, 0.0, w=1.0, n=5)
    F.thing("rods", "board", (XL + 0.6, YB - 0.35, FL + 1.3), 0.0, topic="home_rods")
    F.f(kit.crate, XL + 0.42, 4.35, 90.0, fill="CT_Aluminium")
    F.f(kit.poster, XR, 2.05, 270.0, name="chart_calendar", w=0.55, zc=1.55)
    F.thing("tides", "board", (XR - 0.05, 2.05, FL + 1.55), 270.0, topic="home_tides")
    F.f(kit.picture, -0.5, YF, 180.0, name="painting_sea_calm", w=0.7, zc=1.6)
    F.thing("catch", "board", (-0.4, YF + 0.06, FL + 1.6), 180.0, topic="big_catch")
    # upstairs: the bed, the table where the dominoes live, a chest, the oilskins
    _bedroom(F, "CT_PlasterBlue", size="single", curtains="CT_PlasterBlue", open_=0.2)
    tb = F.f(kit.table, 1.9, 1.6, 0.0, up=True, w=0.9, d=0.9)
    cs = kit.around_table(B, 1.9, 1.6, 0.9, 0.9, 0.0, z=F2, per_side=(1, 1, 0, 0))
    F.thing("dominoes", "play", (1.9, 1.6, tb["top"] + 0.05), 90.0, what="dominoes")
    s = cs[1]["seats"][0]
    F.spot("desk", "desk_seat", s[0], s[1], s[3], up=True, via=[(-0.6, 3.2), (1.2, 3.0)])
    dk.dominoes_left(B, 1.9, 1.6, tb["top"], 0.0, players=2, seed=4)
    F.f(sea_chest, 2.6, YB - 0.3, 0.0, up=True, w=1.0)
    F.thing("chest", "board", (2.6, YB - 0.65, F2 + 0.5), 0.0, topic="fisher_chest")
    F.f(kit.clothes_rail, 2.6, 3.55, 0.0, up=True, w=1.2, n=4, seed=4)
    F.f(kit.poster, XR, 1.6, 270.0, up=True, name="map_coast", w=0.9, zc=1.6)
    F.thing("map", "board", (XR - 0.05, 1.6, F2 + 1.6), 270.0, topic="fishing_grounds")
    with B.dress("fisher_drying", months=(8, 9, 10, 11)):
        fish_line(B, XL + 0.7, 1.75, XL + 0.7, 3.85, FL + 2.3, n=7)
    with B.dress("fisher_boots", hours=(11.0, 20.0)):
        dk.boots(B, 2.8, 1.85, FL, 85.0, kind="rubber", seed=6)
    with B.dress("fisher_soup", hours=(11.5, 13.5)):
        kit.plates(B, -1.65, 1.4, t["top"], n=1)
        kit.cup(B, -1.35, 1.52, t["top"], saucer=False)


def writer(F):
    """W4-D034: Aino Virtanen, 36, writes for the town paper and for herself, and her son Yannis, 10."""
    B = F.B
    _hall(F)
    t = _kitchen(F, STYLE[F.v][4])
    for k, cn in enumerate(("kids_0", "kids_2", "kids_3")):
        F.f(kit.poster, STUB[0], 0.75 + k * 0.32, 270.0, name=cn, w=0.26, zc=1.25 + 0.2 * (k % 2))
    F.thing("drawings", "board", (STUB[0] - 0.05, 1.05, FL + 1.35), 270.0, topic="home_drawings")
    so, ct = _living(F, "CT_PlasterYellow", "rug_0", seats=3, tv="screen_tv_news")
    F.f(kit.bookshelf, -1.6, SY0, 0.0, w=1.0, h=2.0, topic="paperback", seed=11)
    F.thing("books", "shelf", (-1.6, SY0 - 0.35, FL + 1.2), 0.0, topic="poetry")
    kit.chess_set(B, 0.1, CT_Y, ct["top"], 0.0, board=0.36, seed=3)
    F.thing("chess", "play", (0.1, CT_Y, ct["top"] + 0.08), 0.0, what="chess")
    F.f(kit.wardrobe, XL + 0.55, YB, 0.0)
    hk.wardrobe_thing(B, "writer_coats", XL + 0.55, YB, 0.0, z=FL)
    # upstairs: two beds in the bedroom (hers and the boy's), the study: the typewriter at the window, drafts on the wall
    _bedroom(F, "CT_PlasterGreen", size="single", second="CT_PlasterRed", wardrobe=False, curtains="CT_PlasterGreen")
    d, c = _desk_room(F)
    B.lamp((2.4, 0.92, d["top"] + 0.33), lumens=520, colour="#FFC27E", kind="public", radius=3.8, fixture=False)
    F.thing("typewriter", "craft", (1.8, 0.95, F2 + 0.9), 180.0, what="typewriter")
    F.f(paper_basket, 2.9, 0.85, up=True)
    paper_ball(B, 2.6, 1.3, F2, 0.0)
    paper_ball(B, 2.95, 1.45, F2, 40.0)
    F.thing("basket", "board", (2.9, 0.95, F2 + 0.35), 180.0, topic="drafts_basket")
    for k in range(4):
        F.f(kit.poster, XR, 1.9 + k * 0.42, 270.0, up=True, name="paper_typed", w=0.3, zc=1.6 - 0.05 * (k % 2))
    F.thing("drafts", "board", (XR - 0.05, 2.5, F2 + 1.6), 270.0, topic="drafts")
    F.f(kit.bookshelf, 2.0, YB, 0.0, up=True, w=0.9, topic="library", seed=2)
    F.f(kit.bookshelf, 2.95, YB, 0.0, up=True, w=0.9, topic="collected", seed=5)
    F.thing("library", "shelf", (2.45, YB - 0.35, F2 + 1.2), 0.0, topic="local")
    F.f(kit.wardrobe, UP_STUB[0], 1.25, 270.0, up=True)
    hk.wardrobe_thing(B, "writer_wardrobe", UP_STUB[0], 1.25, 270.0, z=F2)
    with B.dress("writer_night", hours=(21.0, 1.0)):
        kit.cup(B, 1.35, 0.95, d["top"])
        kit.newspaper(B, 2.35, 0.7, d["top"], 10.0, cellname="paper_typed")
    with B.dress("writer_bag", weekdays=(0, 1, 2, 3, 4), hours=(14.0, 21.5), months=(9, 10, 11, 12, 1, 2, 3, 4, 5)):
        dk.school_bag(B, 1.5, 1.85, FL, 15.0, seed=5)
        dk.exercise_books(B, -1.7, 1.2, t["top"], 10.0, seed=2)
    with B.dress("writer_paper", hours=(7.0, 12.0), chance=0.8):
        kit.newspaper(B, -1.2, 1.45, t["top"], 8.0, cellname="news_0")


def piano(F):
    """W4-D066: Maarja Haile, 33, a musician: lessons at home in the afternoon, the club's stage in the evening."""
    B = F.B
    _hall(F)
    t = _kitchen(F, STYLE[F.v][4], seats=(1, 0, 0, 1))
    so, ct = _living(F, "CT_PlasterPink", "rug_7", seats=2, tv_piece=False, sofa_x=0.25)
    # the upright on the front wall, its stool, the metronome and the pupils' jar on its lid
    pn = F.f(kit.piano, 0.17, YF + 0.01, 180.0)
    F.thing("piano", "play", (0.17, YF + 0.5, FL + 0.8), 180.0, what="piano")
    st = F.f(kit.stool, 0.17, YF + 0.98, 180.0, h=0.48)
    F.spot("desk", "desk_seat", 0.17, YF + 0.98, 180.0, via=[(1.0, 2.2)])
    wk.lace_runner(B, 0.17, YF + 0.17, pn["top"] + 0.001, 180.0, w=1.25, d=0.26)
    metronome(B, -0.35, YF + 0.17, pn["top"], 180.0)
    F.thing("metronome", "machine", (-0.35, YF + 0.3, pn["top"] + 0.1), 180.0, what="metronome")
    glass_jar(B, 0.7, YF + 0.17, pn["top"], 0.0, fill=0.0)
    F.thing("jar", "board", (0.7, YF + 0.3, pn["top"] + 0.1), 180.0, topic="sweet_jar")
    F.f(kit.poster, XR, 2.05, 270.0, name="chart_calendar", w=0.5, zc=1.55)
    F.thing("lessons", "board", (XR - 0.05, 2.05, FL + 1.55), 270.0, topic="lessons")
    F.f(kit.bookshelf, XL + 0.55, YB, 0.0, w=0.9, h=1.9, topic="collected", seed=8)
    F.thing("scores", "shelf", (XL + 0.55, YB - 0.4, FL + 1.1), 0.0, topic="music")
    # upstairs: the bed; the practice room: a stand, the record player, the concert poster
    _bedroom(F, "CT_PlasterYellow", size="single", curtains="CT_PlasterPink")
    F.f(music_stand, 1.9, 1.3, 180.0, up=True)
    F.thing("stand", "board", (1.9, 1.45, F2 + 1.3), 180.0, topic="music_stand")
    sh = F.f(kit.wall_shelf, XR, 2.3, 270.0, up=True, w=1.0, zt=0.9, props=False)
    kit.record_player(B, XR - 0.14, 2.3, F2 + 0.9, 270.0)
    F.thing("records", "machine", (XR - 0.3, 2.3, F2 + 1.0), 270.0, what="record_player")
    F.f(kit.poster, XR, 1.2, 270.0, up=True, name="poster_cons_1", w=0.6, zc=1.6)
    F.thing("poster", "board", (XR - 0.05, 1.2, F2 + 1.6), 270.0, topic="concert_poster")
    a = F.f(kit.armchair, 2.75, 3.5, 300.0, up=True, mat="CT_PlasterPink")
    s = a["seats"][0]
    F.spot("armchair", "armchair", s[0], s[1], s[3], up=True, via=[(-0.6, 3.2), (1.5, 3.2)])
    F.f(kit.bookshelf, 2.45, YB, 0.0, up=True, w=1.6, h=1.2, levels=3, topic="modern", seed=3)
    with B.dress("piano_lesson", weekdays=(0, 1, 2, 3, 4), hours=(15.0, 18.0), months=(9, 10, 11, 12, 1, 2, 3, 4, 5)):
        dk.school_bag(B, 1.0, 1.9, FL, 30.0, seed=7)
        dk.sheet_music(B, 0.25, CT_Y, ct["top"], 10.0, seed=2)
    with B.dress("piano_flowers", phase=(7, 0, 4)):
        kit.vase(B, -1.45, 1.3, t["top"], 0.0, seed=5)
    with B.dress("piano_wilted", phase=(7, 4, 7)):
        dk.vase_wilted(B, -1.45, 1.3, t["top"], 0.0, seed=5)
    with B.dress("piano_morning", hours=(5.5, 8.0)):
        kit.cup(B, -1.15, 1.1, t["top"])


def coder(F):
    """W5-D013: Kaveh Lefevre, 57, a programmer who works from home, and Lan Lefevre, 60, a researcher at the Academgorodok."""
    B = F.B
    _hall(F)
    t = _kitchen(F, STYLE[F.v][4])
    so, ct = _living(F, "CT_PlasterGrey", "rug_1", seats=3, armchair="CT_PlasterGreen", tv="screen_tv_test")
    ch = F.f(kit.chess_table, NOOK_X + 0.1, 4.6, 0.0)
    F.thing("chess", "play", (NOOK_X + 0.1, 4.6, FL + 0.8), 0.0, what="chess")
    F.f(kit.poster, XR, 2.05, 270.0, name="chart_periodic", w=0.7, zc=1.6)
    # her plants on the sill side, his science magazines by the sofa
    F.f(kit.plant, -2.6, 0.72, kind="monstera", pot="CT_PlasterGreen", h=1.2, seed=3)
    F.f(kit.plant, 0.82, 0.68, kind="fern", pot="CT_PlasterYellow", h=0.7, seed=5)
    F.thing("plants", "board", (0.82, 0.95, FL + 0.6), 180.0, topic="home_plants")
    F.f(kit.magazine_rack, -1.6, SY0, 0.0, w=0.9, seed=4)
    F.thing("mags", "shelf", (-1.6, SY0 - 0.4, FL + 0.9), 0.0, topic="coder_mags")
    # upstairs: the bed; the machine room: a terminal on the desk, a printout down its back, the card cabinets
    _bedroom(F, "CT_PlasterGrey", curtains="CT_PlasterGreen")
    d, c = _desk_room(F, typewriter=False, papers=True)
    terminal(B, 1.75, 0.72, d["top"], 180.0)
    F.thing("terminal", "machine", (1.75, 1.0, F2 + 0.95), 180.0, what="terminal")
    listing(B, 2.75, 0.62, F2, 90.0, w=0.28, top=0.0)
    F.f(kit.card_catalogue, 3.0, YB - 0.24, 0.0, up=True, cols=4, rows=6)
    F.thing("cards", "board", (3.0, YB - 0.6, F2 + 0.9), 0.0, topic="punch_cards")
    F.f(kit.bookshelf, 2.0, YB, 0.0, up=True, w=0.9, topic="encyclopaedia", seed=7)
    F.thing("books", "shelf", (2.0, YB - 0.35, F2 + 1.2), 0.0, topic="science")
    F.f(kit.poster, XR, 2.1, 270.0, up=True, name="paper_drawing", w=0.8, zc=1.6)
    F.thing("flowchart", "board", (XR - 0.05, 2.1, F2 + 1.6), 270.0, topic="flowchart")
    F.f(kit.filing_cabinet, XR - 0.32, 3.2, 270.0, up=True)
    with B.dress("coder_coffee", hours=(5.0, 9.0)):
        kit.cup(B, 1.25, 0.95, d["top"])
    with B.dress("coder_cards", chance=0.6):
        kit.cardboard_box(B, 1.0, 1.25, F2, 30.0, w=0.36, d=0.2, h=0.12)
    with B.dress("coder_paper", hours=(7.0, 13.0), chance=0.8):
        kit.newspaper(B, -1.25, 1.42, t["top"], 5.0, cellname="news_1")


def keeper(F):
    """W5-D068: Arkady Kobayashi, 53, the lighthouse's night keeper (asleep by day), and Zeynep Kobayashi, 47, a musician
    who goes to watch the starlings."""
    B = F.B
    _hall(F, mirror=False)
    F.f(barometer, XR, 2.0, 270.0, zc=1.6)
    F.thing("barometer", "board", (XR - 0.08, 2.0, FL + 1.6), 270.0, topic="home_barometer")
    t = _kitchen(F, STYLE[F.v][4])
    thermos(B, XL + 0.3, KITCHEN_Y - 0.95, FL + 0.9, 0.0)
    F.thing("thermos", "board", (XL + 0.55, KITCHEN_Y - 0.95, FL + 1.05), 90.0, topic="thermos")
    so, ct = _living(F, "CT_PlasterBlue", "rug_2", seats=3, armchair="CT_PlasterYellow", tv_piece=False)
    # the lighthouse over the sideboard, the coast's chart, her violin case and the stand
    F.f(kit.picture, 0.15, YF, 180.0, name="painting_lighthouse", w=0.9, zc=1.65)
    F.thing("lighthouse", "board", (0.15, YF + 0.06, FL + 1.65), 180.0, topic="keeper_lighthouse")
    sh = F.f(kit.wall_shelf, 0.15, YF, 180.0, w=1.2, zt=0.95, props=False)
    kit.radio(B, -0.1, YF + 0.12, FL + 0.95, 180.0)
    kit.books_stack(B, 0.5, YF + 0.12, FL + 0.95, 180.0, n=3, seed=2)
    F.thing("log", "shelf", (0.5, YF + 0.25, FL + 1.05), 180.0, topic="keeper_copy")
    c = F.f(sea_chest, NOOK_X, 4.6, 0.0, w=0.9, mat=WOODL)
    violin_case(B, NOOK_X, 4.6, c["top"], 0.0)
    F.thing("violin", "board", (NOOK_TX, 4.25, FL + 0.65), 0.0, topic="violin")
    # upstairs: the dark bedroom (the curtains drawn by day); her room: a stand, the feeder she is making, the notebook
    _bedroom(F, "CT_PlasterBlue", curtains="CT_Lacquer", open_=0.06)
    F.thing("curtains", "board", ((WIN_U[0][0] + WIN_U[0][1]) / 2, YF + 0.25, F2 + 1.5), 180.0, topic="dark_curtains")
    F.f(music_stand, 2.6, 2.7, 250.0, up=True)
    tb = F.f(kit.table, 1.9, 0.9, 0.0, up=True, w=1.3, d=0.75)
    kit.bird_feeder(B, 2.2, 0.85, tb["top"], 20.0, kind="hang", top_z=0.63)
    kit.tools(B, 1.55, 0.8, tb["top"], 200.0)
    F.thing("feeder", "craft", (2.1, 1.0, tb["top"] + 0.15), 180.0, what="home_feeder")
    cc = F.f(kit.chair, 1.9, 1.6, 0.0, up=True)
    F.spot("desk", "desk_seat", 1.9, 1.6, 0.0, up=True, via=[(-0.6, 3.2), (1.5, 2.8)])
    F.f(kit.poster, XR, 1.5, 270.0, up=True, name="poster_birds_1", w=0.6, zc=1.6)
    F.thing("starlings", "board", (XR - 0.05, 1.5, F2 + 1.6), 270.0, topic="starlings")
    F.f(kit.bookshelf, 2.45, YB, 0.0, up=True, w=1.6, topic="library", seed=12)
    F.thing("books", "shelf", (2.45, YB - 0.35, F2 + 1.2), 0.0, topic="birds")
    with B.dress("keeper_supper", hours=(22.5, 0.5)):
        kit.plates(B, -1.6, 1.4, t["top"], n=1)
        dk.tea_in_holder(B, -1.25, 1.15, t["top"], seed=6)
    with B.dress("keeper_boots", hours=(7.0, 23.5)):
        dk.boots(B, 2.8, 1.85, FL, 85.0, kind="rubber", seed=8)
    with B.dress("keeper_feed", months=(10, 11, 12, 1, 2, 3)):
        kit.sack(B, 1.1, 0.75, F2, 10.0)


# ------------------------------------------------------------------------------------------------ the owners' traces
# (the round-6 look pass: decor only, no thing, spot or way moves; floor pieces stay off the residents' ways)
def _worn(F, pts, up=False, w=0.5, mat=WOODL, seed=0):
    """A worn path on the floor finish along floor points pts (the varnish or the paint walked off)."""
    wk.path(F.B.detail, mat, pts, F.z(up) + FIN + 0.002, w=w, seed=seed)


def _blobs(F, mat, pts, up=False, r=(0.08, 0.05), seed=0, dz=0.002):
    for k, (x, y) in enumerate(pts):
        wk.blob(F.B.detail, mat, x, y, F.z(up) + FIN + dz, r[0], r[1], n=7, seed=seed + k, yaw=37.0 * k)


def _faded(F, x, y, zc, w, h, mat, yaw):
    """A paler patch on the paper where a frame hung for years (yaw: the wall's facing)."""
    p = kit._P(F.B, x, y, FL, yaw, "faded_patch")
    p.kind = "wall"
    p.box(mat, -w / 2, w / 2, -0.007, -0.006, zc - h / 2, zc + h / 2, f="y")
    p.done()


def _life_clocks(F):
    B = F.B
    _worn(F, [(2.0, 0.55), (1.6, 2.4), (0.7, 2.95), (-0.9, 2.75), (-1.5, 3.0)], w=0.5, seed=3)
    _faded(F, XL, 1.05, 1.95, 0.42, 0.55, "CT_PlasterGreen", 90.0)
    wk.wall_rug(B, XL, 1.5, F2, 90.0, zc=1.75, w=1.9, h=1.25, cell="rug_4")
    wk.slippers(B, -1.05, 1.0, F2 + FIN, 80.0, mat="CT_PlasterRed")


def _life_bosun(F):
    B = F.B
    _worn(F, [(2.0, 0.55), (1.3, 2.6), (-0.6, 3.1), (-1.0, 3.55)], w=0.45, mat=WOOD, seed=5)
    p = kit._P(B, -1.45, 3.98, FL + FIN, 0.0, "dog_bowl")               # the dog's bowl by its basket
    p.kind = "prop"
    p.lathe("CT_Aluminium", 0, 0, [(0.09, 0.0), (0.11, 0.06), (0.1, 0.06), (0.075, 0.012), (0.0, 0.012)], 10)
    p.done()
    wk.ship_model(B, 2.45, YB - 0.16, F2 + 2.0, 0.0)
    wk.photo_wall(B, -0.45, YF, F2, 180.0, zc=1.75, n=4, seed=21, w=0.6)
    wk.slippers(B, -1.1, 2.2, F2 + FIN, 90.0, mat="CT_PlasterBlue")
    wk.clock_only(B, -0.6, YF, FL, 180.0, zc=2.35, r=0.13, face="clock_1")
    F.f(kit.rug, -2.4, 2.95, 0.0, up=True, w=1.2, d=0.6, name="rug_5", dz=FIN)


def _life_doctor(F):
    B = F.B
    F.f(kit.rug, 0.95, 1.95, 0.0, up=True, w=0.85, round=True, name="rug_round_1", dz=FIN)
    F.f(kit.poster, UP_STUB[1], 1.95, 90.0, up=True, name="kids_0", w=0.38, zc=1.3)
    F.f(kit.poster, 0.75, YF, 180.0, up=True, name="kids_2", w=0.4, zc=1.45)
    wk.cardigan(B, -1.45, 0.52, FL + 0.82, 180.0, mat="CT_TileWhite", w=0.42, hang=0.55)      # his white coat on a chair
    wk.pot_plant(B, -1.1, 0.38, WIN_G[2] + 0.005, 0.0, pot="CT_PlasterBlue", kind="geranium", seed=2, leaf="CT_PlasterGreen")
    wk.pot_plant(B, -2.1, 0.38, WIN_G[2] + 0.005, 0.0, pot="CT_TileWhite", kind="tuft", seed=5, leaf="CT_PlasterGreen")
    wk.slippers(B, -1.1, 2.2, F2 + FIN, 90.0, mat="CT_PlasterGrey")
    ball(B, 3.15, 3.75, F2 + FIN, 0.0, r=0.09, mat="CT_PlasterBlue")
    wk.wall_calendar(B, XL, 1.0, FL, 90.0, zc=1.7, cell="paper_typed", head="CT_PlasterBlue")


def _life_toys(F):
    B = F.B
    _blobs(F, "CT_PlasterPink", [(0.6, 1.25), (-0.15, 1.5), (0.75, 1.6)], r=(0.06, 0.035), seed=4)
    _blobs(F, "CT_PlasterBlue", [(0.35, 1.7), (-0.3, 1.15)], r=(0.05, 0.03), seed=9)
    _blobs(F, "CT_PlasterYellow", [(1.0, 1.35)], r=(0.06, 0.03), seed=12)
    teddy(B, XL + 0.35, 2.15, F2 + 0.58, 90.0, mat="CT_PlasterPink", s=0.8)
    wk.slippers(B, -1.15, 2.6, F2 + FIN, 100.0, mat="CT_PlasterRed")


def _life_photo(F):
    B = F.B
    # chemical stains under the darkroom bench, a box of paper, prints drying on the bedroom wall in black frames
    _blobs(F, "CT_ConcreteDark", [(NOOK_X - 0.2, 4.55), (NOOK_X + 0.25, 4.7), (NOOK_X + 0.05, 4.3)], r=(0.1, 0.06), seed=2)
    kit.cardboard_box(B, NOOK_X + 0.65, 4.75, FL, 10.0, w=0.35, d=0.3, h=0.22)
    F.f(kit.picture, XL, 1.55, 90.0, up=True, name="painting_pines", w=0.7, zc=1.75, frame=LAQ)
    F.f(kit.picture, -0.45, YF, 180.0, up=True, name="painting_sea_night", w=0.5, zc=1.7, frame=LAQ)
    F.f(kit.picture, UP_STUB[1], 1.6, 90.0, up=True, name="painting_abstract", w=0.55, zc=1.65, frame=LAQ)
    print_line(B, 0.55, 2.2, 3.3, 2.2, F2 + 2.15, ("painting_portrait", "painting_still_life", "painting_dunes", "painting_sea_calm"),
               sag=0.08)
    kit.newspaper(B, -2.0, 1.9, F2 + 0.52, 40.0, cellname="mag_5")
    wk.slippers(B, -1.15, 2.6, F2 + FIN, 100.0, mat="CT_PlasterGrey")


def _life_fisher(F):
    B = F.B
    # salt dried on the boards by the door and up to the kitchen, the oilskin on the hall's stub, the mended net upstairs
    _blobs(F, "CT_PlasterGrey", [(2.15, 0.75), (1.75, 1.05), (2.25, 1.4), (1.9, 1.85), (1.55, 2.2), (2.3, 2.6)], r=(0.07, 0.045), seed=6)
    _worn(F, [(2.0, 0.55), (1.2, 2.6), (-0.6, 2.5), (-1.3, 2.0)], w=0.5, mat="CT_PlasterGrey", seed=8)
    wk.cardigan(B, STUB[1] + 0.02, 1.15, FL + 1.75, 90.0, mat="CT_PlasterYellow", w=0.5, hang=0.95)
    wk.net_wall(B, XL, 2.9, F2, 90.0, w=1.0, h=0.9, zt=2.25, mat="CT_PlasterGreen", floats="CT_PlasterRed", cell=0.2, seed=3)
    wk.slippers(B, -1.15, 2.6, F2 + FIN, 100.0, mat="CT_Leather")


def _life_writer(F):
    B = F.B
    _worn(F, [(-0.6, 3.2), (1.0, 2.3), (1.7, 1.5)], up=True, w=0.45, mat=WOOD, seed=4)
    wk.stacked_paper(B, 1.0, 0.65, F2 + FIN, 20.0, n=7, seed=3)
    kit.books_stack(B, -1.25, 3.5, FL + FIN, 30.0, n=5, seed=8)
    F.f(kit.poster, XR, 3.6, 270.0, up=True, name="news_0", w=0.32, zc=1.55)
    F.f(kit.poster, XR, 1.35, 270.0, up=True, name="news_1", w=0.32, zc=1.7)
    wk.book_open(B, XL + 0.7, 1.2, F2 + 0.52, 80.0, cover="CT_PlasterRed")
    wk.slippers(B, -1.15, 2.6, F2 + FIN, 100.0, mat="CT_PlasterGreen")


def _life_piano(F):
    B = F.B
    # the rug at the piano, worn pale where the stool stands and her feet work the pedals
    F.f(kit.rug, 0.17, 1.25, 0.0, w=1.4, d=0.85, name="rug_1", dz=FIN)
    wk.blob(B.detail, "CT_PlasterPink", 0.17, 1.18, FL + FIN + 0.0085, 0.38, 0.22, n=9, seed=4)
    wk.photo_wall(B, -0.45, YF, F2, 180.0, zc=1.75, n=5, seed=31, w=0.6)
    wk.slippers(B, -1.15, 2.6, F2 + FIN, 100.0, mat="CT_PlasterPink")


def _life_coder(F):
    B = F.B
    # cables over the floor from his desk, coffee cups, her plants on the sills
    for pts in ([(2.1, 0.55), (2.6, 0.75), (3.4, 0.75)], [(1.6, 0.55), (1.2, 0.95), (0.45, 1.0), (0.45, 0.45)]):
        wk.path(B.detail, "CT_Lacquer", pts, F2 + FIN + 0.002, w=0.016, seed=1)
    wk.path(B.detail, "CT_Lacquer", [(0.45, 0.62), (0.45, 1.3), (1.15, 1.35)], FL + FIN + 0.002, w=0.014, seed=2)
    wk.mug(B, 2.35, 0.62, F2 + 0.75, 0.0, mat="CT_PlasterYellow")
    wk.mug(B, 1.3, 0.62, F2 + 0.75, 0.0, mat="CT_TileWhite")
    for k, x in enumerate((-2.2, -1.75, -1.3)):
        wk.pot_plant(B, x, 0.37, WIN_G[2] + 0.005, 0.0, pot=("CT_PlasterRed", "CT_TileWhite", "CT_PlasterYellow")[k],
                     kind=("cactus", "tuft", "cactus")[k], seed=k)
    for k, x in enumerate((-2.15, -1.2)):
        wk.pot_plant(B, x, 0.37, WIN_U[0][2] + 0.005, 0.0, pot="CT_PlasterRed", kind=("tuft", "cactus")[k], seed=4 + k)
    wk.stacked_paper(B, 1.0, 1.65, F2 + FIN, 15.0, n=6, cover=("CT_Paper", "CT_Paper", "CT_PlasterBlue"), seed=5)


def _life_keeper(F):
    B = F.B
    # boot marks from the door to the stair (he comes in at dawn), his oilskin, the blue night bedroom
    for k in range(7):
        t = k / 6
        x, y = 2.0 + 0.6 * t, 0.7 + 3.0 * t
        for s in (-1, 1):
            wk.blob(B.detail, "CT_ConcreteDark", x + s * 0.09, y + 0.12 * s + (k % 2) * 0.1, FL + FIN + 0.002, 0.05, 0.11, n=6,
                    seed=k * 2 + (s > 0), yaw=8.0)
    wk.cardigan(B, STUB[1] + 0.02, 1.15, FL + 1.75, 90.0, mat="CT_PlasterYellow", w=0.5, hang=0.95)
    wk.photo_wall(B, -0.45, YF, F2, 180.0, zc=1.75, n=4, seed=41, w=0.6)
    wk.clock_only(B, XL, 3.0, F2, 90.0, zc=2.0, r=0.14, face="clock_2")
    wk.slippers(B, -1.15, 2.6, F2 + FIN, 100.0, mat="CT_PlasterBlue")
    F.f(kit.rug, -2.0, 2.9, 0.0, up=True, w=1.1, d=0.5, name="rug_7", dz=FIN)


LIFE = {"clocks": _life_clocks, "bosun": _life_bosun, "doctor": _life_doctor, "toys": _life_toys, "photo": _life_photo,
        "fisher": _life_fisher, "writer": _life_writer, "piano": _life_piano, "coder": _life_coder, "keeper": _life_keeper}


HOMES = {"clocks": clocks, "bosun": bosun, "doctor": doctor, "toys": toys, "photo": photo, "fisher": fisher, "writer": writer,
         "piano": piano, "coder": coder, "keeper": keeper}


def build(B):
    wall1, wall2, floor1, floor2, _front = STYLE[VARIANT]
    _shell(B, wall1, wall2, floor1, floor2)
    _ways(B)
    F = _Flat(B, VARIANT)
    _surfaces(F)
    HOMES[VARIANT](F)
    LIFE[VARIANT](F)
    B.note("wall flat, variant %s: placed at the wall dwelling whose plan variant is %s (city_plan.WALL_FLATS)" % (VARIANT, VARIANT))
    if os.environ.get("KIT_CHECK"):
        # the resident's spots are the seats themselves, and the wet doormat is meant to lie in the doorway
        print("KITCHECK", VARIANT, [w for w in kit.check(B) if not w.startswith("spot ") and "doormat_wet" not in w])
