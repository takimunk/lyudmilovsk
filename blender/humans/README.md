# Humans (realistic, rigged, MakeHuman-based)

Every person in the club is built from **MakeHuman data through MPFB2** (CC0 base, CC0/CC-BY
clothes and hair, see [SOURCES.md](SOURCES.md)), adapted by our scripts, and imported into Unreal
on one shared skeleton.

## Pipeline

```sh
blender/humans/fetch_assets.sh                    # once: MPFB2 extension + MakeHuman asset packs
/Applications/Blender.app/Contents/MacOS/Blender -b -P blender/humans/build_humans.py -- [names] [--preview]
unreal/scripts/import_humans.sh [names]           # editor closed on this checkout
```

- `build_humans.py` holds one spec per character (`CHARACTERS`): MakeHuman macros (gender, age,
  weight, height, ethnicity), extra face/body targets, skin, hair, eyebrows, garments, tailoring
  rules, recolours, extras (sleeve covers, headset). Output: `blender/humans/<name>.blend` and
  `blender/humans/export/human_<name>.glb` (local only: LFS quota), `--preview` renders
  `renders/humans/<name>_{front,side,face}.png`.
- `mpfb_pipeline.py`: MPFB wrapper (human, rig, assets, face keys, export: modelling targets folded
  into the basis, all meshes joined into one skinned mesh).
- `tailor.py`: refits garments around the body (oversized hoodie, wide jeans), recolours textures,
  splits the tie, drops baked wear normal maps.
- `seat_anims.py`: four seated loops baked per character (see below).
- `unreal/scripts/import_humans.py`: `/Game/Characters/Humans/<Name>/SK_<Name>` + `Anims/A_<Name>_*`
  + materials on the masters `Humans/Materials/M_Human{Skin,Cloth,Hair,Eye}` (skin uses a
  subsurface profile), skeleton `/Game/Characters/Humans/SK_Human_Skeleton` shared by all.

## Skeleton and face

`root > pelvis > spine_01 > spine_02 > spine_03 > neck_01 > head > {jaw, eye_l, eye_r}`, arms
`clavicle_l > upperarm_l > lowerarm_l > hand_l > {thumb,index,middle,ring,pinky}_0{1,2,3}_l`, legs
`thigh_l > calf_l > foot_l > ball_l` (UE4 mannequin names, 56 bones). Retarget from Manny/Quinn with
an IK Retargeter (UE5 Manny has spine_04/05 and neck_02, map spine_03 to spine_05).

Morph targets on every mesh section that moves with the face: 52 ARKit face units (`eyeBlinkLeft`,
`jawOpen`, `mouthSmileLeft`, ...) and 15 visemes (`aa_02`, `p_b_m_21`, `sil_00`, ...).

Rest pose: standing A-pose, origin on the floor between the feet. **In UE the meshes face +Y**, so
an actor faces +X at yaw -90 (same as the mannequin).

## Seated loops (`A_<Name>_Sit_*`)

Origin = the floor under the chair-seat centre; the character faces its desk. Seat top 47 cm, desk
top 76 cm, keyboard 55 cm in front, mouse 26 cm to the right of it, monitor ~95 cm in front at
~112 cm. Place a SkeletalMeshActor at the chair position with yaw = (direction to the screen) - 90.

| Anim | Length | What |
|---|---|---|
| `Sit_KeyboardMouse` | 4 s | playing: left hand on WASD, right hand flicks/clicks the mouse |
| `Sit_Gamepad` | 6 s | gamepad over the lap (the pad is part of the mesh of characters that only game on it) |
| `Sit_Browse` | 8 s | surfing: right hand scrolls and clicks, left forearm on the desk |
| `Sit_ChinRest` | 9 s | reading with the chin on the left hand, right hand scrolls |
| `Sit_LeanBack` | 10 s | slouched back, legs stretched, lazy mouse |
| `Sit_Stream` | 14 s | streamer: plays, glances at the chat screen to her right, talks (jaw) and waves to the webcam on top of the monitor |
| `Sit_Idle` | 12 s | the owner: leaning back, hands on the desk, slowly looking around |

Owner only (`stand_anims.py`, all in place, the level moves/turns the actor):

