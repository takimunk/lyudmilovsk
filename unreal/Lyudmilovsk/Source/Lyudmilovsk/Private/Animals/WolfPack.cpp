#include "WolfPack.h"

#include <algorithm>
#include <cmath>

namespace LyudWolves
{
	namespace
	{
		constexpr float WPi = 3.14159265f;

		uint32_t WolfHash(uint32_t A, uint32_t B = 0, uint32_t C = 0)
		{
			uint32_t H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u ^ (C + 0x165667B1u) * 0xC2B2AE3Du;
			H ^= H >> 15;
			H *= 0x2C1B3C6Du;
			H ^= H >> 12;
			H *= 0x297A2D39u;
			H ^= H >> 15;
			return H;
		}

		float WolfClamp(float V, float A, float B) { return V < A ? A : (V > B ? B : V); }

		V2 WolfNorm(const V2& D)
		{
			const float L = D.Len();
			return L > 1e-4f ? D * (1.f / L) : V2(1.f, 0.f);
		}

		/** Turns Yaw toward Goal at Rate rad/s. */
		float WolfTurnToward(float Yaw, float Goal, float Rate, float Dt)
		{
			const float D = AngleDiff(Goal, Yaw);
			const float Step = Rate * Dt;
			return Yaw + (std::fabs(D) <= Step ? D : (D > 0.f ? Step : -Step));
		}
	}

	float V2::Len() const { return std::sqrt(X * X + Y * Y); }

	float YawOf(const V2& D) { return std::atan2(D.Y, D.X); }

	float AngleDiff(float A, float B)
	{
		float D = std::fmod(A - B + WPi, 2.f * WPi);
		if (D < 0.f)
		{
			D += 2.f * WPi;
		}
		return D - WPi;
	}

	const char* FPack::PhaseName(EPhase P)
	{
		switch (P)
		{
		case EPhase::Den: return "den";
		case EPhase::Travel: return "travel";
		case EPhase::Settle: return "settle";
		case EPhase::Howl: return "howl";
		case EPhase::Rest: return "rest";
		case EPhase::Wary: return "wary";
		}
		return "?";
	}

	const char* FPack::PoseName(EPose P)
	{
		static const char* Names[] = { "Sleep", "Rest", "Sit", "Stand", "Watch", "Sniff", "Groom", "Walk", "Trot", "Howl", "HowlStand" };
		return Names[(int)P];
	}

	float FPack::Rand01()
	{
		Rng = Rng * 1664525u + 1013904223u;
		return (float)((Rng >> 8) & 0xFFFFFF) / 16777216.f;
	}

	void FPack::SeedNight(const FInput& In)
	{
		Rng = WolfHash(1847u, (uint32_t)In.NightIndex) | 1u;
	}

	int FPack::FindRock(const std::string& Id) const
	{
		for (int I = 0; I < (int)Rocks.size(); I++)
		{
			if (Rocks[I].Id == Id)
			{
				return I;
			}
		}
		return -1;
	}

	void FPack::Init()
	{
		Wolves.assign(Specs.size(), FWolf());
		for (FRoute& R : Routes)
		{
			R.Length = 0.f;
			for (size_t I = 1; I < R.Points.size(); I++)
			{
				R.Length += (R.Points[I] - R.Points[I - 1]).Len();
			}
		}
	}

	V2 FPack::Centre() const
	{
		V2 C;
		if (Wolves.empty())
		{
			return Den;
		}
		for (const FWolf& W : Wolves)
		{
			C = C + W.Pos;
		}
		return C * (1.f / (float)Wolves.size());
	}

	int FPack::Howling() const
	{
		int N = 0;
		for (const FWolf& W : Wolves)
		{
			N += W.bHowling ? 1 : 0;
		}
		return N;
	}

	bool FPack::CanHowl(const FInput& In) const
	{
		if (bShot)
		{
			return true;
		}
		if (!In.bNight)
		{
			return false;
		}
		if (MoonUp(In))
		{
			return true;
		}
		// no moon to see: now and then all the same (a third of the sessions), a fixed pick for the night and the session
		return (WolfHash(31u, (uint32_t)In.NightIndex, (uint32_t)(Sessions * 64 + QuietSpells)) % 100u) < 30u;
	}

