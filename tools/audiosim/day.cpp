// Whole days at five places of the town and the coast, through every kind of weather (tools/audiosim/run.sh day):
// the weather engine's real days (WeatherModel.h, the game's seed), the wind at the ear, the sea's waves and tide, the
// sun, and the soundscape's rules of the day (Private/Audio/SoundscapeDay.h, the same code the game runs) set the bed
// (AmbienceDSP) every half hour; each layer's level is measured, with the town's far murmur and the far one-shots'
// rates beside it. "Old" columns are the rules as they were before round 3 of the sound polish
// (docs/audits/sound_polish_1222.md), kept here to compare.
//   run.sh day                   every place on every chosen day: tables, Saved/AudioSim/day.csv
//   run.sh day <place> <day>     one (places: club_cliff promenade town_street pier_head forest_edge; days: below)
//   run.sh walk                  from the club's cliff top down the stair to the waterline: the surf as it was and now
//   run.sh outdoor [place]        round 4 (docs/audits/sound_places_1222.md "Outdoors"): the promenade, the town's beach, the
//                                pier, the market, the Aton coast, the wood at 9, 13, 20 and 0:30 h through six kinds of day:
//                                the bed, its loudest layer, the murmur, crickets, crowds, the steps' ground, the music's mood
// DayTest() (part of run.sh test) checks the rules over a whole year without rendering.
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Audio/AmbienceDSP.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Audio/SoundscapeDay.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Weather/RainModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Weather/WeatherModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Weather/WindModel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace LyudAudio;

namespace DaySim
{
	constexpr float SR = 48000.f;
	constexpr int Buf = 512;
	constexpr float TownX = -330.f, TownY = 900.f;     // the town's centre, map metres (docs/world_map.md)
	constexpr float CoastX = 140.f;                    // the high-water line runs north-south here; the sea is west (+X)
	constexpr float MayakX = 90.f, MayakY = -420.f, MayakZ = 60.f;
	// the town's far murmur: town_far_01 measures -24.6 LUFS (tools/audio_levels.py), played at 0.18 of the ambience
	constexpr float TownLufs = -24.6f, TownGain = 0.18f;

	struct FPlace
	{
		const char* Name;
		float X, Y, Z;          // map metres; Z over the high-water datum
		float Exposure;         // the wind at the ear against open ground (the cliff's lift, a sheltered street)
		float Leafy, Conifer;   // crowns round
		// underfoot (SoundscapeDay.h GroundOf): something built and what (-1 paving), else the terrain's masks there
		bool bBuilt = false;
		int BuiltAs = -1;
		float Forest = 0.f, Grass = 0.f, Dune = 0.f;
	};

	const FPlace Places[] = {
		{ "club_cliff", 85.f, 30.f, 43.f, 1.15f, 0.15f, 0.35f, false, -1, 0.f, 0.6f, 0.f },
		{ "promenade", 125.f, 900.f, 3.f, 1.f, 0.15f, 0.f, true, GroundPaving },
		{ "town_street", -450.f, 1000.f, 6.f, 0.45f, 0.6f, 0.05f, true, -1 },
		{ "pier_head", 300.f, 905.f, 4.f, 1.25f, 0.f, 0.f, true, -1 },
		{ "forest_edge", -150.f, -120.f, 61.f, 0.55f, 0.35f, 0.9f, false, -1, 0.6f, 0.1f, 0.f },
		// round 4 (docs/audits/sound_places_1222.md "Outdoors"): the Aton coast, the market, deep in the upland's wood,
		// the town's beach below the promenade
		{ "brook_bridge", -207.f, 323.f, 6.8f, 0.6f, 0.7f, 0.f, true, GroundBoards },
		{ "boardwalk", 10.f, 260.f, 4.8f, 0.9f, 0.1f, 0.f, true, GroundBoards },
		{ "brook_mouth", 118.f, 247.f, 1.2f, 1.1f, 0.f, 0.05f, false, -1, 0.f, 0.05f, 0.f },
		{ "belvedere", 27.f, 190.f, 12.f, 1.1f, 0.2f, 0.3f, false, -1, 0.f, 0.55f, 0.f },
		{ "market", -65.f, 858.f, 7.f, 0.5f, 0.3f, 0.f, true, -1 },
		{ "forest_deep", -350.f, -350.f, 61.f, 0.3f, 0.15f, 1.f, false, -1, 0.9f, 0.f, 0.f },
		{ "town_beach", 150.f, 1000.f, 1.f, 1.1f, 0.f, 0.f, false, -1, 0.f, 0.f, 0.f },
		// docs/audits/sound_places_1223.md: the places of the map (Content/UI/map.json) the rounds before did not walk:
		// Akademgorodok's lanes, the Sun Square, the cliff's lookout and the Mayak lighthouse on the south coast, the old
		// orchard and the spring's ravine in the upland's edge (heights over the datum from the club's door at 43 m)
		{ "academ", -240.f, 625.f, 20.f, 0.5f, 0.5f, 0.15f, true, -1 },
		{ "square", 16.3f, 905.f, 7.f, 0.6f, 0.25f, 0.f, true, GroundPaving },
		{ "cliff_lookout", 83.8f, -236.f, 45.f, 1.25f, 0.f, 0.15f, false, -1, 0.f, 0.7f, 0.f },
		{ "mayak", 105.f, -426.f, 58.f, 1.3f, 0.f, 0.f, true, GroundPaving },
		{ "old_orchard", -372.f, 196.f, 10.f, 0.55f, 0.8f, 0.05f, false, -1, 0.f, 0.8f, 0.f },
		{ "spring_ravine", -584.f, 104.f, 15.f, 0.35f, 0.5f, 0.5f, false, -1, 0.8f, 0.f, 0.f },
	};

	/** The tide: the water's level against the datum, m (0 high .. -3 at an average low; 12.42 h). */
	float TideLevel(double Hours)
	{
		return -1.5f + 1.5f * float(std::cos(2.0 * 3.14159265358979 * (Hours - 3.0) / 12.42));
	}

	/** The straight coast: the tidal flat 1:80 for 350 m off the high-water line, then 6%; depth of water at map X, m. */
	float DepthAt(float X, float Level)
	{
		const float Off = X - CoastX;
		const float Bed = Off <= 0.f ? -Off * 0.5f : (Off < 350.f ? -Off / 80.f : -350.f / 80.f - (Off - 350.f) * 0.06f);
		return Level - Bed;
	}

