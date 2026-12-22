// The haze's hue at dawn and dusk outside the engine (tools/sky/foghue/run.sh): Private/Weather/FogHue.h fed by the
// sunset model (SunsetModel.cpp) as ALyudRainFx::UpdateFog feeds it from ULyudSunset. Checks: luminance kept (the fog no
// brighter or darker), neutral outside the sunset's band, no jump from one tenth of a degree to the next, a thick
// deck mutes it. Writes a picture: one band per kind of sunset, the sun from 11 degrees up to 9 down left to right;
// in each band the old fixed blue-grey haze above, the new hue below (both at the same luminance).
#include "Sky/SunsetModel.h"
#include "Weather/FogHue.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace LyudSunset;

namespace
{
	int Failures = 0;
	void Check(bool bOk, const char* What, double Value)
	{
		std::printf("%s %-60s %.4f\n", bOk ? "ok  " : "FAIL", What, Value);
		Failures += bOk ? 0 : 1;
	}
	float Lum(const LyudFogHue::FRGB3& C) { return 0.2126f * C.R + 0.7152f * C.G + 0.0722f * C.B; }
	// LyudSunset.cpp: the clouds' ambient hue (brightest channel 1), in through the afterglow
	LyudFogHue::FRGB3 Afterglow(const FDayProfile& P, const FLook& L, float Alt)
	{
		const float Peak = std::fmax(L.CloudTint.R, std::fmax(L.CloudTint.G, L.CloudTint.B));
		LyudFogHue::FRGB3 Hue{ L.CloudTint.R / Peak, L.CloudTint.G / Peak, L.CloudTint.B / Peak };
		const float After = LyudFogHue::Clamp01((3.f - Alt) / 6.f);
		const float K = LyudFogHue::Clamp01(L.Weight * After * (0.45f + 0.55f * P.Afterglow));
		return { 1.f + (Hue.R - 1.f) * K, 1.f + (Hue.G - 1.f) * K, 1.f + (Hue.B - 1.f) * K };
	}
	unsigned char Srgb(float L)
	{
		L = L < 0 ? 0 : L > 1 ? 1 : L;
		const float S = L <= 0.0031308f ? 12.92f * L : 1.055f * std::pow(L, 1.f / 2.4f) - 0.055f;
		return (unsigned char)(S * 255.f + 0.5f);
	}
}

