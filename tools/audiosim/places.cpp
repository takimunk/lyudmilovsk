// The indoor places through a day (tools/audiosim/run.sh places; docs/audits/sound_places_1222.md "Indoors"): the bed as
// heard inside each place (AmbienceDSP with the walls, the place's windows, a cabin's thin roof) in calm, wind, rain and
// snow; the player's steps on each place's floor as it was (linoleum everywhere outside the town's rooms) and now; and
// each place's own layers at the ear (the committed takes' measured loudness, tools/audio_levels.py, times the code's
// gains). PlacesTest() (part of run.sh test) checks the rules of Private/Audio/SoundscapePlaces.h: the club's people's
// bursts, the cable car's grip over the supports, a station hall's announcements; loops of one take side by side, the
// North's cone (run.sh north, docs/audits/sound_places_1223.md).
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Audio/AmbienceDSP.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Audio/SoundscapePlaces.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace LyudAudio;

namespace PlacesSim
{
	constexpr float SR = 48000.f;
	constexpr int Buf = 512;

	float Db(float X) { return 20.f * std::log10(std::fmax(X, 1e-6f)); }

	struct FDice
	{
		uint32_t S = 12345u;
		float Unit() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return float(S >> 8) * (1.f / 16777216.f); }
	};

	/** A place: how far the sea is, its windows, a thin roof under the open sky (a cabin), its floor as it was and now. */
	struct FPlace
	{
		const char* Name;
		float SurfDist, Windows, ThinRoof;
		int FloorOld, FloorNew;
	};
	const FPlace Rooms[] = {
		{ "club_hall", 80.f, 0.f, 0.f, 3, 3 },
		{ "hero_room", 80.f, 0.f, 0.f, 3, 3 },
		{ "cabin", 300.f, 1.f, 1.f, 3, 2 },
		{ "station_hall", 430.f, 0.4f, 0.f, 3, 2 },
		{ "flat", 450.f, 0.5f, 0.f, 3, 3 },
		{ "diner", 430.f, 0.6f, 0.f, 3, 2 },
	};

	struct FWeather
	{
		const char* Name;
		float Wind, Rain, Snow, TempC, Crickets, Surf;
	};
	const FWeather Weathers[] = {
		{ "calm", 2.f, 0.f, 0.f, 15.f, 0.f, 0.3f },
		{ "summer_night", 1.f, 0.f, 0.f, 17.f, 1.f, 0.3f },
		{ "windy", 9.f, 0.f, 0.f, 8.f, 0.f, 1.0f },
		{ "rain", 4.f, 3.f, 0.f, 10.f, 0.f, 0.5f },
		{ "heavy_rain", 7.f, 10.f, 0.f, 12.f, 0.f, 0.8f },
		{ "snow", 3.f, 1.5f, 1.f, -5.f, 0.f, 0.4f },
	};

	float Listen(const FPlace& Pl, const FWeather& W, int Floor, bool bSteps, float& OutSteps)
	{
		FAmbience A;
		A.Init(SR, 11);
		FAmbienceParams P;
		P.Enclosure = 1.f;
		P.WindSpeed = W.Wind;
		P.Rain = W.Rain;
		P.Snow = W.Snow;
		P.TempC = W.TempC;
		P.Crickets = W.Crickets;
		P.SurfHeight = W.Surf;
		P.SurfPeriod = 5.f;
		P.SurfDistance = Pl.SurfDist;
		P.Windows = Pl.Windows;
		P.RainRoof = Pl.ThinRoof;
		P.Floor = Floor;
		std::vector<float> L(Buf), R(Buf);
		double E = 0.0, Es = 0.0;
		int N = 0;
		float Next = 1.f;
		bool bFoot = false;
		const int Blocks = int(8.f * SR / Buf);
		for (int B = 0; B < Blocks; B++)
		{
			const float T = float(B * Buf) / SR;
			if (bSteps && T >= Next)
			{
				A.Footstep(1.f, bFoot ? 0.1f : -0.1f);
				bFoot = !bFoot;
				Next += 0.55f;
			}
			std::fill(L.begin(), L.end(), 0.f);
			std::fill(R.begin(), R.end(), 0.f);
			A.Render(L.data(), R.data(), Buf, P);
			if (T >= 2.f)
			{
				for (int K = 0; K < Buf; K++)
				{
					E += 0.5 * (double(L[K]) * L[K] + double(R[K]) * R[K]);
				}
				Es += double(A.VoiceRms[Steps]) * A.VoiceRms[Steps] * Buf;
				N += Buf;
			}
		}
		OutSteps = float(std::sqrt(Es / std::max(N, 1)));
		return float(std::sqrt(E / std::max(N, 1)));
	}

	/** A place's own layer: what it is, the take's measured loudness (LUFS), the code's gain, when it plays. */
	struct FLayer { const char* Place; const char* What; float Lufs; float GainOld; float GainNew; const char* When; };
	const FLayer Layers[] = {
		{ "club_hall", "club_room_tone (fans, monitors; 19.5 s loop)", -29.6f, 0.5f, 0.38f, "always indoors, by the people's places" },
		{ "club_hall", "keyboard_typing (4 takes ~5 s) at 1.5 m", -31.4f, 0.5f, 0.57f, "a person at the station; bursts" },
		{ "club_hall", "mouse_clicks (2 takes) at 1.5 m", -38.5f, 0.5f, 0.57f, "a person at the station; bursts" },
		{ "club_hall", "console_game_far (3 takes) at 1.5 m", -35.2f, 0.5f, 0.57f, "a person at the station; bursts" },
		{ "club_hall", "vending_hum at the machine (close, 16 m)", -25.3f, 0.f, 0.3f, "within 12 m of a machine" },
		{ "hero_room", "club_room_tone through the wall", -29.6f, 0.5f, 0.152f, "always" },
		{ "hero_room", "club people through the wall", -31.4f, 0.5f, 0.228f, "while they sit" },
		{ "cabin", "cabin_motor (11.5 s loop)", -25.6f, 0.6f, 0.6f, "while it moves; wander 0.85..1.05 now" },
		{ "cabin", "cabin_sheave (3 takes) over each support", -24.9f, 0.f, 0.7f, "every support (10-30 s at 6 m/s)" },
		{ "cabin", "transport announcer (voice, trimmed to -16)", -16.f, 0.9f, 0.9f, "on departure / the view / arrival" },
		{ "station_hall", "station_hall (19.5 s loop)", -30.2f, 0.5f, 0.5f, "open; 0.3 of it while shut now" },
		{ "station_hall", "station_chime", -19.5f, 0.6f, 0.6f, "before each announcement" },
		{ "station_hall", "announcer (voice, -16)", -16.f, 0.85f, 0.85f, "1.8 s after the chime now (was with it)" },
		{ "station_hall", "station_wheel (bull wheel, 11.5 s loop)", -24.2f, 0.f, 0.45f, "end stations, while the line runs" },
		{ "station_hall", "vending_hum at the machine", -25.3f, 0.f, 0.3f, "within 12 m" },
		{ "flat", "radio_wall -> rest_music (64 s loop)", -25.5f, 0.1f, 0.1f, "7..23 h; flat_night 23..7 now" },
		{ "flat", "flat_night: a fridge (vending_hum)", -25.3f, 0.f, 0.05f, "23..7" },
		{ "diner", "rest_room (murmur, 20 s loop)", -26.0f, 0.f, 0.3f, "open (a waitress on shift)" },
		{ "diner", "rest_sizzle at the grill (8 s loop)", -24.2f, 0.f, 0.25f, "open" },
		{ "diner", "vending_hum: the pie case's compressor", -25.3f, 0.f, 0.2f, "always" },
		{ "diner", "rest_clink/plate/glass/coins", -19.5f, 0.f, 0.35f, "open; every 6-16 s" },
		{ "diner", "plate, clink, pour (were S_diner_*: not made)", -20.f, 0.f, 0.6f, "serving, the urn" },
	};

	int Table()
	{
		std::printf("The bed inside each place (dBFS RMS, 6 s; steps: one stride each 0.55 s on the floor as it was -> now)\n");
		std::printf("%-13s", "place");
		for (const FWeather& W : Weathers)
		{
			std::printf(" %12s", W.Name);
		}
		std::printf("   steps old -> new\n");
		for (const FPlace& Pl : Rooms)
		{
			std::printf("%-13s", Pl.Name);
			for (const FWeather& W : Weathers)
			{
				float Dummy = 0.f;
				std::printf(" %12.1f", Db(Listen(Pl, W, Pl.FloorNew, false, Dummy)));
			}
			float SOld = 0.f, SNew = 0.f;
			Listen(Pl, Weathers[0], Pl.FloorOld, true, SOld);
			Listen(Pl, Weathers[0], Pl.FloorNew, true, SNew);
			std::printf("   %5.1f -> %5.1f (floor %d -> %d)\n", Db(SOld), Db(SNew), Pl.FloorOld, Pl.FloorNew);
		}
		std::printf("\nEach place's own layers at the ear (the take's LUFS + 20 log10 gain; the ambience/effects sliders at 1)\n");
		std::printf("%-13s %-52s %6s %8s %8s  %s\n", "place", "layer", "LUFS", "old", "new", "when");
		for (const FLayer& L : Layers)
		{
			char Old[16], New[16];
			std::snprintf(Old, sizeof(Old), L.GainOld > 0.f ? "%.1f" : "silent", L.Lufs + Db(L.GainOld));
			std::snprintf(New, sizeof(New), L.GainNew > 0.f ? "%.1f" : "silent", L.Lufs + Db(L.GainNew));
			std::printf("%-13s %-52s %6.1f %8s %8s  %s\n", L.Place, L.What, L.Lufs, Old, New, L.When);
		}
		return 0;
	}

	int Failures = 0;
	void Check(bool bOk, const char* What, float A = 0.f, float B = 0.f)
	{
		std::printf("%s  %s  (%.4f, %.4f)\n", bOk ? "ok  " : "FAIL", What, A, B);
		Failures += bOk ? 0 : 1;
	}

	/** Half an hour of one typist: the takes' lengths (keyboard_typing_01..04), old rule and new. */
	struct FBursts { float Sounding = 0.f; int Bursts = 0, SameTwice = 0, LongStops = 0; float MaxGap = 0.f; };
	FBursts Typist(bool bNew)
	{
		const float Lens[4] = { 4.8f, 5.3f, 5.6f, 5.8f };
		FDice Rng;
		FBursts O;
		float T = 1.f, Busy = 0.f;
		int Last = -1;
		const int Fixed = 2;
		while (T < 1800.f)
		{
			int Take = Fixed;
			if (bNew)
			{
				Take = int(Rng.Unit() * 4.f) % 4;
				if (Take == Last)
				{
					Take = (Take + 1) % 4;
				}
			}
			O.SameTwice += Take == Last ? 1 : 0;
			Last = Take;
			const float Offset = Rng.Unit() * 2.f;
			const float Len = Lens[Take] - Offset;
			Busy += Len;
			O.Bursts++;
			float Gap = 0.f;
			if (bNew)
			{
				// the game's: the next burst may start a second before the take's nominal end, the take ends first
				Gap = std::fmax(0.f, (Lens[Take] - 1.f) + Places::ClubPause(Rng.Unit()) - Len);
			}
			else
			{
				// the old: 0.15 a half second once the take had ended
				while (Rng.Unit() >= 0.15f)
				{
					Gap += 0.5f;
				}
				Gap += 0.25f;
			}
			O.LongStops += Gap > 12.f ? 1 : 0;
			O.MaxGap = std::fmax(O.MaxGap, Gap);
			T += Len + Gap;
		}
		O.Sounding = Busy / T;
		return O;
	}
}

