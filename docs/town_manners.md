# The townsfolk's characters and manners

The people's life (docs/town_life.md, docs/people.md) says where somebody is and what they do. This layer says how
they do it: who they are in manner, the small thing their hands are doing now, what they notice of the player and
of each other, and the weather's say in what they choose.

Code: `Private/People/PeopleManners.{h,cpp}` (plain C++, runs in `tools/mannersim`), `Private/People/BodyGestures.{h,cpp}`
(the gestures), `UPeopleLifeSubsystem` (owns it, feeds it), `ANpcBody::SetManner` (shows it).
Data: `Content/PeopleData/manners.json`.

## Personas

Everybody has a persona worked out from their key (the same every game, nothing in the save):

- **warmth**: greets and waves .. keeps to themselves
- **nerve**: fidgets, looks at the watch .. calm
- **curiosity**: looks at what goes on .. minds their own business
- **tidy**: prepared (an umbrella with them) .. careless
- **habits**: smoker, phone, reader, feeder (crumbs for the birds), photographer, knitter, umbrella, sweet (an ice
  cream on a warm day), dozer, hands_back; and left-handed (the gesture and the prop go to the left hand)

Age, occupation and temper shift the odds (a pensioner feeds the birds and walks with the hands behind the back, a
student lives in the phone). Habits also draw people to what suits them: `FManners::ApplyLikes` adds to their likes once
(a feeder to `feed_birds`, a reader to `read_bench`).

Town talk knows them too: `temper = warm | reserved | nervy | calm | curious | tidy | careless` (a trait over 0.66 or
under 0.34; lines in `tools/barks/lines/12_tempers.txt`), so the same bench is talked about differently by different people.

`lyud.People.Who <key>` prints somebody's persona; `tools/mannersim/run.sh who` lists the town's.

## Manners

A manner is a row of `manners.json`: when it fits (pose, activity, place kind or place id, habit, age, hours, outdoors, rain, sun,
temperature, a need, a holiday gathering, waiting for the train), how likely (weight, a trait), how long, its cooldown,
what it puts in the hands. The file's `_doc` lists every key.

- **force** rows are what somebody does while they fit: an umbrella in the rain (those who have one; the rest cover
  the head or hug themselves and hurry), the rod while fishing, the brush at the easel, the bag carried home from the shop, the paper
  on the bench in the morning (`read_paper`), the keys at the hall's piano, the postwoman's bag.
- the generic rows (a fidget anybody may do anywhere: `FMannerDef::bGeneric`) go round and keep apart: the last of
  them hardly again, the two before it less likely (`FMannerState::Ring`), and not one the people within a few metres
  began in the last 12 s (`FManners::Marks`, a fixed hash grid of what was started where). The calm hold a fidget longer
  and idle longer between, the nervous the other way. The weather's forced rows (an umbrella, an arm over the head) are
  taken up and put away each at their own beat over a few seconds, not by the whole street in one frame.
  `"trait": "-warmth"`: the less of it, the likelier (the reserved fold their arms).
- weighted rows are picked now and then against `idle_weight` (doing nothing in particular): folded arms, hands on
  the hips, a stretch, a yawn, a look at the watch (more of it waiting for the train), a look at the sky, a hand over the
  eyes against the low sun, cold hands rubbed, a phone call, the phone scrolled, a cigarette, a photograph, a newspaper
  on the bench, knitting, an ice cream, a cup, a doze on the bench after lunch, claps and swaying at a holiday,
  the binoculars of the birdwatchers (on the island's spots, the ornithologist's bench, the hide at the starlings),
  a flat stone sent over the water, the dominoes put down in the sanatorium's lounge, the cup at its pump room, the
  spade, the watering can and the weeding at the allotment's beds, the weekend fair's crew at work (docs/weekend_fair.md).