	/** The search as the game did it before: the first ring with water, its radius, the first ray of it that hit. */
	bool OldShore(float X, float Y, float Level, float& OutX, float& OutY)
	{
		static const float Rings[] = { 3.f, 6.f, 12.f, 24.f, 48.f, 96.f, 192.f, 384.f, 768.f, 1536.f, 2560.f };
		float Best = 1e9f;
		for (float R : Rings)
		{
			if (R > Best)
			{
				break;
			}
			const int N = R < 50.f ? 16 : 32;
			for (int K = 0; K < N; K++)
			{
				const float A = 2.f * Pi * K / N;
				const float Px = X + std::cos(A) * R, Py = Y + std::sin(A) * R;
				if (DepthAt(Px, Level) > 0.2f)
				{
					const float D = std::sqrt((Px - X) * (Px - X) + (Py - Y) * (Py - Y));
					if (D < Best)
					{
						Best = D;
						OutX = Px;
						OutY = Py;
					}
				}
			}
		}
		return Best < 1e8f;
	}

	/** As UpdateSurf does it: the nearest water deeper than 20 cm; standing over water (a pier), where it shoals under
	 *  1.3 of the waves' height toward the beach (they break there). */
	bool NewShore(float X, float Y, float Level, float& OutX, float& OutY, float Hs = 0.f, bool* bOutOver = nullptr)
	{
		// (the game's cm)
		float Sx = 0.f, Sy = 0.f;
		const bool bOver = DepthAt(X, Level) > 0.5f;
		const float Break = std::max(1.3f * Hs, 0.4f);
		if (bOutOver)
		{
			*bOutOver = bOver;
		}
		const bool bHit = bOver ? Day::FindShore(X * 100.f, Y * 100.f, [Level, Break](float Px, float) { return DepthAt(Px / 100.f, Level) < Break; }, Sx, Sy)
			: Day::FindShore(X * 100.f, Y * 100.f, [Level](float Px, float) { return DepthAt(Px / 100.f, Level) > 0.2f; }, Sx, Sy);
		OutX = Sx / 100.f;
		OutY = Sy / 100.f;
		return bHit;
	}

	/** Facing north along the coast: the right ear is east (-X). Pan of a map point -1 left .. 1 right. */
	float PanOf(float X, float Y, float Px, float Py)
	{
		const float Dx = Px - X, Dy = Py - Y, L = std::sqrt(Dx * Dx + Dy * Dy);
		return L > 1e-3f ? -Dx / L : 0.f;
	}

	float Db(float V) { return 20.f * std::log10(std::max(V, 1e-5f)); }

	/** One moment at one place: the bed's inputs, the rules' outputs, old and new. */
	struct FMoment
	{
		LyudWeather::FWeatherState S;
		float Hour = 0.f, Doy = 0.f, Sun = 0.f, Wind10 = 0.f, WindEar = 0.f, Gusty = 0.25f, WindPan = 0.f, Hs = 0.f;
		float SeaDist = 1e9f, SeaDist3 = 1e9f, SurfPan = 0.f, OldSeaDist = 1e9f, TownDist = 0.f;
		Day::FDayInput In;
		int Ground = GroundEarth;
		float Murmur = 0.f, OldMurmur = 0.f, Crickets = 0.f, OldCrickets = 0.f;
		Day::FFarRates Rates, OldRates;
		FAmbienceParams P;
	};

	struct FWorld
	{
		LyudWeather::FChain Chain{ LyudWeather::FClimate() };
		LyudWeather::FSeason Season;
		LyudWeather::FWindParams Wind;
		FWorld() { Wind.Seed = 921; }
	};

