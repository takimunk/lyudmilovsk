// The wolf pack outside the engine: tools/wolfsim/run.sh test|night. Reads the flat wolves.txt that flatten.py writes.
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Animals/WolfPack.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace LyudWolves;

static int Fails = 0;
static void Check(bool bOk, const char* What, const std::string& Detail = "")
{
	std::printf("%s  %s %s\n", bOk ? "ok  " : "FAIL", What, Detail.c_str());
	Fails += bOk ? 0 : 1;
}

static bool Load(const char* Path, FPack& P)
{
	std::ifstream F(Path);
	if (!F)
	{
		return false;
	}
	std::string Line;
	while (std::getline(F, Line))
	{
		std::istringstream S(Line);
		std::string K;
		S >> K;
		if (K == "den")
		{
			S >> P.Den.X >> P.Den.Y >> P.DenR;
		}
		else if (K == "rock")
		{
			FRock R;
			S >> R.Id >> R.At.X >> R.At.Y >> R.Z;
			P.Rocks.push_back(R);
		}
		else if (K == "route")
		{
			FRoute R;
			int N = 0;
			S >> R.From >> R.To >> N;
			for (int I = 0; I < N; I++)
			{
				V2 Q;
				S >> Q.X >> Q.Y;
				R.Points.push_back(Q);
			}
			P.Routes.push_back(R);
		}
		else if (K == "wolf")
		{
			FWolfSpec W;
			std::string Voice;
			S >> W.Id >> W.Role >> W.Coat >> W.Size >> Voice >> W.Pitch;
			W.Voice = Voice == "low" ? EVoice::Low : (Voice == "high" ? EVoice::High : EVoice::Yip);
			P.Specs.push_back(W);
		}
	}
	P.Init();
	return !P.Specs.empty() && !P.Rocks.empty();
}

struct FRun
{
	int Howls = 0, Sessions = 0, MaxTogether = 0;
	double FirstHowlAt = -1.0, ArrivedAt = -1.0, HomeAt = -1.0;
	bool bNaN = false;
	float MaxSpread = 0.f;
};

static FRun Simulate(FPack& P, FInput In, double Seconds, double NightFrom, double NightTo, bool bLog, double PlayerFrom = -1.0, double PlayerTo = -1.0)
{
	FRun R;
	std::vector<FHowlEvent> Ev;
	const float Dt = 1.f / 30.f;
	In.Dt = Dt;
	double T = 0.0;
	double NextLog = 0.0;
	while (T < Seconds)
	{
		In.bNight = T >= NightFrom && T < NightTo;
		In.bPlayer = PlayerFrom >= 0.0 && T >= PlayerFrom && T < PlayerTo;
		if (In.bPlayer)
		{
			// a walker coming straight at the pack's middle at 1.4 m/s from 60 m
			const V2 C = P.Centre();
			const float Left = std::max(0.f, 60.f - 1.4f * (float)(T - PlayerFrom));
			In.Player = C + V2(1.f, 0.f) * Left;
			In.PlayerSpeed = 1.4f;
		}
		Ev.clear();
		P.Step(In, Ev);
		for (const FHowlEvent& E : Ev)
		{
			R.Howls++;
			R.Sessions += E.bLeader ? 1 : 0;
			if (R.FirstHowlAt < 0.0)
			{
				R.FirstHowlAt = T;
			}
			// the game answers with the sound's length: 5-9 s over the pitch
			P.SetHowlLength(E.Wolf, (5.f + (float)(E.Variant % 40) / 10.f) / E.Pitch);
		}
		R.MaxTogether = std::max(R.MaxTogether, P.Howling());
		if (R.ArrivedAt < 0.0 && (P.Phase == EPhase::Settle || P.Phase == EPhase::Howl) && T > NightFrom)
		{
			R.ArrivedAt = T;
		}
		if (R.HomeAt < 0.0 && T > NightTo && P.Phase == EPhase::Den)
		{
			R.HomeAt = T;
		}
		const V2 C = P.Centre();
		for (const FWolf& W : P.Wolves)
		{
			if (!std::isfinite(W.Pos.X) || !std::isfinite(W.Pos.Y) || !std::isfinite(W.Yaw))
			{
				R.bNaN = true;
			}
			if (P.Phase == EPhase::Howl || P.Phase == EPhase::Rest)
			{
				R.MaxSpread = std::max(R.MaxSpread, (W.Pos - C).Len());
			}
		}
		if (bLog && T >= NextLog)
		{
			std::printf("%7.0f s  %-6s rock %d  howling %d  centre %.0f %.0f  %s\n", T, FPack::PhaseName(P.Phase), P.Rock, P.Howling(), C.X, C.Y, P.LastWhy.c_str());
			NextLog += 10.0;
		}
		T += Dt;
	}
	return R;
}

