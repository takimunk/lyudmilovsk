// The first hours' hand beats, checked outside the engine (docs/audits/first_hours_a_1222.md, first_hours_d_1222.md). The models are the game's own
// headers (plain C++, no engine types): what is checked here is what the game plays.
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Doors/DoorFeelModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Food/BiteBeatsModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/SitFeelModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/RideFeelModel.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static int Checks = 0, Failed = 0;
#define CHECK(Cond, ...) do { ++Checks; if (!(Cond)) { ++Failed; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace
{
	constexpr float Frame = 1.f / 60.f;

	// ---- doors

	/** A standard door as ALyudDoor lays it out (LyudDoor.cpp Rebuild): the leaf's width and the open angle. */
	constexpr float LeafLen = 108.f;
	constexpr float OpenDeg = 95.f;
	constexpr float SwingSpeed = 160.f;

	struct FSwing
	{
		float Openness = 0.f;
		float Lever = 0.f;
		float Clock = 0.f;
		bool bLatch = true;
		bool bClick = false;
		float ClickAt = -1.f;
		float MovedAt = -1.f;
	};

	/** One frame of ALyudDoorBase::TickLever + Tick's swing for an opening from shut with a body (hinge frame, Out/Along) of
	 *  Radius in the way. Returns the leaf's angle. */
	float StepOpen(FSwing& S, float Out, float Along, float Radius)
	{
		S.Clock += Frame;
		S.Lever = LyudDoorFeel::LeverOpening(S.Clock);
		if (S.bLatch && S.Clock >= LyudDoorFeel::LatchSeconds)
		{
			S.bLatch = false;
			S.bClick = true;
			S.ClickAt = S.Clock;
		}
		if (S.bLatch)
		{
			return 0.f;
		}
		float Next = std::min(1.f, S.Openness + Frame * SwingSpeed / 90.f);
		const float Contact = LyudDoorFeel::LeafContactDeg(Out, Along, Radius, LeafLen);
		const float Cap = LyudDoorFeel::OpenCap(Contact, OpenDeg * LyudDoorFeel::SwingEase(S.Openness), OpenDeg);
		if (Cap < 1.f && LyudDoorFeel::SwingEase(Next) > Cap)
		{
			Next = std::max(S.Openness, LyudDoorFeel::SwingUnease(Cap));
		}
		if (Next > S.Openness && S.MovedAt < 0.f)
		{
			S.MovedAt = S.Clock;
		}
		S.Openness = Next;
		return OpenDeg * LyudDoorFeel::SwingEase(S.Openness);
	}

	void DoorChecks()
	{
		using namespace LyudDoorFeel;
		// the ease: the rest poses are themselves, it only goes forward, and it is inverted exactly
		CHECK(SwingEase(0.f) == 0.f && std::fabs(SwingEase(1.f) - 1.f) < 1e-6f, "the swing's ease keeps 0 and 1");
		float Last = -1.f, WorstInv = 0.f;
		for (int I = 0; I <= 200; ++I)
		{
			const float A = I / 200.f;
			const float E = SwingEase(A);
			CHECK(E >= Last - 1e-6f, "the swing's ease goes back at %.3f", A);
			Last = E;
			WorstInv = std::max(WorstInv, std::fabs(SwingUnease(E) - A));
		}
		CHECK(WorstInv < 1e-3f, "SwingUnease inverts SwingEase (worst %.5f)", WorstInv);

		// the lever: up at the press, fully down when the latch clicks, held into the swing, back up after; a hand's Touch
		// blends in over 0.24 s, so the click (the lever down under the palm) comes no earlier
		CHECK(LeverOpening(0.f) == 0.f, "the lever is up at the press");
		CHECK(LatchSeconds >= 0.24f && LatchSeconds <= 0.32f, "the latch clicks once the hand is on the lever, and soon (%.2f s)", LatchSeconds);
		CHECK(std::fabs(LeverOpening(LatchSeconds) - 1.f) < 1e-4f, "the lever is fully down when the latch clicks");
		CHECK(LeverOpening(LatchSeconds + LeverHoldSeconds) > 0.99f, "it stays down into the swing");
		CHECK(LeverOpening(LatchSeconds + LeverHoldSeconds + LeverBackSeconds) < 1e-4f, "and is back up after");
		CHECK(LeverDone(LatchSeconds + LeverHoldSeconds + LeverBackSeconds, false) && !LeverDone(LatchSeconds, false), "the lever's motion ends once it is up");
		float Prev = -1.f;
		bool bUpOnly = true;
		for (float T = 0.f; T <= LatchSeconds; T += Frame)
		{
			bUpOnly = bUpOnly && LeverOpening(T) >= Prev - 1e-6f;
			Prev = LeverOpening(T);
		}
		CHECK(bUpOnly, "the lever only goes down until the latch");
		// a locked door: half down, the rattle on the stop, back by the end
		float Peak = 0.f, PeakAt = 0.f;
		for (float T = 0.f; T <= LockedEnd; T += 0.002f)
		{
			if (LeverLocked(T) > Peak)
			{
				Peak = LeverLocked(T);
				PeakAt = T;
			}
		}
		CHECK(std::fabs(Peak - LockedShare) < 0.01f && std::fabs(PeakAt - LockedStop) < 0.01f, "a locked lever stops half way (%.2f at %.2f s): the rattle lands on the stop", Peak, PeakAt);
		CHECK(LeverLocked(LockedEnd) < 1e-4f && LeverDone(LockedEnd, true), "and comes back up");
		CHECK(HandFollowSeconds > LatchSeconds + 0.25f, "the hand rides the leaf a while after the latch (%.2f s)", HandFollowSeconds - LatchSeconds);

		// the leaf and a body: none on the other side of the wall or beyond the leaf; one against the shut leaf stops it at once
		CHECK(LeafContactDeg(-60.f, 50.f, 34.f, LeafLen) > 1e8f, "a body on the push side is never met");
		CHECK(LeafContactDeg(150.f, 60.f, 34.f, LeafLen) > 1e8f, "a body beyond the leaf's reach is never met");
		CHECK(LeafContactDeg(30.f, 60.f, 34.f, LeafLen) < 5.f, "a body against the shut leaf stops it at once");
		const float Mid = LeafContactDeg(60.f, 55.f, 34.f, LeafLen);
		CHECK(Mid > 10.f && Mid < 60.f, "a body a step out in front of the leaf is met part way (%.0f deg)", Mid);

		// an opening from shut, nobody about: the leaf waits for the click, then swings fully open
		{
			FSwing S;
			for (int F = 0; F < 120; ++F)
			{
				StepOpen(S, -80.f, 40.f, 34.f);
			}
			CHECK(S.bClick && std::fabs(S.ClickAt - LatchSeconds) < Frame + 1e-4f, "the latch clicks at %.2f s", S.ClickAt);
			CHECK(S.MovedAt >= S.ClickAt - 1e-4f, "the leaf moves only after the click (moved %.3f, click %.3f)", S.MovedAt, S.ClickAt);
			CHECK(S.Openness >= 0.999f, "pushed, it opens fully (%.2f)", S.Openness);
		}
		// pulled with the hero standing in front of it: it stops at him (never through him), then opens once he stepped back
		{
			FSwing S;
			float Out = 55.f, MaxDeg = 0.f, StopDeg = 0.f;
			const float Along = 60.f, Radius = 34.f;
			const float Contact = LeafContactDeg(Out, Along, Radius, LeafLen);
			for (int F = 0; F < 60; ++F)
			{
				MaxDeg = std::max(MaxDeg, StepOpen(S, Out, Along, Radius));
			}
			StopDeg = MaxDeg;
			CHECK(MaxDeg <= Contact - ContactMarginDeg + 0.6f, "pulled, the leaf stops short of him (%.1f deg, contact %.1f)", MaxDeg, Contact);
			CHECK(MaxDeg > 2.f, "and it does move toward him (%.1f deg)", MaxDeg);
			// he steps back (the pull's step: 0.6 of a walk, about 1.2 m/s here) for up to a second
			for (int F = 0; F < 60 && S.Openness < 0.999f; ++F)
			{
				Out += 120.f * Frame;
				StepOpen(S, Out, Along, Radius);
			}
			for (int F = 0; F < 90; ++F)
			{
				StepOpen(S, Out, Along, Radius);
			}
			CHECK(S.Openness >= 0.999f, "once he stepped back it opens fully (%.2f, stopped at %.0f deg)", S.Openness, StopDeg);
		}
		// he walks into the leaf while it opens: it does not snap back or hold forever (it passes, as before)
		{
			FSwing S;
			for (int F = 0; F < 40; ++F)
			{
				StepOpen(S, 70.f, 60.f, 34.f);
			}
			const float Held = S.Openness;
			for (int F = 0; F < 120; ++F)
			{
				StepOpen(S, 25.f, 40.f, 34.f);
			}
			CHECK(S.Openness >= Held, "the leaf never swings back on its own (%.2f -> %.2f)", Held, S.Openness);
			CHECK(S.Openness >= 0.999f, "a body that walked into the leaf does not keep it half open (%.2f)", S.Openness);
		}
	}

	void DoorTrace()
	{
		std::printf("door, pulled with the hero 55 cm out in front of it, stepping back from 0.6 s\n  t      lever  latch  angle\n");
		FSwing S;
		float Out = 55.f;
		for (int F = 0; F < 90; ++F)
		{
			if (S.Clock > 0.6f)
			{
				Out += 120.f * Frame;
			}
			const float Deg = StepOpen(S, Out, 60.f, 34.f);
			if (F % 3 == 0)
			{
				std::printf("  %.3f  %.2f   %s  %5.1f\n", S.Clock, S.Lever, S.bLatch ? "shut " : "free ", Deg);
			}
		}
	}
}

