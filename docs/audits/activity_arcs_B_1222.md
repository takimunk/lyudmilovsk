# Activity arcs B, 2026-12-22: kites, sailing, skating, the darkroom

Branch `interact-1222-arcB` (from `interact-1222-r3`). These are the activities a player stays in for minutes, so this
audit judges each one's whole arc rather than single presses:

1. **It teaches itself.** The game shows how it works without walls of text: a hint in the world, a resident or coach
   showing the way, a first try that is easy, a hint line only when the player is stuck.
2. **Tension and feedback in the middle.** You feel it while you do it, through sound and the camera.
3. **The ending.** It ends on a clear beat, with a sound and a pause.
4. **What it leaves behind.** Something stays afterwards: stamps, the diary (`ULyudDayLog`), a resident's remark or
   rumour, a bond.

Scores run from 1 to 5. Line numbers are on `27a63f91`, the base. No mechanics, activities or assets were added. Every
sound used is an imported one-shot pool (`silent_sounds_audit.py --strict` passes with 0 problems). Every word is in
ru/en/ja.

## Scores

| Activity | How often met | 1 teaches | 2 middle | 3 ending | 4 leaves | Sum before | Sum after |
|---|---|---|---|---|---|---|---|
| Kites (`Private/Kite/`) | windy days, all year | 5 | 5 | 3 -> 4 | 5 | 18 | 19 |
| Sailing, yacht school (`Private/Sailing/`) | May to October | 4 | 5 | 3 -> 4 | 3 -> 4 | 15 | 17 |
| Skating on the rink (`Private/Winter/LyudWinterPlay*.cpp`) | Dec 15 to Mar 15, evenings | 2 -> 4 | 3 -> 4 | 1 -> 4 | 3 -> 4 | 9 | 16 |
| Darkroom, developing film (`Private/Photo/`) | once per film | 2 -> 4 | 1 -> 4 | 2 -> 4 | 3 -> 4 | 8 | 16 |

The two flattest were the **darkroom** (8) and **skating** (9). Both got the work in depth. Kites and sailing got one
small win each.

### Why each score (before)

- **Kites.**
  - Teaches (5): Korneev's lesson quest `kite_lesson` walks the player through a first launch, a climb and a landing. A
    resident holds the kite for a long launch, a stunt flier shows a loop (`kite_lesson` bark), and the prompt line names
    the keys and the air.
  - Middle (5): gusts act on the tether, the line hums by tension (`KiteHum`), and one-shots play on take-off, ground,
    snag and snap (`Kite/LyudKite.cpp:1900`).
  - Ending (3): a kite wound in whole after a flight sent only the quest event (`Kite/LyudKite.cpp:1957`). There was no
    sound and no word.
  - Leaves (5): the `kites` stamp set, quests, the diary's `kite` topic, cheers and low-pass barks, the rescue thanks.
- **Sailing.**
  - Teaches (4): lessons with objectives, the coach, tutor hints, and a second and third hint as the player goes
    (`Sailing/LyudSailing.cpp:828`).
  - Middle (5): sail physics on the real wind, the luff, 14 imported one-shots, the HUD.
  - Ending (3): a race finish has its fanfare and results, but a lesson passed was only a toast
    (`Sailing/LyudSailing.cpp:1252`).
  - Leaves (3): stamps, ranks, the paper's news and four rumours (capsize, regatta, tow, skipper). The diary had **no
    topic** for any `sail` event, so a day at sea wrote nothing.
- **Skating.**
  - Teaches (2): nothing said how it works. Holding the key to push, letting go to glide and S to brake had to be found
    out by trial. The only line came after 50 m.
  - Middle (3): the glide's hiss followed the speed, and there were stroke, crack and stop sounds and the fall's
    tipping view. But nothing warned that a hard turn was about to throw him: the fall came out of nowhere. The view did
    not feel the speed. The fall line was random among five, so a crack fall could say "that turn was sharper than the
    edge" (`Winter/LyudWinterPlay.cpp:1072`).
  - Ending (1): leaving the ice did nothing (`Winter/LyudWinterPlay.cpp:899`). A long glide also ended unremarked, and
    the long-glide stamp only came once in a life.
  - Leaves (3): stamps, but the diary's `skate` topic was fed only by the first glide of the game
    (`Winter/LyudWinterPlay.cpp:1143`), so later skating days wrote nothing. Residents on the rink never noticed the
    hero.
