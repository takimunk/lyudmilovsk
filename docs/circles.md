# The hero at the circles' meetings

The town's six circles (docs/town_pursuits.md: the Saturday anglers on the pier, the knitters by the pond, the Sunday
painters, the young naturalists in the park, the guitar by the bonfire, the Surf choir at the Vaults) meet every week whether
the player is there or not. This is his side of them: he is asked in, takes part, and becomes one of their own.

| What | Where |
|---|---|
| The rules (plain C++, no engine) | `Private/People/CircleGuestModel.h` (`LyudCircleGuest::FModel`) |
| The game's side | `ULyudCircles` (`Public/People/LyudCircles.h`, `Private/People/LyudCircles.cpp`) |
| Words and data (ru, en, ja) | `tools/circles/content.py` → `python3 tools/circles/build_circles.py` (`--check`) |
| What it writes | `Content/PeopleData/circle_guest.json`, `Content/Localization/circles/`, `tools/city/content/x_circles.json` (+ strings; run `tools/city/interiors.py` after), `Content/Dev/teleports/circles.json` |
| The choir's seats on the stage | `tools/town/town_circles.py` (place `P-HALL-CHOIR`; `town_life.py` runs it before `town_pursuits.py`) |
| Tests outside the engine | `tools/circlesim/run.sh [rules\|data]` (the rules and the data, seconds); `tools/peoplesim/run.sh circles [days]` (`tools/peoplesim/circle_guest.h`: the town) |

## How it goes

**The invitation.** Two ways, whichever comes first:

- in town: a member of a circle whose next meeting is at most two days off, within five metres of him for three seconds
  (at once if they are friendly with him already), says when and where (`line.town.circle.<id>.invite.<n>`), and the
  diary notes it. One such invitation a day at most;
- at the meeting: standing within nine metres of it for four seconds, he is called over (`...come`).

**The meeting.** A meeting is on while two or more of the circle's members are at it (the life decides: the weekday,
the hour, the weather; nothing here moves them). In bad weather a circle meets under a roof (docs/town_pursuits.md "The
circles over the weeks": the anglers' tackle, the knitters, the painters' still life in the hall of the Vaults, the guitar
on its stage): he finds them there as at their own place, and the rounds are the same. Invited and near, he gets "E" to join. Then three rounds: a member's
line, an "E" of his own (hold the skein, mix the paint, clap on one and three), his own line; then the goodbye.
About a minute if he presses at once; the rounds wait for him. Sixteen metres away for twenty seconds, or the meeting
over, and he has left: two rounds of three still count, fewer do not, and he may come back the same day and go on from
the next round. One visit a circle a day. A circle has more than one set of three rounds
(`MORE` in `tools/circles/content.py`, `"sets"` in the json): the first visit plays the first set, after it the sets take
turns by the visits he has (`FModel::SetNow`), so two meetings running are not the same. Set k's round n has the words
`r<k*3+n>`, `do<k*3+n>`, `hero<k*3+n>`.

**Something brought.** Every circle is glad of one thing of his pocket (`BRING` in `tools/circles/content.py`, `"bring"`
in the json): worms for the anglers, a card of buttons for the knitters, an apple for the painters' still life, grain
for the naturalists' feeders, potatoes for the bonfire, gingerbread for the choir's tea. If he has it when he joins, one
leaves his pocket, the hello is the thanks (`line.town.circle.<id>.thanks`; a first hello and "where have you been"
stay), and if he stays to the goodbye he is given a thing for the road (dried fish, a curd bun, a postcard, peanuts,
smoked fish, sweets). Once a day a circle; the first time writes the diary (`circles.<id>.note.brought`). Nothing tells
him what a circle wants but the circle's own lines and the town's talk.

"E" is his only while nothing else before him wants it: a door, a thing of the room in view (on the stage of the Vaults
the riser and the piano have their own), an open page, a line in the water, a guitar in his hands, the camera raised.
While it is offered, the talk with whoever of the circle he faces steps aside (`ULyudFriends::TickOffer`).

**What comes of it.**

