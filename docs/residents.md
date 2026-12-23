# Residents: a model of their own for every townsperson

The town's ~900 people (tools/town/town_life.py -> `Content/PeopleData/townsfolk.json`, docs/town_life.md) each get
their own rigged MakeHuman model, made by a generator from their key: body, face, age, skin, hair, clothes, colours
and accessories. Nothing is drawn by hand or bought: MakeHuman's CC0/CC-BY assets (blender/residents/SOURCES.md),
MPFB2 in Blender, and our scripts.

## Pipeline

```sh
python3 tools/residents/mhdata_assets.py               # once: MakeHuman assets into MPFB's user data (the npm
                                                       # package where the MakeHuman packs can't be downloaded)
python3 blender/residents/looks.py [--ref origin/town-life] [--summary]   # looks.json + Content/PeopleData/town_looks.json
Blender -b -P blender/residents/wardrobe_scan.py       # once per asset set: tint slots + masks of every garment
python3 blender/residents/atlases.py [--tile 512] [--skin-tile 1024]  # the four shared texture atlases (python3
                                                       # with Pillow: the Mac's Blender has none; Blender -b -P works too
                                                       # where its python has Pillow)
                                                       # it also writes the accessories' tiles to cache/acc_tiles/,
                                                       # which the build only reads: a build without them stops at once
for i in 0 1 2 3; do Blender -b -P blender/residents/build_residents.py -- --shard $i/4 & done; wait
python3 blender/residents/rest_fix.py                  # only for models built before BUILD_VERSION 5 (the build runs it)
python3 blender/residents/check_export.py              # the models as the import expects them (no Blender needed)
Blender -b -P blender/residents/preview_residents.py -- --limit 12 --faces    # renders/residents/*.png
unreal/scripts/import_residents.sh                     # into /Game/Characters/Humans/Town/ (see "Unreal")
```

In the cloud `Blender -b -P x.py -- args` is `python3 tools/residents/bpyrun.py x.py -- args` with pip bpy 5.2 (it
sets sys.argv as Blender would and runs the script). Build output (`blender/residents/export/`, `atlases/`, `cache/`)
is local only, like every generated model (LFS quota): the scripts rebuild it. A person takes 3-7 s, all 898 about 20
minutes on four cores. Builds are incremental: a model is rebuilt when its look's hash, `BUILD_VERSION` or the atlas
layout changed (the sidecar's `atlas`: an id of layout.json's tiles, which the UVs point into). `atlases.py` stops
rather than write atlases without the accessories' tiles (accessories.py needs bpy: run it with Blender).
`Blender -b -P blender/residents/test_accessories.py -- --only checks` builds eight test people and fails (exit 1) on
an accessory sunk into the body, over its triangle budget, off its material or torn in a walk.

## Looks (`looks.py`, plain Python)

A look is fixed by the generator seed and the person's key: as long as townsfolk.json keeps a person's key, age and
sex, they keep their face. Regenerating the town with new people only adds models. But town_life.py's keys come from
its seed and its inputs, so a change to the plan, the buildings or the public spaces gives everybody new names: then
`looks.py` and a build again (the old models stay in `export/` until deleted, unlisted and never imported).

- **Body**: MakeHuman macros from sex and the real age (`mh_age`: 0 = 1 year, 0.1875 = 11, 0.5 = 25, 1 = 90), weight
  and muscle by age band and temper, height (bodies over 1.88 m are shrunk: `CharacterStandard.h` MaxNpcHeight),
  proportions, a belly for some heavier men, double chins, eye bags and an aged head after 45.
- **Ancestry**: MakeHuman's african/asian/caucasian mix, loosely after the origin of the surname (55 %) or the given
  name (20 %), otherwise anyone; a quarter have a grandparent from elsewhere. Skin texture by age band, ancestry and
  sex, then a personal tone: a caucasian or asian skin darker on a mixed body, an african one lighter (up to 1.7x).
  `atlases.py` matches the colour balance of MakeHuman's old african female and old asian male skins to their
  middle-aged siblings (the first was lobster red).
- **Face**: 30 "genes" (nose width/length/hump/tip, lips, mouth corners, chin, jaw, cheekbones, eyes, ears, forehead,
  brows...) mapped to MakeHuman modelling targets, plus one of seven head shapes. Children's genes are their parents'
  mean plus a little of their own (parents = same household, same surname, 16+ years older), so do their ancestry,
  hair and iris colour (brown wins over light eyes; light eyes get rarer the less european the mix): families look
  alike.
- **Hair**: style by sex and age (afro mostly with african ancestry, older women bobs), natural colour by ancestry,
  greying from 35, dyed now and then; men may go bald from 30, grow a moustache or a beard.
- **Clothes** (`wardrobe.py`): style from the job (cook, waiter, doctor's white coat, worker's overalls...), age (kid,
  elder) and temper (sporty, smart); a dress, a suit or a top with a bottom, a coat for some (the game begins in late
  October on the Baltic: everybody in short sleeves, straps, a skirt or a dress gets one, children always; long sleeves
  alone only for some sporty young people and indoor jobs, ~96 % of the town wears an outer layer), shoes or winter
  boots. Under a skirt or a dress: tights (look field `tights`, `build_residents.split_tights`: the visible leg faces
  of the body become a Cloth part mapped into the `acc/canvas` tile, ribbed `acc/knit` for children) and boots or plain
  shoes (no trainers with light socks). A suit's skirt (`SKIRT_SUITS`) hangs like a dress's, and every skirt's hem is
  levelled (`relax_garment` `level_hem`: no points between the legs, no zigzag). No shorts: MakeHuman's tee-and-denim-shorts suit is swapped for the tee and
  jeans after the draw (`AUTUMN_SWAP`). Every tinted part of a garment gets a colour from a palette (elders quieter, kids brighter).