| Anim | Length | What |
|---|---|---|
| `StandUp` | 2.4 s | from `Sit_Idle` to standing; ends 12 cm in front of the chair point (toward the desk) |
| `SitDown` | 2.4 s | exact reverse of `StandUp` |
| `Walk` | 1.4 s loop | in place, 0.75 m/s along the mesh's +Y; translate the actor at that speed, turn it while walking |
| `StandLook` | 8 s loop | standing at the booth window, hands clasped, looking straight ahead, small nods |

Every character bakes only its own loops (spec `loops`) with its own `style` (lean, pelvis tilt,
feet apart/crossed/tucked/stretched/wide, elbows, twist, gaze), so no two people sit alike. The bake
prints `ANIM <rig> <loop>: clean` or the frames where forearms/hands come closer than 7-9 cm to each
other or to the spine.

## Townsfolk walks (`gait_clips.py`, `A_Human_Walk_*`)

Seven walks of our own, posed procedurally on the clips' body like `run_clip.py` and carried over by
`retarget_clips.py` (clips.json source `gait`, actions `Gait_<Clip>`, each clip `"walk": true` with its own `"belt"`).
Numbers at Guy_a's size (the game scales by body size); belt = ground covered at rate 1:

| Clip | Belt m/s | Steps/s | Frames | What |
|---|---|---|---|---|
| `Walk_Child` | 1.50 | 2.50 | 24 | quick and bouncy, arms free and a little wide, the head bobbing, little heel roll (bodies 0.55-0.8) |
| `Walk_Old` | 0.70 | 1.58 | 38 | stooped ~15 deg, head up to look ahead, knees never past 12 deg, short low steps, side sway |
| `Walk_Heavy` | 0.85 | 1.71 | 35 | wide track, 4.5 cm sway over each foot, arms held out 17 deg, heavier heel strike, trunk a touch back |
| `Walk_Hurry` | 1.45 | 2.07 | 29 | brisk, leaning 5 deg, elbows 71-80 deg pumping, long stride, head carried forward |
| `Walk_Pockets` | 0.85 | 1.71 | 35 | hands in the front pockets (riding on the pelvis and thighs), shoulders up as in the cold |
| `Walk_Back` | 0.75 | 1.54 | 39 | a stroll, hands clasped at the small of the back (the left holds the right wrist), chest open |
| `Walk_Bag` | 0.90 | 1.82 | 33 | a bag in the right hand: arm near straight (elbow 10 deg) 8 cm off the thigh, +-6 deg, trunk 3 deg left |
| `Walk_Pockets_Heavy` | 0.85 | 1.71 | 35 | `Walk_Pockets` for heavy builds: the hands in the pockets of a heavy body's front (measured on standin_rig's heavy body, scaled to the rig), elbows further out |
| `Walk_Back_Heavy` | 0.75 | 1.54 | 39 | `Walk_Back` for heavy builds: the hands on a heavy body's back, the elbows wide round its hips |

