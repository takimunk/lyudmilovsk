# Public spaces

The places where the town comes out: the promenade along the sea, the beach, the pier, **Sun Square** with its
fountain and stage, the **seaside park** with its pond and playground, the **fair**, and the old stair up to the
club. They furnish the town plan ([../city_plan.md](../city_plan.md), `Content/City/city_plan.json`): the plan's
lead builds the ground, the terraces' walls, their stairs, the seawall and the pier deck (`tools/city_mesh.py`);
this part lays the paving, the benches, the lamps, the railings, the fountain, the planting and the furniture.

## Where it comes from

    python3 tools/public_spaces.py              # -> Content/City/public_spaces.json + PeopleData/town_plan.json "spots"
    python3 tools/public_spaces.py --png p.png  # a plan drawing (not committed)

`tools/public_spaces.py` reads the plan (plots, spots, wall bays, links, terraces; `city_plan.py`'s
`to_map`/`wall_s`/`seaward_yaw`) and writes one layout. Rerun it after the plan changes: nothing is hand-placed. Heights on the beach and the rills come
from the built ground (`Saved/World/terrain_out.bin`, gitignored: build the terrain or copy it in first); without it the
script warns loudly and falls back to the macro shape, and `--strict` refuses to write.
Frames: the plan's terrace frame `(s, y)` (metres inland from the high-water line, map Y) for laying out; the JSON is
in Unreal metres, yaw in Unreal degrees (0 = +x = the sea, 90 = north).

The game builds it at play start (`ULyudPublicSpotsSubsystem` spawns `ALyudPublicSpaces` in Lvl_Scene01); nothing is
saved in the level, so a scene rebuild doesn't need to know it.

## What is where

| Place | Where (plan) | What |
|---|---|---|
| Promenade | T0 (-39.5), s 25 (seawall) .. W1 (s ~70), the whole town's length | pale concrete slabs with a granite band at s 44..47; maples in iron grates down the band every 20 m, each at a granite cross (a 1.2 m band of setts across both walks, stopping short of kiosks and stair feet: the embankment's bays); tall globe lamps by the sea every 30 m and a second row by the town; the plan's 26 benches (S-BENCH-P*) backs to W1, more by the sea (S-BENCH-R*); bins; no railing on the seawall: its 0.45 m kerb (the lead's) is the parapet and a seat |
| Beach | B, Y 600..1400 | striped umbrellas with two loungers each, two rows (June-August only); changing booths by every other flight of sea steps (all year) |
| Pier | the lead's deck on the axis Y 905 | railings on its edge kerbs and round the head, the lamps' lights and benches down the deck, benches round the head (its middle is the lighthouse's); the lamp standards, fenders, ladders, bollards, boats and the fishermen's gear are the lighthouse building's: [harbour.md](harbour.md) |
| Sun Square | P-SQUARE (T1, s 95..205, Y 840..970) | slab paving with **the Sun** laid in granite over it: setts in five concentric courses round the fountain out to 15.5 m, twelve rays (1.8 m narrowing to 0.6) out between the ring's benches to a granite frame round the open square (by the sea, before the stage, inside the tree rows), a granite ring at 32 m tying them; round the **Sun fountain** (an 18 m basin whose rim is a bench for 24, a two-tier centrepiece with a gilded sun); 12 benches facing it, 8 lamps round it, 4 round flowerbeds; maples and benches along both sides; the **stage** with a concrete shell on the east side, facing the sea |
| Seaside park | P-PARK (T1, s 195..315, Y 1070..1370) | a gravel loop, a maple avenue down the middle, cross paths; the **pond** (an oval in a granite kerb, frozen mid-December to mid-March); the **playground** (sand pit, swings, slide, climbing dome, seesaw on a rubber floor); birch, rowan and apple groups; a privet hedge on the fair's side, spiraea, two flowerbeds; park lamps and benches along the paths |
| Fair | P-FAIR (T1, s 105..175, Y 1135..1285), under the buildings thread's wave canopy | slab paving, two rows of striped stalls across a lane and a third row facing the promenade, a carousel, lamps, benches |
| Sanatorium grounds | T5 (-8), W5's edge (s 830) .. P-SANATORIUM, Y 1205..1325 (round 13) | `sanatorium_grounds`: a gravel walk along the terrace's edge inland of W5's block (s 841.6) from the head of ST-W5-09 to ST-W5-10, six benches on its sea side looking over the town (S-BENCH-SAN01..06), bins, park lamps; an allée of ten maples on the building's axis to a 16 x 16 m slab forecourt under the balcony tips (benches along it and on it); Scots pines at the walk's ends, birches outside the procedures wing and the dining side, two spruces behind the ring, nine small rowans, birches and apples round the courtyard's fountain (the building's old box trees are gone). Inside the plot only clear of the ring (check_plan `GROUNDS`). Patched in alone by `tools/sanatorium_grounds_patch.py` (public_spaces.json, town_plan.json's spots, town_places.json): its gravel and slabs merge into the park's cells (`cell`), every tree is a bake kind the town already has |
| The axis by night | Y 905 across T1..T4, between the grand stairs (round 14) | `axis`: pairs of the promenade's globe lamps 5.5 m either side of the axis every ~30 m from the stage's back to ST-AXIS-W2, W2's top to the serpentine house, W3's top to «zenit», W4's top to ST-AXIS-W5, and one pair at the top of the W1 flight (40 lamp heads, area `axis`); clear of the plots and the station. Patched in alone by `tools/axis_lamps_patch.py` (made after the sanatorium's grounds; the two patches keep that order). In winter the walk between them is swept (`tools/winter/winter_walks.py`) |
| Club stair | L-CLUB-STAIR (20, 300) -> (10, 175) | granite steps following the spur's slope, zigzag flights of 8 risers with landings up the steep face, posts and handrails, low lamps. Laid on `terrain.macro_z` (the corridor `world_map.CLUB_STAIR` is kept exact by keep_flat, so it is the built ground on every machine and build): every tread and landing stands at least 4 cm over the ground under all of it (built up on the slope, never buried), risers 16.5 cm, up to 26 where the slope bulges. `tools/check_stairs.py` walks it |

