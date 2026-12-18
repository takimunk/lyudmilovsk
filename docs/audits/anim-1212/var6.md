# var6: round 6, idle fidgets (2026-12-12)

Owned: BodyGestures.{h,cpp}, PeopleManners.{h,cpp}, manners.json, tools/mannersim/*, docs/town_manners.md, LyudBodyAnim.{h,cpp}.
Edited: Private/People/BodyGestures.h, Private/People/BodyGestures.cpp, Private/People/LyudBodyAnim.cpp,
Public/People/LyudBodyAnim.h, docs/town_manners.md. PeopleManners and manners.json are unchanged, so mannersim was not run.
Nothing was committed.

## 1. MED: idle people stay frozen in StandIdle / SitIdle for minutes. FIXED.
- **What the player sees.** A person with no manner, standing (`StandIdle`, also as a listener in a talk) or seated
  (`SitIdle`, `Sitting_Idle_Loop`), loops one clip with only the eyes and the look wandering. Every such person looks the same.
- **Fix: the evaluator.** BodyGestures.h/.cpp gets `LyudGesture::EFidget` with 14 kinds:
  - standing: WeightShift, Glance, TouchFace, ScratchNeck, Sleeve, Collar, HandsBack, HandsFront, Watch;
  - seated: LeanBack, LeanForward, HandsKnees, SitGlance, SitStretch.

  There are also these engine-free functions:
  - `PickFidget(traits, seated, roll)`, weighted by persona: nerve leads to shifts, face touches, neck scratches, the
    watch and forward leans; curiosity to glances; tidy to sleeve, collar and hands in front;
  - `FidgetGap`: 8-25 s, shorter for the nervous;
  - `FidgetLength`: 1.2-3 s;
  - `EvalFidget`: writes a `FLyudGesturePose` with an envelope that is 0 at both ends. Hands peak at weight 0.8, the
    back stays at 7 deg or less, the head at 34 deg or less;
  - `FidgetForChild`: children never get Watch, Collar, Sleeve or HandsBack.

  The vocabulary is copied from the existing manners (HandsBack, CheckWatch, the Lap/knee offsets). It adds no clips.
- **Fix: the driver.** `ULyudBodyAnimInstance::UpdateFidget` (LyudBodyAnim.cpp, just before UpdateGesture) runs on
  the game thread. It allocates nothing per frame (`FidgetPose` is a member) and has a per-body hash seed with a fidget
  counter, so no two bodies are in step. The first fidget comes 2 s plus a random part of a gap after spawn. UpdateGesture
  now eases toward `GW`, which is the fidget pose when one is playing and `GestureWant` otherwise, through the same
  springs. The `lyud.Anim.Smooth 0` path is untouched.
- **When it is blocked.** Only these clips allow a fidget: `A_Human_StandIdle`, `A_Human_SitIdle` and
  `A_Human_Sitting_Idle_Loop`. Each of the following also blocks it:
  - `GestureWant.IsActive()`, so a manner-holder never fidgets;
  - `HandsPosed()`;
  - a `HoldInFist` leash;
  - `SpeakStart >= 0` or `bChatter`;
  - a look given this frame (`bLookExplicit && bCandidate`, which covers listeners, counters and noticing) or `Attend`;
  - `bEyesShut`;
  - the body switching between seated and standing.

  When one comes on, the fidget eases out. The next one waits 4-10 s after the body is free.
- **Child, hand and head.** The child test uses the mesh's hips under 0.8, worked out in the existing KidTempo block, so
  `FidgetBodyScale` also gives `G.Scale` exactly as ANpcBody's BodyScale. The hands follow `bFidgetLeft`, so the fidget
  is mirrored for left-handers. HeadYaw keeps the gesture convention (+ toward the left), so Apply's `-HeadYaw` from
  sign3 is kept.
- **New API.** `SetFidgetPersona(Nerve, Curiosity, Tidy, bLeftHanded, Seed)` is optional; without it every trait is
  0.5. `ResetForNewPerson` sets the persona back to that default. The new cvar `lyud.Anim.Fidgets` (default 1) turns
  the whole thing off with 0.
- **Checked.** I built a stub harness in /tmp/fidchk: the new BodyGestures fidget code with UE stubs, compiled with
  clang++ -Wall -Wextra -Wshadow, clean. It checked these things:
  - over 10000 rolls, the picks never return None;
  - a seated body never gets a standing fidget, and the reverse;
  - a child gets no grown-up fidget;
  - every fidget's pose is about 0 at its start and its end;
  - the gap stays within 8-25 s for every nerve value.

  The engine code (UpdateFidget, the header) could not be compiled here. I re-read it for types, -Wshadow (every local
  has a Fidget prefix and none matches a member), and const refs. tools/check_unity_names.py: 0 duplicated or shadowed
  names.

## 2. LOW: fidgets don't use the real persona yet (PeopleLife.cpp, NOT MINE). NOT FIXED, for the PeopleLife owner.
- **What the player sees.** Everybody fidgets as an average, right-handed person. They are still out of step with each
  other, but a nervous person doesn't fidget more, a curious one doesn't glance more, a tidy one doesn't fix clothes
  more, and a left-hander's fidget isn't mirrored.
- **Suggested fix.** In PeopleLife.cpp (~:1457), right after `Body->SetManner(...)`, where `Mn->Personas[P.Id]` is in
  hand, pass the persona every frame (five stores) through a new forwarder on ANpcBody (it owns `Mesh`):

  ```cpp
  // PeopleLife.h, ANpcBody public:
  void SetFidgetPersona(float Nerve, float Curiosity, float Tidy, bool bLeft, uint32 InSeed);
  // PeopleLife.cpp:
  void ANpcBody::SetFidgetPersona(float Nerve, float Curiosity, float Tidy, bool bLeft, uint32 InSeed)
  { if (ULyudBodyAnimInstance* A = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance())) A->SetFidgetPersona(Nerve, Curiosity, Tidy, bLeft, InSeed); }
  // at :1457:
  const LP::FPersona& Fp = Mn->Personas[P.Id];
  Body->SetFidgetPersona(Fp.Nerve, Fp.Curiosity, Fp.Tidy, Fp.bLeftHanded, (uint32)P.Id * 2654435761u + 1u);
  ```

  The FPersona traits read the other way round: a high Nerve means "fidgets", and a high Tidy means "prepared".
  `SetFidgetPersona` takes them as given.

## Notes and risks (not defects)
- A feature that puts a prop in a hand by a socket while it plays StandIdle or SitIdle, without SetBikeRider hands, a
  gesture or HoldInFist, would get fidgets with the prop in that hand. I found none:
  - the kite uses HoldInFist and SetBikeRider;
  - the dinghy crew use SetBikeRider while near, and fidget only when their hands are off;
  - LyudHandOff: not checked in depth. If its NPC side holds a socketed prop on a bare StandIdle, it needs
    `HandsPosed` or a gesture.

  A new feature like that should set `HandsPosed` or a gesture.
- A listener in a talk (`TalkListen` plays StandIdle) is blocked only because the talk gives a look every frame
  (`LookAtPoint`). If a talk is ever left without a look, the listener could glance away now and then. That is
  acceptable, since it lasts 1-3 s.