Every walk: the left heel strikes at phase 0.156 (A_Human_Walk's, so walk<->run swap on the same foot), one cycle = two
steps, a seamless loop (periodic in the phase; the swing joins the stance with its own velocity). The foot rolls
heel -> flat -> ball, the contact point moving back at exactly the belt (no slide at rate 1). The pelvis height is
solved per moment (as high as lets both legs keep the style's knee bend), smoothed into the arc over the standing leg;
it sways, yaws and lists, the chest turns against it, the head is held on the gaze. Elbows are IK'd with the upper arm
turned so they fold the natural way. Body surfaces (pockets, the small of the back, the thigh beside the bag) are
ray-cast on the body mesh and lengths measured on the rig, so the script runs unchanged on Guy_a.

    Blender -b -P blender/humans/gait_clips.py -- [--standin] [--only Walk_Old] [--preview DIR] [--no-export]
    Blender -b -P blender/humans/audit_clips.py -- --standin --glb Saved/ClipSources/gaits.glb --prefix Gait_

`--standin` poses on `standin_rig.py`'s body (the cloud; never import that bake); `audit_clips.py --standin` audits a
source glb directly on the stand-in. Audit on the stand-in (2026-12-22): all seven clean but for angular "pops"
(severity 1.6-3.8: 5-11 deg/frame^2 at the knee/thigh/toes at heel strike or toe-off, the leg's reversal there).

## Calm standing idles (`A_Human_Idle_*`, `calm_idles.py`)

Four slow, small loops for background townsfolk, posed procedurally on the clips' body with `poser.py`
(clips.json source `calm`, actions `Calm_<Clip>` in `Saved/ClipSources/calm.glb`), in place, origin on
the floor between the feet, facing -Y in Blender:

| Clip | Length | What |
|---|---|---|
| `Idle_Shift` | 11 s | standing easy, the weight over onto one leg and back: the free hip drops, its knee bends, heel peels; shoulders tilt against the hips and settle; hands loose, trailing |
| `Idle_Look` | 12 s | looking round: left (a glance up), ahead, right, back over the right shoulder, ahead; the chest follows the head a beat later, the weight goes toward the side looked to |
| `Idle_Cold` | 9 s | shoulders up, rubbing the palms in front of the chest, one breath blown into the cupped hands, a small bounce on the knees/toes |
| `Idle_Back` | 10 s | an older man waiting: the right hand holds the left wrist at the small of the back, chest open, slow weight shift, once up onto the toes |
| `Idle_Cold_Heavy`, `Idle_Back_Heavy` | 9 s, 10 s | the same for heavy builds: the hands rub before a heavy chest (as far out again as its front is: measured, `build_dz`) with the elbows out, and rest on a heavy back with the elbows wide |

Heavy builds: the plain `Idle_Cold`'s hands and forearms sink 5-9 cm into a heavy chest and belly; the game picks the
`_Heavy` variant for heavy builds as for the talk clips. The `_Heavy` variants are the plain clips with the reach
moved out by how far a heavy body's front, back and sides stand out of the posing body's (rays onto standin_rig's heavy
body scaled to the rig, and onto the rig's own mesh), so on the Mac they measure Guy_a against that heavy shape.

Every motion is a periodic function of the loop's time (sines with whole cycles per loop, or `pkeys`, a
smooth periodic curve through keys), so loops are seamless in pose and velocity. Feet: the ball of each
foot fixed on the floor (ankles 20-22 cm across, up to 5 cm along, toes out 8-12 deg), the sole flat
unless the heel lifts about the ball. The pelvis height comes from the legs (each knee bent >= 6 deg, a
smooth minimum over the two). Arms by IK with the upper arm rolled so the elbow folds as a hinge.

```sh
# the cloud (no Guy_a): pose on the stand-in, contact strips, audit
python3 tools/residents/bpyrun.py blender/humans/calm_idles.py -- --standin --preview /tmp/calm
python3 tools/residents/bpyrun.py blender/humans/audit_clips.py -- --standin --glb Saved/ClipSources/calm.glb --prefix Calm_ --out /tmp/calm/audit
# the Mac: pose on Guy_a, then the bake (retarget_clips.py) and the audit as usual
Blender -b -P blender/humans/calm_idles.py
```

## Seated idles (`A_Human_Sit_*`, `sit_idles.py`)

Six ways of sitting, slow 10-12 s loops posed procedurally on the clips' body with `poser.py` (clips.json
source `sit`, actions `Seat_<Clip>` in `Saved/ClipSources/sit_idles.glb`, `pelvis: abs`). The house chair
(seat_anims.py / sit_pc.py): actor origin on the floor under the seat's centre, facing -Y in Blender, seat
top 47 cm, its front edge 22 cm ahead; Sit_Lean assumes a backrest at the seat's back edge (22 cm behind
the origin), 40 cm tall, tilted back 10 deg. Every loop keeps the shared seated pelvis (0, -0.01, 0.567)
of SitIdle/SitDown/StandUp within ~1.5 cm and starts/ends on its own base pose, the planted feet near
sit_pc's spots (ankles 12 cm out, 44 cm ahead: within 0-8 cm, Sit_Lean's legs 6 cm further out), so a
0.7 s cross-fade from SitDown and into StandUp shows no jump. The game picks one per person (lead's C++):

| Clip | Length | Who | What |
|---|---|---|---|
| `Sit_Upright` | 12 s | anyone neutral: a default adult, a visitor waiting, a polite listener | upright, knees ~90 deg, feet flat side by side, palms down on the thighs near the knees; once a weight shift onto the left buttock, once the right hand slides toward the knee (fingers tap) and back |
| `Sit_Lean` | 12 s | a relaxed or tired adult, men more, a regular at ease (needs a backrest) | leaning back against the backrest (the pelvis rolled back 16 deg, the trunk 19 deg more), legs a little forward, hands loosely on the thighs; once the right hand goes over to the left knee, rests, returns |
| `Sit_Forward` | 11 s | a young man, a worker on a break, someone bored, worried or waiting for news | leaning forward, forearms on the thighs near the knees, hands loosely together between the knees, head up, looking left, ahead, right |
| `Sit_Cross` | 12 s | a confident or chatty adult, women and men; a teen trying to look grown | the right knee over the left, the top foot ~15-20 cm off the floor bobbing slowly, the left foot flat; hands clasped on the top knee; small looks |
| `Sit_Prim` | 12 s | an older woman (a babushka), a strict or tidy person | knees and ankles together, back straight, hands folded in the lap (right over left), small head turns |
| `Sit_Kid` | 10 s | children only (the seat is high for them) | hands on the seat's front edge beside the thighs, the lower legs swinging in turn, feet pointed and off the floor, a fidgety look round with the body following |

Floor: `Sit_Kid`'s feet swing off the floor on purpose, so it has no clips.json `floor` pass and
audit_clips.py waives its floor (and slide) check (`NO_FLOOR`); `Sit_Cross`'s top (right) foot is free
(`FREE_FOOT`: no planted runs, no slide). Hands rest ON the thighs/lap/knees: their height comes from the
thigh's surface measured on the body's own mesh (a ray onto the thigh's front per tenth of its length,
the seated thigh's top) plus 2.5 cm (forearms 2 cm), so the same clip played on a heavier or older body
sinks them less; arms never reach full stretch (eased onto 98.5% of the reach). Lean angles are fitted on
the rig (the back's skin onto the backrest's plane; the shoulders over the elbows on the thighs).

Heavy builds and old bodies: a clip is posed once and played on every body, so hands placed on an average
body's thighs went 3-8 cm into a heavy body's belly (the forearms) and thighs (the hands). So five clips also come
as `<Clip>_Heavy` (`Sit_Upright_Heavy`, `Sit_Lean_Heavy`, `Sit_Forward_Heavy`, `Sit_Cross_Heavy`,
`Sit_Prim_Heavy`), posed on the same rig against standin_rig's heavy body (scaled to the rig's pelvis height, as
talk_clips.py does): its thighs' top surface (the same ray profile) for the hands' height, and audit_clips' proxies
of its torso and thighs carried on the rig's bones, the elbow swung out / the wrist lifted while the forearm or hand
would be inside them. The hands rest further toward the knees, the elbows out past the belly, the feet 3.5 cm wider
and the knees out over them (Sit_Lean_Heavy: the hands on the thighs, the right hand to its own knee instead of across
the belly; Sit_Forward_Heavy leans 37 deg instead of 45, the elbows near the knees, the hands past them; Sit_Prim_Heavy:
knees apart, the folded hands nearer the knees). Pick `_Heavy` for heavy builds. An old body's shorter spine lowers the
shoulders ~2 cm, and the hands with them: Sit_Cross's resting hand is 1 cm higher on the knee for everyone, but
Sit_Prim's folded hands would hover ~5 cm over an adult's lap, so `Sit_Prim_Old` (the hands 2.8 cm higher) is for old
bodies and the plain Sit_Prim for the rest.

```sh
# the cloud (no Guy_a): pose on the stand-in, four-body contact sheets + looping webps, audit on each body
python3 tools/residents/bpyrun.py blender/humans/sit_idles.py -- --standin --preview /tmp/sit --loops --loop-step 1
for k in adult child slim heavy old; do
  python3 tools/residents/bpyrun.py blender/humans/audit_clips.py -- --glb Saved/ClipSources/sit_idles.glb \
    --prefix Seat_ --body $k --out /tmp/sit/audit --tag $k --sheets none
done
# the Mac: pose on Guy_a (writes Saved/ClipSources/sit_idles.glb), bake, audit
Blender -b -P blender/humans/sit_idles.py
Blender -b -P blender/humans/retarget_clips.py -- --only Sit_Upright,Sit_Lean,Sit_Forward,Sit_Cross,Sit_Prim,Sit_Kid,\
Sit_Upright_Heavy,Sit_Lean_Heavy,Sit_Forward_Heavy,Sit_Cross_Heavy,Sit_Prim_Heavy,Sit_Prim_Old
```

`audit_clips.py --body KIND` plays a clip on `standin_rig.build(kind)` (adult, child, slim, heavy, old:
the same 56 bones and bone directions, other lengths and clay; the pelvis translation scaled by the
kind's pelvis height, as UE's AnimationScaled does), to see where a shared clip's hands sink into a
heavy body or float off a slim one.


## Conversation clips (`A_Human_Talk_*`, `A_Human_Listen_*`, `talk_clips.py`)

Standing talk, each a different person, posed procedurally on the clips' body with `poser.py` (clips.json source
`talk`, actions `Talk_<Clip>` in `Saved/ClipSources/talk_clips.glb`), in place, feet planted as the calm idles
(ankles ~21 cm across, knees >= 6 deg). For the speaker's turn and the listener's (ANpcBody::Drive
`EPersonPose::Talk`, `SetTalkTurn`); the game adds the head's look at the partner, the breathing and the mouth on
top, so the clips keep the face ahead and move the head only in small nods and tilts. Hands change shape with the
gesture (open palm offering, a pinch, a loose point, a loose fist); wrists stay near the forearm's line.

