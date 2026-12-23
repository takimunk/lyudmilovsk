# Round 13 (i): sounds that never play, fades that never show (2026-12-23)

Base `interact-1222-r12` (9172d699), branch `interact-1222-r13i`. Kinds hunted game-wide:

1. a sound that can never play: a `/Game/Audio` path or a sound id/pool with no imported asset and no stand-in; a loop
   played through a one-shot API (`PlayEffect`, an act's sound, a tone's shot) or a one-shot where a loop is meant; a
   sound id the old audit never saw (a ternary, a wrapper, a `const char*` table, a model header);
2. a fade or animation that never runs: a Slate `OnPaint` with its own colours under a render-opacity fade, a 0 s fade,
   a material parameter no material has, a tick or timer that never runs the fade.

Quest/diary events, save fields (J) and items/icons/rewards (K) were left alone.

## Findings

| # | where | why it never worked | result |
|---|---|---|---|
| S1 | 11 acts: `ship_launch_out`, `ship_gangway_out`, `ship_hold_look`, `ship_wardrobe`, `ship_shuffleboard`, `ship_helm`, `ship_bosun_store` (tools/city/content/x_ship*.json), `px_bollard`, `px_lantern` (x_p_pier.json), `farlight_launch_out/back` (x_farlight.json); tone `ship_room` shot | `ship_creak` is imported now (`Ship/S_ship_creak_01`) and is a **loop**: `PlayEffect` plays the pool's own take before any stand-in, so every one of these started a creak nothing stops (the C++ table's `sail_mast_creak` no longer applied) | fixed: they name `wood_creak` (data alias `sail_mast_creak`, a one-shot: what they played before the import) |
| S2 | 15 clock acts (`clinic_clock`, `clinic_listen`, `cog_clock`, `xk6_watch`, `xk6_stool`, `xk6_clocks`, `t1h2_chrono`, `t1h1b_metronome`, `school_pendulum`, `school_metronome`, `ship_chronometer`, `keeper_clockwork`, `farlight_bell_wind`, `farlight_clockwork`, `kiosk_repair`) | `clock_tick` is the `clock_room` tone's loop by design and its alias `sail_stopwatch` is a loop: the acts' one-shot was a stopwatch ticking on forever | fixed: the acts name a new one-shot id `clock_wind` (talk.json alias `sail_block_click`; backlog row in docs/sound_backlog.md); the tone keeps `clock_tick` |
| S3 | acts `cinema`, `cinema_reel`, `cinema_week`, `san_film` (activities.json) | `projector_whirr` (City, imported) is a loop | fixed: `slide_click` (alias `sail_cleat_snap`), the projector's click as the lights go down |
| S4 | act `sail_wash` (x_sailing.json) | `sail_hose` is a loop | fixed: `tap_water` (alias `rest_pour`) |
| S5 | act `sp_p_pump` (x_p_serpentine.json) | `vending_hum` is a loop | fixed: `lift_start` (a motor coming on) |
| S6 | tone `lighthouse_room` shot (talk.json) | `cat_purr` is a loop (a tone's shot is a `PlayEffect`) | fixed: `purr` (alias `cat_meow`, as the cat acts) |
| S7 | tone `lighthouse_storm` shots x2 | `radio_static` is a loop | fixed: `morse_beep` (alias `radio_pips`) and `radio_tune` |
| S8 | 18 data ids: `wind_soft`, `bike_whirr`, `wheel_hum`, `tv_hiss`, `tape_hiss`, `washer_hum`, `fridge_hum`, `dryer_hum`, `waltz`, `dance_square`, `pan_sizzle`, `fire_crackle`, `choir_hum`, `piano_chord`, `footsteps_run`, `birds_morning` (acts), `bees_hive`, `frogs_reed` (sound_points.json) | no asset, no stand-in: every existing sound of their kind is a loop (removed as stand-ins 2026-12-22) or nothing fits | allow-listed (tools/check_unconnected_sounds_allow.json, a reason each): they wait for made sounds, docs/sound_backlog.md |
| S9 | C++ (every `PlayEffect` / `AttachLoop` / `PlayAt` / `LoadPool`, their wrappers, `/Game/Audio` paths and path templates) | the old scan read only the first literal of a call, `FName`-first wrappers and `Sound = "x"` lines: a ternary (`bX ? TEXT("a") : TEXT("b")`, 24 calls), `FImpl::Snd(O, TEXT("sc_.."))` (pool second), `FName TopiHeartPool(TEXT(..))`, `LyudSail::Sound::EventPool`, `RailSound/BikeSound/ShipSound(TEXT(..))` were never checked | checked now: 249 ids, all play and are the right kind (0 findings) |
| F1 | `SLyudTransitScreen` (Private/Transport/SLyudTransitWidgets.cpp:606) around `SLyudTransitDiagram` (OnPaint :231) | the screen's `SLyudFade` faded the shade, the frame and the captions in over 0.2 s, but the diagram draws every box, line and word through `FPainter` with its own colours and never read `InWidgetStyle`: the route map popped in at full inside a fading panel | fixed: `FPainter::Tint` (white by default) multiplies every colour; the diagram sets it from `InWidgetStyle.GetColorAndOpacityTint()` |
| F2 | `BaseColorFactor` (Bikes/LyudBike.cpp:268), `SlateUI` (UI/LyudWidgetComponent.cpp:139) | material parameters no builder script names | allow-listed: the glTF importer's and the engine widget material's own parameters |

Looked at and right as they are: the 22 other painters that ignore their style (station boards, cabin plates, the HUDs,
name tags, the sun glare, the poker panel, the viewfinder, the book reader...) are never under a fade, or fade by their
own alpha (`SLyudBookReader::Faded`, round 11); `SLyudDiaryScreen` and `SLyudPrompt` fade themselves and hold only
painters that read the style; every audio `FadeIn`/`FadeOut`/`AdjustVolume` has a duration; every `FadeOut` on a loop is
either auto-destroying or stopped and destroyed when it is not playing (`ReleaseLoop`, `DropLoop`); camera fades out
are each followed by their fade in; every actor or component with a `Tick` gets `bCanEverTick` (from itself or its base:
`ALyudNorthThing`, `URotatingMovementComponent`); no `FTimeline`/curve is left unticked (none are used); the
`/Game/Audio/Music/MU_festival_*` paths have the C++ table's stand-in through `LoadOrStandIn`.

Totals: kind 1, 7 fixed (36 sound fields: 32 acts, 4 tone shots) + 18 allow-listed; kind 2, 1 fixed + 2 allow-listed.

## The checks

- `python3 tools/check_unconnected_sounds.py [-v]` (~10 s): every sound id or path the C++ names, followed from where it
  is written to where it is played (all literals of a sound call's sound argument; a wrapper with a sound-named
  `FName`/`TCHAR*`/`char*`/`FString` parameter at any position, in its own file, a class's method also where the class is
  named, a header's free function everywhere; the names an argument reads: `X = ..`, `FName X(TEXT(..))`, `X[] = {..}`,
  a function's body, a range-for list; a field (`.Pool`, `->Sound`) is data and not followed; a literal assigned to a
  sound-named variable or field, also in model headers; `/Game/Audio/..%s..` templates filled with each caller's literal),
  plus the town's data as the game reads it (`Content/City/interiors.json`: acts' sounds and games' hit/miss/end and
  tones' shots are one-shots, tones' loops are loops) and the other data JSON. Fails on `silent` / `silent-data` (plays
  nothing: no pool with an imported asset or a wav awaiting import, no C++ table stand-in, not a loaded lazy pool),
  `loop-as-shot`, `shot-as-loop`, `path` (no asset in git, no stand-in where the file uses `LoadOrStandIn`).
- `python3 tools/check_dead_fades.py [-v]` (~5 s): `painter` = an `OnPaint` that never reads its `FWidgetStyle` (only
  passing it to the base `OnPaint` does not count) nor `GetRenderOpacity`; fails on `self` (such a painter calls
  `SetRenderOpacity` on itself), `pointer` (`SetRenderOpacity`/`SetColorAndOpacity` on a pointer to one), `inside` (one
  made in an `SLyudFade`'s slot or in the file of a class that fades itself), `zero` (`FadeIn(0, ..)`/`FadeOut(0, ..)`),
  `param` (a `Set*ParameterValue("Name")` that no `*.py`/`*.json`/`*.usf` outside Source names). `-v` lists every painter.
- `python3 tools/city/silent_sounds_audit.py --strict` now also fails on an interiors.json act or tone shot that is a loop.
- All three are rows of `tools/run_all_suites.sh` (section 3: `check_unconnected_sounds`, `check_dead_fades`,
  `silent_sounds.strict`); docs/testing.md item 6. Allow-lists: `tools/check_unconnected_sounds_allow.json`,
  `tools/check_dead_fades_allow.json` (a reason per line; a line that finds nothing any more fails, so it gets dropped).
- Each check was proven on the faults it is for: the pre-fix interiors.json gives the 7 `loop-as-shot` findings of S1-S7;
  the pre-fix transit file gives `inside SLyudTransitDiagram`; a scratch edit (a misspelt pool in a ternary, a
  `const TCHAR*` array with a missing pool and a loop, `AttachLoop` of a one-shot, a wrapper with the pool third, a missing
  path) gave all 7 expected findings.

Suites run: check_unconnected_sounds, check_dead_fades, silent_sounds.strict, citysim.test (909 passed),
transportsim.test/town/board, interiors.py --check (ok; regenerated output only changes the 36 sound fields). check_data
(1 problem: 37 items with no localized icon), check_localization (11 problems) and check_engine_data (1 problem: `px_radio`)
fail exactly as on the base. check_unity_names.py: 0 duplicated names; its one shadow (`LeafX`, LyudTrain.cpp vs
ForestFloor.cpp) is on the base too.

## Must be seen/heard in the engine

1. Aboard the motor ship: the launch, the gangway, the hold, the wardrobe, the helm, the shuffleboard, the bosun's store;
   on the pier the bollard and the lantern; the Farlight launch. Press E: one short wooden creak each, and walking away
   leaves nothing creaking. The saloon's room tone now and then creaks once (not a creak that never ends).
2. A clock act (the clinic's wall clock, the kiosk 6 clocks, the school pendulum, a metronome, the ship's chronometer):
   one dry click at E, no stopwatch ticking on after the act. The kiosk 6 room (`clock_room`) still ticks as its tone.
3. The cinema (and the sanatorium film): a click as the film starts, no projector whirr left running after the 90 minutes
   or after leaving.
4. Hose a dinghy down at the sailing school: a pour, not a hose that keeps running; Dariush's pump at Serpentine: a motor
   coming on, then quiet.
5. The lighthouse keeper's room: a meow now and then (no purr loop piling up); in rain, morse pips and a dial being turned
   instead of a static hiss that never stops.
6. Open the cable-car route map (the transit screen): the map itself fades in with its panel over 0.2 s, no pop; the
   station boards and the cabin plates look as before.
7. If a loop played through `PlaySoundAtLocation` turns out to be refused by the engine rather than looping (see
   silent_sounds_1222.md "Check by ear" 1), S1-S7 were silent instead of endless: either way they now make one sound.
