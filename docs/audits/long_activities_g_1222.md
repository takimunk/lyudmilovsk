# Long activities played through (round 12, agent G): the instruments and the yard games

Base `interact-1222-r11` (PR #290, `f5aab040`), branch `interact-1222-r12g`. Scope: `Private/Music/` (the pianos' keyboard,
the guitar, the rhythm game, the runtime synth, the bonfire's sing-along, the listeners) and the yards' children's games
(`Private/People/YardGames.*`, `LyudYardGames.*`, docs/yard_games.md). Not touched: fishing, photo, allotment, small jobs,
rounds 10-11 areas, `LyudCityThings.cpp` (nothing here needed it).

## What earlier rounds already did here (left alone)

Read before changing anything (`git diff <base>...origin/<branch>`): only two of the five named branches touch these files.

| Branch | What it did to these pieces | Here |
|---|---|---|
| `interact-1222-s6camfire` (#187), `docs/audits/scenes_camera_music_fire_1222.md` | applause heard (`sail_prize_claps`), the piano's fallboard knock on open/close (`sail_bump_wood`), the guitar's strings brushed as it is put down, a load or new game over the keyboard puts it away with the save's view (`PutAwayNow`), the guitar's reach shape (neck + soundboard prims) | not redone; my `Open` hunks were laid out so `git merge-file` against that branch is clean (commit `d8b1caf6`) |
| `interact-1222-arcB` (#154) | `Hands->Destroy` in `Deinitialize` | not redone (no overlap) |
| `interact-1222-arcA`, `-s6fishbike`, `-play` | nothing in Music or the yard games | - |

## Audit (base line numbers)

Bar points as in BRIEF.md (1 prompt, 2 hand, 3 easing, 4 sound, 5 visible response, 6 clean exit, 7 save/load, 8 languages).

| # | Piece / beat | How often | Failing bar points (file:line on the base) | Rank | Done |
|---|---|---|---|---|---|
| 1 | Bonfire sing-along | every tune by a fire with the guitar | 5: the circle's lines were picked at random from the set (`TownBarks.cpp:658` PickLine), every 4.5 s whatever the tune (`LyudInstruments.cpp:1080`): Twinkle's third line before its first, Happy Birthday's aside mid-song; a 47 s Sakura sung in 13 s | 1 | `322cd6b8` |
| 2 | Rhythm game result | every tune played | 7/5: the stars were a toast and gone; only a count of starred plays saved (`:974`), the list never showed how well he plays a tune, nothing marked a better go | 2 | `0efafbd8` |
| 3 | Sheet music read (music stands, blackboard, library shelf) | each of 8 tunes, once | 4: the acts' `piano_chord` has no asset (silent_sounds_audit: "missing"); a tune learned in silence (`:1191-1216`) | 4 | `7ee917a1` |
| 4 | Hide-and-seek, a load or new game mid-game | rare | 7: the model's hero stayed in the old session's game (`LyudYardGames.cpp:232` handled only bushes): a hider/seeker of another timeline near the yard, or "you left the game" toasted as the loaded game began | 3 | `328c1e51` |
| 5 | Hide-and-seek round ends | every round he plays | 7/5: nothing outlived the toast: no `ULyudQuests::Notify` anywhere in the yard code, so no diary day, no rumour/circle hook, the children no closer (`:788-805`) | 1 | `8b5fd1f3` |
| 6 | The hero counting as seeker (15 s) | every round he seeks | 2: the children count with hands on their faces; he stood arms down, free to look anywhere (`:911-916`) | 5 | `6b0b72f4` |
| 7 | Football in the yards (watched, or the hero running into the ball) | every football game near | 4: kicks, saves and the ball off the field's edge in silence (`:1149-1157`) | 3 | `40351066` |
| 8 | The seeker's call as the count ends | every round of every hide-and-seek | 5/8: `line.yard.go` written in ru/en/ja and never said (no moment in the model) | 2 | `d4e5df14` |
| 9 | A hider home free | often | 5: `EEvent::Saved` fell through `default:` (`:829`): no word | 6 | `d4e5df14` |
| 10 | The hero found by a child | most rounds he hides | 5: the toast only; the finder stood pointing in silence, though they shout for each other (`:780-784`) | 6 | `a1d306b0` |
| 11 | Piano act's own `piano_chord` on sitting down | every piano | 4: silent; s6camfire's fallboard knock covers it on that branch | - | left (theirs) |
| 12 | Gamepad in the rhythm game | - | no pad key strikes or picks (the old code had none either) | - | left: new keys and hints in 3 languages |
| 13 | Rope and hopscotch | often | 4: the rope's slap, the hops are silent | - | left: no fitting imported one-shot (a wrong sound is worse) |

## Start to finish, before and after

### A tune by a bonfire on the guitar (`lyud.Instr guitar`, then Q, a sung tune)

| Step | Before | After |
|---|---|---|
| Open | guitar comes up, strings ring faintly, view eases down | same |
| Q, pick | list of titles | titles with his best stars beside them (dim; bright on the cursor) |
| Count-in 4 beats | 4-3-2-1 | same |
| Melody | strummed chords, every 4.5 s a random line of the set from a random singer | line 1 with the melody's first note, then each line at its share of the tune, in order, one voice at a time (Twinkle 9.6 s apart, Korobeiniki 3.6 s, Sakura 15.6 s) |
| Fire found mid-tune (bByFire flips) | random line | the line due at that point, not every earlier one |
| End | toast, applause (s6camfire: heard) | toast says "my best yet" when better than an earlier starred go; best saved |
| Esc mid-tune | tune stops, no lines after | same (SingNext only moves while a tune plays) |

### Learning a tune from sheet music (school music board, hall's stands, library shelf)

| Step | Before | After |
|---|---|---|
| E at the stand | act line + `piano_chord` (no asset: silence) + toast | the same words, and the tune's opening (≤ 6 notes, ≤ 3.2 s) softly on the synth's piano, 2D, "in his head" |
| Sitting at a piano right after | - | the preview's notes let go as the keyboard opens (no hanging note) |

### Hide-and-seek, the hero hiding (F7 › «Дворы: прятки у героя»)

| Step | Before | After |
|---|---|---|
| Near a game | prompt «E — попроситься в прятки» | same |
| E | toast, the leader's line | same |
| The seeker counts | "Раз, два, три…" over the seeker | same; then **new**: «Я иду искать! Кто не спрятался — я не виноват!» as the count ends |
| A child runs home free | silent | **new** «Туки-туки за себя!» |
| He is found | toast only | toast + the finder's «Туки-туки, нашёл!» |
| Round ends | toast (found / never found) | + diary day (yard_hide), `Notify("yard", hide_found / hide_won)`, a bond point with each child of the round (once a day each) |
| Walks away | left toast | same |
| Loads a save | still in the old game (or "left" toasted) | out of it quietly, no prompt, no toast |

### Hide-and-seek, the hero seeking

| Step | Before | After |
|---|---|---|
| Count 15 s | counter prompt, arms down | counter prompt; right hand up across his brow, palm to his face, view under it (eases in 0.35 s, follows the pitch) |
| Count over | toast "go" | same; the hand comes down (0.35 s) |
| E near a hider | toast, the hider's line, the hand thrown toward them | same |
| Round ends | toast | + diary day (yard_seek), `Notify("yard", seek / seek_all)`, bonds |

### Football in a yard

| Step | Before | After |
|---|---|---|
| A kick / pass / shot / keeper's save | silent | `sail_bump_plastic` at the ball, 0.12-0.5 by the knock |
| The ball off the field's edge | silent | the same knock, softer |
| A goal (ball back to the spot) | the scorer's «Гол!» | same; no knock for the ball being put back |
| He runs into the ball | it flies | it flies, heard |

## The unexpected player (what I touched)

| Piece × disruption | Result |
|---|---|
| Sing-along × Esc mid-tune | ok: no line after the tune stops |
| Sing-along × the fire found or lost mid-tune | ok: joins at the line due / stops singing; no burst of earlier lines |
| Sing-along × language switch mid-tune | ok: the line count is per tune start; every sung tune has the same lines in ru/en/ja (instrumentsim) |
| Best × load an older save | ok: forgotten before the load (OnBeforeLoad), a starred `Played` tune gets 1 star |
| Best × new game | ok: StartOver resets it |
| Sheet preview × opening a piano or the guitar straight after | ok: Open lets the preview's notes go |
| Sheet preview × pause menu | ok: the music clock and the voice stand with the world |
| Yard × load / new game mid-round (hiding, counting) | fixed `328c1e51`: out quietly; yardsim: a load half way through his count, the game goes on, a child counts |
| Yard × walking off while counting | ok: leaves (toast), the hand comes down the next frame |
| Yard counting hand × bike / ladder / swimming / holding a thing / bird | ok: no hand (IsHandTaken, HeldItem, IsBird) |
| Yard counting hand × diary (K) | ok: the diary's Book override wins; the count goes on |
| Yard counting hand × a talk started over the count | left: the hand stays up through the talk's first seconds until the count ends (talk does not take the hand) |
| Yard football sound × a game going out of the drawn three | ok: a slot's uid must match the last frame's, so no knock on a ball that changed games |
| Yard results × waiting for the next round | ok: a pending hider counts for nothing |

## Checks

| Suite | Result |
|---|---|
| `bash tools/instrumentsim/run.sh` | 576 checks, 0 failed (514 on the base; new: every sung tune's lines in ru/en/ja, in order, once each, the first at beat 0, ≥ 3 s apart, the join mid-tune) |
| `sh tools/yardsim/run.sh` (rules, hero, Monday and Saturday of the town) | 0 failures; new: what the game reads at his round's end (him a hider, 4 children of the round), a load while he counts, every count ends in one call (11 calls, 12 rounds) |
| `sh tools/daylog/run.sh` | OK (new rules: yard hide_won / hide_found / seek / seek_all land on yard_hide / yard_seek) |
| `python3 tools/daylog/build_daylog.py --check`, `python3 tools/yard/yard_areas.py --check` | up to date |
| `python3 tools/check_localization.py` | 11 problems, the same 11 as the base (missing icons) |
| `python3 tools/check_data.py` | 1 problem (37 icons), as the base |
| `python3 tools/check_unity_names.py` | 0 duplicated, 1 shadowed (LeafX, the base's) |
| `python3 tools/city/silent_sounds_audit.py --strict` | exit 0; `sail_bump_plastic` (ok, imported one-shot) from `LyudYardGames.cpp` |
| merge with `interact-1222-s6camfire` / `-arcB` (`git merge-file` on LyudInstruments.cpp/.h) | clean |

No per-frame allocation added: the song's line count is read once per tune start; the list's best stars come from a
per-index array refreshed when a best changes; the ball's memory is three arrays sized to the ball pool; the counting
hold is a stack struct. No new tick: all of it rides the existing ticks.

## Must be seen in the engine

| Where | What to do | What should happen |
|---|---|---|
| North camp at dusk, fire lit (`lyud.North.Fire -1`), people round it; `lyud.Instr guitar`, Q, Twinkle (or `lyud.Instr auto twinkle`) | play it through | The first sung line appears over somebody by the fire with the first note; the next lines in order, about a third of the tune apart; no line after Esc |
| Any piano (F7 › instruments › `instruments.hall_piano`), play Korobeiniki twice, the second time better | Q after each | The list shows the stars dim beside the title; the better go toasts «… — лучше, чем раньше: 3 из 3 ★» |
| Save, load, Q | - | The bests are still there; a new game has none |
| School music room's blackboard (`school_music_board`) or the hall's music stand | E | The opening of the new tune plays softly (piano), the toast and the line as before; sit at a piano at once: no hanging note |
| A yard with hide-and-seek (F7 › Actions › «Дворы: прятки у героя», `yard.start_hide`) | join, hide | When the child finishes counting: «Я иду искать!…» over them; a child running home: «Туки-туки за себя!»; found: the finder's «Туки-туки, нашёл!» |
| same, the hero seeks («Дворы: герой водит в прятках», `yard.hero_seek`) | watch the count | His right hand comes up across the brow, palm to the face, the view under it, not clipping the camera; it eases down as the count ends. **Check the pose** (26/3/3 cm in the look frame; tune Pos if the arm strains or the palm fills the view) |
| End a round, then K › the day | at night | The diary's day has a hide-and-seek line; the children's bonds grew (`lyud.Friends.Report`: each child of the round has a circle point today) |
| A yard with football near («Дворы: футбол у героя», `yard.start_football`) | stand by the field, run into the ball | A plastic knock at every kick, save and edge bounce, louder for shots; none when the ball goes back after a goal. Check the level against the children's shouts |
| Load a save while hiding or counting near the yard | - | No toast, no prompt, no hand up, the game goes on without him |

## Remaining weaknesses

- No gamepad in the rhythm game (no pad key strikes or picks a tune; the hints name keys only).
- Rope and hopscotch make no sound (no fitting imported one-shot; the rope's slap and the hops want their own).
- The yard's deeds have no rumour kind yet (`tools/rumours/rumours.py` would need a "yard" rule and lines in 3 languages).
- The counting hand stays up if a talk starts over the count (the count goes on; it comes down when the count ends).
- `piano_chord` is still silent on the piano acts themselves (s6camfire's fallboard knock covers the opening on that branch); if
  a real `piano_chord` is imported later, the sheet acts will play it under the preview's notes.