	V2 FPack::FaceDir(const FInput& In) const
	{
		// toward the moon while it is up or just under the hill line; else out from the den over the land below
		if (In.MoonAltDeg > -1.f)
		{
			return WolfNorm(In.MoonDir);
		}
		if (Rock >= 0 && Rock < (int)Rocks.size())
		{
			return WolfNorm(Rocks[Rock].At - Den);
		}
		return V2(1.f, 0.f);
	}

	void FPack::RockSpots(int RockIndex, const V2& DirIn, std::vector<V2>& OutPos, std::vector<float>& OutYaw) const
	{
		OutPos.clear();
		OutYaw.clear();
		const int N = (int)Wolves.size();
		if (RockIndex < 0 || RockIndex >= (int)Rocks.size() || N == 0)
		{
			return;
		}
		const V2 Dir = WolfNorm(DirIn);
		const V2 Side(-Dir.Y, Dir.X);
		// slots across the line to the moon, the middle ones first: the leaders in the middle and a step forward, the
		// others to either side and a little back (a shallow arc open behind), each nudged off the line
		std::vector<float> Lat(N);
		for (int K = 0; K < N; K++)
		{
			const int Rank = (K + 1) / 2;
			const float Sign = (K % 2) ? 1.f : -1.f;
			Lat[K] = (N % 2 ? (float)Rank * Sign : ((float)Rank - 0.5f * (K == 0 ? -1.f : 1.f)) * Sign) * Opt.SpotGap;
		}
		if (N % 2 == 0)
		{
			for (int K = 0; K < N; K++)
			{
				const int Rank = K / 2;
				Lat[K] = ((float)Rank + 0.5f) * Opt.SpotGap * ((K % 2) ? 1.f : -1.f);
			}
		}
		const V2 C = Rocks[RockIndex].At;
		for (int I = 0; I < N; I++)
		{
			const uint32_t H = WolfHash(7u, (uint32_t)I, (uint32_t)RockIndex);
			const float Jl = ((float)(H & 255u) / 255.f - 0.5f) * 0.9f;
			const float Jf = ((float)((H >> 8) & 255u) / 255.f - 0.5f) * 1.2f;
			const float L = Lat[I] + Jl;
			const float Back = 0.055f * L * L;
			OutPos.push_back(C + Side * L + Dir * (Jf - Back));
			// each looks a little in toward the middle, a little off by its own
			const float Inward = WolfClamp(-L * 0.025f, -0.18f, 0.18f);
			const float Jy = ((float)((H >> 16) & 255u) / 255.f - 0.5f) * 0.36f;
			OutYaw.push_back(YawOf(Dir) + Inward + Jy);
		}
	}

	void FPack::PlaceAtDen(bool bInstant)
	{
		for (int I = 0; I < (int)Wolves.size(); I++)
		{
			FWolf& W = Wolves[I];
			const uint32_t H = WolfHash(11u, (uint32_t)I);
			const float A = (float)(H % 360u) * WPi / 180.f;
			const float R = DenR * (0.25f + 0.7f * (float)((H >> 9) % 100u) / 100.f);
			W.Goal = Den + V2(std::cos(A), std::sin(A)) * R;
			W.GoalYaw = (float)((H >> 17) % 628u) / 100.f - WPi;
			W.bHowling = false;
			W.NextHowlIn = -1.f;
			W.bLook = false;
			if (bInstant)
			{
				W.Pos = W.Goal;
				W.Yaw = W.GoalYaw;
				W.bAtGoal = true;
				W.Speed = 0.f;
				W.Pose = I % 3 ? EPose::Sleep : EPose::Rest;
			}
			else
			{
				W.bAtGoal = false;
			}
			W.IdleTimer = Range(2.f, 20.f);
		}
	}

	void FPack::PlaceOnRock(const FInput& In, bool bInstant)
	{
		FacingDir = FaceDir(In);
		std::vector<V2> P;
		std::vector<float> Y;
		RockSpots(Rock, FacingDir, P, Y);
		for (int I = 0; I < (int)Wolves.size() && I < (int)P.size(); I++)
		{
			FWolf& W = Wolves[I];
			W.Goal = P[I];
			W.GoalYaw = Y[I];
			W.bLook = false;
			if (bInstant)
			{
				W.Pos = W.Goal;
				W.Yaw = W.GoalYaw;
				W.bAtGoal = true;
				W.Speed = 0.f;
				W.Pose = I % 2 ? EPose::Sit : EPose::Stand;
			}
			else
			{
				W.bAtGoal = false;
			}
			W.IdleTimer = Range(1.f, 6.f);
		}
	}

