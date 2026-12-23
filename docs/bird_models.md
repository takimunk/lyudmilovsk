# Bird models from hi3d scans

Since 2026-11-21 the birds' bodies are hi3d scans of photoreal reference pictures; the rig, wing and tail feathers,
legs, clips, LODs and the Unreal side are still `blender/birds/build_bird.py`'s. The species kept on the old procedural
body are listed below.

## What a bird is made of now

| Part | Source |
|---|---|
| Body, head, bill, painted eye | the hi3d scan mesh (wings, legs and the tail plate cut off, holes refilled), decimated to LOD0 20k / 8k / 3k / 1.3k tris; its own uvs, its texture in a 2048 cell of the 4096 atlas |
| Skeleton | the template rig carried onto the scan: `warp()` maps the template body axis onto the scan's centreline and scales each cross-section so the template skin lands on the scan skin (points outside the skin are moved, not scaled). Bone names, hierarchy, clips and the folded pose = Idle frame 0 / bind = spread are unchanged (the flight thread's SetWingPose / SetWingLevel contract) |
| Bill and tail length, wing outline | measured on the scan: bill and tail lengths, and each primary/secondary runs to the photographed wing's trailing edge. The wingspan still comes from species.json (solve_size) |
| Wing and tail feathers | procedural cards on the wing bones (they fold as before). Wing cards are painted from the scan's own wing photo (`wing_paint`, below), colour-matched to the back |
| Legs | procedural (the scan's legs are cut off) |
| Hero body | the same, LOD0, atlas capped at 4096; the scan head and the face round the bill base go to the Skull slot (hidden in first person) |

## Pipeline and commands

All from the repo root; Blender only one process at a time when the Mac is short of memory.

1. **Reference sheet** (Higgsfield `generate_image`, model `gpt_image_2_6`, quality high, 4k, 4:3, opaque): 4 species
   in columns, rows front / left side / back, standing, body ~20 degrees nose-up, both wings raised in a steep V clear of
   the body (the prompt is in `blender/birds/scans/sheets.json` with every sheet's job id, url, sha256). Long-necked
   birds: neck stretched straight and level (sheet 11).
2. **Cut**: `python3 tools/birds/cut_sheet.py blender/birds/scan_raw/sheet_N.png Id1 Id2 Id3 Id4`
   -> `blender/birds/scan_raw/<Id>/views/{front,back,left,right}.png` (right = mirrored left).
3. **3D**: `python3 tools/birds/hi3d_mcp.py bird-submit Id ...` (v3.0 high_quality, texture + PBR, 45 pts each), then
   `python3 tools/birds/hi3d_mcp.py bird-poll` until every model is downloaded to `scan_raw/<Id>/model.glb`. The client
   talks to the hi3d MCP directly with Claude Code's OAuth token from the keychain (allowed by Dima for exactly
   `Bash(python3 tools/birds/hi3d_mcp.py:*)`: no redirects, no background). Sidecars: `blender/birds/scans/<Id>/hi3d.json`.
   hi3d runs at most ~20 tasks at once (error 10030106: submit the rest later).
4. **Build**: `tools/birds/scan_build.sh [--no-prep] Id ...` (env `BIRD_FAST=1` skips the raw/blend/lint renders,
   `BIRD_LOCK=<script>` wraps each Blender run). It runs
   - `tools/birds/scan_prep.py` (Blender): orient (mirror symmetry), level the body, centreline + landmarks (body end,
     bill base), radius/colour maps -> `scans/<Id>/scan.npz` (committed); body cut + fill + LODs ->
     `scan_raw/<Id>/body.npz`, `body_tex.png`; wing photo -> `wing.npz`; whole scan decimated -> `full.npz`;
   - `build_bird.py <Id> --scan` with `BIRD_SCAN_MODE=S` -> `blender/birds/export/<Id>/` (+ previews);
   - `tools/birds/compare.py <Id>` -> `renders/birdmodels/<Id>_old_raw_new.jpg`.
   Hero: `BIRD_SCAN_MODE=S Blender -b --python blender/birds/build_bird.py -- <Id> --hero --scan --previews`.
   Whole set: `tools/birds/night_run.sh blender` and `tools/birds/night_run.sh import` (T0_FILE = a file with the start
   time; each loop takes a species once its build is newer than that).
5. **Unreal**: `tools/birds/import_queue.sh Id ... hero:Id ...` (each waits for a slot in `tools/wait_ue_queue.sh`, then
   `unreal/scripts/import_birds.sh`: textures, import onto the species' existing skeleton, hues; ~8 min per species).
6. **Sheets**: `python3 tools/birds/contact_sheet.py [old_checkout] [Id ...]` -> `renders/birdmodels/contact_N.jpg`
   (OLD previews from a checkout that still has the procedural exports, default `~/projects/lyudmilovsk-wt/birdskel`).

Raw pictures and the 2M-triangle models stay local (`blender/birds/scan_raw/`, git-ignored); urls and hashes are in the
sidecars.

## `blender/birds/scans/overrides.json`

Per species, all optional:

| Field | Used by | Meaning |
|---|---|---|
| `lateral` (`x`/`y`), `flip` | scan_prep | the model's mirror axis / forward sign when the automatic guess is wrong |
| `beak_base`, `body_end` | scan_prep | landmarks as fractions of the side section's length |
| `pitch_deg` | scan_prep | extra body levelling |
| `centreline: medial` | scan_prep | ridge of the side section's distance map instead of chord middles (S-necks) |
| `tail_cut`, `cut_margin`, `root_margin`, `tris0` | scan_prep | where the tail plate is cut (u), how far outside the cleaned body radius the cut lies (and at the wing roots), LOD0 budget |
| `wing_paint` | build_bird | `art` (default: flight feathers painted from species_art.py, coverts from the photo), `photo` (all wing cards from the photo), `art_all` (no photo: two-tone wings where matching to the back goes wrong) |
| `mantle` (`u`, `deg`, `detail`, `blend`) | build_bird | the scan texture over a back region (u along the body, deg round it: 90 = straight up) pulled toward the region's median colour, `detail` of the fine variation kept: one calm mantle instead of hi3d's pale and streaked islands |
| `back_patch` (`u`, `deg`, `smooth`, `lift`, `sink`) | build_bird | a smooth sheet over the back region (radius from scan.npz, gaussian-smoothed, wing-root holes filled as a membrane), scan verts under it pressed in, the faces wholly under it dropped; painted in its own 256 px atlas cell from the colour map. For hollow or ragged wing roots |
| `wing_match` (`dorsal`/`ventral`) | build_bird | how far the wing photo's colour is matched to the body (default 0.85; 0 = the photo's own colour, where the match came out wrong) |
| `keep_old` | people | the reason a species stays on the old body (the build may run, but don't import it) |

## Adding a species or re-scanning one

Add it to `Content/BirdsData/species.json` and `species_art.py` as before (the procedural description still drives
the wings, legs and the plumage of art cards), make a sheet row for it, cut, submit to hi3d, poll, then
`tools/birds/scan_build.sh <Id>` and look at `renders/birdmodels/<Id>_old_raw_new.jpg` and its back view before
importing. A re-scan: replace the views, submit again, rebuild (old models move nowhere: `scan_raw/<Id>/model.glb` is
overwritten, its sidecar keeps every run).

## Kept on the old body (2026-11-21)

- **MuteSwan, GreyHeron**: the S-shaped neck. The chord centreline loses the head; the medial centreline reaches it,
  but the template's neck pose then folds the head onto the chest. Fix: re-scan with the neck straight and level
  (`blender/birds/scan_raw/sheet_11.png`, sheets.json entry 11, already cut: `cut_sheet.py ... MuteSwan GreyHeron
  Cormorant`), about 90 hi3d points; the balance was 9 points that night.
- **CommonSwift**: the scan (clinging pose) broke into debris.
- **BlueTit**: folded wing/scapular cards stick out of the scan body.
- **CommonBuzzard**: the wing-root cut is huge (the back is hollow) and the far wing sticks up.

## Known flaws

- The tail-cut cap is a smooth, slightly pale disc at the tail base on small birds; Fieldfare shows a pale arc on the
  shoulder. Shoulder bumps from the scan's raised wing roots.
- Spread wings in flight are still cards (the template's planform with the scan's outline and colours), ragged on
  small birds.
- Legs are procedural, not the scan's.
- The scan texture has hi3d's uv islands: lint reports uv_stretch on the scan body (no z-fights).

## Wanted next

- New species requested by the brook item: **Kingfisher** and **White-throated Dipper** (sheet + hi3d, ~90 points).
- MuteSwan and GreyHeron from sheet 11.
- Scan legs instead of procedural ones; scapular card row over the shoulder seam.

## 2026-12-22: clips reworked, skin-weight fix, clip checks

Done in the cloud (no scan data there: `scan_raw/` is local, so every check ran on the procedural bodies; the clips and
the rig are the same in scan mode). Sheets: `renders/birds-1222/`.

- **Skin weights after `separate()`** (`bake_mesh`): when lint's separate left a crowded body feather out it deleted its
  vertices, and the weights, looked up by vertex position afterwards, slid onto the wrong bones for every later vertex:
  BlueTit, GreatTit and TreeSparrow had coverts, underwing coverts and humerals standing up to 0.36 body lengths off the
  folded wing (spikes over the head, sticks round the feet; spread wings looked fine). Each vertex now carries its builder
  index through separate. BlueTit is one of the old-body species, so this was in the game.
- **Legs** blend between standing (IK) and flying (tucked) instead of switching at perch 0.5: Hop, Takeoff and Land had a
  one-frame leg pop.
- **Walk**: a foot is planted 60% of the stride and moves back exactly strideCm per clip (Unreal plays Walk at speed /
  strideCm); before it slid (grey heron 11.8 cm per step, herring gull 3.1, rook 1.7, sparrow 0.9; now 0). A stride too long
  for the legs lowers the body (magpie). Head-bobbers (`head_bob`) hold the head still in the world while the body walks
  under it (drift 0.001 cm per frame), then thrust.
- **Takeoff** (0.5 s, ends on Flap's frame 0): crouch, the legs push while the wings sweep up fully open, then 1-2 whole
  first downstrokes (by wingbeatHz, at most 7 Hz so they read at 30 fps), tail fanned, legs folding up.
- **Land** (0.7 s, Unreal's distance mapping 0 / 0.45 / 0.7 kept): flare with the body pitched up, wings raised and the hands
  cupped, tail fanned down, legs swinging forward; one backpedal stroke; touchdown on bending legs, wings held up, folded
  with a quiver.
- **Flap**: the arm sweeps forward on the downstroke and back on the upstroke (a figure-eight at the tip), pronated on
  the downstroke, wrist flexed and hand swept back with the primaries parted on the upstroke; the body rises on the
  downstroke, the head held level. Loops close (seam kink <= 1.02 of the clip's own largest velocity change).
- **Glide** trims all the time (wing against wing, a little roll, hands, tail twist and fan, head), whole cycles over 2 s.
- **Idle / Look / Alert**: head saccades by size (35 ms for small birds .. 160 ms for a swan), held between; breathing at a
  size rate; tail flick; a wing settled into place; weight from foot to foot. **Preen** ends in a shake. Idle frame 0 is
  still the plain perched pose (Unreal's fold reference).

Tools: `tools/birds/bpy_run.py` runs build_bird.py on the pip `bpy` (Cycles CPU renders);
`tools/birds/bird_anim_check.py` (build_bird `--anim-check`, `--anim-sheet`, `--model-sheet`): loop seams and kinks, pops,
planted-foot slide, held head, clip joins (Idle-Takeoff-Flap, Glide-Land-Idle), cards standing off the folded bird,
wing/tail vertices pushed into the body; clip contact sheets (`BB_CLIPS`, `BB_PHASES`, `BB_VIEWS=side,front,q,top`).

**Rebuild on the Mac**: every species (the clips are in each species' glb). Scan species with their heroes:
`tools/birds/morning_run.sh` followed by the 34 ids of `night_run.sh`'s SP list (species and hero imported and committed
together). The five old-body species, procedural:
`for s in MuteSwan GreyHeron CommonSwift BlueTit CommonBuzzard; do /Applications/Blender.app/Contents/MacOS/Blender -b
--python blender/birds/build_bird.py -- $s --previews --lint; done; tools/birds/import_queue.sh MuteSwan GreyHeron
CommonSwift BlueTit CommonBuzzard`, then commit `unreal/Lyudmilovsk/Content/Birds/<Id>`.

Still weak: the spread wing's covert rows read as flat blocks from above (big birds most); the gull's pale block and grey
streak (scan wing photo) could not be checked without `scan_raw`; preening and sleeping still bury a few wing feathers
under the lifted wing (up to 7 mm on a tit); legs procedural.

## 2026-12-22 afternoon: scan bodies judged (renders/birds-1222/scan/)

`<Id>_before_after.jpg` (morning S build left, now right), `<Id>_model.jpg`, `<Id>_clips_side.jpg`,
`<Id>_clips_front.jpg` for the ten species (Rook, HerringGull, FeralPigeon, HouseSparrow, Starling, BlueTit, MuteSwan,
GreyHeron, CommonBuzzard, BarnSwallow).

- **HerringGull's back**: the pale block between the wing roots and the grey streak on the folded wing were hi3d's
  texture islands over a scan back torn by the raised wing roots. `back_patch` lays a smooth sheet there and `mantle`
  calms the colour: one grey mantle. Triangles 33449 -> 31940, atlas unchanged.
- **BlueTit, CommonBuzzard** (old body kept for the hollow back / cards through it): same treatment. The blue tit's
  back is one smooth olive mantle now (29k tris, was 30k), but its folded wing cards still stick out behind; the
  buzzard's hollow crease is gone, but from above the back still reads as a dark striped box. Both stay `keep_old`.
- **Spread wings from above**: the covert rows read as stacked flat blocks partly because every covert card carried the
  painted feather's pale tip; the coverts now take the painted light only faintly (flight feathers keep it). Calmer,
  but the rows are still flat steps (the cards are planar, one row over the next): a real fix wants curved covert cards
  or a shaded covert sheet.
- **MuteSwan / GreyHeron**: the scans hold the neck curled flat on the back; the body cannot be saved by the build
  (a straight-neck sheet is needed, sheet 11). The heron's underwing coverts show as two dark slabs from below.
  Both stay `keep_old`.
- Feathers through the body (`bird_anim_check` "inside", deepest point): see the report of the day; Sleep is the worst
  clip on every species (the head tucked into the scan's shoulder).

## 2026-12-22 evening: wing coverts, feathers out of the body, takeoff/landing, signature motions (cloud, procedural bodies)

Before/after: `renders/birds-1222/wings_before_after_<MuteSwan|GreyHeron|CommonBuzzard|FeralPigeon|HerringGull>.jpg`,
`takeoff_land_before_after_FeralPigeon.jpg` (also in `/mnt/project-files/anim-1222/birds/`). New sheet:
`build_bird.py --wing-sheet` (left wing from above and below, Flap from above, two 3/4 views).

- **Coverts** (`build_wing`, `lay_card`, `covert_var`): each covert drapes (h = a + b t + c(t - t^2): down toward the row
  it covers, bowed over it) instead of a straight shelf; per feather a little longer/shorter (+-7%), neighbours
  staggered along their length (+-6%, tips zigzag), yawed +-3 deg; rows shorten toward the body (no square block end);
  gcovert/pcovert/median/lesser cells in 2-3 variants a shade apart (`TONE`: x0.95, x1.045). Marginal underwing coverts
  under the leading edge (from below the lesser coverts' bare underside read as a plank). Slotted hands: the outer five
  primaries part further when spread (`SLOT`: the primaries' emargination; GreyHeron 0.3). Flight feathers' under
  layer 3 columns instead of 5 pays for it: **tris down 3-5% in every species (e.g. MuteSwan 27440 -> 26136, buzzard
  31132 -> 30012), atlas sizes unchanged (2048), atlas fill +2.2 points.**
- **Feathers kept out of the body** (`body_collide*`): every pose of Takeoff, Flap, Glide, Bound, Land and Sleep is
  tested against the body skin (linear-blend skinned, BVH, ray parity like the check); first the whole wing is shifted
  off the skin along the pressed-in points' mean normal (at most 4% of the bird's length), then each flight feather
  turns about its root, each by the smallest amount found by bisection (continuous: no frame-to-frame flicking).
  Head/neck skin and the tail are left out, and the ground clips and Preen too: there the fixes jolted the wrist
  feathers (pop metric 2-3x) more than the few mm they saved. Anim check (39 species, deepest wing/tail vertex inside
  the body, mm, max / median over species): flight 35.3 / 8.9 -> 17.5 / 4.1 (tertials and greater coverts 35.3 ->
  10.9; what is left is the tail root in the rump, ~1400 of the ~1850 remaining vertices), Sleep 35.5 / 11.1 -> 16.5 /
  0.0 (23 species at 0), Preen 17.5 / 3.2 -> 8.0 / 2.1, ground clips unchanged (max 16.4, median 2.4). Inside vertices
  in all: 6949 -> 1850. The check's rest set now counts the folded wrist tucked against the neck's base (a head turned
  off it was reported as wing "pushed in").
- **Takeoff** holds the climb (~32 deg body pitch) through the first downstrokes and levels only over the last 40%
  (it dropped to level as the legs left: a nose-over). **Land** stays level on the approach and stands up into the
  flare (to ~48 deg) only over the last metres (from 0.2 of the clip, i.e. ~2 m out; it used to hang near upright for
  half the clip). `pitch_Takeoff` / `pitch_Land` in `<Id>_anim.json`. Joins Idle-Takeoff-Flap and Glide-Land-Idle
  exact (0.000 cm in all 39).
- **Signature motions**: the wagtail pumps its tail in Look, Alert, Hop, Walk, Peck and Eat (Idle had it), whole pumps
  per clip; rooks, crows, jackdaws and the raven walk with a swagger (roll and yaw x1.8, the stepping side's wing
  lifting off the flank); swan and cormorant fly with the neck straight (it kept the perched S); heron S-fold, swift
  sickle glide and the long glides were there already. Preen turns the head round over 0.66 s and back over 0.5 s.

Every loop still closes (seam kink <= 1.08, Flap of the corvids and eagles), feet slide 0.07 cm at most.

**Rebuild on the Mac**: every species again (wing geometry, atlas cells and clips all changed): the 34 scan species with
`tools/birds/morning_run.sh` + `night_run.sh`'s list, the five old-body species as in the section above, then
`import_queue.sh` and commit `Content/Birds/<Id>`. Check the scan species' wing photos still land on the coverts
(`wing_photo_key` gets the draped, yawed cards). Collision adds ~1-2 min per species.

Still weak: tail roots in the rump in flight (left out of the collision on purpose); the albatross and golden eagle
keep 15-17 mm in Sleep/flight; from below the inner secondaries/tertials still read as a panel; the ground clips keep
their few mm; Preen's wrist up to 8 mm.

## 2026-12-22 night: round 3 (engine timing, tail and head out of the body, sleeping head)

Before/after: `renders/birds-1222/r3_<GoldenEagle|BlackBrowedAlbatross|Rook|HerringGull|HouseSparrow>.jpg` (Sleep from
behind, Glide from below and from the side; also in `/mnt/project-files/anim-1222/birds/`). Numbers: `bird_anim_check`
on all 39 procedural bodies, round 2 (`origin/anim-birds-1222`) against now.

**Engine** (`ABirdActor`, bird life; uncompiled here, see docs/birds.md "Unreal"):
- **Takeoff**: the sim moved a bird off its perch on the first frame (launch velocity 2.5-3.5 m/s up) while the clip still
  crouched for 0.18 s: the body was 10-20 cm up with its legs pushing on nothing. Now a near bird (tier 0-1) stays on the
  spot for `LyudBirds::TakeoffSpring` = 0.18 s, the clip's feet leaving at 0.36 of its 0.5 s. A flushed bird (no crouch in
  its life) went straight from standing to Flap with its legs down: it plays Takeoff from the legs' last push
  (`ABirdActor::Launch(0.3)`).
- **Land**: every landing starts 4 m out and its speed is min(cruise, max(1.2, 1.4 x distance)) m/s, ~1.75 s for the
  last 4 m whatever the bird. The clip went by distance alone (flare full at 1 m, feet at 0 for every species), so the
  0.175 s braking stroke crawled through the last metre at a quarter speed and a sparrow flared like a swan. Now by the
  bird's size: glide from DStart = min(4, 3.2 DFull), full flare at DFull = clamp(0.45 + 1.6 L, 0.6, 2.2) m (sparrow 0.7,
  pigeon 1.0, rook 1.2, swan 2.2), the stroke on the clip's own clock but held at the legs reaching forward (0.6) until
  DTouch = clamp(0.12 + 0.25 L, 0.12, 0.5) m, then the feet onto the spot exactly as the body arrives (0.7). Played
  against the sim's approach (offline): a sparrow is in the full flare 0.5 s before touchdown and holds its legs out
  ~0.3 s, a swan 1.3 s and ~0.8 s.
- **Joins**: Takeoff ends on Flap's frame 0 and Land on Idle's, but the next loop started at a random time (a 0.12 s
  blend between two different wingbeats): now it starts at frame 0 after them.
- **Flap / glide** (`TickFlight`): a Fly started with a pause (its first segment was 0 s long); climbing (> 0.9 m/s) or
  slow (< 0.6 cruise: just up, braking, coming to the hand) it beats, 15% faster at most; going down (< -0.9 m/s) a
  glider stops beating after a beat and a half and glides on, the steady flappers (corvids, starling, swan, cormorant)
  set their wings on the way down too (before: never); tits and finches keep their burst-and-dip. No woodpeckers in
  species.json.
- **Ground turns** (`Place`): hoppers (gait Hop/Both) standing about turn in hops, up to 100 deg each in 0.1 + 0.0015 L s
  with a lift of 0.35 x hip height, a short beat between, the toes letting go of the branch for it; walkers turn at
  their size's pace (0.07 + 0.002 L s smoothing: a pigeon 0.13 s, a swan 0.37 s; it was 0.07 s for all).
- **Looking**: a watched thing more than max(30 cm, 2.5 body lengths) away (the hero, a cat, a hawk) is looked at with
  one eye, the bill turned 60 deg off it (pigeons 70, hawks and falcons 15), the eye nearer the target kept, switched at
  a saccade now and then; food on the palm and the ground at its feet over the bill.

**Models** (`build_bird.py`, same triangles and atlases in all 39):
- **Tail roots** (`_tail_out`, every clip): the rump skin (fluffed, crouched, the legs tucked, the tail out of its
  perched roof) closed over the central tail feathers' roots, up to 17.5 mm in the golden eagle and 16 mm in the
  albatross. The whole fan slides back along each feather's own line by the deepest point's excess over its rest depth
  (a max of continuous depths, three passes, at most 3% of the length; no turning, which flicked). Tail vertices pushed
  in, flight: 420 -> 0.
- **Sleep**: the head was turned back with the bill pointing down the flank and the head sunk 20-63 mm (median 20) into
  the shoulder. The pose now lays the bill back along the shoulder (head -16 instead of -30, neck not drawn down) and
  `_head_out` lifts the head out of the trunk's skin (allowing 2.5% of the length: the face tucked in the scapulars) and
  then up off the folded wing it lies on, at most 10% of the length. Head in the trunk: 63.3 / 20.2 -> 26.7 / 8.9 mm
  (max / median). The wing collision asleep keeps the wing off the trunk only (against the head too, or skipping
  whatever was nearest the head, the feathers under it flicked from frame to frame: 1-2 cm one-frame jumps in the
  small birds).
- **Inner secondaries and tertials** (`sec_var`): each its own length (+-3.5%), louvre twist and droop, so from below
  they catch the light a shade apart; subtle on the big raptors, whose inner wing still reads as a block from below
  (the underwing coverts' straight rows).

Anim check, all 39 (deepest wing/tail vertex inside the body, mm, max / median over species): flight 17.5 / 4.1 -> 4.2 /
0.0, ground clips 16.4 / 2.4 -> 5.3 / 0.0, Preen 8.0 / 2.1 -> 6.6 / 0.0, Sleep 16.5 / 0.0 -> 22.1 / 4.8 (the head now
lies on the folded wing: the check counts the coverts and outer secondaries under the face as inside; gulls the most).
Inside vertices in all 1850 -> 1040. Pops: no clip worse than 1.6% of the length per frame; loops close (kink <= 1.08);
joins exact; feet as before. `bird_anim_check` has `headin` (head into the trunk in Sleep/Preen/Idle) and the sheet views
`qb` (behind, above) and `below` (the ground hidden).

**Rebuild on the Mac**: every species (clips changed: tail in every clip, Sleep; wing cards changed: inner
secondaries): as in the evening section (`morning_run.sh` + `night_run.sh`'s list, the five old-body species,
`import_queue.sh`, commit `Content/Birds/<Id>`). Compile `BirdActor.cpp`, `BirdLife.cpp`, `BirdSim.cpp` (Mac clang,
-Wshadow / -Woverloaded-virtual as errors). Look at, in game: a flushed sparrow and a pigeon taking off (crouch then
launch, no legs-down flapping), a pigeon / gull / swan landing on a roof edge or the water (the flare distance, the
legs reaching, feet on the spot), a sparrow on the feeder turning to face the hero (hops), a gull or crow watching the
hero side-on with one eye, crows and starlings gliding down to land, a roosting bird asleep (head on the back).

Still weak: Preen still buries the head in the shoulder (up to 66 mm on the albatross; moving it there put the head in
the wing the bill works on and cost wrist jolts); asleep the face rests on the wing coverts with a few cm of them under
it; from below a raptor's inner wing is still a block (needs curved / staggered underwing coverts).

## 2026-12-23 night: round 4 (covert rows, the underwing from below, Preen's reaches, the sleeping face off the coverts)

Before/after: `renders/birds-1223/r4_<CommonBuzzard|HerringGull|FeralPigeon|Rook|HouseSparrow>_<wing|preen|sleep>.jpg`
(also in `/mnt/project-files/anim-1223/birds/`). Numbers: `bird_anim_check` on all 39 procedural bodies (the cloud has
no `scan_raw`), round 3 (`origin/anim-birds3-1222`, checked with this round's `bird_anim_check.py`) against now.
Triangles never above round 3 in any species and LOD0 (max 30536 -> 30400, median 25524 -> 25324; e.g. buzzard 30012 -> 29828, herring gull 27352 -> 27200), atlas sizes unchanged (2048), fill +1 to +4 points (median 0.15 -> 0.16).

**Covert rows** (`build_wing`, `covert_var`, `covert_shade`): the spread wing's median and lesser coverts read as
stepped shelves (also on the scan bodies: they share the wing cards).
- Longer coverts on the same roots, so every row runs half way or more over the next: median 16 -> 18.5, lesser
  10/8 -> 12.5/10.3, the primaries' lesser 11 -> 12.5 (template mm x the wing factor); rows closer (lesser 10.2/13.8 ->
  9.8/13.0, median 6.6 -> 6.2).
- No row edge is a straight line: each feather slides along its length by an alternating zigzag (3.5%), a random
  amount (5%) and a slow wave along the row (6%), so the rows' spacing varies along the wing and they run into each
  other.
- Their cells are their own (`contour:<style>:c<n>`, `gcovert`, `pcovert`, `underwing`): `covert_shade` darkens each
  toward its base where the row in front lies over it (a soft occlusion band brightening into the exposed tip, -38% at
  most), a little along its sides (the neighbours' shingled edges), blurs the pattern's hard edges and eases its
  contrast 45% toward the feather's median colour (a full-strength pale fringe outlined every covert: rows of scales).
  On scan species it is applied after the wing photo (`wing_photo_cell`). Body contour feathers are unchanged.

**The underwing from below** (raptors, heron, gulls, albatross; `species_art.UNDERWING`):
- A new row of median underwing coverts between the greater and the marginal ones (LOD0), so from below the inner wing
  is rows of feathers grading into each other instead of one plank; the marginal row moves forward a little.
- New tracts with field-guide patterns: `uwmedian`, `uwmarginal`, `uwprimary` (under primary coverts: the buzzard's dark
  carpal patch), `secondary_u` / `primary_u` (the flight feathers' undersides). Buzzard: buff coverts mottled and
  chevroned brown, dark carpal, pale barred flight feathers with a broad dark trailing edge and dark fingers; golden and
  white-tailed eagles dark coverts, barred grey (golden) or blackish flight feathers; sparrowhawk and peregrine barred
  throughout; heron grey coverts, white at the bend of the wing, dark flight feathers; gulls white coverts, pale grey
  flight feathers, black-tipped primaries (black-headed gull's dusky hand); albatross white centre, black margins.
  Species without an entry keep `underwing` for every row (the rows' fallbacks).
- The flight feathers' lower layer (LOD0) carries the underside cell (`card(key_under=...)`) and then spans the whole
  vane (the upper side's colour round a middle strip read as stripes). Same triangles.
- Long arms (9+ secondaries) vary the outer secondaries' lengths too (`sec_var`, +-1.9%): a trailing edge of separate
  rounded tips.
- Paid for by the humerals (hidden under the scapulars and tertials): plain 3-column cards without a lower layer.

**Preen** (`preen_reaches`, 4 s instead of 3): the head was turned 145 deg back into the shoulder (up to 66 mm in the
trunk). Now up to four reaches, solved per species at build time: the breast, the folded wing's coverts (the wing
drooped a little), the flank under the lifted wing (wing raised 34 deg and opened), the back. For each, the body and
wing are set and a patch of plumage is the target (a cone of the trunk's skin round a direction, lifted into the
feathers, or the outer face of the folded wing); a random search plus Nelder-Mead finds the head's turn, the neck's own
bend (`nyaw`, new in `solve_pose`), neck and head pitch, tilt and the neck drawn out a little (at most 4.5% of the length)
so the bill tip lies on the plumage while no skull point is inside the trunk's skin (re-skinned each try: the shoulder
is partly the neck's) or within 0.6% of it, the open bill doesn't go through the skin and no wing feather is inside the
skull. A reach the neck can't make (bill more than 12% of the length off: a sparrow's back and under-wing) is left out
and its time goes to the others. Between reaches the head swings on the least detour found that keeps it out all the
way (an arc up, up-and-forward, forward or up-and-back, or up past the perched pose); it nibbles only while at a reach.
`_head_out` guards Preen too (0.4% of the length allowed). The log prints `PREEN <Id> <reach> [...] {miss_mm,
skull_in_mm}` and each swing.

**Sleep**: round 3 lifted the head out of the shoulder and then up off the folded wing, at most 10% of the length in
all: a gull's head needed 42 mm out of the shoulder and 55 more up, so its face stayed among the coverts (22 mm).
Asleep the cap is 20% of the length and the lift is found again up to four times: the head lies on top of the wing.
(A solved sleeping head, like Preen's, held the head up off the back and read as a bird looking round; not kept.)

`bird_anim_check`: `headin` samples 16 phases (was 4) and reports `skull_mm` (the head without the bill, which may work
in the plumage); `BB_HEADIN_DEBUG=<clip>` prints the deepest vertices. `build_bird`: `BB_ONLY=<clips>` builds the
others as two-frame stubs (debugging), `BB_PREEN_DEBUG=1|exit`, `BB_HEAD_DEBUG=<clip>`, `BB_FRAME_DEBUG=<clip>:<frame>`.

Anim check, all 39 (max / median over species, mm; round 3 -> now):

| | round 3 | now |
|---|---|---|
| Sleep: wing feathers in the body | 22.1 / 4.8 | 9.1 / 0.0 (gull 22.1 -> 0, buzzard 15.3 -> 0, sparrow 10.1 -> 4.6) |
| Sleep: head in the trunk (skull without the bill) | 26.7 / 9.0 (23.4 / 9.0) | 22.6 / 2.7 (19.3 / 2.7) |
| Preen: head in the trunk (skull without the bill) | 67.8 / 19.1 (67.8 / 19.1) | 32.1 / 2.7 (32.1 / 0.0) |
| Preen: wing feathers in the body | 6.6 / 0.0 | 8.2 / 0.0 (the wing lifted for the under-wing reach; Preen stays out of the wing collision) |
| flight / ground clips: wing in the body | 4.2 / 0.0, 5.3 / 0.0 | 4.7 / 0.0, 5.3 / 0.0 |
| wing / tail vertices inside, all clips, all species | 1040 | 194 |
| loops (kink), joins, feet | 1.08, 0.000 cm, 0.07 cm | same |

Preen's head in the trunk, per species: albatross 67.8 -> 6.6 (skull 0), herring gull 59.2 -> 28.6 (skull 0: the bill
tip in the breast feathers), rook 35.6 -> 0, buzzard 22.5 -> 4.9 (skull 0); the one worse is the feral pigeon, 29.4 ->
32.1: a single head-feather tip at the breast reach (11 vertices before). Preen's largest frame-to-frame acceleration
(the open bill's jaw bone) rose from 23.7% to 28.5% of the length at most (median 17.0 -> 18.3%); no clip pops beyond
round 3's 34.5%. `tools/birdsim/run.sh test`: 253 passed, 12 failed; nothing it builds or reads changed this round (only Python in blender/birds and tools/birds), so the failures are the base's.

**Rebuild on the Mac**: every species (wing cards, atlas cells, Preen and Sleep in every glb): the 34 scan species with
`tools/birds/morning_run.sh` followed by `night_run.sh`'s list, the five old-body species procedural (`for s in MuteSwan
GreyHeron CommonSwift BlueTit CommonBuzzard; do /Applications/Blender.app/Contents/MacOS/Blender -b --python
blender/birds/build_bird.py -- $s --previews --lint; done`), then `tools/birds/import_queue.sh` with all of them and
commit `unreal/Lyudmilovsk/Content/Birds/<Id>`. Preen's solve adds ~1 min per species. No engine change (Preen is a
one-shot: the 4 s clip ends in OnActionFinished as before). Look at: a gull, buzzard or heron overhead (the underwing:
rows, the buzzard's carpal patch and dark trailing edge), the spread wing from above on a landing gull or pigeon (no
stepped shelves), a pigeon or rook preening on a roof (four reaches, the head never inside the shoulder), a roosting
gull or sparrow asleep (head on the back, not sunk in the wing). On the scan species check the coverts' shade over the
wing photo.

Still weak: Preen's bill misses its feathers by up to 35 mm (white-tailed eagle's back; median over all 154 reaches 0.7 mm, 6 over 20 mm) on short-necked birds (the one-bone neck: they lose
the back reach); a few head feather tips still dip into the breast at the breast reach (single vertices); the scan
species' wing photo under the new covert shading could not be checked in the cloud.
