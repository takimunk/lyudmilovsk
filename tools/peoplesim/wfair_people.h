// The weekend fair on the promenade, the townsfolk's side (docs/weekend_fair.md): the places and activities of
// tools/town/weekend_fair.py, switched by the conditions ULyudStreetLife works out (StreetLifeModel.h: wfair_setup, wfair_out,
// wfair_open, wfair_eve, fair_rides). Included by peoplesim.cpp: run.sh wfair.
//
// Checked on the real town, the conditions switched as the game would:
//   a Friday evening (wfair_setup 17-20): the crew puts the fair up;
//   a Saturday 9-23 (open 10-22, the evening from 16:30 by the sim's sun): the tents' people at their counters all day, the
//     lane walked, queues at the tents and the cash booth, riders on the chain swing and the boats who sit only while the
//     ride stands for boarding or turns with them (never walking on in mid-run), more people under the bulbs in the evening
//     than at noon, everybody gone after closing;
//   a Wednesday: nobody at any of the fair's activities;
//   no slot of the fair's places overbooked.

static int WeekendFair()
{
	const int Fails0 = Failures;
	FWorld W;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	std::printf("the weekend fair (docs/weekend_fair.md):\n");
	const char* ActNames[] = { "wfair_set_up", "wfair_vend", "wfair_stroll", "wfair_eve_stroll", "wfair_buy", "wfair_ticket", "wfair_snack",
		"wfair_watch", "wfair_ride_chain", "wfair_ride_boats", "wfair_game", "wfair_listen", "fair_ride_carousel", "fair_ride_wheel", "wfair_pose" };
	enum { SetUp, Vend, Stroll, EveStroll, Buy, Ticket, Snack, Watch, RideChain, RideBoats, Game, Listen, RideCarousel, RideWheel, Pose, NumActs };
	int Act[NumActs];
	bool bAll = true;
	std::map<int, int> Which;
	for (int I = 0; I < NumActs; I++)
	{
		Act[I] = W.FindActivity(ActNames[I]);
		bAll = bAll && Act[I] >= 0;
		Which[Act[I]] = I;
	}
	CHECK(bAll, "the fair's fifteen activities are in the town");
	std::vector<int> FairPlaces;
	for (int Pi = 0; Pi < (int)W.Places.size(); Pi++)
	{
		const std::string& Id = W.Places[(size_t)Pi].Id;
		if (Id.rfind("P-WFAIR", 0) == 0 || Id == "P-RIDE-CAROUSEL" || Id == "P-RIDE-WHEEL")
		{
			FairPlaces.push_back(Pi);
		}
	}
	CHECK(FairPlaces.size() == 16, "the fair's sixteen places are in the town (%zu)", FairPlaces.size());
	if (!bAll || FairPlaces.empty())
	{
		return 1;
	}
	const char* Conds[] = { "wfair_setup", "wfair_out", "wfair_open", "wfair_eve", "fair_rides" };
	FClock C;
	int Overbooked = 0;
	auto Step = [&](float Dt)
	{
		C.Seconds += Dt;
		C.Set(W);
		W.Step(Dt);
		W.Events.clear();
		for (const int Pl : FairPlaces)
		{
			for (const int S : W.Places[(size_t)Pl].Slots)
			{
				Overbooked += (int)W.Slots[(size_t)S].Users.size() > W.Slots[(size_t)S].Capacity ? 1 : 0;
			}
		}
	};
	auto Begin = [&](int Weekday, float Hour)
	{
		for (const char* K : Conds) W.SetCondition(K, false);
		W.TempC = 18.f;
		C = FClock::At(Weekday, Hour);
		C.Set(W);
		W.Resettle();
	};
	// who is at each of the fair's activities now (Doing), and who of the riders sits on a seat
	struct FCount { int N[NumActs] = {}; int Seated = 0, Waiting = 0, MidRunBoard = 0, All = 0; };
	std::map<int, bool> WasSeated;
	auto Count = [&]()
	{
		FCount K;
		for (const FPerson& P : W.People)
		{
			const auto It = Which.find(P.Activity);
			if (It == Which.end() || P.State != EState::Doing)
			{
				continue;
			}
			K.N[It->second]++;
			K.All++;
			if (It->second == RideChain || It->second == RideBoats || It->second == RideCarousel || It->second == RideWheel)
			{
				const FActivity& A = W.Activities[(size_t)P.Activity];
				const bool bStands = W.CycleStands(A);
				const bool bSeated = !P.bCycleWait;
				K.Seated += bSeated ? 1 : 0;
				K.Waiting += bSeated ? 0 : 1;
				// sat down since the last look while the ride was turning: walked on in mid-run
				// (looked at every 5 s: a seat taken in the stand's last seconds is first seen a little into the run)
				const double Into = std::fmod(W.Time - A.CycleOffset, A.CycleRun + A.CycleStand);
				K.MidRunBoard += bSeated && !WasSeated[P.Id] && !bStands && Into > 8.0 ? 1 : 0;
				WasSeated[P.Id] = bSeated;
			}
			else
			{
				WasSeated[P.Id] = false;
			}
		}
		return K;
	};

	// ---- Friday evening: the crew puts it up
	{
		Begin(4, 16.f);
		int Peak = 0;
		for (int I = 0; I < (int)(4.5f * 3600.f); I++)
		{
			const float Hour = 16.f + I / 3600.f;
			W.SetCondition("wfair_setup", Hour >= 17.f && Hour < 20.f);
			W.SetCondition("wfair_out", Hour >= 17.f);
			Step(1.f);
			if (I % 30 == 0)
			{
				Peak = std::max(Peak, Count().N[SetUp]);
			}
		}
		CHECK(Peak >= 6, "Friday evening: the crew puts the fair up, at most %d at it at once (at least 6 of 12)", Peak);
		std::printf("    Friday: up to %d putting it up\n", Peak);
	}

	// ---- Saturday
	{
		Begin(5, 8.5f);
		FCount Noon, Eve, Late, Before;
		int MinVend = 99, MidRun = 0, PeakSeated = 0, PeakWait = 0;
		double Mins[NumActs] = {};
		for (int I = 0; I < (int)(15.f * 3600.f); I++)
		{
			const float Hour = 8.5f + I / 3600.f;
			const bool bOpen = Hour >= 10.f && Hour < 22.f;
			W.SetCondition("wfair_out", true);
			W.SetCondition("wfair_open", bOpen);
			W.SetCondition("fair_rides", Hour >= 10.f && Hour < 19.f);
			W.SetCondition("wfair_eve", bOpen && Hour >= W.Sunset - 0.75f);
			Step(1.f);
			if (I % 5 != 0)
			{
				continue;
			}
			const FCount K = Count();
			MidRun += K.MidRunBoard;
			for (int A = 0; A < NumActs; A++)
			{
				Mins[A] += K.N[A] * 5.0 / 60.0;
			}
			auto Max = [&](FCount& Into) { for (int A = 0; A < NumActs; A++) Into.N[A] = std::max(Into.N[A], K.N[A]); Into.All = std::max(Into.All, K.All); };
			if (Hour < 9.5f) Max(Before);
			if (Hour >= 11.5f && Hour < 13.5f) Max(Noon);
			if (Hour >= 18.f && Hour < 21.f) Max(Eve);
			if (Hour >= 22.6f) Max(Late);
			if (Hour >= 10.5f && Hour < 21.5f)
			{
				MinVend = std::min(MinVend, K.N[Vend]);
				PeakSeated = std::max(PeakSeated, K.Seated);
				PeakWait = std::max(PeakWait, K.Waiting);
			}
		}
		std::printf("    Saturday person-minutes:");
		for (int A = 0; A < NumActs; A++) std::printf(" %s %.0f", ActNames[A] + (std::strncmp(ActNames[A], "wfair_", 6) == 0 ? 6 : 0), Mins[A]);
		std::printf("\n    at once: noon %d, evening %d (eve strollers %d), after closing %d; vendors never under %d; riders seated up to %d, waiting up to %d\n",
			Noon.All, Eve.All, Eve.N[EveStroll], Late.All, MinVend, PeakSeated, PeakWait);
		CHECK(Before.All - Before.N[Vend] == 0, "Saturday: nobody but the crew at the fair before it opens (%d)", Before.All - Before.N[Vend]);
		CHECK(MinVend >= 9, "Saturday: the tents' and rides' people at their places all day, never under %d of 12 (at least 9)", MinVend);
		CHECK(Noon.All - Noon.N[Vend] >= 12, "Saturday noon: the town at the fair, up to %d besides the crew (at least 12)", Noon.All - Noon.N[Vend]);
		CHECK(Eve.All - Eve.N[Vend] >= 20, "Saturday evening: the lane under the bulbs, up to %d besides the crew (at least 20)", Eve.All - Eve.N[Vend]);
		CHECK(Eve.N[EveStroll] >= 6, "Saturday evening: the evening stroll, up to %d at once (at least 6)", Eve.N[EveStroll]);
		CHECK(Mins[Buy] >= 60 && Mins[Ticket] >= 20 && Mins[Snack] >= 60, "Saturday: buying, tickets, snacks (%.0f, %.0f, %.0f person-minutes)", Mins[Buy], Mins[Ticket], Mins[Snack]);
		CHECK(Mins[RideChain] >= 60 && Mins[RideBoats] >= 30, "Saturday: the chain swing and the boats are ridden (%.0f, %.0f person-minutes)", Mins[RideChain], Mins[RideBoats]);
		CHECK(Mins[Game] >= 20 && Mins[Listen] >= 20 && Mins[Watch] >= 30, "Saturday: games, the organ, watchers by the fences (%.0f, %.0f, %.0f person-minutes)", Mins[Game], Mins[Listen], Mins[Watch]);
		CHECK(Mins[Pose] >= 60, "Saturday: faces in the photo board's holes and friends before it (%.0f person-minutes, at least 60)", Mins[Pose]);
		CHECK(PeakSeated >= 4, "Saturday: riders in the seats, up to %d at once (at least 4)", PeakSeated);
		CHECK(MidRun == 0, "Saturday: nobody takes a seat while a ride turns (%d)", MidRun);
		CHECK(Late.All == 0, "Saturday: half an hour after closing nobody is left (%d)", Late.All);
	}

	// ---- a Wednesday: nothing
	{
		Begin(2, 11.f);
		int Any = 0;
		for (int I = 0; I < 3 * 3600; I++)
		{
			Step(1.f);
			if (I % 60 == 0)
			{
				Any = std::max(Any, Count().All);
			}
		}
		CHECK(Any == 0, "a Wednesday: nobody at the fair's activities (%d)", Any);
	}
	CHECK(Overbooked == 0, "no slot of the fair's places overbooked (%d slot-seconds)", Overbooked);
	return Failures - Fails0;
}
