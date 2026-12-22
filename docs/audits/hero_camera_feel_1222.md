# The hero's camera feel, 2026-12-22 (branch interact-1222-cam)

The goal: being the hero should feel calm and have weight, and never make anyone sick. Owned here: `Private/HeroCharacter.cpp`
and `Public/HeroCharacter.h` (camera and movement feel only), `LyudMotion`, and the Settings page's comfort entry. The grips,
the arm motion, `HeroAnimInstance` and `HeroShadowMesh` belong to other threads and were not touched.

## How the eye moved before today

`AHeroCharacter::CalcCamera` puts the view at the **eye bones of the animated body** (`EyeLocation()`, between `eye_l` and
`eye_r`). So everything the body does reaches the camera one to one:

- the walk and run clips (driven by distance, so the bob is tied to the steps) bob and sway the head as much as the mocap does;
- a crouch eases through the pose: `CrouchAlpha` goes up at 2.2/s and `SmoothStep` is applied in `FeedAnimation`, about 0.45 s.
  The capsule shrinks at once but its base stays put on the ground, so the eyes don't snap;
- sitting down: `SitGlideT` (0.45 s, `SmoothStep`) moves the capsule onto the seat. Getting up: `TickStandGlide` (0.45 s,
  the mesh lags the capsule) and `StandEyeJump` (0.35 s, a far exit's cut). These were eased in rounds 1-2;
- a bicycle: `UHeroBikeComponent::SmoothEye`;
- `FLyudLookEase` (kitchen, diner) eases the control rotation, never the eye's position;
- the swimmer's head is held where a standing head would be (`HeroAnimInstance`, `StandHead`).

Nothing smoothed a step-up, which is a one-frame jump of the capsule. Nothing gave a landing any weight: there is no jump or
land clip, and the walk clips keep running in the air. A ladder climbed at one even speed (`FeetZ += pace x speed`).

## Audit

| Moment | How often | Before | Bar points failing (file:line before) | Rank |
|---|---|---|---|---|
| Walking and running | all the time | the clip's full head bob and sway, 1:1 | 3 easing / comfort: no amplitude control at all (`HeroCharacter.cpp:823`, `OutResult.Location = EyeLocation()`) | 1 |
| Stairs, kerbs | every town walk | one-frame jumps of the view, 15-20 cm per step | 3 snapping (the CMC's `StepUp` / floor snap reach the eye in one frame) | 2 |
| Motion settings | every comfort-sensitive player | only per-ride sliders (ship sway, cabin shake); nothing for walking, skating or the dinghy | missing option (`LyudSettings.h:31`) | 3 |
| Jump landing | often | no dip: a flat, weightless landing | 5 no visible response | 4 |
| Stopping | all the time | dead stop | small: the stop has no settle | 6 |
| Ladders | a few places (spacecraft stage, towers) | a steady glide up, no rhythm of hands and rungs | 5 response, small | 7 |
| Water in and out | on the beaches | buoyancy settling reaches the eye 1:1 | 3, small | 8 |
| Crouch in and out | birds, sneaking | eased (0.45 s, S-curve) | none: kept as it is | - |
| Sit and stand | every bench and train | eased in rounds 1-2 | none: today's feel switches itself off around them (below) | - |
| Turning | all the time | no roll | none: kept that way, no roll added | - |
| Low ceilings | doors, cellars | the eyes are 30 cm under the capsule's top | none, but new offsets could lift the view, so they are capped | 9 |

## Fixes (top down, one per commit)

1. **`lyud.Camera.Motion`** (`LyudMotion::CameraMotion`): one scale for every bob, dip and sway of the player's view.
2. **Settings > Comfort > Camera motion: full / reduced / off** (values 1 / 0.5 / 0; `ETune::CameraMotion`, ini key
   `CameraMotion`), saved like the other comfort steps, strings in ru/en/ja (`ui.settings.camera_motion`, `.0` to `.2`).
3. **The walk's bob is kept only in part.** `AHeroCharacter::FeelCamera` (called from `CalcCamera` after the seat and stand
   eases) takes the eyes over the *feet* in the body's frame. Using the feet means a crouch's capsule change can't move them.
   A low pass (critically damped, `LyudMotion::Damp`) splits that into the slow movement and the step's bob. The slow part is
   kept whole: a crouch, a bend, a look down. The bob is kept at `lyud.Camera.Bob` 0.6 (up and down) and `lyud.Camera.Sway`
   0.4 (side to side), times Camera motion. The split only applies while he is walking (it fades in from 20 to 150 cm/s over a
   third of a second), so looking around while standing still shows the bare eyes. The extra offset is capped at 5 cm up and
   down and 4 cm sideways, so the view never leaves the hidden head. Nothing above the eyes can lift the view through the
   capsule's top less 8 cm (low ceilings, door lintels).
4. **Stairs and kerbs glide.** On the ground, any change in the feet's height that a slope can't explain (more than 2.5 cm +
   0.25 x the frame's travel) is absorbed and glided out over `lyud.Camera.StepSmooth` 0.1 s, with at most
   `lyud.Camera.StepMax` 14 cm of lag. This covers step-down snaps too. In water, all of the rise and fall under the swimmer is
   smoothed over `lyud.Camera.SwimSmooth` 0.25 s (±8 cm), and so are the frames in and out of it.
5. **Landings have weight.** Falling into walking (or into water, 0.6 of it), the view dips by (fall speed − 250) / 80 cm,
   capped at `lyud.Camera.LandMax` 8, with a 0.12°/cm nod. The spring is critically damped (`lyud.Camera.LandTime` 0.16 s), so
   there is no bounce. A stop from speed settles the view by `lyud.Camera.Settle` 1.2 cm x the share of a run.
6. **A ladder has a rhythm.** While the player climbs, the view swells and eases within each rung:
   z − spacing/2π · k · sin(2π · rung phase), k = `lyud.Camera.LadderRhythm` 0.3. The pace runs from 70% to 130% and never goes
   backwards. It blends with the climber's weight and is scaled by Camera motion.
7. **Camera motion reaches the other views.** It now also scales the skates' sway, jolt and speed widening (and a fall's tip
   to the side, but not its drop or its look at the ice), the dinghy's heel in the view (the HUD gauge keeps the true angle),
   the motor ship's roll and the cabin's shake. The ship and cabin keep their own sliders; this setting multiplies them.
   View eases onto a thing (telescope, instruments, dishes, `FLyudLookEase`) are not motion and are not scaled.
8. docs/ui.md names the setting.

**It chains with the earlier eases.** `FeelCamera` treats him as not on foot while he is seated, during `StandGlide` and
`StandEyeJump`, on a bicycle, and while the ladder's weight is above 0. In those states the step glide and the dip are zero and
the bob split fades out, so `SitGlide` / `StandGlide` / `StandEyeJump` / `SmoothEye` drive the eye exactly as before. The
first view, a return from another view target (a bird, `Hero.SideCam`) after more than 0.25 s, and any jump of the feet over
80 cm (teleports, loads, doors' links) are treated as cuts, not glides. `EyeLocation()` itself is unchanged, so the hand, the
prompts and the ~160 other callers see the same eyes.

**Cost.** One function per view: a few spring steps, at most two lookups that were already cached (`FindClimber`), and cvar
reads. No allocation (the debug line formats only with `lyud.Camera.Debug 1`), no new ticking actor or component, no render
state.

## Offline check

`bash tools/camfeelsim/run.sh` mirrors the springs with the defaults. Result: 0 failures.

| | full | reduced | off |
|---|---|---|---|
| walk bob up and down (~3.6 Hz) kept | 0.57 | 0.26 | 0.16 |
| run bob up and down (~5 Hz) | 0.58 | 0.26 | 0.09 |
| walk sway sideways (~1.8 Hz) | 0.35 | 0.15 | 0.13 |
| run sway sideways (~2.5 Hz) | 0.37 | 0.16 | 0.07 |

- Stairs, 17 cm steps while walking: the view is at most 12.7 cm under the eyes, and each step is glided in 0.22 s. It never
  overshoots.
- Landing dips: 2.1 cm after a jump on the flat, 2.4 cm off 1 m, 4.7 cm off 2 m, 7.9 cm off 4 m. Each bottoms out at 0.08 s
  and is 90% back by 0.40 s. Nods: 0.26° to 0.95°.
- Settle: 0.26 cm after a walk, 0.74 cm after a run.
- Ladder: ±1.4 cm per 30 cm rung, the pace between 70% and 130%.

Other suites: `check_localization.py` and `check_data.py` show only the same problems as before (missing localized icons).
`check_unity_names.py` and `check_console_names.py` are clean.

## Risks

- **The amplitudes are chosen without seeing the clips.** If the mocap's bob was already small, 0.6 / 0.4 may feel too steady;
  tune live (below).
- **The visible body now moves a little against the view.** It still bobs fully (arms, chest, shoes when looking down), while
  the view takes 60% of the bob. This is how a real head steadies itself, but look down while running and judge it.
- **A step glide lowers the view by up to 14 cm under the eyes.** That is about chin height, still inside the hidden head.
  With the head shown (`lyud.Hero.ViewBehind`) the glide can be seen.
- **Moving floors:** a lift or an elevator climbing faster than 2.5 cm per frame while he stands still on it lags the view by a
  few centimetres (absorbed as steps). A ship's deck heave is slower than that.
- **Low frame rates take less of a step** (at 30 fps a walk absorbs about two thirds of a 17 cm step).
- The setting multiplies the ship's and cabin's own sliders, so off is off everywhere.

## Must be seen in the engine

Tune with the console, live: `lyud.Camera.Debug 1` shows the weight, the kept bob, the step glide, the dip, the movement mode
and the speed. Compare with `lyud.Camera.Bob 1; lyud.Camera.Sway 1; lyud.Camera.StepSmooth 0; lyud.Camera.Land 0;
lyud.Camera.LadderRhythm 0` (the bare eyes, as before today).

1. **Walk and run along a street (W, then Shift).** The steps should still be felt but softer: no swaying sideways, no
   bouncing horizon. Tune `lyud.Camera.Bob` (0.4-0.8) and `lyud.Camera.Sway` (0.2-0.6). If the bob reads as delayed, shorten
   `lyud.Camera.BobFilter` (0.15). Look down while running and check the body against the view.
2. **Stop from a run.** A barely visible settle, under a centimetre (`lyud.Camera.Settle`).
3. **Any stairs (a station's, a porch, the club's).** Walk up and down: one smooth rise, no stair jitter, no lag after the last
   step. Tune `lyud.Camera.StepSmooth` (0.08-0.15) and `lyud.Camera.StepMax`. Also walk up a ramp: there should be no lag on it.
4. **Jump on the flat, then off a wall about 2 m high (Space).** The dip should be small on the flat and clear off the wall,
   quick to come back, with no bounce (`lyud.Camera.Land`, `lyud.Camera.LandTime`, `lyud.Camera.LandMax`).
5. **Crouch (C, Ctrl) standing and walking, and under a low ceiling.** As eased as before. Walking, a slightly softer start.
   Standing up under the ceiling waits, as before.
6. **Sit on a bench (E) and get up (Space), and on a train seat while it moves.** Nothing new should be felt: the round 1-2
   eases only.
7. **Climb the spacecraft stage's ladder (Europa, E, W/S).** A hand-over-hand rhythm per rung, the pace never going back.
   Taking hold and letting go blend it. Tune `lyud.Camera.LadderRhythm` (0.2-0.5).
8. **Walk into the sea, swim, dive (C), come out on the beach, jump off the pier.** A smooth way in and out, a softer splash
   than a landing (`lyud.Camera.SwimSmooth`).
9. **Settings > Comfort > Camera motion: Full, Reduced, Off, in all three languages.** Walk, jump, skate (a hard turn), sail
   the dinghy. Each step should be calmer, and Off should leave no bob, no dip, no sway, no rung rhythm. The telescope and the
   instruments' view eases should be unchanged. Restart: the choice is kept.
10. **Become a bird and come back, use `Hero.SideCam` and `Hero.SideCam off`, use a door's link or teleport (F7).** No glide
   or dip on the way back.
