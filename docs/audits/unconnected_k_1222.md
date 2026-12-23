# Round 13 K: items that show another's picture, rewards had without the work (2026-12-23)

Branch `interact-1222-r13k` (from `interact-1222-r12`, PR #294). Two kinds hunted game-wide, fixed small, then turned
into checks so they cannot come back. Sounds/fades (round 13 I) and quest/diary events and save fields (J) are other
agents'.

## Audit table

| # | Kind | Where | Why it was wrong | Met | Result |
|---|------|-------|------------------|-----|--------|
| 1 | held look | `Private/LyudInventory.cpp` `ULyudInventoryUI::SpawnHeld`, the plain sphere (was :1654) | every item with no `Look` and no bottle was painted the apple's red: a cut key, a find, a coat, the feeder, a fish handed across came into the hand as an apple | the kiosk's key cutting (`xk6_keycut` gives `find_key` from the seller's hand, `LyudCityThings.cpp:1532` `NpcGives`); quests `ship_key` (bring `find_key`) and `wf_keeper` (bring `bird_feed`) through `LyudQuests.cpp:791` `HeroGives`; friends' gifts (`friends.json`: binoculars, feeder, seven finds) through `LyudFriends.cpp:1240` | fixed `58e75263`: the red is the apple's only; the rest take their table tint |
| 2 | held look | same, for the twelve corvid finds | a find had a mesh of its own (`/Game/Birds/Items/SM_CorvidItem_<Kind>`, `ACorvidItemsRenderer`) but in the hand it was a ball | as 1 (the key, the coin, the ring, the acorn ...) | fixed `7a0739ce`: the find's own mesh at its own size and material |
| 3 | icon | 26 restaurant dishes `rs_*` | picture committed (`textures/localized/ru/icon_rs_*.jpg`), texture `T_Icon_rs_*` not imported: grey square in the pocket and on the menu (`SLyudRestMenu.cpp:143`) | every restaurant order | allow-listed (`NOT_IMPORTED` in `tools/check_item_icons.py`): the Mac's import makes them, no generation needed |
| 4 | icon | `kite_delta`, `kite_stunt`, `kite_dragon`, `keeper_whistle`, `cabin_key`, `cruise_ticket`, `cruise_ticket_hold`, `cruise_ticket_lux`, `cruise_diploma`, `ship_postcard`, `milk_cocktail` | no picture at all (paid, pinned or owed); no existing icon truly fits (a diamond or box kite is not a delta, the yellow lucky whistle is not the keeper's nickel one, the white milkshake is not the apricot cocktail with its shaker) | the toy shops, quest tq3_whistle, the cruise, the ship's bar | allow-listed (`NO_PICTURE`) with the reason per id; never pointed at another's picture |
| 5 | given, undefined | all data and C++ | nothing given or sold names an item that does not exist: 1756 names checked (acts' give and prizes, shops, quests' rewards and dev gives, scenes, counters, fair, festivals, garden, circles, friends, cruise, winter, sailing card, town paper, records; C++ `Add/Equip/Wear/Remove/Count`, `NpcGives/HeroGives/SpawnHeld/IconBrush/IconTexture` with a literal or a one-literal constant) | - | clean; locked by `check_item_icons.py` |
| 6 | shared picture | `textures/localized/*/icon_*.jpg`, `Content/Inventory/Localized/ru/T_Icon_*` | none: no two jpgs share a sha256 (per language), no two textures share an LFS oid, no two icon prompts are the same (three textures share a byte size, different oids) | - | clean; locked |
| 7 | stamp before the act | `Private/City/CityThingsModel.h` `FModel::Run` (the act's and the thing's `collect` given at E) | for a game act the corner's stamp came at the first E; Esc before the first move then gave the coin and the day's try back (`EndGame`, `UncountGame`) and kept the stamp: E, Esc, and the collection's piece was had without the game | 8 acts: `cm_chess`, `cm_dominoes` (commune_corners), `school_club_chess` (school_clubs), `street_dominoes` (street), `pev_invite`, `pev_white` (pev_evening), `sanatorium_exercise` (san_cure), `t1h5_chalk` (t1h5_santos) | fixed `6fd59d8b`: Run holds them back for a game, `FinishGame` gives them when it is played out (any result) |
| 8 | pay before the minutes | `LyudCityThings.cpp:1540` `Inv->Earn(O.Pay)` at the first E (round 12 moved the toast and the boss's hand to the end, `TellPendingPay`) | a save made during a job's fade (0.6 s to black) keeps the pay with the clock not yet moved; a load drops the untold toast | the fade jobs (`job_k1_papers`, `job_mk_boxes`, `job_px_watch`, `t4_round`) | left: the window is under a second and needs the menu opened in it; the right fix (give the pay back at save, as the bed's `SavedSleepPaid`) touches the save fields, J's kind. Minutes of jobs without a fade pass while moves are held (`JumpMinutes`) |
| 9 | daily limit reset on load | every C++ function that gives (pocket Add, Earn, GiveStamp) | 22 day/once gates found (the stoker's coal, the kitchen's vegetables and fish, the garden's fair, contest and seeds, the festival's lanterns, the city's paid sleep/game/show ...): all `UPROPERTY(SaveGame)` or in the owner's save record | - | clean; locked by `check_reward_gates.py` (one gate that is no reward allow-listed) |
| 10 | E twice / load / stamp again | the city acts (`Content/City/interiors.json`, 87 acts with a reward and a daily limit) | none gives past the day's count, after a same-day load, or stamps twice | - | clean; locked by citysim `oncechecks.h` |
| 11 | free paid goods | every JSON `{item, price}` (shops, counters, lobby, fair, festivals ...), the acts | no price 0 for a sold good; no act gives an item free with no daily limit; no job line pays on an act of no minutes | - | clean; the price part stays `check_data.py`'s, the act parts are in `oncechecks.h` |

Finds by kind: items/pictures 6 rows (2 fixed, 2 allow-listed groups with 37 items, 2 clean); rewards 5 rows (1 fixed,
1 left, 3 clean). Not met: held fish are still a grey ball (no hand-off hands a fish today; the fish meshes are
per species under `/Game/Sea/Fish`, a later small fix if a quest brings one).

## Checks added (and how to run them)

* `python3 tools/check_item_icons.py [-v]` - every item named by the data or the C++ is in the item table; every item has
  its icon asset, ru picture and `T_Icon` texture or an allow-list entry with why; no two items share a picture (jpg
  sha256, texture LFS oid, prompt); `-v` lists the allowed and stray. Row `check_item_icons` of `tools/run_all_suites.sh`.
  `tools/check_data.py` and `tools/check_localization.py` read the same allow-lists (`NOT_IMPORTED`, `NO_PICTURE`): the 37
  known cases are notes there now, anything new fails (both were red on main for exactly these).
* `python3 tools/check_reward_gates.py [-v]` - a lint: in every function that gives (pocket Add, Earn, GiveStamp), a
  member it reads and writes whose name remembers a day or a once must be `UPROPERTY(SaveGame)` or in the owner's save
  record. `ALLOW` holds one entry (the hero room's plant visit). Row `check_reward_gates`.
* `bash tools/citysim/run.sh` - new section "a reward is had once, for the work" (`tools/citysim/oncechecks.h`, on the
  real interiors): E past the day's count gives nothing; a save and load the same day does not give the day back; a stamp
  is new only once; a job's pay comes with minutes or a game; a game's stamps wait for the game and come when it is played
  out. Against the code before `6fd59d8b` the last two fail (8 acts).

## Results

| Suite | Result |
|-------|--------|
| citysim | 917 passed, 0 failed |
| check_item_icons | 273 items, 1756 named, 37 allowed, 0 problems |
| check_reward_gates | 22 gates, 1 allowed, 0 problems |
| check_data | 0 problems (was 1: the 37 textures) |
| check_localization | 0 problems (was 11: the pictures); `--code` 1 problem, pre-existing (`LyudRailway.cpp:27`) |
| check_unity_names | 0 duplicated names (1 shadow pre-existing: `LeafX`) |
| quest_audit / code_collections_audit | 0 errors |
| circlesim, circlesim data, questsim | all pass |
| togethersim data | 1 FAILED, the same on the base (`nobody is put in two places at once`, 4 clashes): not this branch's |

## Must be seen in the engine

1. Kiosk 6's key cutting (P-KIOSK6, `xk6_keycut`, 8-22 h, the seller on shift): press E, wait the 10 minutes: the seller
   holds out a small key (the corvids' key mesh) and the hero's hand takes it; no red ball.
2. Quest `ship_key` with `find_key` in the pocket, talk to its owner: the key goes from the hero's hand into theirs.
3. Give a friend a coin or a ring (friends' gift chooser): the coin's own mesh crosses; give binoculars or the feeder: a
   grey ball (not red) - the honest placeholder until they get a look.
4. The commune's chess corner (`cm_chess`): E, then Esc at once: the try comes back and no "commune corners" stamp is
   toasted. E again, play to the end (win or lose): the stamp comes with the result page.
5. The sanatorium's morning exercise (`sanatorium_exercise`, on a stay): played out, the `san_cure/exercise` stamp; left
   before the first beat, none.
6. Walk off in the middle of a chess game (after a move): no corner stamp (it was given at the start before).
7. After the Mac's import of the `rs_*` icons: the restaurant's menu and the pocket show the dishes, not grey squares.
