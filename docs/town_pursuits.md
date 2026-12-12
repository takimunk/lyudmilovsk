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
| Lines (ru, en, ja) | `tools/barks/lines/21_pursuits.txt`; company, gatherings, the birds' other feeders: `23_company.txt` |
| The game's side: crumbs for the birds, console, developer mode | `PeopleLife.cpp` (`RefreshMorsels`), `Private/People/LyudTownPursuits.cpp` |
| Test outside the engine | `tools/peoplesim/run.sh pursuits [days] [off]` (`tools/peoplesim/town_pursuits.h`), `run.sh pursuits_rules` (`pursuits_rules.h`) |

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
| `seeds` | 2 | 10 days | sunflower seeds or millet from the market or a kiosk: the pigeons on the square, an old one's bench, the swans |
| `lard` | 1 | 6 days | a piece of unsalted salo from the market or the shop, in a frost: the yards' bird feeders |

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
hold a book borrowed some days ago and partly read, nearly half of those who feed the birds have a crust (a book only to
whoever has a free hour some day while the library is open: the lifeguard on the beach from ten to seven every day was
given one and never took it back). Everybody else begins with nothing, also after the calendar is set to another day.
Every midnight it takes away what went stale.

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

## Company

A walk is often walked with somebody. The rows are tools/town/town_pursuits.py's `COMPANY_ROWS` block (its own block after
`ROWS`), the code `PeoplePursuits.cpp` from "company and gatherings".

- **Asked along.** Whoever sets out on something with `"company"` (`walk` 0.3, `stroll` 0.4, `night_walk` 0.3, the summer's
  `prom_evening_walk` 0.5, `feed_pigeons` 0.3; the sociable ask more often) asks one or two of theirs within 25 m along
  (`FWorld::FormCompany`, from `Start`): the household first (a couple, an old pair, a grown-up and a child of theirs),
  then friends (`townsfolk.json` friends). Whoever is free for an hour or more, not at a duty, a date, an errand or a
  meeting, gets up within a few seconds and comes after them (`FPerson::CompanyCall`, `Think`: `FollowCall`).
- **Fallen in with.** A passer-by with time on their hands who comes within 10 m of a walker they know may fall in beside
  them for the rest of the walk (`FWorld::Socials`, every 4 s: `JoinWalk`, "fell in with theirs"; two beside one at most).
- **Side by side.** A follower (`FPerson::WalkWith`, `WalkSide` right or left) is moved after everybody else's step
  (`FWorld::Accompany`): a step to the leader's side (0.7 m walking, 0.85 m stood), the same way and pace, a quicker step
  when fallen behind; stood beside them they look where the leader looks and turn to them for a word now and then. The
  leader dawdles while one is still coming up and walks at the slowest's pace (`CompanyKeep`), waits at a spot for them
  (`Wander`), and when the leader goes, those with them stop with them and go a few seconds after. Only out of doors on
  the ground and on their terrace (a door, a stair, a bike: each on by their own way). No way is searched per step.
- Town talk: `doing = company` (sets `company_walk`, `company_walk_elder`, `company_walk_kid`, the exchanges
  `company_talk`); `LyudBarks::WithTheirOwn` pairs those walking together.

## Gatherings

Not scheduled: whoever has time on their hands (standing about at something they chose, or on their way somewhere with
nothing near on their day) and comes within 12 m of one of theirs standing or sitting about out of doors may go over for
a word (`FWorld::Socials`, `JoinHuddle`). Theirs: the household, friends, and neighbours of one house of an age (the old
with the old, children with children: `FWorld::Kin`). Friends and the household more, the sociable more, the evening
(17 to 21:30) half as much again. The one gone up to stays for the talk (not past a duty); a walker stops on their round.
The comer stands in a ring before them (`huddle_chat`, talk pose) or, at a bench with room, sits down beside them
(`huddle_sit`); a few more who know the one in the middle may come up, four together at most, nobody new once it has gone
on twenty minutes. When the one in the middle goes, the others go within a few seconds. Not in the rain, below -6 C, at
night, at a duty, a date, the outing, a meeting, nor anybody going home beside one of theirs. So the yard's bench fills
in the evening, mothers stand together by the playground, the old by the dominoes' table, the young on the beach.
Town talk: `doing = huddle` (sets `huddle`, `huddle_yard`, `huddle_playground`, `huddle_dominoes`, `huddle_beach`,
`huddle_kid`, the exchanges `huddle_talk`).

## The birds' other feeders

Each feeding has its own food, bought first (the want, as for bread), and its own feed for the birds in the game
(`"feed"`, BirdsData/feeds.json; `RefreshMorsels` throws a pinch of it before them once a minute, as somebody else's:
no trust for the player):

