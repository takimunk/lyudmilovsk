// One person, one place (tools/peoplesim/run.sh unique): every resident and townsperson over a whole week, every few
// seconds, as the life itself sees them. The game draws each person by one body at FPerson::Pos (UPeopleLifeSubsystem::
// Present); a person "in two places" from the life's side would be one held by two things at once: two slots' users,
// a follower whose leader doesn't know them (or who leads others while following), two people each the other's
// partner with a third, a gathering round somebody who is in another one. Those are the states that let two features
// (or a feature and the life) each draw them. docs/audits/people-spacing/twin_body.md.
// The week starts as the game's unique_people test does: Tuesday 16:00, the clock set back to 03:00, then on to 10:00
// (two Resettles), then runs on to the next Tuesday with a clock jump and a time-scale stretch in the middle.
// Included by peoplesim.cpp.

#include <cstdint>
#include <string>
#include <vector>

namespace UniquePeople
{
	struct FRule
	{
		const char* What;
		long Count = 0;
		std::vector<std::string> Seen;
		void Add(const std::string& Line)
		{
			if (Count++ < 4)
			{
				Seen.push_back(Line);
			}
		}
	};

	static std::string WhoAt(const FWorld& W, const FPerson& P)
	{
		char B[400];
		const std::string Act = P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id : std::string("-");
		std::snprintf(B, sizeof(B), "%s (%s %s, %.1f %.1f; %s) at %02d:%02d day %d", P.Key.c_str(), StateName(P.State), Act.c_str(),
			P.Pos.X, P.Pos.Y, P.Why.substr(0, 60).c_str(), (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f), W.Weekday);
		return B;
	}

	enum ERule
	{
		SlotTwice,          // a slot lists somebody twice among its users
		SlotNotTheirs,      // a slot lists somebody whose one reserved slot is another
		ReservedUnlisted,   // somebody holds a slot that doesn't list them
		AtSlotNotHeld,      // at a slot (doing, settling, leaving) that isn't the one they hold
		FollowBroken,       // following a leader who isn't there, is themselves, or follows somebody too
		FollowUnknown,      // following a leader whose mates don't name them
		FollowLeads,        // following and leading at once
		MateBroken,         // a leader's mate who neither follows them nor was asked along by them
		WalkersWrong,       // the walkers' list and the followers disagree
		TetherFar,          // kept with the leader (tethered) but 80 m or more from them (Accompany lets go of them there)
		PartnerOneWay,      // talking to somebody who talks to a third
		MeetOneWay,         // stopped on the way with somebody who stands with a third
		HuddleBroken,       // in a gathering round somebody who is in another one
		SkateOneWay,        // skating beside somebody who skates beside a third
		NumRules
	};