| Clip | Length | Who | What |
|---|---|---|---|
| `Talk_Calm` | 10 s | reserved, older or cool persona, low warmth; any sex | small gestures from the waist, one hand at a time (the other hangs), a palm turned up once, a pinch to make a point; the stresses nod in head and chest |
| `Talk_Lively` | 10 s | warm, talkative (high warmth), younger adults; women and men; children too | both hands up, palms open and up to offer, a count on the fingers (one, two, three), a shrug with the palms up, leaning in |
| `Talk_Explain` | 11 s | confident, practical persona (high nerve), men more often; giving directions | the left hand in the trouser pocket, weight on the left leg; the right shapes a thing, points off once (the head goes with it), chops "here ... and there" |
| `Listen_Clasp` | 10 s | polite, reserved listener, older people, shop staff | hands loosely clasped before the belt (right over left), small nods, slow weight shift, a thumb fidgets |
| `Listen_Hip` | 9 s | self-assured, impatient or sceptical listener (high nerve), adults | right fist's knuckles on the right hip, weight on the right leg, head tilted, a nod now and then |
| `Listen_Chin` | 12 s | thoughtful, older or intellectual listener | right forearm across the waist holding the left elbow, left fingers at the chin, rubbing it once, one slow nod |

Heavy builds: the clips are posed once and played on every body, so a hand placed on an average body's hip,
pocket, belt or across the waist sinks 6-12 cm into a heavy belly. The four touching clips therefore come twice:
`<Clip>_Heavy` (`Talk_Explain_Heavy`, `Listen_Clasp_Heavy`, `Listen_Hip_Heavy`, `Listen_Chin_Heavy`) is posed on the
same rig against standin_rig's heavy body surface (scaled to the rig), so on a heavy body the hands touch (the clasp
rests on the belly's front, the hip fist sits out on the wide hip, the hanging arm swings wider). Pick `_Heavy` for
heavy builds and the plain one for the rest; the touching clips are `fit: false` (no clearing on the fit bodies),
the two free-handed speaking clips are cleared as usual. Children: Listen_Chin and Listen_Hip read adult (like
FoldArms) - better left to grown-ups.