- **Darkroom.**
  - Teaches (2): a red screen with seconds against "needs N" and one line, "E — take the film out"
    (`Photo/LyudPhoto.cpp:741`). When a film came out grey, nothing said why.
  - Middle (1): numbers counting up on a red overlay, in silence (`Photo/LyudPhoto.cpp:859`). Nothing came up in the
    tray.
  - Ending (2): after the fixer it ended at once on a toast (`Photo/LyudPhoto.cpp:864`, `:1653`).
  - Leaves (3): prints in the album, stamps, bird sightings, quest places. The diary only heard it through the album's
    places.
  - Esc and Tab were not handled while the screen was up (bar point 6).

## What changed

### Darkroom (in depth): `Photo: the darkroom's arc`

- **The picture comes up in the tray.** When the darkroom starts, the film's sharpest frame is loaded once (its jpg) and
  shown on the paper under the red lamp. It comes up as the developer works. `PhotoModel::TrayDensity` is 0 at first,
  reaches 1 at the ideal 12 s and darkens on toward 2 at twice the time. The picture holds through the stop bath and the
  fixer. The eye can do the timing; the seconds stay below as a guide. If the picture file is gone, a grey sheet comes up
  instead. The texture is freed when the darkroom ends.
- **Sounds.**
  - A pour as the paper goes in (`rest_pour`).
  - A slosh between baths (`sail_wave_slap_small`).
  - The timer's soft click once at each bath's ideal second (`jukebox_click`).
  - A peg on the line after the fixer (`sail_cleat_snap`).
- **The ending beat.** Out of the fixer, the print hangs on the line for 1.8 s. The red lamp gives way to plain light and
  the print shows the film's real tone (grey if hurried). Only then are the prints handed over. E or Esc hurries it.
- **Teaching.**
  - Each bath has its own short line. The developer's says to watch the picture and mentions Esc.
  - After a film that came out short of its best, one tip names the bath that spoilt it and which way: too long or too
    short (`PhotoModel::WorstBath`, 6 tips).
- **Clean exit.** Esc or Tab before the print is on the line leaves the darkroom with the film still in the pocket,
  undeveloped. `StartOver` also unlocks the hero if a new game begins mid-bath.
- **What it leaves.** `do photo_darkroom` reaches the diary's photo day (rule `do photo_*`).

### Skating (in depth): `Winter: the skate's arc`

- **Teaching.**
  - As he first steps on in skates (never skated yet), one line explains how it goes: hold to push stroke by stroke, let
    go to glide, S against the way to brake.
  - A second fall within 90 s brings one tip, once a visit: about turning gently at speed, or about taking cracks
    slowly, by what threw him.
  - The fall's own line now matches the cause: a crack gets the crack line; a turn gets the turn line or a plain one.
- **Tension.**
  - A hard turn held at speed now sways the view before it throws him. The sway is `SkateWobble`, the model's own fall
    timer as 0..1, eased in the camera modifier and squared so it is felt late. As it passes half, the blade's skid is
    heard once (`skate_stop`, quiet).
  - The view widens up to 4 degrees with speed, eased. It does not widen while the photo camera is up.
  - A crack gives the view a short jolt that grows with speed.
  - The modifier is the fall's own `ULyudIceFallCamera`, made once on stepping on. Nothing new ticks.
- **Endings.**
  - A glide that ends on his feet further than any before it (12 m or more, by `GlideEnded`, model-side) gets "a new best
    glide: N m", and a skater of the town within 15 m may cheer.
  - Stepping off onto the bank after a real skate (80 m or more) sums it up: metres on the ice and the longest glide.
- **What it leaves.**
  - That session end sends `winter skate`, so the diary writes a skating day every time, not only the first.
  - A skater near says a kind or wise word after a fall (`skate_fall_help`) and cheers a record (`skate_glide_cheer`).
    The lines are in `tools/barks/lines/24_rink.txt`: kid and grown-up sets, 12 lines.

### Kites (small): `Kites: the flight's end`

Wound in whole after a flight, the reel's catch clicks shut (`sail_cleat_snap`). The prompt line says how many minutes
it was up and how high it climbed. A short flight gets the short line.

### Sailing (small): `Sailing: a lesson passed is heard` and `Diary: the yacht school writes its days`

- A lesson passed plays the coach's short whistle from the launch when it is out, and a few claps ashore.
- The diary has three new topics, each with three lines in ru/en/ja:
  - `sail_race` (rank 72) hears race, podium, race_win and cup.
  - `sail` (rank 62) hears a lesson, a hire, miles, joining, the certificate and a rank.
  - `sail_capsize` (rank 52) hears a capsize.

## Sims, before and after

No physics or balance number was touched. Every params file and model constant is the same, and the new model
functions only read state. The only gameplay effect is the record and session lines.

