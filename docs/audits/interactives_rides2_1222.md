# Interactives audit, round 2: rides, reading, pastimes (2026-12-22)

Branch `interact-1222-rides2`, on top of `interact-1222-rides` (round 1: `docs/audits/interactives_rides_1222.md`). Same bar
and the same scope as round 1. This round starts with what round 1 left: what the hero holds, the telescope's glare, the
room chooser's words. It then audits the rod and the dinghy again and takes a second pass at the kites, the beach, winter,
the letters and the cinema. No engine was used: every finding comes from the code, and every fix still has to be looked at
in the game (last section).

## The table

Meets: an estimate of how often a player meets it in a usual hour. Fails: the bar points it failed at the start of this
round, with the place (file:line on `interact-1222-rides`). Rank: the most-met and weakest first.

| Rank | Interactive | Meets | Fails at the start of round 2 | Status |
|---|---|---|---|---|
| 1 | Film camera raised (V) | often once bought | 2: nothing in the hands, the view just narrowed (`Photo/LyudPhoto.cpp:743`, `:880`); 4: raising and lowering silent | fixed: the camera in both hands, a buckle sound; the hands stay off it while the rod, food or a cigarette is in the right hand |
| 2 | Book reader (on a seat, a bench, standing) | long sessions for readers | 2: no book in the hand (`Books/LyudBooks.cpp:586` `OpenReader`) | fixed: the book in both hands at the Book priority, eased up and down |
| 3 | Guitar | by fires, evenings | 2: no guitar in the hands, no strum (`Music/LyudInstruments.cpp:242` `Open`); 4: taking it up made no sound | fixed: the guitar across him, the strum and the fretting hand, the view eases to it, the open strings ring |
| 4 | Piano | medium | 2: the hands were not on the keys | fixed: both palms over the keys, each going to its note and dipping |
| 5 | Beach: skimming stones (G) | summer, often | 2/5: the arm did not move for the swing or the throw (`Sea/LyudBeach.cpp:1580`) | fixed: drawn back while G is held, whipped across on release |
| 6 | Beach: castle, looking for a stone (E) | summer | 2/5: he stood straight while the castle grew and the search ran (`Sea/LyudBeach.cpp:1613`, `:1640`) | fixed: crouched, both hands patting the castle, one sweeping the shingle |
| 7 | Winter: snowballs (G) | in season, daily | 2/5: no hand into the snow, no throwing arm (`Winter/LyudWinterPlay.cpp:1660`, `:1704`) | fixed: down into the snow, up behind the shoulder, over with the throw |
| 8 | Winter: rolling a snowman's ball | in season | 2: arms at the sides behind the ball (`Winter/LyudWinterPlay.cpp:2137`) | fixed: both palms on the ball, low while it is small |
| 9 | Kite flying | windy days | 4: only the hum and the reel; going up, landing, snagging and the line snapping silent (`Kite/LyudKite.cpp:1900`) | fixed: one-shots on the state's change |
| 10 | Telescope in the sun without a filter | rare, once a game at least | 3: the white-out ended in one cut back to the eyes (`Sky/LyudTelescope.cpp:1363`) | fixed: steps back after a second, the glare fades over 0.9 s |
| 11 | Postbox and mailbox | daily | 4: the mailbox opened in silence, posting was only a page sound (`Letters/LyudLetters.cpp:976`, `:1443`) | fixed: a tin door click; the flap falls back on the card |
| 12 | Cinema's title card | an evening a week | 8: the card's words were made once (`City/LyudCinema.cpp:403`); a language switch over it kept them | fixed |
| 13 | Hero's room chooser | at home, now and then | 8: the options' words were made when it opened (`Home/LyudHeroRoom.cpp:821-861`); 4: taking a thing down was silent (`:1009`) | fixed both |
| 14 | Instruments and the save | rare | 7: a save while playing would have kept the eased-down view (new with fix 3) | fixed: the save writes the view as it was before |
| 15 | Fishing rod | anglers, long sessions | passes: override hold with the reel-seat shape, the cast's swish and plop, the prompt rule (key and language, put back when the slot is free, `Fishing/LyudFishing.cpp:1454`), every pool plays (aliases of imported takes), Q only with the line in, a load reopens the level so a cast settles | nothing |
| 16 | Rowing boat | anglers | passes: both hands on the oars (`HandsOnOars`), splashes and knocks (round 1), `PromptAllows` (`Fishing/LyudRowBoat.cpp:801`), the prompt key carries the language | nothing (the seat still snaps: shared seat code) |
| 17 | Dinghy (tiller, sheet, sail) | low-medium | passes: hands on the tiller and the sheet, 14 imported one-shots plus the event pools, the boarding line by `PromptAllows` (`Sailing/LyudSailing.cpp:1119`), the HUD's keys follow a language switch (`Sailing/LyudDinghy.cpp:841`), a save aboard comes back aboard (`bRestoreAboard`), Space rights her, leaving only near the slip with a line saying so | nothing |
| 18 | Winter rink, banya door | in season | passes (round 1 and the prompt rule in `SetPrompt`/`SetPromptKey`) | nothing; the winter pools themselves are not imported (see Risks) |
| 19 | Train and cable-car seats, bike | every trip | passes after round 1 | nothing new |

