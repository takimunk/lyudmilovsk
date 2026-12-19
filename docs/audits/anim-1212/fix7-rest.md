# fix7-rest: round 7, the restaurant guests' menu card (put down / taken by the waiter, eased up from the table) + review of round 6

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Nothing could be compiled here (no Unreal). Every edit was re-read by
hand. tools/check_unity_names.py is clean (0 duplicated, 0 shadowed).

## LOW - Private/Restaurant/LyudRestaurantGuests.cpp TickProps (order, "too late"): the menu card vanished from the guest's hands. FIXED (fix6b.md)
- What the player saw: a guest reading the menu orders; the card held up in both hands is gone in one frame and the hands
  spring down to the table from nothing.
- Cause: TickProps destroyed Pr.Card when they ordered (and on "too late").
- FIXED: ordering now sets `FProp::bCardPutDown`. TickGuests runs the take in reverse (CardHold 1 -> 0 over
  `LyudRestGuests::CardTakeSeconds` = 1.3 s): the hands lower the card to the table, it settles at its rest, the hands open,
  then `LayGuestCardDown` moves it from Pr.Card to the new `FProp::CardDown` (lying at the place) and the hands go on to rest /
  fork / sip as before. If the hands aren't posed (far, Smooth 0 snaps, or not at the table) it is laid down at once.
  ReleaseGuestHands also lays it down if the order is already in. Then the waiter takes it
  (LyudRestaurantWaiter.cpp SetDown): while he sets that guest's first dish, the card rises from its place onto the tray in
  the same eased arc as the dish, the other way. It then rides flat on the tray floor (0.3 cm, under the dishes; 24x32 cm fits
  the 40 cm tray) as the new `UPROPERTY TrayCard` and is destroyed when the tray is put away (`!bCarry`, the same frame the tray
  itself hides), or in ReleaseWaiter. While far it is hidden with the tray. "Too late" guests keep the card lying there until
  they leave (GuestLeft destroys CardDown, as it does their dish).

## LOW - LyudRestaurantGuests.cpp TickGuests: on the first posed frame the menu card jumped from the table into the hands. FIXED (fix6b.md)
- What the player saw: a guest sits; in one frame the card leaps from the table to where their clip has the hands (it
  followed HandAt, which starts at the clip's hand bones), then rises with them.
- FIXED: a new `FProp::CardHold` (0..1), advanced only while they are at the table. 0..0.35: the hands go to the side edges of
  the card where it lies (open, closing 0.18..0.3). 0.35..1: they lift it to the reading place; the card's face/up vectors turn
  from flat to the 45-degree reading tilt. The card goes with the hands only by `CardCarry` (SmoothStep 0.3..0.42), from its
  rest (location Lerp, rotation Slerp); with the hands at the edges, the held placement equals its rest, so nothing jumps
  (like the round-5 cup's Carry). New `GuestCardRest(Seat)` (const, in LyudRestaurant.h) gives the card lying flat square to
  the seat (width across them, same frame as when held). The spawn and ReleaseGuestHands now use it (they used the identity
  rotation, so the card turned ~yaw degrees when taken). ReleaseGuestHands resets CardHold to 0 (the card is back on the
  table, the next pose reaches for it there). `lyud.Anim.Smooth 0`: CardHold snaps (old behaviour, card laid down at once on
  order).
- Note: as with the waiter's dishes, the card's arc to the tray is not held by a hand of his (his hands are on the tray/dish).

## Review of `git diff 18d7c9c6 HEAD` (my files): no compile or logic errors found
- LyudRestaurant.cpp Tick: bRestWasNear / ReleaseGuestHands on bNear turning off is placed before the quiet-interval throttle and
  after bNear is computed; OK. (Edge, not fixed: with `lyud.Restaurant 0` toggled while posed, Tick returns early and nothing is
  released; dev-only.)
- ReleaseGuestHands: types and const use OK (RestTransform on const dish is used the same way in the waiter). Called every frame
  while a guest is let go; cheap (the only work besides flags is guarded by bHandsOn / a valid card).
- LeaveWaits: never reset if the seat is seen again after a wait; harmless (it only shortens a later wait). Waits cap at 2, so a
  pooled-out body (TickGuests skips it, HandW never falls) can't keep a visit forever. OK.
- New guest replacing old: lambda captures [Best, Id] and RemoveAt happen outside any Props iteration; the "old one still eating
  there" check keeps the seat Seen, so the old visit isn't dropped. GuestLeft now also destroys the old one's lying card. OK.

## Files edited
- Private/Restaurant/LyudRestaurantGuests.cpp, Private/Restaurant/LyudRestaurantWaiter.cpp, Public/Restaurant/LyudRestaurant.h