namespace
{
	// ---- a table meal's jaw

	struct FHeard
	{
		int Chews = 0;
		int Swallows = 0;
		float FirstChew = -1.f;
		float LastChew = -1.f;
		float FirstSwallow = -1.f;
		float SecondSwallow = -1.f;
	};

	FHeard Listen(LyudBiteBeats::FJaw& J, float Seconds, float Start = 0.f)
	{
		FHeard H;
		for (float T = Start; T < Start + Seconds; T += Frame)
		{
			const LyudBiteBeats::EJaw S = LyudBiteBeats::Step(J, Frame);
			if (S == LyudBiteBeats::EJaw::Chew)
			{
				++H.Chews;
				H.LastChew = T;
				if (H.FirstChew < 0.f)
				{
					H.FirstChew = T;
				}
			}
			else if (S == LyudBiteBeats::EJaw::Swallow)
			{
				++H.Swallows;
				(H.FirstSwallow < 0.f ? H.FirstSwallow : H.SecondSwallow) = T;
			}
		}
		return H;
	}

	void BiteChecks()
	{
		using namespace LyudBiteBeats;
		// a small bite (the diner's 0.07): the chew after the bite, never on it; then the swallow, after the last chew
		{
			FJaw J;
			Bite(J, 0.07f);
			const FHeard H = Listen(J, 8.f);
			CHECK(H.FirstChew >= 0.25f && H.FirstChew <= 0.45f, "the first chew lands after the bite (%.2f s)", H.FirstChew);
			CHECK(H.Chews >= 1 && H.Swallows == 1, "a small bite: %d chews and one swallow (%d)", H.Chews, H.Swallows);
			CHECK(H.FirstSwallow > H.LastChew + 0.3f, "the swallow comes after the chewing (%.2f after %.2f)", H.FirstSwallow, H.LastChew);
			CHECK(!Busy(J), "and the jaw is still after it");
		}
		// a big bite chews longer than a small one, but within reason
		{
			FJaw A, B;
			Bite(A, 0.07f);
			Bite(B, 0.18f);
			const FHeard Small = Listen(A, 12.f), Big = Listen(B, 12.f);
			CHECK(Big.Chews > Small.Chews, "a big bite is chewed longer (%d chews against %d)", Big.Chews, Small.Chews);
			CHECK(Big.Chews <= 6, "but not for ever (%d chews)", Big.Chews);
		}
		// eating on and on (a held button: a big bite every ~2.1 s): no chew ever lands on a bite, one swallow at the end
		{
			FJaw J;
			float NearestToBite = 9.f;
			int Swallows = 0;
			float T = 0.f;
			for (int B = 0; B < 5; ++B)
			{
				Bite(J, 0.18f);
				for (int F = 0; F < 126; ++F, T += Frame)
				{
					if (F == 126 - 30)
					{
						Expect(J, 0.5f);      // the fork comes up (EPhase::Up, 0.5 s) for the next bite
					}
					const EJaw S = Step(J, Frame);
					const float SinceBite = (F + 1) * Frame;
					if (S == EJaw::Chew)
					{
						NearestToBite = std::min(NearestToBite, std::min(SinceBite, 2.1f - SinceBite));
					}
					Swallows += S == EJaw::Swallow;
				}
			}
			const FHeard Tail = Listen(J, 10.f, T);
			CHECK(NearestToBite >= 0.2f, "eating on, no chew lands within 0.2 s of a bite (nearest %.2f s)", NearestToBite);
			CHECK(Swallows == 0 && Tail.Swallows == 1, "eating on, the swallow waits for the end (%d during, %d after)", Swallows, Tail.Swallows);
		}
		// a cup: a sip's swallow while it is tipped, a gulp's two; none at the rim
		{
			FJaw J;
			Sip(J, false, 0.7f);
			const FHeard H = Listen(J, 3.f);
			CHECK(H.Swallows == 1 && H.FirstSwallow > 0.2f && H.FirstSwallow < 0.7f, "a sip: one swallow while the cup is tipped (%.2f s of 0.70)", H.FirstSwallow);
			FJaw G;
			Sip(G, true, 1.3f);
			const FHeard Gulp = Listen(G, 3.f);
			CHECK(Gulp.Swallows == 2 && Gulp.SecondSwallow < 1.3f && Gulp.SecondSwallow - Gulp.FirstSwallow > 0.3f,
				"a gulp: two swallows while it is tipped (%.2f, %.2f of 1.30)", Gulp.FirstSwallow, Gulp.SecondSwallow);
			CHECK(H.Chews == 0 && Gulp.Chews == 0, "nobody chews tea");
		}
		// a sip with a mouthful still being chewed: it goes down with the mouthful's swallow (one, after the chewing)
		{
			FJaw J;
			Bite(J, 0.07f);
			Step(J, 0.1f);
			Sip(J, false, 0.7f);
			const FHeard H = Listen(J, 6.f);
			CHECK(H.Swallows == 1 && H.FirstSwallow > H.LastChew, "a sip while chewing: one swallow, after the chewing");
		}
	}