- **Accessories** (`accessories.py`, our own meshes): flat caps, knit beanies, baseball caps, sun hats, headscarves,
  chef's toques, backpacks, shoulder bags, string bags (avoska), shopping bags, scarves, aprons, round/rectangular
  glasses and sunglasses, a cane, moustaches and beards; one thing on the head at most, no glasses under a fringe
  over one eye (bob01/bob02: the frame showed over the hair). Facial hair is strand shells with the `acc/beard` tile:
  a solid root band, strands thinning out downwards; the shells map it sparse at their top edge, solid a third of the
  way down and ragged at the bottom, and moustaches taper and droop towards the corners.

## Named people (`CAST` in `looks.py`)

A named person of `people.json` whom nobody modelled by hand gets a model from the generator too. `CAST` lists them
with what their story fixes (ancestry, build, hair, clothes, accessories); the rest is drawn from their key like
anybody's. The model takes the name of their `body` (Аслан Хуажев, the cheese seller: `Khuazhev_aslan`), so the game,
their lines (`npc_dialogue.txt` goes by body) and their quests find them as before. `town_looks.json` lists them under
their key (no `t_`) with that model, and the import puts it where the game looks: `/Game/Characters/Humans/<Body>/
SK_<Body>`, local only like `Town/` (it uses Town's atlases and materials; `.gitignore` names the folder). `looks.py`
leaves out anybody whose body is a hand-made model in git, so the import never replaces one. Until the model is
imported the person lives unseen when their stand-in (`mesh`) is somebody else's face (docs/people.md).

A named person whose `mesh` is `Town/R_<key>` (the North's people, docs/north.md) gets that model as a free stand-in
until their own `body` is made: `looks.py` draws it from their key like a townsperson's, lists it in `town_looks.json`
and the import puts it in `Town/` (no `CAST` entry needed). `looks.py` always reads `people.json` (`--people PATH`
for another).

```sh
Blender -b -P blender/residents/build_residents.py -- --only khuazhev_aslan
unreal/scripts/import_residents.sh --only khuazhev_aslan
```

## A model (`build_residents.py`)

1. MPFB human with the look's macros and targets, the game rig (`blender/humans/mpfb_pipeline.add_ue_rig`: the 56
   bones of `SK_Human_Skeleton`, A-pose rest, origin on the floor), eyes, brows, lashes, teeth, tongue, hair, garments
   fitted by MPFB, accessories fitted over the clothes.
2. Shape keys folded in, the body under the clothes (MakeHuman's delete groups, then every body face that five rays
   around its normal find under a garment) and MakeHuman's helper geometry deleted. Dresses and tops are
   smoothed (Taubin, so nothing shrinks) away from their edges: MakeHuman fits a garment vertex by vertex, so it showed
   nipples and navels. A dress also hangs below the hips as a convex skirt with its hem heights smoothed: on a girl
   it went into the crotch with a spike at the hem. Nothing comes closer than 6 mm to the body that is left.
3. Layers: shoes 0.5 (under the trousers), bottoms, suits and dresses 1, tall boots 1.5 (trousers tucked in), tops 2,
   coats 3. MakeHuman's clothes are each fitted to the body, so a bulky shirt pokes out of a slim coat and a sock out
   of a trouser leg. For each vertex of the inner garment `hide_under_layers` takes its nearest point on the whole
   body and casts a ray from there along the body's normal to the cover's lowest layer: a vertex higher than 5 mm
   under that goes down to it (rays from the inner garment itself got lost in folded lapels and pockets on top of the
   coat). Faces go whose vertices all see the cover in five directions around their normal (one ray straight out hid
   the trousers just under a flared hem), and faces with the cover right above them take its tint, so what still
   shows through a seam of the cover (the coat's armpits) reads as the coat. The push runs again after the budget:
   decimation flattens the coat's shoulders.
4. Budget 24k triangles (the cast's standard; MakeHuman's head alone is ~9k and is never decimated): teeth to 12 %,
   garment caps (suit 5.5k, shoes 1.6k...), then the body away from the face down to at most 55 % (arms and fingers
   collapse below that), then clothes and hair by their share.
5. Six face morphs for `ULyudBodyAnimInstance` (blink, lip-sync, chatter): `eyeBlinkLeft`, `eyeBlinkRight`,
   `jawOpen`, `mouthFunnel`, `mouthSmile`, `browUp`, from MakeHuman's expression units in the person's ancestry mix;
   brows, lashes and beards take the nearest skin's motion, the lower teeth and the tongue ride the jaw rigidly (build 8:
   they turn about the jaw's hinge, "Close-up pass" round 4).
6. One skinned mesh with four material sections and the tint in UV channels, exported as glb (no images) with a
   sidecar JSON (triangles, height, morphs, hash).
7. `rest_fix.py` on the glb (numpy, in place): the shared clips play with absolute local rotations, so every bone
   whose rest is not SK_Guy_a's turns its skin by the difference. Eyes and jaw get the clips' local rest
   (`face_rest.json`; MPFB's eye bones were 3-177 deg off: eyeballs rolled back, the skin's red-painted socket
   showing), the feet Guy_a's (`blender/characters/feet_rest.json`, as the hi3d cast), and the model goes up (mesh and
   every joint but `root`) until its shoes' soles stand on the floor (MPFB stands the body there: soles were up to
   3.2 cm under it). Played UE-like, StandIdle soles went from -3.7 cm (mean, 60 people) to -0.4.

### Materials: four for everybody

| Section | Atlas | What's in it |
|---|---|---|
| `Skin` | T_Resident_Skin (20 skins) | body |
| `Cloth` | T_Resident_Cloth (garments, shoes, accessory tiles) | clothes, shoes, hats, bags, aprons, glasses |
| `Hair` | T_Resident_Hair (alpha) | hair, brows, lashes, beards, string bags (masked, two-sided) |
| `Eyes` | T_Resident_Eyes | irises, teeth, tongue |

