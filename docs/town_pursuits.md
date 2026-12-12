# The town's pursuits

What the townsfolk set out to do by themselves, over more than one step and with things in their hands. It sits on top
of the life (docs/people.md, docs/town_life.md): the needs, the days, the plans and the manners stay as they are; this
adds *why* somebody goes to the baker's before the pond, *what* they carry home from the library, *who* they meet every
Saturday on the pier, and who stops to look.

| What | Where |
|---|---|
| The model (plain C++, part of `LyudPeople::FWorld`) | `Private/People/PeoplePursuits.cpp`, the hooks in `PeopleSim.cpp` (`Score`, `Think`, `Leave`, `Move`) |
| Data add-on (idempotent, `--check`, `--summary`; `town_life.py` runs it after `town_days.py`) | `tools/town/town_pursuits.py` |
| Things, the rows, the patched keys | `Content/PeopleData/activities.json` (`"things"`, rows from `buy_bread` to `circle_choir`) |
| The circles and their members | `Content/PeopleData/circles.json` |
| Things in the hands | `Content/PeopleData/manners.json` (rows `"from": "town_pursuits"`, the condition `"has"`) |
| Lines (ru, en, ja) | `tools/barks/lines/21_pursuits.txt` |
| The game's side: crumbs for the birds, console, developer mode | `PeopleLife.cpp` (`RefreshMorsels`), `Private/People/LyudTownPursuits.cpp` |
| Test outside the engine | `tools/peoplesim/run.sh pursuits [days] [off]` (`tools/peoplesim/town_pursuits.h`) |

## Things

A person carries a few kinds of things (`FWorld::Things`, eight kinds at most; `FPerson::Things` is a count a kind).
They are declared in `activities.json`:

| thing | most | keeps | what it is for |
|---|---|---|---|
| `bread` | 2 | 2 days | the birds: `feed_birds` needs one and uses one up |
| `book` | 1 | due back in 7 to 21 days, or after 600 minutes of reading | a library book: read on a bench and at home, changed at the library |
| `flowers` | 1 | 1 day | a birthday's guest buys them in the morning and carries them to the visit |
| `catch` | 1 | 1 day | a fish from the shore or the pier: fried at home, or given to the yard cats |
| `sweet` | 1 | 1 day | kept for the weekend fair's stalls (nothing gives it yet) |

An activity's keys:

- `"gives": "book"` or `{"thing", "n", "chance", "likes"}`: doing it (a minute or more) gives the thing;
- `"needs": "bread"`: only whoever has one does it;
- `"uses": "bread"`: one is used up by doing it;
- `"with": {"book": 0.3}`: liked that much more with the thing in hand, and the minutes spent count as its use;
- `"get": 1`: the activity's point is the thing (nobody with their fill of it does it);
- `"for_want": 1`: never done for itself, only as a step to something that needs the thing;
- `"due": 1`: only once the thing it uses is due (`FWorld::ThingDue`).

