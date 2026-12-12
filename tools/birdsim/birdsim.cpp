// Runs the bird life (Private/Birds/BirdSim.cpp) outside the engine, for tuning and for the debug maps.
//
//   tools/birdsim/run.sh day  [start_hour hours]      a simulated day -> Saved/BirdSim/day.csv (+ maps via render_birds.py)
//   tools/birdsim/run.sh test                        scripted player scenarios (approach, run, offer food) -> pass/fail
//   tools/birdsim/run.sh bench [hour seconds hz]     ms per FWorld::Step as the game steps it, and a checksum of the end state
//
// The player stands at the club's door unless a scenario moves them. The sun times come from a simple
// solar formula for the game's place (54.96 N, 20.40 E, UTC+2) on the game's date.
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Birds/BirdSim.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Birds/BirdMurmur.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Birds/BirdHabit.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Birds/BirdCorvid.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Birds/BirdNest.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace LyudBirds;

int CorvidTests(int* Passed);    // corvids_test.cpp
int NestTests(int* Passed);      // nests_test.cpp
int VoiceTests(int* Passed);     // voices_test.cpp
int HabitTests(int* Passed);     // habits_test.cpp
int WeatherTests(int* Passed);   // weather_test.cpp

namespace
{
	const float Pi = 3.14159265f;

	/** Sun altitude (deg) at local clock Hour on DayOfYear (NOAA approximation). */
	float SunAltitude(float DayOfYear, float Hour, float Lat = 54.96f, float Lon = 20.40f, float Utc = 2.f)
	{
		const float G = 2.f * Pi / 365.f * (DayOfYear - 1.f + (Hour - 12.f) / 24.f);
		const float Eq = 229.18f * (0.000075f + 0.001868f * std::cos(G) - 0.032077f * std::sin(G) - 0.014615f * std::cos(2 * G) - 0.040849f * std::sin(2 * G));
		const float Decl = 0.006918f - 0.399912f * std::cos(G) + 0.070257f * std::sin(G) - 0.006758f * std::cos(2 * G) + 0.000907f * std::sin(2 * G);
		const float TrueMin = Hour * 60.f + Eq + 4.f * Lon - 60.f * Utc;
		const float Ha = (TrueMin / 4.f - 180.f) * Pi / 180.f;
		const float La = Lat * Pi / 180.f;
		const float CosZ = std::sin(La) * std::sin(Decl) + std::cos(La) * std::cos(Decl) * std::cos(Ha);
		return 90.f - std::acos(CosZ) * 180.f / Pi;
	}

	void SunTimes(float Doy, float& Rise, float& Set)
	{
		Rise = 6.f;
		Set = 18.f;
		for (float H = 0.f; H < 24.f; H += 1.f / 60.f)
		{
			const float A = SunAltitude(Doy, H), B = SunAltitude(Doy, H + 1.f / 60.f);
			if (A < -0.83f && B >= -0.83f)
			{
				Rise = H;
			}
			if (A >= -0.83f && B < -0.83f)
			{
				Set = H;
			}
		}
	}

	std::string Dir()
	{
		const char* E = std::getenv("BIRD_DATA");
		return E ? E : "unreal/Lyudmilovsk/Content/BirdsData";
	}