	void FPack::Reset(const FInput& In)
	{
		SeedNight(In);
		Sessions = 0;
		QuietSpells = 0;
		SessionsHere = 0;
		PhaseTime = 0.f;
		Way.clear();
		if (In.bNight || bShot)
		{
			Rock = 0;
			Phase = EPhase::Settle;
			PhaseLength = Range(10.f, 40.f);
			PlaceOnRock(In, true);
			LastWhy = "reset: night, on the first rock";
		}
		else
		{
			Rock = 0;
			Phase = EPhase::Den;
			PhaseLength = Range(30.f, 400.f);
			PlaceAtDen(true);
			LastWhy = "reset: day, at the den";
		}
	}

	bool FPack::BuildWay(int FromRock, int ToRock)
	{
		const std::string A = FromRock < 0 ? std::string("den") : Rocks[FromRock].Id;
		const std::string B = ToRock < 0 ? std::string("den") : Rocks[ToRock].Id;
		Way.clear();
		for (const FRoute& R : Routes)
		{
			if (R.From == A && R.To == B)
			{
				Way = R.Points;
				break;
			}
			if (R.From == B && R.To == A)
			{
				Way.assign(R.Points.rbegin(), R.Points.rend());
				break;
			}
		}
		if (Way.size() < 2)
		{
			// no route in the data: straight there
			Way.clear();
			Way.push_back(FromRock < 0 ? Den : Rocks[FromRock].At);
			Way.push_back(ToRock < 0 ? Den : Rocks[ToRock].At);
		}
		WayLen = 0.f;
		for (size_t I = 1; I < Way.size(); I++)
		{
			WayLen += (Way[I] - Way[I - 1]).Len();
		}
		WayS = 0.f;
		WayTo = ToRock;
		return true;
	}

	V2 FPack::WayPoint(float S, V2* OutDir) const
	{
		if (Way.empty())
		{
			return Den;
		}
		S = WolfClamp(S, 0.f, WayLen);
		for (size_t I = 1; I < Way.size(); I++)
		{
			const V2 D = Way[I] - Way[I - 1];
			const float L = D.Len();
			if (S <= L || I + 1 == Way.size())
			{
				if (OutDir)
				{
					*OutDir = WolfNorm(D);
				}
				return Way[I - 1] + D * (L > 1e-4f ? WolfClamp(S / L, 0.f, 1.f) : 0.f);
			}
			S -= L;
		}
		return Way.back();
	}

	void FPack::StartTravel(int ToRock, const FInput& In)
	{
		const int From = Phase == EPhase::Den ? -1 : Rock;
		BuildWay(From, ToRock);
		Phase = EPhase::Travel;
		PhaseTime = 0.f;
		for (FWolf& W : Wolves)
		{
			W.bHowling = false;
			W.NextHowlIn = -1.f;
			W.bAtGoal = false;
			W.bLook = false;
		}
		LastWhy = ToRock < 0 ? "home to the den" : ("to " + Rocks[ToRock].Id);
		(void)In;
	}

	void FPack::ArriveRock(const FInput& In)
	{
		Phase = EPhase::Settle;
		PhaseTime = 0.f;
		PhaseLength = Range(15.f, 45.f);
		SessionsHere = 0;
		PlaceOnRock(In, false);
		LastWhy = "on " + Rocks[Rock].Id;
	}

