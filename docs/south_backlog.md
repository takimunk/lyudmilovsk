# The Aton coast: not done yet

What [south.md](south.md) leaves open, the nearest first. Everything here is a proposal.

## Looks

- **The brook is a calm sheet**: the river's ribbon calls anything narrow "fast" and drew the whole brook as foam
  (white blotches); the brook now shows 40% of that (`ALyudNorthRiver::FoamScale`). A material of its own for shallow
  water (the bed seen through it, a wet edge) is the real answer.
- **The stair's corridor** down the sea cliff still has straight sides, and the bowl between the shoulder and the
  headland's east face reads as a round crater from the air; the reedbed has no open water or mud.
- **The brook's water** is the North's river ribbon (`ALyudNorthRiver`) with its material: it inherits that river's open
  points (docs/north_backlog.md: no foam at the stones; the streaks were the river material's 0..1-across pattern,
  fixed 2026-12-22 on look/views-1222: the pattern now runs in metres on UV1). The fall in the ravine is only the
  ribbon on a steeper bed: no white water, no sound of its own.
- **The headland's south side** (the tunnel's portal face, Y -30) is still the old straight terrace edge; only the north
  and east brows wander. The railway's cutting sits in it, so it needs the railway's thread.
- **Words on the boards** follow the game's language only when the level starts (`LocalizeSouthBoards`); a change in
  the menu shows after a reload.
- **Lamps do not shine**: `park_lamp` (manifest `lamps`) is a mesh only; night lights through the town's street-light
  system are the next step. The lighthouse shines (branch `lighthouse`, docs/lighthouse.md).
- The lichen on the boulders is a pale cloth tile with hard edges (the atlas has no moss); the flower bowl's flowers are
  simple low-poly tufts, not procedural plants.

## Game

- **Used so far**: the seats and the coin viewer, the spring (drink, fill a bottle) and the alley's fountain, the boards,
  the stele and the belvedere's view read as pages, the boats to sit on (south.md "Things to do"); apples are picked off
  the orchard's live trees by the plant system. Not yet: the stepping stones over the mouth, the boats do not move.
- **People** walk the shoulder trail, sit at the belvedere, mend nets at the shed, keep the hives, watch the starlings
  from the hide and play at the brook (south.md "People", `tools/town/south_people.py`). Not yet: the cliff walk, the sea
  trail and the spring trail have nobody of their own; the hero's seats are not claimed against the townsfolk; the
  ornithologist sends the hero to the hide at dusk (`sorokin_falcon`) but has no duty there himself.
- **Quests**: three side quests of the story people send the hero down here (docs/quests.md "The coast quests"): Aya's
  `aya_coast` (the spring trail: Devil's Stone, the orchard, the ravine, a bottle filled at the spring), Sorokin's
  `sorokin_falcon` (the cliff walk's pillbox and pine, the hide at sunset) and Lange's `lange_mouth` (the stair, a fish
  at the brook's mouth). The yacht school's `sail_bottle` and `sail_lost_mark` use the wreck and the mouth, `town_road`
  the town trail. Not yet: the engine cannot tell the hide was reached at dusk (the journal and Sorokin ask for it), the
  orchard's beekeeper and the shed's fishermen give nothing (townsfolk: their days do not bring them here reliably in
  autumn, `tools/townchatsim/run.sh where`), the belvedere's coin viewer, the boards and the stele are no quest's step
  (`read <spot>` is sent but the quest checkers do not know the south's spots), and the new lines are not voiced.
- **Animals**: `tools/bird_habitats.py` and `tools/animal_map.py` are re-run after the land changed, but no habitat was
  drawn for the new land on purpose (kingfisher and dipper on the brook, bees at the hives, a heron at the mouth).
  Since interactives item 43: the brook has bird places of its own (`tools/bird_habitats_brook.py`, kinds Brook and
  Mouth plus the fishermen's shed's ridge; docs/bird_life.md "The brook"): the heron, wagtails, gulls, swallows and
  martins, rooks and jackdaws, the cormorant use them. **Queued for the bird models thread:** the kingfisher (the
  valley's bends, a perch over a pool) and the dipper (the ravine's stones): new species, they need models before the
  bird life gets them. The bees at the hives and the reed's frogs are sound points as data (`tools/sound_points.py`,
  docs/sound.md "Sound points"); the soundscape does not play them yet and their two sounds are not generated.

## Data to refresh after any change of the land here

`python3 tools/south.py --check && python3 tools/south.py`, `tools/transport.py`, `tools/ui_map.py`, `tools/ui_map_ink.py`
(LFS pictures: from the Mac), `tools/bird_habitats.py`, `tools/sound_points.py`, `tools/animal_map.py`, `tools/people_map.py`, then
`unreal/scripts/build_scene01.sh`.