Plants are the plant system's (no static plants): the trees go into one `AProceduralForest` (shared bakes, live plants
only up close: Maple, Rowan, SilverBirch, WeepingBirch, BlackAlder, Apple), the flowers and shrubs are single
`AProceduralPlant`s (Marigold, Aster, Cosmos, DayLily, Privet, Spiraea). The plan's lead plants the street-tree strips
12 m in front of W2..W5 and skips plots; nothing here overlaps them.

## How it is built

- **Kit** (`Private/City/CityKit.*`): every prop is a small mesh built in code once (Soviet park bench, promenade
  bench, globe lamp, park lantern, cast-iron railing, tree grate, concrete urn, umbrella, lounger, changing booth,
  flowerbed kerb, pond kerb, stage, stall, carousel, swings, slide, climbing dome, seesaw, sand pit, the fountain's
  stone). Colours are vertex colours, roughness in their alpha; one material for all: `/Game/City/M_CityProp`
  (`unreal/scripts/make_city_materials.py`: slab, sett, board, masonry, gravel and rubber patterns drawn from UV0
  metres, lamp glass glowing from UV2.x x `Glow`, warm white or, by UV2.y, the glass's own colour). The slabs have
  a mostly warm tone of their own pour each, the odd new slab, aggregate grain, chipped arrises, a hairline crack in
  about one slab of seven and their own wear in the roughness; setts are grey or pinkish with a granite grain; joints
  of both go mossy green in clusters along a slow world noise (look/town-views-1222; offline:
  `python3 tools/city/surface_preview.py OUT`).
- **Props** are instanced (one set per kind and variant); the beach's summer things are their own sets, hidden out
  of season. Small props cast no distance-field or GI; nothing is updated per frame.
- **Paving and steps** (the layout's `boxes`) are merged into one mesh per skin and 100 m cell at their true sizes (so
  the joints meet the edges); their collision is a hidden instanced unit cube per block. A box may carry `cell` [x, y]
  (merge it into that cell's mesh of its skin: the Sun Square's granite all goes into the fountain's cell, no new
  component) and `flush` (no collision: stones lying a few mm proud of the slabs, as the Sun's setts, rays and frame;
  their heights differ by 1 mm per course and stone so overlapping corners never z-fight).
- **Fountain**: the stone is the kit's (`BuildFountainStone`, from the layout's `stone` levels); the water, splashes,
  sound and season are `ALyudFountain`'s (docs/fountain.md), built from the same levels with `flow_scale` 1.8 (speeds
  x1.8, the jet and bell grow with it, more and bigger drops). `ULyudFountainSubsystem::GetFountains()` lists both.
