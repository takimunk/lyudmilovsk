#pragma once

#include "CoreMinimal.h"

/** Small easing helpers shared by the game code. A named namespace, so unity builds never see two helpers of one name. */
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
}