int main(int Argc, char** Argv)
{
	if (Argc < 2)
	{
		std::fprintf(stderr, "usage: wolfsim wolves.txt test|night\n");
		return 2;
	}
	const std::string Mode = Argc > 2 ? Argv[2] : "test";
	FInput Base;
	Base.MoonAltDeg = 15.f;
	Base.MoonDir = V2(-1.f, 0.1f);    // the east (map -X), where the moon rises behind the Old Cone seen from the meadow
	Base.MoonLit = 0.9f;
	Base.NightIndex = 3;

	if (Mode == "night")
	{
		FPack P;
		if (!Load(Argv[1], P))
		{
			return 2;
		}
		FInput In = Base;
		In.bNight = false;
		P.Reset(In);
		Simulate(P, In, 3 * 3600.0, 600.0, 2.5 * 3600.0, true);
		return 0;
	}

	{
		FPack P;
		Check(Load(Argv[1], P), "data loads", std::to_string(P.Specs.size()) + " wolves, " + std::to_string(P.Rocks.size()) + " rocks, " + std::to_string(P.Routes.size()) + " routes");
		FInput In = Base;
		In.bNight = false;
		P.Reset(In);
		Check(P.Phase == EPhase::Den, "by day the pack is at the den");
		const FRun R = Simulate(P, In, 4 * 3600.0, 300.0, 3 * 3600.0, false);
		char B[256];
		std::snprintf(B, sizeof B, "arrived %.0f s after dusk, first howl %.0f s, %d sessions, %d howls, up to %d together, home %.0f s", R.ArrivedAt - 300.0, R.FirstHowlAt - 300.0, R.Sessions, R.Howls, R.MaxTogether, R.HomeAt);
		Check(R.ArrivedAt > 0.0 && R.ArrivedAt - 300.0 < 900.0, "after dusk the pack walks up to the Old Cone within 15 min", B);
		Check(R.FirstHowlAt > 0.0 && R.FirstHowlAt - 300.0 < 1100.0, "and howls at the moon soon after");
		Check(R.Sessions >= 12 && R.Sessions <= 60, "a moonlit night has a few sessions an hour", std::to_string(R.Sessions));
		Check(R.MaxTogether >= 4, "the chorus: at least four wolves howl at once", std::to_string(R.MaxTogether));
		Check(R.HomeAt > 0.0 && R.HomeAt - 3 * 3600.0 < 1500.0, "at dawn they go home to the den");
		Check(!R.bNaN, "no NaN");
		Check(R.MaxSpread < 14.f, "on a rock they keep together", std::to_string(R.MaxSpread));
	}
	{
		FPack P;
		Load(Argv[1], P);
		FInput In = Base;
		In.MoonAltDeg = -20.f;
		In.bNight = true;
		P.Reset(In);
		const FRun R = Simulate(P, In, 3 * 3600.0, 0.0, 1e9, false);
		FPack Q;
		Load(Argv[1], Q);
		FInput Moon = Base;
		Moon.bNight = true;
		Q.Reset(Moon);
		const FRun M = Simulate(Q, Moon, 3 * 3600.0, 0.0, 1e9, false);
		Check(R.Sessions < M.Sessions, "with no moon they howl less", std::to_string(R.Sessions) + " vs " + std::to_string(M.Sessions));
	}
	{
		FPack P;
		Load(Argv[1], P);
		FInput In = Base;
		In.bNight = true;
		P.Reset(In);
		Simulate(P, In, 60.0, 0.0, 1e9, false);
		const V2 Before = P.Centre();
		const FRun R = Simulate(P, In, 60.0, 0.0, 1e9, false, 0.0, 60.0);
		const float Moved = (P.Centre() - Before).Len();
		Check(Moved > 25.f, "a person walking up makes them move off", std::to_string(Moved) + " m");
		Simulate(P, In, 300.0, 0.0, 1e9, false);
		Check(P.Phase != EPhase::Wary, "and they come back once the person is gone", FPack::PhaseName(P.Phase));
		(void)R;
	}
	{
		FPack P;
		Load(Argv[1], P);
		FInput In = Base;
		In.bNight = true;
		In.bShy = false;
		P.Reset(In);
		P.ForceHowl(In, P.FindRock("old_cone"), true);
		const FRun R = Simulate(P, In, 180.0, 0.0, 1e9, false);
		Check(R.FirstHowlAt >= 0.0 && R.FirstHowlAt < 0.5, "the shot: howling at once", std::to_string(R.FirstHowlAt));
		Check(R.Sessions >= 3, "the shot: sessions back to back", std::to_string(R.Sessions) + " in 3 min");
		Check(R.MaxTogether >= 5, "the shot: a full chorus", std::to_string(R.MaxTogether));
		float Worst = 0.f;
		for (const FWolf& W : P.Wolves)
		{
			Worst = std::max(Worst, std::fabs(AngleDiff(W.Yaw, YawOf(In.MoonDir))));
		}
		Check(Worst < 0.6f, "the shot: every wolf faces the moon", std::to_string(Worst * 57.3f) + " deg worst");
		const V2 C = P.Rocks[P.FindRock("old_cone")].At;
		Check((P.Centre() - C).Len() < 6.f, "the shot: on the Old Cone's top");
	}
	std::printf(Fails ? "%d FAILED\n" : "all passed\n", Fails);
	return Fails ? 1 : 0;
}