	void FPack::StartSession(const FInput& In, std::vector<FHowlEvent>& Out)
	{
		Phase = EPhase::Howl;
		PhaseTime = 0.f;
		SessionStop = bShot ? Range(28.f, 40.f) : Range(Opt.SessionMin, Opt.SessionMax);
		// all turn to the moon (it moved since they came up), on the spot
		FacingDir = FaceDir(In);
		std::vector<V2> P;
		std::vector<float> Y;
		RockSpots(Rock, FacingDir, P, Y);
		const int N = (int)Wolves.size();
		// the leader: the she-wolf and her mate in turn
		int Leader = 0;
		for (int I = 0; I < N; I++)
		{
			if (Specs[I].Role == ((Sessions % 2) == 0 ? "alpha_female" : "alpha_male"))
			{
				Leader = I;
			}
		}
		// the others join in a random order, the pups last, each a second or two after the one before
		std::vector<int> Order;
		for (int I = 0; I < N; I++)
		{
			if (I != Leader)
			{
				Order.push_back(I);
			}
		}
		for (int I = (int)Order.size() - 1; I > 0; I--)
		{
			std::swap(Order[I], Order[(int)(Rand01() * (float)(I + 1)) % (I + 1)]);
		}
		std::stable_partition(Order.begin(), Order.end(), [this](int I) { return Specs[I].Role != "pup"; });
		float T = Range(1.4f, 2.4f);
		for (int I : Order)
		{
			Wolves[I].NextHowlIn = T;
			T += Range(0.7f, 2.0f);
		}
		for (int I = 0; I < N; I++)
		{
			FWolf& W = Wolves[I];
			W.HowlsDone = 0;
			W.bLook = false;
			if (I < (int)Y.size())
			{
				W.GoalYaw = Y[I];
				// a wolf still far off its place walks up first; near it, it turns where it stands
				if ((W.Pos - P[I]).Len() > 1.2f)
				{
					W.Goal = P[I];
					W.bAtGoal = false;
				}
			}
			W.Pose = W.Pose == EPose::Sleep || W.Pose == EPose::Rest || W.Pose == EPose::Groom ? EPose::Sit : W.Pose;
		}
		Sessions++;
		BeginHowl(Leader, true, Out);
		LastWhy = MoonUp(In) ? "howling at the moon" : (bShot ? "howling (shot)" : "howling, no moon");
	}

	void FPack::BeginHowl(int I, bool bLeader, std::vector<FHowlEvent>& Out)
	{
		FWolf& W = Wolves[I];
		const FWolfSpec& S = Specs[I];
		W.bHowling = true;
		W.NextHowlIn = -1.f;
		W.HowlsDone++;
		HowlsTotal++;
		W.HowlLeft = Opt.DefaultHowl * (S.Voice == EVoice::Yip ? 0.5f : 1.f) / std::max(S.Pitch, 0.5f);
		// the leader and the she-wolf on their feet, the rest mostly sitting
		const bool bStand = S.Role == "alpha_male" || (WolfHash(5u, (uint32_t)I, (uint32_t)Sessions) % 100u) < 25u;
		W.Pose = bStand ? EPose::HowlStand : EPose::Howl;
		W.Speed = 0.f;
		FHowlEvent E;
		E.Wolf = I;
		E.Voice = S.Voice;
		E.Pitch = S.Pitch;
		E.Variant = (int)(WolfHash((uint32_t)Sessions, (uint32_t)I, (uint32_t)W.HowlsDone) % 1000u);
		E.bLeader = bLeader;
		Out.push_back(E);
	}

	void FPack::SetHowlLength(int Wolf, float Seconds)
	{
		if (Wolf >= 0 && Wolf < (int)Wolves.size() && Wolves[Wolf].bHowling && Seconds > 0.2f)
		{
			Wolves[Wolf].HowlLeft = Seconds;
		}
	}

