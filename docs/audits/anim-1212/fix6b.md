# fix6b: round 6 fixes (restaurant guests' hands, city talk speaker, kite head bone) and restaurant guests audit

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Nothing could be compiled here (no Unreal). Every edit was re-read by
hand. tools/check_unity_names.py is clean (0 duplicated, 0 shadowed).

## MED - Private/Restaurant/LyudRestaurant.cpp:2100 (Tick) + LyudRestaurantGuests.cpp:314 (new ReleaseGuestHands): a teleport out leaves a guest's arm posed. FIXED (rev-rest.md)
- What the player sees: the player teleports from inside 25 m to beyond 80 m. A guest's arms stay posed on the card or the
  fork, or a cup stays tipped at the lips, until the camera comes back.
- Cause: TickGuests runs only while bNear (80 m). Its let-go (body pose off, card and fork put down, cup back at rest) ran
  only inside TickGuests, so the jump skipped it.
- FIXED: the let-go block moved out of TickGuests into `ALyudRestaurant::ReleaseGuestHands(FProp&)` (declared in
  LyudRestaurant.h). It resets the cup to its rest if a sip is under way, clears the bike-rider pose if bHandsOn, puts the
  card flat at the place and the fork beside the plate (with Seats.IsValidIndex guarded), and zeroes HandW/HandWVel/bHandsSet.
  TickGuests calls it where it used to let go, so its behaviour is unchanged. Tick keeps the previous bNear (`bRestWasNear`)
  and, on the frame bNear turns false, calls it for every prop. When the player comes back, the hands ease in from the clip
  (bHandsSet false).

## LOW - Private/Restaurant/LyudRestaurantGuests.cpp:262 (TickProps leaving): getting up, the arms snapped to the clip mid-ease. FIXED
- What the player sees: a guest gets up, and their arms start to ease off the fork or the card (about 1 s). Then, at the next
  2 s TickProps, the arms snap to the walk clip in one frame.
- Cause: GuestLeft calls SetBikeRider(empty) right away, whatever HandW is. TickProps runs every 2 s, so about half of all
  leavings fell inside the ease.
- FIXED: if the seat isn't seen but the hands are still posed (bHandsOn and HandW > 0.01), the removal waits one more round.
  It waits at most 2 rounds (new `FProp::LeaveWaits`), so it can't get stuck if the hands never come down (for example, the
  body pooled out). TickGuests finishes the ease and puts the fork and card down, then GuestLeft clears the visit.

## LOW - Private/Restaurant/LyudRestaurantGuests.cpp:172 (TickProps, a seat taken again): a new guest carried on as the old one. FIXED
- What the player sees: someone sits down in a chair less than 2 s after the last guest left it (or within the leaving
  wait above). The new guest takes over the old guest's half-eaten dish, card and bite timing. They also keep the old
  person's id, so their order, their sip timer and their eating activity checks look at the wrong person. Their hands
  then never pose (bAtTable reads the old person, who has left).
- Cause: props were matched by seat only.
- FIXED: if the seat's prop belongs to another person, that person leaves first (GuestLeft and remove), and the newcomer
  gets a fresh prop. If the old person is still eating within 90 cm of that seat (two people so close that both are
  nearest the same chair), the first one keeps the chair and the newcomer is skipped as before. This stops the dish and
  card being made and destroyed every 2 s.

## LOW - Public/City/LyudCityThings.h:717, Private/City/LyudCityThings.cpp: the talk speaker was a namespace global. FIXED (rev-hall.md)
- Moved `LyudCityThingsImpl::GCityTalkSpeaker` into the member `TWeakObjectPtr<ANpcBody> TalkSpeakerBody` next to TalkThing
  (with a forward declaration of ANpcBody in the header). The name TalkSpeaker was taken by a function. BeginTalk,
  ShowTalkAnswer, TickTalk and EndTalk now use it, and all four are non-const members. Two PIE worlds no longer share it.

## LOW - Private/Kite/LyudKite.cpp:428 (KiteFlyerArms): the head bone was looked up by name twice per flyer per frame. FIXED (rev-play.md)
- The head bone's index is now cached per skeletal mesh asset in a function-local ring of 8 entries
  (weak mesh pointer to index). The chest uses GetBoneTransform(Index), the same thing TownTalk and HeroCharacter use. Added
  `#include "Engine/SkeletalMesh.h"`. A missing head bone still lets go of the pose, as before.

## Audit of LyudRestaurant.cpp / LyudRestaurantGuests.cpp (guests arriving and leaving, seating), for the callers.md defect classes
- Seating: the restaurant doesn't seat guests. They sit by their own life activity (eat_out / eat_restaurant), and the
  waiter (LyudRestaurantWaiter.cpp, not mine) only carries dishes. This code never calls Drive/Transit/pose, so there is
  no wrong pose enum, no spawn-frame SitDown, and no Work pose. Facing comes from the seat via the life.
- Variety: bite timing is per person (BiteT offset by Id % 7, period jitter 0.85..1.21), and so are the sip timers (golden
  ratio per person and per sip). A table doesn't lift forks in sync. OK.
- LOW, NOT FIXED (owner of LyudRestaurantGuests.cpp, i.e. me; left for time and taste): LyudRestaurantGuests.cpp ~289 and
  ~258. When the guest orders (or "too late"), the menu card is destroyed while held up in both hands, and the hands spring
  down to the table from nothing. Suggested: put it down flat at the table edge (as in ReleaseGuestHands) and destroy it
  with the visit, or let the waiter take it.
- LOW, NOT FIXED: on the first posed frame, the menu card jumps from the table straight into the hands' clip position
  (the card follows HandAt, which starts at the clip's hand bones). It's a 1-frame jump of a small prop, but it could ease
  from the table over the first 0.2 s.
- Not a defect: TickProps runs only while bNear. Visits that end while far are cleared on return. Nothing is posed while
  far (ReleaseGuestHands above), so nothing shows frozen.

## Files edited
- Private/Restaurant/LyudRestaurant.cpp, Private/Restaurant/LyudRestaurantGuests.cpp, Public/Restaurant/LyudRestaurant.h
- Private/City/LyudCityThings.cpp, Public/City/LyudCityThings.h
- Private/Kite/LyudKite.cpp
