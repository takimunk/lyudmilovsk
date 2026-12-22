# Scenes played through, round 7: playing with others (2026-12-22)

Branch `interact-1222-s7play` from `interact-1222-r7base` (`a103f706`: rounds 1-6, PR #189, review PRs 199/200). Files: the
hero side of `Private/City/LyudCityThings.cpp` (the duel), `Private/People/LyudYardGames.cpp` (+ header,
`tools/yard/strings.json`), `Private/Winter/LyudWinterPlay.cpp` (snowballs, the rink), `Private/Kite/LyudKite.cpp`, the
Santos garden swing's act (`tools/city/content/x_p_t1h5.json`). The fair's swing boats and chain swing
(`Private/City/LyudFunfair.cpp`) were traced and left as they are. Round 4 (`activity_arcs_A_1222.md`,
`activity_arcs_B_1222.md`) already worked on the duel's teaching and pacing, the rink's arc and the kite's landing; none of
that is redone here. Nothing shared was touched: the hand only through `UHeroReachComponent` (TouchToward, override and left
holds), the view only through the seat's own eased turn or `FLyudLookEase`. Residents react only through hooks that already
exist (`ReactManner`, the yard's `SayLine` to town talk). No new keys, places, activities or assets. The one sound added is
an imported one-shot pool (`wfair_creak`). Balance is unchanged: no model or params file was touched.

Line numbers are the base's (`a103f706`).

## Audit

| # | Interactive | How often | Failing bar points (base file:line) | Rank |
|---|---|---|---|---|
| 1 | Rink: a load made on the ice, worst of all while fallen | every winter save on the rink | (7) `OnGameLoaded` (`LyudWinterPlay.cpp:342`) kept `bOnIce` and `Skater.bDown`. `TickRink` keeps a fallen skater on the ice (`:1082`), so the loaded hero stayed crouched with the move input ignored, driven by the old skate model wherever the load put him, until the get-up | 1 |
| 2 | Snowballs: a scoop interrupted (a screen, a seat, a fall, a bike, a fade) | often in a fight | (6) once started, the scoop ran to its end whatever happened (`:1821`) and threw the ball from under the inventory screen or from the saddle | 2 |
| 3 | Snowballs: a load mid-scoop or mid-throw | sometimes | (7) `ScoopT`/`ArmThrowT` survived the load (`:380`): the throw fired after it, from the loaded spot | 3 |
| 4 | Yard: a load while in hide-and-seek | sometimes | (7) the model is not saved. After a load he was still in the old game and got "You left the game" a tick later (`LyudYardGames.cpp:234`, `:897`), or went on counting from the old count | 4 |
| 5 | Duel: a move | every turn of every duel | (2) the hand stays idle while he "moves a piece" (`LyudCityThings.cpp:2955`); only the panel changes | 5 |
| 6 | Duel: sitting down to it | every duel at a table | (3) the seat's eased turn ends on a level look (-8 deg), over the board; the board sits at the bottom of the screen (`:2900`, `Sit` :962) | 6 |
| 7 | Rink: a fall | every few minutes of skating | (2) he goes down with his arms hanging; nothing reaches for the ice (`:1112`, `SnowArm` :1923 clears every hold) | 7 |
| 8 | Yard: walking off mid-game | sometimes | (5) nobody notices. 12 m past the edge a toast says he left (`:897`) | 8 |
| 9 | Yard: found while hiding | every round he hides | (3)(5) a toast only; the child who found him may be behind him (`:783`) | 9 |
| 10 | Snowballs: the fight's end | every fight | (5) the score line comes up and the children simply stop (`:2349`) | 10 |
| 11 | Kite: his kite snagged or its line snapped | sometimes | (5) the kites' field flies on unmoved (`LyudKite.cpp:1979`); only the hero's own line is shown | 11 |
| 12 | Swing (the Santos garden) | rare | (4) silent: its own line says "squeaks on every swing" (`x_p_t1h5.json` act `t1h5_swing`, `"sound"` empty) | 12 |

These were checked and are not failing:

- **Duel.** Esc and Tab leave a duel; in the result's pause they skip to the result (`TickGame` :2935). Walking off, standing
  up or a screen coming up ends it (:2912). A coin and a try that were never played are given back, also after a load
  (:2050, `OnGameSaving` :538). Keys are polled, never consumed, so a talk keeps E. The language switch rebuilds the texts.
  A win plays the bell and a loss the soft click; the `beat` rumour and the stamps follow. The regulars are not bodies in
  the town (`FRegular`, `CityThingsModel.h:781`), so they can only answer in the panel.
- **Fair's swing boats and chain swing.** Both hands grip the rails or the chains (`HoldOn` `LyudFunfair.cpp:1397`), and
  the rails follow the pump. The fare is heard, the seat creaks, the bell rings at the top. Space gets him off only while
  the ride stands. A load drops the go (`DropHeroGoForLoad`). A friend sitting near says their lines (`LyudFriendsFair`).
- **Kite.** Taking it out, the reel in the hand, the launch from the hand, the sand or a helper, the helper's barks, the
  hum, the take-off, the knock on the ground, the snag and the snap, the reel's clicks and the home catch are all there.
  The cheers for a loop or a low pass come from fliers near. Bike, ladder, water and cabin wind it in. A load puts it away.
- **Rink.** Round 4 already covers stepping on, how-to, the wobble, the record cheer, the fall help barks and the session
  line. The glide's loop fades out on leaving.
- **Snowball fight.** The children's throws come with their overarm throw and they keep an eye on him. A hit on him splats
  the screen; a hit on a child gets a clap. No throws come at him in the steam or through a fade.

## The scenes, step by step (after the fixes)

### A duel with a club regular (chess, draughts, dominoes)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| E at the table | `Use` → `Sit` on its chair → `BeginGame` | free | the seat's turn (0.5 s) **ends looking down at the board** | the chair takes his weight (`sail_bump_wood`) | the regular's hello or rematch line in the panel |
| Opponent thinking | `Clock < Wait`; panel "… is thinking" | free | his, within the seat's cone | – | – |
| The tell, 1/2/3 pressed | `PressGame`, beat | **to the board, fingers closed on a piece, 0.55 s** | his | the piece (`SoundHit`/`SoundMiss`) | – |
| Last turn | `bOver`, the pause | – | – | – | – |
| Result | `FinishGame`: prizes, stamps, the result page | free | his | win: the bell; loss or draw: the soft click | `beat` rumour on a win (town talk later) |
| Esc / Tab / stand up / walk off / a screen | `EndGame(false)`; nothing played → coin and try back | the touch ends by itself | the cone stays until he stands | – | – |
| Save / load | `SavedGamePaid` refunds a game that was paid and never begun | – | – | – | – |

### Hide-and-seek with the children (the yards)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| Near a game | the "join" prompt (prompt rule, not on a bike) | free | his | – | children at play shout their lines |
| E: joins | `HeroJoin`; toast | free | his | – | the leader: "Come on, play with us!" |
| Hiding | `Hider` | free | his | – | the seeker counts (line) |
| Found | `Found` event; toast | free | **eased round to the one who found him (0.55 s)** | the child's "found" line | – |
| He seeks: counting | the count prompt | free | his | – | – |
| He finds one | `HeroFind`; toast | points at the child (TouchToward, 0.8 s) | his | the child's line | – |
| Walks past the yard's edge | still in | free | his | – | **the seeker (else the leader): "Hey, where are you going?"** |
| 12 m on | `HeroLeave`; toast "You left the game" | – | – | – | – |
| Evening, rain, the children called home | `End`; toast "The game is over" | – | – | – | the children go home |
| A load | **out of the game quietly; the count/find line let go** | – | – | – | the game goes on without him |
| Flown as a bird | out of the game (model) | – | – | – | – |

### A snowball fight with the children

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| G on packing snow | `ScoopT` | down into the snow, cupping, packing; the ball in the fist past 45 % | crouch 0.85 | the scoop | – |
| Interrupted mid-scoop (the screen, a seat, a fall, a fade, a bike, a ladder, the water) | **the scoop ends; nothing thrown** | the hold let go | stands up | – | – |
| The throw | `ThrowFromHero` | over the shoulder and through | his | the throw, then the burst | a child hit claps and joins in |
| A child's ball hits him | `Splat` | – | the white splat fades | the burst | "Got me!" line every third hit |
| The fight ends (time, no snow) | score line 7 s; stamp at 3 hits | – | – | – | **the children still in it clap (even or better) or wave** |
| A load | fight and balls cleared; **a scoop or swing in progress dropped, the crouch undone** | free | – | – | – |

### Skating on the rink with others

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| Steps on in skates | `EnterIce`; how-to once | anim | speed widens the view | strokes, the glide's hiss | skaters circling |
| A hard turn | wobble | anim | the sway | the skid once | – |
| A fall | `Fall`, input off, crouch | **both palms out flat on the ice until he is up** | the fall's tip | crack, fall | a skater near: kind or wise word |
| Up again | `GetUp` | let go | back | – | – |
| A record glide | record line | – | – | – | a cheer |
| Off onto the bank | `LeaveIce` + the session line | – | – | the hiss fades | – |
| A load | **off the ice cleanly, no session line; fallen state cleared** | let go | the modifier zeroed | hiss stopped | – |

### Flying kites alongside the children

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| Kite in the hand | `TakeOut` | the reel held up (Carry) | his | – | – |
| A launch: toss, sand, a helper | `Wound` → `Held`/`Flying` | the reel | his | the take-off (`sail_fill`) | the helper: yes, then "Go!" |
| Flying | `Flying` | the reel turns | his | the hum, reel clicks | cheers for a loop or a low pass |
| Snag or snap | `Lose` | the reel goes away | his | the creak or the snap | **the nearest flier points up at the tree or shades their eyes after it** |
| Wound home | `Wound` | the reel | his | the catch clicks shut | – |
| Bike, ladder, water, cabin, load | wound in and put away | let go | – | – | – |

### Swings

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| The Santos garden swing: E | the act "sit": seated, the line page, 10 minutes | anim (seated) | the seat's turn | the seat, **and the swing's creak** | – |
| The fair's swing boats: E at the gate | `Board`: fare, seat | both hands on the rails, pulled with the pump | leans with the boat (a share) | the fare, the creak, the bell at the top | a friend aboard says their lines |
| Space while it stands / the go ends | `EndGo` | let go | – | the creak | – |

## What changed (one commit each)

| Commit | What |
|---|---|
| Duel: the hand sets the piece down on each move taken | A move that is taken (its beat counted) sends the right hand to the board for 0.55 s, fingers closed (`TouchToward`, reach 85 cm). There is no touch if the hand is taken or the board is out of reach. |
| Duel: the view settles onto the board as the game begins | Seated at a duel, the seat's eased turn ends pitched down at the board (-38..-8 deg). If he was already sitting, the view eases there from where it was. The seat's yaw and look cone are kept. |
| Snow: a scoop cut short is let fall, not thrown | The scoop ends when it is no longer free (any of `bFree`'s conditions, plus `IsHandTaken`). He stands up and no ball is thrown. |
| Snow: a load mid-scoop or mid-throw drops the ball | `OnGameLoaded` ends `ScoopT` and `ArmThrowT` and undoes the scoop's or the roll's crouch. |
| Rink: a load on the ice steps him off it cleanly | `OnGameLoaded` calls `LeaveIce` when he was on the ice, so friction, input, the crouch, the modifier and the hiss are restored. There is no session line. |
| Rink: the hands go out onto the ice in a fall | While he is down, both palms are flat on the ice ahead of him (override at Offer, so the diary still wins, plus a left hold). They are let go when he gets up. |
| Snow: the children close the fight with a clap or a wave | At the end, `ReactManner` 2 s for each child still in the fight. |
| Yard: a load takes him out of the children's game quietly | `OnAfterLoad` takes him out of the game (`HeroLeave`), clears the flags and lets go of the line. |
| Yard: the children call after him as he walks off mid-game | Past the catch radius, the seeker (else the leader) says `line.yard.hero_left` once. It can be said again only after he has come back inside. ru/en/ja, boy's and girl's lines through `yard_areas.py`. |
| Yard: found while hiding, the view turns to the one who found him | `FLyudLookEase` 0.55 s toward the finder within 15 m. Not while a screen is up, on a bike, or with the look input taken. |
| Kite: a kite lost is watched by the fliers near | On a snag or a snap, the nearest flier or onlooker within 15 m points (snag) or shades their eyes (snap). |
| Swing: the Santos garden swing creaks as he sets it going | `"sound": "wfair_creak"` on `t1h5_swing`; interiors.json rebuilt. |

## Suites

- `tools/citysim/run.sh`: 773 passed, 0 failed (the same as before: the duel's model is untouched).
- `tools/winterplaysim/run.sh`: 90 passed, 0 failed.
- `tools/kitesim/run.sh`: all ok.
- `tools/yardsim/run.sh`: 0 failures.
- `tools/city/silent_sounds_audit.py --strict`: 0 problems.
- `yard_areas.py --check` and `interiors.py --check`: clean.
- `check_unity_names.py`: 0 duplicated, 0 shadowed.
- `check_localization.py`: 11 problems and `check_data.py`: 1 problem. Both are the base's (missing icon pictures).

Win rates and balance are untouched: no model, params or sim file changed.

## Risks

- None of this was compiled (there is no UE here). Every call is one the same file or its neighbours already make:
  `TouchToward`, `SetOverrideHold`/`SetLeftHold`, `FLyudLookEase`, `ReactManner`, `SayLine`, `LeaveIce`, `SetReachCrouch`.
- The duel's board point is the thing's `At`. If a table's act point sits low or off-centre, the touch may be refused
  (out of reach) or land at the table's edge, and the view's pitch is clamped to -38..-8.
- The fall's palms are placed in the level look frame, 62 cm below the eyes. With the crouch and the tipping fall camera
  they may sit a little above or into the ice; this has to be seen.
- The swing's night line says he swings quietly so it does not squeak, but the act's creak plays at every hour.
- `ReactManner` is refused while a body is busy with another reaction, so a clap or a point can be missing now and then.

## Remaining weaknesses

- The club regulars have no bodies, so a duel's opponent can only answer in the panel. Onlookers in the clubs have no hook.
- Hide-and-seek is the only yard game the hero can join. While he counts, nothing covers his eyes and no count is heard.
- The fair's rides and the kite were already rich, and were only traced here.

## Must be seen in the engine

1. **Duel, the hand and the board.** A club chess table (`interiors.game_duel` in F7, or sit at a table and press E). On
   sitting, the view should ease down onto the board in about half a second, not stop level over it. Press 1, 2 or 3
   after the "thinking" line: the right hand should go to the board and come back in about half a second, fingers closed.
   A press during "thinking" should do nothing.
2. **Snow, a scoop cut short.** A snowy day in the yard: press G, and during the crouch press Tab (the inventory). No ball
   should fly; he should stand up. Do the same and get on a bike: the same.
3. **Snow, the fight's end.** Start a fight (hit a child with a ball). Let it run out: with the score line, the children
   still near should clap (if you hit them at least as often) or wave.
4. **Snow and rink, a load.** Save. Go down for a scoop and load mid-crouch: no ball after the load, standing straight.
   Fall on the rink (a hard turn at speed) and load a save made on the bank while still down: he should be able to walk at
   once, with normal friction and no crouch.
5. **Rink, a fall.** Skate fast and turn hard until he falls: both hands should come out flat onto the ice in front and
   stay there until he gets up, then go back to the arms' animation. With the diary up during the fall, the diary should
   win.
6. **Yard, called after.** Join hide-and-seek (E near a game). Walk away from the yard: at its edge a child should shout
   "Hey, where are you going?…" once. Keep walking: "You left the game". Walk back in and out again: shouted again.
7. **Yard, found.** Hide, with the seeker coming from behind you: when found, the view should turn to them over about half
   a second (not with the inventory open or on a bike).
8. **Yard, a load.** In a game, load a save made elsewhere: no "You left the game" toast, no count line left on the screen.
9. **Kite, lost.** Fly near the children's kites and snag yours in a tree (or let the line snap in a storm). The nearest
   flier within 15 m should point up (snag) or shade their eyes (snap).
10. **Swing.** The Santos front garden (P-T1H5): E on the swing. The swing boats' creak should be heard as he sits.