	/** Day of the year of a month-day (the game's year has no 29 February before October). */
	float Doy(int Month, int Day)
	{
		static const int Before[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
		return (float)(Before[Month - 1] + Day);
	}

	/**
	 * Who is away on a day, as the game does it from species.json (months, stragglers): sets bMigrant and the stragglers'
	 * days in the species table. A small reader for the two fields only.
	 */
	void ApplyMonths(float DayOfYear)
	{
		std::ifstream F(Dir() + "/species.json");
		std::stringstream SS;
		SS << F.rdbuf();
		const std::string T = SS.str();
		int Month = 1;
		while (Month < 12 && Doy(Month + 1, 1) <= DayOfYear)
		{
			Month++;
		}
		for (FSpecies& S : MutableSpeciesTable())
		{
			const size_t At = T.find("\"id\": \"" + S.Id + "\"");
			if (At == std::string::npos)
			{
				continue;
			}
			const size_t End = std::min(T.find("\"id\":", At + 5), T.size());
			const size_t M = T.find("\"months\":", At);
			if (M == std::string::npos || M > End)
			{
				continue;
			}
			bool bHere = false;
			for (const char* P = T.c_str() + T.find('[', M); *P && *P != ']'; P++)
			{
				if (*P >= '0' && *P <= '9')
				{
					char* E;
					bHere |= std::strtol(P, &E, 10) == Month;
					P = E - 1;
				}
			}
			S.bMigrant = !bHere;
			const size_t L = T.find("\"stragglers\":", At);
			if (L != std::string::npos && L < End)
			{
				int Count = 0, M0 = 0, D0 = 0, M1 = 0, D1 = 0;
				std::sscanf(T.c_str() + L, "\"stragglers\": {\"count\": %d, \"from\": \"%d-%d\", \"until\": \"%d-%d\"", &Count, &M0, &D0, &M1, &D1);
				S.Stragglers = Count;
				S.LeaveFrom = Doy(M0, D0);
				S.LeaveUntil = Doy(M1, D1);
			}
		}
	}

	// the club's door in Unreal metres (map origin, portal face y 790 cm)
	const V3 Door(-1.93f, 7.9f + 4.f, 0.f);

	/** bAsGame: a fifth of the groups live round the club's door, as UBirdLifeSubsystem sets the world up (FOptions::Focus). */
	bool Setup(FWorld& W, float StartHour, bool bAsGame = false, int KeepSites = -1)
	{
		if (!W.LoadHabitats(Dir()))
		{
			std::fprintf(stderr, "birdsim: %s\n", W.LastError.c_str());
			return false;
		}
		if (KeepSites >= 0 && KeepSites < (int)W.Sites.size())
		{
			W.Sites.resize(KeepSites);         // the map as it was before sites were appended (the brook's)
		}
		W.DayOfYear = 297.f;
		SunTimes(W.DayOfYear, W.Sunrise, W.Sunset);
		W.Hour = StartHour;
		W.Camera = Door + V3(0.f, 0.f, 1.7f);
		if (bAsGame)
		{
			W.Opt.Focus = V3(0.f, 12.f, 0.f);
			W.Opt.FocusShare = 0.2f;
		}
		W.Populate();
		std::printf("birdsim: %zu sites, %zu birds in %zu groups; sunrise %.2f sunset %.2f\n", W.Sites.size(), W.Birds.size(), W.Groups.size(), W.Sunrise, W.Sunset);
		return true;
	}

	int Day(int Argc, char** Argv)
	{
		const float Start = Argc > 2 ? (float)std::atof(Argv[2]) : 4.f;
		const float Hours = Argc > 3 ? (float)std::atof(Argv[3]) : 24.f;
		FWorld W;
		if (!Setup(W, Start))
		{
			return 1;
		}
		std::system("mkdir -p Saved/BirdSim");
		FILE* F = std::fopen("Saved/BirdSim/day.csv", "w");
		std::fprintf(F, "hour,id,species,act,x,y,z,site_kind,alert\n");
		const float Dt = 0.2f;
		const auto T0 = std::chrono::steady_clock::now();
		double StepTime = 0.0;
		long Steps = 0;
		float NextSnap = Start;
		std::map<int, int> Events;
		std::map<std::string, int> ByKind;
		for (float T = 0.f; T < Hours * 3600.f; T += Dt)
		{
			W.Hour = std::fmod(Start + T / 3600.f, 24.f);
			const auto A = std::chrono::steady_clock::now();
			W.Step(Dt);
			StepTime += std::chrono::duration<double>(std::chrono::steady_clock::now() - A).count();
			Steps++;
			for (const FEvent& E : W.Events)
			{
				Events[(int)E.Kind]++;
				if (E.Kind == EEvent::ChaseStart || E.Kind == EEvent::Flee)
				{
					ByKind[std::string(EventName(E.Kind)) + ":" + SpeciesTable()[W.Birds[E.Bird].Species].Id]++;
				}
			}
			W.Events.clear();
			const float Clock = Start + T / 3600.f;
			if (Clock >= NextSnap)
			{
				NextSnap += 0.25f;
				for (const FBird& B : W.Birds)
				{
					if (B.bGone)
					{
						continue;
					}
					const char* Kind = B.Site >= 0 && !IsAirborne(B.Act) ? HabitatName(W.Sites[B.Site].Kind) : "air";
					std::fprintf(F, "%.2f,%d,%s,%s,%.1f,%.1f,%.1f,%s,%.2f\n", W.Hour, B.Id, SpeciesTable()[B.Species].Id.c_str(), ActName(B.Act), B.Pos.X, B.Pos.Y, B.Pos.Z, Kind, B.Alert);
				}
				if (std::fmod(Clock, 1.f) < 0.01f)
				{
					std::printf("%s\n", W.Report().c_str());
				}
			}
		}
		std::fclose(F);
		const double Wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		std::printf("birdsim: %.0f s simulated in %.1f s; step %.3f ms mean\n", Hours * 3600.f, Wall, StepTime / Steps * 1000.0);
		std::printf("events:");
		for (auto& [K, N] : Events)
		{
			std::printf(" %s %d", EventName((EEvent)K), N);
		}
		std::printf("\n");
		for (auto& [K, N] : ByKind)
		{
			std::printf("  %s %d\n", K.c_str(), N);
		}
		return 0;
	}

	// --- scripted player scenarios ------------------------------------------------------------------

	struct FResult { int Pass = 0, Fail = 0; };

	void Check(FResult& R, bool bOk, const char* What)
	{
		std::printf("  %s %s\n", bOk ? "PASS" : "FAIL", What);
		(bOk ? R.Pass : R.Fail)++;
	}

	/** A world with one bird of a species standing on open ground at P, the player at Feet. */
	int Lone(FWorld& W, const char* Species, V3& P)
	{
		// on a real meadow of the map (its ground grid), alone
		W = FWorld();
		W.LoadHabitats(Dir());
		for (const FSite& M : W.Sites)
		{
			if (M.Kind == EHabitat::Meadow && M.A.X < -200.f)
			{
				P = M.A;
				break;
			}
		}
		W.Sites.clear();
		W.Opt.bPredators = false;
		FSite S;
		S.Kind = std::string(Species) == "Robin" ? EHabitat::ForestFloor : EHabitat::Meadow;
		S.A = S.B = P;
		S.Radius = 1.5f;
		S.Capacity = 10;
		W.Sites.push_back(S);
		FSite Tree;
		Tree.Kind = EHabitat::Broadleaf;
		Tree.A = Tree.B = P + V3(-60.f, 30.f, 12.f);
		Tree.Radius = 2.f;
		W.Sites.push_back(Tree);
		W.Birds.clear();
		W.Groups.clear();
		W.Hour = 11.f;
		W.Sunrise = 7.3f;
		W.Sunset = 17.f;
		W.Opt.PopulationScale = 0.f;
		W.Populate();   // no birds (scale 0) except predators: drop them
		W.Birds.clear();
		W.Groups.clear();
		FGroup G;
		G.Species = FindSpecies(Species);
		G.Home = P;
		G.Roost = 1;
		G.Site = 0;
		G.Plan = 1;
		G.StayTimer = 1e9f;
		FBird B;
		B.Id = 0;
		B.Species = G.Species;
		B.Group = 0;
		B.Site = 0;
		B.Pos = B.Spot = P;
		B.Rng = 12345;
		B.Boldness = 1.f;
		B.Hunger = 0.7f;
		B.Act = EAct::Peck;
		B.ActLen = 1.f;
		G.Members.push_back(0);
		W.Groups.push_back(G);
		W.Birds.push_back(B);
		return 0;
	}

	struct FWalk
	{
		V3 From, To;
		float Speed;
		bool bCrouch;
		float TurnRate = 0.f;
		bool bOffer = false;
		float Wait = 0.f;   // s standing still at To
		bool bAtBird = false;   // keeps walking at the bird where it is now (it may have wandered off To), up to it
	};

	/** Moves the player along Walk, steps the world; returns the first time an event happened (or -1) and the distance then. */
	float Run(FWorld& W, const FWalk& Wk, EEvent Want, float& DistAt, std::map<int, float>* Firsts = nullptr)
	{
		const float Dt = 1.f / 60.f;
		V3 Dir = (Wk.To - Wk.From).Norm();
		const float Len = (Wk.To - Wk.From).Len();
		V3 Feet = Wk.From;
		float T = 0.f, Walked = 0.f;
		const float Total = Len / std::max(Wk.Speed, 0.01f) + Wk.Wait;
		DistAt = -1.f;
		float Found = -1.f;
		while (T < Total + 2.f)
		{
			bool bMoving = Walked < Len;
			if (Wk.bAtBird)
			{
				// a person walking at a bird walks at where it stands, not where it stood when they set off
				const V3 To = (W.Birds[0].Pos - Feet).Flat();
				bMoving = To.Len() > 0.5f && !IsAirborne(W.Birds[0].Act);
				if (bMoving)
				{
					Dir = To.Norm();
				}
			}
			W.Player.bPresent = true;
			W.Player.Feet = Feet;
			W.Player.Eye = Feet + V3(0.f, 0.f, Wk.bCrouch ? 1.0f : 1.65f);
			W.Player.Vel = bMoving ? Dir * Wk.Speed : V3();
			W.Player.Facing = (W.Birds[0].Pos - W.Player.Eye).Norm();
			W.Player.bCrouched = Wk.bCrouch;
			W.Player.TurnRate = Wk.TurnRate;
			W.Player.bOffer = Wk.bOffer;
			W.Player.Palm = W.Player.Eye + V3(Dir.X, Dir.Y, 0.f) * 0.55f - V3(0.f, 0.f, 0.3f);
			W.Player.HandSpeed = 0.f;
			W.Camera = W.Player.Eye;
			W.Step(Dt);
			for (const FEvent& E : W.Events)
			{
				if (Firsts && !Firsts->count((int)E.Kind))
				{
					(*Firsts)[(int)E.Kind] = T;
				}
				if (E.Kind == Want && E.Bird == 0 && Found < 0.f)
				{
					Found = T;
					DistAt = (W.Birds[0].Pos - Feet).Len2D();
				}
			}
			W.Events.clear();
			if (std::getenv("BIRD_TRACE") && std::fmod(T, 0.5f) < Dt)
			{
				const FBird& B = W.Birds[0];
				std::printf("    t %5.1f d %5.1f act %-8s alert %.2f trust %.2f noticed %d watch %d delay %.2f pos %.1f %.1f %.1f\n", T, (B.Pos - Feet).Len2D(), ActName(B.Act), B.Alert, B.Trust, B.bNoticed, B.bWatching, B.Delay, B.Pos.X, B.Pos.Y, B.Pos.Z);
			}
			if (bMoving)
			{
				Feet += Dir * (Wk.Speed * Dt);
				Walked += Wk.Speed * Dt;
			}
			T += Dt;
		}
		return Found;
	}

	/** Runs the world on the clock from Hour for Hours (game time = real time), calling Fn after each step. */
	template <typename F>
	void Advance(FWorld& W, float Hours, float Dt, F&& Fn)
	{
		const float Start = W.Hour;
		for (float T = 0.f; T < Hours * 3600.f; T += Dt)
		{
			W.Hour = std::fmod(Start + T / 3600.f, 24.f);
			W.Step(Dt);
			W.Events.clear();
			Fn();
		}
	}

	/** A robin the player walks up to and stops just short of its flight distance: it takes one nervous step back (it used to go
	 *  straight back to watching on the next frame and never moved), then holds its ground. */
	void Nervous(FResult& R)
	{
		const float Stop = std::getenv("BIRD_STOP") ? (float)std::atof(std::getenv("BIRD_STOP")) : 3.9f;
		FWorld W;
		V3 P(0.f, 0.f, 0.f);
		Lone(W, "Robin", P);
		const float Dt = 1.f / 60.f;
		const V3 Dir(1.f, 0.f, 0.f);
		V3 Feet = W.Birds[0].Pos - Dir * 25.f;
		Feet.Z = W.Birds[0].Pos.Z;
		V3 AtStep;
		int Steps = 0;
		double LastStep = W.Birds[0].NervousStepAt;
		float Back = 0.f;
		bool bFled = false, bStopped = false;
		for (int K = 0; K < 20 * 60; K++)
		{
			const FBird& B = W.Birds[0];
			const bool bMoving = (B.Pos - Feet).Len2D() > Stop;
			bStopped |= !bMoving;
			W.Player.bPresent = true;
			W.Player.Feet = Feet;
			W.Player.Eye = Feet + V3(0.f, 0.f, 1.65f);
			W.Player.Vel = bMoving && !bStopped ? Dir * 1.4f : V3();
			W.Player.Facing = (B.Pos - W.Player.Eye).Norm();
			W.Player.bCrouched = false;
			W.Player.TurnRate = 0.f;
			W.Player.bOffer = false;
			W.Player.Palm = W.Player.Eye + Dir * 0.55f;
			W.Player.HandSpeed = 0.f;
			W.Camera = W.Player.Eye;
			W.Step(Dt);
			for (const FEvent& E : W.Events)
			{
				bFled |= E.Kind == EEvent::Flee && E.Bird == 0;
			}
			W.Events.clear();
			if (B.NervousStepAt != LastStep)
			{
				Steps++;
				LastStep = B.NervousStepAt;
				AtStep = B.Pos;
			}
			if (Steps > 0)
			{
				Back = std::max(Back, (B.Pos - AtStep).Flat().Dot(Dir));
			}
			if (std::getenv("BIRD_TRACE") && K % 30 == 0)
			{
				std::printf("    t %5.1f d %5.1f act %-8s alert %.2f watch %d steps %d back %.2f\n", K * Dt, (B.Pos - Feet).Len2D(), ActName(B.Act), B.Alert, B.bWatching, Steps, Back);
			}
			if (bMoving && !bStopped)
			{
				Feet += Dir * (1.4f * Dt);
			}
		}
		std::printf("robin, walked up to %.1f m and stood: %d nervous step(s), %.2f m back, %s\n", Stop, Steps, Back, bFled ? "flew" : "stayed");
		Check(R, !bFled && Steps == 1 && Back > 0.5f, "a nervous robin you stop just short of takes one visible step back, then holds its ground");
	}

	void Wind(FResult& R);
	void Brook(FResult& R);
	bool IsGullName(const std::string& Id) { return Id.find("Gull") != std::string::npos; }

	/** The species' days (docs/bird_life.md "Daily routines"): starlings and their murmuration, swallows on the wires, the tide. */
	void Routines(FResult& R)
	{
		const int Star = FindSpecies("Starling");
		// --- the starlings' evening: gather, murmurate over the reedbed by the shore, drop in, sleep ---
		{
			FWorld W;
			if (!Setup(W, 15.5f))
			{
				Check(R, false, "the world loads");
				return;
			}
			W.Camera = V3(0.f, -2000.f, 500.f);       // far away: everybody coarse, as most of the time in the game
			FMurmuration* M = W.Murmuration();
			Check(R, M != nullptr, "the starlings have a murmuration and a roost");
			if (!M)
			{
				return;
			}
			const V3 Roost = M->RoostCentre();
			std::printf("starlings' roost: reed at %.0f %.0f, %.0f m from the sea\n", Roost.X, Roost.Y, W.Inland(Roost.X, Roost.Y));
			Check(R, W.Inland(Roost.X, Roost.Y) < 250.f, "the starlings roost in a reedbed near the shore");
			int Total = 0;
			for (const FBird& B : W.Birds)
			{
				Total += B.Species == Star && !B.bGone;
			}
			int MaxIn = 0, Asleep = 0, Over = 0;
			float Spread = 0.f, CostMax = 0.f, MaxStray = 0.f;
			int StraySteps = 0;
			double Cost = 0.0;
			long CostN = 0;
			bool bSpreadSeen = false;
			const float Dusk = W.Sunset + 0.6f;      // civil dusk at the end of October
			const float Dt = 0.1f;
			Advance(W, (Dusk + 1.0f) - 15.5f, Dt, [&]()
			{
				const auto A = std::chrono::steady_clock::now();
				MaxIn = std::max(MaxIn, M->Count());
				// how far any bird of the flock gets from its centre, up or sideways (a few hundred metres while it forms)
				if (++StraySteps % 10 == 0 && M->Count() > 0)
				{
					const V3 Mid = M->Centre();
					for (const FBird& B : W.Birds)
					{
						if (B.Act == EAct::Murmur)
						{
							MaxStray = std::max(MaxStray, (B.Pos - Mid).Len());
						}
					}
				}
				static int Printed = 0;
				if (std::getenv("BIRD_TRACE") && Printed < 12)
				{
					for (const FBird& B : W.Birds)
					{
						if (B.Act == EAct::Murmur && W.Offshore(B.Pos.X, B.Pos.Y) > 220.f && Printed < 12)
						{
							Printed++;
							std::printf("    OUT %.3f h bird %d at %.0f %.0f %.0f vel %.1f %.1f off %.0f from roost %.0f; %s\n", W.Hour, B.Id, B.Pos.X, B.Pos.Y, B.Pos.Z,
								B.Vel.X, B.Vel.Y, W.Offshore(B.Pos.X, B.Pos.Y), (B.Pos - M->RoostCentre()).Len2D(), M->Describe(W).c_str());
						}
					}
				}
				if (M->Count() > 0)
				{
					const double Ms = std::chrono::duration<double>(std::chrono::steady_clock::now() - A).count() * 1000.0;
					(void)Ms;
				}
				// the flock's body: 90% of the birds within this of its centre, ten minutes before sunset
				if (!bSpreadSeen && W.Hour > W.Sunset - 0.17f && M->Count() > Total / 2)
				{
					bSpreadSeen = true;
					std::vector<float> D;
					V3 C;
					for (const FBird& B : W.Birds)
					{
						if (B.Act == EAct::Murmur)
						{
							C += B.Pos;
							D.push_back(0.f);
						}
					}
					C = C * (1.f / D.size());
					D.clear();
					for (const FBird& B : W.Birds)
					{
						if (B.Act == EAct::Murmur)
						{
							D.push_back((B.Pos - C).Len());
						}
					}
					std::sort(D.begin(), D.end());
					Spread = D[D.size() * 9 / 10];
					std::printf("  %.2f h: %s\n", W.Hour, M->Describe(W).c_str());
				}
				if (std::fmod(W.Hour * 60.f, 10.f) < Dt / 60.f && W.Hour > W.Sunset - 1.2f)
				{
					int Roosting = 0, Staging = 0;
					for (const FBird& B : W.Birds)
					{
						if (B.Species == Star)
						{
							Roosting += B.Act == EAct::Sleep;
							Staging += W.Groups[B.Group].Plan == 3;
						}
					}
					std::printf("  %.2f h (sunset %+.0f min): %d in the murmuration, %d gathering before it, %d asleep; max offshore %.0f m\n", W.Hour,
						(W.Hour - W.Sunset) * 60.f, M->Count(), Staging, Roosting, M->MaxOffshore);
				}
			});
			for (const FBird& B : W.Birds)
			{
				if (B.Species == Star && !B.bGone)
				{
					Asleep += B.Act == EAct::Sleep && B.Site >= 0 && M->IsRoostSite(B.Site);
				}
			}
			(void)Over;
			(void)Cost;
			(void)CostN;
			(void)CostMax;
			std::printf("murmuration cost: %.3f ms per simulated second (%.3f ms a frame at 60 fps)\n", M->CpuMs / ((Dusk + 1.f - 15.5f) * 3600.f),
				M->CpuMs / ((Dusk + 1.f - 15.5f) * 3600.f) / 60.f);
			std::printf("murmuration: up to %d of %d starlings, 90%% within %.0f m of its centre at sunset-10 min; farthest over the sea %.0f m "
				"(bound %.0f); %.0f m from the roost at most, no bird more than %.0f m from the flock's centre; %d escape rolls; %d asleep in the reed at dusk+1 h\n",
				MaxIn, Total, Spread, M->MaxOffshore, W.Opt.MurmurOffshore, M->MaxFromRoost, MaxStray, M->Escapes, Asleep);
			Check(R, MaxIn > Total * 0.7f, "most starlings join the evening murmuration");
			Check(R, Spread > 10.f && Spread < 160.f, "the murmuration is one flock (90% within 160 m of its centre)");
			Check(R, M->MaxOffshore <= W.Opt.MurmurOffshore, "the murmuration never goes farther out to sea than the coastal strip");
			Check(R, M->MaxFromRoost < 450.f, "it keeps over its roost and round it");
			// (birds pulled straight up over the scarp behind the reed used to climb for good, 5 km up by sunset: the hawk
			// then stooped at them, far from the flock, and the escape waves below depended on how many had gone)
			Check(R, MaxStray < 1000.f, "no starling leaves the flock for the sky (none more than 1 km from its centre)");
			Check(R, M->Escapes > 50, "the peregrine's attacks send escape waves through it");
			Check(R, Asleep == Total, "every starling is asleep in the reed by dusk + 1 h");

			// --- the morning: out of the reed in waves before sunrise, feeding by midday ---
			W.Hour = W.Sunrise - 1.f;
			std::set<int> Left;
			float First = -1.f, Last = -1.f;
			int InTown = 0, Feeding = 0;
			long FeedSum = 0, FeedSteps = 0;
			std::map<std::string, int> Where;
			const float MorningEnd = W.Hour + 3.5f;
			Advance(W, 3.5f, 0.2f, [&]()
			{
				// feeding, over the last hour (flocks feed and rest in turns: at one moment 350 to 800 of the 1200 are at it)
				if (W.Hour > MorningEnd - 1.f)
				{
					FeedSteps++;
					for (const FBird& B : W.Birds)
					{
						FeedSum += B.Species == Star && (B.Act == EAct::Peck || B.Act == EAct::Forage);
					}
				}
				for (const FBird& B : W.Birds)
				{
					if (B.Species == Star && !Left.count(B.Group) && IsAirborne(B.Act) && W.Hour < W.Sunrise + 1.f)
					{
						Left.insert(B.Group);
						First = First < 0.f ? W.Hour : First;
						Last = W.Hour;
					}
				}
			});
			for (const FBird& B : W.Birds)
			{
				if (B.Species != Star || B.Site < 0 || IsAirborne(B.Act))
				{
					continue;
				}
				const EHabitat K = W.Sites[B.Site].Kind;
				Where[HabitatName(K)]++;
				InTown += K == EHabitat::Street;
			}
			std::printf("starlings' morning: %zu groups left the reed from %+.0f to %+.0f min of sunrise; at %.1f h on:", Left.size(), (First - W.Sunrise) * 60.f,
				(Last - W.Sunrise) * 60.f, W.Hour);
			for (auto& [K, N] : Where)
			{
				std::printf(" %s %d", K.c_str(), N);
			}
			Feeding = (int)(FeedSum / std::max(FeedSteps, 1L));
			std::printf("; %d feeding on average over the last hour\n", Feeding);
			Check(R, First < W.Sunrise && Last - First > 0.15f, "they leave the roost before sunrise, group after group");
			Check(R, Where["Reed"] < Total / 10 && Feeding > Total / 4, "by late morning they are out feeding");
			Check(R, Where["Meadow"] > 0 && InTown > 0, "on the fields and in the town's lawns and streets");
		}
		if (std::getenv("BIRD_ONLY") && std::string(std::getenv("BIRD_ONLY")) == "murm")
		{
			return;
		}
		// --- the swallows: October stragglers on the Academgorodok's wires, the reed at night, gone in November ---
		{
			FWorld W;
			W.Opt.bMigration = true;
			ApplyMonths(Doy(10, 29));
			if (!W.LoadHabitats(Dir()))
			{
				return;
			}
			W.DayOfYear = Doy(10, 29);
			SunTimes(W.DayOfYear, W.Sunrise, W.Sunset);
			W.Hour = 11.f;
			W.Camera = Door;
			W.Populate();
			const int Sw = FindSpecies("BarnSwallow"), Sm = FindSpecies("SandMartin"), Swift = FindSpecies("CommonSwift");
			int Swallows = 0, Martins = 0, Swifts = 0;
			for (const FBird& B : W.Birds)
			{
				Swallows += B.Species == Sw && !B.bGone;
				Martins += B.Species == Sm && !B.bGone;
				Swifts += B.Species == Swift && !B.bGone;
			}
			std::printf("29 October with migration: %d barn swallows, %d sand martins, %d swifts\n", Swallows, Martins, Swifts);
			Check(R, Swallows > 0 && Swallows <= 14 && Swifts == 0, "a few swallows stay late into October; the swifts have gone");
			int Hawked = 0, OnWires = 0, Close = 0, InReed = 0, Perched = 0;
			Advance(W, (W.Sunset - 0.9f) - 11.f, 0.2f, [&]()
			{
				for (const FBird& B : W.Birds)
				{
					Hawked += (B.Species == Sw || B.Species == Sm) && B.Act == EAct::Hawk;
				}
			});
			// an hour before the night: in rows on the wires
			std::vector<const FBird*> Wired;
			for (const FBird& B : W.Birds)
			{
				if ((B.Species == Sw || B.Species == Sm) && !B.bGone)
				{
					Perched++;
					if (!IsAirborne(B.Act) && B.Site >= 0 && W.Sites[B.Site].Kind == EHabitat::Wire)
					{
						Wired.push_back(&B);
					}
				}
			}
			OnWires = (int)Wired.size();
			int Along = 0;
			for (const FBird* B : Wired)
			{
				const FSite& Wr = W.Sites[B->Site];
				const V3 D = (Wr.B - Wr.A).Flat().Norm();
				Along += std::fabs(D.X * std::cos(B->Yaw) + D.Y * std::sin(B->Yaw)) > 0.6f;
			}
			Check(R, Along == 0, "facing across the wire, not along it");
			for (size_t I = 0; I < Wired.size(); I++)
			{
				for (size_t J = I + 1; J < Wired.size(); J++)
				{
					Close += (Wired[I]->Pos - Wired[J]->Pos).Len() < 0.1f;
				}
			}
			std::printf("swallows and martins: hawked %d bird-steps by day; %d of %d on the wires before dusk, %d pairs closer than 10 cm\n", Hawked,
				OnWires, Perched, Close);
			Check(R, Hawked > 0, "they hunt insects on the wing by day");
			Check(R, OnWires > Perched / 2, "they gather on the wires before the night");
			Check(R, Close == 0, "sitting in a row a body apart (no two closer than 10 cm)");
			Advance(W, 2.f, 0.2f, [] {});
			for (const FBird& B : W.Birds)
			{
				InReed += (B.Species == Sw || B.Species == Sm) && !B.bGone && B.Act == EAct::Sleep && B.Site >= 0 && W.Sites[B.Site].Kind == EHabitat::Reed;
			}
			std::printf("at %.1f h %d of them asleep in the reed\n", W.Hour, InReed);
			Check(R, InReed == Perched, "and sleep in the reed");
			// a week on: gone south, but never from under the player's nose (they would simply vanish, popping)
			W.DayOfYear = Doy(11, 6);
			W.Hour = 23.f;
			FBird* Watched = nullptr;
			for (FBird& B : W.Birds)
			{
				Watched = !Watched && (B.Species == Sw || B.Species == Sm) && !B.bGone ? &B : Watched;
			}
			const V3 Away = W.Camera;
			if (Watched)
			{
				W.Camera = Watched->Pos + V3(3.f, 0.f, 1.f);
				W.Step(0.f);           // the tiers by the new camera
				W.UpdateMigration();
				Check(R, !Watched->bGone, "a straggler 3 m from the camera doesn't vanish (it leaves out of sight)");
			}
			W.Camera = Away;
			W.Step(0.f);           // the tiers by the new camera
			W.UpdateMigration();
			int Left = 0;
			for (const FBird& B : W.Birds)
			{
				Left += (B.Species == Sw || B.Species == Sm) && !B.bGone;
			}
			Check(R, Left == 0, "by 6 November the last stragglers have left");
			// a bird's id is its place in the world's list and the save keeps friends by it: whatever the day, the same
			// id is a bird of the same species (the straggler season made fewer swallows and moved everyone after them);
			// and nobody stays on in winter (any day before the leaving date counted as the stragglers' season)
			{
				std::vector<int> SpeciesOfId;
				std::vector<bool> FemaleOfId;
				for (const FBird& B : W.Birds)
				{
					SpeciesOfId.push_back(B.Species);
					FemaleOfId.push_back(B.bFemale);
				}
				const struct { int M, D; } Days[] = { { 9, 20 }, { 11, 20 }, { 1, 15 }, { 3, 20 }, { 7, 1 } };
				int Moved = 0, Changed = 0, WinterSwallows = 0;
				for (const auto& Day : Days)
				{
					FWorld O;
					O.Opt.bMigration = true;
					ApplyMonths(Doy(Day.M, Day.D));
					if (!O.LoadHabitats(Dir()))
					{
						return;
					}
					O.DayOfYear = Doy(Day.M, Day.D);
					SunTimes(O.DayOfYear, O.Sunrise, O.Sunset);
					O.Hour = 11.f;
					O.Camera = Door;
					O.Populate();
					Moved += O.Birds.size() != SpeciesOfId.size() ? 1 : 0;
					for (size_t I = 0; I < O.Birds.size() && I < SpeciesOfId.size(); I++)
					{
						Moved += O.Birds[I].Species != SpeciesOfId[I] ? 1 : 0;
						Changed += O.Birds[I].bFemale != FemaleOfId[I] ? 1 : 0;
						WinterSwallows += Day.M <= 3 && (O.Birds[I].Species == Sw || O.Birds[I].Species == Sm) && !O.Birds[I].bGone ? 1 : 0;
					}
				}
				Check(R, Moved == 0, "the same id is the same species on any day of the year");
				Check(R, Changed == 0, "and the same sex (a friend in the bird book stays a hen or a cock)");
				Check(R, WinterSwallows == 0, "no swallows or martins in January and March");
			}
			ApplyMonths(Doy(10, 29));
			for (FSpecies& S : MutableSpeciesTable())
			{
				S.bMigrant = false;
				S.Stragglers = 0;
			}
		}
		// --- other days: gulls follow the tide, swifts sleep aloft, rooks gather on a field before the rookery ---
		{
			FWorld W;
			Setup(W, 12.f);
			W.Camera = Door;
			const int Rook = FindSpecies("Rook"), Swift = FindSpecies("CommonSwift");
			// (the mean over the hour: one look at half past twelve found anything from 0 to 55 black-headed gulls on the sand
			// at low water, a flock is there or it has just left, and the check then hung on which)
			std::vector<char> bGull;
			for (const FSpecies& S : SpeciesTable())
			{
				bGull.push_back(IsGullName(S.Id));
			}
			auto OnBeach = [&](float Tide)
			{
				W.SeaZ = W.MeanSeaZ + Tide;
				W.Hour = 12.f;
				W.Resettle();
				long Sum = 0, Steps = 0;
				Advance(W, 1.f, 0.25f, [&]
				{
					Steps++;
					for (const FBird& B : W.Birds)
					{
						Sum += bGull[B.Species] && !B.bGone && !IsAirborne(B.Act) && B.Site >= 0 && W.Sites[B.Site].Kind == EHabitat::Beach;
					}
				});
				return (float)Sum / (float)Steps;
			};
			const float Low = OnBeach(-0.8f), High = OnBeach(0.8f);
			W.SeaZ = W.MeanSeaZ;
			std::printf("gulls on the beach from noon to one, on average: %.1f at low tide, %.1f at high tide\n", Low, High);
			Check(R, Low > 2.f * High, "gulls go down to the sand the low tide lays bare");
			W.Hour = W.Sunset - 1.3f;
			W.Resettle();
			int Gathering = 0, Rooks = 0;
			Advance(W, 0.5f, 0.25f, [] {});
			for (const FGroup& G : W.Groups)
			{
				if (G.Species == Rook)
				{
					Rooks++;
					Gathering += G.Plan == 3;
				}
			}
			std::printf("rooks an hour before sunset: %d of %d flocks at the pre-roost gathering\n", Gathering, Rooks);
			Check(R, Gathering > Rooks / 2, "rooks gather on a field before going to the rookery");
			W.Hour = 1.f;
			W.Resettle();
			float Low_ = 1e9f;
			int N = 0;
			for (const FBird& B : W.Birds)
			{
				if (B.Species == Swift && !B.bGone)
				{
					Low_ = std::min(Low_, B.Pos.Z - W.GroundZ(B.Pos.X, B.Pos.Y));
					N++;
				}
			}
			std::printf("swifts at 1 am: %d, the lowest %.0f m over the ground\n", N, Low_);
			Check(R, N > 0 && Low_ > 250.f, "swifts sleep on the wing high up");
		}
		Wind(R);
	}

	/**
	 * The brook (tools/bird_habitats_brook.py, docs/bird_life.md "The brook"): the heron at the mouth at low water, nobody
	 * standing in the brook's water or in the sea over the mouth's fan, and the night's roosts as they were without the
	 * brook's sites (they are appended at the end of the habitats file: dropping them gives the old map).
	 */
	void Brook(FResult& R)
	{
		// the brook's water from the South's data (Content/South/south.json "brook" "water": [x, y, surface z, half width],
		// map metres) in the sim's frame (Unreal metres: Y from the portal face)
		struct FWater { float X, Y, Z, Half; };
		std::vector<FWater> Water;
		{
			std::ifstream F("unreal/Lyudmilovsk/Content/South/south.json");
			std::stringstream SS;
			SS << F.rdbuf();
			const std::string T = SS.str();
			// the key "water" with a list after it (the places' icons are called "water" too)
			const char* P = "";
			for (size_t At = T.find("\"water\""); At != std::string::npos; At = T.find("\"water\"", At + 7))
			{
				const char* Q = T.c_str() + At + 7;
				while (*Q == ' ' || *Q == '\n' || *Q == '\r' || *Q == '\t') Q++;
				if (*Q != ':') continue;
				Q++;
				while (*Q == ' ' || *Q == '\n' || *Q == '\r' || *Q == '\t') Q++;
				if (*Q == '[')
				{
					P = Q + 1;
					break;
				}
			}
			while (*P && *P != ']')
			{
				while (*P && *P != '[' && *P != ']') P++;
				if (*P != '[') break;
				P++;
				float V[4] = {};
				for (float& X : V)
				{
					char* End = nullptr;
					X = std::strtof(P, &End);
					P = End;
					while (*P == ',' || *P == ' ') P++;
				}
				while (*P && *P != ']') P++;
				if (*P) P++;
				Water.push_back({ V[0], V[1] + 7.9f, V[2], V[3] });
			}
		}
		FWorld W;
		if (!Setup(W, 12.f))
		{
			Check(R, false, "the world loads");
			return;
		}
		int First = -1, Brooks = 0, Mouths = 0;
		for (int I = 0; I < (int)W.Sites.size(); I++)
		{
			const EHabitat K = W.Sites[I].Kind;
			if (K == EHabitat::Brook || K == EHabitat::Mouth)
			{
				First = First < 0 ? I : First;
				Brooks += K == EHabitat::Brook;
				Mouths += K == EHabitat::Mouth;
			}
		}
		std::printf("the brook: %d Brook and %d Mouth sites (from site %d on), its water in %zu pieces\n", Brooks, Mouths, First, Water.size());
		Check(R, Brooks >= 10 && Mouths >= 2 && Water.size() > 20, "the brook has its sites and its water");
		if (First < 0 || Water.size() < 2)
		{
			return;
		}
		// how far into the water a point is (> 0: in it, m short of the edge), and the water's surface there
		auto InWater = [&](const V3& P, float& Surface)
		{
			float Best = 1e9f, Deep = -1e9f;
			for (size_t K = 0; K + 1 < Water.size(); K++)
			{
				const FWater& A = Water[K];
				const FWater& B = Water[K + 1];
				const float DX = B.X - A.X, DY = B.Y - A.Y;
				const float T = std::max(0.f, std::min(1.f, ((P.X - A.X) * DX + (P.Y - A.Y) * DY) / std::max(DX * DX + DY * DY, 1e-6f)));
				const float D = std::hypot(P.X - A.X - DX * T, P.Y - A.Y - DY * T);
				if (D < Best)
				{
					Best = D;
					Deep = A.Half + (B.Half - A.Half) * T - D;
					Surface = A.Z + (B.Z - A.Z) * T;
				}
			}
			return Deep;
		};
		const int Heron = FindSpecies("GreyHeron");
		int Wet = 0, InSea = 0, Looked = 0;
		float WorstIn = -1e9f, WorstSea = -1e9f;
		std::map<std::string, long> AtBrook;
		auto Watch = [&](long& HeronsAtMouth)
		{
			for (const FBird& B : W.Birds)
			{
				if (!B.bGone && B.Site >= 0 && B.Act == EAct::Hawk && W.Sites[B.Site].Kind == EHabitat::Brook)
				{
					AtBrook[std::string("over the Brook ") + SpeciesTable()[B.Species].Id]++;     // swallows drinking on the wing
				}
				if (B.bGone || B.Site < 0 || IsAirborne(B.Act))
				{
					continue;
				}
				const FSite& St = W.Sites[B.Site];
				const EHabitat K = St.Kind;
				// (standing on the site, not still somewhere else on the way to it)
				if ((K != EHabitat::Brook && K != EHabitat::Mouth) || (B.Pos - St.Center()).Len2D() > St.Radius + 2.f)
				{
					continue;
				}
				Looked++;
				AtBrook[std::string(HabitatName(K)) + " " + SpeciesTable()[B.Species].Id]++;
				HeronsAtMouth += B.Species == Heron && K == EHabitat::Mouth;
				float Surface = 0.f;
				const float Deep = InWater(B.Pos, Surface);
				WorstIn = std::max(WorstIn, Deep);
				Wet += Deep > 0.05f;           // a toe in the edge, no more
				if (Deep > 0.05f && std::getenv("BIRD_TRACE_BROOK"))
				{
					float Sz = 0.f;
					std::printf("    wet: %s %s act %s at %.2f %.2f %.2f, %.2f m in; site %d %.2f %.2f r %.2f (its own %.2f in) off %.2f spot off %.2f\n", SpeciesTable()[B.Species].Id.c_str(),
						HabitatName(K), ActName(B.Act), B.Pos.X, B.Pos.Y, B.Pos.Z, Deep, B.Site, St.A.X, St.A.Y, St.Radius, InWater(St.A, Sz), (B.Pos - St.A).Len2D(), (B.Spot - St.A).Len2D());
				}
				if (K == EHabitat::Mouth)
				{
					WorstSea = std::max(WorstSea, W.SeaZ - B.Pos.Z);
					InSea += B.Pos.Z < W.SeaZ - 0.1f;
				}
			}
		};
		// low water from mid-morning, then high water: the heron goes down to the mouth's bare sand, and off it
		auto Tide = [&](float Height, float From, float Hours)
		{
			W.SeaZ = W.MeanSeaZ + Height;
			W.Hour = From;
			W.Resettle();
			long Herons = 0, Steps = 0;
			Advance(W, Hours, 0.25f, [&]
			{
				Steps++;
				if (Steps % 8 == 0)
				{
					Watch(Herons);
				}
			});
			return (float)Herons / (float)std::max(1L, Steps / 8);
		};
		const float Low = Tide(-0.8f, 9.f, 4.f), High = Tide(0.8f, 9.f, 4.f);
		// dawn on the brook, at mean water
		Tide(0.f, W.Sunrise - 0.3f, 2.f);
		W.SeaZ = W.MeanSeaZ;
		std::printf("herons at the mouth from 9 to 13, on average: %.2f at low tide, %.2f at high tide; birds by the brook (bird-looks):", Low, High);
		for (auto& [K, N] : AtBrook)
		{
			std::printf(" %s %ld,", K.c_str(), N);
		}
		std::printf("\n  %d looks at birds on the brook's sites: %d in its water (deepest %.2f m past the edge), %d in the sea over the fan (%.2f m)\n",
			Looked, Wet, WorstIn, InSea, WorstSea);
		Check(R, Low > 0.05f && Low > 2.f * High, "a heron stands at the brook's mouth at low tide (and keeps off it at high water)");
		Check(R, Looked > 0 && Wet == 0, "no bird stands in the brook's water");
		Check(R, InSea == 0, "no bird stands in the sea over the mouth's fan");
		Check(R, AtBrook["Brook WhiteWagtail"] + AtBrook["Mouth WhiteWagtail"] > 0 && AtBrook["Brook GreyHeron"] > 0,
			"wagtails and the heron use the brook");

		// the brook's pools (the wide, still pieces of its water above the tide): the swallows hawking over the brook drink
		// there on the wing (their habit, docs/bird_habits.md), the game reads the same samples by the same rule
		if (FHabits* Hab = W.Habits())
		{
			for (const FWater& P : Water)
			{
				if (FHabits::IsPool(P.Z, P.Half, W.MeanSeaZ))
				{
					Hab->Pools.push_back(V3(P.X, P.Y, P.Z));
				}
			}
			W.Hour = 11.f;
			W.Resettle();
			Advance(W, 0.3f, 0.25f, [] {});
			// swallows on the wing, each put a dozen metres over the trees of another stretch of the brook (they come by themselves too, the
			// looks above count them, but not at an hour a check can name)
			std::vector<int> Stretches;
			for (int I = First; I < (int)W.Sites.size(); I++)
			{
				if (W.Sites[I].Kind == EHabitat::Brook)
				{
					Stretches.push_back(I);
				}
			}
			std::vector<int> Drinkers;
			const int Swallow = FindSpecies("BarnSwallow");
			int Over = 0;
			for (FBird& B : W.Birds)
			{
				if (B.bGone || B.Species != Swallow || B.Act != EAct::Hawk || B.Habit != 0 || Over >= (int)Stretches.size())
				{
					continue;
				}
				const FSite& At = W.Sites[Stretches[Over++]];
				B.Pos = V3(At.Center().X, At.Center().Y, W.TopZ(At.Center().X, At.Center().Y) + 12.f);
				if (Hab->Start(W, B, EHabit::SwallowDrink))
				{
					Drinkers.push_back(B.Id);
				}
			}
			std::vector<float> Closest(Drinkers.size(), 1e9f);
			float Under = 0.f;
			for (int K = 0; K < 1500; K++)
			{
				W.Step(0.02f);
				for (size_t D = 0; D < Drinkers.size(); D++)
				{
					const FBird& B = W.Birds[Drinkers[D]];
					if (B.Habit == 0)
					{
						continue;
					}
					for (const V3& P : Hab->Pools)
					{
						Closest[D] = std::min(Closest[D], (B.Pos - P).Len());
					}
					float Surface = 0.f;
					if (InWater(B.Pos, Surface) > 0.f)
					{
						Under = std::max(Under, Surface - B.Pos.Z);
					}
				}
			}
			float Worst = 0.f;
			int StillAtIt = 0;
			for (size_t D = 0; D < Drinkers.size(); D++)
			{
				Worst = std::max(Worst, Closest[D]);
				StillAtIt += W.Birds[Drinkers[D]].Habit != 0;
			}
			std::printf("  %zu pools; of %d swallows over the brook's stretches %zu go down to drink: the worst comes within %.2f m of its pool, %.2f m under the water, %d still at it after 30 s\n",
				Hab->Pools.size(), Over, Drinkers.size(), Worst, Under, StillAtIt);
			Check(R, Hab->Pools.size() >= 8 && Drinkers.size() >= 6 && Worst < 0.3f && Under <= 0.f && StillAtIt == 0,
				"swallows over the brook drink from its pools on the wing (each touches its pool, none goes under)");
		}

		// the night: everybody sleeps where they slept before the brook's sites came (none of them is a roost)
		auto Roosts = [&](int Keep, std::map<std::string, int>& By)
		{
			FWorld N;
			Setup(N, 1.f, false, Keep);
			N.Camera = V3(0.f, -2000.f, 500.f);
			Advance(N, 0.5f, 0.25f, [] {});
			int Asleep = 0;
			for (const FBird& B : N.Birds)
			{
				if (!B.bGone && B.Act == EAct::Sleep && B.Site >= 0)
				{
					By[HabitatName(N.Sites[B.Site].Kind)]++;
					By[std::string("communal ") + SpeciesTable()[B.Species].Id] += SpeciesTable()[B.Species].bCommunalRoost;
					Asleep++;
				}
			}
			return Asleep;
		};
		std::map<std::string, int> With, Without;
		const int AsleepWith = Roosts(-1, With), AsleepWithout = Roosts(First, Without);
		bool bSame = true;
		std::printf("asleep at 1:30 with the brook's sites %d, without %d:", AsleepWith, AsleepWithout);
		for (auto& [K, N] : Without)
		{
			const int M = With.count(K) ? With[K] : 0;
			if (M || N)
			{
				std::printf(" %s %d/%d", K.c_str(), M, N);
			}
			// every communal roost holds the same birds; a lone pair's roost near its home is any tree or roof it likes, so
			// the kinds' counts move by chance (each pick of a site samples the whole map, and the map has more sites now)
			bSame &= K.rfind("communal ", 0) != 0 || M == N;
		}
		std::printf("\n");
		Check(R, With["Brook"] == 0 && With["Mouth"] == 0, "nobody roosts on the brook or its mouth");
		Check(R, AsleepWith == AsleepWithout && bSame, "the night's roosts are as they were without the brook's sites (all asleep, the communal roosts full)");
	}

	/** The wind (BirdBio's flying qualities): in a gale the small birds keep to the lee, the soarers take to the air. */
	void Wind(FResult& R)
	{
		struct FCount { int SmallOpen = 0, Small = 0, Soaring = 0, Soarers = 0, Albatross = 0, Bad = 0; };
		std::map<std::string, int> SoarBy;
		auto Census = [&](float Ms)
		{
			SoarBy.clear();
			FWorld W;
			FCount C;
			if (!Setup(W, 11.f))
			{
				return C;
			}
			W.Camera = Door;
			// from the west-south-west (compass to world: east = -X, north = +Y)
			W.Wind = V3(-0.92f, 0.38f, 0.f) * Ms;
			W.Gustiness = 0.3f;
			W.Resettle();
			Advance(W, 1.f, 0.25f, [&]
			{
				for (const FBird& B : W.Birds)
				{
					const FSpecies& S = SpeciesTable()[B.Species];
					if (B.bGone) continue;
					C.Soarers += (S.Flight == EFlight::FlapGlide || S.Flight == EFlight::Soar) && !S.bPredator && S.Id != "Peregrine";
					C.Soaring += B.Act == EAct::Soar;
					if (B.Act == EAct::Soar && std::getenv("BIRD_WIND_ACTS")) SoarBy[S.Id]++;
					C.Albatross += S.Id == "BlackBrowedAlbatross" && IsAirborne(B.Act);
				}
			});
			if (std::getenv("BIRD_WIND_ACTS"))
			{
				std::map<std::string, int> Acts;
				for (const FBird& B : W.Birds)
				{
					const FSpecies& S = SpeciesTable()[B.Species];
					if (!B.bGone) Acts[std::string(S.Length < 0.3f ? "small " : IsGullName(S.Id) ? "gull " : "other ") + ActName(B.Act) + (B.Site >= 0 ? std::string(" ") + HabitatName(W.Sites[B.Site].Kind) : "")]++;
				}
				for (auto& [K, N] : Acts) std::printf("    %5d %s\n", N, K.c_str());
				int Shown = 0;
				for (const FBird& B : W.Birds)
				{
					const FSpecies& S = SpeciesTable()[B.Species];
					if (B.Act == EAct::Fly && Shown < 12 && (Shown < 6 ? IsGullName(S.Id) : S.Length < 0.3f))
					{
						Shown++;
						std::printf("    %s fly %.0fs site %d (%.0f,%.0f) pos (%.0f,%.0f) target %d: to spot %.0f m (dz %.0f), vel %.1f,%.1f,%.1f struggle %.1f z-floor %.1f\n", S.Id.c_str(), B.ActTime, B.Site, B.Site >= 0 ? W.Sites[B.Site].Center().X : 0.f, B.Site >= 0 ? W.Sites[B.Site].Center().Y : 0.f, B.Pos.X, B.Pos.Y, B.Target, (B.Spot - B.Pos).Len2D(), B.Spot.Z - B.Pos.Z, B.Vel.X, B.Vel.Y, B.Vel.Z, B.Struggle, B.Pos.Z - W.TopZ(B.Pos.X, B.Pos.Y));
					}
				}
			}
			for (auto& [K, N] : SoarBy) std::printf("    soar %s %d\n", K.c_str(), N);
			for (const FBird& B : W.Birds)
			{
				const FSpecies& S = SpeciesTable()[B.Species];
				// (a bird sitting on its own cliff ledge is where the habitats put it: the 8 m ground grid over a cliff face
				// can stand a few metres above the ledge, e.g. a cormorant at the North's rocks)
				const bool bOnLedge = !IsAirborne(B.Act) && B.Site >= 0 && W.Sites[B.Site].Kind == EHabitat::Cliff && (B.Pos - B.Spot).Len() < 0.5f;
				if (!std::isfinite(B.Pos.X) || !std::isfinite(B.Pos.Z) || (B.Pos.Z < W.GroundZ(B.Pos.X, B.Pos.Y) - 3.f && !bOnLedge)) C.Bad++;
				if (B.bGone || IsAirborne(B.Act) || B.Site < 0 || S.Length >= 0.3f || S.Flight == EFlight::Aerial) continue;
				const EHabitat K = W.Sites[B.Site].Kind;
				C.Small++;
				C.SmallOpen += K == EHabitat::Meadow || K == EHabitat::Wire || K == EHabitat::Roof || K == EHabitat::Beach || K == EHabitat::Tower;
			}
			return C;
		};
		const FCount Calm = Census(1.5f), Gale = Census(17.f);
		std::printf("wind 1.5 m/s: %d of %d small birds in the open, soaring %d bird-steps (albatross aloft %d)\n", Calm.SmallOpen, Calm.Small, Calm.Soaring, Calm.Albatross);
		std::printf("wind 17 m/s: %d of %d small birds in the open, soaring %d bird-steps (albatross aloft %d); %d birds out of the world\n", Gale.SmallOpen, Gale.Small, Gale.Soaring, Gale.Albatross, Gale.Bad);
		Check(R, Gale.Small > 0 && Calm.Small > 0 && Gale.SmallOpen * Calm.Small < Calm.SmallOpen * Gale.Small / 2, "in a gale the small birds leave the open for the lee (half as many or fewer)");
		Check(R, Gale.Soaring >= Calm.Soaring * 0.8f, "the gulls and the big soarers keep circling in a gale");
		Check(R, Gale.Albatross > Calm.Albatross * 5, "the albatross mostly sits on the sea in a calm and flies in a blow");
		Check(R, Gale.Bad == 0, "no bird is blown out of the world or into the ground");
	}


	/**
	 * The player's feeder (docs/bird_taming.md "Feeds and the feeder"): put up in the birds' range with a feed they like, after
	 * a couple of hours they come and peck on its tray; a feed nobody near likes, or a feeder out of every range, stays empty.
	 */
	void Feeders(FResult& R)
	{
		struct FCase { const char* Name; std::vector<std::pair<const char*, float>> Like; V3 Where; bool bExpect; };
		FWorld W;
		if (!Setup(W, 9.f, true))
		{
			Check(R, false, "feeders: world loads");
			return;
		}
		// by the club's door, where the game settles a fifth of the small birds' groups (Setup's bAsGame: without it no tit
		// lives within reach of the door on the terraced map, and the tray rightly stays empty)
		const V3 ByDoor = Door + V3(12.f, 18.f, 0.f);
		// and in the town, for the town's birds (from the door the nearest pigeons are at the very edge of their range): the
		// garden with the most groups that like the feed living near it, counting those a tray can hold (FeederScore: a
		// flock of more than 8 never comes to one)
		typedef std::vector<std::pair<const char*, float>> FLikes;
		const auto TownGarden = [&](const FLikes& Like)
		{
			V3 Best = ByDoor;
			float BestN = 0.f;
			for (const FSite& S : W.Sites)
			{
				float N = 0.f;
				for (const FGroup& G : W.Groups)
				{
					for (const auto& L : Like)
					{
						const float Reach = G.Species >= 0 ? SpeciesTable()[G.Species].HomeRange : 0.f, D = (S.Center() - G.Home).Len2D();
						if (S.Kind == EHabitat::Garden && G.Species == FindSpecies(L.first) && G.Members.size() <= 8 && D < Reach)
						{
							N += L.second * (1.f - D / Reach);
						}
					}
				}
				if (N > BestN)
				{
					BestN = N;
					Best = S.Center() + V3(4.f, 0.f, 0.f);
				}
			}
			return Best;
		};
		const FLikes Suet = { { "GreatTit", 1.f }, { "BlueTit", 1.f }, { "Robin", 0.6f } };
		const FLikes Grain = { { "FeralPigeon", 1.f }, { "HouseSparrow", 0.6f }, { "TreeSparrow", 0.5f }, { "Chaffinch", 0.4f } };
		const std::vector<FCase> Cases = {
			{ "suet by the club's door", Suet, ByDoor, true },
			{ "grain in a town garden", Grain, TownGarden(Grain), true },
			{ "a feed nobody eats", {}, ByDoor, false },
		};
		const std::vector<FSite> Base = W.Sites;
		for (const FCase& C : Cases)
		{
			FWorld X;
			Setup(X, 9.f, true);
			V3 Tray = C.Where;
			Tray.Z = X.GroundZ(Tray.X, Tray.Y) + 1.2f;
			const int F = X.AddFeeder(Tray, 0.2f, X.KindsAround(Tray));
			for (const auto& L : C.Like)
			{
				const int Sp = FindSpecies(L.first);
				if (Sp >= 0 && Sp < 64)
				{
					X.Feeders[F].Like[Sp] = L.second;
				}
			}
			X.Feeders[F].Food = 5.f;
			X.Player.bPresent = false;
			if (std::getenv("FEEDER_DIAG"))
			{
				for (const FGroup& G : X.Groups)
				{
					if (G.Species < 64 && X.Feeders[F].Like[G.Species] > 0.f)
					{
						std::printf("  candidate %s x%d: %.0f m from the tray, range %.0f m\n", SpeciesTable()[G.Species].Id.c_str(), (int)G.Members.size(),
							(X.Sites[X.Feeders[F].Site].Center() - G.Home).Len2D(), SpeciesTable()[G.Species].HomeRange);
					}
				}
			}
			std::map<std::string, int> Seen;
			int Peaks = 0;
			float FirstAt = -1.f;
			float T = 0.f;
			Advance(X, 4.5f, 0.1f, [&]()
			{
				T += 0.1f;
				X.Feeders[F].Ready = std::min(1.f, std::max(0.f, T / 3600.f - 1.5f));      // as the game ramps it: found between 1.5 and 2.5 h
				int On = 0;
				for (const FBird& B : X.Birds)
				{
					if (B.Site == X.Feeders[F].Site && !IsAirborne(B.Act) && !B.bGone)
					{
						On++;
						Seen[SpeciesTable()[B.Species].Id]++;
						if (FirstAt < 0.f)
						{
							FirstAt = T / 3600.f;
						}
					}
				}
				Peaks = std::max(Peaks, On);
			});
			std::string Kinds;
			for (int K = 0; K < NumHabitats; K++)
			{
				if (X.Feeders[F].Around & (1u << K))
				{
					Kinds += std::string(Kinds.empty() ? "" : " ") + HabitatName((EHabitat)K);
				}
			}
			std::printf("feeder, %s (%s): first bird on it after %.2f h, at most %d at once, food left %.2f;", C.Name, Kinds.c_str(), FirstAt, Peaks, X.Feeders[F].Food);
			bool bOnlyLiked = true;
			for (const auto& KV : Seen)
			{
				std::printf(" %s", KV.first.c_str());
				bool bLiked = false;
				for (const auto& L : C.Like)
				{
					bLiked |= KV.first == L.first;
				}
				bOnlyLiked &= bLiked;
			}
			std::printf("\n");
			if (C.bExpect)
			{
				Check(R, FirstAt > 1.4f && Peaks > 0, (std::string("feeder: birds come to ") + C.Name + " after a couple of hours").c_str());
				Check(R, bOnlyLiked, (std::string("feeder: only birds that like ") + C.Name + " come").c_str());
				Check(R, X.Feeders[F].Food < 5.f, "feeder: the feed goes down as they peck");
			}
			else
			{
				Check(R, Peaks == 0, (std::string("feeder: ") + C.Name + " stays empty").c_str());
			}
		}
		(void)Base;
	}

	/**
	 * A rare species kept to one corner of the map (FSpecies::bRanged, species.json "range": the waxwings of the quest,
	 * docs/quests.md): its few birds live in the old forest beyond the north hills and nowhere else, and come to a feeder
	 * with dried rowan put up there. The same feeder in the Academgorodok never sees one.
	 */
	void Ranged(FResult& R)
	{
		const int Sp = FindSpecies("Waxwing");
		if (Sp < 0)
		{
			Check(R, false, "ranged: there are waxwings");
			return;
		}
		const FSpecies Saved = SpeciesTable()[Sp];
		{
			// as UBirdLifeSubsystem::FillSpeciesFromTable sets it from species.json (map -420, 1780: the sim's Y is 7.9 m more)
			FSpecies& S = MutableSpeciesTable()[Sp];
			S.bRanged = true;
			S.RangeX = -420.f;
			S.RangeY = 1780.f + 7.9f;
			S.RangeR = 260.f;
			S.Population = 7;
			S.FlockMin = 2;
			S.FlockMax = 3;
			S.HomeRange = 350.f;
		}
		const V3 Grove(-420.f, 1787.9f, 0.f);
		const V3 Academ(-240.f, 640.f, 0.f);
		struct FCase { const char* Name; V3 Where; bool bExpect; };
		const FCase Cases[] = { { "rowan in the far forest", Grove, true }, { "rowan in the Academgorodok", Academ, false } };
		for (const FCase& C : Cases)
		{
			FWorld X;
			if (!Setup(X, 8.f))
			{
				Check(R, false, "ranged: world loads");
				break;
			}
			int Count = 0;
			float FarHome = 0.f;
			for (const FGroup& G : X.Groups)
			{
				if (G.Species == Sp)
				{
					Count += (int)G.Members.size();
					FarHome = std::max(FarHome, (G.Home - Grove).Len2D());
				}
			}
			V3 Tray = C.Where;
			Tray.Z = X.GroundZ(Tray.X, Tray.Y) + 1.2f;
			const int F = X.AddFeeder(Tray, 0.2f, X.KindsAround(Tray));
			X.Feeders[F].Like[Sp] = 1.f;       // feeds.json feed_rowan, the waxwing alone (thrushes would crowd the test)
			X.Feeders[F].Food = 5.f;
			X.Player.bPresent = false;
			float T = 0.f, FirstAt = -1.f, Farthest = 0.f;
			int Peak = 0;
			Advance(X, 4.5f, 0.1f, [&]()
			{
				T += 0.1f;
				X.Feeders[F].Ready = std::min(1.f, std::max(0.f, T / 3600.f - 1.5f));
				int On = 0;
				for (const FBird& B : X.Birds)
				{
					if (B.Species != Sp || B.bGone)
					{
						continue;
					}
					Farthest = std::max(Farthest, (B.Pos - Grove).Len2D());
					if (B.Site == X.Feeders[F].Site && !IsAirborne(B.Act))
					{
						On++;
						if (FirstAt < 0.f)
						{
							FirstAt = T / 3600.f;
						}
					}
				}
				Peak = std::max(Peak, On);
			});
			std::printf("ranged, %s: %d waxwings, homes within %.0f m of the grove, never farther than %.0f m; first on the tray after %.2f h, at most %d at once\n",
				C.Name, Count, FarHome, Farthest, FirstAt, Peak);
			if (C.bExpect)
			{
				Check(R, Count == 7, "ranged: the species has the few birds its range gives it");
				Check(R, FarHome <= 260.f, "ranged: every group's home is inside the range");
				Check(R, Farthest < 260.f + 350.f * 2.2f, "ranged: the birds keep to their corner of the map");
				Check(R, FirstAt > 1.4f && Peak > 0, "ranged: waxwings come to the rowan in their forest after a couple of hours");
			}
			else
			{
				Check(R, Peak == 0, "ranged: no waxwing comes to a feeder far from their forest");
			}
		}
		MutableSpeciesTable()[Sp] = Saved;
	}

	/**
	 * Birds come to the feed (docs/bird_taming.md "Birds come to the feed"): a person standing with starling feed in the hand
	 * draws the starlings feeding in the field and the sparrows, and starlings flying past, from their notice distance; they
	 * land round the person at their beg distance and wait; the palm then brings one to it. Shy species notice only near,
	 * species that don't eat the feed never come; put away, the birds go. A thrown handful is pecked up. Birds fly round
	 * the player, never through them, and never sit on a perch the game says isn't there.
	 */
	void Lures(FResult& R)
	{
		const int Star = FindSpecies("Starling"), Sparrow = FindSpecies("HouseSparrow"), Thrush = FindSpecies("SongThrush"),
			Robin = FindSpecies("Robin"), Pigeon = FindSpecies("FeralPigeon");
		auto Ground = [](FWorld& W, V3 P) { P.Z = W.GroundZ(P.X, P.Y); return P; };
		auto Stand = [](FWorld& W, const V3& Feet, bool bFeed, bool bOffer)
		{
			W.Player.bPresent = true;
			W.Player.Feet = Feet;
			W.Player.Eye = Feet + V3(0.f, 0.f, bOffer ? 1.0f : 1.65f);
			W.Player.bCrouched = bOffer;
			W.Player.Vel = V3();
			W.Player.Facing = V3(1.f, 0.f, 0.f);
			W.Player.TurnRate = 0.f;
			W.Player.bFeed = bFeed;
			W.Player.bOffer = bOffer;
			W.Player.Palm = W.Player.Eye + V3(0.45f, 0.f, -0.3f);
			W.Player.HandSpeed = 0.f;
			W.Camera = W.Player.Eye;
		};
		// starling feed: starlings love it, the town's generalists eat it, robins don't
		float Like[64];
		for (float& L : Like) L = 0.f;
		Like[Star] = 1.f;
		Like[Sparrow] = 0.6f;
		Like[Pigeon] = 0.5f;
		Like[Thrush] = 0.6f;
		Like[Robin] = 0.f;

		// --- standing with the feed in the hand ---
		{
			FWorld W;
			V3 P(100.f, 100.f, 0.f);
			Lone(W, "Starling", P);
			W.Birds.clear();
			W.Groups.clear();
			const int Starlings = W.AddFlock(Star, Ground(W, P + V3(30.f, 6.f, 0.f)), 20, 6.f);
			const int Sparrows = W.AddFlock(Sparrow, Ground(W, P + V3(-22.f, 12.f, 0.f)), 8, 3.f);
			const int ThrushId = W.AddFlock(Thrush, Ground(W, P + V3(0.f, -25.f, 0.f)), 1, 1.f);
			const int RobinId = W.AddFlock(Robin, Ground(W, P + V3(0.f, 9.f, 0.f)), 1, 1.f);
			const V3 Feet = Ground(W, P);
			for (int I = 0; I < 64; I++) W.Player.OfferLike[I] = Like[I];
			int FirstLured = -1;
			float FirstAt = -1.f;
			for (int K = 0; K < 90 * 30; K++)
			{
				Stand(W, Feet, true, false);
				W.Step(1.f / 30.f);
				W.Events.clear();
				for (const FBird& B : W.Birds)
				{
					if (FirstLured < 0 && B.Lure == -1)
					{
						FirstLured = B.Id;
						FirstAt = K / 30.f;
					}
				}
			}
			int StarNear = 0, SparrowNear = 0, OnPlayer = 0, InAir = 0, Floating = 0;
			float Nearest = 1e9f;
			for (int I = Starlings; I < Starlings + 20; I++)
			{
				const FBird& B = W.Birds[I];
				const float D = (B.Pos - Feet).Len2D();
				if (std::getenv("BIRD_TRACE"))
				{
					std::printf("    starling %d lure %d %s d %.1f alert %.2f trust %.2f hunger %.2f cool %.0f\n", I, B.Lure, ActName(B.Act), D, B.Alert, B.Trust, B.Hunger, B.LureCool);
				}
				StarNear += D < 6.f && B.Lure == -1 && !IsAirborne(B.Act);
			}
			for (int I = Sparrows; I < Sparrows + 8; I++)
			{
				const FBird& B = W.Birds[I];
				if (std::getenv("BIRD_TRACE"))
				{
					std::printf("    sparrow %d lure %d %s d %.1f alert %.2f wary %.0f hunger %.2f cool %.0f\n", I, B.Lure, ActName(B.Act), (B.Pos - Feet).Len2D(), B.Alert, B.Wary, B.Hunger, B.LureCool);
				}
				SparrowNear += (B.Pos - Feet).Len2D() < 9.f && B.Lure == -1 && !IsAirborne(B.Act);
			}
			for (const FBird& B : W.Birds)
			{
				if (B.Lure != -1)
				{
					continue;
				}
				const float D = (B.Pos - Feet).Len2D();
				Nearest = std::min(Nearest, D);
				OnPlayer += D < 0.8f;
				InAir += IsAirborne(B.Act);
				Floating += !IsAirborne(B.Act) && std::fabs(B.Pos.Z - W.GroundZ(B.Pos.X, B.Pos.Y)) > 0.3f;
			}
			std::printf("feed in the hand, 90 s: first bird set off after %.1f s; starlings round the player %d/20, sparrows %d/8, nearest %.1f m, in the air %d\n",
				FirstAt, StarNear, SparrowNear, Nearest, InAir);
			Check(R, FirstAt >= 0.f && FirstAt < 30.f, "feed: a bird notices the starling feed in the hand within half a minute");
			Check(R, StarNear >= 8, "feed: most of the starling flock 30 m off comes and waits round the player");
			Check(R, SparrowNear >= 3, "feed: the sparrows (generalists) come too");
			Check(R, W.Birds[ThrushId].Lure == -2, "feed: a shy song thrush 25 m off doesn't notice it");
			Check(R, W.Birds[RobinId].Lure == -2, "feed: a robin (doesn't eat it) stays where it is");
			Check(R, OnPlayer == 0 && Nearest > 0.8f, "feed: they keep their distance (no bird on the player's feet)");
			Check(R, Floating == 0, "feed: the waiting birds stand on the ground");

			// the palm (crouched, held out): one comes to it and eats
			float Ate = -1.f;
			for (int K = 0; K < 60 * 30 && Ate < 0.f; K++)
			{
				Stand(W, Feet, true, true);
				W.Step(1.f / 30.f);
				for (const FEvent& E : W.Events)
				{
					if (E.Kind == EEvent::Eat && Ate < 0.f)
					{
						Ate = K / 30.f;
					}
				}
				W.Events.clear();
			}
			std::printf("feed: palm held out to the waiting birds: one eats from it after %.1f s\n", Ate);
			Check(R, Ate >= 12.f && Ate < 60.f, "feed: with the palm out a waiting bird comes to it and eats, not at once (it takes patience)");

			// put away: they go back to their flock
			int Still = 0;
			for (int K = 0; K < 30 * 30; K++)
			{
				Stand(W, Feet, false, false);
				W.Step(1.f / 30.f);
				W.Events.clear();
			}
			for (const FBird& B : W.Birds)
			{
				Still += B.Lure == -1;
			}
			Check(R, Still == 0, "feed: put away, no bird keeps waiting for it");
		}

		// --- starlings flying past 30 m off come down to it ---
		{
			FWorld W;
			V3 P(100.f, 100.f, 0.f);
			Lone(W, "Starling", P);
			W.Birds.clear();
			W.Groups.clear();
			const V3 Feet = Ground(W, P);
			const int First = W.AddFlock(Star, Ground(W, P + V3(-160.f, 30.f, 0.f)), 12, 4.f);
			FSite Far;
			Far.Kind = EHabitat::Meadow;
			Far.A = Far.B = Ground(W, P + V3(170.f, 30.f, 0.f));
			Far.Radius = 5.f;
			Far.Capacity = 40;
			W.Sites.push_back(Far);
			W.Groups.back().Site = W.Groups.back().Roost = (int)W.Sites.size() - 1;
			for (int I = First; I < First + 12; I++)
			{
				W.Birds[I].Site = -1;
				W.Birds[I].Act = EAct::Perch;
			}
			for (int I = 0; I < 64; I++) W.Player.OfferLike[I] = Like[I];
			int Diverted = 0;
			for (int K = 0; K < 70 * 30; K++)
			{
				Stand(W, Feet, true, false);
				if (K == 1)
				{
					for (int I = First; I < First + 12; I++)
					{
						FBird& B = W.Birds[I];
						const FSite& S = W.Sites[W.Groups[B.Group].Site];
						B.Site = W.Groups[B.Group].Site;
						B.Spot = S.A;
						B.Act = EAct::Fly;
						B.Pos = B.Pos + V3(0.f, 0.f, 10.f);
						B.Vel = V3(10.f, 0.f, 0.f);
					}
				}
				W.Step(1.f / 30.f);
				W.Events.clear();
			}
			for (int I = First; I < First + 12; I++)
			{
				const FBird& B = W.Birds[I];
				Diverted += B.Lure == -1 && (B.Pos - Feet).Len2D() < 8.f && !IsAirborne(B.Act);
			}
			std::printf("feed: of 12 starlings flying past 30 m off, %d came down round the player\n", Diverted);
			Check(R, Diverted >= 4, "feed: starlings flying past divert to the feed and land by it");
		}

		// --- a thrown handful: pigeons come and peck it up; somebody else's handful (a resident's crumbs) brings them
		// down as well, but earns the player no trust ---
		{
			float Earned[2] = { 0.f, 0.f };
			int Came[2] = { 0, 0 };
			for (int Whose = 0; Whose < 2; Whose++)
			{
				FWorld W;
				V3 P(100.f, 100.f, 0.f);
				Lone(W, "FeralPigeon", P);
				W.Birds.clear();
				W.Groups.clear();
				const V3 Feet = Ground(W, P);
				const int First = W.AddFlock(Pigeon, Ground(W, P + V3(45.f, -10.f, 0.f)), 10, 4.f);
				const int Pile = W.AddPile(Ground(W, P + V3(6.f, 0.f, 0.f)), 1.f, Like, Whose == 1);
				float Before = 0.f;
				for (int I = First; I < First + 10; I++)
				{
					Before += W.Birds[I].Trust;
				}
				int Pecking = 0;
				for (int K = 0; K < 90 * 30; K++)
				{
					Stand(W, Feet, false, false);
					W.Step(1.f / 30.f);
					W.Events.clear();
					if (K == 40 * 30)
					{
						for (int I = First; I < First + 10; I++)
						{
							const FBird& B = W.Birds[I];
							Pecking += B.Lure == Pile && (B.Pos - W.Piles[Pile].Pos).Len2D() < 1.f && !IsAirborne(B.Act);
						}
					}
				}
				for (int I = First; I < First + 10; I++)
				{
					Earned[Whose] += W.Birds[I].Trust;
				}
				Earned[Whose] -= Before;
				Came[Whose] = Pecking;
				if (Whose == 0)
				{
					std::printf("feed: thrown handful: %d pigeons at it after 40 s, %.2f of the handful left after 90 s\n", Pecking, W.Piles[Pile].Food);
					Check(R, Pecking >= 4, "feed: pigeons come to a thrown handful and peck at it");
					Check(R, W.Piles[Pile].Food < 0.6f, "feed: they eat it up");
				}
			}
			std::printf("feed: trust earned by ten pigeons at the player's handful %.3f, at somebody else's %.3f (%d came to it)\n", Earned[0], Earned[1], Came[1]);
			// (a calm player near by is got used to either way: what the pecking itself adds is the player's handful's alone)
			Check(R, Came[1] >= 4 && Earned[0] > Earned[1] + 0.5f, "feed: somebody else's crumbs bring the pigeons, but the pecking tames none for the player");
			// a resident's pinch a minute from the same bench tops up the pile there, never a pile a pinch (at most a handful)
			FWorld W2;
			const V3 Spot(100.f, 100.f, 0.f);
			const int First = W2.AddPile(Spot, 0.2f, Like, true);
			bool bOne = true;
			for (int K = 0; K < 15; K++)
			{
				bOne &= W2.AddPile(Spot + V3(0.3f, 0.f, 0.f), 0.2f, Like, true) == First;
			}
			const int Mine = W2.AddPile(Spot, 1.f, Like);
			Check(R, bOne && W2.Piles[First].Food <= 1.f && Mine != First, "feed: a resident's pinches at one spot are one pile, the player's handful one of its own");
		}

		// --- flying round the player, never through ---
		{
			float Closest = 1e9f, ClosestNo = 1e9f;
			auto SegDist = [](const V3& P, const V3& Feet, float H)
			{
				const V3 Axis(Feet.X, Feet.Y, std::min(std::max(P.Z, Feet.Z), Feet.Z + H));
				return (P - Axis).Len();
			};
			for (int Pass = 0; Pass < 2; Pass++)
			{
				FWorld W;
				V3 P(100.f, 100.f, 0.f);
				Lone(W, "FeralPigeon", P);
				const V3 Feet = Ground(W, P);
				// it takes off 6 m in front of the player for a spot 3 m behind them: the climb-out goes through them
				W.Sites[0].A = W.Sites[0].B = Ground(W, P + V3(-2.5f, 0.f, 0.f));
				W.Sites[0].Radius = 0.f;
				W.Groups[0].bStayPut = false;
				FBird& B = W.Birds[0];
				B.Pos = Ground(W, P + V3(3.5f, 0.f, 0.f));
				B.Habituation = 1.f;
				B.Trust = 0.4f;
				float& Min = Pass == 0 ? Closest : ClosestNo;
				for (int K = 0; K < 6 * 60; K++)
				{
					Stand(W, Feet, false, false);
					W.Player.bPresent = Pass == 0;
					W.Player.Facing = V3(0.f, 1.f, 0.f);
					if (K == 30)
					{
						W.FlyTo(W.Birds[0], 0, W.Sites[0].A);
					}
					W.Step(1.f / 60.f);
					W.Events.clear();
					Min = std::min(Min, SegDist(W.Birds[0].Pos, Feet, 1.85f));
					if (std::getenv("BIRD_TRACE") && K % 15 == 0)
					{
						const FBird& T = W.Birds[0];
						std::printf("    pass %d t %.2f %s pos %.2f %.2f %.2f d %.2f\n", Pass, K / 60.f, ActName(T.Act), T.Pos.X - Feet.X, T.Pos.Y - Feet.Y, T.Pos.Z - Feet.Z, SegDist(T.Pos, Feet, 1.85f));
					}
				}
			}
			std::printf("feed: a pigeon taking off past the player: nearest to the body %.2f m (without the player there %.2f m)\n", Closest, ClosestNo);
			Check(R, ClosestNo < 0.3f && Closest > 0.4f, "a bird whose path goes through the player swerves round them");
		}

		// --- perches the game says aren't there are never sat on near the camera ---
		{
			FWorld W;
			// (the game's focus: a share of the birds live round the club's door, so some sit near the camera; the town moved
			// off the door's slope since this check was written)
			if (!Setup(W, 10.f, true))
			{
				Check(R, false, "perches: world loads");
				return;
			}
			int Checks = 0;
			W.Perch = [&](const FBird& B, const FSite& Site, V3& Spot)
			{
				Checks++;
				const int Index = (int)(&Site - &W.Sites[0]);
				if (Index % 4 == 0)
				{
					return 0;              // a "removed" roof or a guessed crown with no tree
				}
				if (Checks % 7 == 0)
				{
					return -1;             // a tree not built yet: can't tell this frame
				}
				Spot.Z = std::floor(Spot.Z) + 0.5f;    // the "real branch"
				return 1;
			};
			int Bad = 0, Seen = 0;
			Advance(W, 0.25f, 1.f / 20.f, [&]()
			{
				for (const FBird& B : W.Birds)
				{
					if (B.bGone || B.Tier != 0 || IsAirborne(B.Act) || B.Site < 0 || IsGroundHabitat(W.Sites[B.Site].Kind)
						|| (W.Sites[B.Site].Flags & SiteFeeder) || B.Act == EAct::Claimed || (W.Nesting() && W.Nesting()->Busy(B.Id))
						|| (W.Corvids() && W.Corvids()->Busy(B.Id)))
					{
						continue;
					}
					Seen++;
					// a moment to hop over after it came near is allowed: count only birds checked and still off the wood
					if (B.bSpotChecked && (B.Site % 4 == 0 || std::fabs(B.Pos.Z - (std::floor(B.Pos.Z) + 0.5f)) > 0.01f))
					{
						if (Bad++ < 12 && std::getenv("BIRD_TRACE"))
						{
							std::printf("    off the wood: %s#%d %s site %d %s z %.2f spot z %.2f\n", SpeciesTable()[B.Species].Id.c_str(), B.Id, ActName(B.Act), B.Site,
								HabitatName(W.Sites[B.Site].Kind), B.Pos.Z, B.Spot.Z);
						}
					}
				}
			});
			std::printf("perches: %d checks, %d moved onto the wood, %d refused; %d bird-frames on perches near the camera, %d off the wood\n",
				Checks, W.PerchMoved, W.PerchRefused, Seen, Bad);
			Check(R, Checks > 0 && Seen > 0 && Bad == 0, "perches: near the camera every perched bird sits where the game found wood or a roof");
		}
	}

	int Test()
	{
		FResult R;
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "ranged"))
		{
			Ranged(R);
			std::printf("birdsim test: %d passed, %d failed\n", R.Pass, R.Fail);
			return R.Fail ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "feeders"))
		{
			Feeders(R);
			std::printf("birdsim test: %d passed, %d failed\n", R.Pass, R.Fail);
			return R.Fail ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "feed"))
		{
			Lures(R);
			std::printf("birdsim test: %d passed, %d failed\n", R.Pass, R.Fail);
			return R.Fail ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "corvids"))
		{
			return CorvidTests(nullptr) ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "nests"))
		{
			return NestTests(nullptr) ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "voices"))
		{
			return VoiceTests(nullptr) ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "habits"))
		{
			return HabitTests(nullptr) ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY") && !std::strcmp(std::getenv("BIRD_ONLY"), "weather"))
		{
			return WeatherTests(nullptr) ? 1 : 0;
		}
		if (std::getenv("BIRD_ONLY"))
		{
			// BIRD_ONLY=routines (or murm: the starlings' evening and morning only; wind: the gale only)
			if (!std::strcmp(std::getenv("BIRD_ONLY"), "wind")) Wind(R);
			else if (!std::strcmp(std::getenv("BIRD_ONLY"), "nervous")) Nervous(R);
			else if (!std::strcmp(std::getenv("BIRD_ONLY"), "brook")) Brook(R);
			else Routines(R);
			std::printf("birdsim test: %d passed, %d failed\n", R.Pass, R.Fail);
			return R.Fail ? 1 : 0;
		}
		FWorld W;
		V3 P(100.f, 100.f, 0.f);
		float D;

		std::printf("flight distance by species, a person walking straight at the bird (1.4 m/s):\n");
		const char* Species[] = { "HouseSparrow", "FeralPigeon", "Robin", "GreatTit", "Rook", "HerringGull", "HoodedCrow", "Fieldfare" };
		std::map<std::string, float> Walk, RunD, Creep;
		for (const char* Sp : Species)
		{
			Lone(W, Sp, P);
			Run(W, { P + V3(-60.f, 0.f, 0.f), P, 1.4f, false, 0.f, false, 0.f, true }, EEvent::Flee, D);
			Walk[Sp] = D;
			Lone(W, Sp, P);
			Run(W, { P + V3(-60.f, 0.f, 0.f), P, 5.5f, false }, EEvent::Flee, D);
			RunD[Sp] = D;
			Lone(W, Sp, P);
			Run(W, { P + V3(-60.f, 0.f, 0.f), P + V3(-1.f, 0.f, 0.f), 0.6f, true }, EEvent::Flee, D);
			Creep[Sp] = D;
			std::printf("  %-12s walk %5.1f m   run %5.1f m   creep (crouched, 0.6 m/s) %5.1f m\n", Sp, Walk[Sp], RunD[Sp], Creep[Sp]);
		}
		Check(R, Walk["Rook"] > Walk["HouseSparrow"] * 2.f, "rooks are much warier than sparrows");
		Check(R, Walk["FeralPigeon"] < 6.f && Walk["FeralPigeon"] > 0.f, "town pigeons let you come within a few metres");
		Check(R, RunD["HouseSparrow"] > Walk["HouseSparrow"] * 1.8f, "running flushes a sparrow from much farther");
		Check(R, Creep["Robin"] < 0.f || Creep["Robin"] < Walk["Robin"] * 0.6f, "creeping crouched lets you come closer to a robin");
		Nervous(R);

		// the befriending sequence: crouch, hold out food, wait
		{
			Lone(W, "GreatTit", P);
			std::map<int, float> First;
			Run(W, { P + V3(-30.f, 0.f, 0.f), P + V3(-3.5f, 0.f, 0.f), 0.5f, true, 0.f, true, 40.f }, EEvent::Eat, D, &First);
			auto At = [&](EEvent E) { return First.count((int)E) ? First[(int)E] : -1.f; };
			std::printf("great tit, crouched creep with food then wait: notice %.1f turn %.1f watch %.1f approach %.1f eat %.1f flee %.1f s\n",
				At(EEvent::Notice), At(EEvent::Turn), At(EEvent::Watch), At(EEvent::Approach), At(EEvent::Eat), At(EEvent::Flee));
			Check(R, At(EEvent::Notice) >= 0.f && At(EEvent::Turn) > At(EEvent::Notice), "it notices, then turns its head");
			Check(R, At(EEvent::Approach) > At(EEvent::Turn), "then it comes to the hand");
			Check(R, At(EEvent::Eat) > At(EEvent::Approach), "and eats from it");
			Check(R, At(EEvent::Flee) < 0.f, "without flying off");
			const V3 Palm = W.Player.Palm;
			Check(R, W.Birds[0].Act == EAct::Eat && (W.Birds[0].Pos - Palm).Len() < 0.05f, "it sits on the palm");
			// the hand goes in: back with its flock it is not left "watching" (it would never watch or step back from anyone again)
			W.Player.bOffer = W.Player.bFeed = false;
			for (int K = 0; K < 10 * 60; K++)
			{
				W.Step(1.f / 60.f);
				W.Events.clear();
			}
			const FBird& Tit = W.Birds[0];
			std::printf("  the hand went in: act %s watching %d alert %.2f\n", ActName(Tit.Act), Tit.bWatching, Tit.Alert);
			Check(R, !Tit.bWatching || Tit.Act == EAct::Watch, "fed and back with its flock, it can watch the player again");
		}
		// called from the diary (no food): a befriended bird comes to the empty palm, from near and from far
		for (const float Far : { 25.f, 600.f })
		{
			Lone(W, "GreatTit", P);
			W.Birds[0].Pos = P + V3(Far, 0.f, 0.f);
			const V3 Feet = P + V3(-2.f, 0.f, 0.f);
			W.Player.bPresent = true;
			W.Player.Feet = Feet;
			W.Player.Eye = Feet + V3(0.f, 0.f, 1.65f);
			W.Player.bOffer = false;
			W.Player.Palm = W.Player.Eye + V3(0.4f, 0.f, -0.3f);
			W.Camera = W.Player.Eye;
			const bool bOk = W.Summon(0, W.Player.Palm, Feet + V3(45.f, 10.f, 18.f), 80.f);
			float Ate = -1.f;
			bool bFled = false;
			for (int K = 0; K < 60 * 60 && Ate < 0.f; K++)
			{
				W.Step(1.f / 60.f);
				for (const FEvent& E : W.Events)
				{
					if (E.Kind == EEvent::Eat && E.Bird == 0)
					{
						Ate = K / 60.f;
					}
					bFled |= E.Kind == EEvent::Flee && E.Bird == 0;
				}
				W.Events.clear();
			}
			Check(R, !bFled, "a called bird does not flee");
			std::printf("great tit called from %.0f m: on the palm after %.1f s\n", Far, Ate);
			Check(R, bOk && Ate > 0.f && Ate < 40.f, "a called bird comes to the empty palm");
			Check(R, (W.Birds[0].Pos - W.Player.Palm).Len() < 0.05f, "and sits on it");
			W.CancelSummon();
			for (int K = 0; K < 3 * 60; K++)
			{
				W.Step(1.f / 60.f);
				W.Events.clear();
			}
			Check(R, W.Birds[0].Act != EAct::Eat && W.Birds[0].Act != EAct::Approach, "let go, it goes back to its flock");
		}
		// the same with a sharp mouse turn on the way: it gets uneasy before it flies
		{
			Lone(W, "GreatTit", P);
			std::map<int, float> First;
			Run(W, { P + V3(-30.f, 0.f, 0.f), P + V3(-3.f, 0.f, 0.f), 0.5f, true, 420.f, true, 5.f }, EEvent::Flee, D, &First);
			auto At = [&](EEvent E) { return First.count((int)E) ? First[(int)E] : -1.f; };
			Check(R, At(EEvent::Flee) >= 0.f, "sharp mouse turns scare it off");
			Check(R, At(EEvent::Watch) >= 0.f && At(EEvent::Watch) < At(EEvent::Flee), "it watches (uneasy) before it flies");
		}
		// running at a rook: it flees away from the player
		{
			Lone(W, "Rook", P);
			Run(W, { P + V3(-80.f, 0.f, 0.f), P, 6.f, false }, EEvent::Flee, D);
			const FBird& B = W.Birds[0];
			Check(R, B.Pos.X > P.X - 5.f || B.Site == 1, "the rook flies away from the runner, not past them");
		}
		// after a fright it stays wary and keeps away from the person (who stands where the bird was)
		{
			Lone(W, "HouseSparrow", P);
			Run(W, { P + V3(-25.f, 0.f, 0.f), P + V3(-0.5f, 0.f, 0.f), 5.5f, false }, EEvent::Flee, D);
			// stand still at the spot for 40 s more
			float MinAlert = 1.f, Closest = 1e9f;
			bool bLandedNear = false;
			const V3 Feet = W.Player.Feet;
			for (int K = 0; K < 40 * 60; K++)
			{
				W.Player.Vel = V3();
				W.Step(1.f / 60.f);
				W.Events.clear();
				const FBird& B = W.Birds[0];
				if (K == 3 * 60 || K == 20 * 60)
				{
					MinAlert = std::min(MinAlert, B.Alert);
				}
				if (!IsAirborne(B.Act))
				{
					const float Dd = (B.Pos - Feet).Len2D();
					Closest = std::min(Closest, Dd);
					bLandedNear |= Dd < 15.f;
				}
			}
			std::printf("sparrow after a fright: alert at 3 s and 20 s >= %.2f; nearest it settled to the person: %.1f m\n", MinAlert, Closest);
			Check(R, MinAlert > 0.3f, "a frightened bird stays alert for tens of seconds");
			Check(R, !bLandedNear, "and doesn't settle near the person again");
		}
		// the pigeons by the door: they keep to their lawn, come back after a scare, and one comes to the hand
		{
			FWorld F;
			F.LoadHabitats(Dir());
			F.DayOfYear = 297.f;
			SunTimes(F.DayOfYear, F.Sunrise, F.Sunset);
			F.Hour = 11.f;
			F.Opt.PopulationScale = 0.f;
			F.Opt.bPredators = false;
			F.Populate();
			const V3 Lawn(-1.93f, 21.5f, F.GroundZ(-1.93f, 21.5f));
			const int First = F.AddFlock(FindSpecies("FeralPigeon"), Lawn, 6, 1.1f);
			F.Camera = Lawn;
			for (int K = 0; K < 600 * 60 / 10; K++)
			{
				F.Step(1.f / 6.f);
				F.Events.clear();
			}
			// someone standing at the door looking at them, then walking out along the path past them
			F.Player.bPresent = true;
			F.Player.Feet = V3(-1.93f - 2.5f, 11.5f + 3.f, 0.f);
			F.Player.Eye = F.Player.Feet + V3(0.f, 0.f, 1.65f);
			F.Player.Facing = (Lawn - F.Player.Eye).Norm();
			int Fled = 0;
			for (int K = 0; K < 30 * 60; K++)
			{
				const float T = K / 60.f;
				F.Player.Vel = T > 10.f && T < 20.f ? V3(0.f, 1.4f, 0.f) : V3();
				F.Player.Feet += F.Player.Vel * (1.f / 60.f);
				F.Player.Eye = F.Player.Feet + V3(0.f, 0.f, 1.65f);
				F.Camera = F.Player.Eye;
				F.Step(1.f / 60.f);
				for (const FEvent& E : F.Events)
				{
					Fled += E.Kind == EEvent::Flee && E.Bird >= First;
					if (E.Kind == EEvent::Flee && E.Bird >= First && std::getenv("BIRD_TRACE"))
					{
						const FBird& Bd = F.Birds[E.Bird];
						std::printf("    t %.1f bird %d flees at %.1f m from the person, alert %.2f target %d\n", T, E.Bird, (Bd.Pos - F.Player.Feet).Len2D(), Bd.Alert, Bd.Target);
					}
				}
				F.Events.clear();
			}
			std::printf("door pigeons: %d flushes while someone stood at the door 10 s and walked past them on the grass 2.5 m off the path\n", Fled);
			Check(R, Fled == 0, "the door pigeons let you walk past on the path");
			F.Player.bPresent = false;
			float Far = 0.f;
			for (int I = First; I < First + 6; I++)
			{
				Far = std::max(Far, (F.Birds[I].Pos - Lawn).Len2D());
			}
			std::printf("door pigeons after 10 min alone: farthest %.1f m from their lawn\n", Far);
			Check(R, Far < 4.f, "the door pigeons stay on their lawn");
			F.Scare(Lawn, 20.f, 2.f);
			float Away = 0.f;
			for (int K = 0; K < 150 * 6; K++)
			{
				F.Step(1.f / 6.f);
				F.Events.clear();
				if (K == 20 * 6)
				{
					for (int I = First; I < First + 6; I++)
					{
						Away = std::max(Away, (F.Birds[I].Pos - Lawn).Len2D());
					}
				}
			}
			Far = 0.f;
			for (int I = First; I < First + 6; I++)
			{
				Far = std::max(Far, (F.Birds[I].Pos - Lawn).Len2D());
			}
			std::printf("door pigeons after a bang: up to %.1f m away at 20 s, back within %.1f m at 150 s\n", Away, Far);
			Check(R, Away > 15.f && Away < 300.f && Far < 4.f, "they fly off from a bang, stay near, and come back");
		}
		// a flock: one flushes, the others follow
		{
			FWorld F;
			F.LoadHabitats(Dir());
			F.DayOfYear = 297.f;
			SunTimes(F.DayOfYear, F.Sunrise, F.Sunset);
			F.Hour = 11.f;
			F.Camera = Door;
			F.Populate();
			int Flock = -1;
			for (int G = 0; G < (int)F.Groups.size(); G++)
			{
				if (SpeciesTable()[F.Groups[G].Species].Id == "FeralPigeon" && F.Groups[G].Members.size() >= 8)
				{
					Flock = G;
					break;
				}
			}
			if (Flock >= 0)
			{
				const FGroup& G = F.Groups[Flock];
				// put the player on them, still; then run a step into the flock
				int OnGround = 0;
				for (int Id : G.Members)
				{
					OnGround += !IsAirborne(F.Birds[Id].Act);
				}
				const V3 C = F.Birds[G.Members[0]].Pos;
				F.Camera = C;
				F.Player.bPresent = true;
				F.Player.Feet = C + V3(-2.f, 0.f, 0.f);
				F.Player.Eye = F.Player.Feet + V3(0.f, 0.f, 1.65f);
				F.Player.Vel = V3(6.f, 0.f, 0.f);
				int Fled = 0;
				for (int K = 0; K < 120; K++)
				{
					F.Step(1.f / 60.f);
					for (const FEvent& E : F.Events)
					{
						Fled += E.Kind == EEvent::Flee && F.Birds[E.Bird].Group == Flock;
					}
					F.Events.clear();
				}
				if (std::getenv("BIRD_TRACE"))
				{
					for (int Id : G.Members)
					{
						const FBird& B = F.Birds[Id];
						std::printf("    %d %s alert %.2f d %.1f tier %d delay %.2f\n", Id, ActName(B.Act), B.Alert, (B.Pos - F.Player.Feet).Len(), B.Tier, B.Delay);
					}
				}
				std::printf("pigeon flock of %zu (%d on the ground): %d fled within 2 s of a run into it\n", G.Members.size(), OnGround, Fled);
				Check(R, Fled >= (int)(OnGround * 0.7f), "the flock goes up together");
			}
		}
		// cats and dogs (the animal life): no player, an animal coming straight at a lone bird
		{
			auto Beast = [&](const char* Sp, bool bCat, bool bStalk, float Speed)
			{
				Lone(W, Sp, P);
				W.Player.bPresent = false;
				V3 M = P + V3(-40.f, 0.f, 0.f);
				for (float T = 0.f; T < 40.f / Speed + 3.f; T += 1.f / 60.f)
				{
					W.Beasts.assign(1, FBeast{ M, V3(Speed, 0.f, 0.f), bCat, bStalk });
					W.Camera = M;
					W.Step(1.f / 60.f);
					for (const FEvent& E : W.Events)
					{
						if (E.Kind == EEvent::Flee && E.Bird == 0)
						{
							return (P - M).Len2D();
						}
					}
					W.Events.clear();
					M.X += Speed / 60.f;
				}
				return -1.f;
			};
			const float PigeonDog = Beast("FeralPigeon", false, false, 5.f);
			const float PigeonCat = Beast("FeralPigeon", true, false, 0.7f);
			const float SparrowDog = Beast("HouseSparrow", false, false, 5.f);
			const float SparrowCat = Beast("HouseSparrow", true, false, 0.7f);
			const float SparrowStalk = Beast("HouseSparrow", true, true, 0.28f);
			std::printf("animals at a bird: pigeon flushes from a running dog at %.1f m, a walking cat %.1f m; sparrow dog %.1f, cat %.1f, stalking cat %.1f m\n",
				PigeonDog, PigeonCat, SparrowDog, SparrowCat, SparrowStalk);
			Check(R, PigeonDog > 3.f && SparrowDog > 5.f, "a running dog puts birds up from well off");
			Check(R, SparrowCat > 2.f && SparrowCat < SparrowDog, "a walking cat puts a sparrow up nearer");
			Check(R, SparrowStalk > 0.f && SparrowStalk < SparrowCat, "a stalking cat gets closer still");
		}
		Feeders(R);
		Ranged(R);
		Lures(R);
		Routines(R);
		Brook(R);
		int CorvidPasses = 0;
		R.Fail += CorvidTests(&CorvidPasses);
		R.Pass += CorvidPasses;
		int NestPasses = 0;
		R.Fail += NestTests(&NestPasses);
		R.Pass += NestPasses;
		int VoicePasses = 0;
		R.Fail += VoiceTests(&VoicePasses);
		R.Pass += VoicePasses;
		int HabitPasses = 0;
		R.Fail += HabitTests(&HabitPasses);
		R.Pass += HabitPasses;
		int WeatherPasses = 0;
		R.Fail += WeatherTests(&WeatherPasses);
		R.Pass += WeatherPasses;
		std::printf("birdsim test: %d passed, %d failed\n", R.Pass, R.Fail);
		return R.Fail ? 1 : 0;
	}
}

