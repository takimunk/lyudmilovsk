# Quest pass 1222: the generated quests (city, ship, wall flats, sailing, kites)

## The split

Two passes ran side by side on 2026-12-22. The rule that keeps them apart:

- **This pass (worktree `qcity`, branch `quests-polish-city-1222`)**: every quest of `Content/UI/quests.json` whose line
  carries `"from": "tools/city/interiors.py"` (164: the content files `tools/city/content/*.json`: `home_*`, `tq`-less town
  quests, `unit_*`, `prom_*`, `clinic_*`, `school_*`, `wf_*` (x_wall_flats.json), `sail_*` (x_sailing_quests.json),
  `wfair_*`...) or `"from": "tools/ship/cruise_talk.py"` (14 `ship_*`), and the words of `kite_lesson`, `kite_poplar`,
  `kite_eight` that `tools/kites/town.py` writes into `Localization/quests/`. Changed only through the generators' sources
  (`tools/city/content/*`, `tools/ship/talk/*.txt` + `cruise_talk.py`, `tools/kites/town.py`), then the generators rerun.
- **The other pass (worktree `q`)**: every quest line of `quests.json` without a `"from"` (76: `awakening`, `waxwing`,
  `tq_*`, `tq2_*`, `tq3_*`, `fest_*`, `nh_*`, `yellow_arrow`...), hand-written in `quests.json`,
  `Localization/quests/strings_*.json` and `npc_dialogue.txt`, except the kite quests' generated words.
- Both may touch `quests.json` and `Localization/quests/strings_*.json`; each changes only the lines and keys of its own
  quests. `wall_flats.py` writes no quest (the `wf_*` quests are interiors.py's, from `x_wall_flats.json`).
- **First hour** (prologue to the first evening) is a third thread's: the generated quests that begin on the first walk
  into town (`city_tour` on reach town, `photo_strip` and `unit_*` on reach promenade, the four market quests on the visit
  that `town_road`'s bread sends the hero to) are scored but not changed here; findings in "For the first-hour review".