	void BiteTrace()
	{
		std::printf("\ntable meal: three small bites 2.1 s apart, then a gulp of tea\n  t      heard\n");
		LyudBiteBeats::FJaw J;
		float T = 0.f;
		for (int B = 0; B < 4; ++B)
		{
			if (B < 3)
			{
				LyudBiteBeats::Bite(J, 0.07f);
				std::printf("  %.2f   bite (at the lips)\n", T);
			}
			else
			{
				LyudBiteBeats::Sip(J, true, 1.3f);
				std::printf("  %.2f   cup at the lips\n", T);
			}
			for (int F = 0; F < (B < 3 ? 126 : 300); ++F, T += Frame)
			{
				const LyudBiteBeats::EJaw S = LyudBiteBeats::Step(J, Frame);
				if (S != LyudBiteBeats::EJaw::None)
				{
					std::printf("  %.2f   %s\n", T, S == LyudBiteBeats::EJaw::Chew ? "chew" : "swallow");
				}
			}
		}
	}
}

namespace
{
	// ---- sitting down (AHeroCharacter::Tick / KeepSeated, HandReach::ApplySit, ULyudBenchSit)

	struct FSitFrame
	{
		float T, Turn, Step, Sit, Hands;
		bool bLanded;
	};

	template <typename F>
	void SitDown(F&& Visit)
	{
		using namespace LyudSitFeel;
		float Glide = 0.f, SitAlpha = 0.f;
		for (int I = 1; I <= 90; ++I)
		{
			Glide = std::min(1.f, Glide + Frame / GlideSeconds);
			const float Target = MayLower(Glide) ? 1.f : SitAlpha;
			SitAlpha = std::min(Target, SitAlpha + Frame * LowerRate);
			const float Sit = Smooth(0.f, 1.f, SitAlpha);
			Visit(FSitFrame{ I * Frame, TurnShare(Glide), StepShare(Glide), Sit, HandsShare(Sit), Landed(SitAlpha) });
		}
	}