using namespace PlacesSim;

namespace PlacesSim
{
	/** The North by ear (run.sh north; docs/audits/sound_places_1223.md): its places (Content/North/north.json "places",
	 *  map metres), how many fumaroles each has within the 70 m they are heard in (vents, steams on the same north_vent
	 *  take, mud pots and the spring), and the steaming cone at (-560, 3535). */
	struct FNorthPlace { const char* Name; float X, Y; int Vents, Steams, Pots; };
	const FNorthPlace NorthPlaces[] = {
		{ "north_gate", 103.0f, 2437.0f, 0, 0, 0 }, { "north_hut", 121.0f, 2500.0f, 0, 0, 0 },
		{ "north_meadows", 40.0f, 2760.0f, 0, 0, 0 }, { "north_old_cone", -370.0f, 2780.0f, 0, 0, 0 },
		{ "north_camp", 134.0f, 3095.0f, 0, 0, 0 }, { "north_snowfield", -626.2f, 3156.7f, 0, 0, 0 },
		{ "north_rim", -455.0f, 3212.0f, 0, 0, 0 }, { "north_saddle", -455.0f, 3345.0f, 0, 0, 0 },
		{ "north_lava", -190.0f, 3606.0f, 0, 0, 0 }, { "north_spring", -290.0f, 3496.0f, 0, 1, 4 },
		{ "north_fumaroles", -370.0f, 3507.0f, 3, 7, 4 }, { "north_crater", -538.0f, 3527.0f, 5, 4, 1 },
		{ "north_beach", 833.4f, 3050.2f, 0, 0, 0 },
	};
	constexpr float ConeX = -560.f, ConeY = 3535.f;