```sh
# the cloud (no Guy_a): pose on the stand-in, previews on five bodies (sheets + looping webps), audit per body
python3 tools/residents/bpyrun.py blender/humans/talk_clips.py -- --standin --preview /tmp/talk --loops
for k in adult child slim heavy old; do
  python3 tools/residents/bpyrun.py blender/humans/audit_clips.py -- --body $k --glb Saved/ClipSources/talk_clips.glb --prefix Talk_ --out /tmp/talk/audit --tag $k
done
# the Mac: pose on Guy_a (writes Saved/ClipSources/talk_clips.glb), then the bake (retarget_clips.py) and the audit
Blender -b -P blender/humans/talk_clips.py
```

## Folded arms (`A_Human_Fold_Arms*`, `stand_holds.py`)

Our own folded-arms loop instead of UAL's `Idle_FoldArms_Loop` (`FoldArms`, retargeted: fitted to Guy_a's chest, its
hands end up off the arms with the fingers spread on a broad chest, the arms sinking into heavy backs and sides).
Posed procedurally on the clips' body with `poser.py` (clips.json source `hold`, actions `Hold_<Clip>` in
`Saved/ClipSources/stand_holds.glb`), feet and body as the calm idles.

| Clip | Length | Who | What |
|---|---|---|---|
| `Fold_Arms` | 12 s | adults, slim and old (not children: their shorter arms put the hands into their own forearms; the game keeps FoldArms off children) | the forearms crossed over the chest, the left above and behind, the right below and in front; each hand ON the other arm above the elbow, its fingers wrapped round it; a slow weight shift, breathing that lifts the fold, the forearms drifting a few degrees, once a hitch of the shoulders that lifts and settles the fold, the right fingers tapping twice, the head looking about a little |
| `Fold_Arms_Heavy` | 12 s | heavy builds | the same person on a heavy body: elbows out and forward, the forearms crossed resting on the upper belly's front, each hand on the other arm at the elbow of a broad arm |

