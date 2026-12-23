# Written but never connected (round 13, agent J): events, diary and rumour rules, line keys, saves

Branch `interact-1222-r13j` (base `interact-1222-r12`). Kinds hunted game-wide:

1. **Events nobody sends or nobody hears**: a quest step or start (Content/UI/quests.json), a diary rule
   (Content/UI/daylog.json from tools/daylog/content.py), a rumour rule (Content/PeopleData/rumours.json), a circle's deed or
   contest (Content/PeopleData/circle_guest.json) waiting on an event kind + target that no `ULyudQuests::Notify` (or the data
   the code sends from) ever sends; the reverse, events sent that nothing hears; **line keys written in ru/en/ja that nothing
   ever says** (like `line.yard.go` in round 12).
2. **Saved values never read back, or read but never written**: the models' flat-map `SaveState`/`LoadState` keys, save
   records by key, `UPROPERTY(SaveGame)` fields (in structs too), and game-instance fields an older save inherits because
   nothing clears them before a load.

Not hunted here (other agents): sounds and fades (I), items, icons, rewards without work (K).

## Audit table

| # | Kind | Where | Why it never worked | Met how often | Result |
|---|------|-------|---------------------|---------------|--------|
| 1 | event → diary | `Private/UI/LyudQuests.cpp` `UpdatePosition` (`HandleEvent(TEXT("reach"), ...)`) | A place reached went to the quests only (`HandleEvent`), never through `Notify`, so `ULyudDayLog` never heard `reach`: the diary rules `reach mayak_*` (lighthouse), `brook_*` (brook), `cable_*` (cable car) and `reach` any (the "new place" topic, `once`) waited for an event only the lighthouse gallery (`LyudLighthouse.cpp` `reach lighthouse_gallery`) sent. `tools/daylog/daysim.cpp` assumed it was noted. | every walk in town, every evening's entry | fixed `cbc92219` (`ULyudDayLog::NoteEvent` next to it; rumours and circles have no reach rule) |
| 2 | diary rule hears the wrong sender | `tools/daylog/content.py` `("do", "wf_*", "fair")` | Meant for the weekend fair's tents and games (`wf_organ`, `wf_table`, ...); the W-district homes' things are `wf_<home>_<thing>` too (99 acts: `wf_bosun_bed`, `wf_clocks_longcase`, `wf_keeper_log`...), so a look round a W-district room was written as "went to the fair". | any visit to the ten W-district homes | fixed `673e63ac` (the ten fair acts by name; daysim checks four home things) |
| 3 | diary rule exception names nothing | the cat rule's `except` list had `do_catalogue` | No act has that target (`look_catalogue` is the one). Harmless, stale. | – | fixed `673e63ac` |
| 4 | line never said | `reading.club.unread` (tools/reading/content.py → Localization/reading) | "The club is talking about «{0}». Finish it and you can join in." By the club with the month's book unread nothing at all happened: `ULyudReading::TickClub` only offered the join when the book was read. | every Thursday evening at the reading room until the book is read | fixed `b5f3f546` (a toast once a session each month, from the half-second check that already sets `bMayJoin`) |
| 5 | saved value inherited by an older save | `ULyudFishingState::Reset` (`Private/Fishing/LyudFishing.cpp`) | Cleared `bBoatSaved` and the hire, not `BoatPos`/`BoatYaw`/`BoatMooring`/`BoatLanding`: a save from before the mooring was kept (no `BoatMooring` field) kept the game left's mooring, and the load's `!BoatMooring.IsZero()` spawned the boat at the other game's place. | a load from the menu after rowing | fixed `7abb53b7` |
| 6 | saved value inherited by an older save | `ULyudBeachBook::Reset` (`Private/Sea/LyudBeach.cpp`) | The book's reset (OnNewGame, OnBeforeLoad: "nothing of the book of the game left carries into the one loaded") left `CastleAt`, `CastleBegun`, `CastleSeen`: a save with a castle but without the later `CastleSeen` washed it over the hours since the other game's last look. | a load after building a castle | fixed `396b193f` |
| 7 | saved, never read | `ULyudBeachBook.CastleBegun` | Set when a castle is begun, read by nothing (no "castle stood N days" yet). | – | allow-listed (`NEVER_READ`): a feature, not a wire |
| 8 | saved, never read | `Private/People/Friends.cpp` `Out["v"] = "1"` | The format's version stamp, for a later `LoadState` that must tell old maps from new (today's reads every bond by its field count). | – | allow-listed (`WRITE_ONLY`) |
| 9 | events sent that nothing hears | `card_sharp_missed`, `card_sharp_suspect`, `poker_beat/broke/hand/leave/sit` (LyudShipPoker), `circle_member/occasion/regular` (LyudCircles), `gull_snatch` (LyudFishing), `topi_turned_back`, `ural_dissolved` (LyudTopiMind), `look` (interiors' look acts) | Documented as events for quests to come (docs/ship.md, docs/circles.md, docs/bird_habits.md, docs/topi.md); no listener was clearly intended. | – | info (`check_event_wiring.py --orphans`), left |
| 10 | lines never said, kept on purpose | 23 keys / 16 families: `city.film.newsreel`, `dev.action.reading.quote`, `garden.look.{grass,dug,weedy}`, `letters.mailbox.title`, `letters.menu.reread`, `music.player.stop`, `poker.act.allin`, `sail.hire.*` (5), `sail.join.*` (3), `ui.books.keys`, `ui.rest.bell`, `ui.sail.*` (22 but `ui.sail.board`), `ui.shop.title_fair`, `ui.smoke.take_lighter`, `wfair.ride.off` | Superseded drafts (sail.join.ok, sail.hire.ok / no_certificate, ui.sail.hud.*), or a moment the system does not have (the record player has no stop, the poker model no all-in, the post menu no reread): features, not wires. `ui.rest.bell` is a sound's caption (kind I). | – | allow-listed in `tools/check_unused_lines.py`, each with its reason |

Checked and found connected (no finding): every quest objective and start of the 90 hand-written and cruise quests (the
164 town quests are quest_audit's) against its sender, with the target checked against the data the code sends from (map
places, bird species and the bird listeners of quest_scenes.json, festivals' ids, phases and shows, the kitchen's recipes,
collections' pieces, the cruise's events, the regulars' names); the 24 rumour rules and the 6 circles' deeds and contests;
the nine flat-map models (CityThings, CityCups, Home, Music, Garden, Letters, Friends, DayLog, CircleGuest) key for key; the
save records by key (BirdFlight, GameScreen, ForestFruit); the 15 structs stored in SaveGame fields (every member flagged);
every class with SaveGame fields has a saver; the other 13 game-instance subsystems clear every SaveGame field on a load.

## The checks (each a row of tools/run_all_suites.sh, section 3; docs/testing.md item 6)

| Script | Asks | Runs | Would have caught |
|--------|------|------|-------------------|
| `python3 tools/check_event_wiring.py` (`--orphans`, `--senders`) | every listened (event, target) has a sender: `Quests::Notify` calls read from the source (literals, ternaries, `TEXT("pre") + x` prefixes, Printf patterns, a local set from literals, a helper returning literals, wrappers such as `HeroEvent`, `ULyudKiteFlying::Event`, `ULyudWinterPlay::Event`, the sailing school's `Ev.Quest.push_back("sail ...")`), `HandleEvent` (heard by the quests only), `ULyudDayLog::NoteEvent` (the diary only), and the interiors/cruise data; quest targets compare ignoring case (FString), the diary's and rumours' exactly | 3 s | #1, the yard games of round 12 |
| `python3 tools/check_save_roundtrip.py` (`-v`) | model `SaveState` keys read in `LoadState` and back; records written and read under one key; SaveGame flags on saved structs' members; a saver for every SaveGame class; game-instance SaveGame fields cleared on a new game or a load; every SaveGame field read and set by someone | 6 s | #5, #6, #7 |
| `python3 tools/check_unused_lines.py` (`-v`) | a key of a family the C++ names key by key, found nowhere in the source or data (with or without `line.`, as a numbered variant's base, or under a composed prefix) | 2 s | #4, `line.yard.go` |

Allow-lists (each entry with its reason, and a warning when an entry is wired after all so it is dropped):
`check_event_wiring.py` `ALLOW` (empty), `check_save_roundtrip.py` `LEGACY` (empty), `WRITE_ONLY` (#8), `ALLOW_KEEP`
(empty), `NEVER_READ` (#7), `check_unused_lines.py` `ALLOW` (#10).

Results on the branch: the three new rows PASS; `quest_audit` 0 errors (6 warnings, as before); `daylog.test`, `questsim`,
`citysim`, `beachsim`, `fishing`, `booksim` PASS; `check_unity_names` 0 duplicates (1 shadowed name, pre-existing:
LeafX in LyudTrain.cpp / ForestFloor.cpp); `check_data`, `check_localization` and `check_engine_data` fail as on the base
(37 icons missing; `px_radio` is a radio by wildcard).

## Doubts

- The diary's pattern rules hear more than they mean elsewhere too: `("do", "~_photo", "photo")` takes a look at a photo on
  a wall (`wf_bosun_photo`, `t1h5_photo`, ...) for "took photos" (its plain lines include "was at the photo studio", so it
  may be meant loosely). Left: it is the diary's taste, not a wire.
- `nishimura_aya.views_tell.6` and `sorokin_oleg.autumn_report.6` are said by npc_dialogue.txt but have no lipsync entry
  (their .1-.5 do): a voice-generation gap, the sounds agent's kind.
- The event check reads C++ by text: a sender whose target comes through a variable it cannot follow counts as "any", and the
  listener's target must then only appear somewhere in the source or the data (a warning). New wrappers called from other
  files make their target "any" too.
- Diary topics for activities the game sends but the diary has no topic for (beach, sail, cook, poker) are features, not
  wires, and were not added.

## Must be seen in the engine

1. **The diary hears places** (#1): new game, walk from the club to the cable car's upper station and on to the lighthouse
   (or `Dev.*` teleport to `mayak_lighthouse` and to `brook_bridge`); in the evening open the diary (K or P) → "Days": the
   day names the cable car / the lighthouse / the brook, and a first place gets the "new place on my map" line once.
   `lyud.DayLog.Report` in the log shows the topics `cablecar`, `lighthouse`, `brook`, `place`.
2. **No fair in a W-district home** (#2): on a weekday (no fair) go into the bosun's flat W2-D090 and look at the bed,
   the chart and the photo (E on each): that evening's day has no "fair" line. On a fair weekend the organ or the tea table
   (`wf_organ`, `wf_table`) still writes the fair.
3. **The book club tells an unread book** (#4): developer action `reading.club_now` (Thursday 18:40) with the month's book not
   read; walk to the club's table in the reading room: one toast "The club is talking about «...». Finish it and you can join
   in." (ru/en/ja), once; leave and come back: no second toast that session. Then `reading.finish_month`: the "E — join the
   talk about the book" prompt appears as before.
4. **The rowing boat after a load** (#5): hire the boat, row it out, save (slot A); new game, row the boat elsewhere, then
   load slot A from the menu: the boat lies where slot A left it, never at the second game's place.
5. **The sand castle after a load** (#6): build a castle on the beach, save (A); new game (no castle on the beach); load A:
   the castle is back at its place with its wear; a new game after that shows none.