	/** A rumble at DistM over a calm bed (2 m/s, no sea): its loudest half second and the bed's level, dBFS; and where its
	 *  energy is (the share over 300 Hz). */
	void Rumble(float DistM, float& OutPeakDb, float& OutBedDb, float& OutLength, float Gain = 1.f)
	{
		FAmbience A;
		A.Init(SR, 23);
		FAmbienceParams P;
		P.WindSpeed = 2.f;
		P.TempC = 6.f;
		std::vector<float> L(Buf), R(Buf);
		double Bed = 0.0;
		int NBed = 0;
		const int Win = int(0.5f * SR / Buf);
		std::vector<double> Th;
		const int Blocks = int(40.f * SR / Buf);
		for (int B = 0; B < Blocks; B++)
		{
			const float T = float(B * Buf) / SR;
			if (B == int(3.f * SR / Buf))
			{
				A.Strike(DistM, 0.3f, Gain);
			}
			std::fill(L.begin(), L.end(), 0.f);
			std::fill(R.begin(), R.end(), 0.f);
			A.Render(L.data(), R.data(), Buf, P);
			double E = 0.0;
			for (int K = 0; K < Buf; K++)
			{
				E += 0.5 * (double(L[K]) * L[K] + double(R[K]) * R[K]);
			}
			if (T > 1.f && T < 3.f)
			{
				Bed += E;
				NBed += Buf;
			}
			Th.push_back(double(A.VoiceRms[Thunder]) * A.VoiceRms[Thunder] * Buf);
		}
		double Best = 0.0;
		int Over = 0;
		const double BedMs = Bed / std::max(NBed, 1);
		for (size_t I = 0; I + Win < Th.size(); I++)
		{
			double E = 0.0;
			for (int K = 0; K < Win; K++)
			{
				E += Th[I + K];
			}
			Best = std::max(Best, E / (Win * Buf));
		}
		for (double E : Th)
		{
			Over += E / Buf > BedMs ? 1 : 0;
		}
		OutPeakDb = Db(float(std::sqrt(Best)));
		OutBedDb = Db(float(std::sqrt(BedMs)));
		OutLength = float(Over) * Buf / SR;
	}