	void SitChecks()
	{
		float TurnedAt = -1.f, LowerAt = -1.f, StepAt = -1.f, HandsAt = -1.f, LandAt = -1.f, SeatedAt = -1.f;
		float HandsWhenHalfDown = 0.f;
		SitDown([&](const FSitFrame& F)
		{
			if (TurnedAt < 0.f && F.Turn >= 0.9f) TurnedAt = F.T;
			if (StepAt < 0.f && F.Step > 0.01f) StepAt = F.T;
			if (LowerAt < 0.f && F.Sit > 0.01f) LowerAt = F.T;
			if (HandsAt < 0.f && F.Hands > 0.01f) HandsAt = F.T;
			if (LandAt < 0.f && F.bLanded) LandAt = F.T;
			if (SeatedAt < 0.f && F.Sit >= 0.999f) SeatedAt = F.T;
			if (F.Sit >= 0.5f && HandsWhenHalfDown == 0.f) HandsWhenHalfDown = F.Hands + 1e-6f;
		});
		CHECK(StepAt > 0.f && StepAt > Frame * 2.f, "the step back starts after the turn has begun (%.2f s)", StepAt);
		CHECK(LowerAt >= 0.f && TurnedAt >= 0.f && LowerAt >= TurnedAt * 0.5f, "the hips go down once the turn is well on (turned %.2f, lowering %.2f)", TurnedAt, LowerAt);
		CHECK(HandsAt > LowerAt + 0.1f, "the hands come onto the thighs after the hips start down (%.2f after %.2f)", HandsAt, LowerAt);
		CHECK(HandsWhenHalfDown < 0.35f, "half way down the hands are still mostly where the walk had them (%.2f)", HandsWhenHalfDown);
		CHECK(LandAt > TurnedAt && LandAt < SeatedAt + 1e-4f, "the slats' creak lands as the hips land (%.2f s, seated %.2f)", LandAt, SeatedAt);
		CHECK(SeatedAt > 0.f && SeatedAt <= 0.85f, "seated within a breath (%.2f s)", SeatedAt);
	}

