# Birds: species, models, animation

39 species, every one built by the same generator from a table, so a new species is a few lines. Round 4 added the big
birds: white-tailed and golden eagle, common buzzard, raven, grey heron (it flies with its neck drawn into an S
and its legs trailing past the tail: `fly_neck` / `fly_neck_s` / `fly_head` / `fly_trail` in `species_art.py`; `bare_shin`
leaves a wader's lower shin unfeathered) and a black-browed albatross, a vagrant from the south such as turn up in the
North Sea and the Baltic. Their calls are synthesised like the others (`tools/birdsim/bird_calls.py`).
The corvids round added the jay (barred blue wing patch, white rump, a streaked crown raised as a small crest), the spotted
nutcracker (white drop spots, a white-tipped tail, a long dagger bill) and the carrion crow (the hooded crow's build, all
glossy black; the coast is in their hybrid zone). Crows' nasal bristles over the bill base are `bristles` in `species_art.py`
(rows of small cards laid on the bill's own section, LOD0-1 only).

## Data

`unreal/Lyudmilovsk/Content/BirdsData/species.json` is the one table every bird system reads: id, latin name, length and
wingspan (the meshes are built to them), mass, flight style, wingbeat Hz, cruise speed, gait and stride, flock size, flee
distance, palette, calls, diet, months present in the Baltic, winter months and winter palette. Names are localization keys
`bird.<key>.name` in `strings_<lang>.json`. C++: `Public/Birds/BirdSpecies.h` (`FBirdSpecies`, `UBirdSpeciesLibrary`).

## Models (`blender/birds/`)

* `build_bird.py <Id>`: Murmuration's hero starling (rigged, card feathers, every flight feather on its own bone) made into
  a template. A species is that bird warped (torso, neck, head, throat and crown fullness), with its own beak (length, depth,
  width, roundness, curve, hook, gull's gonys angle), wing (arm and hand lengths, primary profile: rounded, pointed, sickle,
  fingered), tail (square, notched, forked with streamers, rounded, wedge), legs (shin, tarsus, toes, webs), posture, then
  scaled to the species' length and its wings solved to the species' wingspan.
* `species_art.py`: shape and plumage of each species, written like a field guide: feather styles (base colour plus layers:
  tip band, fringe, streak, drop spot, arrowhead, bars, spangle, mirror, wing patch...), a style per feather tract
  (crown, supercilium, ear coverts, malar, throat, breast, flanks, mantle, scapulars, coverts row by row, each primary, each
  tail feather) and rules for marks across tracts (the great tit's tie, the goldfinch's mask, the gull's hood).
* `plumage.py`: paints every (feather shape, style) the species uses into its 2048 atlas (albedo + alpha, normal, params:
  R roughness, G gloss), body skin coloured by tract underneath.
* Feathers up close: every flight feather (primaries, secondaries, tertials, tail) is a cambered card cropped to its own
  vane outline (outer vane narrower), with a rachis ridge and, on LOD0 and hero bodies, a second under layer so edge-on
  it has a body; the atlas paints soft, frayed vane edges with split barbs (`plumage.outline_long`, `vane_extent`).
  Coverts are laid row by row on a height field of everything under them (`HField`, `lay_card`): one smooth airfoil,
  tiled within a row (outer edge raised), never in a feather's plane. Body feathers are carried onto the species
  rigidly at their root (`place_card`, no shear on short or long necks), denser and bent with the surface on the head.
  Eyes: a domed cornea over a painted iris and pupil (front cap only), set in a lid seat that meets the skin.
  Toes curl: `toetip.L/R` (outer half of the three front toes) and `halluxtip.L/R`, the last bones of the rig.
* `lint_bird.py` (`--lint`): degenerate faces, zero-area / stretched uvs, uvs leaving their atlas cell, z-fighting
  (parallel overlapping faces of different parts closer than 0.1 mm) and faces inside faces, per mesh, to
  `<Tag>_lint.json`. `separate()` (run on every build) lifts near-coplanar cards apart before export.
* `--hero`: the first-person body, 4 slots `M_<Id>_Plumage`, `_Bare`, `_Eye`, `_Skull` (the head and upper neck round
  the eye midpoint, hidden in first person; the bill, eyes and lid rings stay). Previews `fpv_ahead/down/side` from
  the eye midpoint with the skull hidden, and `fpv_cutaway`. Import renames the slot to `Skull`.
* Output `blender/birds/export/<Id>/` (not in git): `<Id>.glb` with LOD0..3 (`LODn_SK_<Id>`, ~24-29k / 10-13k / 7.7-9k / 1.2-1.7k
  triangles) and 15 clips, `<Id>_pose_<Pose>.glb` (static far poses), textures, `<Id>_rig.json`, `previews/`.

Clips (30 fps, in place): Idle Look Alert Hop Walk Peck Eat Preen Call Takeoff Flap Glide Bound Land Sleep. Flap is one
wingbeat over 1 s (play at WingbeatHz), Hop and Walk one stride over 1 s (play at speed / StrideCm; a
hopping bird of bird life plays one Hop per hop of its sim clock, ABirdActor::SetGroundPhase). Pigeons, crows and the
wagtail bob the head when they walk, the wagtail pumps its tail, gulls soar on bent wings with spread "fingers".

## Unreal

`tools/birds_build.sh [Id ...]` builds in Blender and runs `unreal/scripts/import_birds.sh` (masters once, then per species
textures and import, one Unreal process each: Interchange imports only once per commandlet process here).

* `/Game/Birds/Materials/M_BirdPlumage` (masked, two-sided foliage: backlit feathers glow; thin-film gloss that shows at
  grazing angles, hue per species), `M_BirdBare` (two-sided), `M_BirdEye` (one-sided: from the bird's own eye the
  eyeball's inside is culled); per species `MI_<Id>_*` and `MI_<Id>_*_Winter`.
* `/Game/Birds/<Id>/SK_<Id>` (+ `SKEL_`, `PHYS_`), bones as in BirdSpecies.h, eye bones `eye_l` / `eye_r` as sockets,
  LOD screen sizes 1 / 0.16 / 0.06 / 0.02. `Anims/A_<Id>_<Clip>`. `SM_<Id>_<Pose>`: Perch Peck Hop Walk Glide Sleep Flap0-3.
* `ABirdActor` (`Public/Birds/BirdActor.h`): one bird up close, animated by state (see the header). It never moves itself.
  `Bird.Spawn <Id> [State]` in the console. A bird of bird life coming in to land plays Land by its distance to the spot
  (`SetLandingDistance`, distances by the bird's size: the glide from ~3x the full flare, the full flare 0.7 m out for a
  sparrow, 1 m a pigeon, 2.2 m a swan, the braking stroke on the clip's own clock but held with the legs reaching forward
  until the last 0.16-0.5 m, the feet on the spot as the body gets there) and settles before its next state (`LandThen`).
  Takeoff crouches and springs on the spot (bird life holds a near bird there 0.18 s, `LyudBirds::TakeoffSpring`, the
  clip's feet leaving at 0.36 of its 0.5 s); a bird that is off the ground at once (a flush) plays it from the legs' last
  push (`Launch`). Takeoff ends on Flap's frame 0 and Land on Idle's: the loop after them starts there (other loops start
  somewhere random). In flight (`TickFlight`) it beats when climbing or slow (just up, braking, coming to the hand) and a
  little faster then; going down a glider sets its wings at once and glides on, even the steady flappers (crows, the
  starling, the swan) glide down; tits and finches keep their bursts and closed-wing dips. Standing about, a hopper turns
  in hops (up to ~100 degrees each, the toes letting go of the branch), a walker at its size's pace (`Place`). A watching
  bird looks at the hero with one eye, the bill ~60 degrees off him (a pigeon 70, a hawk 15), switching eyes now and then
  at a saccade; what is close (food, the palm) it takes in over the bill.
  Its toes close round the real branch its perch check put it on (`ABirdLifeRenderer::NoteBranch`, then `SetGrip` while the
  feet stay on that branch) and round a wire; a bird the check never looked at half closes them on a tree's or bush's spot
  above the ground (`SetGrip`'s Amount); they stay open on roofs, the water and the ground. Eating from the palm (Eat) the
  body runs its own loop until its life does something else: a look down at the seeds, bouts of 1-3 pecks, a look up to
  swallow, now and then a glance aside (`EatStart` / `EatNext`). Off screen the pose is not evaluated
  (`OnlyTickPoseWhenRendered`); a body within 20 degrees outside the view is posed as if seen (it came on screen for a
  frame in the pose it went out in), and farther out its clip fades complete at once and one-shots run on.
* Flying instances step their four wing poses on their own clock (`ABirdLifeRenderer::WingAt`): within the bodies' range at
  the rate a body would beat (frame-capped as `TickFlight`), easing to at most 5 beats a second from there to twice the
  range (a real 12-16 Hz beat sampled at 30-60 fps strobed), or 0.4 of the beat for a murmuration starling held at its least
  size. The life's own clock `FBird::Phase` comes round at `PhaseWrap` (600); whatever reads it turns a whole number of
  times over that (frac, or sin with 2 pi n / 600), so the wrap never shows.
  `AStarlingMurmuration` draws each starling from its own `WingPhase` (wrapped at a beat), advanced by how far the flock's
  `FlapPhase` moved times a rate eased from 1 to 0.4 over Grow 1..1.5, so neither the size limit nor a wrap shows.
* A flush springs off away from the danger, but round a wall or roof right behind the bird (`TopZ` 2 and 4 m out) to the
  clearer side; a dive into cover ends in Land. A corvid's item sits on the body's `beak` socket (past the jaw without
  one) and is eased from where it was drawn when it is let go, picked up, or its bird's body comes or goes
  (`ACorvidItemsRenderer::Shown`); one hidden in the ground from the bill is drawn on for half a second, eased down and
  pushed in. Its life puts an item down at once: the drawing's ease is all of it.
* The weather on a body (`ABirdActor::SetWeathering`, from `FBird::Weather` and the frost): Hunched (rain under cover)
  fluffs it up (the `body` bone scaled up to 1.14 round the torso's middle, the bones hung on it scaled back so only the
  torso's skin swells), draws
  the head down and back into the shoulders (neck turned, head moved, its gaze kept) and presses the wings to the fold;
  Crouched (a gust) draws the head in only; below 2 C it fluffs a little whatever it does. Eased over 1-2 s, shown only
  while it stands (Perch, Look, Alert, Sleep, Call).
* Afloat on the sea (`SetSwim`): the legs tucked as in Glide's first frame, the whole pose down by the hips' height over
  the feet (the bind pose's `thigh_L`) times the species' float depth (gull 0.65, cormorant 1, others 0.8) through the
  root bone, with a paddling bob by its speed; in over 0.5 s, out over 0.6 s up the shore. The far instances afloat sit
  as deep (`FSpeciesDraw::HipCm`, measured by the bodies).

## Checking

* `tools/bird_previews.sh <refs> <out> Id ...`: Blender previews next to a reference photo (refs are not in the repo).
* `unreal/scripts/make_bird_species_level.py` builds `/Game/Dev/L_BirdSpecies` (every species perched and flying, with
  cameras), `tools/bird_shoot.sh <out> [camera prefix]` shoots it offscreen (`-game -RenderOffscreen`).

## The player's pigeon (`blender/birds/hero_pigeon/`)

`SK_FeralPigeon_Hero` is not built by `build_bird.py` any more: it is a generated model fitted onto the species' own
skeleton (same `SKEL_FeralPigeon`, clips and `ABirdActor`). Distant pigeons keep `SK_FeralPigeon`. Every paid generation is
pinned in `gen.json` (raw files in the ignored `gen/`).

1. Views and model on hi3d (front and back of a blue-bar pigeon with its wings spread level; side views of a spread wing
   don't come out right in image models), feather scan sheets on Higgsfield (`gpt_image_2_5`, one sheet each for the
   wing and the tail plus coverts). `cut_feathers.py` cuts the sheets into 53 alpha feathers.
2. `decimate.py` brings the 2M-triangle model down to 160k (`gen/hi3d_dec.blend`). Then `build_hero_pigeon.py`
   (Blender, needs `build_bird.py FeralPigeon --hero` once for the template rig and body):
   `fit.py` turns the model into the bird's frame. The model came out upright from the view from below, so the script
   pitches it, lifts the neck so the eyes land on `eye_l`/`eye_r`, and bends the wing roots onto the skeleton's.
   It cuts the generated wings, the tail beyond its coverts and the generated legs, and reduces the body to 30k
   triangles (normal map baked from the original, albedo 4096). Skin weights come from the template body and are
   smoothed. The flight feathers are one scanned card per feather bone (`p1-p10`, `s1-s17`, `tf.*`), the coverts are the
   template's covert cards re-mapped onto the scanned coverts, and the legs are the template's.
   Slots: `Plumage` (M_BirdHeroBody: opaque, one-sided), `Skull` (the head without the bill, hidden in first person),
   `Feathers` (M_BirdPlumage), `Bare`. About 36k triangles in all.
3. `make_morphs.py` recolours the base into the colour morphs in `morphs.json` (checker, dark checker, spread, pied,
   ash-red, barless, white, brown) by what each pixel is (bar black, neck sheen, eye and skin, blue-grey ground) and
   where it is on the body (the checker's covert cells and a pied bird's white patches are 3D patterns). `ABirdActor`
   picks a morph per bird from its seed, by how common each is in a city flock (`UBirdSpeciesLibrary::PigeonMorphs`), or
   uses `Morph` when it is set.
4. `unreal/scripts/import_hero_pigeon.sh` imports it (textures, then the mesh, one process each).

Player controls on any bird with a hero body (`ABirdActor`): `SetWingPose(SpreadL, SpreadR, StrokeL, StrokeR, StrokeAmp,
Flare, TailFan, LegsDown)` drives the wings, tail and legs directly every frame. `SetFirstPerson(true)` hides `Skull`,
holds LOD0, widens the bounds and sweeps the wings forward by `ViewSweepDeg` (45) and down by `ViewDroopRad` (0.2).
`UBirdSpeciesLibrary::HasFirstPersonBody(Id)` is true when the hero body has a `Skull` slot.
Bone names in Unreal have `_` where Blender has `.` (`humerus_L`, `tf_L_3`).

Check: `tools/pigeon_shoot.sh <out>` (builds `/Game/Dev/L_HeroPigeon`, not committed, and shoots it offscreen: every
morph close up and flying, the old far body beside the new one, and first person through a wingbeat).
