# rev-rest: round-5 review of restaurant + garden (git diff 47f5758f HEAD)

Files reviewed: Private/Restaurant/LyudRestaurantGuests.cpp, LyudRestaurantKitchen.cpp, LyudRestaurantWaiter.cpp,
Public/Restaurant/LyudRestaurant.h, Private/Garden/LyudGarden.cpp, Public/Garden/LyudGarden.h.

## Compile check (checked by hand, nothing needed fixing)
- FProp: a plain nested struct, not a USTRUCT, so the new fields (HandAt[2]/HandVel[2] with brace initialisers, HandW, SipIn/SipT/Sips)
  need no UPROPERTY and are legal. Copying it in TArray<FProp> is fine.
- ALyudRestDish::LeaveSaucerOnTable: declared public in the header and defined in Guests.cpp. It uses the private Under/SaucerLeft,
  which a member function may. AStaticMeshActor and StaticMeshComponent are included. EndPlay destroys SaucerLeft.
- LyudMotion::Smooth() and LyudMotion::Damp<T>(Cur, Target, Vel&, SmoothTime, Dt): used correctly for float and FVector.
  `lyud.Anim.Smooth 0` takes the else branches (set at once, velocities zeroed).
- ANpcBody::LookAtPoint(const FVector&, float), Drive(...8 args), SetManner(uint8,uint8,float,float,bool,UStaticMesh*,UStaticMesh*)
  and GetBodyScale all match PeopleLife.h. USkinnedMeshComponent::GetBoneIndex/GetBoneLocation(FName) and
  FVector::GetSafeNormal(Tol, ResultIfZero) exist (UE5).
- EManner::Dig/Weed/Water and EProp::Spade/WateringCan exist in PeopleManners.h. LyudMath::Hash32 comes from LyudMath.h.
  Kitchen: `World` is TickKitchen's local, and PlayerController.h and Pawn.h are included.
- -Wshadow: no new local has the name of an ALyudRestaurant/ULyudGarden member (I grepped each name). tools/check_unity_names.py
  reports 0 duplicated and 0 shadowed names.

## Defects
1. MED, LyudRestaurantGuests.cpp TickProps (Known->Body changes). What a player sees: when the life drew a seated guest with
   another pooled body, the old body kept the card/fork arm IK and walked around town as somebody else with its arms reaching
   out. Cause: only the new body's flags were reset. ANpcBody::ResetForNewPerson does not clear SetBikeRider, and PeopleLife.cpp
   never calls it. FIXED: the old body gets SetBikeRider(FBikeRiderPose()) if it was posed.
   For the People owner (not my file): ResetForNewPerson (PeopleLife.cpp:3541) should also clear the anim instance's bike-rider
   pose, so every caller that poses arms is covered.
2. MED, Guests TickGuests sip and food arrival. What a player sees: food set down while a guest is mid-sip spawned the fork at the
   dish's own transform. The bite block is skipped during a sip, so for the rest of the sip the fork lay unheld in the middle of the
   plate, then jumped into the hand. FIXED: the fork is only spawned when no sip is running (`!Fork && Pr.SipT < 0`).
3. LOW-MED, Guests sip, taking and setting down the cup. What a player sees: the cup jumped a few cm into the hand at St 0.26 and
   back onto the saucer at 0.82. Cause: the cup was snapped to the sprung hand (HandAt, 0.12 s lag) and the hand's target had only
   0.02*3.6 s to settle after Lift ended at 0.80. FIXED: a Carry weight blends the cup between its rest and the hand
   (0.24..0.30 in, 0.78..0.84 out), and the timings were moved so nothing overlaps: Lift down ends at 0.78, set-down is at 0.84,
   Grab opens 0.84..0.90, Reach returns 0.88..1. With Smooth 0 the result is the same as before (HandAt == target).
4. LOW, Guests let-go branch. What a player sees: when the hands' weight eased to 0 (guest more than 25 m from the camera, or got
   up), the card or fork stayed in mid-air where the hands let go, until TickProps/GuestLeft (up to 2 s, or indefinitely for a
   guest still seated far from the camera). FIXED: once, at let-go, the card is laid flat at the place (as when dealt) and the fork
   beside the plate with its handle toward them.
5. LOW, LyudGarden.cpp TickNeighbour. What a player sees: a hitch on the frame the neighbour appears. Cause: the LoadObject
   fallback for spade and can was a sync load. FIXED: FindObject only (the people's life loads every SM_Prop_* in the background
   for its manners). If a tool is not there yet, FindNeighbourTools tries again at each task change. Meanwhile the existing
   fallback does that task as weeding with empty hands. New private member FindNeighbourTools() in LyudGarden.h.

## Checked and OK
- Sip/bite/fork exclusivity: a sip starts only with no card and no fork. The bite block is guarded by SipT<0. Getting up, a cleared
  cup, or the camera passing 25 m mid-sip cancels the sip and puts the cup back at RestTransform (also when the body is swapped).
  The cup always ends exactly at RestTransform. The saucer stays on the table for good; GuestLeft destroys the cup, and its
  EndPlay destroys the saucer.
- Per-guest pace: bite period 6-8.5 s from the person id, and the sip timers are spaced by person and by sip count.
  No per-frame allocations (fixed arrays, value-capture lambdas, static FNames). No sync loads in the restaurant code.
- Kitchen: cook at the back door now stands (not Talk) and looks at the hero. Range uses Stand, not the seated Work desk pose.
- Waiter TrayWorld follows the shown body's location and facing (actor yaw + 90, as Drive sets yaw - 90). It falls back to
  WaiterPos when hidden.
- Garden: the cycle is dig, weed, water, weed (30-60 s each) with a 4-8 s breather between tasks. With the hero within 2.6 m the
  task ends within 0.6 s and she stands on 2 s breathers. Hands are empty on breathers (M None, null prop), and she looks at
  the hero only then. Spade and can are cached in UPROPERTY(Transient). The body is the garden's own (Destroyed, not pooled).

## Not fixed / notes for others
- LyudRestaurant.cpp:2135 (not mine): TickGuests runs only while bNear (80 m). A teleport straight from inside 25 m to beyond 80 m
  skips the let-go frame, so a guest's arm pose (and a mid-sip cup) stays until the player comes back. Suggested fix: on the
  frame bNear turns false, run one TickGuests pass with bAtTable forced false, or clear every Props[i].Body's bike rider and put
  the cups back.
- Getting up, the hands still fade out over about 1 s (Damp 0.2) while the body walks. The grips are world points at the table,
  so the arm trails back briefly. I accepted it as an ease, not a pop.