	void SitTrace()
	{
		std::printf("\nsitting down on a bench\n  t      turn  step  hips  hands  slats\n");
		int I = 0;
		SitDown([&](const FSitFrame& F)
		{
			if (I++ % 3 == 0 && F.T < 0.8f)
			{
				std::printf("  %.3f  %.2f  %.2f  %.2f  %.2f   %s\n", F.T, F.Turn, F.Step, F.Sit, F.Hands, F.bLanded ? "creak" : "");
			}
		});
	}
}

namespace
{
	// ---- the bicycle, the cabin's door, the book's page (RideFeelModel.h; docs/audits/first_hours_d_1222.md)

	void BikeChecks()
	{
		using namespace LyudRideFeel;
		// a led bike let go (R): set down over ParkSeconds
		float T = 0.f, ClackAt = -1.f, LeanHalfAt = -1.f, HandsLeaveAt = -1.f, HandsOffAt = -1.f, HandsAtClack = -1.f;
		float StandWas = 0.f;
		int Frames = 0;
		while (T < 1.f && Frames < 200)
		{
			T = std::min(1.f, T + Frame / ParkSeconds);
			++Frames;
			const float Now = Frames * Frame, Stand = ParkStand(T);
			if (ClackAt < 0.f && StandWas < 0.5f && Stand >= 0.5f) { ClackAt = Now; HandsAtClack = ParkHands(T); }
			if (LeanHalfAt < 0.f && ParkLean(T) >= 0.5f) LeanHalfAt = Now;
			if (HandsLeaveAt < 0.f && ParkHands(T) < 0.99f) HandsLeaveAt = Now;
			if (HandsOffAt < 0.f && ParkHands(T) <= 0.001f) HandsOffAt = Now;
			StandWas = Stand;
		}
		CHECK(ClackAt > 0.f && LeanHalfAt > ClackAt, "set down: the stand clacks (%.2f s) before the bike leans over onto it (%.2f s)", ClackAt, LeanHalfAt);
		CHECK(HandsAtClack >= 0.95f && HandsLeaveAt > ClackAt, "set down: the hands still hold the bars as the stand goes down (%.2f), off after (%.2f s)", HandsAtClack, HandsLeaveAt);
		CHECK(HandsOffAt > 0.f && HandsOffAt < Frames * Frame, "set down: the hands are off before it settles (%.2f of %.2f s)", HandsOffAt, Frames * Frame);
		CHECK(std::fabs(ParkStand(1.f) - 1.f) < 1e-5f && std::fabs(ParkLean(1.f) - 1.f) < 1e-5f && ParkHands(1.f) < 1e-5f,
			"set down: it ends exactly as ALyudBike::Park stands a bike (stand down, parked lean, no hands): no jump when it is let go");
		CHECK(Frames * Frame <= 0.5f, "set down within half a second (%.2f s)", Frames * Frame);

		// getting on from his feet: the hands go out to the bars before he leans and swings the leg (the pose's keys at 0.3)
		float Phase = 0.f, OnAt = -1.f, FirstHands = -1.f, CloseWhenHalf = -1.f;
		for (int I = 1; Phase < 1.f && I < 400; ++I)
		{
			Phase = std::min(1.f, Phase + Frame / MountSeconds);
			const float H = MountHands(Phase, true);
			if (FirstHands < 0.f) FirstHands = H;
			if (CloseWhenHalf < 0.f && H >= 0.5f) CloseWhenHalf = GripClose(H);
			if (OnAt < 0.f && H >= 0.999f) OnAt = I * Frame;
		}
		CHECK(FirstHands < 0.05f, "getting on: the hands are not on the bars on the first frame (%.3f)", FirstHands);
		CHECK(OnAt > 0.15f && OnAt <= 0.3f * MountSeconds, "getting on: the hands are on the bars (%.2f s) before he leans and swings over (%.2f s)", OnAt, 0.3f * MountSeconds);
		CHECK(CloseWhenHalf < 0.2f, "getting on: the fingers close only as the hand gets to the bar (%.2f half way)", CloseWhenHalf);
		CHECK(MountHands(0.f, false) == 1.f, "getting on from leading it: the hands are on the bars already");
		// getting off: the stand comes down (0.05..0.3 of it) with the hands on; they come away as he stands
		CHECK(DismountHands(0.3f) == 1.f && DismountHands(0.85f) == 1.f && DismountHands(1.f) < 1e-5f, "getting off: the hands stay on until the last moments, off at the end");
	}