| | |
|---|---|
| every visit | each member there knows him better (`ULyudFriends::OnCircle`: 5 points, once a day a member; friends.json `"circle"`); quest event `circle <id>`; a line of the day's diary (topic `circle`); the town may hear of it (rumour kind `circle`) |
| the first | the circle's stamp (`circles/<id>`), a note in the diary |
| the third | a regular: the circle's gift (a spoon lure, a ball of wool, a postcard, a tit cake, the songbook, candies for the throat); `circle_regular <id>` |
| the sixth | one of their own: a line that names him by the nickname they gave him; `circle_member <id>` |
| a deed beside the meeting | a fish landed with the anglers there (`fish_caught`), a photograph by the painters (`photo`), a bird new to him by the naturalists (`bird_seen`), a tune at the bonfire with the circle there (`play_tune bonfire`): a stamp of its own (`circles/<id>_...`), once a day a toast; `circle_deed <id>` |
| all eleven stamps | the collection «Кружки города» pays 120 roubles and the keepsake "a membership card for everything" |

**The month's occasion.** Once a month a circle's meeting is its occasion (docs/town_pursuits.md "The circles over the
weeks": the anglers' contest, the knitters' scarves for the kindergarten's little ones, the painters' show on the
promenade, the naturalists' outing to the shore, the long evening by the fire, the choir's concert at the Vaults on a
festival evening). `ULyudCircles` hands the life's day to the rules once a second (`FModel::SetToday`: whether it meets
today, from what hour, whether it is the occasion), and that day the rounds are the occasion's own (`r101`-`r103`,
`do101`-`do103`, `hero101`-`hero103`), the reminder says so (`circles.<id>.occ.remind`), and the goodbye adds the
event `Occasion` (toast `occ.toast`; the first time a note in the diary). **The contest**: fish landed beside the
anglers during it count; one of their own (six visits before this one) who lands more than the day's best of the
others (one to three, `FModel::BestOf`, from the date) wins it: a wobbler lure (`lure_wobbler`) and, the first
time, a stamp of its own (`circles/anglers_contest`, a note in the diary); fewer, and he is told who won; a guest
fishes out of the contest (`occ.guest`).

**Remembering.** On a meeting's day, within two hours of it, a toast reminds him of a circle that asked him (the dawn
anglers: the evening before, from eight). After two meetings missed in a row the welcome is "where have you been".

**Who is there.** Members miss a meeting now and then, and one who misses four running is replaced by a newcomer
(docs/town_pursuits.md "Absent members"): the circle he knows changes slowly over the months, and its members are
whoever `FWorld::Circles[..].People` holds today.

**Who speaks.** Whoever of the circle is there, in turn. The naturalists have a leader (`"lead": "old"`: the eldest there
says the rounds) and children's lines (`"young"`: the youngest there says them).

## The choir is on the stage now

The choir used to meet inside the hall's shell, where nobody is drawn. `tools/town/town_circles.py` gives it the place
`P-HALL-CHOIR`: ten of the twelve chairs behind the riser on the stage of the Vaults (the two by the riser stay the
hero's own seats); `town_pursuits.py` names it for `circle_choir` (pose sit). Twelve members, ten chairs: on a full
evening two stay away.

## Developer mode

Group `circles`: a teleport by each circle's place at its hour (`circle_<id>`); actions `circles.meet` (the nearest circle
meets now, he is invited, and a second meeting may be tried the same day), `circles.invite`, `circles.visit` (a meeting of
the nearest circle counted, to see the stamps, the gift, "one of us"), `circles.reset`, `circles.report`.
Console: `lyud.Circles report | meet | invite | visit | reset`.

To see one: teleport `circle_knitters`, `circles.meet`, wait for two of them to sit down, walk up, "E".

## Test

