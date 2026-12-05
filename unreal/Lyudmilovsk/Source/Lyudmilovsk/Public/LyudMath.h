#pragma once

#include "CoreMinimal.h"

/** Small easing and clock helpers shared by the game code. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudMath
{
	/** Smooth 0..1 ease of T (clamped to 0..1 first), by FMath::SmoothStep. */
	inline float Ease(float T)
	{
		return FMath::SmoothStep(0.f, 1.f, FMath::Clamp(T, 0.f, 1.f));
	}

	/** Smoothstep of T clamped to 0..1: 3T^2 - 2T^3. */
	inline float Smooth01(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	/** Smoothstep of X from E0 to E1 (clamped to 0..1, E1 < E0 runs it backwards): 3T^2 - 2T^3. */
	inline float SmoothRange(float E0, float E1, float X)
	{
		const float T = FMath::Clamp((X - E0) / (E1 - E0), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	/** A 32-bit integer hash (lowbias32: two multiply-xorshift rounds). */
	inline uint32 Hash32(uint32 X)
	{
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return X;
	}

	/** The time of day of T in hours, with its minutes and seconds (0..24). */
	inline float DayHour(const FDateTime& T)
	{
		return T.GetHour() + T.GetMinute() / 60.f + T.GetSecond() / 3600.f;
	}

	/** Days since 1970-01-01 of T's date (the letters', friends' and garden's calendar: the same numbers). */
	inline int32 DaysOf(const FDateTime& T)
	{
		return (int32)((T.GetDate() - FDateTime(1970, 1, 1)).GetTotalDays());
	}
}