	FMoment At(FWorld& W, const FPlace& Pl, double Hours)
	{
		using namespace LyudWeather;
		FMoment M;
		M.S = Full(Hours, W.Chain, W.Season);
		const FWeatherState& S = M.S;
		M.Hour = float(Hours - std::floor(Hours / 24.0) * 24.0);
		M.Doy = float(DayOfYearOf(Hours));
		M.Sun = float(SunElevationDeg(Hours, W.Chain.GetClimate()));
		const FWindState Ws = Regime(Hours, W.Wind);
		M.Wind10 = Ws.Speed;
		M.Gusty = Ws.Gustiness;
		const float Season = Day::LeafSeason(M.Doy);
		const float Trees = std::min(Pl.Leafy * Season + Pl.Conifer, 1.f);
		float Ear = Ws.Speed * HeightFactor(2.f, false) * Pl.Exposure;
		if (Trees > 0.01f)
		{
			Ear = Ear + (Ws.Speed * HeightFactor(25.f, false) * Pl.Exposure * 0.65f - Ear) * Trees;
		}
		M.WindEar = Ear;
		// toward DirX, DirY: from the west (+X) it blows east; facing north the right ear is east (-X)
		M.WindPan = Ws.DirX;
		const FWindState Sea = SeaStateWind(Hours, W.Wind);
		M.Hs = Sea.Speed > 1.5f ? 0.235f * std::pow(Sea.Speed, 0.83f) : 0.05f;
		const float Level = TideLevel(Hours);
		float Sx = 0.f, Sy = 0.f, Ox = 0.f, Oy = 0.f;
		bool bOver = false;
		const bool bShore = NewShore(Pl.X, Pl.Y, Level, Sx, Sy, M.Hs, &bOver);
		OldShore(Pl.X, Pl.Y, Level, Ox, Oy);
		if (bShore)
		{
			M.SeaDist = std::sqrt((Sx - Pl.X) * (Sx - Pl.X) + (Sy - Pl.Y) * (Sy - Pl.Y));
			M.SeaDist3 = std::sqrt(M.SeaDist * M.SeaDist + (Pl.Z - Level) * (Pl.Z - Level));
			M.OldSeaDist = std::sqrt((Ox - Pl.X) * (Ox - Pl.X) + (Oy - Pl.Y) * (Oy - Pl.Y));
			M.SurfPan = PanOf(Pl.X, Pl.Y, Sx, Sy);
		}
		M.TownDist = std::sqrt((Pl.X - TownX) * (Pl.X - TownX) + (Pl.Y - TownY) * (Pl.Y - TownY));

		Day::FDayInput& In = M.In;
		In.Hour = M.Hour;
		In.DayOfYear = M.Doy;
		In.DayIndex = int(std::floor(Hours / 24.0));
		In.SunDeg = M.Sun;
		In.WindEar = M.WindEar;
		In.Rain = S.PrecipRate;
		In.Fog = S.Fog;
		In.TempC = S.TempC;
		In.Outdoors = 1.f;
		In.SeaDistM = M.SeaDist;
		In.SurfHeightM = M.Hs * 0.8f;
		In.OverWater = bOver ? 1.f : 0.f;
		In.TownDistM = M.TownDist;
		In.AcademDistM = std::sqrt((Pl.X + 240.2f) * (Pl.X + 240.2f) + (Pl.Y - 625.f) * (Pl.Y - 625.f));
		In.Canopy = std::min(Pl.Conifer + 0.5f * Pl.Leafy * Season, 1.f);
		M.Murmur = Day::TownMurmur(In);
		M.Crickets = Day::CricketChorus(In);
		M.Rates = Day::FarRates(In);
		// as they were
		M.OldMurmur = Day::Ramp(-4.f, 10.f, M.Sun) * Day::Ramp(80.f, 400.f, M.SeaDist);
		M.OldCrickets = Day::Ramp(155.f, 175.f, M.Doy) * (1.f - Day::Ramp(245.f, 265.f, M.Doy)) * Day::Ramp(2.f, -6.f, M.Sun) * (1.f - Day::Clamp01(S.PrecipRate));
		M.OldRates = M.Rates;
		M.OldRates.Foghorn = M.SeaDist < 3000.f ? 0.5f * Day::Ramp(0.4f, 0.8f, S.Fog) : 0.f;
		M.OldRates.DogFar = 0.7f * Day::Ramp(0.f, -8.f, M.Sun) * (1.f - Day::Ramp(1.f, 5.f, S.PrecipRate));

		// the bed, as UpdateBed and UpdateWeatherVoices set it
		FAmbienceParams& P = M.P;
		P.WindSpeed = M.WindEar;
		P.WindGustiness = std::max(M.Gusty, 0.1f);
		P.WindPan = M.WindPan;
		P.Leaves = Pl.Leafy * Season;
		P.LeafDry = Day::LeafDry(M.Doy);
		P.Needles = Pl.Conifer;
		if (bShore)
		{
			P.SurfHeight = M.Hs * 0.8f;
			P.SurfPeriod = std::min(std::max(2.f + 3.6f * std::sqrt(M.Hs), 2.5f), 10.f);
			P.SurfDistance = M.SeaDist3;
			P.SurfPan = M.SurfPan;
			P.RainWater = bOver ? 1.f : Day::Clamp01(1.f - (M.SeaDist - 3.f) / 25.f) * 0.6f;
			P.OverWater = bOver ? 1.f : 0.f;
		}
		P.Rain = S.PrecipRate;
		P.Snow = S.SnowFraction;
		P.TempC = S.TempC;
		P.Drizzle = S.Precip == EPrecip::Drizzle || S.Precip == EPrecip::FreezingDrizzle ? 1.f : 0.f;
		P.Hail = S.Precip == EPrecip::Hail || S.Precip == EPrecip::Graupel || S.Precip == EPrecip::Thunderstorm ? S.Hail : 0.f;
		const bool bShowers = S.Precip == EPrecip::Showers || S.Precip == EPrecip::Thunderstorm || S.Precip == EPrecip::SnowShowers
			|| S.Precip == EPrecip::Hail || S.Precip == EPrecip::Graupel;
		P.Showery = bShowers ? 1.f : std::min(S.ShowerCells * 2.f, 1.f);
		P.SnowDepthCm = S.SnowDepthCm;
		P.SnowDensity = S.SnowDensity;
		P.Fog = S.Fog;
		P.Wet = S.Wet;
		P.Melt = S.Melt;
		P.Glaze = S.Glaze * std::min(Pl.Leafy + Pl.Conifer, 1.f);
		const float AfterRain = S.Wet * S.Wet * (1.f - Day::Ramp(0.05f, 0.6f, S.PrecipRate));
		P.Drip = (S.TempC > 0.5f ? 1.f : 0.f) * Trees * std::max(AfterRain, 0.8f * S.Fog);
		P.FogSignal = Day::Ramp(2500.f, 1200.f, S.VisibilityM);
		P.FogSignalDistance = std::sqrt((Pl.X - MayakX) * (Pl.X - MayakX) + (Pl.Y - MayakY) * (Pl.Y - MayakY) + (Pl.Z - MayakZ) * (Pl.Z - MayakZ));
		P.FogSignalPan = PanOf(Pl.X, Pl.Y, MayakX, MayakY);
		P.Crickets = M.Crickets;
		P.Night = In.DayIndex - (In.Hour < 12.f ? 1 : 0);
		// underfoot, as UpdateGround finds it: the wet line is the highest the water stood in the last hour
		Day::FGroundInput G;
		G.bBuilt = Pl.bBuilt;
		G.BuiltAs = Pl.BuiltAs;
		G.ForestFloor = Pl.Forest;
		G.Grass = Pl.Grass;
		G.DuneGrass = Pl.Dune;
		G.OverHighWaterM = Pl.Z;
		G.OverWetLineM = Pl.Z - std::max(Level, TideLevel(Hours - 1.0));
		G.SeaDistM = bOver ? 1e9f : M.SeaDist;
		M.Ground = Day::GroundOf(G);
		P.Ground = M.Ground;
		P.LeafDry = Day::LeafDry(M.Doy);
		return M;
	}

	/** Each layer's level over a stretch of the bed, and the whole. */
	struct FLevels
	{
		float Voice[NumVoices] = {};
		float Total = 0.f;
		float Left = 0.f, Right = 0.f;
	};

	FLevels Listen(FAmbience& A, const FAmbienceParams& P, float Seconds, float MeasureFrom, float StrikesPerMin, uint32_t& Rng, bool bSteps = false)
	{
		float NextStep = MeasureFrom, Foot = 0.12f;
		std::vector<float> L(Buf), R(Buf);
		double E[NumVoices] = {}, El = 0, Er = 0;
		int N = 0;
		const int Blocks = int(Seconds * SR / Buf);
		for (int B = 0; B < Blocks; B++)
		{
			std::fill(L.begin(), L.end(), 0.f);
			std::fill(R.begin(), R.end(), 0.f);
			Rng = Rng * 1664525u + 1013904223u;
			if (StrikesPerMin > 0.f && float(Rng >> 8) / 16777216.f < StrikesPerMin / 60.f * Buf / SR)
			{
				A.Strike(1500.f + float((Rng >> 4) % 9000), float(int((Rng >> 12) % 200) - 100) / 100.f);
			}
			if (bSteps && B * Buf >= NextStep * SR)
			{
				// walking: a step each 0.55 s
				A.Footstep(1.f, Foot);
				Foot = -Foot;
				NextStep += 0.55f;
			}
			A.Render(L.data(), R.data(), Buf, P);
			if (B * Buf >= MeasureFrom * SR)
			{
				for (int K = 0; K < Buf; K++)
				{
					El += double(L[K]) * L[K];
					Er += double(R[K]) * R[K];
				}
				for (int V = 0; V < NumVoices; V++)
				{
					E[V] += double(A.VoiceRms[V]) * A.VoiceRms[V] * Buf;
				}
				N += Buf;
			}
		}
		FLevels O;
		for (int V = 0; V < NumVoices; V++)
		{
			O.Voice[V] = float(std::sqrt(E[V] / std::max(N, 1)));
		}
		O.Left = float(std::sqrt(El / std::max(N, 1)));
		O.Right = float(std::sqrt(Er / std::max(N, 1)));
		O.Total = std::sqrt(0.5f * (O.Left * O.Left + O.Right * O.Right));
		return O;
	}

