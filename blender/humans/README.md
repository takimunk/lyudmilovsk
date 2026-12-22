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