	void FPack::StepSession(const FInput& In, std::vector<FHowlEvent>& Out)
	{
		const bool bStarting = PhaseTime < SessionStop;
		for (int I = 0; I < (int)Wolves.size(); I++)
		{
			FWolf& W = Wolves[I];
			const bool bPup = Specs[I].Role == "pup";
			if (W.bHowling)
			{
				W.HowlLeft -= In.Dt;
				if (W.HowlLeft <= 0.f)
				{
					W.bHowling = false;
					// a breath, then the next (the chorus thins out after SessionStop: nobody starts again)
					W.Pose = W.Pose == EPose::HowlStand ? EPose::Stand : EPose::Sit;
					W.NextHowlIn = bStarting ? (bPup ? Range(0.6f, 2.2f) : Range(1.4f, 4.2f)) : -1.f;
				}
			}
			else if (W.NextHowlIn >= 0.f && W.bAtGoal)
			{
				W.NextHowlIn -= In.Dt;
				if (W.NextHowlIn <= 0.f)
				{
					if (bStarting || W.HowlsDone == 0)
					{
						BeginHowl(I, false, Out);
					}
					else
					{
						W.NextHowlIn = -1.f;
					}
				}
			}
			if (!W.bHowling && W.bAtGoal)
			{
				W.Yaw = WolfTurnToward(W.Yaw, W.GoalYaw, 1.6f, In.Dt);
			}
		}
		if (!bStarting && Howling() == 0)
		{
			SessionsHere++;
			Phase = EPhase::Rest;
			PhaseTime = 0.f;
			PhaseLength = bShot ? Range(5.f, 9.f) : Range(Opt.RestMin, Opt.RestMax);
			for (FWolf& W : Wolves)
			{
				W.NextHowlIn = -1.f;
				W.IdleTimer = Range(2.f, 9.f);
			}
			LastWhy = "quiet after a session";
		}
	}

	void FPack::StepWalkers(float Dt, float SpeedGoal)
	{
		for (FWolf& W : Wolves)
		{
			if (W.bAtGoal)
			{
				W.Speed = std::max(0.f, W.Speed - 4.f * Dt);
				if (!W.bHowling)
				{
					W.Yaw = WolfTurnToward(W.Yaw, W.GoalYaw, 1.5f, Dt);
				}
				continue;
			}
			const V2 D = W.Goal - W.Pos;
			const float L = D.Len();
			if (L < 0.25f)
			{
				W.Pos = W.Goal;
				W.bAtGoal = true;
				W.Pose = EPose::Stand;
				W.IdleTimer = Range(1.f, 4.f);
				continue;
			}
			const float Want = L > 3.f ? SpeedGoal : std::max(0.45f, std::min(SpeedGoal, L * 0.6f));
			W.Speed += WolfClamp(Want - W.Speed, -5.f * Dt, 3.f * Dt);
			W.Yaw = WolfTurnToward(W.Yaw, YawOf(D), 3.2f, Dt);
			// it goes the way it faces (turning first on the spot when the goal is behind it)
			const float Ahead = std::max(0.f, std::cos(AngleDiff(YawOf(D), W.Yaw)));
			const float Step = std::min(L, W.Speed * Dt * Ahead);
			W.Pos = W.Pos + V2(std::cos(W.Yaw), std::sin(W.Yaw)) * Step;
			// (the body's clips switch about here too: a wolf walks at 1.0-1.3 m/s and trots at 2.2-2.8 (gaits.py), and
			// AAnimalActor goes walk -> trot half way between the two clips' speeds, ~1.9 m/s for a wolf of size 1)
			W.Pose = W.Speed > 1.9f ? EPose::Trot : EPose::Walk;
		}
	}

	void FPack::StepIdle(FWolf& W, float Dt, bool bDen)
	{
		if (!W.bAtGoal || W.bHowling)
		{
			return;
		}
		W.IdleTimer -= Dt;
		if (W.IdleTimer > 0.f)
		{
			return;
		}
		const float R = Rand01();
		if (bDen)
		{
			W.Pose = R < 0.55f ? EPose::Sleep : (R < 0.85f ? EPose::Rest : (R < 0.95f ? EPose::Groom : EPose::Sit));
			W.IdleTimer = Range(25.f, 120.f);
		}
		else
		{
			W.Pose = R < 0.35f ? EPose::Sit : (R < 0.62f ? EPose::Rest : (R < 0.72f ? EPose::Stand : (R < 0.87f ? EPose::Watch : (R < 0.93f ? EPose::Groom : EPose::Sniff))));
			W.IdleTimer = Range(8.f, 30.f);
		}
	}

