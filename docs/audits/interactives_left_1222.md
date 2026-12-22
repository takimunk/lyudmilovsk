# Interactives: the leftovers of 2026-12-22 (branch `interact-1222-left`)

Branch `interact-1222-left` from `interact-ui-combined-1222` (`6d2930a5`: all of today's interactives with the UI and
sound polish). It takes the "remaining weaknesses" of `interactives_*_1222.md` and `combined_ui_interactives_1222.md`
that are small and solid enough to close. The bar is in /home/user/wt/BRIEF.md: prompt, hand, ease, sound, response,
cancel, save, languages, perf. City things (`LyudCityThings.cpp`, `CityThingsModel`) and `blender/` were left alone,
because another agent has them. Nothing here was compiled: there is no engine in this box.

## Audit (at the start of this branch, file:line on `6d2930a5`)

| Rank | Interactive | How often met | Failing bar points | Status |
|---|---|---|---|---|
| 1 | Pocket drink cut short (Tab / Esc while drinking) | daily, every bottle | 7/5: a drink put down with more than 40 % left came back full (`LyudInventory.cpp:1750` stows it, and no level is kept); a drink cut at 30 % counted as finished | fixed |
| 2 | Circles' round doings ("knit a row", "take the mug": 54 doings, 6 circles) | weekly per circle, 3 rounds a visit | 2: no hand (`People/LyudCircles.cpp:696`, only a toast); 4: silent | fixed: 28 doings get a hand, 11 an imported one-shot |
| 3 | Content: act sounds and tone shots that name a loop | 29 acts, 3 tone shots, all over the town | 4: a loop through `PlayEffect` plays on with nothing to stop it once imported (`clock_tick` x15, `ship_creak` x13, `projector_whirr` x4, `cat_purr`, `radio_static` x2, `sail_hose`, `vending_hum`); `silent_sounds_audit.py --strict` only listed them | fixed, and `--strict` now fails on them |
| 4 | Postbox: posting a card | daily | 2/5: the card went into the box unseen (`Letters/LyudLetters.cpp:1409` closes the page, plays a sound) | fixed: the card in the hand, into the slot |
| 5 | Snowball (G) | in season, daily | 5: the hand packed and threw nothing (`Winter/LyudWinterPlay.cpp:1711`). The ball appeared 45 cm ahead as it flew | fixed |
| 6 | Telescope (coin, club, sun scope) | evenings | 2: no hands on the instrument (`Sky/LyudTelescope.cpp:639`). They can be seen in the 0.3 s blend in and out | fixed: the focuser and the tube |
| 7 | ATON lab terminal | the lab's sessions | 6: only «Встать» left it. Esc opened the game menu over the OS, and Tab did nothing (`LyudGameMenu.cpp:282`, the OS has the keys) | fixed: Esc and Tab get up |
| 8 | Book reader on a bench / seat | long sessions for readers | 2: the book came up along one path, seated or standing (`Books/LyudBooks.cpp:765`); `OpenFade` was already there (`Books/SLyudBook.cpp:370`) | fixed (the pose); the fade needed nothing |
| 9 | Yard games, calling an animal by its name tag | daily in yards / with pets | 4: silent | left: no imported one-shot is honestly a child's game or a hero's call. The animal already answers with its own bark or meow and the collar's jingle (`Audio/LyudSoundscape.cpp:1605`, `Animals/AnimalCollar.cpp:250`) |
| 10 | Food, Winter, Letters, Sky, Circles, Yard, AtonLab: looked over | - | the E gates (`PromptAllows`, bike, doors), the pages' Tab/Esc (letters page `LyudLetters.cpp:1718`), the lab's load (`AtonLab.cpp:445`), and no C++ one-shot in these folders playing a loop id (checked with the audit's `loop_of`) | no new failure found |

## Fixes (one commit each, in order)

1. **Telescope: both hands on the instrument.** At `Begin` the direction from the eyes to the mount is taken in the look's yaw frame. The look stays locked while he is at the eyepiece. Every frame, `HoldTube` sets the right hand on the focuser under the eyepiece (override hold, Offer) and the left hand under the tube further along (left hold). The hands let go at `StepBack` (so they blend out with the view), when the sun whites the eye, and in `End`. They are not set while `IsHandTaken`. No `FLyudHeldProp`: the instrument is the town's own.
2. **Winter: the snowball in the fist.** A pooled `SnowballInHand` part uses the flying ball's own mesh and material. It shows once the scoop has packed the handful (45 % of the scoop) and sits on the palm, which is measured from the hand's bones every frame. It is hidden at the throw (`ThrowFromHero`), and whenever the scoop's override is not the hand's or the hand is taken. It is moved only while shown.
3. **Letters: the card into the slot.** `Use` remembers the street box. After `PostTheCard` / `PostTheAnswer` the page closes, then `TouchToward(UsePoint)` sends the hand to the slot. A transient postcard (`ALyudGoodsItem::Init("postcard")`, the shelf cards' own look, collision off, shelf stock so it cannot be taken) rides between the fingers. From 0.3 s it eases into the slot, and at 0.6 s it is destroyed. There is no card when the hand is not free or the box is out of reach. It is ended on load and on `Deinitialize`.
4. **Circles: a hand and a sound per doing.** The table `CircleDoings` gives (circle, words) a hand target under the eyes, the fingers' curl and an optional imported one-shot. On the hero's press (`HeroLine`), `TouchToward` reaches toward the middle of those there (or ahead, if they are behind him) for 0.9 s. Sounds where one honestly fits:
   - `rest_glass` for the mug
   - `sail_wave_slap_small` for the landing net
   - `float_plop` for the cast
   - `sail_prize_claps` for clapping with the children
   - `rest_clink` for mixing paint on the china palette and for turning a stone (the beach's stone sound)
   - `sail_bump_wood` for a log, the wood stack and hanging a picture
   - `rest_menu` for paper (the notebook, the comment, the music handed out)
   - `food_wrap` for the seed

   Looking, listening, singing and talking have no hand and no sound.
5. **Books: the seated reading pose.** Seated (bench, train, cabin), the book comes up off the thighs, further out and flatter, and is read 4 cm lower. Standing, it comes from the right hip. The end pose is the same, so the page and the hold do not change.
6. **Inventory: a half-drunk bottle keeps its level.** A cut with more than 15 % left (it was 40 %) puts the bottle back with its level in `ULyudInventory::Started`. That map is saved, and it is where an open pack of cigarettes and a bitten food keep their share. The next drink of it starts at that level. The bottle is drawn at it, and the drink is shorter in proportion (at least 30 % of 4.5 s). The swallows already heard are not heard again (`SwallowsDue`). A finished bottle clears `Started` before it leaves the pocket, so the next one is full.
7. **ATON lab: Esc and Tab get up.** `ULyudGameMenuSubsystem::HandleKey` (the input preprocessor that sees keys before the OS and the game) stops a lab terminal in use on Esc or Tab and takes the key. The same press then does not open the menu or the diary. Esc still closes the OS start menu first, and in PIE it still stops PIE. The club's computer is unchanged.
8. **Content: no act or tone shot names a loop.**
   - The winding acts (`farlight_bell_wind`, `keeper_clockwork`, `t1h1b_metronome`, `t1h2_chrono`) take `reel_click`, a ratchet's few turns.
   - The ship's and the pier's creaks (12 acts and the `ship_room` tone's shot) take `wood_creak`.
   - `sail_wash` takes `sail_spray`.
   - The lighthouse cat meows (`cat_meow`) instead of purring.
   - Looking at clocks and the stethoscope, listening to a watch or the pump, the cinema's film and the storm's `radio_static` lose their one-shot. There is no honest stand-in.

   `clock_tick` stays the clockmaker's room-tone loop. `interiors.json` was regenerated, and `--check` is ok.
9. **Sound audit: `--strict` fails on those.** `tools/city/silent_sounds_audit.py --strict` now also exits 1 in two cases: when `Content/City/interiors.json` has an act's or a tone shot's one-shot that is a loop, and when a tone's loop is a one-shot. docs/sound_backlog.md's `projector_whirr` line says it wants a caller that loops.

## Suites

| suite | result |
|---|---|
| `check_unity_names.py` | 336 files, 0 duplicated names, 0 shadowed |
| `check_localization.py` | 11 problems (the same missing ru icon pictures as the base) |
| `check_data.py` | 1 problem (37 item icons, as the base) |
| `interiors.py --check` | ok |
| `silent_sounds_audit.py --strict` | exit 0; 0 wrong-kind stand-ins, 0 interiors.json one-shots that are loops |
| citysim | 763 passed, 0 failed |
| booksim | 68 checks, 0 failed |
| circlesim | 494 passed, 0 failed |
| lettersim | ok |
| telescopesim | 180 checks, 0 failed |
| winterplaysim | 85 passed, 0 failed |
| atonsim | 0 problems |
| audiosim | all passed |

No new strings: every doing, line and toast used here already has its ru/en/ja.

## Risks

- All C++ is blind-written. The calls are copied from neighbours (`SetOverrideHold` / `SetLeftHold` as `LyudSouthSpot.cpp`, `TouchToward` as the yard's find, the bone palm as `BirdTame.cpp`, `ALyudGoodsItem` as the shelf cards, `TActorIterator` in the menu as the `AAtonComputer` loop there).
- The telescope's hands are placed toward `Mount`, the city thing's location. If a scope's pivot is on the floor, the clamp (`Z >= -0.5`) keeps the hands from going to the feet, but they may sit low on the tube.
- The postcard's orientation (pitch -90, facing the box) assumes the goods card's face is its local X and its height Z, as the shelf card stands. If it is wrong, the card enters the slot on edge.
- The circles' hand goes toward the members' middle at a fixed height per doing. A fire or easel far from that middle gets a hand "toward the circle", not onto the thing.
- Lab terminals: Tab is taken at a terminal even inside the OS (no OS app here used Tab for anything).

## Remaining weaknesses

- Yard games and the name-tag call are still silent: no imported one-shot is a child's game or a hero's call.
- The circles' crouching doings (tracks, a stone, a potato, a log) only reach low; the body does not crouch for them.
- Naturalists' "point the binoculars" has no hand: `SM_Prop_binoculars` exists and wants a `FLyudHeldProp` pose at the eyes.
- The cinema's projector, the clocks' tick and the pump's hum want looping callers (a room tone, or the thing's own loop). They are not acts.
- The street box's flap does not move as the card goes in (the box is built of engine cubes in `ALyudPostbox::Build`).

## Must be seen in the engine

1. **Compile first**: `ULyudTelescope::HoldTube`, `ULyudWinterPlay::HandBall`, `ULyudLetters::StartPostHand/TickPostHand/EndPostHand`, `ULyudCircles::DoWithHand`, `ULyudInventoryUI::SwallowsDue`, and the `ALyudLabTerminal` loop in `LyudGameMenu.cpp`.
2. **Telescope**: E at a coin viewer or the club's scope. As the view blends in, the right hand goes to the focuser under the eyepiece and the left goes under the tube. E / Esc / Tab: the hands come off with the view. Point the sun scope's twin (no filter) at the sun: the hands let go as the white comes.
3. **Snowball**: in packing snow press G. The hand goes down, and as it comes up a small snowball is in the fist. It leaves the fist at the throw (no ball left on the palm, none floating). Press G while holding a bottle: nothing (as before).
4. **Postbox**: at a street box, write and post a card. The page goes, the hand goes to the slot with a postcard between the fingers, and the card slides in and is gone. The page sound and the flap's snap are as before. Do the same with a hand-held bottle: no card, nothing hangs in the air.
5. **Circles**: at the knitters, "E — take the skein / knit a row": the hand goes toward the circle for a moment. At the anglers, "E — take the mug": a glass knock. At the fire, "E — put a log on": a wooden thud. "E — clap with the children": applause. "E — sing along": no hand, no sound.
6. **Book on a bench**: sit on a park bench with a library book and press E to read. The book comes up off the thighs, not from the chest. Standing (R in the street), it comes up from the right hip.
7. **Bottle**: drink a kefir from the pocket and press Tab after one sip. It goes back. Save, load, and drink it again: the bottle comes out at its level, the drink is shorter, and the swallows do not start over. Finish it: the empty bottle appears, and the next one is full.
8. **Lab terminal**: sit at a lab terminal with E. Press Tab: he gets up, and the diary does not open. Sit again and press Esc: he gets up, and the pause menu does not open. Open the OS start menu, press Esc: only the start menu closes.
9. **Sounds**: wind the lighthouse clockwork: a ratchet click, not an endless tick. Take the launch to the ship: one wooden creak. Wash the dinghy: a spray. In the lighthouse room the cat meows now and then. In the storm the radio has no endless static.
