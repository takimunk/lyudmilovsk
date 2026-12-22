#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;

/**
 * Smooth motion of everything that walks, runs and flies (people, animals, birds): the bodies follow their
 * simulations through critically damped springs instead of being set onto them, so a corner is rounded, a start
 * and a stop take a moment, a kerb is a short ramp and a turn has a beginning and an end. docs/people.md "Motion".
 * Console: lyud.Anim.Smooth 0 switches all of it off (the bodies sit exactly on their simulations, as they did).
 */
namespace LyudMotion
{
	/** lyud.Anim.Smooth (any thread). */
	LYUDMILOVSK_API bool Smooth();

	/** lyud.Anim.RateScale (scalability, View distance; game thread): how far out the people's and animals' skeletons
	 *  are still posed every frame, as a share of the townsfolk's own bands (1 at High and up, 0.5 at Low). */
	LYUDMILOVSK_API float AnimRateScale();

	/** lyud.Anim.InterpRate (scalability, View distance; game thread): the update-rate bands interpolate the frames between
	 *  evaluations for a body posed every Nth frame while N is below this (4 at every level today: all bands). */
	LYUDMILOVSK_API int32 AnimInterpRate();

	/** A body's animation update rate by distance (the engine's update rate optimisations, the frames between
	 *  interpolated): every frame within ~20 m, every second to ~45 m, every third beyond, those distances x
	 *  AnimRateScale (for a person's size: a smaller body steps down nearer). bAlways (the townsfolk): so at every level;
	 *  otherwise (the named people, cats and dogs) only below 1, and every frame again once the level is back at 1.
	 *  Only writes the component's settings (no render state): call it when a body is made and when the scale changes. */
	LYUDMILOVSK_API void ApplyAnimRate(USkeletalMeshComponent* Mesh, bool bAlways);

	/** lyud.Camera.Motion (game thread), the Settings page's "Camera motion": 1 full, 0.5 reduced, 0 off. Every bob, dip,
	 *  sway and shake laid over the player's view is scaled by it (the hero's steps, landings and rungs, the skates' sway,
	 *  the dinghy's heel, the motor ship's roll, the cabin's shake); eases of the view onto a thing (a telescope, an
	 *  instrument, a dish) are not motion and keep their pace. docs/audits/hero_camera_feel_1222.md. */
	LYUDMILOVSK_API float CameraMotion();

	/** One step of a critically damped spring from Cur toward Target (Game Programming Gems 4, 1.10): never overshoots,
	 *  lags a target moving at a steady speed by speed x SmoothTime. Vel is the spring's own state. */
	template <typename T>
	T Damp(const T& Cur, const T& Target, T& Vel, float SmoothTime, float Dt)
	{
		if (SmoothTime <= 1e-4f || Dt <= 0.f)
		{
			return Dt <= 0.f ? Cur : Target;
		}
		const float Omega = 2.f / SmoothTime;
		const float X = Omega * Dt;
		const float Exp = 1.f / (1.f + X + 0.48f * X * X + 0.235f * X * X * X);
		const T Change = Cur - Target;
		const T Temp = (Vel + Change * Omega) * Dt;
		Vel = (Vel - Temp * Omega) * Exp;
		return Target + (Change + Temp) * Exp;
	}

	/** The same for an angle in degrees (the short way round); the result is not wrapped. */
	inline float DampAngle(float Cur, float Target, float& Vel, float SmoothTime, float Dt)
	{
		return Damp(Cur, Cur + FMath::FindDeltaAngleDegrees(Cur, Target), Vel, SmoothTime, Dt);
	}
}