## The fixes (one commit each, in order)

1. **Photo:** the raised film camera is in both hands (`SM_Prop_camera`), rising from the chest to just under the eye as the
   view narrows. Comes with a small helper, `FLyudHeldProp` (`Public/Hand/LyudHeldProp.h`, `Private/Hand/LyudHeldProp.cpp`).
   The helper puts one of the townsfolk's props in the look frame and keeps the right hand's override hold and the left
   hold on it, with the fingers closing on the prop's shape. The mesh is prefetched, nothing is allocated per frame, and
   `Release` lets go of both hands and destroys the prop.
2. **Books:** the book is in both hands while it is read (`SM_Prop_book`, `EHeroHoldPriority::Book`). It comes up from the
   lap as the reader opens and goes down as it shuts. It is let go when the diary takes the hand, and on the bars or a
   ladder.
3. **Instruments:** the guitar is held across him. The right hand sweeps the strings at every note, chord or accompaniment
   strum, and the fretting hand slides along the neck. At the piano both palms are over the keys, each going to its note
   and dipping as it strikes. The view eases down to the hands and back, added to the look rather than set, so the mouse
   keeps working after he stops.
4. **Telescope:** in the sun's white he steps back after 1 s, and the glare fades over 0.9 s while the view blends back.
   Before, it was cut at 1.6 s.
5. **Hero's room:** the chooser's options are worded again when the language changes while it is open (`OptionLabel`).
6. **Instruments:** a save while playing writes the view's pitch as it was before it went down (`OnBeforeSave`).
7. **Kite:** it is heard taking the wind (`sail_fill`), knocking on the ground (`sail_bump_plastic`, or a small slap in the
   sea), catching in a branch (`sail_rope_creak`) and snapping its line (`line_snap`). Each plays once, when the state
   changes.
8. **Beach:** the throwing arm draws back while G is held and whips across as the stone goes. The fingers open after it.
9. **Winter:** for a snowball the hand goes down into the snow and packs it, comes up behind the shoulder, then goes over
   with the throw.
10. **Letters:** the mailbox's tin door clicks open (`sail_block_click`), and the postbox's flap falls back on the card
    (`sail_cleat_snap`).
11. **Cinema:** the title card is worded again on a language switch (`ShowCard`).
12. **Photo:** the strap's buckle (`sail_buckle`) is heard as the camera goes up and comes down.
13. **Photo:** the camera comes up without the hands when the right hand holds the rod, food or a cigarette. Those ride on
    the hand's bone and would have come up to the eye with it.
