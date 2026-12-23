#pragma once

// A table meal's sounds against the hand (docs/audits/first_hours_a_1222.md "Table meals"): plain C++, no engine types, so
// tools/firsthourssim checks the beats offline. ULyudBiteSubsystem plays them:
//
//   the fork into the food   a soft clink on the plate as the tines go in (the scoop);
//   the load leaves the plate the dish's food goes down then (the caller's OnBite), not later while the fork is at the lips;
//   at the lips              the bite;
//   after                    the jaw: the first chew FirstChewAfter later (never on the bite), more every ChewEvery for as
//                            long as the mouthful wants (ChewPerWhole seconds for a whole dish), then the swallow;
//   a cup                    nothing at the rim; the level goes down while it is tipped, the swallow lands near the end of the
//                            tip (a gulp: two), and the cup meets the saucer as it is put down.
// Pocket food (ULyudFoodSubsystem) has the same jaw with its own numbers per food.

#include <algorithm>

namespace LyudBiteBeats
{
	constexpr float FirstChewAfter = 0.34f;
	constexpr float ChewEvery = 1.1f;
	/** Seconds of chewing a whole dish is worth (a share is chewed for that share of it), at least MinChew a bite. */
	constexpr float ChewPerWhole = 22.f;
	constexpr float MinChew = 0.9f;
	constexpr float MaxChew = 7.f;
	constexpr float SwallowAfter = 0.5f;
	/** A sip's swallow at this share of the cup's time at the lips; a gulp's two. */
	constexpr float SipSwallowAt = 0.8f;
	constexpr float GulpFirstAt = 0.42f;
	constexpr float GulpSecondAt = 0.88f;

	enum class EJaw : unsigned char { None, Chew, Swallow };

	/** The jaw after a mouthful: the next chew (below 0: none), the chewing still owed, the swallow to come. */
	struct FJaw
	{
		float ChewNext = -1.f;
		float Owed = 0.f;
		float SwallowIn = -1.f;
		/** A gulp's second swallow, this long after the first. */
		float Again = -1.f;
	};

	inline bool Busy(const FJaw& J) { return J.ChewNext >= 0.f || J.SwallowIn >= 0.f; }

	/** A bite of Took (share of the whole) has just reached the lips: chewing it is owed, the first chew a moment after the
	 *  bite (pushed back if the jaw was about to chew on it), and no swallow until it is chewed. */
	inline void Bite(FJaw& J, float Took)
	{
		J.Owed = std::min(MaxChew, J.Owed + std::max(MinChew, Took * ChewPerWhole));
		J.ChewNext = std::max(J.ChewNext, FirstChewAfter);
		J.SwallowIn = -1.f;
		J.Again = -1.f;
	}

	/** The next mouthful is on its way to the lips (there in InSeconds): the jaw does not chew into it, the chew it was about to
	 *  give waits till after that bite. */
	inline void Expect(FJaw& J, float InSeconds)
	{
		if (J.ChewNext >= 0.f && J.ChewNext < InSeconds + 0.2f)
		{
			J.ChewNext = InSeconds + FirstChewAfter;
		}
	}

	/** A cup at the lips for AtLips seconds: the swallow (a gulp's two) while it is tipped. */
	inline void Sip(FJaw& J, bool bGulp, float AtLips)
	{
		if (J.ChewNext >= 0.f)
		{
			return;      // still chewing: the drink goes down with the mouthful's swallow
		}
		J.SwallowIn = AtLips * (bGulp ? GulpFirstAt : SipSwallowAt);
		J.Again = bGulp ? AtLips * (GulpSecondAt - GulpFirstAt) : -1.f;
	}

	/** One frame: what the jaw sounds now, if anything. */
	inline EJaw Step(FJaw& J, float Dt)
	{
		if (J.ChewNext >= 0.f)
		{
			J.ChewNext -= Dt;
			if (J.ChewNext > 0.f)
			{
				return EJaw::None;
			}
			J.Owed -= ChewEvery;
			if (J.Owed > 0.05f)
			{
				J.ChewNext = ChewEvery;
			}
			else
			{
				J.ChewNext = -1.f;
				J.Owed = 0.f;
				J.SwallowIn = SwallowAfter;
			}
			return EJaw::Chew;
		}
		if (J.SwallowIn >= 0.f)
		{
			J.SwallowIn -= Dt;
			if (J.SwallowIn > 0.f)
			{
				return EJaw::None;
			}
			J.SwallowIn = J.Again;
			J.Again = -1.f;
			return EJaw::Swallow;
		}
		return EJaw::None;
	}
}