**Wants.** When somebody thinks what to do next, an activity that needs a thing they have not got is still weighed
(`Score`'s `OutLack`). If it comes out best (0.3 off for the detour), they go for the thing first by the best errand
that gives it (`"get"`), and keep the want in mind for four hours (`FPerson::IntentAct`, +0.7). So nobody feeds the
ducks from an empty hand: `buy_bread` at a shop or the market, then the bench by the pond. The reason shows in the
debug line (`for feed_birds`). With no errand open (the shops shut) the want is dropped and they do the next best thing.

**The library.** `library_borrow` (the library's regulars, about half of the studious) gives a book; with it, `read_bench`
and `read_home` are liked more and count as reading; `library_return` (once a day, liked more on their own weekday) is
open only when the book is due, takes it back and, three times in four, gives the next one. Each book has a number of
its own (`FPerson::ThingTag`) for the game to name a title by.

**Nothing is saved.** When the world begins (a new game, a load, the calendar set to another day) `FWorld::RollThings`
gives everybody what they would have by then, from the day and who they are: seven in ten of the library's regulars
hold a book borrowed some days ago and partly read, nearly half of those who feed the birds have a crust. Every
midnight it takes away what went stale.

## Circles

A circle is a handful of people who meet every week at the same place for the same thing. A meeting works as a date
does (`FWorld::MeetNow` gives 4): from half an hour before its hour the members are drawn to its activity (`"circle": 1`:
never chosen otherwise) at its place, and stand or sit by whoever is there already.

| circle | when | where | who |
|---|---|---|---|
| `anglers` | Saturday 6:30 | the pier's head | 7 early risers of 30 and over (rods; they catch) |
| `knitters` | Tuesday and Friday 11:00 | the pond's benches | 6 women of 55 and over (knitting) |
| `painters` | Sunday 10:30 | the pier's head | 5, the town's artists first (brushes) |
| `naturalists` | Saturday 11:00 | the park | 6 children of 8 to 14 and a researcher who leads them (binoculars) |
| `guitar` | Friday and Saturday 20:00 | the beach bonfire | 7 of 15 to 28, students and musicians first |
| `choir` | Thursday 19:00 | the stage of the hall «Своды» (`P-HALL-CHOIR`, tools/town/town_circles.py) | 12 grown-ups, musicians and teachers first (the Surf choir of the club boards' notice) |

`tools/town/town_pursuits.py` chooses the members from `townsfolk.json` (nobody with a duty or asleep at that hour,
nobody on a stay, one circle each; whoever was a member stays one while they still fit) and writes `circles.json`.
To add a circle: a row in `ROWS` with `"circle": 1`, a line in `CIRCLE_DEFS`, lines in `21_pursuits.txt`, and a notice
for the boards in `tools/paper/strings_src.py` (the anglers, the knitters, the painters and the guitar hang on the club
boards ten days a month in their season, the naturalists on the school's; the choir's notice was there already).

## The circles over the weeks

A circle's week is not always the same (`FWorld::CirclesNow`, every step and cheap; `CIRCLE_LIFE` and `CIRCLE_LIFE_ROWS`
in the marked block of `town_pursuits.py`, written into circles.json and activities.json). Each day it is worked out
whether a circle meets, at what, where and from what hour, and its members are told (`FPerson::CircleAct`, `CirclePlace`,
`CircleHour`; `CircleDays` holds today's bit only, or none).

**The weather** (`"weather"` in circles.json: the first place whose rain in mm/h, wind in m/s or cold fits; the
weather model's own `Rain`, `Wind`, `TempC` that people already choose by):

| circle | when | instead |
|---|---|---|
| anglers | a storm: wind 13 m/s, rain 4 mm/h, or below -8 C | mend their tackle in the hall of the Vaults (`circle_anglers_tackle`, `P-HALL-DANCE`, its seats by the wall) |
| knitters | rain (0.25 mm/h) or below 8 C | knit in the hall of the Vaults (`circle_knit_in`) |
| painters | rain, a gale (14 m/s) or below 6 C | a still life in the hall of the Vaults (`circle_paint_in`) |
| naturalists | heavy rain (1 mm/h), a gale (15 m/s) or frost | indoors at school (`circle_naturalists_in`, `P-SCHOOL`: not drawn) |
| guitar | any rain (0.1 mm/h), a gale or below 2 C (the fire keeps them warm down to 2 C) | on the stage of the Vaults, on the choir's chairs (`circle_guitar_in`) |

The weather may send a meeting under a roof and back out again until three quarters of an hour before it, when its
members set out; from then on it is fixed, except that rain or a gale blowing up mid-meeting still sends it indoors
(the members get up and go), and it never goes back out the same day. ULyudCircles finds its people wherever they are
(`P.CirclePlace`): the hero can join them at the Vaults as at the pier. Lines: `pursuit_*_tackle`, `_in` in
`21_pursuits.txt`.

**The month's occasion** (`"occasion"` in circles.json): once a month a circle's meeting is something more, on the
circle's last meeting day of the month (`FWorld::CircleOccasionDay`; the date from `DayIndex`, `FWorld::DateOfDay`).
The members go to the occasion's place at its hour and stay longer (`FPerson::CircleLonger`); whoever passes may be
drawn to look (the crowd rows `circle_crowd_*`: their `"when"` condition is on only around the occasion's hours).

| circle | occasion | when, where | who comes to look |
|---|---|---|---|
| anglers | the contest (`circle_anglers_contest`) | the last Saturday, on the pier; 1.5 h longer | the passers-by on the pier (`circle_crowd_contest`) |
| knitters | scarves for the little ones (`circle_knit_scarves`) | the last Tuesday or Friday at two, at the playground; September to April; in rain or below -15 C they knit in the hall instead | children of 3 to 9 (`circle_crowd_scarves`) |
| painters | the show on the evening promenade (`circle_paint_show`) | the last Sunday, April to October; 1.5 h longer | whoever walks there (`circle_crowd_show`) |
| naturalists | an outing to the stony shore (`circle_naturalists_trip`) | the last Saturday; 1 h longer | - |
| guitar | the long evening by the fire (`circle_guitar_long`) | the last Saturday, May to September; 100 min longer | the young (`circle_crowd_bonfire`) |
| choir | the concert at the Vaults (`circle_choir_concert`) | at six on the month's last festival evening if it falls in the month's last ten days (festivals.json via `LyudFest::FCalendar`, `CircleFestivals.h`; `UPeopleLifeSubsystem` hands the days to `FWorld::SetFestivalDays` once a day), else on its last Thursday | an audience on the hall's seats and dance floor (`circle_crowd_concert`, `_stand`) |

The weather still rules an occasion's day: a stormy last Saturday sends the anglers to mend tackle, not to the contest.
The week before a festival the choir rehearses 40 minutes longer (`"festival_more"`). The club board says the month's
occasions from the 20th (one notice a month, `circle_occ_*` in `tools/paper/strings_src.py`), the school's wall
newspaper the naturalists' outing. Lines: `pursuit_anglers_contest`, `crowd_contest`, `knit_scarves`, `crowd_scarves`,
`paint_show`, `crowd_show`, `naturalists_trip`, `guitar_long`, `crowd_bonfire`, `choir_concert`, `crowd_concert`.

## Absent members

Who comes to a circle is worked out from the date alone (`FWorld::CircleRoster`, once a day a circle; nothing in the save).
From Monday 19 October 2026 (`FWorld::CircleEpoch`, the eve of the game's first day; before it everybody comes, so the
tests' weeks of 2001 are as they were) a member now and then misses a meeting (one in fourteen), and now and then is away
for a spell of ten days to four and a half weeks (in one six-week stretch in twenty-five): `FWorld::CircleAway`, from the
circle's id, the person's key and the day. A member away today is told there is no meeting (`CircleDays` 0) and lives
their day.

- **Asked after.** At a meeting where one of them has missed two running or more (today's among them), the others
  there have `today = circle_missing` for the barks and may name the one away (`{9}`: the given name,
  `townchat.fn.<name>.nom`; `ULyudTownTalkSubsystem::Show`): `pursuit_circle_missing` in `21_pursuits.txt`.
- **Dropping out.** Four missed in a row (`CircleDropAfter`) and the place goes to the first of the circle's reserves
  (`"reserves"` in circles.json: three of the town in no circle who fit it, written by `town_pursuits.py`'s marked
  block, `circle_reserves`); the one who left goes to the end of that line and may come back one day. The circle never
  grows or shrinks. The newcomer is told the circle's day like the rest (`P.Circle`, `CircleAct`, ...; the hero's side
  finds them as members at once), and for four weeks has `today = circle_newcomer`, the others `circle_new`
  (`pursuit_circle_new`, `pursuit_circle_newcomer`).

The tests (`run.sh circles`): over the game's first year 68 meetings have one of them missed two running or more, 13
of 44 drop out and are replaced, nobody keeps a place after four missed, nobody is in two circles; then in the town, a
choir member stays home while the rest meet and ask after them, and a newcomer comes to the knitters.

## Onlookers

`FWorld::Onlookers` (every three seconds, over those out walking only): whoever passes within nine metres of somebody
doing something with `"draws"` out of doors, with time on their hands, may stop for 18 to 90 seconds turned to them
in the look pose, then goes on (`FPerson::WatchFor`, the event `Watch`). The curious more (the same people every day),
children twice as much and for longer, the old a little more; four at one show at most; not in the rain, not when
late, not whoever is bound for the same place. What draws: chess on a bench (0.6), the painters (0.6), the guitar at the
bonfire (0.5), birds being fed, a kite, a sketcher (0.5), anglers, a castle on the beach, a fish for the cats (0.3).

## In the game

- Somebody feeding the birds near the player (the manner `feed_birds` with bread in the life) throws a pinch of crumbs
  on the ground before them once a minute (`UBirdLifeSubsystem::AddFeedPile`, a fifth of the hero's handful): the birds
  round about that like it come down.
- Flowers are in the hand of whoever has them (manners.json `"has": "flowers"`), not conjured on the way to a visit.
- The life's events `Got`, `Used` (Other: the thing's index) and `Watch` (Other: whom) go out through
  `UPeopleLifeSubsystem::OnPersonEvent`; an onlooker says a line now and then (`on = watch`).
- Console: `lyud.People.Things [key [thing [n]]]`. Developer mode, group `pursuits`: a report, the nearest resident
  feeds the birds, the nearest goes for bread first, the nearest circle meets now.

## Test

`tools/peoplesim/run.sh pursuits [days] [off]` runs the town from a Monday (7 days), prints a few people's stories and
checks: bread bought before the birds are fed and never fed without, books borrowed, read and returned only when due,
flowers bought by guests, the anglers' catch, the circles' meetings attended, onlookers few and brief, a step's cost.

A week of the same town and seed (cloud Linux, 984 people):

| | |
|---|---|
| errands for bread made, and the birds fed after | 634 errands, 625 fed the birds within four hours |
| books out when the week begins, borrowed, returned | 286 out, 156 borrowed, 113 returned |
| flowers bought, carried to the visit | 13 bought, 11 carried |
| stops to watch | 1529 stops, 2 at one show at most, none over three minutes |
| circle meetings with half or more of the members there | 8 of 8, all 6 circles |
| a step of 2 s: with the pursuits, without | 0.637 ms, 0.635 ms |

## The book's title

Every library book a resident holds is one of the library's own classics (`"titles"` in circles.json: 342 works of
tools/books/catalog.json whose title is short in all three languages; `FWorld::ThingTitle` picks by the book's tag, so the
same person holds the same book until it goes back). A bark set may ask `has = book` (any thing: `has = bread`) and its
lines may hold `{8}`, the title in the player's language (`book.title.<work>`): "Читаю «Грозовой перевал». Не спрашивай,
чем кончится." Sets `pursuit_read_title`, `pursuit_return_title`, `pursuit_carry_title` in 21_pursuits.txt.
`lyud.People.Things <key>` prints the title's key.

## Not done

- The choir is silent (it sits on the stage's chairs now, docs/circles.md); the guitar at the bonfire has no guitar in anybody's hands.
- The hero's side of the circles (the invitation, the meeting's rounds, the stamps) is docs/circles.md.
- `sweet` waits for the weekend fair's stalls.
- A catch has no prop: it is carried unseen.
- The story's people (Academgorodok) have no pursuits: townsfolk only begin with things, though anybody may buy bread.

## What keeps out of whose way

Found by the older suites once the pursuits were on (2026-12-11), and now rules of the model:

- **Fixed things first.** A want's errand is not begun within an hour and a half of a date, a plan, the household's outing
  or a circle's meeting (`FWorld::AppointmentNear`); an onlooker does not stop on the way to any of these, nor to their ritual.
- **A ritual is thought of beforehand.** Whoever feeds the birds at their own hour every day and has no bread is off to the
  baker's up to an hour and a half before it (Think, "their ritual needs a thing"), so the ritual is kept on time
  (mannersim: 260 of 890 at their ritual at its hour; 224 on main without the pursuits).
- **The household's outing takes its bread from home** (`RollThings`, on the outing's day).
- **Only people with time on their hands stop to watch**: not on the way to a line, an errand, a once-a-day thing, a gathering
  or anything that is on only for a while (the kvass barrel, the yard's dominoes).
- **Only a thing an errand can get is a want.** Fish for the cats comes from the rod: lacking it sends nobody anywhere.
- **A library book draws to a bench, not to the sofa.** `read_home` counts the reading but gives no pull: with one the
  evening's yard life (dominoes) thinned out.
- `tools/barksim` does not count the pursuits' sets nobody fits on its one Wednesday (the circles' weekdays; no likes there),
  but checks that what they are said at exists.
- **A resident's crumbs tame nobody for the player.** The pile is thrown as somebody else's (`AddFeedPile(..., bSomebodyElses)`,
  `FPile::bOther`): the birds come down to it, but pecking it adds nothing to their trust in the player (the bird feed
  balance; tools/birdsim "somebody else's crumbs").
