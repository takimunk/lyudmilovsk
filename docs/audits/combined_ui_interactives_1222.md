# Combined: the interactives (trial-1222) and the UI + sound polish (polish2-combined-1222), 2026-12-22

Branch `interact-ui-combined-1222` = `trial-1222` (`90aee51d`: main `1659d118` + interact-1222-core, -shops, -rides,
-sounds, -core2, -shops2, -rides2, -play) merged with `origin/polish2-combined-1222` (`a251e48a`: the UI polish and the
sound polish rounds 1 and 2, PRs #94, #95, #100, #101). No engine in this box: nothing here has been compiled.

## What conflicted and how it was resolved (merge commit)

| file | the two sides | resolution |
|---|---|---|
| `docs/audits/README.md` | each added its audits' lines | both kept |
| `tools/city/content/talk.json` `sound_alias` | interactives took off the loops standing in for one-shot acts (`wind_soft`, the hums, hisses, `waltz`...; docs/audits/silent_sounds_1222.md); the polish kept `wind_soft -> sail_flag_light` and added round-2 stand-ins | the removals kept (a loop through `PlayEffect` never stops); the round-2 lines added after them. `wind_soft` stays silent on purpose |
| `Content/City/interiors.json` | generated | rewritten by `python3 tools/city/interiors.py`; `--check` ok |
| `Content/City/sound_alias.json` | interactives' C++ table (+ `radio_wall -> rest_music`); the polish added only `radio_wall -> rest_music` | the interactives' table (it already holds the polish's line) |
| `strings_{en,ja,ru}.json` | the polish restyled every prompt "[E] ..." to "E — ..." (ja "E：..."), which `SLyudPrompt` now draws with a key cap; the interactives added keys next to them | union of keys (2560 each); where only one side changed a key, that side wins. One key changed by both: `ui.talk.next` (interactives added "Esc leave", the polish restyled): both, "E — next     Esc — leave", "E — дальше     Esc — уйти", "E：次へ　　Esc：立ち去る" (the hint under the subtitle, `ANpcTalkDirector::UpdateLineText`; Esc does end a talk on the interactives' side) |
| `Books/SLyudBook.h/.cpp` | interactives: `TurnFade`, a sheet fading over a freshly turned spread (painted); polish: `OpenFade`, the reader's opacity 0 -> 1 over 0.2 s on open | both kept, one after the other in `Tick`: different things (paint vs. widget opacity), no ease fights another |
| `NpcDialogue.cpp` `StopVoice` | interactives: `FadeOut(0.18)` (no word cut on Esc / walking off); polish: `FadeOut(0.08)` (no overlap or click when E skips to the next line) | one fade by cause: `StopVoice(float)`, 0.08 s from `ShowLine` (the next line follows at once), 0.18 s from `Close` |

## Follow-ups (separate commits)

- **Localization**: `ui.train.stand_read` and `ui.bike.prompt_ride` (added by the interactives as "[E] Stand up   [R] Read",
  "[W] Pedal ([Shift] harder) ...") in the house style, so the prompt gets its key cap: "E — stand up · R — read",
  "W — pedal (Shift — harder) · S — brake · A/D — steer · E — get off" (ru, ja alike; ja with "・"). No "[X]" prompt is
  left in any strings file.
- **Sound**: `bag_punch` and `pool_splash` had a different stand-in in each table (polish's talk.json: `snowball_hit`,
  `swim_dive`; interactives' C++ table: `sail_bump_wood`, `swim_stroke`), so what played depended on whether the id's
  wav was in audio/sfx when interiors.py ran. Now both say `bag_punch -> sail_bump_wood` (imported; `snowball_hit` is a
  Winter pool with no imported asset, it played nothing) and `pool_splash -> swim_dive` (imported one-shot). Both are
  acts no thing uses yet.

## Sound: both audits' choices together

- `silent_sounds_audit.py --strict` passes: 0 stand-ins of the wrong kind in either table. Never a loop for a one-shot.
- The polish's round-2 stand-ins are kept (all one-shots), but five of them point at the Winter group, which is not
  imported: `file_rasp -> skate_stop`, `leaves_rustle`/`brush_strokes -> venik_swish`, `plane_wood -> snow_scoop`,
  `foosball_rattle -> pingpong_ball` play nothing until Winter is imported (the audit's "stand-ins with no imported
  asset", 10 lines with the three older ones). `tools_clank`/`weights_clank -> rest_tray` and `pool_splash -> swim_dive`
  play now. docs/sound_backlog.md says so.
- `sound_polish_1222.md` says "`wind_soft` acts now audible" (its +6 dB trim on `sail_flag_light` in
  `Content/City/sound_gain.json`). Here `wind_soft` is silent on purpose (`sail_flag_light` is a loop), and nothing else
  plays the `sail_flag_light` pool (`SailSound::MixFlags` has no caller), so the trim reaches nobody. Harmless; drop it on
  the next `tools/audio_levels.py --write-gains` run.
- Silent now (18): `bees_hive bike_whirr birds_morning choir_hum dance_square dryer_hum fire_crackle footsteps_run
  fridge_hum frogs_reed pan_sizzle piano_chord tape_hiss tv_hiss waltz washer_hum wheel_hum wind_soft`. Still listed as
  content to fix: 7 act/tone one-shots in interiors.json name a loop (`cat_purr`, `projector_whirr`, `radio_static`,
  `sail_hose`, `sail_stopwatch`, `ship_creak`, `vending_hum`): the same list as on `trial-1222`.

## Files both sides changed without a conflict: double effects looked for

| file | interactives | polish | together |
|---|---|---|---|
| `Doors/LyudDoor.cpp` | `PlayOr(Sound, Pool, Vol)`: the door's own sound, else a pool through `PlayEffect` | `Play()` through `PlaySoundAt` (placed, attenuated) | `PlayOr` calls `Play` or the pool, never both: one sound per open/close/lock |
| `LyudInventory.cpp` | stale prompt owner cleared in Tick; drinking: Tab/Esc stop line, swallows, bottle clink | `SLyudPrompt` key cap and fade; `SetPrompt("")` hides instead of removing; B closes the shop | the prompt rule still works: `GetPromptOwner()` is `PromptKey` (reset on hide), so a fading line owns nothing; a stale key is hidden once (`IsStale` is false after `Reset`) |
| `Photo/LyudPhoto.cpp` | camera in both hands, strap buckle, focus detent, album leaf sound | album page fades in | sound + fade on one leaf: complementary |
| `City/LyudCityThings.cpp`, `CityThingsModel.h` | seat view ease, seat sounds, hand touch, `PromptAllows`, lift car sounds | room tones crossfade, voice duck, indoor floor | no shared code path; the lift's one-shots and the tone crossfade are separate |
| `Transport/LyudTransport.cpp` | R reads a borrowed book on the cabin bench, no offer while on the bike | the cabin drive fades in/out | separate |
| `Diner/LyudDiner.cpp` | coins sound, `SeatLook` ease, `IsHandTaken` gate | plate and tap through `PlaySoundAt` | separate actions |
| `Festival/LyudFestival.cpp/.h` | the open hand out (`TickHand`) | music held near a tune, booms placed | separate |
| `Animals/AnimalFriends.cpp`, `BirdTame.cpp` | food rustle, `PromptAllows` | LyudUI style, meter labels per language | separate |
| `UI/LyudQuestDirector.cpp` | an item into the pocket rustles | quest voices as world sounds, ducking, 0.08 s fade | separate. Note: a pocketed item that also toasts now has the world's rustle and the HUD's note tick (two layers, one diegetic, one UI): judge by ear |
| `tools/citysim/citytest.cpp`, docs | own checks | own checks | merged clean, citysim 763/763 |

No doubled sound, ease or lost gate was found beyond the two conflicts above.

## Suites

| suite | result |
|---|---|
| `check_unity_names.py` | 336 files, 0 duplicated names, 0 shadowed |
| `check_localization.py` | 11 problems (the same 11 missing ru icon pictures as main) |
| `check_data.py` | 1 problem (37 item icons, as main) |
| `interiors.py --check` | ok |
| `silent_sounds_audit.py --strict` | exit 0, 0 wrong-kind stand-ins |
| `tools/citysim/run.sh` | 763 passed, 0 failed |
| booksim | 68 checks, 0 failed |
| audiosim | all passed |
| festivalsim, photosim, transportsim, birdsim, questsim | all ok |
| animalsim | 2 failed: `animal_world.bin: bad header`, an LFS pointer in this box (`GIT_LFS_SKIP_SMUDGE`, the same on main's checkout); untouched by both sides |
| `tools/ui_text_fit.py` | 23 widgets, 0 may not fit |

## Must be seen in the engine

- **Compile first**: `ANpcTalkDirector::StopVoice(float)` (NpcDialogue.h/.cpp); the merged `SLyudBookReader::Tick`
  (`TurnFade` + `OpenFade`); everything each branch already listed as blind-written.
- **Talk**: talk to anyone; press E quickly through lines: no click, no two lines over each other (0.08 s). Esc or walk
  off mid-line: the word fades over a fifth of a second. The hint reads "E — next     Esc — leave" with the E key cap
  (all three languages, the Japanese with full-width spacing).
- **Book reader**: open a library book: it fades in over 0.2 s while the book rises from the lap into both hands; turn
  pages: the leaf settles over the new spread, the page rustles once, the reader never blinks to full opacity mid-turn.
- **Prompts**: walk past a door, a town thing, a bench: the line fades in with its key cap and fades out when you step
  away; E acts only on the line shown (stand at a thing with a bench line over it: E sits, nothing else runs). Drink a
  bottle: "Tab — stop drinking" with a Tab key cap; Tab puts it down.
- **Bike / train**: ride a bike: the riding line has a W key cap and reads in one line. Sit in the train with a borrowed
  book: "E — stand up · R — read".
- **Doors**: open, shut, try a locked door: one sound each, placed at the door, fading with distance.
- **Sounds**: a gym punching bag or a pool act if one is placed later: a dull thud / a splash. Acts with `wind_soft`,
  `waltz`, the hums: silent (on purpose), not a loop that never stops.
- **Pocket**: take something into the pocket that shows a note: decide whether the rustle plus the HUD's tick is one
  sound too many.
