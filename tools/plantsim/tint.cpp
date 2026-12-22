// A wood's far trees through the leaf fall, before and after the per-tree colours (tools/plantsim/run.sh tint <out.ppm>).
// The material's HLSL (unreal/scripts/leaf_tint.py TINT_HLSL) is compiled here as C++ (run.sh writes tint_hlsl.inc from it),
// fed by PlantModel::FarColours as UTreeBakeCache::ApplyColours feeds it.
//   left  (main): every tree of a kind the bake's colour, Season.Colour[1], set when the kind was baked (every 14 days)
//   right (now):  FarColours every quarter day, each tree its own place between Early and Late, its hue, its cards thinning
// Rows: days 250..326 every 4; each row 3 seeds x 12 trees of a kind. Also checks the defaults give the old colour.
#include "CoreMinimal.h"
#include "Plants/PlantModel.h"
#include "Plants/PlantSpecies.h"
#include "Plants/GrassSpecies.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace TintHlsl
{
	struct float2 { float x, y; };
	struct float3
	{
		float x, y, z;
		float3() : x(0), y(0), z(0) {}
		float3(float a, float b, float c) : x(a), y(b), z(c) {}
		float3 rgb() const { return *this; }
		float2 xy() const { return { x, y }; }
		float3 yzx() const { return { y, z, x }; }
		float3& operator+=(float v) { x += v; y += v; z += v; return *this; }
		float3& operator*=(const float3& o) { x *= o.x; y *= o.y; z *= o.z; return *this; }
	};
	static float2 operator*(float2 a, float s) { return { a.x * s, a.y * s }; }
	static float3 operator*(float3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
	static float3 operator+(float3 a, float s) { return { a.x + s, a.y + s, a.z + s }; }
	static float3 operator+(float3 a, float3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
	static float3 operator-(float3 a, float3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	static float frac(float v) { return v - std::floor(v); }
	static float3 frac(float3 v) { return { frac(v.x), frac(v.y), frac(v.z) }; }
	static float2 floor(float2 v) { return { std::floor(v.x), std::floor(v.y) }; }
	static float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	static float saturate(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
	static float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
	static float lerp(float a, float b, float t) { return a + (b - a) * t; }
	struct float4
	{
		float x, y, z, w;
		float3 rgb() const { return float3(x, y, z); }
	};
	static float3& operator*=(float3& a, float s) { a.x *= s; a.y *= s; a.z *= s; return a; }
	static float max(float a, float b) { return a > b ? a : b; }

	static float3 GrassColour(float4 GB, float4 GT, float4 DB, float4 DT, float4 VC, float Dryness, float D0, float Summer, float Snow, float4 Wx, float& Rough)
	{
#include "grass_hlsl.inc"
	}

	static float3 Tint(float3 Color, float3 Early, float3 Late, float Rnd, float3 O, float PerTree, float Spread, float Variety, float Thin, float& Shade, float& Keep)
	{
#include "tint_hlsl.inc"
	}
}

namespace
{
	using TintHlsl::float3;
	float3 F3(const FLinearColor& C) { return float3(C.R, C.G, C.B); }
	unsigned char Srgb(float L)
	{
		L = L < 0 ? 0 : L > 1 ? 1 : L;
		const float S = L <= 0.0031308f ? 12.92f * L : 1.055f * std::pow(L, 1.f / 2.4f) - 0.055f;
		return (unsigned char)(S * 255.f + 0.5f);
	}
	float Left(const FPlantSeason& Sn)
	{
		float On = 0.f;
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++) On += 1.f - Sn.Fallen[K];
		return On / FPlantSeason::NumBuckets;
	}
}

int TintMain(int Argc, char** Argv)
{
	const char* Path = Argc > 1 ? Argv[1] : "Saved/PlantSim/tint.ppm";
	const char* Names[] = { "SilverBirch", "Aspen", "Maple", "SwampWhiteOak", "Rowan", "BlackAlder" };
	const int32 NS = 6, Trees = 36, Cell = 14, Gap = 24, Days0 = 250, Days1 = 326, DayStep = 4;
	const int32 Rows = (Days1 - Days0) / DayStep + 1;
	const int32 PanelW = Trees * Cell, W = PanelW * 2 + Gap, H = NS * (Rows * Cell + Gap);
	std::vector<unsigned char> Img((size_t)W * H * 3, 235);
	int32 Failed = 0;
	for (int32 Si = 0; Si < NS; Si++)
	{
		const FPlantSpecies* S = PlantSpeciesLibrary::Find(FName(Names[Si]));
		if (!S) { std::printf("no species %s\n", Names[Si]); Failed++; continue; }
		// the defaults (PerTree, Spread, Variety, Thin 0) must give the old colour and shade
		{
			float Shade = 0, Keep = 0;
			const float3 C = TintHlsl::Tint(float3(0.3f, 0.2f, 0.1f), float3(1, 0, 0), float3(0, 1, 0), 0.25f, float3(123456.f, -98765.f, 0), 0, 0, 0, 0, Shade, Keep);
			if (std::fabs(C.x - 0.3f) + std::fabs(C.y - 0.2f) + std::fabs(C.z - 0.1f) > 1e-6f || std::fabs(Shade - 0.9f) > 1e-6f || Keep != 1.f)
			{
				std::printf("FAIL defaults change the colour\n");
				Failed++;
			}
		}
		float WorstStep = 0.f;
		for (int32 R = 0; R < Rows; R++)
		{
			const float Day = (float)(Days0 + R * DayStep);
			const float BakeDay = std::floor(Day / 14.f) * 14.f;
			for (int32 T = 0; T < Trees; T++)
			{
				const uint32 Seed = (uint32)(T % 3) * 977u + 1u + (uint32)Si * 31u;
				// trees on a jittered 4.5 m grid, cm (as AProceduralForest scatters them)
				const float3 O(150000.f + (T % 6) * 450.f + PlantModel::Hash01(7u, T, 1) * 150.f, -80000.f + (T / 6) * 450.f + PlantModel::Hash01(7u, T, 2) * 150.f, 1200.f);
				const float Rnd = PlantModel::Hash01(11u, T);
				// main: the kind's bake colour from its bake day
				const FPlantSeason Old = PlantModel::Season(*S, Seed, BakeDay);
				const float3 OldC = F3(Old.Colour[1]) * (0.8f + 0.4f * Rnd);
				const float OldLeft = Left(Old);
				const PlantModel::FFarColours FC = PlantModel::FarColours(*S, Seed, Day, BakeDay);
				float Shade = 0, Keep = 0;
				const float3 NewC = TintHlsl::Tint(F3(FC.Crown), F3(FC.Early), F3(FC.Late), Rnd, O, 1.f, 1.f, FC.Variety, FC.Thin, Shade, Keep) * Shade;
				const float NewLeft = OldLeft * Keep;
				// a quarter day later: no tree may jump (the colours follow the date)
				const PlantModel::FFarColours FC2 = PlantModel::FarColours(*S, Seed, Day + 0.25f, BakeDay);
				float Shade2 = 0, Keep2 = 0;
				const float3 NewC2 = TintHlsl::Tint(F3(FC2.Crown), F3(FC2.Early), F3(FC2.Late), Rnd, O, 1.f, 1.f, FC2.Variety, FC2.Thin, Shade2, Keep2) * Shade2;
				WorstStep = std::max(WorstStep, std::fabs(NewC2.x - NewC.x) + std::fabs(NewC2.y - NewC.y) + std::fabs(NewC2.z - NewC.z));
				const float3 Bark(0.09f, 0.085f, 0.08f);
				const float3 A = TintHlsl::lerp(Bark, OldC, OldLeft), B = TintHlsl::lerp(Bark, NewC, NewLeft);
				for (int32 Py = 1; Py < Cell - 1; Py++)
				{
					for (int32 Px = 1; Px < Cell - 1; Px++)
					{
						const int32 Y = Si * (Rows * Cell + Gap) + R * Cell + Py;
						for (int32 Side = 0; Side < 2; Side++)
						{
							const float3 C = Side ? B : A;
							const int32 X = Side * (PanelW + Gap) + T * Cell + Px;
							unsigned char* P = &Img[((size_t)Y * W + X) * 3];
							P[0] = Srgb(C.x * 1.6f); P[1] = Srgb(C.y * 1.6f); P[2] = Srgb(C.z * 1.6f);
						}
					}
				}
			}
		}
		std::printf("%-14s worst change of a tree's colour in a quarter day: %.4f%s\n", Names[Si], WorstStep, WorstStep > 0.02f ? "  FAIL" : "");
		if (WorstStep > 0.02f) Failed++;
	}
	FILE* F = std::fopen(Path, "wb");
	if (!F) return 1;
	std::fprintf(F, "P6\n%d %d\n255\n", W, H);
	std::fwrite(Img.data(), 1, Img.size(), F);
	std::fclose(F);
	std::printf("%s: %d species x days %d..%d, left main, right per-tree colours\n", Path, NS, Days0, Days1);
	return Failed ? 1 : 0;
}

// A meadow from above (MeadowGrass, 48 x 32 m, a tuft every 20 cm): days through the year, then the weather.
int GrassMain(int Argc, char** Argv)
{
	using TintHlsl::float4;
	const char* Path = Argc > 1 ? Argv[1] : "Saved/PlantSim/grass.ppm";
	const FGrassSpecies* G = GrassSpeciesLibrary::Find(FName("MeadowGrass"));
	if (!G) { std::printf("no MeadowGrass\n"); return 1; }
	struct FPanel { float Day; float Wet, Rime, Drought; const char* Name; };
	const FPanel Panels[] = { { 110, 0, 0, 0, "day 110 green-up" }, { 130, 0, 0, 0, "day 130" }, { 175, 0, 0, 0, "day 175 June" },
		{ 222, 0, 0, 0, "day 222 August" }, { 222, 0, 0, 1, "day 222 + dry spell" }, { 222, 1, 0, 0, "day 222 in rain" },
		{ 270, 0, 0, 0, "day 270" }, { 290, 0, 0, 0, "day 290" }, { 290, 0, 1, 0, "day 290 hoar frost" } };
	const int32 NP = 9, PW = 240, PH = 160, Gap = 10, Cols = 3;
	const int32 W = Cols * PW + (Cols - 1) * Gap, H = (NP / Cols) * PH + (NP / Cols - 1) * Gap;
	std::vector<unsigned char> Img((size_t)W * H * 3, 235);
	auto F4 = [](const FLinearColor& C) { return float4{ C.R, C.G, C.B, 1.f }; };
	for (int32 Pi = 0; Pi < NP; Pi++)
	{
		const FPanel& P = Panels[Pi];
		// AProceduralGrass::ApplySeason
		using PlantModel::SmoothStep;
		const float Day = P.Day;
		const float Green = SmoothStep(G->GreenUpStart, G->GreenUpFull, Day) * (1.f - SmoothStep(G->YellowStart, G->YellowFull, Day));
		const float Summer = 0.3f * SmoothStep(192.f, 215.f, Day) * (1.f - SmoothStep(238.f, 262.f, Day));
		const int32 Ox = (Pi % Cols) * (PW + Gap), Oy = (Pi / Cols) * (PH + Gap);
		for (int32 Y = 0; Y < PH; Y++)
		{
			for (int32 X = 0; X < PW; X++)
			{
				const float Wx = 51000.f + X * 20.f, Wy = -23000.f + Y * 20.f;
				const float D0 = std::fmin(1.f, std::fmax(0.f, 0.7f * PlantModel::GrassDryPatch(Wx, Wy) + 0.3f * PlantModel::Hash01(3u, X, Y, 7)));
				// seen from above: mostly the upper blades
				const float4 VC{ 0.55f + 0.45f * PlantModel::Hash01(5u, X, Y), PlantModel::Hash01(6u, X, Y), 0.f, 0.f };
				float Rough = 0.f;
				const float3 C = TintHlsl::GrassColour(F4(G->GreenBase), F4(G->GreenTip), F4(G->DryBase), F4(G->DryTip), VC, 1.f - Green, D0, Summer, 0.f,
					float4{ P.Wet, P.Rime, P.Drought, 0.f }, Rough);
				unsigned char* Px = &Img[((size_t)(Oy + Y) * W + Ox + X) * 3];
				Px[0] = Srgb(C.x * 1.8f); Px[1] = Srgb(C.y * 1.8f); Px[2] = Srgb(C.z * 1.8f);
			}
		}
		std::printf("panel %d: %s\n", Pi, P.Name);
	}
	FILE* F = std::fopen(Path, "wb");
	if (!F) return 1;
	std::fprintf(F, "P6\n%d %d\n255\n", W, H);
	std::fwrite(Img.data(), 1, Img.size(), F);
	std::fclose(F);
	return 0;
}
