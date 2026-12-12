# The town's pursuits

What the townsfolk set out to do by themselves, over more than one step and with things in their hands. It sits on top
of the life (docs/people.md, docs/town_life.md): the needs, the days, the plans and the manners stay as they are; this
adds *why* somebody goes to the baker's before the pond, *what* they carry home from the library, *who* they meet every
Saturday on the pier, and who stops to look.

| What | Where |
|---|---|
| The model (plain C++, part of `LyudPeople::FWorld`) | `Private/People/PeoplePursuits.cpp`, the hooks in `PeopleSim.cpp` (`Score`, `Think`, `Leave`, `Move`) |
| Data add-on (idempotent, `--check`, `--summary`; `town_life.py` runs it after `town_days.py`) | `tools/town/town_pursuits.py` |
| Things, the rows, the patched keys | `Content/PeopleData/activities.json` (`"things"`, `"pursuit_keys"`, rows from `buy_bread` to `circle_choir`; the fair's `wfair_sweet` to `wfair_friends` before the sailing school's rows) |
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
| `sweet` | 1 | 1 day | from the weekend fair's tents while it is open (`wfair_sweet`, the fair's own `wfair_buy`): eaten on a promenade bench (`eat_sweet`) |

An activity's keys:

- `"gives": "book"` or `{"thing", "n", "chance", "likes"}`: doing it (a minute or more) gives the thing;
- `"needs": "bread"`: only whoever has one does it;
- `"uses": "bread"`: one is used up by doing it;
- `"with": {"book": 0.3}`: liked that much more with the thing in hand, and the minutes spent count as its use;
- `"get": 1`: the activity's point is the thing (nobody with their fill of it does it);
- `"for_want": 1`: never done for itself, only as a step to something that needs the thing;
- `"due": 1`: only once the thing it uses is due (`FWorld::ThingDue`).
- `"family": 1`, `"kids_with": 1`, `"friends": 1`, `"treat": 1`: together, see "At the fair" below;
- `"gives_at": [place ids]`: the thing comes only at those places, and a `for_want` row goes only there (`FActivity::GivesHere`).

Rows another add-on writes (and writes back whole) get their keys from the block `"pursuit_keys"` before `"activities"`
(`PURSUIT_KEYS` in town_pursuits.py: `{"activity": {"draws", "kids_with", "treat", "gives_at"}}`, read by `LoadActivities`).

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

## Onlookers

`FWorld::Onlookers` (every three seconds, over those out walking only): whoever passes within nine metres of somebody
doing something with `"draws"` out of doors, with time on their hands, may stop for 18 to 90 seconds turned to them
in the look pose, then goes on (`FPerson::WatchFor`, the event `Watch`). The curious more (the same people every day),
children twice as much and for longer, the old a little more; four at one show at most; not in the rain, not when
late, not whoever is bound for the same place. What draws: chess on a bench (0.6), the painters (0.6), the guitar at the
bonfire (0.5), birds being fed, a kite, a sketcher (0.5), anglers, a castle on the beach, a fish for the cats (0.3).

## At the fair

The weekend fair on the promenade (docs/weekend_fair.md, tools/town/weekend_fair.py: Saturday 10-22, Sunday 10-21) is
where the town comes together at the weekend. Rows of town_pursuits.py, by the street's conditions (`"when"`):

| row | when | what |
|---|---|---|
| `wfair_sweet` | `wfair_open` | the errand for a sweet at the candy apples', the candy floss or the lollipops-and-nuts tent (`gives_at`): only on the way to eating it (`for_want`) |
| `eat_sweet` | `wfair_out` | a sweet eaten on a promenade bench, talking; needs one, uses it up |
| `wfair_family_day` | `wfair_open`, 11-16:30 | a household's afternoon on the lane with the children (`family`) |
| `wfair_family_eve` | `wfair_eve` | the same under the garlands from dusk |
| `wfair_friends` | `wfair_open` | standing by the snack spots with friends (`friends`) |