- **Lamps at night**: the glass glows (one MID parameter, fading over ~4 s when the sun drops under ~0.5 degree, off
  after it rises over ~2.5 degrees); a pool of `lyud.City.StreetLights` (12; with the buildings' lyud.City.LampBudget 24 that is 36 lights at most) shadowless point lights moves to the lamps
  nearest the camera (re-picked when the camera has moved 1.5 m, at most 4 times a second), so the street is lit
  where you are without a light per lamp.
- Tagged `NoTree`/`NoGrass`: the forests and the grass leave the paving bare; `PlanStage` / `PlanStalls` once the stage and the fair stalls are built (the festivals then build none of their own).

Console: `lyud.City.PublicSpaces 0` (not built at the next start), `lyud.City.Show 0|1` (hide everything, for A/B),
`lyud.City.StreetLights N`, `lyud.City.Night -1|0|1`, `lyud.City.Summer -1|0|1`, `lyud.City.Ice -1|0|1`.

## Spots API

For the town life and the holidays: every place people use, by a stable id. The same list is written to
`Content/PeopleData/town_plan.json` key `spots` (offline schedules) and loaded at runtime by
`ULyudPublicSpotsSubsystem`.

Entry: `id`, `kind` (bench, fountain, promenade, beach, fair, square, park, pond, playground, pier, stage,
sunrise_point, sunset_point, bonfire), `sub` (rail, kerb, stroll, crowd, audience, towel, loungers, customers,
parents, bandstand...), `pos` [x, y, z] Unreal metres, `yaw`, `seats`; `slots` [{pos, yaw, height, kind}] places (kind: bench = sit at `height`, stand, sit_ground, lie; every spot has them) for
benches, the fountain's rim (24), the seawall kerb, the pond's kerb, loungers; `path` stroll polylines (the promenade
by the sea and by the town, the park's loop, round the pond, the fair's lane, the pier); `season: summer` for the beach
ones; fair stalls carry `seller` {pos, yaw} and `goods`; `furnished: false` marks the plan's spots passed on without
furniture here (the lookouts, the cascade, the bonfire, the upper terraces' benches). Ids: the plan's own (`S-FOUNTAIN`,
`S-SQUARE`, `S-STAGE`, `S-PIER-HEAD`, `S-PROMENADE`, `S-BENCH-P01..26`, `S-BENCH-01..10`, `S-BEACH`, `S-FAIR`, `S-PARK`,
`S-POND`, `S-PLAYGROUND`, ...) and this layout's (`S-BENCH-SQ*` square, `S-BENCH-PK*` park, `S-BENCH-R*` promenade by
the sea, `S-BENCH-PR*` pier, `S-BENCH-FR*` fair, `S-KERB-*` seawall kerb, `S-RAIL-*`, `S-BEACH-*`, `S-TOWEL-*`,
`S-FAIR-STALL01..`, `S-SQUARE-AUDIENCE`, `S-PIER-SUNRISE`, `S-PROMENADE-SEA`, `S-PROMENADE-TOWN`).

Runtime (`Public/City/LyudPublicSpaces.h`):

    ULyudPublicSpotsSubsystem* S = ULyudPublicSpotsSubsystem::Get(this);
    FName Bench = S->FindNearestFree(TEXT("bench"), Where, 5000.f);      // optional Sub: TEXT("rail")...
    int32 Seat = S->Reserve(Bench, Person);                              // -1: full; again for the same person: its seat
    FTransform At = S->GetSeat(Bench, Seat);                             // walk there, sit facing its rotation
    S->Release(Bench, Person);                                           // or ReleaseAll(Person) going home

`GetSpots(Kind)`, `GetSpot(Id, Out)` (`Seats`, `SeatHeights`, `SeatKinds`), `FreePlaces(Id)`. Seatless spots (a crowd, a stroll) hand out places on a
spiral round the spot or spread along its path. Summer-only spots are skipped by `FindNearestFree` out of season.
Reservations live only in memory (people re-pick their seats after a load).

## Checking

`unreal/scripts/test_public_spaces.sh` (offscreen, silent, waits for a UE slot): shots of the square, the fountain,
the stage, the promenade, the beach in July and October, the pier, the park, the pond (and frozen in January), the
playground, the fair and the club stair, by day and at night; checks the props, the lamps lit at night, the season
switches, both fountains running, and the spots API (find a bench by the fountain, three seats then full, release).
`CITY_AB=1 CITY_EXTRA=-ueexclusive` adds frame times with everything shown and hidden in one process (alone on the
machine). Shots go to `unreal/Lyudmilovsk/Saved/CityShots/`.

## Open

- The cascade's water steps (S-CASCADE) wait for the walls' final shape at the bend.
- Ducks on the pond and skaters on the ice are the bird and town-life threads' to add (the pond is a spot).
- Ice follows the calendar, not the weather engine's frost.
