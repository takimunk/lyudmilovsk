# Buying scenes played through, 2026-12-22 (round 7, branch `interact-1222-s7trade`)

Base `interact-1222-r7base` (rounds 1-6, PR #189, review PRs 199/200). Method: BRIEF.md "Round 6". Every scene was read
in code from the first key to the last. The traces below give, for each step, the state, what the hands do, where the view
is, what is heard and what the people nearby do. After the traces come the gaps between the steps and the fixes.

Files: `People/CounterService.cpp`, `People/CounterTrade.cpp`, `People/LyudHandOff.cpp` (only the change on the counter,
`ShowChange`/`TickCoins`, which only the counter service calls), `BoothOwner.cpp`, `VendingMachine.cpp`, `Food/LyudFood.cpp`,
`Food/LyudHandUse.cpp`, `Food/LyudBite.cpp`. Prices, goods and the queue model (`CounterModel.h`, countersim) are unchanged.
No keys, strings, assets or places were added.

## Audit

| # | Scene | Met | Gap between steps (bar point, file:line at base) | Rank |
|---|---|---|---|---|
| 1 | Walking off while the counter is still handing things over (between two goods, or before the first) | daily | 2/5/6: the queued `HandOvers` were staged wherever he stood; `Take` reached for a thing on the counter from metres away, the arm thrown out (`LyudFood.cpp` :466-486, no distance or bike check) | 1 |
| 2 | Vending: walking off during the 0.9 s drop | daily | 2/6: at the end of the drop `Take` ran from wherever he was (`VendingMachine.cpp` :479-505); on the bike or in the water it failed and the goods simply vanished from the tray | 2 |
| 3 | Paying at a counter with a server | daily | 2/5: the trade screen shut, the coins were heard, and his hands hung still: no hand ever gave the money (`CounterService.cpp` :325-354) | 3 |
| 4 | The change on the counter | daily | 4: heard at the payment, 1.6 s *before* the coins were put down, and silent when they landed (`CounterService.cpp` :347, `LyudHandOff.cpp` :517-567). 2/5: nobody took them; they vanished by themselves after 3.5 s (:570-583) | 4 |
| 5 | Vending: paying | daily | 2: E paid with the hand still; the coins were heard from 80 cm above the flap, not at the slot (`VendingMachine.cpp` :386-391) | 5 |
| 6 | Shops with nobody of the town serving (the club owner's window, the banya's shelf, a kiosk whose seller is not found) | often | 4: paying was silent, only the toast counted it (`CounterService.cpp` :332, the branch needs a body). 5: the goods appeared in mid-air 52 cm before his eyes for the hand to take (`LyudFood.cpp` :454-456) | 6 |
| 7 | Selling the catch / giving it to be fried (Y) | sometimes | 2: the seller's hand went out for the catch while his stayed down (`CounterTrade.cpp` :293-299) | 7 |
| 8 | A wrapped food eaten up while walking | daily | 4: it rustled out of the pocket, then the pack vanished with the last bite, nothing heard of the wrapper (`LyudFood.cpp` OnUsedUp :350-372) | 8 |
| 9 | Opening the screen, the hello, the queue | daily | passes: nod + `counter_hello` once in 300 s, the server's look every frame, `queue_next`/`queue_join` barks, "N ahead" toast, hero holds his queue spot | - |
| 10 | Interruptions on the trade screen (Esc, Tab, I, T, the menu) | daily | passes: every one goes through `CloseShop`, the lock count is undone, the shop's purchases are already in the pocket, so nothing needs a refund; the handover then runs as after T | - |
| 11 | Save/load mid-trade | sometimes | passes: the purchase and the vending goods enter the pocket when paid for; a load reopens the level, so a handover, coins or tray goods simply don't exist after it | - |
| 12 | Bike | daily | passes at the screens (T/Y/E gated by `IsOnBike/IsLeadingBike/IsHandTaken`); the gap was only the handover after the screen (#1, #2) | - |
| 13 | Food in the hand during a trade | daily | passes: hidden while the screen is up or a reach runs, back once the hold is up (`LyudHandUse.cpp` :418-443) | - |
| 14 | Haggling at the market | - | does not exist in the game (no code, no strings); not added (no new activities) | - |

## The scenes, step by step (after the fixes)

### A. A town counter (bakery, Gastronom, café, kiosk, market stall, station buffet)

| Step | State | Hands | View | Heard | People |
|---|---|---|---|---|---|
| 1. Walks up to the line | `TickHold` gives his spot to the people's life when he stands still | free / food carried | free | town | the line forms behind him, never in front; "N ahead of you" toast; a newcomer may ask who is last (`queue_join`) |
| 2. Looks at the seller: "T - trade" | `CounterTrade` line (prompt rule), or the city counter's E/talk | as before | free | - | the front changes: the server calls "next" (`queue_next`) |
| 3. T / talk "buy" | `OpenShop`: screen up, walk and look locked | food hidden | locked where he looked | `counter_hello` once in 300 s | server nods 1.5 s, then looks at his eyes every frame |
| 4. Buys (Enter/click), or cannot pay | `BuyShopGood` spends, adds to pocket | - | - | - | - |
| 5. T / Tab / I / Esc / menu | `CloseShop`, lock undone | **his hand lays the money on the counter's side spot** (touch 0.45 s) | free again | coins at that spot (his payment) | server points 1.5 s, `counter_give` bark; change toast |
| 6. +0.45 s | first handover | server's hand to the counter; then his `Take` (reach 1.55 s, pocket 1.15 s) | nudged to the thing | `diary_take`/`food_wrap` as it goes into the pocket | - |
| 7. +1.6 s | change put down (if any) | server's `ReachTo` | - | **coins clink as they land** | - |
| 8. Hand free, he still stands there | change lay 0.4 s | **closing touch on the coins, 0.55 s; they go into his fingers** | - | **a soft clink** | - |
| 9. Further goods (up to 3) | as 6, 0.45 s apart | - | - | - | - |
| Walks off anywhere from 5 on | **the goods not yet taken are skipped (already in the pocket)**; the change goes by itself | arms free | free | - | the line moves up, the next is called |

### B. Nobody of the town serving (the club owner's window, the banya)

Steps as A with no nod or bark. At 5 **his hand goes over the sill before him with the money, heard there**; the goods
**wait 0.5 s**, are **put down on the sill or shelf found under the point** (73-138 cm up) and taken from it. The owner
himself walks to the window, turns to the hero within his look limit and goes back after 2 s (`BoothOwner.cpp`, unchanged).

### C. Vending machine

| Step | State | Hands | Heard |
|---|---|---|---|
| Looks at it within 1.4 m: "E - buy X for N", 1..9 choose | prompt rule; "not enough money" names the sum and what he has | - | - |
| E | `Spend`, item in the pocket at once | **touch at the coin plate, 0.5 s** | **coins at the slot**, `vending_drop` at the flap |
| 0.9 s drop | slide, fall, bounce, roll | touch over | - |
| still at the machine | `Take` | reach, grip, pocket | - |
| **walked off / on the bike / in the water** | **OnTray: the goods stay on the tray; no new sale** | free | - |
| **back at its front** | **`Take` then** | reach | - |
| **gone 12 m** | **tray cleared** | - | - |

### D. Selling the catch (Y)

Y: `SellAll`/`Cook`, the line shows "sold for N" 2.5 s, the seller reaches toward him, **his hand goes halfway over the
counter 0.6 s**, coins between them.

### E. Eating and drinking on the go

Food from the pocket comes into the hand with a rustle (wrapped), click = small bite, hold = big, keep holding = eating on;
chewing, swallow. Q puts it away (what is left is saved after every bite). A screen, a reach, the bars or a rung hide it
until the hand is free. Eaten up, **the wrapper is heard crumpled away 0.55 s later**. Drinks from the pocket are
`ULyudInventoryUI::Use` (`LyudInventory.cpp`, not this pass's file): the reach locks walking while drinking, Tab/Esc cut
it short, an empty bottle goes into the pocket.

## Fixes (one commit each)

1. **Food: a bought thing is handed over only while the hero is still at the counter.** At 1.2 m off the waiting spot, on
   the saddle, leading the bike or with the hand taken, the handover is skipped (it is in the pocket already).
2. **Food: with nobody serving, the bought thing is put down on the sill or shelf in front of him.**
3. **Vending: what he walked away from mid-drop waits on the tray and is taken when he is back** (new `EState::OnTray`).
4. **Vending: the hand puts the coins in at the slot** (touch at the universal machine's coin plate, sound there).
5. **Counter: his hand lays the money on the counter as the trade screen shuts.**
6. **Counter: paying where nobody of the town serves is heard and handed over too.**
7. **Counter: the change clinks down on the counter and his hand takes it up.**
8. **Food: the wrapper of a wrapped thing is heard crumpled into the pocket when it is eaten up.**
9. **Counter: his hand hands the catch over when it is sold or given to be fried.**
10. **Food: with nobody serving, the first thing bought is reached for after his hand has paid** (0.5 s wait).

Perf: no new ticking. The vending machine's far idle quarter-second tick now also covers goods left on the tray. The coin
sweep check runs only while change lies on the counter (`ULyudHandOff` ticks only then), a few compares. One line trace per
fallback handover at the moment the screen shuts. No allocation per frame, no render-state work.

Sounds used: `rest_coins`, `food_wrap`, `vending_drop`, all imported one-shots (`audio/sfx/*/*.json` `"loop": false`).

## Suite results (cloud box)

| Suite | Result |
|---|---|
| `python3 tools/check_unity_names.py` | 338 files, 0 duplicated names, 0 shadowed variables |
| `python3 tools/check_localization.py` | 11 problems, the same as base (missing icon pictures; nothing touched here) |
| `python3 tools/check_data.py` | 1 problem, the same as base (37 items without an imported icon) |
| `python3 tools/check_console_names.py` | 837 names, 0 duplicated |
| `bash tools/countersim/run.sh` | all ok, counters ok (59 queues, 208 spots) |
| `bash tools/audiosim/run.sh` | all passed |
| `python3 tools/city/silent_sounds_audit.py --strict` | exit 0 |

Nothing compiled (no engine here). Every call is already used in the module: `TouchToward`, `IsTouching`, `FindReach`,
`LineTraceSingleByChannel` with `SCENE_QUERY_STAT`, `PlayEffect`, `GetControlRotation`.

## Remaining weaknesses

- The classic hall machine (no `Preset`) is a different mesh; its coin slot is assumed where the universal machine's is
  (right of the window, 1.14 m up). Check by eye at the club.
- A seller whose hour ends while the trade screen is up keeps the screen open until it is shut (as the booth owner does on
  purpose); the goods then fall back to the sill-or-before-him handover.
- Buying from a counter while others stand ahead of him in its line is allowed and nobody minds (no existing bark for it).
- Drinking from the pocket still stops the walk (the reach's lock), in `LyudInventory.cpp`.
- The touch at the counter gives way to food in the hand (an override hold): with a bun in hand the money is only heard.

## Must be seen in the engine

| # | Where | Press | What should happen |
|---|---|---|---|
| 1 | Any staffed counter (a kiosk, the bakery, a station buffet) | T, buy two things, T, then walk off as soon as the first is in the pocket | the second is not reached for; no arm thrown out across the room; it is in the pocket |
| 2 | Same | T, buy one thing with a note larger than its price, T, stand still | his hand goes to the counter's side as the screen shuts (coins heard there); the server puts the thing down, his hand takes it; the change lands with a clink, then his fingers close on it and it is gone with a soft clink |
| 3 | The club owner's window | T, buy bird feed, T | the hand goes out over the sill with the money (coins heard), half a second later the bag stands on the sill (not in the air) and the hand takes it |
| 4 | A station lobby's vending machine | look at it, E | the hand touches the coin plate right of the window (coins heard there), the goods drop, the hand takes them |
| 5 | Same | E, then walk away at once (or get on the bike) | the goods stay on the tray, no new "buy" line; walk back to its front: the hand takes them. Or walk 12 m away and come back: the tray is empty |
| 6 | The fish counter (buys_fish) | with fish in the pocket, Y | the seller's hand and his meet halfway over the counter |
| 7 | Anywhere | take chips (or chocolate) in hand, eat them up | after the last bite, as the hand comes down, a wrapper crumple |
| 8 | The classic hall machine in the club | E | check the touch lands on the machine's panel, not in its glass |