	/** Of N copies of one take near at once, how many pairs stay in step (their pitches within 0.4%: the phase between
	 *  them drifts less than a quarter second a minute, one loop heard twice, combed); Vary 0: the old start at pitch 1. */
	int InStep(int N, float Vary, float BasePitch, FDice& Rng, std::vector<float>& Pitches)
	{
		for (int I = 0; I < N; I++)
		{
			Pitches.push_back(BasePitch * (Vary > 0.f ? Places::LoopPitch(Rng.Unit(), Vary) : 1.f));
		}
		int Locked = 0;
		for (size_t I = 0; I < Pitches.size(); I++)
		{
			for (size_t J = I + 1; J < Pitches.size(); J++)
			{
				Locked += std::fabs(Pitches[I] - Pitches[J]) < 0.004f * Pitches[I] ? 1 : 0;
			}
		}
		return Locked;
	}

	int North()
	{
		std::printf("The North by ear: the steaming cone's grumble (the bed's thunder at the cone's distance + %.0f m) and the valley's loops\n\n",
			Places::VolcanoDepthM);
		std::printf("%-16s %6s  %-23s %-26s %s\n", "place", "cone", "rumbles/h day / night", "a rumble: peak, bed, over", "north_vent pairs in step old -> new");
		for (const FNorthPlace& Pl : NorthPlaces)
		{
			const float D = std::sqrt((Pl.X - ConeX) * (Pl.X - ConeX) + (Pl.Y - ConeY) * (Pl.Y - ConeY));
			const float Day = 60.f * Places::VolcanoRumble(D, 2.f, 20.f), Night = 60.f * Places::VolcanoRumble(D, 2.f, -10.f);
			char Lv[64] = "-";
			if (Day > 0.f)
			{
				float Peak = 0.f, Bed = 0.f, Len = 0.f;
				Rumble(D + Places::VolcanoDepthM, Peak, Bed, Len, Places::VolcanoGain(D));
				std::snprintf(Lv, sizeof(Lv), "%.1f, %.1f dBFS, %.0f s", Peak, Bed, Len);
			}
			FDice Rng;
			std::vector<float> OldP, NewP;
			// old: every vent at pitch 1, every steam at 0.75, from their takes' top; new: AttachLoop's Vary, the vents by size
			const int Old = InStep(Pl.Vents, 0.f, 1.f, Rng, OldP);
			std::vector<float> OldS;
			const int OldSteam = InStep(Pl.Steams, 0.f, 0.75f, Rng, OldS);
			const int New = InStep(Pl.Vents, 0.07f, 1.f, Rng, NewP);
			std::vector<float> NewS;
			const int NewSteam = InStep(Pl.Steams, 0.08f, 0.75f, Rng, NewS);
			std::printf("%-16s %5.0fm  %5.1f / %-15.1f %-26s %d -> %d (%d vents, %d steams, %d pots/spring)\n", Pl.Name, D, Day, Night, Lv,
				Old + OldSteam, New + NewSteam, Pl.Vents, Pl.Steams, Pl.Pots);
		}
		float Storm = 0.f, Bed = 0.f, Len = 0.f;
		Rumble(3000.f, Storm, Bed, Len);
		std::printf("\nfor scale: a summer storm's thunder 3 km off peaks at %.1f dBFS over the same bed (%.1f)\n", Storm, Bed);
		return 0;
	}
}

