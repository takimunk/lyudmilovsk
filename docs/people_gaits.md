# Townsfolk gaits and calm idles

The ~900 townsfolk used to share one walk (UAL `Walk_Loop`) and one standing idle. Now each person walks and stands in a
way of their own, chosen from a small set of shared clips, so nothing is added per body (same clips in memory for
everybody, two bytes on each body, a few compares per drawn person per frame).

## The clips

Posed procedurally with `blender/humans/poser.py`, like the run (`run_clip.py`), on the clips' body (Guy_a), then
baked by `retarget_clips.py` like the rest (`clips.json` sources `gait` and `calm`).

| Clip | Script | Belt at rate 1 (Guy_a) | Who |
|---|---|---|---|
| `A_Human_Walk_Child` | gait_clips.py | 1.50 m/s, 2.5 steps/s | children (bodies 0.55-0.8 of Guy_a: ~0.9-1.2 m/s on them) |
| `A_Human_Walk_Old` | gait_clips.py | 0.70 m/s, stooped, soft knees | 75+, a third of 66-74, everybody with a cane |
| `A_Human_Walk_Heavy` | gait_clips.py | 0.85 m/s, wide track, sway | generated look weight >= 0.72 (~7%) |
| `A_Human_Walk_Hurry` | gait_clips.py | 1.45 m/s, leaning, arms pumping | the late (`FPerson::bHurry`), the nervous (persona nerve > 0.8), anyone outdoors in the rain, and anyone (not child/old/bag) going faster than 1.3 m/s x body size |
| `A_Human_Walk_Pockets` | gait_clips.py | 0.85 m/s, hands in pockets | 14% by their own number, 45% outdoors below 6 C |
| `A_Human_Walk_Back` | gait_clips.py | 0.75 m/s, hands behind the back | 16% of men 45+, 3% of the rest |
| `A_Human_Walk_Bag` | gait_clips.py | 0.90 m/s, bag in the right hand | a model with a shopping bag or string bag (accessories.py puts them in the right hand) |
| `A_Human_Idle_Shift` | calm_idles.py | 11 s | weight from leg to leg |
| `A_Human_Idle_Look` | calm_idles.py | 12 s | looking round |
| `A_Human_Idle_Cold` | calm_idles.py | 9 s | rubbing the hands, a breath into them |
| `A_Human_Idle_Back` | calm_idles.py | 10 s | hands behind the back, an older man waiting |

Every walk lands the left heel at phase 0.156 (as the shared Walk), so the game switches walk <-> walk <-> run on the
same foot. The planted foot moves back at exactly the belt: the game plays each at `GaitSpeed / (belt x body size)`
(split between rate and stride as before), so the feet don't slide.

## In the game

- `tools/residents/gait_hints.py` writes `Content/PeopleData/town_gaits.json` from `blender/residents/looks.py`: each
  generated person's build (`w`) and what the model carries in the right hand (`c`: bag, cane). Rerun it after any
  change to looks.py or to the town's people (`--check` says whether it is stale). Hand-made models have no entry.
- `UPeopleLifeSubsystem::LoadGaitHints` reads it once when the life loads; `GaitOf` picks the walk and the calm set
  by age, build, carry, persona (nerve, curiosity), being late, cold and rain outdoors, and the person's own number
  (stable); `ANpcBody::SetGait` is told it every frame with the persona.
- `ANpcBody::Drive` plays `PeopleGait::Walks[...]` with its belt; `PlayCalm` takes turns among the calm set
  (`PeopleGait::CalmSets`: adult, child, elder, cold, restless) for standing and looking. Talk listening keeps its own mix.
- A clip that is not imported yet falls back to the shared Walk / StandIdle, so the code is safe before the import.

## Checking

