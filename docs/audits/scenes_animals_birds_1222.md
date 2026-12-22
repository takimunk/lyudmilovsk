# Scenes played through, round 7: the cats and dogs, the birds (2026-12-22)

Branch `interact-1222-s7animals` from `interact-1222-r7base` (`a103f706`). Only the hero's side and the moment of contact
was touched: `Private/Animals/AnimalFriends.cpp`, `Private/Animals/AnimalNameTags.cpp`, `Private/BirdTame.cpp`,
`Private/BirdFeedItem.cpp`, `Private/Birds/BirdFeeder.cpp`, `Private/UI/LyudBirdGuide.cpp` and their headers, plus one
call in `Private/Birds/CorvidLife.cpp::ThrowFeed` that hands the throw to the hero's side. No animal or bird behaviour, AI,
flight, trust or tame rate changed; nothing in `BirdSim`/`AnimalSim`/`AnimalFriendSim`/`BirdLife` was edited.

The hand is driven only through `UHeroReachComponent` (holds, overrides, `Touch`) and `FLyudHeldProp` (the townsfolk's
`SM_Prop_binoculars` and `SM_Prop_book`, both imported). Residents speak only through the town talk's existing `watch`
moment (`ULyudTownTalkSubsystem::SayEvent`, sets `pursuit_watch` / `pursuit_watch_kid`), like `dog_walk` already did. No
new keys, places, activities, strings or assets. Every sound named is an imported one-shot pool: `food_wrap`,
`food_bite_soft` (`Content/Audio/Food`), `diary_take`, `diary_open`, `diary_close` (`Content/Audio/Diary`),
`pencil_scratch` (`Content/Audio/City`). Nothing is played as a loop.

Line numbers in the audit are the base's (`a103f706`).

## Audit

| # | Interactive | How often | Failing bar points (base file:line) | Rank |
|---|---|---|---|---|
| 1 | Binoculars (RMB) | every bird watch | (2) no hands, no binoculars: the view narrowed with the hands hanging (`LyudGameScreen.cpp:742-771`, only the FOV and the mask); (4) silent; the species noted in the book (`BirdTame.cpp:1325`) said a line and nothing was heard | 1 |
| 2 | Feeding a feeder (E with the bag in the hand) | every fill | (2) `TouchToward` says no while a hold is on (`HeroReachComponent.cpp:941`) and the bag is always a hold when feed is in the hand: the seeds went in with the hand still at the hip (`BirdFeeder.cpp:621`) | 2 |
| 3 | Throwing feed (G) | often | (2)(4)(5) no arm, no sound, nothing leaves the hand: a pile appears 3.5 m off (`CorvidLife.cpp:487-530`) | 3 |
| 4 | The bird guide (B) | often | (2) the page opens with the hands hanging (`LyudBirdGuide.cpp:445-466`); (4) silent open and shut (:469-488) | 4 |
| 5 | The treat taken off the palm | every treat | (4) the treat vanishes from the hand in silence (`AnimalFriends.cpp:1165-1180`); nobody near notices | 5 |
| 6 | "Come along" / "home" to the friend dog; calling a named animal by name | every walk, every call | (2)(5) E does nothing visible: only the dog's bark back (`AnimalFriends.cpp:1096-1103`, `AnimalNameTags.cpp:327`) | 6 |
| 7 | The hand held out to be sniffed, then C (stood up) | sometimes | (6) the hand stays reaching for a point at a crouch's height, 26 cm over the ground, for the rest of its 18 s (`AnimalFriends.cpp:869-880`, the Offer height at :935) | 7 |
| 8 | A cat or dog seen from the saddle, the ladder or in the water | sometimes | (1) "F — give it the …" stays up over the bars and does nothing (`PickActions` :607-614; only E was cleared at :1083) | 8 |
| 9 | The eyes turned to the palm a bird comes to (wild and called) | every landing | (3) a constant 35 deg/s pan that starts and stops at full rate (`BirdTame.cpp:871-886`, :1228-1239) | 9 |
| 10 | A bird on the palm | every landing | (5) residents near say nothing (`HandleEat` :552-577) | 10 |
| 11 | Taking a feeder back (E, empty hand) | rare | (3) the feeder is gone in the frame of the press, before the hand has moved toward it (`BirdFeeder.cpp:614`) | 11 |