	void DoorChecks2()
	{
		using namespace LyudRideFeel;
		// a cabin's door (DoorTime 1.6 s): it arrives and opens, dwells, starts to shut, a body in the doorway opens it
		// again, it shuts; then a load puts it open at once; then a hand shuts it
		constexpr float DoorTime = 1.6f;
		FDoorBeat Beat;
		float Door = 0.f, Clock = 0.f;
		int Sounds = 0;
		float ShutStartAt = -1.f, ShutSoundAt = -1.f;
		auto Run = [&](float Want, float Seconds)
		{
			for (float S = 0.f; S < Seconds; S += Frame)
			{
				Clock += Frame;
				const float Was = Door;
				Door = Want > Door ? std::min(Want, Door + Frame / DoorTime) : std::max(Want, Door - Frame / DoorTime);
				if (ShutStartAt < 0.f && Door < Was) ShutStartAt = Clock;
				if (Beat.Step(Door)) { ++Sounds; if (ShutSoundAt < 0.f && Beat.Way < 0) ShutSoundAt = Clock; }
			}
		};
		Run(0.f, 0.5f);
		CHECK(Sounds == 0, "a shut door standing still is silent (%d)", Sounds);
		Run(1.f, 2.f);
		CHECK(Sounds == 1, "arriving: one sound as the doors open (%d)", Sounds);
		Run(1.f, 3.f);
		CHECK(Sounds == 1, "dwelling open: silent (%d)", Sounds);
		Run(0.5f, 0.8f);
		CHECK(Sounds == 2 && std::fabs(ShutSoundAt - ShutStartAt) < 1e-4f, "shutting: heard as the leaf sets off (%.2f s, it set off at %.2f), not once shut", ShutSoundAt, ShutStartAt);
		Run(1.f, 1.f);
		CHECK(Sounds == 3, "a body in the doorway: heard opening again (%d)", Sounds);
		Run(0.f, 2.f);
		CHECK(Sounds == 4, "and shutting for good (%d)", Sounds);
		Door = 1.f;
		const bool bJump = Beat.Step(Door);
		CHECK(!bJump, "a load that puts the door open at once makes no sound");
		Run(1.f, 0.5f);
		Run(0.f, 2.f);
		CHECK(Sounds == 5, "shut by hand (E) after that: heard (%d)", Sounds);
	}

