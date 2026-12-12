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
//   a Saturday with a friend who came with the hero (ULyudFriends::TickFair's orders): nobody else ever at wfair_with*; the
//     friend waits by the cash booth, keeps to the hero's side down the lane, takes seat 1 of the chain swing (next to his
//     seat 0) and seat 1 of the boats (across his boat) only while the ride stands, and sits beside him at the long table;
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
	CHECK(FairPlaces.size() == 17, "the fair's seventeen places are in the town (%zu)", FairPlaces.size());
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

	// ---- a Saturday with a friend (docs/weekend_fair.md "With a friend"): the game's orders, as ULyudFriends::TickFair gives them
	{
		Begin(5, 11.5f);
		W.SetCondition("wfair_out", true);
		W.SetCondition("wfair_open", true);
		const int With = W.FindActivity("wfair_with"), WithChain = W.FindActivity("wfair_with_chain"), WithBoats = W.FindActivity("wfair_with_boats"),
			WithTable = W.FindActivity("wfair_with_table");
		CHECK(With >= 0 && WithChain >= 0 && WithBoats >= 0 && WithTable >= 0, "the four activities of a friend at the fair with the hero");
		auto AtWith = [&]()
		{
			int N = 0;
			for (const FPerson& P : W.People)
			{
				N += P.Activity >= 0 && (P.Activity == With || P.Activity == WithChain || P.Activity == WithBoats || P.Activity == WithTable) ? 1 : 0;
			}
			return N;
		};
		int Chose = 0;
		for (int I = 0; I < 3600; I++)
		{
			Step(1.f);
			Chose = std::max(Chose, AtWith());
		}
		CHECK(Chose == 0, "a Saturday hour at the fair: nobody takes up a friend's activities by themselves (%d)", Chose);
		// the friend: a grown-up of the town who has no duty at the fair
		FPerson* F = nullptr;
		for (FPerson& P : W.People)
		{
			if (P.bTown && P.Age >= 20 && P.Age <= 50 && P.Duties.empty() && P.Occupation != "away" && P.Home >= 0)
			{
				F = &P;
				break;
			}
		}
		CHECK(F != nullptr, "a townsperson to come with the hero");
		const int Cash = W.FindPlace("P-WFAIR-CASH"), Lane = W.FindPlace("P-WFAIR"), Chain = W.FindPlace("P-WFAIR-CHAIN"), Boats = W.FindPlace("P-WFAIR-BOATS"),
			Table = W.FindPlace("P-WFAIR-TABLE");
		if (F && Cash >= 0 && Lane >= 0 && Chain >= 0 && Boats >= 0 && Table >= 0 && With >= 0 && WithChain >= 0 && WithBoats >= 0 && WithTable >= 0)
		{
			const int Id = F->Id;
			auto Until = [&](int Secs, const std::function<bool()>& Done)
			{
				for (int I = 0; I < Secs; I++)
				{
					Step(1.f);
					if (Done())
					{
						return true;
					}
				}
				return false;
			};
			auto DoingAt = [&](int A) { const FPerson& P = W.People[(size_t)Id]; return P.Activity == A && P.State == EState::Doing && P.Slot >= 0; };
			// they wait by the cash booth
			const V3 Booth = W.Places[(size_t)Cash].Portal;
			const bool bOrdered = W.Order(Id, "wfair_with", "P-WFAIR", &Booth);
			const bool bThere = bOrdered && Until(900, [&]() { return DoingAt(With); });
			const float ToBooth = bThere ? (W.Slots[(size_t)W.People[(size_t)Id].Slot].Pos - Booth).Len2D() : 99.f;
			CHECK(bThere && ToBooth < 8.f, "the friend waits on the lane by the cash booth (%.1f m from it)", ToBooth);
			// and keeps to the hero's side: wherever he stops, the lane's spot nearest him
			const V3 Down = W.Slots[(size_t)W.Places[(size_t)Lane].Slots[12]].Pos + V3(0.6f, 0.4f, 0.f);
			const bool bWalked = W.Order(Id, "wfair_with", "P-WFAIR", &Down) && Until(600, [&]() { return DoingAt(With); });
			const float ToHero = bWalked ? (W.Slots[(size_t)W.People[(size_t)Id].Slot].Pos - Down).Len2D() : 99.f;
			CHECK(bWalked && ToHero < 4.f, "the friend walks down the lane to the hero's side (%.1f m from him)", ToHero);
			// the rides: the seat next to his (seat 1), boarded only while the ride stands
			auto Ride = [&](int Act, int Place, const char* Name)
			{
				const FActivity& A = W.Activities[(size_t)Act];
				Until(600, [&]() { return W.CycleStands(A); });
				const bool bGo = W.Order(Id, A.Id, W.Places[(size_t)Place].Id);
				bool bMid = false;
				const bool bSat = bGo && Until(600, [&]()
				{
					const FPerson& P = W.People[(size_t)Id];
					const bool bOn = P.Activity == Act && P.State == EState::Doing && !P.bCycleWait;
					bMid = bMid || (bOn && !W.CycleStands(A) && std::fmod(W.Time - A.CycleOffset, A.CycleRun + A.CycleStand) > 2.0);
					return bOn;
				});
				const int Seat = bSat && W.People[(size_t)Id].Slot >= 0 ? W.Slots[(size_t)W.People[(size_t)Id].Slot].Seat : -1;
				CHECK(bSat && Seat == 1 && W.Slots[(size_t)W.People[(size_t)Id].Slot].Place == Place && !bMid,
					"with the hero on the %s: the friend sits on seat %d (1: next to his seat 0), not boarding in mid-run", Name, Seat);
			};
			Ride(WithChain, Chain, "chain swing");
			Until(400, [&]() { return W.People[(size_t)Id].Activity != WithChain; });
			Ride(WithBoats, Boats, "swing boats");
			Until(400, [&]() { return W.People[(size_t)Id].Activity != WithBoats; });
			// the long table: he sits in the middle of the town-side bench, the friend beside him
			const FPlace& T = W.Places[(size_t)Table];
			const V3 Mid = (W.Slots[(size_t)T.Slots[0]].Pos + W.Slots[(size_t)T.Slots[1]].Pos) * 0.5f;
			const bool bBeside = W.OrderBeside(Id, Mid, 2.5f, 10.0) && Until(600, [&]() { return DoingAt(WithTable); });
			const float Off = bBeside ? (W.Slots[(size_t)W.People[(size_t)Id].Slot].Pos - Mid).Len() : 99.f;
			CHECK(bBeside && Off < 0.8f && W.People[(size_t)Id].Pose == EPose::Sit, "at the long table the friend sits beside him (%.2f m along the bench)", Off);
		}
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