- work rows for two jobs that have no clip of their own:
  - `keep_time` (the promenade band's `band_play`, standing, weight 8, 20-60 s; the ship's band at `band_concert`,
    `band_concert2`, `band_rehearsal`, `band_dinner_set`, seated, weight 6, a row from `tools/ship/cruise_people.py`):
    no instrument mesh exists, so nothing is mimed in the air; the beat is kept at ~100 a minute: the back and the head
    sway on every other beat, the head nods on each, the main hand pats the side of the thigh (seated: its top), the
    other hangs easy; every ~13 s a ~2.5 s rest; a per-person phase.
  - `serve` (the kvass seller's `vend_kvass`, standing, weight 6, 11-33 s, cooldown 8; prop `cup`): an 11 s cycle: the
    mug at the chest, lowered under the tap with the other hand up on it and the head down at the filling (~2.6 s),
    handed out over the counter at arm's length (~1.4 s), back to the chest.
  Both count as busy in Passing: a musician or a vendor at work doesn't wave back.
- **react** rows are never picked: the game starts them (`ReactManner`): a wave, a nod.
- `chore` rows fit only while a staffer does that chore between customers (docs/town_rooms.md): `shelve`, `wipe`,
  `sort`, the mop, tea in the corner.
- one-shots with no row at all, only ever asked for by a feature (`ReactManner`; `FManners::React` runs them with no row
  behind them, nothing in the hands; mannersim leaves them out of "every manner has a row" and "every manner is seen"):
  - `throw` (the snowball fight, `ULyudWinterPlay::TickFight`): an overarm throw of ~0.9 s, asked for 0.5-0.3 s before a
    child's ball leaves (only within the throwing range): the snowball held at the chest, the hand back behind the
    shoulder (~0.3 s, the other arm out at the target), whipped forward past the head to the release (~0.4-0.5 s, the
    fingers opening), the follow-through down across the body; the throwing shoulder drops in the wind-up and comes over
    after it. Left-handers throw with the left. While it runs, nothing else is started on them (another reaction is
    refused), and it counts as busy in Passing.

Only people who have a body now are updated (a few dozen); between picks an update is a couple of comparisons
(~0.1 µs a person in mannersim). Nothing allocates after `Bind`.

## Noticing

- **the player** (`FManners::Notice`, 4 times a second for whoever is drawn): a glance when he comes near (the curious
  look longer; children turn round to watch), and events: `hero_runs` (he runs past close), `hero_close` (he stands
  within arm's reach for a few seconds), `hero_lamp` (the head lamp in their eyes at night). The events go out through
  `UPeopleLifeSubsystem::OnPersonEvent`; `ULyudTownTalkSubsystem` says a line for them now and then
  (`on = hero_runs` sets in `tools/barks/lines/10_manners.txt`).
  Also `hero_sneaks` (crouched, creeping up behind somebody's back: they start and turn round) and `hero_rides` (a
  bicycle tearing past).
  And what he is up to: `hero_fishes` (his line is out a few steps from them: the curious ask what's biting),
  `hero_swims` (he is in the water: seen from the shore and the promenade above, up to 32 m; other words in the cold),
  `hero_sits` (he sat down beside them on a bench).
- **not all at once** (docs/audits/people-alive/manners.md): whether somebody looks at him is decided once as he comes
  into sight (the curious mostly; the fewer, the more already look at him) and *when* is a beat that grows with the
  distance and the calm, so a group doesn't turn as one. Standing in somebody's face (`hero_close`): the nervous step
  back (`FMannerState::BackOffUntil`, the body's side) and fold their arms or hug themselves, the reserved fold their
  arms, the warm nod; creeping up on the jumpy makes them start (a short hug_self).
- **they come to know him**: `UPeopleLifeSubsystem::NoteMet` counts the days somebody has greeted the player (kept
  with the save, `MetHero`); town talk's `met = new | seen | known` (1-4 days: seen; 5 and more: known) picks other
  greetings ("there you are, I hadn't seen you about"), and those who know him greet more readily and wave.
- **each other** (`FManners::Passing`, twice a second): a glance at somebody passing, a wave or a nod between
  people who know each other (friends, a household). And a goodbye: whoever has just got up (within 6 s of leaving
  what they did) from where a friend or one of their household stays on turns the head back to them and waves or nods
  over the shoulder; the one who stays answers.
  Nobody greets the company they walk with; the reserved let a neighbour go by now and then; the greeter looks at whom
  they greet, and a greeting or an answer after others round them comes a beat after each (no nodding in chorus).
  Neighbours of one house nod (never a wave). On the way people who know each other also stop for a word, and doors
  are held: docs/town_life.md "The days". A row of `manners.json` may ask for a day: `"today": "sleepy"`.
- **greetings** (town talk): the warm greet the player nearly always, the reserved hardly ever; a greeting comes with a
  wave or a nod, and some who say nothing still nod.

## Weather in the choices

`FWorld::Rain` and `TempC` (from `ULyudWeatherSubsystem`) weigh on what people choose: outdoor seats and lookouts lose in
the rain and the frost, the water gains on a warm day, and a free outdoor activity is left when the rain starts
(activities with `"rain": "ok"` are not). A fine evening (18:00-21:30, dry, over 12 C) draws walkers and those who stand and
look to the promenade, the pier, the fountain and the squares, the more the warmer (twice the mild evening's crowd at 23 C).
New activities: `jog`, `play_run` (children), `feed_birds`, `read_bench`;
`"pace"` makes an activity's walk a run.

Getting their breath back (`FWorld::Start`, `FPerson::BreathAt/BreathFor`): on a way of more than 250 m on foot those
of 68 and over stop a little past the middle, out of doors, and stand for 12-40 s before going on (not in the rain, not
when late, not with a ride on the way). The body gets speed 0 while they stand, as at a stop with the bicycle.

## The sky's shows

Northern lights, a rainbow, fireworks: `FMannerNow::SkyShow` (0..1) says there is something to see up there, and the
rows with `"sky_show": 1` fit only then (the likelier the more of it): heads go back (`look_sky`, walking too), the
curious and the children point (`point_sky`), photographers lift the camera. A show also takes people away from what
their hands were at (not from a forced manner: the angler keeps the rod). `UPeopleLifeSubsystem::RefreshSkyShow`
reads `ALyudRareSky::GetNow()` once a second (the lights by night through the gaps in the clouds, a rainbow by day);
people get used to a long one (full for 2.5 minutes, down to 0.3 by the seventh). `ALyudFireworks::Fire` calls
`SetSkyShow("fireworks", ...)` with every shell (the holidays' shows and the weekend fair's Sunday firework alike). Town talk gets `weather = aurora | rainbow | fireworks` while it lasts
(sets `sky_*` in `10_manners.txt`). `lyud.People.SkyShow [seconds] [aurora|rainbow|fireworks]` stages one.

## At the counter

A customer on their feet and whoever serves them at the same place within 4 m (`LyudBarks::AtCounter`) are a pair for
town talk's exchanges, like two people chatting or sitting side by side: `tools/barks/lines/11_counters.txt` (sets with
`doing = shop shop_town` + `doing2 = work`, or the seller first). Works at shops and kiosks; the market's visitors
stand by the door, too far from the stalls, until its slots are laid out at them.

Thunder: `UPeopleLifeSubsystem::OnThunder` hears `ULyudWeatherSubsystem::OnLightning`; when the sound of a strike within
4 km reaches the camera, people out of doors start (shoulders up for a second or two; the nervy and the children
more) and one of them has a word (`on = thunder`).

## Routines

- **Spots of their own** (`FWorld::PickSlot`, `FOptions::OwnSpots`, 110 m): out of the many benches, cafes and
  stretches of the promenade everybody has a few (about one in eight, by a hash of person and place: the same every
  game) they go out of their way for. So the same old man is on the same bench every morning, and a cafe has its
  regulars. Not at home, at work, at a holiday's gathering or in the club (its stations are people's own already).
- **Company** (`PickSlot`): a bench or a spot out of doors, or a cafe's or a restaurant's table, where somebody they know
  already is draws them, to the seat next to the friend's
  (worth up to ~100 m of walking for the sociable), so friends end up on the same bench.
- **A ritual** (`FManners::ApplyLikes` sets `FPerson::RitualAct/RitualHour/RitualMore`): one thing each grown-up does at
  their own hour every day, by who they are: a feeder's crumbs for the birds between half past eight and half past
  ten, the morning constitutional of those who walk with their hands behind the back, a reader's bench with the paper
  in the afternoon, a dozer's bench after lunch, the sweet tooth's coffee, a photographer's evening walk; the nervy jog
  at seven, the warm chat in the evening, the curious go into town before lunch, the tidy shop in the morning; everybody
  else takes an evening stroll. Within 45 minutes of the hour the activity scores up to 0.45 more; people at work then
  simply miss it. `lyud.People.Who <key>` prints it.

- **The household's weekend outing** (`ApplyLikes` sets `FPerson::OutingAct/OutingDay/OutingHour/OutingPlace`): every
  household of two and more has one, the same every game: on Saturday or Sunday at their hour they all go to the same
  thing at the same place (one of the four nearest home that have it and room for them all): the sea front, a stroll, the fair, crumbs for
  the birds; a table at the cafe or the restaurant for those without small children. From half an hour before the hour
  to an hour and a quarter after (`FWorld::OutingNow`) it scores 0.7 more, people leave what they chose for it
  (`Interrupt`), take a slot at that place and stay till the others have been there a while. Those at work miss it.
  The day and the hour are the ones that keep the fewest of them at work. In mannersim 173 of the 262 households have two
  and more of theirs there together (161 whole). Those who walk (a
  stroll, the fair) keep together: `FWorld::Wander` sends everybody after the first of the household at it (the lowest
  id), to the free spot nearest theirs, a few seconds behind (83% of the time within 40 m). Town talk:
  `doing = outing` (sets `outing`, `outing_kid`). `tools/mannersim/run.sh outing` prints a weekend.
  Setting out: whoever leaves for the outing goes on foot (no bicycle), those of theirs within 25 m look up within a few
  seconds and follow, and on the way (`FWorld::WayTogether`) the one in front dawdles, the one behind steps out, and side
  by side they go at the slowest's walk. Most households are scattered about town before their hour, so this shows
  mostly with those who leave home together.
  Going home: when the first of them gets up from the outing to go home, those of theirs still at it within 60 m get up
  within a few seconds and go along to the same thing at home (`FPerson::HomeWith`, `Think`: "home with theirs"; not
  those with a duty), on foot and keeping together the same way: in mannersim about a third of the way home from an
  outing is walked with one of their own within 10 m.

- **A weekly date with a friend** (`ApplyLikes` sets `FPerson::DateAct/DateDay/DateHour/DatePlace/DateWith`): everybody
  is paired with the first friend of theirs still free (376 pairs), and one weekday a week at their hour the two meet at
  the same thing at a place between their homes that has room: a talk, a bench, the cafe or a stroll after work; the
  old in the daytime (a bench, crumbs for the birds); children at the playground after school. It works as the outing
  does (`FWorld::MeetNow`: 1 the household's outing, 2 a date), and on a stroll the two keep together. In mannersim's
  Wednesday 41 of the 73 pairs whose day it is meet (the day and hour are picked so that both are off work) (the rest: work, the culture club, supper). Whoever comes second takes the seat next to the one already there (`PickSlot`: 39 of the 43 side by side). When one of the two gets up to go, the other doesn't sit on alone: a goodbye, and they go a few seconds after (`FWorld::Start`). Town talk:
  `doing = date` (sets `date`, `date_kid`, the exchanges `date_talk`). `tools/mannersim/run.sh dates`.
- **A word with their own** (`LyudBarks::WithTheirOwn`): two of a household at their outing, two friends at their date, a
  grown-up and the child they mind, within 4 m, are a pair for town talk's exchanges (sets `own_talk`, `own_talk_child`,
  `date_talk`, `mind_talk`, `mind_talk_child`). Walking side by side with one or two of theirs on any walk, and gathering
  for a word with those they know, is docs/town_pursuits.md ("Company", "Gatherings"; `doing = company`, `huddle`).
- **Keeping an eye on the children** (activity `mind_child`, `FWorld::ChildToMind`): while a child under 12 of theirs is
  out at play (`playground`, `play_run`) within 450 m and nobody of the household is by, one grown-up leaves what they
  chose, comes to a spot by the child and stands turned to wherever the child runs; they go when the child does. Those
  at work or asleep don't. In mannersim's weekend 55% of the child-minutes at play have a grown-up of theirs within 80 m
  (most of the rest is the walk there). A child setting out to play makes the grown-ups of theirs within 30 m look up at once, so one of them
  goes out with the child (a fifth of the children's way there is walked together; 60% of the play has a grown-up by).
  A child off to play with nobody of theirs along runs there (`FWorld::Pace`).
  When the child goes home from play, the grown-up goes along (`HomeWith`: to a
  rest at home) and the two walk side by side (`WayTogether`): about half of the children's way home from play is walked
  with their grown-up within 12 m. Town talk: `doing = mind_child`.

## The gestures

No new clips. A manner's gesture is a few goals for the hands, the head and the back worked out from the time since it
began (`LyudGesture::Eval`): a goal is a point from the pelvis, the chest or the head, the way the fingers point, what
the palm faces and how far the fingers close. `ULyudBodyAnimInstance::SetGesture` eases toward it, and the animation
worker reaches it with the arms on top of the clip (`LyudGesture::Apply`: two-bone IK, the hand turned, the fingers
curled). So a gesture goes with any pose and any body, melts into the next one, and a left-hander does it with the left
hand. Standing with folded arms uses the `FoldArms` clip (`LyudGesture::ClipFor`).

Props are static meshes `/Game/Characters/Humans/Props/SM_Prop_<name>` (phone, cigarette, camera, umbrella, rod,
brush, binoculars, newspaper, book, knitting, ice_cream, cup, bag, spade, watering_can, mop, torch, suitcase, broom,
rake, cake_box, flowers, candy_apple; and the things that stand by them: easel, bucket, chess), made by `blender/humans/props.py`
and imported by `unreal/scripts/import_props.py`. A manner whose prop's mesh is missing is never picked. How each sits
in the hands is `LyudGesture::HoldOf`:

| hold | props | the mesh |
| --- | --- | --- |
| Upright | umbrella, ice_cream, cup, watering_can, candy_apple | origin at the grip, +Z up (the can's spout +X) |
| Hanging | bag, suitcase, cake_box, flowers | origin at the handles (the box's string loop, the bouquet's stems), hangs along -Z |
| Palm | phone | long axis X, the screen +Z |
| Fingers | cigarette, brush | along +X from the fingers |
| TwoHands | camera, binoculars, newspaper, book, knitting | length X, the face the holder looks at +Z |
| Pointing | rod, torch | along +X from the grip |
| Shaft | spade, mop, broom, rake | both hands on it: +X from the main hand's grip through the other hand and on to the head |

The props are low-poly, flat colours, no words. UV0 is metres on each face's own plane (the house's way, as
`blender/city/interior_kit.py`). Every prop is linted as it is built: degenerate and needle triangles, stretched or folded
UVs, a winding that fights the normal, faces in one plane over one another facing the same way, and a flat piece laid on a
face (a decal: cut it into the face, as the cake box's print, or lift it 12 mm). Faces wholly covered by faces turned
against them (stacked bars' end caps) are dropped first; a sheet's two sides are kept. A prop that fails is not written and the run exits 1. `--only chess,cake` builds
a few.

**The days' things** (docs/town_life.md "The days"):

| prop | who, when | how |
| --- | --- | --- |
| `chess` (1496 tris) | the plan's two chess friends on a bench (`chess_bench`), and anyone playing alone there | not a manner's: `UPeopleLifeSubsystem::PresentChess` puts it on the seat between the two (`ANpcBody::PutDown` of the one with the lower id, or of the other when that one is not drawn), White toward the holder; both turn 20 degrees to it; alone (or when their bench was taken and the friend sits at the next one), it lies on the seat at their right. The dominoes gesture moves the pieces |
| `cake_box` (252) | a birthday, walking for 40 minutes after `buy_cake` (a shop or a cafe, 8:00 to 12:30, once) | manner `carry_bag`, `"after": ["buy_cake"]`, `"today": "birthday"` |
| `flowers` (381) | a birthday guest of 14 and over on the way to the visit | manner `carry_bag`, `"going": ["visit_home"]`, `"today": "guest"`; younger guests carry the bag (a present) |
| `candy_apple` | anyone who bought at a tent of the weekend fair (`wfair_buy`, docs/weekend_fair.md), for 10 minutes after | manner `ice_cream` (raised to the mouth now and then), `"after": ["wfair_buy"]`; EProp's last free bit (`PropsReady` is 32 bits) |
| `cake` (940) | for a table at a birthday | made and imported, not shown yet: every town flat is a shell, so there is no table to put it on. A walkable flat's host would show it at `host_guests` |

A two-seat town bench given as one point (`town_places.json` `"capacity": 2`) used to seat both sitters on the very
spot. `FWorld::SpotOf` now puts each 0.36 m to one side along the bench (the side the other has not taken), so two on a
bench sit side by side and the chess board fits between them. `tools/mannersim/run.sh` checks the chess pairs (two in five of
the plan's person-minutes side by side on one bench, none on one spot; the rest at the next bench) and a day with a
dozen birthdays (the cake box and the carnations carried).

`"going"` (manners.json) is new: only while walking to one of these activities. The guest's bag row had `"doing":
["visit_home"]` with walking poses, so it was never seen. A `"doing"` row can't fit on the way, because the activity
counts only once they are at it.

### Idle fidgets

Somebody with no manner, standing in `StandIdle` or sitting in `SitIdle` / `Sitting_Idle_Loop`, used to stay in the bare
clip for minutes. Now they do a small thing now and then, on top of the clip. No new clips and no caller are needed:
`ULyudBodyAnimInstance::UpdateFidget` (LyudBodyAnim.cpp) drives it, and `LyudGesture::EvalFidget` (BodyGestures.cpp)
writes it as a `FLyudGesturePose`. `UpdateGesture` then eases toward that pose, the same way it eases toward a manner's
gesture, so a fidget melts in and out on the gesture springs. The `lyud.Anim.Smooth 0` path is unchanged.

| Standing | Seated |
|---|---|
| `WeightShift`: the back rolls about 3 deg, the head stays level | `LeanBack`: about -5 deg |
| `Glance`: the head turns 20-34 deg to one side and back | `LeanForward`: about 6 deg |
| `TouchFace`: the main hand to the chin | `HandsKnees`: the hands from the lap to the knees |
| `ScratchNeck`: the main hand to the back of the neck | `SitGlance` |
| `Sleeve`: the main hand pulls the other cuff straight | `SitStretch`: the back arches, the head goes back, no arms |
| `Collar`: both hands to the collar | |
| `HandsBack` / `HandsFront`: the hands clasped for a moment | |
| `Watch`: a look at the other wrist, a short `check_watch` | |

- **When.** One fidget every 8-25 s. The nervous fidget at the short end of that range, the calm at the long end. Each
  one lasts 1-3 s. Every body draws from a hash of its own seed and its fidget count. The first fidget falls 2 s plus a
  random part of a gap, so people who came in together don't start together.
- **Who does which.** The choice follows the persona. High `nerve` means more weight shifts, face touches, neck
  scratches, watch checks and forward leans. High `curiosity` means more glances. High `tidy` means more sleeve and
  collar fixes and hands in front. A calm person puts their hands behind the back more often.
- **Children.** A child is a mesh whose hips are under 0.8 of the clips' grown-up, the same test as `KidTempo`. They
  never get `Watch`, `Collar`, `Sleeve` or `HandsBack`.
- **Size.** Hands peak at weight 0.8. The back stays within 7 deg and the head within 34 deg (a glance). The head's
  yaw uses the gesture convention (+ toward the body's left), so Apply turns it with sign3's `-HeadYaw`. The hands
  follow `bLeftHanded`, so a left-hander mirrors the fidget.
- **Never while** any of these is true:
  - a manner's gesture is on (`GestureWant.IsActive()`), so a manner-holder never fidgets;
  - a feature has the hands (`HandsPosed`: a guest's fork, a cook's pan, a rider's bars);
  - a leash is in a fist (`HoldInFist`);
  - a voice line or chatter is playing;
  - a look was given this frame (`SetLookCandidate`: a talk partner, a counter, something noticed), or `Attend` is on;
  - the eyes are shut;
  - any other clip is playing, such as Talk, SitTalk, Nod, FoldArms, Read, Eat, Walk or a computer.

  When one of these comes on, the fidget eases out. The next one waits at least 4-10 s after the body is free again.
- **Persona.** `ULyudBodyAnimInstance::SetFidgetPersona(Nerve, Curiosity, Tidy, bLeftHanded, Seed)` is optional.
  Without it, a body fidgets as an average person (0.5 for every trait), right-handed, with a seed from the instance.
  `ResetForNewPerson` sets these back to the defaults.
- **Off switch.** `lyud.Anim.Fidgets 0` turns fidgets off.

## API

`UPeopleLifeSubsystem`: `GetManner(Id)`, `GetTrait(Id, "warmth")`, `ReactManner(Id, "wave", Seconds)`,
`ForceManner(Name)`, `SetSkyShow(What, Strength, Seconds)`, `GetSkyShow()`; events `hero_runs`, `hero_close`, `hero_lamp`, `hero_sneaks`, `hero_rides`, `hero_fishes`, `hero_swims`,
`hero_sits` on `OnPersonEvent`.
Town talk sets: `manner = smoke phone_call ...` (what their hands are doing now).

## Testing

- `tools/mannersim/run.sh` (personas, the four weathers and a holiday, noticing, passing, a weekend's outings, the sky's
  shows, cost). The holiday is the sea festival on a Friday: the fair, the concert and the dance on the square, and the
  Vaults' Friday dances. Every manner must be seen in one of the five days; the claps and the sways only come at it.
  `run.sh day`, `run.sh outing`, `run.sh dates`, `run.sh who`.
- `SIM_SEED=<n> tools/mannersim/run.sh ...` runs the people's life with another seed (0 is the house seed). The picks
  are seeded, and some hashes mix in an activity's row number, so any change to the order of activities.json reshuffles
  the day. The bar of "friends keep their weekly date" is set from the spread over seeds. Measured on 2026-11-28 with
  `run.sh dates` over seeds 0-11: 38-50% of the Wednesday pairs met (mean 43%, sd 3.7; 61-69 pairs a seed). The old
  bar of 40% sat inside that spread, so a merge flipped it at random. The bar is now 30%: about 3.5 sd under the mean,
  8 points under the lowest seed. A real break (dates not kept, friends sent to different places) drops it far lower.
  When the town's content moves the mean, measure the seeds again and move the bar.
- `tools/mannersim/run.sh alive` (~3.5 min): what somebody who stops and watches sees over a Wednesday with a shower
  and a Saturday: the same fidget twice running or copied from a neighbour, a view starting one gesture in one second,
  the rain's start and end, the low sun, greetings answered, the player walking up to a group, standing in somebody's
  face, running through, creeping up (alive.h; the numbers: docs/audits/people-alive/manners.md).
- `tools/peoplesim/run.sh test|town`, `tools/barksim/run.sh`.
- In the game: `lyud.People.Manner <manner|next|auto>` (everybody drawn does it), `lyud.People.Who <key>`,
  `lyud.People.SkyShow`; developer mode (F7), group "Townsfolk".
