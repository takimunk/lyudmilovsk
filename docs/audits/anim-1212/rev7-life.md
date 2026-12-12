# rev7-life: review of fix6a (git diff 18d7c9c6 HEAD) in PeopleLife / LyudStationHall / BoothOwner

Files edited: Private/People/PeopleLife.cpp, Private/Transport/LyudStationHall.cpp (BoothOwner.*: no diff in range, untouched).

## Checked and sound (no change)
- Band beat (PeopleLife.cpp Present ~1488, DriveManner ~3190): BodyGestures KeepTime is `Beat = T*10.47f + Ph`, `Ph = (Seed%628)*0.01`,
  T = MannerSince = MNow.Clock - St.Start (SetManner). Choosing Ph = (Start*10.47 + BandPh) mod 2pi gives Beat = Clock*10.47 + BandPh
  for every musician of a place: nods and pats in step. Seed = floor(Ph*100) clamped 0..627 (2pi*100 = 628.3 -> clamp OK);
  quantisation <= 0.01 rad. Fmod on doubles, UE_DOUBLE_PI, uint32 multiply wraps on purpose (hash). St.Start >= 0 (set from Clock),
  so the Fmod result is >= 0. Rest (Trip(T+Ph)) still differs per musician, as the comment says. Seed swap only feeds Eval.
- MannerBeatPh: consumed and reset to -1 at the top of DriveManner each Drive; reset in ResetForNewPerson. A skipped Drive just
  keeps the value (time-invariant phase), harmless.
- Booth owner HoldStay 1200 s (PeopleLife.cpp ~1263): PeopleSim decrements StayFor only while the person would go, by each Step's
  Dt; Tick steps at most 900 s a frame (Dt clamp) and Present re-gives the hold every frame, so 1200 > 900 is the right margin.
  0 when he is not up releases him on the next step (bStayHeld -> Leave). OK.
- Hall seated talk turns: SetTalkTurn semantics (one Drive) match ANpcBody (TurnTold reset at Drive); hash/turn math in double,
  GetTimeSeconds is double; no -Wshadow clash (checked members/outer locals); no allocations; PoseAt keeping Talk on seats affects
  no other P.Pose consumer (only the barista's BasePose check).

## Defects
1. MED  LyudStationHall.cpp DriveBody ~510 - pairing not mutual. Three seated talkers in a row (A B C, benches ~60 cm): B pairs with
   A, but C also picked B and computed turns from pair key (B,C), so C talked with the hands at B while B talked to A, often over B's
   own turn; C's head held on B. FIXED: nearest-talker search as a capture-free-of-locals lambda (HallNearestTalker); a pair only when
   each is the other's nearest (ties: first in People order, deterministic, stable frame to frame); the odd one out sits quiet (Sit,
   no turn told). Cost: two O(n) scans per seated talker per rendered frame (n = hall people, at most a few dozen), no allocation.
2. LOW  PeopleLife.cpp Present - SetFidgetPersona only told inside `if (Mn)` on the non-bike path. A pooled body handed to a person who
   is first drawn with a bike in hand, or every body when manners are not loaded, fidgeted by the anim instance's own UniqueID
   seed (a different rhythm each time the body is re-pooled, not the person's). FIXED: moved before the bike branch, for every drawn
   body: Mn->PersonaOf(P.Id) (bounds-checked, replaces Personas[P.Id]) or an average persona, seed by P.Id either way.
3. LOW  LyudStationHall.cpp SpawnPerson - hall bodies of town people (Pid >= 0) never got their persona: a nervous regular fidgeted
   as an average person, possibly with the wrong hand. FIXED: once at spawn (the hall body is its own, the anim instance keeps it
   till ResetForNewPerson, which the hall never calls): UPeopleLifeSubsystem::Get(GetWorld())->GetManners()->PersonaOf(Pid), same
   seed formula as the town. Hall fillers (Pid -1) keep the average persona by instance number, which already varies.
4. LOW  BodyGestures.cpp ~593-594 (not mine) - KeepTime's back sway and head roll run on Sin(Beat*0.5): period 4pi. The band phase
   aligns musicians only mod 2pi (Seed%628 can't carry more), so two in step on the nod can sway in mirror (one left, one right).
   NOT FIXED (BodyGestures owner): e.g. take the sway from Sin(Beat*0.5) only when no band beat, or add an FBody field for a 4pi
   band phase (SetMannerBeat would then pass fmod(Start*10.47+BandPh, 4pi)); or accept as natural looseness.
5. LOW  (note) Manners Clock is float play seconds: after many hours T*10.47 loses a few hundredths of a radian; invisible. No action.