- **Sweets only while it is open.** A tent gives nothing once its condition is off (`ThingsOnLeave` asks `ConditionOk`):
  whoever is in the line at closing goes empty-handed. A sweet keeps a day; `eat_sweet` is weighed as a want like the birds'
  bread (the tent first, then a bench). The fair's own `wfair_buy` gives one too, but only at those three tents (`SWEET_TENTS`):
  tea and doughnuts or a balloon is not a sweet to sit down with.
- **The household's afternoon and evening** (`"family"`): a grown-up of a home with a child under 14 about (awake, within
  60 m) may set out for it, and those of theirs near look up (`FWorld::TogetherCall`: Recheck, like the outing's start);
  nobody under 18 sets out for it, they join a grown-up of theirs who is at it or on the way (+1.5). They walk the lane
  together (Wander's household lead, as on the weekend outing). When the last grown-up of theirs gets up, the children do
  too, and go home along with them if that is where they go (`TogetherLeave`, `HomeWith`).
- **Children with a grown-up of their home** (`"kids_with"`, put on the fair's rides, games and tents by `pursuit_keys`,
  and on `wfair_sweet`): nobody under 14 starts one without a grown-up of their home within 40 m (`FWorld::GrownUpBy`),
  and a child's sweet is not given if theirs has walked off meanwhile. `"treat"` (`wfair_buy`, `wfair_sweet`): a grown-up's
  sweet comes with one for each child of theirs within 40 m.
- **Friends** (`"friends"`): liked +1 with a friend of theirs at it or on the way, and whoever sets out for it calls their
  friends within 300 m who are at something free (they look up and may come).
- **Onlookers by the rides**: the chain swing (0.5), the boats, the carousel, tin cans and the wheel of luck (0.4), the
  Ferris wheel (0.3) draw passers-by (`pursuit_keys`).

The children's sweets and rides are the household's: a child under 14 at the fair on their own (the fair's `wfair_stroll`
is 3+) walks and watches but neither buys nor rides.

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

`tools/peoplesim/run.sh pursuits [days] [off]` runs the town from a Monday (7 days; the weekend fair's conditions switched
as StreetLifeModel.h does), prints a few people's stories and checks: bread bought before the birds are fed and never fed
without, books borrowed, read and returned only when due, flowers bought by guests, the anglers' catch, the circles'
meetings attended, onlookers few and brief, a step's cost; and at the fair: sweets bought only while it is open and eaten
after on a bench, never without one; children's sweets, rides and games only with a grown-up of their home by;
households with children there together (children with a grown-up of theirs at it nine minutes in ten at least);
friends met there; onlookers by the rides.

A week of the same town and seed (cloud Linux, 984 people):

| | |
|---|---|
| errands for bread made, and the birds fed after | 606 errands, 594 fed the birds within four hours |
| books out when the week begins, borrowed, returned | 286 out, 147 borrowed, 108 returned |
| flowers bought, carried to the visit | 14 bought, 12 carried |
| stops to watch | 1626 stops (291 by the fair's rides and games), 2 at one show at most, none over three minutes |
| circle meetings with half or more of the members there | 8 of 8, all 6 circles |
| sweets at the fair (only open, only at the three sweet tents), eaten on a bench | 488 got (18 errands for one, 6 treats), 359 eaten, none elsewhere |
| children at the fair: sweets, rides, games, tents' lines | 10 sweets, 21 starts, none without a grown-up of their home by |
| households' afternoons and evenings at the fair | 1775 person-minutes, 8 households with children, children 698 of 699 minutes with theirs |
| friends met at the fair | 124 times, 90 joining a friend there |
| a step of 2 s: with the pursuits, without (the two run side by side) | 0.892 ms, 0.915 ms |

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
- A sweet has no prop: `manners.json` has the ice cream cone, nothing like a toffee apple on a stick, candy floss or a
  gingerbread (owed: a prop in `blender/humans/props.py`, then a row `"has": "sweet"` in `MANNERS_FIRST`).
- A child's ride is the child's alone: the grown-up who brought them walks the lane meanwhile, not by the fence.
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