	void FPack::ForceHowl(const FInput& In, int RockIndex, bool bShotMode)
	{
		bShot = bShotMode;
		if (RockIndex >= 0 && RockIndex < (int)Rocks.size())
		{
			Rock = RockIndex;
		}
		else if (Phase != EPhase::Settle && Phase != EPhase::Rest && Phase != EPhase::Howl)
		{
			// the nearest rock to where they are
			float Best = 1e9f;
			const V2 C = Centre();
			for (int I = 0; I < (int)Rocks.size(); I++)
			{
				const float D = (Rocks[I].At - C).Len();
				if (D < Best)
				{
					Best = D;
					Rock = I;
				}
			}
		}
		const bool bOnRock = Phase == EPhase::Settle || Phase == EPhase::Rest || Phase == EPhase::Howl;
		if (!bOnRock || RockIndex >= 0)
		{
			PlaceOnRock(In, true);
		}
		SessionsHere = 0;
		for (FWolf& W : Wolves)
		{
			W.bHowling = false;
		}
		// the session's first howl is not lost: the caller steps next and gets it from the queue
		PendingStart = true;
		Phase = EPhase::Rest;
		PhaseTime = 0.f;
		PhaseLength = 0.f;
	}

	void FPack::Step(const FInput& InRaw, std::vector<FHowlEvent>& Out)
	{
		FInput In = InRaw;
		In.Dt = WolfClamp(In.Dt, 0.f, 0.5f);
		const float Dt = In.Dt;
		if (Wolves.empty())
		{
			return;
		}
		PhaseTime += Dt;

		// shyness: a pack keeps its distance from a person (not in the shot)
		if (In.bShy && !bShot && In.bPlayer)
		{
			const V2 C = Centre();
			const float D = (In.Player - C).Len();
			if (Phase != EPhase::Wary && (D < Opt.FleeDist || (D < Opt.WaryDist && In.PlayerSpeed > 3.2f)))
			{
				BeforeWary = Phase;
				Phase = EPhase::Wary;
				PhaseTime = 0.f;
				WaryCalm = 0.f;
				const V2 Away = WolfNorm(C - In.Player);
				const V2 Side(-Away.Y, Away.X);
				for (int I = 0; I < (int)Wolves.size(); I++)
				{
					FWolf& W = Wolves[I];
					W.bHowling = false;
					W.NextHowlIn = -1.f;
					W.Goal = C + Away * (38.f + 3.f * (float)I) + Side * (((float)I - 2.5f) * 2.5f);
					W.bAtGoal = false;
					W.bLook = false;
				}
				LastWhy = "a person came close: moving off";
			}
			else if (Phase != EPhase::Wary && D < Opt.WaryDist)
			{
				// they watch, the ones not howling or asleep
				for (FWolf& W : Wolves)
				{
					if (!W.bHowling && W.bAtGoal && W.Pose != EPose::Sleep)
					{
						W.bLook = true;
						W.LookAt = In.Player;
						if (W.Pose == EPose::Rest || W.Pose == EPose::Groom || W.Pose == EPose::Sniff)
						{
							W.Pose = EPose::Watch;
						}
					}
				}
			}
			else
			{
				for (FWolf& W : Wolves)
				{
					W.bLook = false;
				}
			}
		}

		switch (Phase)
		{
		case EPhase::Den:
			StepWalkers(Dt, Opt.WalkSpeed);
			for (FWolf& W : Wolves)
			{
				StepIdle(W, Dt, true);
			}
			if (!In.bNight)
			{
				PhaseTime = 0.f;      // the start delay counts only once it's dark
			}
			else if (PhaseTime > PhaseLength)
			{
				Rock = 0;
				StartTravel(0, In);
			}
			break;

		case EPhase::Travel:
		{
			WayS += Opt.TrotSpeed * Dt;
			const int N = (int)Wolves.size();
			for (int I = 0; I < N; I++)
			{
				FWolf& W = Wolves[I];
				V2 Dir;
				const float S = WayS - (float)I * Opt.FileGap;
				const V2 P = WayPoint(std::max(S, 0.f), &Dir);
				const V2 Side(-Dir.Y, Dir.X);
				W.Goal = P + Side * (0.7f * std::sin(1.7f * (float)I + 0.05f * WayS));
				W.GoalYaw = YawOf(Dir);
				W.bAtGoal = false;
			}
			StepWalkers(Dt, Opt.TrotSpeed * 1.3f);
			// ones that have not set off yet stand
			for (int I = 0; I < N; I++)
			{
				if (WayS - (float)I * Opt.FileGap <= 0.f && Wolves[I].Speed < 0.3f)
				{
					Wolves[I].Pose = EPose::Stand;
				}
			}
			if (WayS >= WayLen + Opt.FileGap * (float)(N - 1))
			{
				if (WayTo >= 0)
				{
					Rock = WayTo;
					ArriveRock(In);
				}
				else
				{
					Phase = EPhase::Den;
					PhaseTime = 0.f;
					PhaseLength = 1e9f;   // till the next dusk (Den resets the count by day)
					PlaceAtDen(false);
					LastWhy = "back at the den";
				}
			}
			break;
		}

		case EPhase::Settle:
			StepWalkers(Dt, Opt.WalkSpeed);
			for (FWolf& W : Wolves)
			{
				StepIdle(W, Dt, false);
			}
			if (PhaseTime > PhaseLength)
			{
				bool bAll = true;
				for (const FWolf& W : Wolves)
				{
					bAll = bAll && W.bAtGoal;
				}
				if (!In.bNight && !bShot)
				{
					StartTravel(-1, In);
				}
				else if (bAll && CanHowl(In))
				{
					StartSession(In, Out);
				}
				else if (bAll || PhaseTime > PhaseLength + 60.f)
				{
					Phase = EPhase::Rest;
					PhaseTime = 0.f;
					PhaseLength = Range(Opt.RestMin * 0.5f, Opt.RestMax * 0.5f);
				}
			}
			break;

		case EPhase::Howl:
			StepWalkers(Dt, Opt.WalkSpeed);
			if (!In.bNight && !bShot && SessionStop > PhaseTime)
			{
				SessionStop = PhaseTime;        // dawn: the chorus dies away
			}
			StepSession(In, Out);
			break;

		case EPhase::Rest:
			StepWalkers(Dt, Opt.WalkSpeed);
			for (FWolf& W : Wolves)
			{
				StepIdle(W, Dt, false);
			}
			if (PendingStart)
			{
				PendingStart = false;
				StartSession(In, Out);
				break;
			}
			if (PhaseTime > PhaseLength)
			{
				if (bShot)
				{
					StartSession(In, Out);
				}
				else if (!In.bNight)
				{
					StartTravel(-1, In);
				}
				else if (SessionsHere >= Opt.SessionsPerRock && Rocks.size() > 1)
				{
					StartTravel((Rock + 1) % (int)Rocks.size(), In);
				}
				else if (CanHowl(In))
				{
					StartSession(In, Out);
				}
				else
				{
					QuietSpells++;
					SessionsHere++;            // a quiet spell counts: they don't sit on one rock all night
					PhaseTime = 0.f;
					PhaseLength = Range(Opt.RestMin, Opt.RestMax);
				}
			}
			break;

		case EPhase::Wary:
		{
			StepWalkers(Dt, Opt.TrotSpeed * 1.2f);
			const float D = In.bPlayer ? (In.Player - Centre()).Len() : 1e9f;
			WaryCalm = D > Opt.WaryDist + 25.f ? WaryCalm + Dt : 0.f;
			for (FWolf& W : Wolves)
			{
				if (W.bAtGoal && In.bPlayer)
				{
					W.Pose = EPose::Watch;
					W.bLook = true;
					W.LookAt = In.Player;
				}
			}
			if (WaryCalm > 20.f || !In.bShy || bShot)
			{
				for (FWolf& W : Wolves)
				{
					W.bLook = false;
				}
				if (BeforeWary == EPhase::Den)
				{
					Phase = EPhase::Den;
					PhaseTime = 0.f;
					PhaseLength = Range(30.f, 300.f);
					PlaceAtDen(false);
				}
				else if (BeforeWary == EPhase::Travel)
				{
					// back onto the way where the leader had got to
					Phase = EPhase::Travel;
				}
				else
				{
					Phase = EPhase::Settle;
					PhaseTime = 0.f;
					PhaseLength = Range(15.f, 40.f);
					PlaceOnRock(In, false);
				}
				LastWhy = "calm again";
			}
			break;
		}
		}

		// a watching wolf's head (the game turns it): the player while near
		for (FWolf& W : Wolves)
		{
			if (W.bHowling)
			{
				W.bLook = false;
			}
		}
	}
}
