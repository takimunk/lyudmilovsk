#pragma once

#include <algorithm>
#include <cmath>

/**
 * How bright an open fire is, for every fire in the game (the North camp's ALyudCampfire, the beach and festival
 * ALyudBonfire), on the game's own light scale: the sun is ALyudSky::SunIlluminance (40 lux) at noon, a town street lamp
 * (1800 lm, ~140 cd at ~4 m) leaves ~9 lux on the paving under it, the full moon 1.1 lux, and after dusk the outdoor
 * exposure opens by up to NightExposureEV + MoonlessExposureEV (3.5 + 1 stops). A fire is a warm pool about as bright as
 * a street lamp's a few metres out, its core hot but its flames still orange (they were 900 cd and 5000 cd, ~110 lux at
 * 2.8 m: three noon suns, before the night's 4.5 stops: the frame burnt out white round the fire).
 *
 * The light is physical (candelas, inverse square): the opened night exposure makes what it lights brighter, as the eye
 * does. The flames' emissive is held back as the exposure opens (EmissiveFor), so a flame reads the same orange at dusk
 * and at midnight and never blows out into a white blob with a halo of bloom.
 *
 * Plain C++ (no engine types): tools/check_fire_light.py reads the numbers here and checks them against the sky's.
 */
namespace LyudFireLight
{
	/** The North camp's fire: six logs in a stone ring, flames to ~0.8 m; the light 0.7 m over the ring. ~9 lux on the
	 *  ground 2.8 m away (a street lamp's pool), ~50 lux on the stones of the ring. */
	constexpr float CampfireCandelas = 75.f;
	constexpr float CampfireLightZ = 70.f;
	constexpr float CampfireRadiusCm = 1200.f;
	/** A bonfire (the festivals', the circles' on the beach): a 1.7 m tipi of ten logs, flames to ~3 m; the light at
	 *  1.6 m. ~11 lux at 5 m, where the people stand round it. */
	constexpr float BonfireCandelas = 300.f;
	constexpr float BonfireLightZ = 160.f;
	constexpr float BonfireRadiusCm = 2200.f;

	/** The flames' and the embers' emissive (the glow material's Intensity) with the exposure at its day value. */
	constexpr float CampfireFlameEmissive = 14.f;
	constexpr float CampfireEmberEmissive = 30.f;
	constexpr float BonfireFlameEmissive = 18.f;
	/** How much of the night's opened exposure the flames give back: 0.8 of each stop (a flame still gains a little). */
	constexpr float NightHoldBack = 0.8f;

	/** The emissive for a base value with the outdoor exposure opened by OpenEV stops (ALyudSky::GetExposureOpenEV). */
	inline float EmissiveFor(float Base, float OpenEV)
	{
		return Base * std::exp2(-NightHoldBack * std::max(OpenEV, 0.f));
	}
}