std::string BirdDataDir()
{
	return Dir();
}

/**
 * bench [hour seconds hz]: the cost of FWorld::Step as the game calls it (UBirdLifeSubsystem::Tick: once a frame with the
 * frame's time). The world is set up as UBirdLifeSubsystem::Start does (the month's migrants away, the long wire pieces
 * removed, a fifth of the groups round the club's door, the door's pigeons); the hero walks a slow circle where the most
 * birds are within the near tier (40 m: they think every frame). The engine's callbacks (Perch, Probe, Sight: traces)
 * are not here, so this is the sim's own cost. Prints ms per step and a checksum of the final state: an optimisation
 * that changes anything changes the checksum.
 */
static int Bench(int Argc, char** Argv)
{
	const float Start = Argc > 2 ? (float)std::atof(Argv[2]) : 12.f;
	const float Seconds = Argc > 3 ? (float)std::atof(Argv[3]) : 60.f;
	const float Hz = Argc > 4 ? (float)std::atof(Argv[4]) : 60.f;
	const float Dt = 1.f / Hz;
	FWorld W;
	if (!W.LoadHabitats(Dir()))
	{
		std::fprintf(stderr, "birdsim: %s\n", W.LastError.c_str());
		return 1;
	}
	W.Opt.Seed = 20261024u;
	W.Opt.bMigration = true;
	W.DayOfYear = 297.f;
	ApplyMonths(W.DayOfYear);
	for (FSite& Site : W.Sites)
	{
		if (Site.Kind == EHabitat::Wire && (Site.B - Site.A).Len() > 5.f)
		{
			Site.Flags |= 8;
		}
	}
	W.RemoveSites(8);
	SunTimes(W.DayOfYear, W.Sunrise, W.Sunset);
	W.Hour = Start;
	W.Opt.Focus = V3(0.f, 12.f, 0.f);
	W.Opt.FocusShare = 0.2f;
	W.Camera = Door + V3(0.f, 0.f, 1.7f);
	W.Populate();
	const int Pigeon = FindSpecies("FeralPigeon");
	if (Pigeon >= 0)
	{
		V3 Terrace = Door + V3(0.f, 6.f, 0.f);
		Terrace.Z = W.GroundZ(Terrace.X, Terrace.Y);
		W.AddFlock(Pigeon, Terrace, 6, 1.1f);
	}
	// the busiest spot: the bird with the most others within the near tier
	V3 Centre = Door;
	int Most = -1;
	for (const FBird& A : W.Birds)
	{
		if (A.bGone)
		{
			continue;
		}
		int Near = 0;
		for (const FBird& B : W.Birds)
		{
			Near += !B.bGone && (B.Pos - A.Pos).Len() < W.Opt.NearDist ? 1 : 0;
		}
		if (Near > Most)
		{
			Most = Near;
			Centre = A.Pos;
		}
	}
	Centre.Z = W.GroundZ(Centre.X, Centre.Y);
	int Live = 0;
	for (const FBird& B : W.Birds)
	{
		Live += B.bGone ? 0 : 1;
	}
	std::printf("birdsim bench: %zu sites, %zu birds (%d here this month) in %zu groups; hero circles (%.0f, %.0f, %.0f) with %d birds within %.0f m; hour %.1f, %.0f s at %.0f Hz\n",
		W.Sites.size(), W.Birds.size(), Live, W.Groups.size(), Centre.X, Centre.Y, Centre.Z, Most, W.Opt.NearDist, Start, Seconds, Hz);
	const int Steps = (int)(Seconds * Hz);
	const int Warm = (int)(5.f * Hz);          // the first seconds (everybody's first thought) are not timed
	std::vector<double> Ms;
	Ms.reserve((size_t)Steps);
	long TierSum[4] = {};
	float MigrationTimer = 0.f;
	for (int I = -Warm; I < Steps; I++)
	{
		const float T = (float)(I + Warm) * Dt;
		W.Hour = std::fmod(Start + T / 3600.f, 24.f);
		// the hero at a walk (1.4 m/s) round a circle of 12 m
		const float Ang = T * 1.4f / 12.f;
		V3 Feet = Centre + V3(12.f * std::cos(Ang), 12.f * std::sin(Ang), 0.f);
		Feet.Z = W.GroundZ(Feet.X, Feet.Y);
		W.Player.bPresent = true;
		W.Player.Feet = Feet;
		W.Player.Eye = Feet + V3(0.f, 0.f, 1.65f);
		W.Player.Vel = V3(-1.4f * std::sin(Ang), 1.4f * std::cos(Ang), 0.f);
		W.Player.Facing = V3(-std::sin(Ang), std::cos(Ang), 0.f);
		W.Player.Palm = W.Player.Eye + V3(0.45f, 0.f, -0.3f);
		W.Camera = W.Player.Eye;
		MigrationTimer -= Dt;
		if (MigrationTimer <= 0.f)
		{
			MigrationTimer = 5.f;
			W.UpdateMigration();
		}
		const auto A = std::chrono::steady_clock::now();
		W.Step(Dt);
		const double StepMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - A).count();
		W.Events.clear();
		if (I >= 0)
		{
			Ms.push_back(StepMs);
			for (const FBird& B : W.Birds)
			{
				TierSum[B.Tier & 3] += B.bGone ? 0 : 1;
			}
		}
	}
	// FNV-1a over every bird's state
	uint64_t Sum = 1469598103934665603ull;
	auto Mix = [&Sum](const void* P, size_t N)
	{
		const unsigned char* C = (const unsigned char*)P;
		for (size_t K = 0; K < N; K++)
		{
			Sum = (Sum ^ C[K]) * 1099511628211ull;
		}
	};
	for (const FBird& B : W.Birds)
	{
		const int Act = (int)B.Act;
		const float F[] = { B.Pos.X, B.Pos.Y, B.Pos.Z, B.Vel.X, B.Vel.Y, B.Vel.Z, B.Yaw, B.Alert, B.Trust, B.Hunger, B.ActTime, B.ActLen, B.Spot.X, B.Spot.Y, B.Spot.Z, B.CallTimer };
		const int N[] = { Act, B.Site, B.Target, (int)B.Tier, (int)B.bGone, (int)B.Habit, (int)B.Rng, (int)B.VoiceRng };
		Mix(F, sizeof F);
		Mix(N, sizeof N);
	}
	std::vector<double> Sorted = Ms;
	std::sort(Sorted.begin(), Sorted.end());
	double Total = 0.0;
	for (double M : Ms)
	{
		Total += M;
	}
	const size_t Count = Ms.size();
	std::printf("birdsim bench: tiers on average near %ld mid %ld far %ld dormant %ld\n", TierSum[0] / (long)Count, TierSum[1] / (long)Count, TierSum[2] / (long)Count, TierSum[3] / (long)Count);
	std::printf("birdsim bench: %zu steps: mean %.4f ms, p50 %.4f, p95 %.4f, p99 %.4f, max %.4f ms per step\n", Count, Total / (double)Count,
		Sorted[Count / 2], Sorted[Count * 95 / 100], Sorted[Count * 99 / 100], Sorted.back());
	std::printf("birdsim bench: checksum %016llx\n", (unsigned long long)Sum);
	return 0;
}