	/** The chosen days: one of each kind of weather, from the weather engine's own year (Sept 2026 .. Aug 2027). */
	struct FDayPick
	{
		const char* Name;
		double Start = 0.0;     // local midnight, hours since 2000
		float Score = -1e9f;
	};

	std::vector<FDayPick> PickDays(FWorld& W)
	{
		using namespace LyudWeather;
		std::vector<FDayPick> D = { { "clear_summer" }, { "clear_winter" }, { "windy_autumn" }, { "rain_autumn" }, { "storm_summer" }, { "fog_spring" }, { "snow_winter" } };
		const double H0 = HoursSince2000(2026, 9, 1, 0.0);
		for (int Dy = 0; Dy < 364; Dy++)
		{
			float RainSum = 0.f, WindMean = 0.f, Thunder = 0.f, Cloud = 0.f, FogH = 0.f, SnowH = 0.f, FogMax = 0.f;
			const double Start = H0 + Dy * 24.0;
			for (int H = 0; H < 24; H++)
			{
				const FWeatherState S = Full(Start + H + 0.5, W.Chain, W.Season);
				RainSum += S.PrecipRate;
				WindMean += Regime(Start + H + 0.5, W.Wind).Speed / 24.f;
				Thunder = std::max(Thunder, S.Thunder);
				Cloud += S.CloudCover / 24.f;
				FogH += S.Fog > 0.6f ? 1.f : 0.f;
				FogMax = std::max(FogMax, S.Fog);
				SnowH += S.PrecipRate > 0.2f && S.SnowFraction > 0.5f ? 1.f : 0.f;
			}
			const float Doy = float(DayOfYearOf(Start + 12.0));
			const bool bSummer = Doy > 165 && Doy < 225, bWinter = Doy > 335 || Doy < 50, bAutumn = Doy > 255 && Doy < 330, bSpring = Doy > 60 && Doy < 160;
			auto Offer = [&](int I, bool bOk, float Score)
			{
				if (bOk && Score > D[I].Score)
				{
					D[I].Score = Score;
					D[I].Start = Start;
				}
			};
			Offer(0, bSummer && RainSum < 0.1f && FogMax < 0.4f && WindMean < 6.f, -Cloud);
			Offer(1, bWinter && RainSum < 0.3f && FogMax < 0.4f, -Cloud - 0.05f * WindMean);
			Offer(2, bAutumn && RainSum < 4.f, WindMean);
			Offer(3, bAutumn, RainSum - 0.3f * WindMean);
			Offer(4, bSummer, Thunder + 0.01f * RainSum);
			Offer(5, bSpring || bAutumn, FogH);
			Offer(6, bWinter, SnowH);
		}
		return D;
	}