	static void Look(const FWorld& W, std::vector<FRule>& R)
	{
		const int N = (int)W.People.size();
		const auto Valid = [N](int I) { return I >= 0 && I < N; };
		for (int S = 0; S < (int)W.Slots.size(); S++)
		{
			const FSlot& Sl = W.Slots[(size_t)S];
			for (size_t I = 0; I < Sl.Users.size(); I++)
			{
				const int U = Sl.Users[I];
				if (!Valid(U))
				{
					R[SlotNotTheirs].Add("slot " + std::to_string(S) + " lists nobody " + std::to_string(U));
					continue;
				}
				for (size_t J = I + 1; J < Sl.Users.size(); J++)
				{
					if (Sl.Users[J] == U)
					{
						R[SlotTwice].Add(WhoAt(W, W.People[(size_t)U]) + " twice at slot " + std::to_string(S));
					}
				}
				if (W.People[(size_t)U].Reserved != S)
				{
					R[SlotNotTheirs].Add(WhoAt(W, W.People[(size_t)U]) + " listed at slot " + std::to_string(S) + ", holds "
						+ std::to_string(W.People[(size_t)U].Reserved));
				}
			}
		}
		std::vector<int> InWalkers(N, 0);
		for (const int Wk : W.Walkers)
		{
			if (Valid(Wk))
			{
				InWalkers[(size_t)Wk]++;
			}
		}
		for (const FPerson& P : W.People)
		{
			if (P.Reserved >= 0 && P.Reserved < (int)W.Slots.size())
			{
				const std::vector<int>& U = W.Slots[(size_t)P.Reserved].Users;
				if (std::find(U.begin(), U.end(), P.Id) == U.end())
				{
					R[ReservedUnlisted].Add(WhoAt(W, P) + " holds slot " + std::to_string(P.Reserved) + " not listing them");
				}
			}
			// (a gathering's joiners stand by the slot of the one it is round, a follower level with the leader walks with the
			// leader's, and a gathering's chat goes on by it once its middle has gone: theirs, not held, PeoplePursuits JoinHuddle and
			// Accompany)
			if (P.Slot >= 0 && P.Slot != P.Reserved && P.Huddle < 0 && P.WalkWith < 0
				&& !(P.Activity >= 0 && W.Activities[(size_t)P.Activity].bHuddle)
				&& !(P.State == EState::Doing && P.Until <= W.Time)      // (let go of by a leader with no spot of their own: up this step)
				&& (P.State == EState::Doing || P.State == EState::Settling || P.State == EState::Leaving))
			{
				R[AtSlotNotHeld].Add(WhoAt(W, P) + " at slot " + std::to_string(P.Slot) + ", holds " + std::to_string(P.Reserved));
			}
			if (P.WalkWith >= 0)
			{
				if (!Valid(P.WalkWith) || P.WalkWith == P.Id || W.People[(size_t)P.WalkWith].WalkWith >= 0)
				{
					R[FollowBroken].Add(WhoAt(W, P) + " follows " + std::to_string(P.WalkWith));
				}
				else
				{
					const FPerson& L = W.People[(size_t)P.WalkWith];
					if (L.WalkMate[0] != P.Id && L.WalkMate[1] != P.Id)
					{
						R[FollowUnknown].Add(WhoAt(W, P) + " follows " + WhoAt(W, L) + " who doesn't name them");
					}
					if (P.bTether && (P.Pos - L.Pos).Len2D() > 80.f)
					{
						char B[64];
						std::snprintf(B, sizeof(B), " %.1f m", (P.Pos - L.Pos).Len2D());
						R[TetherFar].Add(WhoAt(W, P) + " beside " + WhoAt(W, L) + B);
					}
				}
				if (P.WalkMate[0] >= 0 || P.WalkMate[1] >= 0)
				{
					R[FollowLeads].Add(WhoAt(W, P) + " follows and leads");
				}
			}
			if ((P.WalkWith >= 0) != (InWalkers[(size_t)P.Id] == 1) || InWalkers[(size_t)P.Id] > 1)
			{
				R[WalkersWrong].Add(WhoAt(W, P) + " walkers x" + std::to_string(InWalkers[(size_t)P.Id]) + ", follows "
					+ std::to_string(P.WalkWith));
			}
			for (int K = 0; K < 2; K++)
			{
				const int M = P.WalkMate[K];
				if (M < 0)
				{
					continue;
				}
				if (!Valid(M) || M == P.Id || M == P.WalkMate[1 - K]
					|| (W.People[(size_t)M].WalkWith != P.Id && W.People[(size_t)M].CompanyCall != P.Id))
				{
					R[MateBroken].Add(WhoAt(W, P) + " leads " + (Valid(M) ? WhoAt(W, W.People[(size_t)M]) : std::to_string(M)));
				}
			}
			// (one who came up to a gathering talks to the one it is round, who may talk to the first who came: one way there)
			if (P.Partner >= 0 && P.Huddle < 0 && (!Valid(P.Partner) || (W.People[(size_t)P.Partner].Partner != P.Id && W.People[(size_t)P.Partner].Partner >= 0)))
			{
				R[PartnerOneWay].Add(WhoAt(W, P) + " talks to " + (Valid(P.Partner) ? WhoAt(W, W.People[(size_t)P.Partner]) : std::string("?")));
			}
			if (P.MeetWith >= 0 && P.MeetFor > 0.f && (!Valid(P.MeetWith)
				|| (W.People[(size_t)P.MeetWith].MeetWith != P.Id && W.People[(size_t)P.MeetWith].MeetWith >= 0 && W.People[(size_t)P.MeetWith].MeetFor > 0.f)))
			{
				R[MeetOneWay].Add(WhoAt(W, P) + " stopped with " + (Valid(P.MeetWith) ? WhoAt(W, W.People[(size_t)P.MeetWith]) : std::string("?")));
			}
			if (P.Huddle >= 0 && (!Valid(P.Huddle) || W.People[(size_t)P.Huddle].Huddle != P.Huddle))
			{
				R[HuddleBroken].Add(WhoAt(W, P) + " in the gathering round " + (Valid(P.Huddle) ? WhoAt(W, W.People[(size_t)P.Huddle]) : std::string("?")));
			}
			if (P.SkateWith >= 0 && (!Valid(P.SkateWith) || (W.People[(size_t)P.SkateWith].SkateWith != P.Id && W.People[(size_t)P.SkateWith].SkateWith >= 0)))
			{
				R[SkateOneWay].Add(WhoAt(W, P) + " skates beside " + (Valid(P.SkateWith) ? WhoAt(W, W.People[(size_t)P.SkateWith]) : std::string("?")));
			}
		}
	}
}