| row | where, when | needs | feed (who comes) |
|---|---|---|---|
| `feed_pigeons` | the squares, 8 to 19, -8 C and up; may ask theirs along | seeds (`buy_seeds`, market, kiosk) | `feed_grain` (pigeons, rooks, sparrows) |
| `seeds_bench` | a bench, the fountain, the pond, mornings; a quarter of the old (60+), once a day | seeds | `bird_feed` (sparrows, tits, pigeons) |
| `feed_swans` | the pond, a grown-up who has a child of theirs (3 to 10) by and takes them along | seeds (grain), bought beforehand by whoever has such a child | `feed_grain` (the mute swans, gulls, pigeons) |
| `toss_scraps` | the pier, the stone shore, after a catch, once a day | catch (not used up: the head and the scraps) | `scraps_fish` (gulls, hooded crows) |
| `hang_feeder` | the yards' laundry lines in a frost (2 C and below), daylight | lard (`buy_lard`, market, shop, 3 C and below) | `feed_suet` (tits, sparrows) |

The manner `feed_birds` (the throw) goes with all but the feeder. Town talk: `feed_counter` (exchanges at the counter),
`feed_buy_seeds`, `feed_pigeons`, `feed_pigeons_kid`, `feed_seeds_bench`, `feed_swans`, `feed_swans_kid`,
`feed_toss_scraps`, `feed_buy_lard`, `feed_hang_feeder`.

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
All the time it also watches the rules of "What keeps out of whose way": nobody over a thing's most or holding it past its
days; every feeding uses its bread up; no want's errand begun within 1.5 h of a date, a plan, the outing or a circle, and
nobody on one or at the want while that is on; only the idle stop to watch; a ritual that needs a thing is kept without it
in hand (1.5 h before) at least as often as with it; a library book back within a week of being due; nobody on the way
over an hour and a half. `pursuits 14` (~5 min) is the two weeks a book needs. `run.sh pursuits_rules` (~1 min) takes
the rules one at a time: a thing's most; the same things for the same day and seed however the calendar got there (two
worlds, over midnight, set a week on and back) and two runs of the same Saturday morning alike; no bread to be had
anywhere (the wants dropped, nobody feeds without it or is left on the way, the crusts kept are fed); and the game's
side of the crumbs (PeopleLife.cpp throws them as somebody else's, BirdSim.cpp's pecking adds trust at the player's own
pile only). Rows in tools/run_all_suites.sh: `peoplesim.pursuits_rules`, `peoplesim.pursuits.off`, and (slow)
`peoplesim.pursuits`, `peoplesim.pursuits.weeks`.

`off` is not the town before the pursuits: their data changed rows the old life had (`library_return` became the due
book's return, off without the pursuits; `treat_cats` is new and without the pursuits needs no catch; the choir's stand is
a new place). The off run checks only that nothing of the pursuits happens.

A week of the same town and seed (cloud Linux, 984 people; 2026-12-12, after the test's rules were added):

| | |
|---|---|
| errands for bread made, and the birds fed after | 621 errands, 614 fed the birds within four hours |
| books out when the week begins, borrowed, returned | 276 out, 158 borrowed, 108 returned |
| flowers bought, carried to the visit | 15 bought, 13 carried |
| stops to watch | 1442 stops, 2 at one show at most, none over three minutes |
| circle meetings with half or more of the members there | 8 of 8, all 6 circles |
| feedings of the birds, the bread used up | 947, all 947 |
| a ritual needing bread, without it 1.5 h before: kept; with it: kept | 365 of 981; 100 of 419 |
| books back after being due (two weeks) | 329, 0.6 days at the median, 6.6 at most; none a week past due |
| out of each other's way (over the most, stale, errands near an appointment, idle-less onlookers, on the way over 1.5 h) | all 0 |
| a step of 2 s: with the pursuits, without | 0.46 ms; (before: 0.637 ms, 0.635 ms) |

A week of company, gatherings and the other feeders (the same town and seed; the frost: two days at -5 C):

| | |
|---|---|
| walks set out with theirs, fallen in with on the way | 216, 1154 (stroll 1064, walk 122, night walk 8, the swans 13) |
| person-minutes walked beside somebody; of the walking steps within 2 m, over 5 m | 31128; 99.9%, 0.03% |
| gatherings, comers; over again, minutes on average, the longest; most together | 4259, 5015; 4178, 11.6, 42; 4 |
| where they gathered (most) | the fair 1829, benches 790, the promenade 421, the beach 366, the squares 188, fountains 165, the yards and their benches 116, the sunrise point 113 |
| person-minutes: pigeons, an old one's seeds, the swans, the gulls | 3540, 290, 367, 164 (seeds bought 197 times, each for a want; none thrown without) |
| a child at the swans with a grown-up of theirs by | 177 of 177 minutes |
| the frost: lard bought, feeders hung (without lard) | 60, 59 (0) |
| a step of 2 s, with all of it (without: the branch it began from, the same machine) | 0.488 ms (0.494 ms) |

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
- Company and gatherings have no animation of their own: the talk pose, a turn of the head; nobody walks arm in arm.
- The feeder's lard is thrown on the ground before them as a pile; no feeder is hung on the line in the game.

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