Cloud (no Guy_a): `python3 tools/residents/bpyrun.py blender/humans/gait_clips.py -- --standin --preview /tmp/g` and
`.../audit_clips.py -- --standin --glb Saved/ClipSources/gaits.glb --prefix Gait_` (calm: `calm.glb`, `Calm_`).
Stand-in audit 2026-12-22 (round 2): idles severity 0; walks 0-8.2, all of it "pop" (knee/toe angular
acceleration at heel strike or toe-off, larger at the child's and hurried walk's quick cadence); no slide over the
limit, no seam, no hyperextended knee or elbow, no hand inside the body. The standing knee at mid-stance ~12 deg (old
26), the heel strikes with the toes up 12-17 deg (old 5), the rear hand swings ~20 deg behind the hip (child, hurry
more), the hurried walk's elbows ~45-50 deg. Looping previews: `gait_clips.py -- --standin --preview DIR --loops`
writes DIR/<Clip>.webp (three-quarter view, ground stripes moving at the belt).

## On the Mac (bake and import)

```sh
Blender -b -P blender/humans/gait_clips.py -- --preview Saved/GaitClips      # Saved/ClipSources/gaits.glb on Guy_a
Blender -b -P blender/humans/calm_idles.py -- --preview Saved/CalmIdles      # Saved/ClipSources/calm.glb
Blender -b -P blender/humans/retarget_clips.py                                # full bake (safe: --only may not merge)
Blender -b -P blender/humans/audit_clips.py -- --only Walk,Walk_Child,Walk_Old,Walk_Heavy,Walk_Hurry,Walk_Pockets,Walk_Back,Walk_Bag,StandIdle,Idle_Shift,Idle_Look,Idle_Cold,Idle_Back --tag gaits --sheets all
# then import as usual (unreal/scripts/import_life_anims.py) with :8000 closed; it makes the A_Human_Walk_* / Idle_* assets
```