14. **Guitar:** when it is taken up, the low open strings ring faintly (the instrument's own synth).
15. **Beach:** while the castle is built he crouches and both hands pat it in turn, aimed at the castle itself. While he
    looks for a stone, one hand sweeps the shingle. The crouch and both holds are let go when he stops.
16. **Winter:** both palms are on the snowball he rolls. He crouches low while the ball is small and rises as it grows.
17. **Hero's room:** taking a thing down from a shelf or a wall makes the same sound as putting one up.
18. Docs (`docs/photo.md`, `books.md`, `instruments.md`) and one tidy-up commit.

Cost. Nothing new ticks: every addition runs inside a tick that was already running (the photo, the book screen, the
instruments, the beach's and the winter's input), and each returns at once when idle. While a prop is held there is one
`SetActorTransform` a frame on a movable mesh that casts no shadow and is out of the distance fields and Lumen. There is no
`MarkRenderStateDirty`, no allocation per frame (the shapes use inline arrays), and no new sound assets: only pools with
imported one-shot takes, or aliases of them.

## Suites (all run in this checkout after the fixes)

`tools/booksim/run.sh` 68 checks, 0 failed · `tools/instrumentsim/run.sh` 514, 0 failed · `tools/telescopesim/run.sh` 180,
0 failed · `tools/cinemasim/run.sh` 9 films, 0 failures · `tools/photosim/run.sh` 0 errors (the usual 10 warnings) ·
`tools/lettersim/run.sh` ok · `tools/winterplaysim/run.sh` 85 passed · `tools/kitesim/run.sh` all ok · `tools/homesim/run.sh`
491, 0 failed · `tools/fishing/run.sh` all ok · `tools/beachsim/run.sh` 1229, 0 failed · `python3 tools/check_localization.py`
31751 keys, the same 11 problems as before (icon pictures not in this checkout, which has no LFS files) · `python3
tools/check_data.py` the same 1 problem (37 item icons) · `python3 tools/check_unity_names.py` 0 duplicated, 0 shadowed ·
`python3 tools/city/silent_sounds_audit.py --strict` 0 stand-ins of the wrong kind, `ok` up from 98 to 100 (`sail_fill`,
`sail_buckle`). Nothing here compiles Unreal: the C++ must be built on the Mac.

## Risks

- **The props' frames.** `FLyudHeldProp` uses the townsfolk's props as `blender/humans/props.py` describes them and as
  `ANpcBody::PlaceMannerProp` holds them: camera and book across between the hands (+X to the left hand, +Z toward the face,
  +Y up), guitar neck +X, soundboard +Z. If the import turned an axis, the prop would be mirrored or face the wrong way in
  the hands. The palms' positions are set from first-person numbers that were not seen; they need a look and small changes.
- **Hands at the edge of the view.** The camera at the eye, and the book under the reader's page, are mostly out of view or
  under the page's shade. What is mainly seen is the prop coming up and going down.
- **The view eased down for the instruments** (-42 for the guitar, -34 for the piano). If a seat or a city thing forces
  the view while seated at a piano, the two could fight for 0.55 s.
- **Override priority.** The camera, the instruments and the beach and winter arms use `Grip`, and the book uses `Book`. A
  diary opened over any of them wins (it is `Book` and set later). The rod and food hide themselves under the screens the
  book and the instruments hold.
- **Silent until merged or imported.** `diary_page` / `diary_open` / `diary_close` (books, letters, the room's cards) play
  only through `interact-1222-sounds`' aliases (`rest_menu`). Every winter pool (`snow_scoop`, `snowball_throw`...) waits
  for the Winter group's import.

## Still weak (for a next pass)

- The telescope has no hand on the tube (the view is the eyepiece, so it is seen only in the 0.3 s step back).
- Seats still snap on the train, in a cabin and in the boat (`AHeroCharacter::SitOn`: the seats owner's; `interact-1222-core2`
  has a sit-down glide that may cover them).
- The reader's page itself appears and goes in one frame: only the book in the hands eases. The page's custom paint ignores
  render opacity, so a fade needs an alpha through `SLyudBookReader::OnPaint`.
- No snowball is drawn in the hand between the scoop and the throw. The ball appears at the throw.
- Letters: no card is in the hand when posting.

## Must be seen in the engine

| Fix | Where, what to press | What should happen |
|---|---|---|
| 1, 12, 13 Camera | buy a camera (`photo_desk`), V; V again | the camera comes up in both hands from the chest as the view narrows, and a buckle sounds; at the eye it is not in the narrowed view; V: it goes down the same way. With the rod out (equip a rod) or food in the hand, V: the view narrows but the hands do not move to it. On a bike: no camera. |
| 2 Book | `lyud.Books read` on a bench, a train seat, standing | the book comes up from the lap into both hands under the page (its bottom edge and the hands below the page's shade); Esc: it goes down over ~0.4 s. Tab (diary) over the reader: the diary's own book takes the hand at once, with no second book. |
| 3, 14 Guitar | `lyud.Instr guitar` | the view eases down; the guitar is across him, the neck up to the left; a faint ring of the low strings; 1-8: the right hand sweeps down at each chord; free keys: the left hand slides along the neck. Esc: the guitar goes down to his side and the view comes back up. Check the guitar is not mirrored and faces outward. |
| 3 Piano | `lyud.Instr piano` (or a hall's piano) | the view eases to -34 degrees; both palms are over the keys; low notes move and dip the left hand, high ones the right. |
| 6 Save | the guitar open, Esc menu, save, load | after the load he looks where he looked before opening it, not down. |
| 4 Telescope | the coin scope (no filter) aimed at the sun (`lyud.Scope.Look coin`, aim at the sun by day) | the view whites out; after a second the field closes and the white fades out over about a second as the view comes back to his eyes, with no cut. |
| 5, 17 Room | the shelf's chooser open, `lyud.Language en` in the console | the option on the line turns English at once; take a thing down: a clink (shelf) or a paper sound (card, print). |
| 7 Kite | fly a kite (`dev.tp.kite_*`), let it fall, snag it, overfly it till the line snaps | a soft fill as it goes up, a light knock when it lands (a slap in the sea), a creak in a branch, a pop when the line snaps. Each is heard once. |
| 8 Beach throw | at the waterline with stones, G held then let go | the arm goes back low at the right side as the swing grows; on release it whips forward and across and the fingers open. |
| 15 Beach castle and search | E held on damp sand; tap E away from the castle | he crouches and both hands pat the castle in turn, at its top; on a tap he crouches and one hand sweeps the shingle for ~1 s; let go: he stands, and the hands are free (G works). |
| 9 Snowball | packing snow, G | the hand goes down into the snow, up behind the shoulder and over with the throw. |
| 16 Snowman | E by packing snow to roll a ball, walk | both palms on the back of the ball, crouched while it is small, rising as it grows; leave it: the arms go back. |
| 10 Letters | E at the house's mailbox with a letter; post a card at a street box | a tin click as the mailbox opens; a flap's clack after the card goes in. |
| 11 Cinema | a session's title card up, `lyud.Language ja` | the card's text turns Japanese while it shows. |