int main(int Argc, char** Argv)
{
	const char* Mode = Argc > 1 ? Argv[1] : "day";
	if (!std::strcmp(Mode, "day"))
	{
		return Day(Argc, Argv);
	}
	if (!std::strcmp(Mode, "trace") && Argc > 5)
	{
		// trace <species> <speed> <crouch 0/1> <offer 0/1> [stop_short wait]: one walk at a lone bird, printed
		setenv("BIRD_TRACE", "1", 1);
		FWorld W;
		V3 P(100.f, 100.f, 0.f);
		Lone(W, Argv[2], P);
		float D;
		const float Short = Argc > 6 ? (float)std::atof(Argv[6]) : 0.f;
		const float Wait = Argc > 7 ? (float)std::atof(Argv[7]) : 5.f;
		Run(W, { P + V3(-30.f, 0.f, 0.f), P + V3(-Short, 0.f, 0.f), (float)std::atof(Argv[3]), Argv[4][0] == '1', 0.f, Argv[5][0] == '1', Wait }, EEvent::Flee, D);
		return 0;
	}
	if (!std::strcmp(Mode, "test"))
	{
		return Test();
	}
	if (!std::strcmp(Mode, "bench"))
	{
		return Bench(Argc, Argv);
	}
	std::fprintf(stderr, "usage: birdsim day [start hours] | test | bench [hour seconds hz]\n");
	return 2;
}