The `--sheets all` contact sheets of `Walk` and `StandIdle` are the "before", the new clips' the "after" on the real
body. Check `Idle_Back`, `Idle_Cold`, `Walk_Pockets`, `Walk_Back` and `Walk_Bag` for hands sinking into the coat on
Guy_a (tuned on the stand-in's capsules): the offsets are named in the scripts.

## Round 2: setting off, stopping, turning, sitting, talking (branch people-moves-1222)

- **Setting off** starts the walk at a toe-off (left 0.77 or right 0.27 by the body, each body up to 0.08 of a
  stride off it by its own number, so a group setting off together doesn't march in step), not at a random moment.
- **Stopping** finishes the step under way (the walk goes on small and slow until a heel is just down, at most 0.4 s),
  then blends into the idle from two planted feet.
- **Turning on the spot** (facing turning faster than ~60 deg/s while standing) steps round in short quick steps
  (the person's walk at stride 0.3) instead of swinging the body on planted feet; not while a manner plays its own
  standing clip (a phone call, a smoke: the walk cut it and it began again after every turn).
- **Sitting** (`blender/humans/sit_idles.py`, source `sit`): Sit_Upright, Sit_Lean (needs a back: sofa, armchair,
  read_seat, bench, booth, club_seat), Sit_Forward, Sit_Cross, Sit_Prim, Sit_Kid. `MannersOf` picks a set (PeopleGait::
  SitSets) by age, sex, build and the seat (`SlotSeat`, from FSlot::Kind once at load): children Sit_Kid, older women
  Sit_Prim, at a table upright, heavy people the poses whose hands sink least, young men Sit_Forward, with a back
  mostly Sit_Lean. SitIdle stays among them.
- **Talking** (`blender/humans/talk_clips.py`, source `talk`): Talk_Calm / Talk_Lively / Talk_Explain while speaking
  (reserved / warm / practical by persona warmth, nerve, sex), Listen_Clasp / Listen_Hip / Listen_Chin among nods while
  listening (polite / sceptical / thoughtful, children their own mix); heavy builds get the `_Heavy` variants (hands
  posed against a heavy belly and hip).
- Stand-in bodies: `standin_rig.build(kind=adult|child|slim|heavy|old)`, `audit_clips.py --body KIND`.

Stand-in audit: talk clips 0-1.6 on every body with the `_Heavy` variants for heavy ones; sitting 0 on adult, child
and slim; on the heavy stand-in every seated clip has a forearm or hand 3-8 cm into the belly or thighs (Sit_Lean
worst: heavy people don't get it), on the old one Sit_Cross / Sit_Prim a hand 3-4 cm into a thigh. To check on the Mac
on the real heavy residents; the fix would be `_Heavy` sitting variants like the talk ones.

### Round 3: heavy and old variants, hands that hold something

- **Seated** (`sit_idles.py`, measured on the stand-in's surface): Sit_Upright_Heavy, Sit_Lean_Heavy, Sit_Forward_Heavy,
  Sit_Cross_Heavy, Sit_Prim_Heavy, Sit_Prim_Old; each 0 on the bodies it is for (audit:
  /mnt/project-files/people-moves-1222/sit/audit_round2.md). SitSets: heavy builds only the `_Heavy` ones (SitIdle
  left out: its hands sink into a belly), a heavy one at a table Sit_Upright_Heavy, a heavy older woman Sit_Prim_Heavy,
  an older woman past 70 Sit_Prim_Old.
- **Standing** (`blender/humans/stand_holds.py`, source `hold`): our own **Fold_Arms** (each hand on the other upper
  arm, fingers round it) replaces the UAL FoldArms everywhere (calm and listening sets, the talk mix, the FoldArms
  manner; the UAL one plays only till ours is imported), **Fold_Arms_Heavy** (forearms on the belly's top) for heavy
  builds, which never get the UAL fold. **Idle_Back_Heavy**, **Idle_Cold_Heavy** (calm_idles.py) in the heavy calm
  sets (CalmSets[1]); **Walk_Pockets_Heavy**, **Walk_Back_Heavy** (gait_clips.py, same belt and footfall) for heavy
  walkers now and then (8 %, 35 % in the cold; men past 45 12 % behind the back).
- **A hand that holds something**: anybody whose model carries a cane or a bag (town_gaits.json `carry`) stands with
  the calm set CalmHandFull (StandIdle, Idle_Shift, Idle_Look) and listens with the hands down (the child's set); a
  dog's leash in the hand (HoldLeash) does the same while held, and its walker drops pockets / hands behind the back
  for the plain or heavy walk and doesn't take up the hurried one.
- Previews and audits: /mnt/project-files/people-moves-1222/stand/. Phone (UAL) could not be audited in the cloud.

Mac (round 3): `stand_holds.py`, `calm_idles.py`, `gait_clips.py`, `sit_idles.py`, then `retarget_clips.py`, the audit
with `--only Fold_Arms,Fold_Arms_Heavy,Idle_Back_Heavy,Idle_Cold_Heavy,Walk_Pockets_Heavy,Walk_Back_Heavy,Sit_Upright_Heavy,Sit_Lean_Heavy,Sit_Forward_Heavy,Sit_Cross_Heavy,Sit_Prim_Heavy,Sit_Prim_Old,Phone --sheets all`,
and the import. Look at Fold_Arms on Guy_a by eye (the stand-in gave 35-50 deg wrist bends).

Mac: as above, plus `sit_idles.py` and `talk_clips.py` before the full `retarget_clips.py`, then the audit with
`--only Sit_Upright,Sit_Lean,Sit_Forward,Sit_Cross,Sit_Prim,Sit_Kid,Talk_Calm,Talk_Lively,Talk_Explain,Talk_Explain_Heavy,Listen_Clasp,Listen_Clasp_Heavy,Listen_Hip,Listen_Hip_Heavy,Listen_Chin,Listen_Chin_Heavy --sheets all`
and the import. In the game check: a walker stopping at a counter (no slide over the blend), two people turning to
talk, a child and an older woman on a bench, heavy people sitting, the 0.7 s blend from SitDown into each sit.