	void PageChecks()
	{
		using namespace LyudRideFeel;
		float In = 0.f, Up = 0.f, First = -1.f, PageUpAt = -1.f, BookUpAt = -1.f;
		for (int I = 1; I < 60; ++I)
		{
			In = std::min(1.f, In + Frame / PageInSeconds);
			Up = std::min(1.f, Up + Frame * BookUpRate);
			const float A = PageAlpha(In, 1.f);
			if (First < 0.f) First = A;
			if (PageUpAt < 0.f && A >= 0.999f) PageUpAt = I * Frame;
			if (BookUpAt < 0.f && Up >= 0.999f) BookUpAt = I * Frame;
		}
		CHECK(First < 0.15f, "opening: the page does not pop up whole on the first frame (%.2f)", First);
		CHECK(PageUpAt > 0.2f && PageUpAt <= BookUpAt + Frame, "opening: the page is up (%.2f s) as the book reaches the hands (%.2f s)", PageUpAt, BookUpAt);
		float Out = 1.f, GoneAt = -1.f, BookWhenGone = -1.f, FirstOut = -1.f;
		Up = 1.f;
		for (int I = 1; I < 60; ++I)
		{
			Out = std::max(0.f, Out - Frame / PageOutSeconds);
			Up = std::max(0.f, Up - Frame * BookDownRate);
			const float A = PageAlpha(1.f, Out);
			if (FirstOut < 0.f) FirstOut = A;
			if (GoneAt < 0.f && A <= 0.f) { GoneAt = I * Frame; BookWhenGone = Up; }
		}
		CHECK(FirstOut > 0.9f, "shutting: the page does not vanish on the first frame (%.2f)", FirstOut);
		CHECK(GoneAt > 0.f && BookWhenGone >= 0.5f, "shutting: the page is gone (%.2f s) before the book is half way down (%.2f up)", GoneAt, BookWhenGone);
	}

	void RideTrace()
	{
		using namespace LyudRideFeel;
		std::printf("\nsetting a led bike down (R)\n  t      stand  lean  hands\n");
		float T = 0.f;
		for (int I = 1; T < 1.f; ++I)
		{
			T = std::min(1.f, T + Frame / ParkSeconds);
			if (I % 3 == 0 || T >= 1.f)
			{
				std::printf("  %.3f  %.2f   %.2f  %.2f%s\n", I * Frame, ParkStand(T), ParkLean(T), ParkHands(T), ParkStand(T) >= 0.5f && ParkStand(T - 3.f * Frame / ParkSeconds) < 0.5f ? "  clack" : "");
			}
		}
		std::printf("\ngetting on from his feet (hands on the bars, fingers closed)\n  t      hands  grip\n");
		float Phase = 0.f;
		for (int I = 1; I <= 24; ++I)
		{
			Phase = std::min(1.f, Phase + Frame / MountSeconds);
			if (I % 2 == 0)
			{
				std::printf("  %.3f  %.2f   %.2f\n", I * Frame, MountHands(Phase, true), GripClose(MountHands(Phase, true)));
			}
		}
		std::printf("\nthe book's page and the book in the hands\n  t      page  book (opening)   page  book (shutting)\n");
		float In = 0.f, Out = 1.f, Up = 0.f, Down = 1.f;
		for (int I = 1; I <= 24; ++I)
		{
			In = std::min(1.f, In + Frame / PageInSeconds);
			Out = std::max(0.f, Out - Frame / PageOutSeconds);
			Up = std::min(1.f, Up + Frame * BookUpRate);
			Down = std::max(0.f, Down - Frame * BookDownRate);
			if (I % 2 == 0)
			{
				std::printf("  %.3f  %.2f  %.2f             %.2f  %.2f\n", I * Frame, PageAlpha(In, 1.f), Up, PageAlpha(1.f, Out), Down);
			}
		}
	}
}

int main(int Argc, char** Argv)
{
	if (Argc > 1 && std::strcmp(Argv[1], "trace") == 0)
	{
		DoorTrace();
		BiteTrace();
		SitTrace();
		RideTrace();
		return 0;
	}
	DoorChecks();
	BiteChecks();
	SitChecks();
	BikeChecks();
	DoorChecks2();
	PageChecks();
	std::printf("firsthourssim: %d checks, %d failed\n", Checks, Failed);
	return Failed ? 1 : 0;
}