	void DateOf(double Hours, char* Out, size_t Size)
	{
		// hours since 2000-01-01 -> a date, by walking the calendar
		int Y = 2000;
		double Left = Hours / 24.0;
		auto YearDays = [](int Yr) { return (Yr % 4 == 0 && (Yr % 100 != 0 || Yr % 400 == 0)) ? 366 : 365; };
		while (Left >= YearDays(Y)) { Left -= YearDays(Y); Y++; }
		static const int Md[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		int M = 0;
		for (; M < 12; M++)
		{
			const int Days = Md[M] + (M == 1 && YearDays(Y) == 366 ? 1 : 0);
			if (Left < Days) break;
			Left -= Days;
		}
		std::snprintf(Out, Size, "%04d-%02d-%02d", Y, M + 1, int(Left) + 1);
	}

	const char* VoiceShort[NumVoices] = { "wind", "leaf", "surf", "rain", "crik", "thun", "snow", "drip", "ice", "sig", "step" };

	/** One place through one day: a table, every hour (the bed set every half hour). */
	void PlayDay(FWorld& W, const FPlace& Pl, const FDayPick& D, FILE* Csv)
	{
		char Date[16];
		DateOf(D.Start, Date, sizeof Date);
		std::printf("\n== %s, %s (%s)\n", Pl.Name, D.Name, Date);
		std::printf(" h   sun  wind  rain  fog    T |  wind  leaf  surf  rain  crik  snow  drip   sig | total  L-R | murmur  old | dogs/h old  ship fog buoy | crk old\n");
		FAmbience A;
		A.Init(SR, 7);
		uint32_t Rng = 12345u;
		for (int Half = 0; Half < 48; Half++)
		{
			const double H = D.Start + Half * 0.5;
			const FMoment M = At(W, Pl, H);
			const FLevels Lv = Listen(A, M.P, 4.f, 1.5f, 2.f * M.S.Thunder, Rng);
			const float MurDb = M.Murmur > 1e-4f ? TownLufs + Db(TownGain * M.Murmur) : -99.f;
			const float OldDb = M.OldMurmur > 1e-4f ? TownLufs + Db(TownGain * M.OldMurmur) : -99.f;
			if (Csv)
			{
				std::fprintf(Csv, "%s,%s,%.1f,%.1f,%.1f,%.2f,%.2f,%.1f", Pl.Name, D.Name, M.Hour, M.Sun, M.WindEar, M.S.PrecipRate, M.S.Fog, M.S.TempC);
				for (int V = 0; V < NumVoices; V++) std::fprintf(Csv, ",%.1f", Db(Lv.Voice[V]));
				std::fprintf(Csv, ",%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", Db(Lv.Total), MurDb, OldDb, M.SeaDist3, M.Rates.DogFar, M.OldRates.DogFar, M.Rates.ShipHorn, M.Rates.Foghorn, M.Crickets, M.OldCrickets);
			}
			if (Half % 2)
			{
				continue;
			}
			std::printf("%2.0f %5.1f %5.1f %5.2f %4.2f %4.1f |", M.Hour, M.Sun, M.WindEar, M.S.PrecipRate, M.S.Fog, M.S.TempC);
			const int Show[8] = { Wind, Leaves, Surf, Rain, Crickets, Snow, Drips, Signal };
			for (int V : Show) std::printf(" %5.0f", Db(Lv.Voice[V]));
			std::printf(" | %5.1f %+4.1f | %6.1f %5.1f | %4.0f %4.0f %4.1f %3.1f %4.1f | %.2f %.2f\n", Db(Lv.Total), Db(Lv.Left) - Db(Lv.Right), MurDb, OldDb,
				60.f * M.Rates.DogFar, 60.f * M.OldRates.DogFar, 60.f * M.Rates.ShipHorn, 60.f * M.Rates.Foghorn, 60.f * M.Rates.Buoy, M.Crickets, M.OldCrickets);
		}
	}

	const char* GroundName[NumGrounds] = { "earth", "boards", "paving", "gravel", "sand", "wet sand", "litter", "grass" };

	/** What the steps sound like there and then, as the bed decides it (AmbienceWeather.cpp: snow and ice win, puddles on
	 *  the hard grounds, rain soaks sand). */
	std::string StepWord(const FAmbienceParams& P)
	{
		if (P.SnowDepthCm >= 1.5f)
		{
			return P.Melt > 0.3f || P.TempC > 0.5f ? "slush" : (P.TempC < -8.f ? "snow squeak" : "snow");
		}
		if (P.Glaze > 0.5f)
		{
			return "ice";
		}
		std::string W = GroundName[P.Ground];
		if (P.Puddles > 0.3f && (P.Ground == GroundEarth || P.Ground == GroundPaving || P.Ground == GroundGravel))
		{
			W += "+puddles";
		}
		else if (P.Wet > 0.35f && P.Ground != GroundWetSand && P.Ground != GroundBoards)
		{
			W = (P.Ground == GroundSand ? std::string("wet sand") : "wet " + W);
		}
		return W;
	}

	/** The music's mood there (ULyudSoundscapeSubsystem::ComputeMood, outdoors). */
	const char* MoodOf(const FMoment& M)
	{
		if (M.S.Thunder > 0.15f || M.WindEar > 14.f) return "storm";
		if (M.S.PrecipRate > 0.3f) return M.S.SnowFraction > 0.5f ? "snow" : "rain";
		if (M.Sun < -6.f) return M.Doy < 75.f || M.Doy > 335.f ? "snow" : "night";
		if (M.Sun < 10.f) return M.Hour < 12.f ? "dawn" : "dusk";
		if (M.In.OverWater > 0.5f || M.SeaDist < 60.f) return "sea";
		return "day";
	}

	/** Round 4's table: each of the outdoor places at morning, noon, evening and night through the kinds of day: the bed's
	 *  level, its loudest layer, the town's murmur, the crickets, the steps (what they sound on and how far over the bed),
	 *  the music's mood. */
	void PlacesTable(FWorld& W, const std::vector<FDayPick>& Days, const char* Only)
	{
		const char* Mine[] = { "promenade", "town_beach", "pier_head", "market", "brook_bridge", "boardwalk", "brook_mouth", "belvedere", "forest_edge", "forest_deep",
			"academ", "square", "cliff_lookout", "mayak", "old_orchard", "spring_ravine" };
		const char* Kinds[] = { "clear_summer", "storm_summer", "rain_autumn", "fog_spring", "clear_winter", "snow_winter" };
		const float Hours[] = { 9.f, 13.f, 20.f, 24.5f };
		const char* VoiceName[NumVoices] = { "wind", "leaves", "surf", "rain", "crickets", "thunder", "snow", "drips", "ice", "signal", "steps" };
		for (const char* Name : Mine)
		{
			if (Only && std::strcmp(Only, Name))
			{
				continue;
			}
			const FPlace* Pl = nullptr;
			for (const FPlace& Q : Places) if (!std::strcmp(Q.Name, Name)) Pl = &Q;
			if (!Pl) continue;
			std::printf("\n== %s\n day           h  |  bed  loudest        | murmur crk  crowd | steps on        over bed | mood (old)\n", Name);
			for (const char* Kind : Kinds)
			{
				const FDayPick* D = nullptr;
				for (const FDayPick& Q : Days) if (!std::strcmp(Q.Name, Kind)) D = &Q;
				if (!D) continue;
				for (const float H : Hours)
				{
					FAmbience A;
					A.Init(SR, 7);
					uint32_t Rng = 777u;
					const FMoment M = At(W, *Pl, D->Start + H);
					const FLevels Lv = Listen(A, M.P, 6.f, 2.f, 2.f * M.S.Thunder, Rng, true);
					const float Bed2 = std::max(Lv.Total * Lv.Total - Lv.Voice[Steps] * Lv.Voice[Steps], 1e-12f);
					int Top = 0;
					for (int V = 0; V < NumVoices; V++) if (V != Steps && Lv.Voice[V] > Lv.Voice[Top]) Top = V;
					const float MurDb = M.Murmur > 1e-4f ? TownLufs + Db(TownGain * M.Murmur) : -99.f;
					// the people out (UpdateCrowds): the market's morning; the promenade's summer evening (the street life's
					// prom_evening: 15 May .. 15 September, 18:30-22:30, dry, 14 C and over)
					float Crowd = 0.f;
					if (!std::strcmp(Name, "market"))
					{
						Crowd = 0.32f * Day::MarketCrowd(M.In, (M.In.DayIndex + 5) % 7);     // 1 January 2000 was a Saturday
					}
					else if (!std::strcmp(Name, "promenade") && M.Doy >= 135.f && M.Doy <= 258.f && M.Hour >= 18.5f && M.Hour <= 22.5f
						&& M.S.PrecipRate < 0.2f && M.S.TempC >= 14.f)
					{
						Crowd = 0.28f;
					}
					// the mood before round 4: over the water (the pier) only the breakers' distance counted
					const char* Mood = MoodOf(M);
					const bool bWasDay = !std::strcmp(Mood, "sea") && M.SeaDist >= 60.f;
					std::printf(" %-12s %4.1f | %5.1f %-8s %5.1f | %6.1f %.2f  %.2f | %-15s %+5.1f   | %s%s\n", Kind, std::fmod(H, 24.f), 10.f * std::log10(Bed2),
						VoiceName[Top], Db(Lv.Voice[Top]), MurDb, M.Crickets, Crowd, StepWord(M.P).c_str(), Db(Lv.Voice[Steps]) - 10.f * std::log10(Bed2), Mood,
						bWasDay ? " (day)" : "");
				}
			}
		}
	}

	/** From the club's cliff top (85 m from the high-water line) along the brow, down the stair to the beach and to the
	 *  water at high water: the surf's distance and pan as the old search found them and as FindShore does, the level the
	 *  bed gives that distance (the breakers' near factor), metre by metre. */
	int Walk(bool bPrint, float& OutOldStep, float& OutNewStep, float& OutOldPanErr, float& OutNewPanErr, float& OutOldDistErr, float& OutNewDistErr)
	{
		OutOldStep = OutNewStep = OutOldPanErr = OutNewPanErr = OutOldDistErr = OutNewDistErr = 0.f;
		const float Level = 0.f;
		const float WaterX = CoastX + 80.f * 0.2f;      // where the water is 20 cm deep at high water
		float PrevOld = 0.f, PrevNew = 0.f;
		bool bFirst = true;
		if (bPrint)
		{
			std::printf("  x     z   true  old(dist pan dB)   new(dist pan dB)\n");
		}
		for (float X = 40.f; X <= WaterX - 1.f; X += 1.f)
		{
			// the brow at 43 m to x 100, the stair down to the beach at x 118, then the sand
			const float Z = X < 100.f ? 43.f : (X < 118.f ? 43.f - (X - 100.f) / 18.f * 41.f : 2.f - (X - 118.f) * 0.05f);
			const float Y = 30.f + 0.37f * (X - 40.f);     // the path runs a little north as it goes
			float Ox = 0.f, Oy = 0.f, Nx = 0.f, Ny = 0.f;
			OldShore(X, Y, Level, Ox, Oy);
			NewShore(X, Y, Level, Nx, Ny);
			const float True = WaterX - X;
			auto Level3 = [&](float Sx, float Sy)
			{
				const float D2 = std::sqrt((Sx - X) * (Sx - X) + (Sy - Y) * (Sy - Y));
				const float D = std::sqrt(D2 * D2 + Z * Z);
				// the breakers as the bed rolls them off: the near factor and the single waves' share
				return Db(std::sqrt(25.f / (25.f + D)) * (1.f / (1.f + D / 150.f)));
			};
			const float Od = std::sqrt((Ox - X) * (Ox - X) + (Oy - Y) * (Oy - Y)), Nd = std::sqrt((Nx - X) * (Nx - X) + (Ny - Y) * (Ny - Y));
			const float OldDb = Level3(Ox, Oy), NewDb = Level3(Nx, Ny);
			// the nearest water is straight west: pan -1 facing north
			const float OldPan = PanOf(X, Y, Ox, Oy), NewPan = PanOf(X, Y, Nx, Ny);
			OutOldPanErr = std::max(OutOldPanErr, std::fabs(std::acos(std::max(-1.f, std::min(1.f, -OldPan))) * 180.f / Pi));
			OutNewPanErr = std::max(OutNewPanErr, std::fabs(std::acos(std::max(-1.f, std::min(1.f, -NewPan))) * 180.f / Pi));
			OutOldDistErr = std::max(OutOldDistErr, std::fabs(Od - True) / std::max(True, 1.f));
			OutNewDistErr = std::max(OutNewDistErr, std::fabs(Nd - True) / std::max(True, 1.f));
			if (!bFirst)
			{
				OutOldStep = std::max(OutOldStep, std::fabs(OldDb - PrevOld));
				OutNewStep = std::max(OutNewStep, std::fabs(NewDb - PrevNew));
			}
			bFirst = false;
			PrevOld = OldDb;
			PrevNew = NewDb;
			if (bPrint && (int(X) % 5 == 0))
			{
				std::printf("%4.0f %5.1f %5.0f   %5.0f %+5.2f %5.1f    %5.0f %+5.2f %5.1f\n", X, Z, True, Od, OldPan, OldDb, Nd, NewPan, NewDb);
			}
		}
		if (bPrint)
		{
			std::printf("largest step a metre: old %.1f dB, new %.1f dB; pan off the nearest water: old %.0f deg, new %.0f deg; distance off: old %.0f%%, new %.0f%%\n",
				OutOldStep, OutNewStep, OutOldPanErr, OutNewPanErr, 100.f * OutOldDistErr, 100.f * OutNewDistErr);
		}
		return 0;
	}

	int Failures = 0;
	void Check(bool bOk, const char* What, float A = 0.f, float B = 0.f)
	{
		std::printf("%s  %s  (%.4f, %.4f)\n", bOk ? "ok  " : "FAIL", What, A, B);
		Failures += bOk ? 0 : 1;
	}
}

using namespace DaySim;

int DayMain(int Argc, char** Argv)
{
	FWorld W;
	if (Argc > 1 && !std::strcmp(Argv[1], "walk"))
	{
		float A, B, C, D, E, F;
		return Walk(true, A, B, C, D, E, F);
	}
	const std::vector<FDayPick> Days = PickDays(W);
	if (Argc > 1 && !std::strcmp(Argv[1], "outdoor"))
	{
		PlacesTable(W, Days, Argc > 2 ? Argv[2] : nullptr);
		return 0;
	}
	FILE* Csv = std::fopen("Saved/AudioSim/day.csv", "w");
	if (Csv)
	{
		std::fprintf(Csv, "place,day,hour,sun,wind_ear,rain,fog,temp");
		for (int V = 0; V < NumVoices; V++) std::fprintf(Csv, ",%s_db", VoiceShort[V]);
		std::fprintf(Csv, ",total_db,murmur_db,murmur_old_db,sea_m,dogs_min,dogs_old_min,ship_min,foghorn_min,crickets,crickets_old\n");
	}
	for (const FPlace& Pl : Places)
	{
		if (Argc > 2 && std::strcmp(Argv[2], Pl.Name))
		{
			continue;
		}
		for (const FDayPick& D : Days)
		{
			if (Argc > 3 && std::strcmp(Argv[3], D.Name))
			{
				continue;
			}
			PlayDay(W, Pl, D, Csv);
		}
	}
	if (Csv)
	{
		std::fclose(Csv);
	}
	return 0;
}

/** The day's rules over a year at the five places, hourly (and every five minutes for the steps): no rendering. */
int DayTest()
{
	FWorld W;
	const double H0 = LyudWeather::HoursSince2000(2026, 9, 1, 0.0);
	int SmallHours = 0, OldSmallHours = 0, GaleCrickets = 0, OldGaleCrickets = 0, WaterCrickets = 0, OldWaterCrickets = 0;
	int DarkEvenings = 0, OldDarkEvenings = 0, Evenings = 0;
	float FarTown = 0.f;
	for (int Dy = 0; Dy < 364; Dy++)
	{
		for (int H = 0; H < 24; H++)
		{
			for (const FPlace& Pl : Places)
			{
				const FMoment M = At(W, Pl, H0 + Dy * 24.0 + H + 0.25);
				if (M.Hour > 1.5f && M.Hour < 4.5f)
				{
					SmallHours += M.Murmur > 0.02f;
					OldSmallHours += M.OldMurmur > 0.02f;
				}
				if (!std::strcmp(Pl.Name, "town_street") && M.Hour > 17.f && M.Hour < 19.f)
				{
					Evenings++;
					DarkEvenings += M.Murmur < 0.4f;
					OldDarkEvenings += M.OldMurmur < 0.4f;
				}
				if (M.WindEar > 9.f)
				{
					GaleCrickets += M.Crickets > 0.05f;
					OldGaleCrickets += M.OldCrickets > 0.05f;
				}
				if (M.SeaDist < 10.f || M.In.OverWater > 0.5f)
				{
					WaterCrickets += M.Crickets > 0.05f;
					OldWaterCrickets += M.OldCrickets > 0.05f;
				}
				if (!std::strcmp(Pl.Name, "forest_edge"))
				{
					FarTown = std::max(FarTown, M.Murmur);
				}
			}
		}
	}
	std::printf("day rules over a year (old -> new): murmur in the small hours %d -> %d place-hours, the street's 17-19 h under 0.4 %d -> %d of %d, crickets in a wind over 9 m/s %d -> %d, at the water %d -> %d\n",
		OldSmallHours, SmallHours, OldDarkEvenings, DarkEvenings, Evenings, OldGaleCrickets, GaleCrickets, OldWaterCrickets, WaterCrickets);
	Check(SmallHours == 0, "the town is quiet between half past one and half past four, whatever the sun does", float(OldSmallHours), float(SmallHours));
	Check(DarkEvenings == 0, "a winter's dark evening rush (17-19 h) still has the town's murmur", float(OldDarkEvenings), float(DarkEvenings));
	{
		// (the engine's summer nights are calm at these places; a forced one: 18 C, midnight in July, 11 m/s at the ear)
		Day::FDayInput Gale;
		Gale.Hour = 0.5f;
		Gale.DayOfYear = 200.f;
		Gale.SunDeg = -12.f;
		Gale.WindEar = 11.f;
		Gale.SeaDistM = 400.f;
		GaleCrickets += Day::CricketChorus(Gale) > 0.f ? 1 : 0;
	}
	Check(GaleCrickets == 0, "no crickets in a wind over 9 m/s (and none on a forced gale's summer night)", float(OldGaleCrickets), float(GaleCrickets));
	Check(WaterCrickets == 0, "no crickets at the water's edge or on the pier", float(OldWaterCrickets), float(WaterCrickets));
	{
		Day::FDayInput Far;
		Far.TownDistM = 2400.f;
		Far.SeaDistM = 2000.f;
		Check(Day::TownMurmur(Far) == 0.f && FarTown < 0.9f, "no town murmur in the North 2.4 km off; less of it from the forest over the club", Day::TownMurmur(Far), FarTown);
	}
	{
		// Akademgorodok: the town's murmur at half its level among the institutes, the town's own 160 m out (the market's)
		Day::FDayInput Lanes, Market;
		Lanes.SeaDistM = Market.SeaDistM = 900.f;
		Lanes.TownDistM = 290.f;
		Lanes.AcademDistM = 20.f;
		Market.TownDistM = 240.f;
		Market.AcademDistM = 280.f;
		const float L = Day::TownMurmur(Lanes), Mk = Day::TownMurmur(Market);
		Check(L > 0.45f * Mk && L < 0.55f * Mk && Day::CampusHush(160.f) == 1.f, "Akademgorodok: the town's murmur half as loud as at the market, all of it 160 m out", L, Mk);
	}
	{
		// the murmur and the crickets never step: every five minutes of a year at the street, under an eighth of their
		// full level at a time (a fade of at least ~40 minutes)
		float Step = 0.f, CStep = 0.f;
		float Prev = -1.f, CPrev = -1.f;
		for (int K = 0; K < 365 * 24 * 12; K += 1)
		{
			Day::FDayInput In;
			const double Hours = H0 + K / 12.0;
			In.Hour = float(Hours - std::floor(Hours / 24.0) * 24.0);
			In.DayOfYear = float(LyudWeather::DayOfYearOf(Hours));
			In.DayIndex = int(std::floor(Hours / 24.0));
			In.SunDeg = float(LyudWeather::SunElevationDeg(Hours, W.Chain.GetClimate()));
			In.SeaDistM = 700.f;
			In.TownDistM = 300.f;
			In.TempC = 18.f;
			const float V = Day::TownMurmur(In);
			const float C = Day::CricketChorus(In);
			if (Prev >= 0.f)
			{
				Step = std::max(Step, std::fabs(V - Prev));
				CStep = std::max(CStep, std::fabs(C - CPrev));
			}
			Prev = V;
			CPrev = C;
		}
		Check(Step < 0.12f && CStep < 0.12f, "the murmur and the crickets never step (the most either moves in five minutes, a year)", Step, CStep);
	}
	{
		// the dogs: some nights restless, some quiet (the nightly expected barks over 30 summer and 30 winter nights)
		float Sum = 0.f, Sum2 = 0.f;
		int N = 0;
		for (int Dy = 0; Dy < 364; Dy += 6)
		{
			float Night = 0.f;
			for (int K = 0; K < 24 * 12; K++)
			{
				const double Hours = H0 + Dy * 24.0 + 12.0 + K / 12.0;
				Day::FDayInput In;
				In.Hour = float(Hours - std::floor(Hours / 24.0) * 24.0);
				In.DayOfYear = float(LyudWeather::DayOfYearOf(Hours));
				In.DayIndex = int(std::floor(Hours / 24.0));
				In.SunDeg = float(LyudWeather::SunElevationDeg(Hours, W.Chain.GetClimate()));
				Night += Day::FarRates(In).DogFar * 5.f;
			}
			Sum += Night;
			Sum2 += Night * Night;
			N++;
		}
		const float Mean = Sum / N, Sd = std::sqrt(std::max(Sum2 / N - Mean * Mean, 0.f));
		Check(Sd / Mean > 0.25f && Mean > 40.f && Mean < 300.f, "the dogs' nights differ (barks a night: mean, spread)", Mean, Sd / Mean);
	}
	{
		// no far one-shot comes so often that its few takes are heard over and over: at most six of each take an hour,
		// anywhere, any hour of the year (ship horns 3 takes, foghorns 2, the buoy 3, the far dogs 4)
		float Worst[4] = {}, OldWorst[4] = {};
		const float Takes[4] = { 3.f, 2.f, 3.f, 4.f };
		for (int Dy = 0; Dy < 364; Dy += 2)
		{
			for (int H = 0; H < 24; H++)
			{
				for (const FPlace& Pl : Places)
				{
					const FMoment M = At(W, Pl, H0 + Dy * 24.0 + H + 0.5);
					const float New[4] = { M.Rates.ShipHorn, M.Rates.Foghorn, M.Rates.Buoy, M.Rates.DogFar };
					const float Old[4] = { M.OldRates.ShipHorn, M.OldRates.Foghorn, 0.8f / 0.3f * M.Rates.Buoy, M.OldRates.DogFar };
					for (int K = 0; K < 4; K++)
					{
						Worst[K] = std::max(Worst[K], 60.f * New[K] / Takes[K]);
						OldWorst[K] = std::max(OldWorst[K], 60.f * Old[K] / Takes[K]);
					}
				}
			}
		}
		std::printf("each take an hour at most (old -> new): ship horn %.1f -> %.1f, foghorn %.1f -> %.1f, buoy %.1f -> %.1f, far dogs %.1f -> %.1f\n",
			OldWorst[0], Worst[0], OldWorst[1], Worst[1], OldWorst[2], Worst[2], OldWorst[3], Worst[3]);
		Check(*std::max_element(Worst, Worst + 4) <= 6.01f, "no far one-shot's take comes more than six times an hour", *std::max_element(OldWorst, OldWorst + 4), *std::max_element(Worst, Worst + 4));
	}
	{
		// round 4: what the feet walk on at each place (it was the weather's earth everywhere outdoors)
		auto GroundAt = [&W, H0](const char* Name, double Hour)
		{
			for (const FPlace& Pl : Places)
			{
				if (!std::strcmp(Pl.Name, Name))
				{
					return At(W, Pl, H0 + 340.0 * 24.0 + Hour).Ground;      // a calm August day
				}
			}
			return -1;
		};
		const bool bOk = GroundAt("promenade", 13.0) == GroundPaving && GroundAt("pier_head", 13.0) == GroundPaving && GroundAt("market", 9.0) == GroundPaving
			&& GroundAt("brook_bridge", 13.0) == GroundBoards && GroundAt("boardwalk", 13.0) == GroundBoards && GroundAt("brook_mouth", 13.0) == GroundSand
			&& GroundAt("town_beach", 3.0) == GroundSand && GroundAt("town_beach", 13.0) == GroundSand && GroundAt("forest_deep", 13.0) == GroundLitter
			&& GroundAt("belvedere", 13.0) == GroundGrass;
		Day::FGroundInput Flat;
		Flat.OverHighWaterM = -0.8f;
		Flat.OverWetLineM = -0.6f;      // the flat left by the ebb: under the hour's wet line
		Flat.SeaDistM = 40.f;
		Day::FGroundInput Track;
		Track.OverHighWaterM = 6.f;
		Track.Grass = 0.05f;
		Check(bOk && Day::GroundOf(Flat) == GroundWetSand && Day::GroundOf(Track) == GroundEarth,
			"the feet walk on paving on the promenade, the pier and the market, planks on the brook's bridge and the boardwalk, sand on the beach (wet on the ebb's flat), litter in the wood, grass by the belvedere, earth on a track",
			float(GroundAt("promenade", 13.0)), float(GroundAt("brook_bridge", 13.0)));
	}
	{
		// field crickets: the meadows sing on a summer night, the deep wood under its crowns hardly
		float Wood = 0.f, Meadow = 0.f;
		for (int Dy = 290; Dy < 360; Dy++)       // mid-June .. August (the sim's year starts 1 September)
		{
			for (const FPlace& Pl : Places)
			{
				const FMoment M = At(W, Pl, H0 + Dy * 24.0 + 23.5);
				if (!std::strcmp(Pl.Name, "forest_deep")) Wood = std::max(Wood, M.Crickets);
				if (!std::strcmp(Pl.Name, "belvedere")) Meadow = std::max(Meadow, M.Crickets);
			}
		}
		Check(Wood < 0.2f && Meadow > 0.5f, "crickets sing on the meadows' summer nights, hardly under a wood's crowns (most of the chorus: wood, meadow)", Wood, Meadow);
	}
	{
		// the market's morning crowd: a Saturday's full at ten, none at night, a weekday's half; never a step
		Day::FDayInput In;
		In.DayOfYear = 200.f;
		In.Hour = 10.f;
		const float Sat = Day::MarketCrowd(In, 5), Tue = Day::MarketCrowd(In, 1);
		In.Hour = 3.f;
		const float Night = Day::MarketCrowd(In, 5);
		float Step = 0.f, Prev = 0.f;
		for (int K = 0; K < 24 * 12; K++)
		{
			In.Hour = K / 12.f;
			const float V = Day::MarketCrowd(In, 5);
			if (K) Step = std::max(Step, std::fabs(V - Prev));
			Prev = V;
		}
		Check(Sat > 0.9f && Night == 0.f && Tue > 0.4f && Tue < 0.6f && Step < 0.12f, "the market's crowd: a Saturday morning full, a weekday's half, none at night, no steps (Sat, step)", Sat, Step);
	}
	{
		float OldStep, NewStep, OldPan, NewPan, OldDist, NewDist;
		Walk(false, OldStep, NewStep, OldPan, NewPan, OldDist, NewDist);
		std::printf("cliff top to the waterline: largest step a metre old %.1f -> new %.1f dB, pan off %.0f -> %.0f deg, distance off %.0f%% -> %.0f%%\n",
			OldStep, NewStep, OldPan, NewPan, 100.f * OldDist, 100.f * NewDist);
		Check(NewStep < 0.6f && NewPan < 12.f && NewDist < 0.04f, "the surf comes nearer smoothly from the cliff top to the water, from where the water is", NewStep, NewPan);
	}
	return Failures;
}