Each source texture has a tile in its atlas (`atlases/layout.json`); mesh UVs are squeezed into the tile. A person's
colours ride in UV1/UV2 as linear RGB plus an amount (not in vertex colours: their sRGB/linear handling differs
between exporters and importers):

```
T = Atlas(UV0);  tint = (UV1.x, UV1.y, UV2.x);  amount = UV2.y * (Cloth ? T.a : 1)
BaseColor = lerp(T.rgb, T.rgb * 2 * tint, amount)
```

(In Blender. glTF stores every UV with V flipped and Unreal keeps glTF's convention, so in Unreal it reads
`1 - UV1.y` and `1 - UV2.y`: the masters' `TintFlipV` switch.)

Tinted cloth in the atlas is grey detail with a linear mean of 0.5 per tint slot (so the mean of the result is the
tint), logos painted out (`clean`), texels that must stay as painted (a white shirt under a suit: `keep_texels`) have
alpha 0. The skin's tint is half its tone multiplier; hair, brows and beards are grey detail times the hair colour.
`preview_residents.py` builds the same maths in Blender nodes for the QA renders.

### Three sections (branch residents-3draws-1222, to be tested on the Mac)

`atlases.py` puts the irises, teeth and tongue into the Skin atlas's free cells (20 skins + 11 = 31 of 32 at 1024 px,
same 8192 x 4096) with alpha 0 there and 1 on the skins (`EYES_IN_SKIN`, layout.json `eyes_in_skin`). The build takes
a tile's section from the layout, so eyes go into the Skin section: three sections and three draws per resident, and
`T_Resident_Eyes` goes. `M_Resident_Opaque` (MASTER_VERSION 2) has the static switch `AlphaIsEyeMask`: on (only
`MI_Resident_Skin`, when the layout says so) the alpha picks `EyeRoughness`/`EyeSpecular` (0.2/0.5) and turns the
scatter off. Back to four: `atlases.py --eyes-apart`, then a rebuild of every model (the layout id changes) and
`import_residents.sh --prepare`; `check_export.py` expects the sections that layout.json has.

## Unreal