`tools/circlesim/run.sh` (a few seconds; `rules` or `data` for half; `tools/run_all_suites.sh` rows `circlesim.rules`,
`circlesim.data`): the rules for every circle, played as `ULyudCircles` plays them with a pocket standing in for the
inventory: the levels and their thresholds (nine meetings each), leaving early (at once, after one round, after two, the
meeting breaking up, a short stroll that is not leaving), coming back the same day, meetings missed, the reminders by
the quarter hour (the anglers' the evening before), the town invitations (at most two days ahead, once, never to one of
their own), the sets of rounds over a walk away and a save, things brought and given back (once a day, given back only
at a goodbye, over a save, four months of random comings and goings: nothing lost, nothing made), saving (fifteen numbers,
the nine- and twelve-number rows, odd rows, mid-meeting). Then the data: circle_guest.json against circles.json, the activities'
hours and the board's notices (`tools/paper/strings_src.py`: the days and the hour in en, ja, the days in ru), every
word the game asks for in ru/en/ja (each round of each set), the items, the bond (+5 once a day, over a save), and the
collection (eleven stamps, the contest's last, 120 roubles, once).

`tools/peoplesim/run.sh circles` (cloud: `EXTRA_CXXFLAGS="-include algorithm"`; ~5 min; the slow row `peoplesim.circles`):
the rules alone once more (56 checks: the occasions and the contest among them), then the real town over two weeks: the circles' own meetings (each gathers three or
more at once, the choir five or more, seated on its chairs of `P-HALL-CHOIR`, one to a chair; nobody at a circle's
activity on a day it does not meet; `FWorld::MeetNow` is 4 exactly in the model's window), and a hero who comes to every
meeting twenty minutes in:

| | |
|---|---|
| meetings in 14 days | 15 (one skipped on purpose) |
| with two or more members there when he came | 15 of 15 |
| joined and counted | 15 of 15 |
| members who met him at a meeting | 43 of 44 |
| after two weeks | a regular of the knitters and the guitar (twice a week), a guest of the other four |

Then the weather's places on the same town: a cold wet Friday (the knitters and the guitar at the Vaults), a stormy
Saturday (the anglers at the Vaults, the naturalists at school), a dry Friday at the fire with rain blowing up
mid-meeting (to the Vaults, and not back out). Then the month's occasions on the same town, with the festivals of
festivals.json: September 2026 (the long evening by the fire on the last Saturday, the painters' show on the last
Sunday, each with people who come to look) and November 2026 (the choir's concert on Loy Krathong with an audience, the
knitters' scarves at the playground, the anglers' contest with a crowd, the naturalists' outing, no long evening and no
show out of season, the choir 40 minutes longer the week before a festival), the hero, one of the anglers, winning
the contest with four fish, and the absent members over the game's first year.

## Adding a circle

A row in `town_pursuits.py` (`ROWS`, `CIRCLE_DEFS`), then a `dict` in `tools/circles/content.py` in the same order
(`build_circles.py` fails while the two lists differ), then both generators and `tools/city/interiors.py`.

## Not done

- No animation of his own for the rounds: the lines and the prompt carry them. The members keep their activity's pose.
- The choir sits and is silent (no sound for the singing yet); the guitar circle has no guitar in anybody's hands.
- No page of the diary lists the circles and what he is to each (`ULyudCircles::LevelOf` is there for it;
  `circles.level.<n>` are its words).
- The painters' deed counts a photograph the camera names a place for (`photo`), not any frame.
- The cold season (decided 2026-12-12, thresholds kept): the life keeps an outdoor circle home outside its activity's
  `temp` (knitters from 8 °C, painters 6 °C) unless it has a roof for the cold (`"weather"` with `"below"`, above); every
  outdoor circle now has one, so none is called off by the frost: it meets under its roof. The hero's side follows the forecast: `FModel::WeatherFits` (set by ULyudCircles::Bind to the weather's
  `GetStateAt` at the meeting's hour, once a circle and day) stops the town invitation and both reminders for a meeting
  the frost will call off (a circle with a roof for the cold is never called off by it; on the day itself the life's
  word, `FModel::SetToday`, is taken over the forecast). circlesim `rules` tests it (RulesWeather). The forecast can still miss by a degree against
  the weather of the hour; then he finds nobody, as a real forecast would allow.
- Never run in the level when written: the first look is the Mac's (see the PR).
