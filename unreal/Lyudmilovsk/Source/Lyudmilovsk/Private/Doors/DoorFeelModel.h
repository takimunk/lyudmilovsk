#pragma once

// How a door feels in the hand (docs/audits/first_hours_a_1222.md "Doors"): plain C++, no engine types, so
// tools/firsthourssim checks the beats offline. ALyudDoorBase plays them:
//
//   E on a shut door:  the hand goes to the lever (Touch blends in over 0.24 s); the lever turns down from LeverStart to
//                      LatchSeconds; the latch click lands at LatchSeconds, and only then does the leaf start to swing; the
//                      lever stays down a moment into the swing and springs back; the hand rides the handle into the swing
//                      (pushed away from him or pulled toward him) for HandFollowSeconds, then lets go.
//   E on a locked one: the lever goes half down and stops, the rattle lands on that stop, and it comes back.
//   Shutting:          the hand pushes or pulls the handle at once; the leaf meeting the frame and the latch catching land together.
//   Pulled toward him: the leaf stops where it meets his body (LeafContactDeg), never through him; he steps back with the pull.

#include <algorithm>
#include <cmath>

namespace LyudDoorFeel
{
	/** The lever starts down once the hand is nearly on it, and is down (the latch free) at LatchSeconds. */
	constexpr float LeverStart = 0.07f;
	constexpr float LatchSeconds = 0.26f;
	/** Kept down this long after the latch freed, then back up over LeverBackSeconds. */
	constexpr float LeverHoldSeconds = 0.16f;
	constexpr float LeverBackSeconds = 0.2f;
	/** How far down a lever turns, degrees (a locked one stops at LockedShare of it). */
	constexpr float LeverDownDeg = 36.f;
	constexpr float LockedShare = 0.45f;
	/** A locked door's try: the lever stopped at LockedStop (the rattle lands there), back by LockedEnd. */
	constexpr float LockedStop = 0.17f;
	constexpr float LockedEnd = 0.42f;
	/** From E, how long the hand keeps to the handle (it goes with the leaf into the swing). */
	constexpr float HandFollowSeconds = 0.62f;
	constexpr float HandFollowShutSeconds = 0.42f;
	/** The leaf stops this far short of a body it would meet, degrees. */
	constexpr float ContactMarginDeg = 2.f;

	inline float Clamp01(float X) { return std::min(1.f, std::max(0.f, X)); }
	inline float SmoothStep01(float X) { const float T = Clamp01(X); return T * T * (3.f - 2.f * T); }

	/** Where the leaves stand for an openness (0..1, run at a steady SwingSpeed): a swing starts from the latch softly,
	 *  carries through the middle and settles against its stop or into the frame (FMath::InterpEaseInOut, exponent 1.7). */
	inline float SwingEase(float Openness)
	{
		const float A = Clamp01(Openness);
		return A < 0.5f ? 0.5f * std::pow(2.f * A, 1.7f) : 1.f - 0.5f * std::pow(2.f * (1.f - A), 1.7f);
	}

	/** The openness whose SwingEase is Eased (SwingEase is monotonic: bisection). */
	inline float SwingUnease(float Eased)
	{
		const float E = Clamp01(Eased);
		float Lo = 0.f, Hi = 1.f;
		for (int I = 0; I < 18; ++I)
		{
			const float Mid = 0.5f * (Lo + Hi);
			(SwingEase(Mid) < E ? Lo : Hi) = Mid;
		}
		return 0.5f * (Lo + Hi);
	}

	/** The lever's turn (0 up .. 1 fully down) at T seconds after an opening from shut began. */
	inline float LeverOpening(float T)
	{
		if (T < LatchSeconds)
		{
			return SmoothStep01((T - LeverStart) / (LatchSeconds - LeverStart));
		}
		const float Back = T - LatchSeconds - LeverHoldSeconds;
		return Back <= 0.f ? 1.f : 1.f - SmoothStep01(Back / LeverBackSeconds);
	}

	/** A locked door's lever (0..LockedShare) at T seconds after the try. */
	inline float LeverLocked(float T)
	{
		if (T < LockedStop)
		{
			return LockedShare * SmoothStep01((T - LeverStart * 0.5f) / (LockedStop - LeverStart * 0.5f));
		}
		return LockedShare * (1.f - SmoothStep01((T - LockedStop) / (LockedEnd - LockedStop)));
	}

	/** The lever's whole motion is over (the door may stop ticking for it). */
	inline bool LeverDone(float T, bool bLocked)
	{
		return T >= (bLocked ? LockedEnd : LatchSeconds + LeverHoldSeconds + LeverBackSeconds);
	}

	/**
	 * The angle (degrees from shut) at which a leaf swinging open meets a round body. The body is given in the hinge's
	 * frame: Out its distance out of the wall on the side the leaf swings to, Along its distance from the hinge along the
	 * shut leaf; Radius its body's, LeafLen the leaf's width. Very large when the leaf never meets it (beyond the leaf's
	 * reach, or on the other side of the wall); 0 when it stands against the shut leaf.
	 */
	inline float LeafContactDeg(float Out, float Along, float Radius, float LeafLen)
	{
		const float R = std::sqrt(Out * Out + Along * Along);
		if (Out < -Radius || R > LeafLen + Radius)
		{
			return 1e9f;
		}
		if (R <= Radius)
		{
			return 0.f;
		}
		const float Rad2Deg = 57.2957795f;
		const float Phi = std::atan2(Out, Along) * Rad2Deg;
		if (Phi < -1.f)
		{
			return 1e9f;      // behind the hinge's line: the leaf swings away from it
		}
		return std::max(0.f, Phi - std::asin(std::min(1.f, Radius / R)) * Rad2Deg);
	}

	/**
	 * How far (eased share of the open angle, 0..1) the leaf may open now with a body at ContactDeg: a body still ahead of
	 * the leaf (its contact angle not yet passed, CurrentDeg) stops it a little short of him; a body the leaf has already
	 * passed, or one it overlaps (he walked into the leaf), does not hold it back.
	 */
	inline float OpenCap(float ContactDeg, float CurrentDeg, float OpenDeg)
	{
		if (ContactDeg > 1e8f || OpenDeg <= 0.f || ContactDeg + ContactMarginDeg < CurrentDeg - 0.5f)
		{
			return 1.f;
		}
		return Clamp01((ContactDeg - ContactMarginDeg) / OpenDeg);
	}
}
