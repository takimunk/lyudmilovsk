# The hero's hands and small bodily responses (branch `interact-1222-body`)

Branch `interact-1222-body` from `interact-1222-feelbase` (Mac `integrate-1222` + interactives rounds 3-4). The goal: the
first-person hands and the body's small answers to the world feel alive, calm and with weight. The bar is in
/home/user/wt/BRIEF.md. Two other agents work alongside: the grips and fingers (`HandReach.cpp`, `HeroReachComponent`,
`Private/Hand/`) and the camera's feel (`HeroCharacter.cpp/.h`). This branch owns `HeroAnimInstance`, `HeroShadowMesh`, the
take-out / put-away part of `LyudInventory.cpp`, and the new `HeroBodyFeel`. Residents' bodies and clips (PR 133) are not
touched. Nothing here was compiled: there is no engine in this box.

## Audit (at the start of this branch, file:line on `ffe9e751`)

| Rank | Interactive / response | How often met | Failing bar points | Status |
|---|---|---|---|---|
| 1 | Drinking from the pocket (Tab > a bottle > Use) | daily, every bottle | 3/5: the bottle pops into being in mid-air, 38 cm in front of the eyes (`LyudInventory.cpp:1721`, the reach's `CarryPos`), and the hand then reaches out to it. Nothing comes out of a pocket | fixed |
| 2 | Taking a hand item out / putting it away (feed bag, kite reel, the bird call, an offer to a person) | daily, many times | 3: the hold blends in a straight line from the hanging hand to the hold (`HandReach.cpp:607`, a lerp by SmoothStep), through the edge of the oversized overshirt on the way up and down | fixed: a short arc out and forward |
| 3 | Swapping one hand item for another (Diary or Dev panel: bag > reel) | weekly | 3: the hand slides straight across from one pose to the next in 0.3 s (`HeroReachComponent.cpp:805`, the switch blend), never down to the pocket and back | fixed: down, then up |
| 4 | Walking with a thing held out (feed bag, reel, an offer) | daily | 5: the hand floats at one height. Only the eyes' bob reaches it, smoothed (`HeroReachComponent.cpp:840`). It does not come down when walking or swing with the steps | fixed |
| 5 | Hands at rest | always | 5: the arms are the clips' alone. The shoulders do not breathe (residents' do, `People/LyudBodyAnim.cpp:672`), and a quick turn moves the hanging hands rigidly with the body (`HeroAnimInstance.cpp:218`, no lag) | fixed: the shoulders breathe, the free arms lag behind a turn on a spring |
| 6 | Breath in the cold | every winter day outdoors | 5: nothing, though the weather has the air's temperature (`Weather/LyudWeather.h:91`, `TempC`). The cigarettes' smoke pool already has a breath (`Smoking/SmokingKit.cpp:383`) | fixed: the same pool, its own breath |
| 7 | A railing beside him (promenade, pier, the club's stair) | daily | 5: the hand never touches it. The railings are known: 345 2 m runs in `Content/City/public_spaces.json` (`railing`, `railing_post`), instanced with collision by `ALyudPublicSpaces` | fixed: the near hand rests on the rail and slides along it |
| 8 | Staring into the sun | sunny days | 5: the glare squints and blinks (`Sky/LyudSunGlare.h:21`), but no hand comes up | fixed: the left hand shades the eyes |
| 9 | Out of the sea into cold air or wind | in season | 5: nothing. Swimming is a state (`Sea/LyudSwim.h:94`), and the weather has air and wind. No "wet" or "cold" state exists | fixed: a short shiver, derived from those (no new saved state) |
| 10 | Standing at a lit fire (the North's campfire, a beach bonfire) | evenings | 5: the hands hang. `ALyudCampfire::IsLit` and `ALyudBonfire` exist (the guitar uses them, `Music/LyudInstruments.cpp:985`) | fixed: both palms to the fire |
| 11 | Hands visible in first person | always | no failure. The view is the body's own eyes (`HeroCharacter.cpp:823`). Looking ahead, hanging hands are out of sight as in life; they show looking down, or as soon as they hold, touch or reach (all of the above) | left as is, on purpose |
| 12 | The shadow's copy (`HeroShadowMesh.cpp`) | always | no failure: it copies the body's final pose every frame (`HeroShadowMesh.cpp:52`), so everything here is in the shadow too, and it is hidden with the body | no change |
| 13 | Relaxed fingers at rest | always | the idle and walk clips already carry loose, slightly curled fingers. The finger data belongs to the grip agent (`Private/Hand/`) | left |