| Suite | Before | After |
|---|---|---|
| `tools/photosim/run.sh` | photo 516 checks, contest 2203, 0 failed | photo 527 (+11: tray density, worst bath, next roll), contest 2203, 0 failed |
| `tools/winterplaysim/run.sh` | 85 passed | 90 passed (+5: no wobble going straight, wobble rises to above 0.8 before the turn fall, gone when down, one glide end with its length equal to the best, a glide ending in a fall counts nothing), 0 failed |
| `tools/kitesim/run.sh` | all ok | all ok (same output) |
| `tools/sailsim/run.sh` | 244 checks, all ok | 244, all ok |
| `tools/sailschoolsim/run.sh` | 451 passed | 451 passed |
| `tools/daylog/run.sh` | OK | OK (71 topics, 139 rules) |

Balance stays as it was: top speed, glide length (25 to 140 m from full speed), hockey stop under 7 m, the turn fall and
crack-fall rates, banya times, the darkroom's quality sums. The record line needs 12 m. Bird feeding is untouched.

Other checks:

- `check_localization.py`: 11 problems before and after. All are the pre-existing missing localized icon pictures.
- `check_data.py`: 1 pre-existing problem (37 items without icons).
- `check_unity_names.py`: 0 duplicate names, 0 shadowed variables.
- `silent_sounds_audit.py --strict`: 0.
- `winter_play.py --check`, `photo/strings.py --check`, `kites/strings.py --check`, `build_barks.py`: clean.
- `tools/barksim/run.sh`: its checks pass, then it stops at the same place on the base (`animal_world.bin: bad header`,
  an LFS file that is not here).

## Risks

- **Compile, Mac only.** Two engine calls have no precedent in this repo: `SImage` `.Image_Lambda` (`SLATE_ATTRIBUTE`
  `Image` in UE5) and `.ColorAndOpacity_Lambda`. The darkroom's `BorderBackgroundColor_Lambda` follows
  `NpcDialogue.cpp`. `LyudWinterPlay.cpp` now includes `People/TownTalk.h` and `Photo/LyudPhoto.h`.
- **The tray texture.** `ImportFileAsTexture2D` on darkroom start is one hitch, like an album page. It happens behind
  the screen's own start.
- **Skating view.** The camera modifier now exists from the first step onto the ice in skates, not only from the first
  fall. Its sway and FOV are 0 off the ice. With the photo camera raised on the rink, the FOV push is held at 0.
- **Barks.** A skater must be shown (`GetShownBody`) and doing `skate` or `skate_busy`. TownTalk's own rate limits
  apply.
- **Diary topics.** `winter skate` now fires once per real skate. The diary counts it as a topic; no quest listens to it
  (checked: none in content).

## Must be seen in the engine

| Where | What to press | What should happen |
|---|---|---|
| Club «Шестерня» darkroom (`P-CLUB3/darkroom_bench`), with an exposed film (F7 photo: give, shoot a few, R) | E at the bench | A pour. Under the red lamp, a print-sized sheet shows the film's sharpest frame coming up out of white over about 12 s, then darkening if left. A soft click at 12 s. |
| same | E (developer), E (stop), E (fixer) | A slosh between baths. Each bath has its own line. After the fixer, a peg click, and the light goes plain for about 2 s with the print in its real tone. Then the "prints are dry" toast. |
| same | Leave the developer at 25 s, finish | "So-so, grey" toast, then a tip about the developer running long. |
| same | Esc or Tab in a bath | The screen closes, look and move come back, "the film is still in your pocket". E at the bench starts again with the same film. |
| Park rink (`Dev.Do winter.rink`, `winter.kit`), a new game | Put on skates, walk onto the ice | The how-to line once. |
| same | Skate fast, then hold a sharp turn | The view sways more and more, a short skid sounds, then he falls. The fall line is about the turn. Fall again within 90 s: the turn tip. |
| same | Cross a crack fast | A small jolt of the view. A fall there says the crack line. |
| same | Skate full speed, let go | When the glide ends: "a new best glide: N m". A skater near (evening, skaters on) may cheer. |
| same | Skate around, more than 80 m, then step onto the bank | "A good skate: N m, the longest glide M m". The diary's evening page has a skating line. |
| same, with skaters | Fall near one | That skater says a kind or wise word over their head. |
| Any kite (`lyud.Kite.Give diamond`), wind 5 m/s or more | Fly over a minute, then reel in fully | A click as it comes home. "Wound in. The kite was up N min and climbed to M m." |
| Yacht school, a lesson afloat | Pass it | The coach's short whistle from the launch with the "done" toast. A shore lesson (knots): a few claps. |
| Diary, evening after a lesson, race or capsize | P, Days | A sailing line. |