`unreal/scripts/import_residents.sh` imports the built residents into `/Game/Characters/Humans/Town`, with the editor
closed on this checkout; it waits in the UE queue (`tools/wait_ue_queue.sh`), runs under `nice -n 19 taskpolicy -b`
(`PRIO=` for full speed, `JOBS=2` for two editors) and backs up `SK_Human_Skeleton` around every run. The first editor
run makes the shared assets: the atlases `Textures/T_Resident_{Skin,Cloth,Hair,Eyes}` (sRGB, BC7 with alpha, Hair
with alpha-coverage mips), the masters `Materials/M_Resident_Opaque` (subsurface, two-sided; black scatter on Cloth and
Eyes) and `M_Resident_Masked` (Hair, clip 0.5), and one instance per section, `MI_Resident_*` (roughness Skin 0.55,
Cloth 0.85, Hair 0.5, Eyes 0.2). Each following run imports up to 60 people as `Town/R_<key>/SK_R_<key>` on
`SK_Human_Skeleton` (never a new skeleton): Nanite off, the six face morphs, UV0-2, four LODs of their own
(`Town/LOD_Resident`: 100/45/18/6 % of the triangles, 24k/11k/4.3k/1.4k, from screen sizes 1/0.45/0.2/0.08; the cast's
`LOD_HumanPeople` caps LOD3 at 5000, more than a resident's LOD2) and a physics asset. The runs go on until nothing is left; a person who fails twice, or takes the editor down twice, is
left out and listed. The masters compute `lerp(T, T * 2 * tint, amount)` with tint = (UV1.x, 1 - UV1.y, UV2.x) and
amount = 1 - UV2.y, times T.a on Cloth (static switch `AlphaIsTintMask`). The `1 - y` undoes the V flip of Blender's
glTF exporter and sits behind the static switch `TintFlipV`: if people come out grey or green, flip it in the two
masters; no mesh needs re-importing.

The import is incremental: each mesh carries its sidecar's `hash/build/atlas` as the metadata tag `ResidentLook`, and
`Saved/ImportResidents/models/<Model>.json` records every import, so a rerun only imports new or rebuilt people.
`--force` re-imports, `--retry-failed` retries failures, `--only key,key` and `--limit N` select people, `--prune`
deletes folders no longer in `town_looks.json`. `python3 unreal/scripts/import_residents.py --report` gives the tally
without the engine; the log is `Saved/ImportResidents/import.log`. Before any editor starts, the wrapper runs
`blender/residents/check_export.py` (no Blender, no engine; `CHECK=0` skips it) and stops if a model is off: one skin on
the 56 bones of `SK_Human_Skeleton` with no weight on a joint past it, the four sections, the six morphs on every
section and none on by default, UV0-2, normals, skin weights that sum to 1, UV0 inside its section's atlas tiles
(their padding allowed), the tint UVs inside 0..1, no triangle of zero area. One wrapper runs at a time (a lock in
`Saved/ImportResidents`); it won't start while an import editor of a killed wrapper still runs, looks for an open
editor again before every run, and if a killed wrapper left its skeleton copy and the skeleton differs from it, it
stops and asks which one is right instead of taking the skeleton as the good copy.

```sh
python3 blender/residents/check_export.py                # no engine: 898 models checked, 0 with problems
python3 unreal/scripts/import_residents.py --report      # no engine: 898 to import
unreal/scripts/import_residents.sh --limit 3             # shared assets + 3 people: look at them in the editor first
unreal/scripts/import_residents.sh                       # the whole town; stop and restart any time, it resumes
```

Not tried in a real editor yet (the cloud has none): check with `--limit 3` that the static switches link (the prepare
run prints `MISSING` lines otherwise), that LOD1-3 keep UV1-2 (people would turn grey at a distance), that the meshes
have the six morphs (`--report`) and that the sections come in as Skin/Cloth/Hair/Eyes. The faces only move if
`SK_Human_Skeleton` has the six face curves (the cast's import adds them; the prepare run warns). Every
townsperson's `body` in townsfolk.json is `Town/R_<key>` (the key without `t_`, the name `looks.py` gives the model;
a model listed in `town_looks.json` wins: town-life 4f94ff4), and PeopleLife loads it asynchronously near the camera,
showing the pool model in `mesh` until the package exists. The package is
`/Game/Characters/Humans/Town/R_<key>/SK_R_<key>`: `PeopleModelPath` and `ANpcBody::Setup` take the model's last
segment for the `SK_` name and `PeopleModelOf` gives `Town/R_<key>` back (town-life 4c32ae3).

## Look pass 2026-12-22 (build 6)

What changed in the generator after the faces were judged plastic, the hats helmets and the coats bathrobes:

- **Hair** (`build_residents.py` `shape_hair`, `slim_hair`, `press_under_hat`): a fringe that falls in front of an
  eye is lifted above the brows (bob01/bob02/short02 keep their shape otherwise); afro01 and short04 are lowered over
  the scalp with a lumpy outline; hair under a hat is pressed 4 mm inside it and the hidden part deleted (under a
  headscarf only what the scarf covers, the front hair shows). `atlases.py` `hair_tile_fix` adds strand and lock variation to the hair tiles. Men's styles
  follow age and temper (looks.py).
- **Hats and beards** (`accessories.py`): hats sit on the head (hair allowance capped at `HAT_HAIR_MAX` 3 mm, the
  head widened only round the ears and brow when it is measured),
  thinner brims; the knit beanie hugs the skull with a rolled cuff above the brows; beard shells 1.6 mm off the skin
  thinning out strand by strand towards the cheek line and neck (a six-strip density tile, each face picks its
  strip; thin edge faces lie on the skin); beard colour from the natural hair (`beard_rgb`). The headscarf is a
  kerchief tied at the nape (knot and two tails), front edge at the hairline. Accessory UVs keep the texture's real
  scale (faces shifted by whole tiles, `UV_DENSITY` per kind) instead of squeezing a whole strap into one tile.
- **Skin and faces** (`atlases.py` `skin_paint`, `brow_fill`, `eye_polish`): a fixed paint layer per skin tile placed
  in 3D (MakeHuman's base.obj), so it crosses UV seams without lines: flush on cheeks, nose, ears and chin, lip
  colour, lid creases, smile and age lines, pores, freckles and moles, a stubble shadow on older men's skins; brow
  tiles filled between the strands; smaller pupils, a limbal ring and an off-white sclera. Each look has `skin_rgb`
  (undertone): the Skin tint is now `skin_tint / 2 * skin_rgb`. Grey brows are salt and pepper (`brow_rgb`).
- **Clothes** (`wardrobe.py` `CUTS`, `build_residents.py` `cut_garment`): the one coat is cut per person to jacket,
  car-coat or long length (the belted trench only through CAST), look field `cuts`; aprons only for food jobs
  (`apron_for`, by workplace); warm muted autumn palettes with a few accents, kids' coats bright; `atlases.py`
  `cloth_wear` darkens seams and hems a little. Clothes, tints and accessories draw from their own random stream, so a
  wardrobe change no longer moves faces or hair.
- **Bodies** (`looks.py` `body_type`): slim, average, athletic, stocky or round by age, a wider height spread (the
  1.88 m cap stays).
- **Eyes and resting faces** (round 2): every look has an `expression` ({MakeHuman expression unit: weight}, looks.py
  `resting_expression`, its own random stream) that `build_residents.add_expression` bakes into the base shape like
  the modelling targets: upper lids lifted (`eye-*-opened-up` 0.2-0.55 and `eye-*-closure` run backwards a little,
  elders less), a hint of a smile by warmth (social, sun, nature; kids more), soft, raised, relaxed or rarely firm
  brows, now and then a tired mouth. The six morphs stay at 0 and play on top: the blinks take the expression's eye
  units off the closure (a blink still shuts), and the eyelashes get their morphs through their .mhclo bindings
  (`bound_morphs`) instead of the nearest skin vertex, which tore the lashes once the lids moved. `eye_polish`: iris
  10 % smaller on the eyeball (it filled the opening; no white showed at a few metres), dark (brown) irises lifted,
  a clean warm-white sclera (`SCLERA_MUL`); `skin_paint` mutes the orange-red lid margins to a rose-brown.

Budgets, atlas sizes, sections, morphs and the skeleton are as before (24k triangles, check_export 0 problems).
Round 2 (build 7): eyes open and readable, a resting expression per person, autumn coats and tights for everyone,
even hems (see the bullets above and the Clothes section). The budget is now a hard cap (no 200-triangle slack).

afro01 (`round_hair`, `HAIR_ROUND`): after `slim_hair` (now 86 % of the height) the volume is pulled radially from the
head centre into a soft superellipsoid fitted to its own extent (a dome with a slow lumpy outline, no flat top or square
shoulders), and its ~340 one-quad curl cards, which stood upright in rows like short fences (the grid), get half their
root length, a random heading, a 10-35 degree lean off the scalp and jittered tips; cards wholly inside the outer shell go.

Open: the long coat cut has a robe-like collar; caps still have some dome height; the
jacket cut's hem is slightly ragged.

## Winter looks

Every person has a second model for December-February and frost, `W_<key>` next to the October `R_<key>` (a CAST
person's too: `W_khuazhev_aslan` beside `Khuazhev_aslan`). Same person: body, face, hair, skin, eyes, glasses, beard,
expression and story items are the October look's; only the clothes and the accessories change.

```sh
python3 blender/residents/looks.py --season winter      # cache/looks_winter.json + Content/PeopleData/town_looks_winter.json
for i in 0 1 2 3; do Blender -b -P blender/residents/build_residents.py -- \
    --looks blender/residents/cache/looks_winter.json --shard $i/4 & done; wait      # export/W_<key>.glb + .json
python3 blender/residents/check_export.py --looks unreal/Lyudmilovsk/Content/PeopleData/town_looks_winter.json
```

`looks.py --season winter` draws every October look first (as always) and derives the winter one from it
(`winter_look`, its own random stream `winter<WINTER_VERSION>`), so nothing October moves: `looks.json`,
`town_looks.json`, their hashes and the October models stay byte for byte (the winter run doesn't even write the
October files). Same atlases and layout (no new tile), same three sections, same 24k budget; the build only takes the
other looks file and writes the models under their `W_` names, with their own sidecars and hashes, so both seasons
live in one `export/` and build incrementally.

- **Coat**: always `punkduck_coat`, closed; October's colour where they wore one (recognisable), else drawn like an
  October coat; the doctors' and nurses' white coat becomes an ordinary one. Cut: October's long or car coat stays,
  the rest draw long/car (children car, some jackets).
- **Boots**: `punkduck_winter_boots` for everybody. **Legs**: shorts become jeans (`WINTER_SHORTS`); under a skirt or a
  dress knitted tights (`tights_knit`: the ribbed `acc/knit` tile, October's tights colour).
- **Hats** (`winter_hat`): children a beanie with a bobble (`knit_beanie:bobble`), young people beanies, grown men more
  and more often a fur hat with the age (`fur_hat`: an ushanka with the flaps tied up, a fur drum round the head),
  women a beanie, a round fur hat (`fur_hat:round`) or, older, a woollen headscarf (`headscarf:wool`: felt tile);
  October's beanie stays, some older men keep their flat cap; ~94 % wear something on the head. Story hats stay
  (the captain's white cap, the engineer's beanie: `CAST`/`SHIP_CAST` `acc`). Sun hats, baseball caps, the fishing hat,
  chef's toques, sunglasses and aprons go (story aprons too: the bib apron's neck strap stood off the coat's collar; and no fur hats on children, they read as berets). Hair goes under every hat as in October
  (`press_under_hat`; `fur_hat` is in `HAT_KINDS`).
- **Scarf** for ~75 % (knitted, a colour that stands out from the coat; now and then the beanie matches it). In a
  winter look the scarf is the top layer of `hide_under_layers` (`SCARF_LAYER`): the coat's collar under it is pushed
  in or hidden and never pokes through (October scarves are left as they were).
- Colours: `WINTER_PALETTES` in looks.py (wool, children's wool, elders' wool, fur).

What the game reads: `Content/PeopleData/town_looks_winter.json`, `{key: {"model": "Town/W_<key>", "hash"}}` with
the same keys as `town_looks.json`. The models belong in `/Game/Characters/Humans/Town/W_<key>/SK_W_<key>` (the
October import's materials and atlases).

Import (Mac, after the October one): `RES_SEASON=winter unreal/scripts/import_residents.sh` (same options; it reads
`town_looks_winter.json`, the glbs `blender/residents/export/W_*.glb`; `--prune` does nothing in winter mode).

In the game (`UPeopleLifeSubsystem::ResolveModels`, cvar `lyud.People.WinterDress`): -1 (default) townsfolk wear
their winter model from December to February, from mid-November to 20 March below +1 C outdoors (back above +4), and
in October/November/March/April below -4 C (back above -1); 0 always October, 1 always winter. Only where the `W_`
model is imported, else their October one (the winter import may come later: until then nothing changes). A change of
season is put on at most once a game day, at once when the cvar is switched, and never in sight: each body still in
the other look is handed back only once it is hidden or hasn't been drawn for 1.5 s (up to 8 a second), then taken
again in the new look. The story's people (not `bTown`) keep their own model for now.
Memory and draws: one model per person drawn, as in October (3 sections); disk ~1.2 GB more for the 940.

## Close-up pass 2026-12-23 (build 8, off by default)

120 residents (every age band, sex, ancestry, hair style, beard, glasses and hat) were rendered at close range
(Cycles, head front, 3/4 in daylight and in a low warm sun, both hands; `faults.md` in the previews folder
residents-winter-1222/closeup/ has the ranked list). What build 8 changes, all behind one switch so the October
models (build 7) stay byte for byte what they are:

- **Lids** (`atlases.py --next`, `skin_paint`): MakeHuman paints the lids round the opening a pale blue-grey, and
  build 7's open eyes show more of them: a light grey ring round every eye. The lid inside the opening takes the
  colour of the lid skin round it, a little deeper and rosier. Only the Skin atlas's pixels change; the layout (and
  the layout id the models point into) is the same.
- **Lower lashes** (`shorten_lower_lashes`): they stood out of the lid and caught the sky as a white comb under the
  eye; each vertex now keeps 40 % of its height over the lid skin, so they lie along the lid as a lash line.
- **Light brows and beards** (`light_hair_tint`, used by `brow_tint` and `beard_rgb`): blond, grey and white brows
  read as pale bars and light beards as white paint spatter, worst on dark skin (the strands are opaque in the masked
  Hair material). Above a knee their tint keeps 30 % (brows) / 35 % (beards) of the rest and is capped at the face's
  own colour (brows) or 1.6 times it (beards), from `SKIN_FACE_LUM` (each skin tile's face luminance) times the
  look's `skin_tint` and `skin_rgb`. Grey is warmed a little. looks.py is untouched (`brow_rgb` stays the look's).
- **Resting lids** (`next_lid`, `NEXT_LIDS`): the upper-lid lift of build 7 (`eye-*-opened-up`) is halved and the
  backwards closure kept at 40 %: white showed above the iris all round, a stare, on about half the faces.
- **Wrists in the cuffs** (`wrist_masks`, `hide_body_under`): the garments' delete groups (MPFB's MASK modifiers)
  and the ray test cut the forearm in a zigzag, and its torn skin edge showed just inside the cuff (side view, from
  below; 14 of the 120, mostly kids' and elders' jackets). On the forearms and hands the delete groups give back
  three edge rings, and the ray test keeps the body three rings deeper. About 380 more Skin triangles on average;
  the budget loop takes them off the clothes (still 24k, three sections). Not fixed: on ~10 % of the coats a flap of
  the wrist lies outside the sleeve near the hem (body through the garment); it needs the forearm pushed inside.

Round 2 (same switch, checked on 80 other residents and 20 of their winter models; the counts are in the previews
folder residents-winter-1222/next/):

- **bob02** (`hug_hair`, `HAIR_HUG`): its layers of strips stood apart, so in a low sun they cast ribs of shadow over
  each other (from behind at a distance it read as a knit hat with dark blotches), the side wall's front edge hung as
  a flat strip in front of the outer eye corner, and the strips' dark roots met in a dark seam along the crown parting.
  Every hair vertex's height over the body h becomes 3 mm + (h - 3 mm) * keep (keep 0.62 over the crown and back, 0.5
  low on the sides, 0.22 at the front edge by the face), moved along the direction away from the body smoothed over
  2.5 cm, so the layers keep their order and only the gaps and the stand-off shrink; the side wall's front edge goes
  back 3.5 cm behind the front of the eyes, along the temple. `atlases.py --next` evens out the tile's own shading
  (`HAIR_EVEN`: the dark roots of the strips at the parting). Its shading normals lean 70 % towards the outward direction from the head's centre
  (`hair_normals`, custom normals in the glb; tried on bob01 too, where its fringe side went darker: bob02 only).
- **bob01**: the same (keep 0.8 / 0.32 / 0.15): the flaps that stood off the cheeks like a helmet's, their dark inside
  a black slab in every 3/4 view, come in along the cheeks, the jaw and the nape. Its front edge is not moved back (the
  fringe would notch). The slimming try of round 1 creased the shell because it moved each vertex along its own
  nearest-point normal, which jumps where the jaw meets the neck; the smoothed direction doesn't.
- **Beards** (accessories.py `NEXT`): the shells' cells (each takes one band of coverage) were 1-1.5 cm, so coverage
  fell in blocks at the cheek line and the neck, and the tile's thick strands clumped into flakes at the masked alpha.
  1.35 times the rows and columns (~150-700 more triangles a beard, the budget takes them off the clothes), the tile
  mapped at 0.26 m instead of 0.36, and `atlases.py --next` packs a finer tile (`beard_tile_next`: thinner strands,
  closer in tone, each band denser than the coverage asked of it, `BEARD_COVER_FINE`, so a beard's body is a mass of
  hair and its edges thin out). Light beards: no lighter than 1.25 times the face (was 1.6).
- **Fishing hat**: `add_accessories` left out `mindfront_fishing_hat_01` (an MPFB garment, not one of accessories.py's
  kinds): its 4 wearers went bare-headed. Now built (Cloth section, its own tile, the look's accessory tint) and the
  hair pressed under it like under the other hats. Winter looks drop it anyway.
- Everything else builds byte for byte as round 1 did (checked: the 14 of the 80 with neither a bob, a beard nor the
  fishing hat).

Round 3, the LODs (same switch; previews in residents-winter-1222/lod/). On the Mac the silver bob02 drew right up
close but read as a yellow knit hat with dark blotches a little further off. Reproduced in Blender: each section of a
built model collapse-decimated to the LOD's share (45 / 18 / 6 %, LOD_GROUPS), the Hair texture swapped for the mip
its texel density asks for at that distance (2x2 averages, alpha scaled per mip for coverage as the import's
`do_scale_mips_for_alpha_coverage` does, clipped at 0.5), the head at its true pixel size (1080p, 90 degrees) at 4, 8
and 15 m. The mips are not the problem (plain averaging loses at most 6 % of the tile's solid texels by mip 5, and
the import already scales mip alpha for coverage); the geometry is: at 18 % and more at 6 % the cards shrink and part,
and the scalp shows through them as skin, pink on fair skin and black on dark (the blotches), and through a
decimated hat as well.
- **Scalp in the hair's colour** (`hair_scalp`, after the budget): a ray along the skin's normal from every head
  vertex (within 6 cm, up to four layers): where it meets a hair card at a solid texel, the vertex has hair over it;
  where it meets the hat within 3.4 cm, square on (not a cap's brim over the brow), the hat. Body faces with hair over
  every vertex move to the Hair section, tinted with the hair's colour, their UVs in the middle of the style's largest
  solid patch (`opaque_spot`: solid in 8 px blocks, eroded to its centre, so it stays solid down to that mip); faces
  under a hat move to the Cloth section with the hat's own UVs and tint where the ray met it (a face across the hat's
  UV seam takes its centre's). By the sidecars about 2500-2800 triangles move on bobs and long hair, 100-900 on
  short hair, the afro and a beanie (estimates: counted on a few builds). No triangle, section or draw more (the
  triangles only change section; the glb's order stays Skin, Hair, Cloth). Up close nothing changes (the faces sat under solid hair or
  the hat; renders of 12 people at LOD 0 differ by < 0.2 % of pixels); at a distance the hair holds together.
- **The reducer told to spare the hair** (import side, `RES_NEXT=1 import_residents.py`, untested): build 8's meshes
  get their own `LOD_Resident8`, the same screen sizes and shares with `sections_to_prioritize` = section 1 (Hair) and
  `weight_of_prioritization` 2 on LODs 1-3. Simulated as the hair keeping 1.8 times the LOD's share (the clothes and
  skin give it up): fuller bobs and long hair at 15 m, the hats no worse now that the head under them is the hat's.
  If UE 5.8's Python lacks those properties the import logs "LOD_Resident8: no section priority" and goes on.
- Not done: our own LOD meshes (Interchange's glTF translator takes no LODs from a glb, so they would need
  `import_lod` per mesh from separate files: a pipeline of its own), a fill under the clip value in the hair tiles
  (it buys 1-2 % coverage at mip 2-3, nothing at mip 5, so not worth the wider strands it gives up close).

Round 4, the mouth, the beards' skin and bob02's strips (same switch; previews in residents-winter-1222/final/):

- **The black bar between the lips** (reported from the Mac: a diner guest talking). Not the material: the teeth and
  the tongue sit in the Skin atlas's own tiles (`teeth/teeth_base`, `tongue/tongue01`, alpha 0 there), 0 % of the
  teeth's area and 1 % of the tongue's sample a dark texel, their normals agree with their winding, and alpha 0 only
  gives them the Eyes look (roughness 0.2, specular 0.5, no scatter). The models: build 7's `jaw_rigid` moved every
  connected piece of the teeth by its own mean of the nearest skin's jawOpen. MakeHuman's gums are one mesh, upper and
  lower, so the whole gum (the upper one too) slid down with the jaw over the upper teeth, and each lower tooth dropped
  by its own amount (3.6-10 mm at jawOpen 1), out of the gum; the teeth, decimated to 12 %, were shrunken lumps with
  dark gaps. Talking (chatter drives jawOpen 0.08-0.4, voice lines and yawns more; no clip turns the jaw bone) the gap
  showed the gum's inside and the cavity, which the engine lights hardly at all: a flat dark bar. Build 8
  (`jaw_hinge`): jawOpen turns the lower set about the jaw bone's head, one angle (13-15 degrees at 1.0) fitted to what
  the skin does at the lower teeth; a tooth below the bite turns whole, the gum per vertex below the bite (blended over
  +-1.5 mm), the tongue by 0.8 of the angle; the teeth keep 20 % of their triangles (`TEETH_NEXT_RATIO`, ~570 more, the
  budget takes them off the clothes and hair). Talking now shows the edges of both rows.
  Models already imported as build 7 are not cured by a material change: the gum's and teeth's positions are in
  the jawOpen morph, so the cure is the build 8 models' re-import (no new atlas needed for it). In the material
  the most one could do is lift the teeth and tongue tiles (UV0 u 0.629-0.871, glTF v 0.758-0.992, alpha 0) with a
  little emissive so the gap reads dark red rather than black; it would not put the teeth back.
- **Beards' skin** (`beard_shadow`): up close the masked beard showed bare skin between its strands and where a shell
  cell drops out, worst at the cheek line and under the mustache. A ray along each face vertex's normal (1.6 cm) meets
  the beard's shell; the coverage band of the face it meets, smoothed over the skin (8 passes, so it fades ~1 cm past the
  shell and blurs the cells), takes the skin's tint (per loop) toward the beard's colour (`BEARD_SHADOW`, the factor per
  channel kept within 0.3-1.3): the gaps read as stubble, the beard's own shadow. ~450-1200 vertices per bearded model,
  nothing else changes.
- **bob02's ribs and parting seam** (`atlases.py --next`, `HAIR_DILATE`): its strips ended at the 0.5 clip a few
  texels short of their polygons, so the gap between two strips showed the layer under them in their shadow, a dark
  line along every strip edge (the ribs from behind in a low sun, and the seam along the crown where the strips meet).
  The tile's solid area grows 4 px (at 512) into the strips' fringe, grey taken from the solid neighbours (solid share
  of the tile 35 % -> 46 %; growing only into texels with some alpha left short dashes of the line). Only the Hair atlas's bob02
  tile changes (layout and the Skin and Cloth atlases byte for byte the same).

Round 5, the kerchief from above (same switch; previews in residents-winter-1222/crown/). Reported from the Mac:
R_adeyemi_eleni's "auburn bob02" seen from above was a smooth cap, the texture swirled round the crown, with big dark
blotches holding light spots. Not the hair: she wears the `headscarf` (40 October looks, 23 of them over bob02; 87
winter looks as `headscarf:wool`), and the hair is all under it (no crown card above the cloth; in build 7 the crown
cards sit 4-6 mm under it, 5-11 mm over the scalp on a bare bob02, median 8). The blotches are the cotton print's
dark five-petal flowers with their light centres (the tile itself is a fine ditsy print, ~3 cm flowers), smeared
by the scarf's UVs: planar on top, cylindrical on the sides, blended per vertex between 48 and 72 degrees of
elevation. The two mappings point different ways, so the blend folds: anisotropy 30 on average and up to 600 at
60-70 degrees, 7 (up to 120) at 70-80 (1.03 above 80); the flowers became rings of smeared chains round the crown,
and the cylinder's wrap left a seam down the back of the head. No shadow in it (a shadows-off test changes nothing).
- **The kerchief's print** (`_scarf_uv`, `b_headscarf`): laid on like a sheet of cloth, an azimuthal-equidistant map
  round the middle of the cloth (tilted 36 degrees back from the crown, so it is at most 85 degrees from every edge),
  arc lengths on the head's own radii. No seam, no fold: anisotropy 1.1-1.3 over the crown and the back, 1.6-1.8 low on
  the sides (the cloth gathered round), 1.1-1.5 texels per mm (was 0.5-0.95 off the very top); 1.25 times finer as
  long as the cloth fits 90 % of the tile (no face wraps). The look's accessory seed turns and mirrors the print, so
  neighbours' kerchiefs don't share one layout. The woollen winter shawl (felt tile) gets the same map: its swirl and
  back seam go too. Only the scarf's UVs change (and the scalp faces under it, which take the hat's UVs); every model
  without a headscarf builds byte for byte as round 4 did (checked on 12).
- Seen from above on bare heads (8 bob02, long01, ponytail01, short02, braid01): no crown problem of the kind; bob02
  in build 8 is smoother than build 7 with a soft mottling, long01's shell steps and short02's pale crown patches are
  the known shell faults (above).

To build it: `RES_NEXT=1` (or `--next`) for both `atlases.py` and `build_residents.py`; the sidecars say `build: 8`,
so a build without the switch rebuilds those models back to 7, and the other way round. Check October first:
`python3 blender/residents/looks.py` leaves `town_looks.json` unchanged and a default build of any person is the same
glb as before (BUILD_VERSION 7, same hash and atlas id). A full rebuild is every model (940 x ~6-9 s on four cores,
about 25-30 minutes, plus ~2 minutes for the atlases) and a re-import of the atlases and all models in Unreal.
The winter models are built with the same switch (`--looks blender/residents/cache/looks_winter.json --next`, same
atlases): another 940, another ~25-30 minutes and their own import (`RES_SEASON=winter`). Build 8 needs its atlases
(`atlases.py --next`): build-8 models on build-7 atlases show the old lids and the old beard tile.

Not fixed (in faults.md): hair shells with hard edges (short03's fringe shelf, braid01, long01), afro01's curl cards,
the baseball cap's flat brim, the wrist through the cuff (above).

### Turning build 8 on (both seasons, one import)

Everything runs on the Mac in the people checkout, with `RES_NEXT=1` on **every** step. Without it, a step quietly does build 7.

1. **Atlases** (about 2 min): `RES_NEXT=1 python3 blender/residents/atlases.py --next`. This rewrites `blender/residents/atlases/` (lids, bob textures, the finer beard tile in `cache/acc_tiles_next`). The layout id `a57017bfda` stays the same.
2. **October models**: `RES_NEXT=1 python3 tools/residents/bpyrun.py blender/residents/build_residents.py -- --next --shard i/4`, one per shard 0..3. About 30 min on 4 cores.
3. **Winter models**: the same with `--looks blender/residents/cache/looks_winter.json`. If `cache/looks_winter.json` is missing, run `python3 blender/residents/looks.py --season winter` first. About 30 min.
4. `python3 blender/residents/check_export.py` and `python3 blender/residents/check_export.py --looks unreal/Lyudmilovsk/Content/PeopleData/town_looks_winter.json` must both report 0 problems.
5. **Import October**: `RES_NEXT=1 unreal/scripts/import_residents.sh`. The atlases are reimported by themselves, since their sha1 changed. Every model's tag changes from `…/7/…` to `…/8/…`, so all 940 are reimported without `--force`, and they get `LOD_Resident8`.
6. **Import winter**: `RES_NEXT=1 RES_SEASON=winter unreal/scripts/import_residents.sh`.
7. Copy `Content/Characters/Humans/Town/` into the checkouts as usual (PR #284).

Order: the atlases first, then the builds, then the imports. Don't import a season whose build hasn't finished. Never run `--prune` with `RES_SEASON=winter` (it refuses anyway).

**Resuming after an interruption:** just run the same command again.
- `build_residents.py` skips every model whose sidecar already has this look's hash and build 8 ("up to date" in its last line).
- `import_residents.sh` skips every model whose state and mesh tag already say `<hash>/8/<atlas>`, and retries what was cut off.
- Don't add `--force` on a resume: it reimports everything imported before that run started. Use `--retry-failed` for models that failed three times.

**Is a body build 8?**
- On disk, `blender/residents/export/R_<key>.json` / `W_<key>.json` has `"build": 8`. To count them: `grep -l '"build": 8' blender/residents/export/*.json | wc -l`; the target is 1880 (940 R_ + 940 W_).
- In Unreal, the skeletal mesh's metadata tag `ResidentLook` is `<hash>/8/a57017bfda`. For the tally without the engine: `RES_NEXT=1 python3 unreal/scripts/import_residents.py --report` (and the same with `RES_SEASON=winter`): "up to date" for all, 0 "check"/"import".
- At a glance in the mesh editor: the LOD settings are `LOD_Resident8`, and the head under a headscarf has no skin seam.

Going back to build 7: the same steps without `RES_NEXT` (atlases, both builds, both imports).

## Limits and next steps

- The Skin atlas has 1024 px tiles (`--skin-tile`, 8192 x 4096, the Mac's MakeHuman skins are 2048 px), the other
  three 512. A tile's pad scales with it, so the layout's rects (and the models' UVs) don't move: no rebuild. MakeHuman's
  "brown" iris (378 people) is a saturated red and "deepblue" violet: `atlases.py` IRIS_FIX turns them brown and blue.
- On the Mac `build_residents.py` needs Pillow in Blender's python for the accessories (hats, glasses, bags,
  beards): without it every model fails (it used to be exported without them).
- Two outfits: October (`R_`) and winter (`W_`, "Winter looks"); spring/summer would be a third build per person.
- The eyeballs are real geometry on the eye bones, but nothing turns those bones yet (the cast's gaze works through
  their face material); the head still turns toward what they look at. Since `rest_fix.py` every resident's eye
  bones share the clips' rest, so one eye-aim in the AnimBP would work on all of them.