int main(int Argc, char** Argv)
{
	const char* Path = Argc > 1 ? Argv[1] : "Saved/FogHue/foghue.ppm";
	const int Kinds = 7, Cols = 201, CellW = 4, BandH = 60, Gap = 8;
	const int W = Cols * CellW, H = Kinds * (BandH + Gap);
	std::vector<unsigned char> Img((size_t)W * H * 3, 30);
	const LyudFogHue::FRGB3 Old{ 0.6f, 0.7f, 0.88f };
	float WorstLum = 0.f, WorstStep = 0.f, Strongest = 0.f;
	for (int K = 0; K < Kinds; K++)
	{
		const FDayProfile P = Profile(7u, 9500 + K, false, 7, K);
		FAir Air;
		LyudFogHue::FRGB3 Prev{};
		for (int C = 0; C < Cols; C++)
		{
			const float Alt = 11.f - C * 0.1f;
			const FLook L = Look(P, Air, Alt);
			const LyudFogHue::FRGB3 Hue = DuskHue({ L.LightTint.R, L.LightTint.G, L.LightTint.B }, Afterglow(P, L, Alt), L.Weight, Alt, 0.f);
			WorstLum = std::fmax(WorstLum, std::fabs(Lum(Hue) - 1.f));
			if (C > 0) { const float St = std::fabs(Hue.R - Prev.R) + std::fabs(Hue.G - Prev.G) + std::fabs(Hue.B - Prev.B); if (St > WorstStep && Argc > 2) std::printf("  step %.4f kind %d at %.1f deg\n", St, K, Alt); WorstStep = std::fmax(WorstStep, St); }
			Strongest = std::fmax(Strongest, std::fabs(Hue.R - 1.f) + std::fabs(Hue.B - 1.f));
			Prev = Hue;
			const float Ol = Lum(Old);
			const LyudFogHue::FRGB3 New{ Old.R * Hue.R, Old.G * Hue.G, Old.B * Hue.B };
			const float Nl = Lum(New);
			for (int Y = 0; Y < BandH; Y++)
			{
				for (int X = 0; X < CellW; X++)
				{
					const bool bTop = Y < BandH / 2;
					const float S = 0.55f / (bTop ? Ol : Nl);
					const LyudFogHue::FRGB3 Px = bTop ? Old : New;
					unsigned char* D = &Img[((size_t)(K * (BandH + Gap) + Y) * W + C * CellW + X) * 3];
					D[0] = Srgb(Px.R * S); D[1] = Srgb(Px.G * S); D[2] = Srgb(Px.B * S);
				}
			}
		}
		std::printf("%-10s (kind %d) hue at 2 degrees up: %.2f %.2f %.2f\n", KindName(P.Kind), K,
			DuskHue({ Look(P, Air, 2.f).LightTint.R, Look(P, Air, 2.f).LightTint.G, Look(P, Air, 2.f).LightTint.B }, Afterglow(P, Look(P, Air, 2.f), 2.f), Look(P, Air, 2.f).Weight, 2.f, 0.f).R,
			DuskHue({ Look(P, Air, 2.f).LightTint.R, Look(P, Air, 2.f).LightTint.G, Look(P, Air, 2.f).LightTint.B }, Afterglow(P, Look(P, Air, 2.f), 2.f), Look(P, Air, 2.f).Weight, 2.f, 0.f).G,
			DuskHue({ Look(P, Air, 2.f).LightTint.R, Look(P, Air, 2.f).LightTint.G, Look(P, Air, 2.f).LightTint.B }, Afterglow(P, Look(P, Air, 2.f), 2.f), Look(P, Air, 2.f).Weight, 2.f, 0.f).B);
	}
	Check(WorstLum < 1e-4f, "the hue keeps the haze's luminance (worst |lum - 1|)", WorstLum);
	// (the sunset model's own cloud glow moves up to ~0.07 per 0.1 degree round -6, where the afterglow fades: ~30 s of
	// the clock at speed 1; the haze follows it no faster)
	Check(WorstStep < 0.08f, "no jump between 0.1 degree steps (worst RGB change)", WorstStep);
	Check(Strongest > 0.15f, "it does something at sunset (strongest R+B departure)", Strongest);
	const LyudFogHue::FRGB3 Off = LyudFogHue::DuskHue({ 1.f, 0.5f, 0.2f }, { 1.f, 0.6f, 0.7f }, 0.f, 2.f, 0.f);
	Check(std::fabs(Off.R - 1.f) + std::fabs(Off.G - 1.f) + std::fabs(Off.B - 1.f) < 1e-5f, "neutral outside the band (weight 0)", Off.R);
	const LyudFogHue::FRGB3 Deck = LyudFogHue::DuskHue({ 1.f, 0.5f, 0.2f }, { 1.f, 0.6f, 0.7f }, 1.f, 2.f, 1.f);
	const LyudFogHue::FRGB3 Clear = LyudFogHue::DuskHue({ 1.f, 0.5f, 0.2f }, { 1.f, 0.6f, 0.7f }, 1.f, 2.f, 0.f);
	Check(Deck.R - 1.f < 0.35f * (Clear.R - 1.f), "a thick deck mutes it to a quarter", (Deck.R - 1.f) / (Clear.R - 1.f));
	// the blizzard's whiteout keeps its blue at dusk (UpdateFog's SnowAir); half a whiteout half the warmth; none, all of it
	const LyudFogHue::FRGB3 Blizzard = LyudFogHue::DuskHue({ 1.f, 0.5f, 0.2f }, { 1.f, 0.6f, 0.7f }, 1.f, 2.f, 0.f, 1.f);
	Check(std::fabs(Blizzard.R - 1.f) + std::fabs(Blizzard.G - 1.f) + std::fabs(Blizzard.B - 1.f) < 1e-5f, "a whiteout is left its own blue at dusk", Blizzard.R);
	const LyudFogHue::FRGB3 Flurry = LyudFogHue::DuskHue({ 1.f, 0.5f, 0.2f }, { 1.f, 0.6f, 0.7f }, 1.f, 2.f, 0.f, 0.5f);
	Check(Flurry.R - 1.f > 0.3f * (Clear.R - 1.f) && Flurry.R - 1.f < 0.7f * (Clear.R - 1.f), "half a whiteout, about half the warmth", (Flurry.R - 1.f) / (Clear.R - 1.f));
	const LyudFogHue::FRGB3 ClearSnow = LyudFogHue::DuskHue({ 1.f, 0.5f, 0.2f }, { 1.f, 0.6f, 0.7f }, 1.f, 2.f, 0.f, 0.f);
	Check(std::fabs(ClearSnow.R - Clear.R) < 1e-6f, "a clear winter sunset still warms the haze", ClearSnow.R);
	FILE* F = std::fopen(Path, "wb");
	if (F)
	{
		std::fprintf(F, "P6\n%d %d\n255\n", W, H);
		std::fwrite(Img.data(), 1, Img.size(), F);
		std::fclose(F);
	}
	std::printf("%s\n%s\n", Path, Failures ? "FAILED" : "all ok");
	return Failures ? 1 : 0;
}