int PlacesMain(int Argc, char** Argv)
{
	for (int K = 1; K < Argc; K++)
	{
		if (std::strcmp(Argv[K], "north") == 0)
		{
			return PlacesSim::North();
		}
	}
	return Table();
}

int PlacesTest()
{
	Failures = 0;
	{
		const FBursts Old = Typist(false), New = Typist(true);
		std::printf("club typist, 30 min: old %d bursts, sounding %.2f, same take twice running %d, long stops %d, longest gap %.1f s;"
			" new %d bursts, sounding %.2f, same twice %d, long stops %d, longest gap %.1f s\n",
			Old.Bursts, Old.Sounding, Old.SameTwice, Old.LongStops, Old.MaxGap, New.Bursts, New.Sounding, New.SameTwice, New.LongStops, New.MaxGap);
		Check(New.SameTwice == 0, "club: never the same take twice running", float(New.SameTwice), float(Old.SameTwice));
		Check(New.Sounding > 0.3f && New.Sounding < 0.75f, "club: a typist types about half the time, not without a break", New.Sounding);
		Check(New.LongStops >= 6 && New.MaxGap < 45.f, "club: a longer stop every few minutes, never a minute of silence", float(New.LongStops), New.MaxGap);
		float Lo = 1e9f, Hi = 0.f;
		for (int I = 0; I < 1000; I++)
		{
			const float L = Places::ClubBurstLevel(float(I) / 1000.f);
			Lo = std::fmin(Lo, L);
			Hi = std::fmax(Hi, L);
		}
		Check(Lo >= 0.79f && Hi <= 1.11f, "club: a burst's level within 0.8..1.1", Lo, Hi);
	}
	{
		// a loop of 1000 m with supports (two of a convergence 7 m apart: one train) and a ride round it at 6 m/s
		const float Raw[] = { 24.f, 80.f, 242.f, 405.f, 472.f, 537.f, 544.f, 900.f };
		std::vector<float> Trains;
		for (float S : Raw)
		{
			if (Trains.empty() || S - Trains.back() > Places::SheaveTrainM)
			{
				Trains.push_back(S);
			}
		}
		int Clacks = 0;
		float S = 950.f;
		for (int K = 0; K < int(1000.f / 6.f * 60.f); K++)
		{
			const float To = std::fmod(S + 6.f / 60.f, 1000.f);
			Clacks += Places::SupportsCrossed(Trains.data(), int(Trains.size()), S, To, 1000.f);
			S = To;
		}
		Check(Clacks == int(Trains.size()) && Trains.size() == 7, "cable car: one clack per support train a lap, round the loop's end too",
			float(Clacks), float(Trains.size()));
		Check(Places::SupportsCrossed(Trains.data(), int(Trains.size()), 10.f, 700.f, 1000.f) == 0, "cable car: a jump (put elsewhere) clacks nothing");
		Check(Places::SupportsCrossed(Trains.data(), int(Trains.size()), 990.f, 30.f, 1000.f) == 1, "cable car: across the loop's start");
	}
	{
		const float Open = 5.75f, Close = 24.25f;
		Check(Places::HallAnnounceEvery(3.f, false, Open, Close) < 0.f, "station: a shut hall says nothing");
		Check(Places::HallAnnounceEvery(12.f, true, Open, Close) == 150.f, "station: by day every 2.5 min");
		Check(Places::HallAnnounceEvery(6.2f, true, Open, Close) == 240.f && Places::HallAnnounceEvery(23.6f, true, Open, Close) == 240.f
			&& Places::HallAnnounceEvery(0.1f, true, Open, Close) == 240.f, "station: first and last hour every 4 min");
		Check(Places::ChimeToVoiceS > 1.2f && Places::ChimeToVoiceS < 2.5f, "station: the words come in at the chime's tail", Places::ChimeToVoiceS);
	}
	{
		float Lv = 0.f, Sec = 0.f, Lo = 9.f, Hi = 0.f, Smin = 99.f;
		FDice Rng;
		for (int I = 0; I < 500; I++)
		{
			Places::Drift(Rng.Unit(), Rng.Unit(), 0.85f, 1.08f, 6.f, 14.f, Lv, Sec);
			Lo = std::fmin(Lo, Lv);
			Hi = std::fmax(Hi, Lv);
			Smin = std::fmin(Smin, Sec);
		}
		Check(Lo >= 0.85f && Hi <= 1.08f && Hi - Lo > 0.15f && Smin >= 6.f, "a room's loop wanders 0.85..1.08, slowly", Lo, Hi);
	}
	{
		// loops of one take side by side (docs/audits/sound_places_1223.md): from anywhere in the take, each its own pitch
		FDice Rng;
		float Hi = 0.f, Lo = 99.f, PLo = 9.f, PHi = 0.f;
		for (int I = 0; I < 2000; I++)
		{
			const float S = Places::LoopStart(Rng.Unit(), 4.f);
			Lo = std::fmin(Lo, S);
			Hi = std::fmax(Hi, S);
			const float Pt = Places::LoopPitch(Rng.Unit(), 0.07f);
			PLo = std::fmin(PLo, Pt);
			PHi = std::fmax(PHi, Pt);
		}
		Check(Lo < 0.1f && Hi > 3.3f && Hi <= 3.5f, "a loop starts anywhere in its take but its last half second", Lo, Hi);
		Check(Places::LoopStart(0.7f, 0.f) == 0.f && Places::LoopStart(0.7f, 1e4f) == 0.f, "a take of no known length (or endless) from its start");
		Check(PLo >= 0.93f && PHi <= 1.07f && PHi - PLo > 0.12f, "its pitch within 1 +- Vary", PLo, PHi);
		std::vector<float> OldP, NewP;
		const int Old = PlacesSim::InStep(10, 0.f, 1.f, Rng, OldP), New = PlacesSim::InStep(10, 0.07f, 1.f, Rng, NewP);
		Check(Old == 45 && New <= 4, "ten vents near at once: every pair in step before, hardly any now", float(Old), float(New));
		// the North's cone: often at its foot, now and then at the camp, never at the gate; none in a gale; a far low roll
		Check(Places::VolcanoRumble(200.f, 2.f, 20.f) > 0.15f && Places::VolcanoRumble(822.f, 2.f, 20.f) < 0.05f
			&& Places::VolcanoRumble(822.f, 2.f, 20.f) > 0.f && Places::VolcanoRumble(1283.f, 2.f, 20.f) == 0.f,
			"the cone: a rumble every few minutes at its foot, now and then at the camp, none at the gate",
			Places::VolcanoRumble(200.f, 2.f, 20.f), Places::VolcanoRumble(822.f, 2.f, 20.f));
		Check(Places::VolcanoRumble(200.f, 15.f, 20.f) == 0.f, "the cone: lost in a gale");
		float Peak = 0.f, Bed = 0.f, Len = 0.f, Storm = 0.f;
		PlacesSim::Rumble(Places::VolcanoDepthM + 20.f, Peak, Bed, Len, Places::VolcanoGain(20.f));
		PlacesSim::Rumble(3000.f, Storm, Bed, Len);
		Check(Peak > Bed + 8.f && Peak < Storm - 10.f, "the cone at its foot: over a calm bed, well under a storm's thunder 3 km off", Peak, Storm);
	}
	{
		// the floors: the steps are heard on each (a cabin's terrazzo clicks, as the station's)
		float Tile = 0.f, Lino = 0.f;
		Listen(Rooms[2], Weathers[0], 2, true, Tile);
		Listen(Rooms[2], Weathers[0], 3, true, Lino);
		Check(Tile > 0.002f && Lino > 0.002f, "steps heard on terrazzo and linoleum indoors", Tile, Lino);
		// a cabin in the rain: the drumming on its roof and the glass over the walls' muffle
		float Dummy = 0.f;
		const float Cabin = Listen(Rooms[2], Weathers[3], 2, false, Dummy), Club = Listen(Rooms[0], Weathers[3], 3, false, Dummy);
		Check(Cabin > Club * 2.f, "rain: louder in a glass cabin than in the club's basement", Db(Cabin), Db(Club));
	}
	return Failures;
}