Not failing (checked): the friends' prompt line follows the prompt rule (`UpdatePrompt` :629-690: rebuilt on a change, taken
back only when the slot is free, rewritten after a language switch only while it is ours); E acts only when
`PromptAllows(this)`; doors, the bike and talk keep E (`Tick` :1083-1090); Esc, Tab and the game menu end the hand
(`bInUI` :1059); the bars, the rungs and the water end it (`IsHandTaken` :869); a reach or another override ends it; the
treat lowers on the hand bone when not eaten (:829); the naming box closes on Enter/Esc and gives the input back. The feed
bag's carry and offer holds, the palm's spill, the handful on the hand bone, the 45 s call timeout, the cabin, the bars and
the diary all end the palm or the call cleanly (`UpdateHand` :756-764, `UpdateCall` :1202). The feeder's prompt follows
the rule (:595-610). The guide page closes on B, Esc, Tab, the pad's B and View, the diary and the menu (:498-513). A load
reopens the level (`LyudSave.h`, "Loading reopens the saved level"), so every one of these world subsystems starts clean;
the feed and the treat leave the pocket only when eaten, so a save mid-scene loses nothing.

## The scenes, step by step (after the fixes)

### A cat or a dog: the hand, the stroke

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| Walk up, look at it | `PickTarget`, "C — crouch to it" within 3 m | free | his | its own sounds (the soundscape's animal events) | – |
| C | crouched; "E — hold out a hand" (or "ask the owner" for a leashed dog) | free | lower (the crouch) | – | the owner of a leashed dog answers aloud (`ULyudPets`) |
| E | `StartHand(Offer)`: the animal is told where the palm is | the back of the fingers held out low, toward it (0.45 s blend) | his | – | – |
| It comes and sniffs | `ToHand` → `AtHand`, quest `animal_sniffed` | held | his | its meow / whine | – |
| C again (stood up) | **the offer ends** | **the hand comes back** | up | – | – |
| E (it knows him) | `StartHand(Stroke)` | on its head, sliding back and forth; to the belly when it rolls (eased over the roll) | his | the purr / tail (animals' side) | – |
| A cat has had enough | `Enough`: "That's enough for her" | the hand comes back | his | – | – |
| Walk off / Tab / Esc / a door / a reach / the bars | the hand ends | back to the animation | – | – | – |

### A treat (F)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| F with fish or meat in the pocket | `StartHand(Food)`; the treat made hidden at the eyes | the open palm out low | his | – | – |
| The hand there (0.97) | the treat shown on the palm | holding it | his | the paper's rustle (`food_wrap` 0.5) | – |
| It comes, sniffs, eats | `Ate`: one leaves the pocket, quest `animal_fed` | the treat goes from the palm | his | **a soft bite at the hand (`food_bite_soft` 0.35)** | **somebody within 9 m: "Neatly done…", "Wow! Can I watch?" (`watch`, then 150 s quiet)** |
| It won't eat it | `HandRefuse`: "She won't eat that" | the treat goes down on the hand bone, put away at 0.4 | his | – | – |
| On the bars, the rungs, in the water | **no F line** (it lied: F did nothing) | – | – | – | – |

### The friend dog: "come along", "home"; a named animal called

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| E "come along" (standing) | `Hail` + `StartWalk`, quest `animal_walk` | **beckons low before him, palm up, fingers curling (0.7 s `Touch`)** | his | her glad bark (soundscape) | `dog_walk` remarks as they go (existing) |
| E "home" | `EndWalk(true)`: "Sent her home" | **the palm turned out, fingers up: off you go (0.6 s)** | his | – | – |
| E at a named animal's label | `Hail` | **the same beckon** | his | her bark back | – |
| A thing in the hand, the bars | `Touch` says no: no gesture, the call still made | – | – | – | – |

### The bird on the palm (bag, F, crouch, a bird comes)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| Feed taken in the hand (Tab) | carry hold | the bag at the right hip | his | – | – |
| F | `bWantOffer`; once out: the handful made on the palm | the open palm out (0.8 s) | his | the bag's rustle as the seeds come out (`food_wrap` 0.4) | – |
| A bird notices, turns, watches, calls | "A … has noticed you" … the meters under the item | held still | his | the bird's own (birds' side) | `hero_sneaks` while creeping past people (existing) |
| It approaches | `bApproaching`, noted seen in the book | held | **eased in (0→35 deg/s over 0.4 s) and out over the last degrees, to the palm; the mouse wins** | – | – |
| It lands and pecks | `Eating` 2.4 s; the heap goes down | held | the view narrows to 0.55 (eased) | the pecks (birds' side) | **somebody within 9 m says a word (`watch`)** |
| A sharp turn / a jerk | `HandleFlee`: the meal off, nothing eaten | held | – | its alarm (birds' side) | – |
| Eaten | one handful from the pocket; `NoteTamed`; the view goes into the bird | the seeds gone | into the bird (flight thread) | – | the tamed rumour (existing) |
| Back in the hero | stands up, empty palm, zoom back | free | his (eased zoom) | – | – |
| Interruptions | F again, Tab, a drink, the bars, the cabin, the diary, the guide, the binoculars: the palm comes in and the handful goes (it falls if the palm turned over); back out after a book (bWantOffer stays) | | | | |

### Calling a friend bird (diary K, "Call")

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| The link | the diary shut first (`CloseThen`), `Summon`: "… is coming" | the empty palm out | his | – | – |
| Under 15 m | the bird flying in | held | **eased to the palm, never past 35 deg/s** | its wings, its call | – |
| On the palm | `Eating` (called): "… is on your hand" | held | narrows to 0.55 | – | **a word from somebody near (`watch`)** |
| 2.4 s | into the bird (no feed used) | – | the bird's | – | – |
| F / 45 s / a drink / the bars / the cabin / the guide | `CancelSummon` with its line | back | his, zoom back | – | – |

### Feeding the feeder; taking it back

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| At the feeder, feed in the hand | "E — pour a handful (n in it)" (prompt rule) | the bag at the hip | his | – | – |
| E | `Fill`: one handful in | **the bag tipped over the tray for 0.85 s (from the shoulder as far as the arm goes, the bag's top down), then back to the hip**; with the palm out, **the open palm turns over the tray and its seeds fall off it** | his | the bag's rustle (`food_wrap` 0.7) | `feeder_fill` (quests, the diary's day, the rumours: existing) |
| E with an empty hand | **the hand reaches the tray (`TouchToward`), and the feeder goes into the pocket 0.3 s later** | to the tray | his | the wood knock (`sail_bump_wood` 0.4) | – |

### Throwing feed (G)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| G with feed in the hand | one handful from the pocket; the corvids' pile and the birds' pile 3.5 m ahead (unchanged) | **the bag swung back by the hip (0.16 s) and out forward (to 0.32 s), back to the hip by 0.6 s** | his | **the bag's rustle (`food_wrap` 0.45)** | – |
| The let-go | | **a heap of seeds leaves the palm on a throw's arc and spreads, gone as it lands (≈1 s)** | his | – | the birds round about look up (`AddPlayerThreat`, unchanged) |
| G with the palm out, a bird on it, or a friend called | the palm stays as it is (offering untouched) | – | – | the rustle | – |
| Interrupted (a reach, the bars, another override) | the swing ends at once, the hold goes back | – | – | – | – |

### The binoculars (RMB)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| RMB held | `Binoculars` 0→1 over 0.29 s (unchanged) | **both hands bring `SM_Prop_binoculars` up from before the chest to the eyes, a hand round each barrel; the prop hidden from 0.85 on, where the round mask is** | the FOV narrows to 1/5, the mask fades in | **the strap and case handled (`diary_take` 0.3)** | – |
| Held on a bird 1.5 s | `NoteSeen`: "… noted in the bird book" | held up | – | **the pencil's scratch (`pencil_scratch` 0.3)** | – |
| RMB let go | 1→0 | the binoculars come down the same way and the hands go back | widens | – | – |
| With the palm out, a bird on it, a call, a throw, a bun in the hand, a stroke | **raised without the hands** (as before) | as they were | narrows | the handling sound | – |
| The bag carried | the bag put away for the raise, back at the hip after | | | | |

### The bird guide (B)

| Step | State | Hands | View | Heard | Nearby |
|---|---|---|---|---|---|
| B | the page fades in, walking and looking stop | **the guide (`SM_Prop_book`) comes up from the hip in both hands, under the page; seated: off the thighs** | still | **the cover opening (`diary_open` 0.7)** | – |
| Arrows, the pad, the triggers | the list, the map's zoom | held | – | – | – |
| B / Esc / Tab / the pad's B or View / the diary / the menu | shut | **the book goes back down (0.4 s), the hands go back** | free again | **the cover shutting (`diary_close` 0.7)** | – |

## Fixes (one commit each, in order)

1. `Pets: no hand or treat line while the hands are on the bars, the rungs or in the water` — audit 8.
2. `Pets: the hand held out to be sniffed comes back when he stands up` — audit 7.
3. `Pets: the hand beckons on a call by name and on "come along", and sends the dog off home` — audit 6
   (`UAnimalFriendSubsystem::Beckon`, a `Touch` in the look's yaw frame; `AnimalNameTags::Call` uses it).
4. `Pets: a treat taken off the palm is heard, and somebody near says a word` — audit 5.
5. `Birds: a handful into the feeder tips the bag (or the open palm) over its tray` — audit 2 (`UBirdFeederSubsystem::TickPour`,
   an `Offer` override with the bag's shape; `UBirdTameSubsystem` keeps the bag shown under the feeder's override).
6. `Birds: G swings the arm and the seeds fly to where the feed lands, with the bag's rustle` — audit 3
   (`UBirdTameSubsystem::OnFeedThrown` / `UpdateThrow`, `ASeedHandful::Toss`; `CorvidLife::ThrowFeed` calls it once).
7. `Birds: the binoculars come up to the eyes in both hands (the townsfolk's prop), with a soft handling sound` — audit 1
   (`UBirdTameSubsystem::UpdateGlassHands`, `FLyudHeldProp` at `Grip`).
8. `Birds: a species noted through the binoculars is written down with the pencil's scratch` — audit 1.
9. `Birds: the bird guide is held open in both hands under its page, its cover heard opening and shutting` — audit 4.
10. `Birds: the eyes turn to the palm a bird comes to with an ease in and out (never faster than before)` — audit 9.
11. `Birds: a bird coming onto the palm draws a word from somebody near (the town talk's onlooker moment)` — audit 10.
12. `Birds: a feeder taken back goes into the pocket once the hand is on it, not before the hand has moved` — audit 11.

## Balance (bird feeding must not get easier)

- No trust, alarm, tame or feed rate, threshold or radius was touched; nothing the birds read changed. The eased turn to the
  palm only ever turns slower than the old 35 deg/s; the birds mind a view turning faster than 60 deg/s
  (`BirdSim.cpp:1993`) or 100 (`:1940`), so the sim sees the same zero.
- G with the palm out keeps the palm as it was (no swing): the offer the birds see is not paused or moved.
- A pour into the feeder while the palm is out pauses the offer for ~1.5 s (the player's own choice of E at a feeder): it can
  only make the palm harder, never easier.
- `tools/birdsim/run.sh` before and after: the same counts (see "Suites").

## Suites

- `bash tools/birdsim/run.sh`: identical event counts and final state before and after (`Call 25125 Flee 4104 Song 92
  Supplant 53 ChaseStart 102`, the same per-species lines), exit 0.
- `bash tools/animalsim/run.sh`: all checks pass but the two that load `animal_world.bin`, which is a Git LFS pointer in
  this checkout (`GIT_LFS_SKIP_SMUDGE=1`: "bad header"); it compiles only `AnimalSim`/`AnimalFriendSim`/`AnimalPetsSim`,
  none of which this branch touches. No other `tools/*/run.sh` compiles a file changed here.
- `python3 tools/check_unity_names.py`: 0 duplicated names, 0 shadowed variables.
- `python3 tools/check_localization.py`: 11 problems, all icon pictures of other items, the same as the base (no string
  was added or changed).
- `python3 tools/check_data.py`: 1 problem (the 37 item icons), the same as the base.

## Risks and what is left

- The poses are written from the props' geometry (`blender/humans/props.py`) and the hand's frames, not seen: the bag's tip
  over the tray (palm normal (0, 0.5, 0.87) in the look's frame), the throw's swing and the binocular grip want a look in
  the engine. The binoculars' and the guide's prop are loaded in the background the first time (`ULyudPrefetch`): the very
  first raise may show only the hands.
- The binoculars' hands live in `UBirdTameSubsystem` (it already reads the binoculars for the bird book): with
  `lyud.Tame 0` the binoculars rise without the hands, as before.
- `cat_purr` is a looping asset that the soundscape's animal events play one-shot (`LyudSoundscape.cpp:1633`); that is the
  animals' and the soundscape's thread (the audit `silent_sounds_1222.md` already moved the act stand-in off it).
- No whistle exists among the imported sounds: calling a bird stays silent on the hero's side (the bird's own wings and
  call are heard).
- The view still goes into the tamed bird in one cut (`UBirdFlightSubsystem::BecomeBird`, the flight thread).

## Must be seen in the engine

1. **Binoculars**: wear binoculars (dev give, or buy at the booth), hold RMB outdoors. The two hands should bring the dark
   binoculars up from before the chest to the eyes as the view narrows, a hand round each barrel, no barrel through the
   lens; a soft leather sound on the raise. Let go: they come down. Hold on a bird 1.5 s: the line "… noted" with a pencil
   scratch. With the feed bag at the hip: the bag goes away for the raise and is back after. With the palm out: no hands.
2. **Feeder, bag in hand**: `lyud.Feeder.Place` (or the diary's "Put up"), `Tame.Give 5`, stand at the feeder, E. The hand
   with the bag should reach toward the tray and tip the bag's top down over it for under a second, the rustle heard, then
   back to the hip. With F (palm out) first, then E: the open palm turns over the tray and the seeds fall off it.
3. **Feeder taken back**: unequip the feed (Tab), E at the feeder: the hand reaches the tray, then the feeder goes.
4. **G**: feed in the hand, G on open ground. The arm swings the bag back and out, the rustle, a small heap of seeds flies
   on an arc to ~3.5 m ahead and spreads; the birds come down to the pile as before. With the palm out (F): the palm stays
   still, the seeds fly from his left.
5. **Bird guide**: `lyud.BirdGuide.Open`, then B: the book comes up in both hands under the page with the cover's sound;
   Esc/B/Tab: the page goes, the book goes down, the cover shuts. Also seated on a bench.
6. **A bird on the palm**: crouch with the palm out near sparrows or tits with a resident within ~9 m. As one approaches, the
   view should start turning toward the palm gently and settle without a stop at full speed; when it lands, the resident
   says "Neatly done…" or a kid "Wow! Can I watch?". Call a friend bird from the diary (K, "Call"): the same.
7. **Cat / dog**: `lyud.Pets.Do crouch`, E at a cat (hand held out), then C: the hand comes back. `pets.treats`, F at a cat
   with someone near: the treat on the palm, a soft bite as she takes it, and a word from the resident. Befriend Maru
   (`pets.maru`), stand, E "come along": the hand beckons low; E "home": the palm turned out. On a bike near a cat: no
   "F — give it …" line.