How a hand goes on the other arm: both arms are laid out first (the elbow from the shoulder, the forearm from the
elbow, as directions in the chest's frame; IK exact), then each hand is bent at the wrist toward the other upper arm (the
least bend that puts the palm's middle 3 mm off its skin, the arm's radius measured on the build's mesh, the arm's parts
blended by a soft minimum so the contact never jumps), its palm facing the arm and its fingers turned round it, and then
each finger curled until it lies on the arm (a bisection per finger: no spread fingers, none into the arm). The plain
clip is posed against the rig's own arms and checked against an old body's torso too; `Fold_Arms_Heavy` against
standin_rig's heavy body scaled to the rig (as `talk_clips.heavy_surface`). The game should pick `Fold_Arms` for
adult/slim/old and `Fold_Arms_Heavy` for heavy builds (replacing `FoldArms`).

```sh
# the cloud (no Guy_a): pose on the stand-in, previews on five bodies (sheets + looping webps), close-ups, audit per body
python3 tools/residents/bpyrun.py blender/humans/stand_holds.py -- --standin --preview /tmp/hold --loops
python3 tools/residents/bpyrun.py blender/humans/stand_holds.py -- --standin --no-export --close 0,6.5 --close-bodies adult,heavy
for k in adult child slim heavy old; do
  python3 tools/residents/bpyrun.py blender/humans/audit_clips.py -- --body $k --glb Saved/ClipSources/stand_holds.glb --prefix Hold_ --out /tmp/hold/audit --tag $k
done
# the Mac: pose on Guy_a (writes Saved/ClipSources/stand_holds.glb), then the bake (retarget_clips.py) and the audit
Blender -b -P blender/humans/stand_holds.py
```

## Character editor (MakeHuman sliders + house rules)

MPFB2 is the editor: Sims-style sliders (gender, age, weight, height, ethnicity) plus ~1000 face and
body morphs, skins, hair, clothes. Each character's body lives in `presets/<name>.mpfb.json`
(written on the first build). To edit: Blender > sidebar > MPFB > load that human preset, move the
sliders, save it back to the same file, rebuild. `cast_rules.json` then clamps everyone into one
style: the same proportions model, age/height/weight/muscle ranges per group (kid, young, adult,
elder) and a cap on single morphs, so characters differ but stay in one family.

## Characters

| Name | Who | Notes |
|---|---|---|
| zoomer | the hero, ~20, Russian | oversized sage hoodie, wide jeans, white sneakers |
| clerk | Station 09 office worker, ~45, Japanese | white shirt, striped tie, black sleeve covers, glasses |
| owner | club owner, ~70, Japanese, full grey hair | dark sweater, trousers, monk-strap shoes |
| streamer | young woman, lilac hair | headset with boom mic, crop top, black jeans |
| kid_boy, kid_girl | ~12-13 | tees, jeans, sneakers |
| guy_a, guy_b, girl_a, girl_b | 20-25 | tees/polo/hoodie, jeans |