static int Unique(int Argc, char** Argv)
{
	using namespace UniquePeople;
	const int Days = Argc > 0 && std::atoi(Argv[0]) > 0 ? std::atoi(Argv[0]) : 7;
	std::vector<FRule> R(NumRules);
	const char* Names[NumRules] = {
		"nobody is listed twice at one slot",
		"a slot lists only those who hold it",
		"whoever holds a slot is listed at it",
		"whoever is at a slot holds that slot",
		"a follower's leader is somebody else who follows nobody",
		"a follower's leader names them among their mates",
		"nobody follows and leads at once",
		"a leader's mates follow them or were asked along by them",
		"the walkers' list is the followers, each once",
		"a follower kept with the leader is within 80 m of them",
		"two people talking talk to each other",
		"two stopped on the way stand with each other",
		"a gathering is round somebody who is at its middle",
		"two skating together skate beside each other",
	};
	FWorld W;
	LyudPeople::FManners Manners;
	W.Opt.SettleBatch = 120;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
	{
		Manners.Bind(W);
		Manners.ApplyLikes(W);
	}
	W.TempC = 12.f;
	// Tuesday 20 October 16:00, a new game (as the game starts), as the unique_people test: 03:00, then 10:00 the same day
	FClock C = FClock::At(1, 16.f);
	C.Set(W);
	W.NewGame();
	long Looks = 0;
	auto StepBy = [&](float Dt, bool bLook)
	{
		const double Was = W.Time;
		C.Seconds += Dt;
		C.Set(W);
		W.Time = Was;
		W.Step(Dt);
		W.Events.clear();
		if (bLook)
		{
			Look(W, R);
			Looks++;
		}
	};
	auto Jump = [&](float Hour)
	{
		// the game's lyud.Birds.Time: the same day at that hour, the life resettled (townsfolk placed over the next steps)
		const double Day = std::floor(C.Seconds / 86400.0);
		const double Was = W.Time;
		C.Seconds = Day * 86400.0 + Hour * 3600.0;
		C.Set(W);
		W.Time = Was + 1.0;
		W.Resettle();
	};
	for (int I = 0; I < 120; I++)
	{
		StepBy(0.5f, true);
	}
	Jump(3.f);
	for (int I = 0; I < 600; I++)
	{
		StepBy(0.5f, true);
	}
	Jump(10.f);
	const double End = C.Seconds + Days * 86400.0;
	int Step = 0;
	bool bJumped = false;
	while (C.Seconds < End)
	{
		// the second day's afternoon at the developer's time scale (longer steps); the third day a jump of three hours
		const int Day = (int)std::floor(C.Seconds / 86400.0) % 7;
		const float H = (float)std::fmod(C.Seconds / 3600.0, 24.0);
		const bool bScaled = Day == 2 && H >= 14.f && H < 17.f;
		if (Day == 3 && H >= 13.f && !bJumped)
		{
			bJumped = true;
			Jump(16.f);
		}
		StepBy(bScaled ? 4.f : 1.f, (Step++ % 5) == 0);
	}
	std::printf("one person, one place: %zu people over %d days from Tuesday 16:00 (03:00, 10:00 jumps; a time-scaled afternoon, a 3 h jump), %ld looks\n",
		W.People.size(), Days, Looks);
	for (int K = 0; K < NumRules; K++)
	{
		CHECK(R[(size_t)K].Count == 0, "%s (%ld)", Names[K], R[(size_t)K].Count);
		for (const std::string& S : R[(size_t)K].Seen)
		{
			std::printf("         %s\n", S.c_str());
		}
	}
	return Failures ? 1 : 0;
}
