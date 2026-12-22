# Counters with real service

Backlog part 2, item 27. Buying at a counter is a small scene with a person behind the counter, and the town's counters
have lines that residents wait in.

## The scene at the counter (ULyudCounterService)

`Public/People/CounterService.h`, `Private/People/CounterService.cpp`, a world subsystem.

- **The shop opens** (`ULyudInventoryUI::IsShopOpen` goes true, from a city shop, a counter trade or a market stall). The
  nearest drawn person on a staff duty within 3.5 m of the hero is the one serving him. They nod (`ReactManner nod`) and
  then keep looking at him (`ANpcBody::LookAtPoint`, every 0.5 s) while he chooses.
- **Hello.** `ULyudCityThings::Greet` already says `counter_hello` when he steps up and tells the service
  (`NoteGreeted`). A shop opened any other way gets the hello from the service. The same person does not say hello again
  within 5 minutes. The `counter_hello` sets in `tools/barks/lines/09_counters.txt` choose a line in this order of weight:
  - a close friend's (`bond = close`, weight 8) and a friend's line with his nickname (`bond = friend close`, 6);
  - `bond = friendly` (4);
  - `met = known`, for a resident who has greeted him on many days (3), and `met = seen` (2);
  - the server's trade, in its own words (`job = baker`, `seller cashier`, `fishmonger`, `barista bartender`, `cook butcher`,
    `bookseller librarian`, `vendor renter`: 2, the baker's dawn 3);
  - the server's own day (`today = birthday | payday | cold | sleepy`, `need = tired`: 2-3);
  - lines for the hour: morning 4–9, noon 12–15, evening 18–4, late 21–4, the low sun (2 each); Monday morning, the weekend;
  - the sky: rain, cold or snow, fog, wind (2 each), and the fishmonger's when the boats stay in (3);
  - lines for festival days (2);
  - the plain lines.
  `counter_give` has the same layers (trade, sky, hour, weekday, `met = known`, `bond = friendly | friend | close`), and
  `queue_next` / `queue_join` have the baker's and the fishmonger's call, the evening, an elder, a child and the rain
  (pass 1222: docs/audits/residents_talk_1222_people.md).
- **The handover.** When the shop shuts, `ULyudFoodSubsystem` hands over what he bought. Each item is now put on the
  counter: halfway between him and the server, at most 55 cm from his feet, about a metre up, with items side by side
  (`ULyudCounterService::HandoverPoint`; the height is the counter's traced top, the item stands on it by its bottom).
  A town body serving him puts a free hand out to the spot first (`ANpcBody::ReachTo`, palm down); the item appears under
  it 0.45 s later. His hand then reaches for it (`UHeroReachComponent::Take`). If nobody served him, the old point in
  front of his eyes is used. A city act that gives an item (a ticket, a book) has the staff member on shift put a hand
  out toward him, palm up (`ANpcBody::ReachToward`); so does the conductor punching a ticket and a friend taking a gift.
- **Hand to hand** (`ULyudHandOff`, `Public/People/LyudHandOff.h`; only the look, the bag and the quests change at once as
  before):
  - a city act that gives a thing and the conductor's punched ticket: the thing (its world look,
    `ULyudInventoryUI::SpawnHeld`) appears in the giver's free hand (`ANpcBody::ReachHandBone`, fingers closed on it:
    `GripReach`), the hand goes out to him and his hand takes it (`UHeroReachComponent::Take`); it leaves their palm as his
    fingers close;
  - a friend's gift and a quest's `bring <item>@<Npc>`: his right hand holds it out (an `Offer` hold), their hand comes for
    it, it passes over in 0.3 s and is gone from their hand 1.5 s later;
  - a thing with no world look, or a giver not drawn or over 2.6 m off, is not shown; one hand-off runs at a time.
- **Money.** A toast counts it: «Итого 7 руб. С 10 руб. — сдача 3 руб.» or «Итого 5 руб., без сдачи.».
  - The note is the smallest one of the time that covers the total and fits his purse: 1, 3, 5, 10, 25, 50 or 100.
  - If one note is exactly the price, or none fits, he counts the money out and gets no change.
  - The rules are in `Private/People/CounterModel.h` and are checked by `tools/countersim/run.sh`.
- **After paying.** The server points at the counter and says `counter_give`. A friend says it with his nickname.
  With change due, the server's hand puts the coins (up to 3, `SM_CorvidItem_Coin`) on the counter beside his things for
  3.5 s (`ULyudHandOff::ShowChange`).

## The lines (the people's life)

- `tools/town/counters.py` is a post-pass on `Content/PeopleData/town_places.json`. It is idempotent, `--check` tests it,
  and `town_life.py` runs it at its end.
  - Every kiosk, shop and cafe visit slot that is within 2.5 m of a staff slot becomes the front of a line, q0.
  - The line's spots go back from the counter 0.85 m apart: 4 spots at kiosks and shops, 3 at cafes and the market.
  - Each spot carries `"queue"` and `"q"`. There are 39 lines with 134 spots.
- **The market (P-MARKET) fix.** Its sellers used to stand at random points of the hall, and its shoppers stood by the
  door, so `LyudBarks::AtCounter` (4 m) never paired them. Now each seller stands at a stall's seller spot
  (`shell_market.json` stallN) and the shoppers line up at that stall's counter spot (counterN).
  - The butcher gets the meat stalls (3 and 15).
  - The fishmongers get the fish stalls (6 and 11).
  - The other sellers take the remaining stalls in order.
- **Engine-free rules** (`Private/People/PeopleSim.cpp`):
  - A line fills from the front: a spot is open only when every spot before it is taken (`QueueOpenFor`). The hero's
    spot counts as the front for newcomers: wherever he stands, even at the back of an empty line, nobody new takes a
    spot in front of him, and the line fills from just behind him.
  - `FWorld::StepQueues` does the rest:
    - the front is served for 60–90 s and then leaves;
    - the people behind step up as soon as the spot ahead frees, even while they are still walking to their own spot;
    - while waiting, nobody's activity ends, for up to 10 minutes.
- **The hero holds a spot.** The service tells `FWorld::SetHeroAt` four times a second where he stands, when he is on foot,
  not on a bike, and slower than 1.5 m/s. A spot under him counts as taken: residents line up behind him and never step
  in front.
  - If he joins behind others, a toast says how many are ahead.
  - Near him (15 m), the server calls «Следующий!» (`queue_next`) when the front changes, and a newcomer at the back
    asks «Кто последний?» (`queue_join`). Both are rate-limited.

## Checks

- `tools/peoplesim/run.sh town`:
  - lines form and move;
  - few person-minutes are spent behind an empty spot (under 30);
  - market shoppers stand at a stall with its seller (1328 person-minutes a day, it was 0);
  - the hero's spot at a kiosk is never taken;
  - the hero at the back of an empty line keeps his place: nobody steps in front of him, newcomers join behind;
  - a crowd sent to his line stands behind him.
- `tools/countersim/run.sh`: the note and the change, the place in a line, and `counters.py --check`.
- The words: `Content/Localization/counters/` (`ui.counter.*`, dev keys) and the barks
  (`tools/barks/build_barks.py`, events `counter_give`, `queue_next` and `queue_join`).

## Developer mode

- Console: `lyud.Counter status` logs the lines within 50 m. `lyud.Counter crowd [n]` sends n residents (3 by default) to
  the nearest line within 40 m.
- F7 → Actions → «Прилавки и очереди»: crowd, status.
- Teleports `city.w1_u07` (a bakery) and `city.p_market`. For a shot of a queue: teleport there, step up to the counter,
  run `lyud.Counter crowd 3`, and wait half a minute.
