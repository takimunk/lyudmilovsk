// The sea railway's timetable outside the engine (Private/Railway/RailRun.cpp). tools/railsim/run.sh test|table
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Railway/RailRun.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace LyudRail;

static int Fails = 0;
static void Check(bool bOk, const char* What)
{
	std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What);
	Fails += bOk ? 0 : 1;
}

int main(int Argc, char** Argv)
{
	const std::string Mode = Argc > 1 ? Argv[1] : "test";
	std::ifstream F("unreal/Lyudmilovsk/Content/Railway/railway_built.json");
	std::stringstream Ss;
	Ss << F.rdbuf();
	FRunParams P;
	std::string Err;
	if (!LoadParams(Ss.str(), P, Err))
	{
		std::printf("cannot read railway_built.json: %s\n", Err.c_str());
		return 2;
	}
	FRun Run;
	Run.Build(P);
	const FRunParams& Q = Run.Params();
	std::printf("one way %.0f s (%.1f min), round trip %.0f s, period %.0f s, %zu stops\n", Run.OneWaySeconds(), Run.OneWaySeconds() / 60,
		Run.CycleSeconds(), Q.Period, Q.Stops.size());
	if (Mode == "table")
	{
		for (double t = 0; t < Q.Period; t += 30)
		{
			const FTrainState S = Run.At(t);
			std::printf("%5.0f s %8.1f m %6.2f m/s dir %+d stop %d doors %d vis %d svc %d\n", t, S.S, S.V, S.Dir, S.Stop, S.bDoorsOpen, S.bVisible, S.bInService);
		}
		return 0;
	}
	// smooth: no jump of more than VMax*dt, no speed over the limits, acceleration bounded
	double LastS = Run.At(0).S, MaxJump = 0, MaxV = 0, MaxA = 0, LastV = 0;
	for (double t = 0.5; t < Q.Period * 2; t += 0.5)
	{
		const FTrainState S = Run.At(t);
		if (S.bInService)
		{
			MaxJump = std::max(MaxJump, std::fabs(S.S - LastS));
			MaxV = std::max(MaxV, std::fabs(S.V));
			MaxA = std::max(MaxA, std::fabs(std::fabs(S.V) - std::fabs(LastV)) / 0.5);
		}
		LastS = S.S;
		LastV = S.V;
	}
	std::printf("  max step %.2f m / 0.5 s, max speed %.2f, max accel %.2f\n", MaxJump, MaxV, MaxA);
	Check(MaxJump < Q.VMax * 0.5 + 0.5, "no jumps while in service");
	Check(MaxV <= Q.VMax + 0.01, "never over VMax");
	Check(MaxA <= 1.2, "acceleration bounded (the last creep onto the mark is the sharpest)");
	// every stop is served both ways, doors open while standing there
	for (int k = 0; k < int(Q.Stops.size()); k++)
	{
		for (int d = -1; d <= 1; d += 2)
		{
			const double T = Run.NextDoorsOpen(k, d, 100.0);
			const FTrainState S = Run.At(T + 1.0);
			char Msg[160];
			std::snprintf(Msg, sizeof Msg, "stop %s dir %+d: doors open at %.0f s, train at %.1f (stop %.1f) doors %d", Q.Stops[k].Id.c_str(), d, T, S.S,
				Q.Stops[k].S, S.bDoorsOpen);
			Check(T >= 100.0 && std::fabs(S.S - Q.Stops[k].S) < 0.5 && S.bDoorsOpen && S.Stop == k && S.Dir == d, Msg);
		}
	}
	const int B = Run.FindStop("beach"), I = Run.FindStop("island");
	const double Ride = Run.RideSeconds(B, I, 1), Back = Run.RideSeconds(I, B, -1);
	std::printf("  beach -> island %.0f s, back %.0f s\n", Ride, Back);
	Check(Ride > 120 && Ride < 600 && Back > 120 && Back < 600, "rides between the halts take minutes");
	// hidden in the tunnel and past the horizon, seen between
	Check(!Run.At(1.0).bVisible, "starts unseen in the tunnel");
	int Dir = 0;
	const double Pass = Run.NextPass(Q.PortalS + 6.0, 0.0, &Dir);
	Check(Pass > 0 && Dir == 1, "the crossing sees an outbound train first");
	Check(Run.At(Pass).bVisible, "seen at the crossing");
	// the Yellow Arrow: the day's 07:00 run for sure, a rare other run by chance (docs/railway.md "The Yellow Arrow")
	{
		const double Day0 = 321.0 * 86400.0;     // 2026-11-18 on the timetable's clock (any whole day)
		double Dep = -1.0;
		int Hours = 0;
		for (double t = Day0; t < Day0 + 86400.0; t += 60.0)
		{
			const FTrainState S = Run.At(t);
			if (S.Phase < 60.0 && Run.IsYellowArrowHour(S.RunStart))
			{
				Hours++;
				Dep = S.RunStart;
			}
		}
		std::printf("  yellow arrow: leaves the tunnel at %02d:%02d\n", int(std::fmod(Dep, 86400.0) / 3600), int(std::fmod(Dep, 3600.0) / 60));
		Check(Hours == 1, "one guaranteed Yellow Arrow a day");
		Check(Q.YellowArrowAt < 0 || std::fabs((Dep - Day0) - Q.YellowArrowAt) < Q.Period, "it leaves the tunnel at its hour");
		Check(Run.At(Dep + 600.0).bYellowArrow, "the whole run is yellow");
		// the rare others over a year: about the chance of the other runs, every day still has its 07:00 one
		int Runs = 0, Extra = 0, Days = 0, MaxDay = 0;
		for (int d = 0; d < 365; d++)
		{
			int Today = 0;
			bool bHour = false;
			for (double t = (321.0 + d) * 86400.0 + 1.0; t < (322.0 + d) * 86400.0; t += Q.Period)
			{
				const double Start = t - 1.0;
				Runs++;
				if (Run.IsYellowArrow(Start))
				{
					Today++;
					bHour = bHour || Run.IsYellowArrowHour(Start);
					Extra += Run.IsYellowArrowHour(Start) ? 0 : 1;
				}
			}
			Days += bHour ? 1 : 0;
			MaxDay = std::max(MaxDay, Today);
		}
		const double Share = double(Extra) / double(Runs - 365);
		std::printf("  yellow arrow over a year: %d extra runs (%.1f%% of the others), at most %d a day\n", Extra, Share * 100.0, MaxDay);
		Check(Days == 365, "every day has its 07:00 Yellow Arrow");
		Check(Q.YellowArrowChance <= 0 || (Share > Q.YellowArrowChance * 0.5 && Share < Q.YellowArrowChance * 1.6), "the rare others come about as often as the chance");
		Check(Run.At(Dep + Q.Period + 600.0).bYellowArrow == Run.IsYellowArrow(Dep + Q.Period), "the next run's colour is its own");
		Check(std::fabs(Run.NextYellowArrow(Day0 + Q.YellowArrowAt) - Dep) < 1.0, "NextYellowArrow finds the 07:00 run");
		const double After = Run.NextYellowArrow(Dep + 1.0);
		Check(After > Dep && After <= Dep + 86400.0 + 1.0 && Run.IsYellowArrow(After), "and the next one after it");
		// its outbound doors open at the beach halt minutes after it leaves: the ride the hero catches at ~7
		const double Doors = Run.NextDoorsOpen(B, 1, Dep);
		Check(Doors > Dep && Doors - Dep < 600.0 && Run.At(Doors + 1.0).bYellowArrow, "it stops at the beach halt on the way out");
		std::printf("  yellow arrow doors at the beach halt: %02d:%02d:%02d\n", int(std::fmod(Doors, 86400.0) / 3600),
			int(std::fmod(Doors, 3600.0) / 60), int(std::fmod(Doors, 60.0)));
	}
	return Fails ? 1 : 0;
}
