#pragma once

// The haze's hue at dawn and dusk (ALyudRainFx::UpdateFog), pure and header-only so tools/sky/foghue can run it
// outside the engine. Before this the height fog's inscatter was a fixed blue-grey times the sky's light at every hour,
// so at sunset a clear orange or pink sky sank at the horizon into a cold grey band, and the sea fog at dawn was grey
// under a golden sky. Now, while the day's sunset look holds (ULyudSunset, its Weight), the haze takes the colour of the
// light that lights it: the low sun's (FLyudSunsetLook::LightTint) while it is up, the afterglow's (CloudAmbientTint) as
// it goes down. Only the hue: the result has luminance 1 (Rec. 709), so the fog is no brighter or darker than before
// and nights (Weight 0) are untouched. Grey (0..1: the cloud or the fog's own thickness) mutes it: a deck or a thick sea
// fog is lit by the grey sky, not the sun. SnowAir (0..1: thick falling snow, ALyudRainFx::UpdateFog's whiteout share)
// takes it away too: a blizzard's whiteout is the sky's blue light scattered among the flakes and stays blue at dusk,
// while a clear winter sunset still warms the haze.
namespace LyudFogHue
{
	struct FRGB3
	{
		float R = 1.f, G = 1.f, B = 1.f;
	};

	inline float Clamp01(float X) { return X < 0.f ? 0.f : X > 1.f ? 1.f : X; }

	inline FRGB3 DuskHue(const FRGB3& LightTint, const FRGB3& Afterglow, float Weight, float SunAltDeg, float Grey, float SnowAir = 0.f)
	{
		// the sun's own light while it is above about -1 degree, the afterglow from there to -6
		const float After = Clamp01((1.f - SunAltDeg) / 5.f);
		FRGB3 H{ LightTint.R + (Afterglow.R - LightTint.R) * After, LightTint.G + (Afterglow.G - LightTint.G) * After,
			LightTint.B + (Afterglow.B - LightTint.B) * After };
		const float Lum = 0.2126f * H.R + 0.7152f * H.G + 0.0722f * H.B;
		if (Lum < 1e-4f) return FRGB3{};
		// no channel more than 1.6x the luminance: a red sun lighting the haze is orange-pink, never a red wall
		H.R = H.R / Lum < 1.6f ? H.R / Lum : 1.6f;
		H.G = H.G / Lum < 1.6f ? H.G / Lum : 1.6f;
		H.B = H.B / Lum < 1.6f ? H.B / Lum : 1.6f;
		// past -5 degrees the haze is lit by the deepening blue sky, no longer by the glow low in the west: gone by -8
		const float Deep = Clamp01((SunAltDeg + 8.f) / 3.f);
		const float K = 0.75f * Clamp01(Weight) * Deep * Deep * (3.f - 2.f * Deep) * (1.f - 0.75f * Clamp01(Grey)) * (1.f - Clamp01(SnowAir));
		FRGB3 Out{ 1.f + (H.R - 1.f) * K, 1.f + (H.G - 1.f) * K, 1.f + (H.B - 1.f) * K };
		// luminance back to exactly 1 after the mix
		const float L2 = 0.2126f * Out.R + 0.7152f * Out.G + 0.0722f * Out.B;
		Out.R /= L2;
		Out.G /= L2;
		Out.B /= L2;
		return Out;
	}
}
