# Interactives audit: rides, reading, pastimes (2026-12-22)

Branch `interact-1222-rides` from main `1659d118`. Scope: the bike, the cable car (riding, halls, front door), the train
(seats, tickets), fishing (rod, rowing boat), the dinghy, books and reading, the instruments, the telescopes, kites, the
film camera, letters, the beach, winter play, the cinema, the hero's room. Written without an engine: every finding is from
the code and the docs, every fix must still be looked at in the game (last section).

## The bar

1. a clear prompt naming the action in ru/en/ja, by the prompt rule (one slot; take it when the line appears or changes,
   put it back only when the slot is free, rewrite after a language switch only while it is ours; E acts only when
   `PromptAllows(this)`; doors, the dialogue and riding keep priority; nothing on E while on or leading a bike unless riding
   is the point);
2. the hand really reaches and grips;
3. easing, not snapping;
4. a sound on use (existing sound ids only);
5. a visible response;
6. clean cancel and exit (Esc/E, Tab for pages holding the ExternalScreen, hold, prompt, input mode, camera);
7. correct after save and load;
8. all three languages.

## The table

Meets: an estimate of how often a player meets it in a usual hour of play. Fails: the bar points it failed on main, with
the place. Rank: most met and weakest first. Status: what this branch did.

| Rank | Interactive | Meets | Fails on main (file:line on main) | Status |
|---|---|---|---|---|
| 1 | Cable car: call panel, club board, cabin doors, "where to", seats | every trip, several times an hour | 1: E acted without `PromptAllows`, and in the saddle by a panel one E got off the bike and opened the map (`Transport/LyudTransport.cpp:1770`); 3: sitting down in a cabin snaps (`HeroCharacter.cpp:521`, shared seat code, not ours) | 1 fixed; 3 left (seat code is the seats owner's) |
| 2 | Bike: get on, ride, get off | most of the time outdoors | 4: `stand_01` loaded and never played (`Bikes/LyudBike.cpp:435`); 1: the riding keys never shown, the line empty until slow (`Bikes/HeroBike.cpp:355`) | fixed both |
| 3 | Bike: led by the bars | often | 1: E got on whatever line was up (`Bikes/HeroBike.cpp:347`) | fixed |
| 4 | Book reader (any book on loan) | often for readers, long sessions | 4: silent (no open, page, close sound) (`Books/LyudBooks.cpp:681`); 3: the new spread pops in (`Books/SLyudBook.cpp:171`); 2: no book in the hand (the page covers the view) | 4 and 3 fixed; 2 left (not seen under the page) |
| 5 | Reading on a seat (train, cabin) | every ride with a book | 1/5: "E — read" never shows on the train's or a cabin's seat, their stand-up line holds the slot the whole ride (`Books/LyudReading.cpp:249`, `Railway/LyudTrain.cpp:1182`, `Transport/LyudTransport.cpp:1688`): "a train ride passes in pages" could not happen from the seat | fixed: `[R] Read` on those seats |
| 6 | Train: sit, stand | every train ride | 1: sitting ignored `PromptAllows` (`Railway/LyudTrain.cpp:1129`); 3: sitting snaps (`HeroCharacter.cpp:521`) | 1 fixed; 3 left |
| 7 | Rowing boat | anglers, every boat trip | 4: no sound at all: oars, boarding, piles (`Fishing/LyudRowBoat.cpp`, no sound call in the file); 3: boarding snaps (SitOn) | 4 fixed; 3 left |
| 8 | Postbox, mailbox | daily | 1: E opened the letter page whatever line was up (`Letters/LyudLetters.cpp:510`) | fixed |
| 9 | Telescope (coin, club, sun scope) | evenings | 3: stepping back cut to the eyes in one frame, the field's black vanished at once (`Sky/LyudTelescope.cpp:724`); 4: eyepiece change silent (`Sky/LyudTelescope.cpp:1364`); 2: no hand on the tube (the view is the eyepiece) | 3, 4 fixed; 2 left (not seen) |
| 10 | Film camera and album | often once bought | 4: focus ring, rewind, album leaves silent (`Photo/LyudPhoto.cpp:903, 912, 805`); 2: nothing in the hand when the camera is raised (`Photo/LyudPhoto.cpp:743`) | 4 fixed; 2 left (needs a camera mesh in the hand) |
| 11 | Piano and guitar | medium | 8: the keyboard's words looked up once; a language switch over it left them (`Music/SLyudInstrument.cpp:63`); 2: hands not on the keys, the guitar not in the hands | 8 fixed; 2 left (body work) |
| 12 | Winter: banya door, snowballs and snowmen | in season, daily | 1: paying at the door and the snow's E without `PromptAllows` (`Winter/LyudWinterPlay.cpp:1286, 2102`) | fixed |
| 13 | Kite rescue (a kite in a tree) | a few times a season | 1: taking the line ignored `PromptAllows` (`Kite/LyudKite.cpp:2913`) | fixed |
| 14 | Cinema (newsreel, loose film) | an evening a week | 6: Tab dead while the run holds the ExternalScreen (`City/LyudCinema.cpp:571`); 3: the screen and the beam jump from the card's dim to full (`City/LyudCinema.cpp:431`) | fixed both |
| 15 | Hero's room: the shelf and wall chooser | at home, now and then | 6: Tab dead in the chooser (`Home/LyudHeroRoom.cpp:1122`); 4: moving the choice silent (`Home/LyudHeroRoom.cpp:1093`); 8: the options' labels are made when it opens (a language switch with it open keeps them) | 6, 4 fixed; 8 left (rare) |
| 16 | Station hall: buffet, attendant, punch, shelf, night bell | every station visit | passes 1, 4, 5, 6, 8; 2: the cup is handed by the counter service (another agent's) | nothing to do here |
| 17 | Front door: lost and found, the usual | medium | passes | nothing |
| 18 | Train tickets (boxes on the halts), the conductor | medium | passes (PromptAllows, bike guard, coins sound, ru/en/ja) | nothing |
| 19 | Fishing rod | anglers, long sessions | passes (override hold, mouse keys, sounds, prompt rule, language) | nothing |
| 20 | Dinghy (yacht school) | low-medium | passes (hands on tiller and sheet, many sounds, HUD, exit restores the camera) | nothing |
| 21 | Beach: stones, castle, finds, the buoy | summer | passes (PromptAllows, deck chair hold, sounds) | nothing |
| 22 | Kite flying | windy days | passes (reel hold with owner, ClearHold) | nothing |
| 23 | Transit route map (SLyudTransitWidgets) | every trip | passes (Esc / E / Tab / M close it) | nothing |
| 24 | Book club evening | monthly | passes | nothing |

## The fixes (one commit each, in order)

1. Bike: the stand clacks as it is kicked up or comes down (`ALyudBike::Place`, once as the stand passes half way, the
   hero's and the residents' bikes, at the sliders' level).
2. Bike: E while leading it gets on only when the bike's line is showing.
3. Cable car: E at a panel, a board or a cabin's door only when its line is showing; nothing offered from the saddle.
4. Train: E sits down only when the seat's line is showing (standing up keeps priority).
5. Rowing boat: the oars splash at each stroke's catch, the hull knocks getting in and out and against piles (0.8 s quiet).
6. Books: the reader plays `diary_open`, `diary_page` / `diary_pages` (only when a page really turned) and `diary_close`.
7. Telescope: stepping back eases out (the field closes, the view blends to the eyes over 0.3 s); the turret clicks.
8. Cinema: the projector's lamp eases over 1.2 s (MIDs written only while it moves); Tab leaves like E and Esc.
9. Hero's room: Tab cancels the chooser; a soft click as the choice moves.
10. Letters: E at a box only while the box's line is showing.
11. Winter: the banya's door and the snow's E only while their line is showing.
12. Kite: a snagged kite's line taken up only while its line is showing.
13. Photo: the focus ring (`slide_click`), the rewind (`reel_click`) and the album's leaves (`diary_page`) are heard.
14. Instruments: the keyboard's words follow a language switch (`SLyudInstrument::SetWords`).
15. Bike: the riding keys shown for the first 7 s in the saddle (`ui.bike.prompt_ride`, ru/en/ja).
16. Train, cable car: `[R] Read` on their seats with a book on loan (`ui.train.stand_read`,
    `transport.prompt.seat_up_read` through `localization/transport_strings.py`).
17. Train, cable car: R does not open the book with the film camera at the eye (R winds the film there).
18. Books: a turned leaf settles over the new spread (a paper sheet fading over 0.22 s).

Cost: nothing new ticks; every addition runs on an event (a key, a stand crossing half way, a stroke's catch) or only
while something fades (the cinema's lamp, the book's leaf, the telescope's 0.3 s). No allocation per frame (the
instruments' language check compares a cached string). No new sounds: every id is an existing pool.

## Suites

All run in this checkout after the fixes: `tools/booksim/run.sh` (68 checks) and `run.sh reading` (77),
`tools/instrumentsim/run.sh` (514), `tools/telescopesim/run.sh` (180), `tools/cinemasim/run.sh` (9 films, 0 failures),
`tools/photosim/run.sh` (0 errors, the usual 10 warnings), `tools/lettersim/run.sh` (ok), `tools/winterplaysim/run.sh` (85
passed), `tools/kitesim/run.sh` (all ok), `tools/homesim/run.sh` (491), `tools/fishing/run.sh` (all ok),
`tools/transportsim/run.sh test` (all ok), `tools/railsim/run.sh test` (ok), `python3 tools/check_localization.py` (31751 keys,
the same 11 problems as main: icon pictures not in this LFS-less checkout), `python3 tools/check_unity_names.py` (0 duplicated,
0 shadowed). Nothing here compiles Unreal: the C++ must be built on the Mac.

## Still weak (for a next pass)

- The hand: the film camera is not in the hand when raised, the guitar is not in his hands, the hands are not on the piano's
  keys, no book in the hand on a bench (all need a mesh or a pose per thing; `UHeroReachComponent::SetOverrideHold` is ready).
- Seats snap: `AHeroCharacter::SitOn` puts the body and the eyes on a train's, a cabin's or the boat's seat in one frame (shared
  seat code, the seats owner's).
- The hero's room chooser keeps its options' words after a language switch while it is open (rare).
- The telescope's white-out (the sun in an unfiltered tube) still ends with a cut back to the eyes.

## Must be seen in the engine

| Fix | How to check |
|---|---|
| 1 Bike stand | `Bike.Goto club`, E: a clack as the stand kicks up near the end of getting on; E to get off: a clack as it comes down; R then R: up and down again. A resident taking an entrance bike (`Bike.NpcRide <entrance>`): the same, heard close only. |
| 2 Bike lead | R to lead a bike to a park bench until the bench's line shows; E sits (or does the bench's thing) and does not also put him in the saddle. Away from it E gets on. |
| 3 Cable car | Ride a bike to a station's call panel: no panel line, E gets him off only. Lead a bike by the panel: one E does one thing. With a bench's line up near the panel, E does not open the map. On foot alone everything as before. |
| 4 Train seat | On the train, with the conductor's or a door's line up over the seat, E does not sit him down; standing up still works on E. |
| 5 Rowing boat | `lyud.Fish.Boat board`, W: a soft splash every stroke, louder with W held; row into a pile: one knock, not a rattle; Space at the pier: a knock as he steps out. |
| 6 Book sounds | `lyud.Books read`: a page sound on D and on a click; none at the last spread; Esc: the close sound. |
| 7 Telescope | Look through the coin scope, W/S: a click per eyepiece (none at either end); E: the black closes and the view glides back over ~0.3 s; Esc and Tab do the same; nothing jumps. |
| 8 Cinema | Watch the newsreel: the screen and the beam come up over about a second as a film starts and go down for the next card; Tab leaves the hall like E. |
| 9 Hero's room | Open a shelf's chooser: A/D clicks softly; Tab shuts it and the diary does not open on that press. |
| 10 Letters | Stand at a postbox next to a bench whose line is up: E does not open the letter page. |
| 11 Winter | `lyud.City.Ice` and the banya's door with a talk offer up: E does not pay; the snowman's E with a bench line up does nothing. |
| 12 Kite rescue | A snagged kite (`dev.tp.kite_poplar`) with a talk offer up: E talks only; then E takes the line. |
| 13 Photo | Raise the camera, the wheel: a soft click per focus stop; R: a reel sound; P album, A/D: a leaf sound per page. |
| 14 Instruments | Open a piano, then `lyud.Language ja` in the console while the keyboard is up: its name, hints and tune list turn Japanese at once (and back with `lyud.Language ru`). |
| 15 Bike keys | Get on: the line names W (Shift), S, A/D, E for 7 s, then nothing at speed, `[E] Get off` when slow. In `en` and `ja` too. |
| 16 Read on seats | Borrow a book, ride the train seated: the line says `[E] Stand up   [R] Read`; R opens the book; the same in a cabin on its bench. Without a book: the old line. |
| 17 R and the camera | Seated in the train with the camera raised, R rewinds only. |
| 18 Book leaf | In the reader, D: the new spread comes up through a pale sheet in a fifth of a second; no flicker on the contents list (Q). |
