#include <set>
// tools/peoplesim/run.sh pursuits [days] [off]: the town over several days, looked at for what people set out to do by
// themselves (docs/town_pursuits.md, Private/People/PeoplePursuits.cpp): the things they carry (bread for the birds, a
// library book, flowers, a catch), the errands they run for them, the circles' weekly meetings and whoever stops to
// watch. "off" runs the same town without the pursuits (FWorld::bPursuits false): what it was before.
// LYUD_PURSUITS_WHO=key,key prints those people's stories instead of the usual sample.
// Included by peoplesim.cpp.

static int TownPursuits(int Argc, char** Argv)
{
	int NumDays = 7;
	bool bOff = false;
	for (int I = 0; I < Argc; I++)
	{
		if (std::string(Argv[I]) == "off")
		{
			bOff = true;
		}
		else if (std::atoi(Argv[I]) > 0)
		{
			NumDays = std::atoi(Argv[I]);
		}
	}
	FWorld W;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	LyudPeople::FManners Manners;
	if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
	{
		Manners.Bind(W);
		Manners.ApplyLikes(W);
	}
	W.bPursuits = !bOff;
	// Monday 04:00, dry and mild
	FClock C = FClock::At(0, 4.f);
	C.Set(W);
	W.TempC = 14.f;
	W.Resettle();
	const int N = (int)W.People.size();
	static const char* DayNames[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
	const int NT = (int)W.Things.size();
	const int Bread = W.ThingId("bread"), Book = W.ThingId("book"), Flowers = W.ThingId("flowers"), Catch = W.ThingId("catch");
	const int Feed = W.FindActivity("feed_birds"), BuyBread = W.FindActivity("buy_bread"), Borrow = W.FindActivity("library_borrow"),
		Return = W.FindActivity("library_return"), ReadBench = W.FindActivity("read_bench"), ReadHome = W.FindActivity("read_home"),
		VisitHome = W.FindActivity("visit_home");
	std::map<std::string, double> Minutes;
	std::vector<int> Got((size_t)std::max(1, NT), 0), Used((size_t)std::max(1, NT), 0);
	int HadAtStart[FPerson::MaxThings] = {};
	bool bCounted = false;
	// stories: what each did with a thing, in order
	std::vector<std::string> Story((size_t)N);
	std::vector<int> LastAct((size_t)N, -1);
	std::vector<double> WantAt((size_t)N, -1e18);
	std::vector<double> WatchSince((size_t)N, -1.0);
	const int Paper = W.ThingId("paper"), ReadPaper = W.FindActivity("read_paper");
	int PaperNone = 0;
	int WantsMade = 0, WantsKept = 0, FeedNoBread = 0, ReturnNotDue = 0, GetWithFill = 0, WatchLong = 0, WatchCrowdMax = 0;
	int FlowerVisits = 0, FlowersBought = 0;
	double ReadWithBook = 0.0, ReadWithout = 0.0;
	int Readers = 0, NonReaders = 0;
	// the circles: per meeting (circle, day) how many of its members were at it half an hour in
	struct FMeeting { int Circle; int Day; int There; int Of; };
	std::vector<FMeeting> Meetings;
	int RingSeen = 0, RingOk = 0;
	// what keeps out of whose way (docs/town_pursuits.md), watched over the whole run: nobody over a thing's most or with
	// it past its keep; a want's errand not begun near a date, a plan, the outing or a circle, and nobody on one (or on the
	// want) while that is on; onlookers only among the idle; the birds' bread used up by the feeding; a ritual that
	// needs a thing has it in time; a library book back within a few days of being due; nobody on the way for hours
	int OverMax = 0, Stale = 0, ErrandNearAppt = 0, ClashErrand = 0, ClashWant = 0, WatchNotIdle = 0;
	int FeedStints = 0, FeedStintsUsed = 0;
	std::vector<double> FeedSince((size_t)N, -1.0), BreadUsedAt((size_t)N, -1e18), GoingSince((size_t)N, -1.0), DueSince((size_t)N, -1.0);
	int LongWays = 0;
	double LongestWay = 0.0;
	std::string LongestWho;
	std::vector<double> ReturnLags;
	int RitualLacking = 0, RitualKept = 0, RitualHad = 0, RitualHadKept = 0;
	std::vector<uint8_t> RitualLack((size_t)N, 0), RitualDid((size_t)N, 0);
	// a date, a plan, the household's outing or the circle's meeting within Within hours from now, or on (as
	// FWorld::AppointmentNear, written out here so the test does not lean on the model's own); Act: which
	const auto ApptNear = [&W](const FPerson& P, float Within, int* Act = nullptr)
	{
		const auto Near = [&W, Within](float At) { return W.Hour > At - Within && W.Hour < At + 1.25f; };
		int A = -1;
		if (P.DateAct >= 0 && W.Weekday == P.DateDay && Near(P.DateHour))
		{
			A = P.DateAct;
		}
		else if (P.PlanAct >= 0 && Near(P.PlanHour))
		{
			A = P.PlanAct;
		}
		else if (P.OutingAct >= 0 && W.Weekday == P.OutingDay && Near(P.OutingHour))
		{
			A = P.OutingAct;
		}
		else if (P.CircleAct >= 0 && ((P.CircleDays >> W.Weekday) & 1) && Near(P.CircleHour))
		{
			A = P.CircleAct;
		}
		if (Act)
		{
			*Act = A;
		}
		return A >= 0;
	};
	float LastMinuteHour = -1.f;
	const auto ForWant = [](const FPerson& P) { return P.Why.compare(0, 4, "for ") == 0; };
	double Ms = 0.0;
	long Steps = 0;
	const float Dt = 2.f;
	double NextMinute = 0.0;
	char Buf[256];
	for (double T = 0.0; T < NumDays * 86400.0; T += Dt)
	{
		C.Seconds += Dt;
		C.Set(W);
		W.TempC = 14.f;
		const float HourBefore = W.PrevHour;
		const auto T0 = std::chrono::high_resolution_clock::now();
		W.Step(Dt);
		Ms += std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - T0).count();
		Steps++;
		const int Day = std::min(NumDays - 1, (int)((T + 4.0 * 3600.0) / 86400.0));
		if (!bCounted)
		{
			bCounted = true;
			for (const FPerson& P : W.People)
			{
				for (int K = 0; K < NT; K++)
				{
					HadAtStart[K] += P.Things[K] ? 1 : 0;
				}
			}
		}
		for (const LyudPeople::FEvent& E : W.Events)
		{
			const FPerson& P = W.People[(size_t)E.Person];
			if (E.Kind == LyudPeople::EEvent::Got && E.Other >= 0 && E.Other < NT)
			{
				Got[(size_t)E.Other]++;
				std::snprintf(Buf, sizeof Buf, " %s %02d:%02d +%s(%s)", DayNames[W.Weekday], (int)W.Hour, (int)((W.Hour - (int)W.Hour) * 60.f),
					W.Things[(size_t)E.Other].Id.c_str(), P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "?");
				Story[(size_t)P.Id] += Buf;
				FlowersBought += E.Other == Flowers ? 1 : 0;
			}
			else if (E.Kind == LyudPeople::EEvent::Used && E.Other >= 0 && E.Other < NT)
			{
				Used[(size_t)E.Other]++;
				std::snprintf(Buf, sizeof Buf, " %s %02d:%02d -%s(%s)", DayNames[W.Weekday], (int)W.Hour, (int)((W.Hour - (int)W.Hour) * 60.f),
					W.Things[(size_t)E.Other].Id.c_str(), P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "?");
				Story[(size_t)P.Id] += Buf;
				FlowerVisits += E.Other == Flowers && P.Activity == VisitHome ? 1 : 0;
				WantsKept += E.Other == Bread && P.Activity == Feed && T - WantAt[(size_t)P.Id] < 4.0 * 3600.0 ? 1 : 0;
				WantAt[(size_t)P.Id] = E.Other == Bread ? -1e18 : WantAt[(size_t)P.Id];
				BreadUsedAt[(size_t)P.Id] = E.Other == Bread ? T : BreadUsedAt[(size_t)P.Id];
				if (E.Other == Book)
				{
					if (DueSince[(size_t)P.Id] >= 0.0)
					{
						ReturnLags.push_back((T - DueSince[(size_t)P.Id]) / 86400.0);
					}
					DueSince[(size_t)P.Id] = -1.0;
				}
			}
			else if (E.Kind == LyudPeople::EEvent::Watch)
			{
				std::snprintf(Buf, sizeof Buf, " %s %02d:%02d watches %s", DayNames[W.Weekday], (int)W.Hour, (int)((W.Hour - (int)W.Hour) * 60.f),
					W.People[(size_t)E.Other].Activity >= 0 ? W.Activities[(size_t)W.People[(size_t)E.Other].Activity].Id.c_str() : "?");
				Story[(size_t)P.Id] += Buf;
				// (only whoever has time on their hands: out walking at something free, not on the way to an errand, a line,
				// a once-a-day thing, a gathering, what is on only for a while, nor to anything fixed in their day)
				const FActivity& A = W.Activities[(size_t)std::max(0, P.Activity)];
				WatchNotIdle += P.Activity < 0 || P.State != EState::Going || !A.bFree || A.WhenId >= 0 || A.bGet || A.bOnce || A.bGather || ApptNear(P, 0.6f) ? 1 : 0;
			}
		}
		W.Events.clear();
		for (const FPerson& P : W.People)
		{
			// a new activity begun: the errands' checks
			if (P.Activity != LastAct[(size_t)P.Id])
			{
				LastAct[(size_t)P.Id] = P.Activity;
				if (P.Activity == BuyBread && ForWant(P))
				{
					WantsMade++;
					WantAt[(size_t)P.Id] = T;
				}
				// a want's errand is not begun within an hour and a half of what is fixed in their day
				if (P.Activity >= 0 && W.Activities[(size_t)P.Activity].bGet && ForWant(P) && ApptNear(P, 1.5f))
				{
					ErrandNearAppt++;
					if (ErrandNearAppt <= 3)
					{
						std::printf("(errand near an appointment: %s %s at %.2f)\n", P.Key.c_str(), P.Why.c_str(), W.Hour);
					}
				}
				// the feeding left: the bread it took is gone (a stint of two minutes or more)
				if (FeedSince[(size_t)P.Id] >= 0.0 && T - FeedSince[(size_t)P.Id] >= 120.0)
				{
					FeedStints++;
					FeedStintsUsed += BreadUsedAt[(size_t)P.Id] >= FeedSince[(size_t)P.Id] ? 1 : 0;
				}
				FeedSince[(size_t)P.Id] = -1.0;
			}
			if (P.Activity == Feed && P.State == EState::Doing && FeedSince[(size_t)P.Id] < 0.0)
			{
				FeedSince[(size_t)P.Id] = T;
				if (P.Activity == Return && Book >= 0 && !W.ThingDue(P, Book))
				{
					ReturnNotDue++;
				}
				if (P.Activity == Borrow && Book >= 0 && P.Things[Book])
				{
					GetWithFill++;
				}
			}
			if (P.WatchFor > 0.f)
			{
				if (WatchSince[(size_t)P.Id] < 0.0)
				{
					WatchSince[(size_t)P.Id] = T;
				}
				else if (T - WatchSince[(size_t)P.Id] > 200.0)
				{
					WatchLong++;
					WatchSince[(size_t)P.Id] = T + 1e9;
				}
			}
			else
			{
				WatchSince[(size_t)P.Id] = -1.0;
			}
		}
		// the circles half an hour into their meeting
		for (int Ci = 0; Ci < (int)W.Circles.size(); Ci++)
		{
			const FWorld::FCircle& Cc = W.Circles[(size_t)Ci];
			const float At = Cc.Hour + 0.6f;
			if (((Cc.Days >> W.Weekday) & 1) && HourBefore < At && W.Hour >= At && HourBefore >= 0.f)
			{
				int There = 0;
				for (const int M : Cc.People)
				{
					const FPerson& P = W.People[(size_t)M];
					There += P.Activity == P.CircleAct && P.Place == P.CirclePlace && (P.State == EState::Doing || P.State == EState::Settling) ? 1 : 0;
				}
				Meetings.push_back({ Ci, W.Weekday, There, (int)Cc.People.size() });
				// the guitar's circle stands round the fire: each on a spot of the ring, turned to the middle
				if (Cc.Id == "guitar")
				{
					std::vector<V3> Stood;
					for (const int M : Cc.People)
					{
						const FPerson& P = W.People[(size_t)M];
						if (P.Activity != P.CircleAct || P.Place != P.CirclePlace || P.State != EState::Doing)
						{
							continue;
						}
						const V3 Fire = W.Places[(size_t)P.Place].Portal;
						const float Far = (Fire - P.Pos).Len2D();
						float Turn = std::atan2(Fire.Y - P.Pos.Y, Fire.X - P.Pos.X) * 57.29578f - P.Yaw;
						Turn = std::fabs(std::remainder(Turn, 360.f));
						bool bAlone = true;
						for (const V3& Q : Stood)
						{
							bAlone &= (Q - P.Pos).Len2D() > 0.8f;
						}
						Stood.push_back(P.Pos);
						RingSeen++;
						RingOk += Far > 1.8f && Far < 3.2f && Turn < 20.f && bAlone ? 1 : 0;
					}
				}
			}
		}
		if (T < NextMinute)
		{
			continue;
		}
		NextMinute += 60.0;
		int Crowd = 0;
		std::map<int, int> CrowdBy;
		for (const FPerson& P : W.People)
		{
			if (P.WatchFor > 0.f && P.WatchWho >= 0)
			{
				Crowd = std::max(Crowd, ++CrowdBy[P.WatchWho]);
			}
			if (!P.bTown || P.Activity < 0 || P.State != EState::Doing)
			{
				continue;
			}
			Minutes[W.Activities[(size_t)P.Activity].Id] += 1.0;
			if (P.Activity == Feed && Bread >= 0 && !P.Things[Bread] && !bOff)
			{
				FeedNoBread++;
			}
			if (P.Activity == ReadPaper && Paper >= 0 && !P.Things[Paper] && !bOff)
			{
				PaperNone++;
			}
			if ((P.Activity == ReadBench || P.Activity == ReadHome) && Book >= 0)
			{
				(P.Things[Book] ? ReadWithBook : ReadWithout) += 1.0;
			}
		}
		WatchCrowdMax = std::max(WatchCrowdMax, Crowd);
		for (const FPerson& P : W.People)
		{
			const size_t I = (size_t)P.Id;
			for (int K = 0; K < NT; K++)
			{
				OverMax += P.Things[K] > W.Things[(size_t)K].Max ? 1 : 0;
				Stale += P.Things[K] && W.Things[(size_t)K].Keep > 0 && W.DayIndex() - P.ThingDay[K] >= W.Things[(size_t)K].Keep ? 1 : 0;
			}
			if (!P.bTown)
			{
				continue;
			}
			// on a want's errand, or at the want, while a date, a plan, the outing or the circle is on (and it is not that)
			int Appt = -1;
			if (ApptNear(P, 0.f, &Appt) && P.Activity >= 0 && P.Activity != Appt && P.State == EState::Doing)
			{
				ClashErrand += W.Activities[(size_t)P.Activity].bGet && ForWant(P) ? 1 : 0;
				ClashWant += P.Activity == P.IntentAct && W.Time < P.IntentUntil ? 1 : 0;
			}
			// on the way for more than an hour and a half (not on a train)
			if (P.State == EState::Going && !P.bTrain)
			{
				GoingSince[I] = GoingSince[I] < 0.0 ? T : GoingSince[I];
				if (T - GoingSince[I] > 5400.0)
				{
					LongWays++;
					if (T - GoingSince[I] > LongestWay)
					{
						LongestWay = T - GoingSince[I];
						LongestWho = P.Key + " to " + (P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id : std::string("?"));
					}
					GoingSince[I] = T + 1e9;
				}
			}
			else
			{
				GoingSince[I] = -1.0;
			}
			// a library book due: since when
			if (Book >= 0 && P.Things[Book] && W.ThingDue(P, Book))
			{
				DueSince[I] = DueSince[I] < 0.0 ? T : DueSince[I];
			}
			else if (Book >= 0 && !P.Things[Book])
			{
				DueSince[I] = -1.0;
			}
			// a ritual that needs a thing (crumbs for the birds at nine): lacking it an hour and a half before, done at its hour?
			if (P.RitualAct >= 0 && P.RitualHour >= 2.f && P.RitualHour <= 21.f && !bOff)
			{
				const int Need = W.Activities[(size_t)P.RitualAct].NeedsThing;
				const float From = P.RitualHour - 1.5f, To = P.RitualHour + 0.75f;
				if (Need >= 0 && Need < NT)
				{
					if (LastMinuteHour < From && W.Hour >= From)
					{
						RitualLack[I] = P.Things[Need] ? 1 : 2;
						RitualDid[I] = 0;
					}
					RitualDid[I] |= P.Activity == P.RitualAct && P.State == EState::Doing && W.Hour > P.RitualHour - 0.75f ? 1 : 0;
					if (RitualLack[I] && W.Hour >= To)
					{
						(RitualLack[I] == 2 ? RitualLacking : RitualHad)++;
						(RitualLack[I] == 2 ? RitualKept : RitualHadKept) += RitualDid[I];
						RitualLack[I] = 0;
					}
				}
			}
		}
		LastMinuteHour = W.Hour;
		(void)Day;
	}
	for (const FPerson& P : W.People)
	{
		if (P.bTown && Book >= 0)
		{
			(P.Things[Book] ? Readers : NonReaders)++;
		}
	}
	// a few stories: the longest
	std::vector<int> Order;
	const char* WhoEnv = std::getenv("LYUD_PURSUITS_WHO");
	if (WhoEnv && *WhoEnv)
	{
		std::stringstream SS(WhoEnv);
		std::string Key;
		while (std::getline(SS, Key, ','))
		{
			const int Id = W.FindPerson(Key);
			if (Id >= 0)
			{
				Order.push_back(Id);
			}
		}
	}
	else
	{
		for (int I = 0; I < N; I++)
		{
			Order.push_back(I);
		}
		std::sort(Order.begin(), Order.end(), [&Story](int A, int B) { return Story[(size_t)A].size() > Story[(size_t)B].size(); });
		// (every 25th of those with a story: not only the busiest)
		std::vector<int> Pick;
		for (size_t I = 0; I < Order.size() && Pick.size() < 10; I += 25)
		{
			if (!Story[(size_t)Order[I]].empty())
			{
				Pick.push_back(Order[I]);
			}
		}
		Order = Pick;
	}
	for (const int Id : Order)
	{
		const FPerson& P = W.People[(size_t)Id];
		std::printf("%s (%d, %s)%s%s:\n   %s\n", P.Key.c_str(), P.Age, P.Occupation.c_str(), W.DescribeThings(Id).empty() ? "" : " ", W.DescribeThings(Id).c_str(),
			Story[(size_t)Id].c_str());
	}
	std::printf("\nthe things over %d days (%d townsfolk):\n", NumDays, N);
	for (int K = 0; K < NT; K++)
	{
		std::printf("  %-8s had at the start by %d, got %d times, used %d times\n", W.Things[(size_t)K].Id.c_str(), HadAtStart[K], Got[(size_t)K], Used[(size_t)K]);
	}
	std::printf("errands for something wanted: %d made (the baker's for the birds), %d of them fed the birds within four hours\n", WantsMade, WantsKept);
	std::printf("the library: %d hold a book at the end (%d do not); reading on a bench or at home with a library book %.0f person-minutes, without %.0f\n",
		Readers, NonReaders, ReadWithBook, ReadWithout);
	std::printf("flowers: %d bought, %d carried to a visit\n", FlowersBought, FlowerVisits);
	std::printf("onlookers: %d stops to watch, %d at one show at most\n", W.Watches, WatchCrowdMax);
	std::printf("the circles' meetings:");
	int MeetOk = 0;
	for (const FMeeting& M : Meetings)
	{
		std::printf(" %s %s %d/%d;", W.Circles[(size_t)M.Circle].Id.c_str(), DayNames[M.Day], M.There, M.Of);
		MeetOk += M.There * 2 >= M.Of ? 1 : 0;
	}
	// every circle has a meeting with half of its members there (none of them dead behind the others' numbers)
	int CirclesAlive = 0;
	for (int Ci = 0; Ci < (int)W.Circles.size(); Ci++)
	{
		bool bAlive = false;
		for (const FMeeting& M : Meetings)
		{
			bAlive |= M.Circle == Ci && M.There * 2 >= M.Of;
		}
		CirclesAlive += bAlive ? 1 : 0;
	}
	std::printf("\nminutes:");
	for (const char* Id : { "feed_birds", "buy_bread", "buy_paper", "read_paper", "library_borrow", "library_return", "buy_flowers", "treat_cats", "read_bench", "read_home", "fish_shore",
		"circle_anglers", "circle_knit", "circle_paint", "circle_naturalists", "circle_guitar", "circle_choir" })
	{
		std::printf(" %s %.0f", Id, Minutes[Id]);
	}
	std::printf("\n");
	std::sort(ReturnLags.begin(), ReturnLags.end());
	int OverdueAtEnd = 0;
	for (const FPerson& P : W.People)
	{
		if (Book >= 0 && P.Things[Book] && DueSince[(size_t)P.Id] >= 0.0 && NumDays * 86400.0 - DueSince[(size_t)P.Id] > 7.0 * 86400.0)
		{
			if (++OverdueAtEnd <= 5)
			{
				std::printf("(a week past due: %s (%d, %s), %s)\n", P.Key.c_str(), P.Age, P.Occupation.c_str(), W.DescribeThings(P.Id).c_str());
			}
		}
	}
	std::printf("out of each other's way: %d over a thing's most, %d kept past its days; %d errands for a want begun near an appointment, %d person-minutes on "
		"one and %d at the want while the appointment is on; %d onlookers not idle\n", OverMax, Stale, ErrandNearAppt, ClashErrand, ClashWant, WatchNotIdle);
	std::printf("the feeding: %d stints, the bread used up in %d; rituals needing a thing: %d lacking it 1.5 h before, %d of them kept it (%d had it, %d kept)\n",
		FeedStints, FeedStintsUsed, RitualLacking, RitualKept, RitualHad, RitualHadKept);
	std::printf("books back: %d returned after being due, in %.1f days at the median, %.1f at most; %d held a week past due at the end\n", (int)ReturnLags.size(),
		ReturnLags.empty() ? 0.0 : ReturnLags[ReturnLags.size() / 2], ReturnLags.empty() ? 0.0 : ReturnLags.back(), OverdueAtEnd);
	std::printf("on the way over an hour and a half: %d (longest %.0f min: %s)\n", LongWays, LongestWay / 60.0, LongestWho.c_str());
	if (!bOff)
	{
		CHECK(NT >= 4 && Bread >= 0 && Book >= 0 && Flowers >= 0 && Catch >= 0, "the things are known (%d)", NT);
		CHECK(HadAtStart[Book] > 40 && HadAtStart[Bread] > 5, "the world begins with books out and crusts kept (%d, %d)", HadAtStart[Book], HadAtStart[Bread]);
		CHECK(Minutes["feed_birds"] > 300.0 && FeedNoBread == 0, "the birds are fed, and only with bread in hand (%.0f person-minutes, %d without)", Minutes["feed_birds"], FeedNoBread);
		CHECK(WantsMade > 10 && WantsKept * 2 >= WantsMade, "whoever wants to feed the birds and has no bread buys it first, and then does (%d of %d)", WantsKept, WantsMade);
		CHECK(Used[(size_t)Bread] > 0 && Got[(size_t)Bread] > 0, "bread is bought and used up (%d, %d)", Got[(size_t)Bread], Used[(size_t)Bread]);
		CHECK(NumDays < 5 || (Got[(size_t)Book] > 20 && Used[(size_t)Book] > 10), "books are borrowed and taken back (%d, %d)", Got[(size_t)Book], Used[(size_t)Book]);
		{
			// every library book somebody holds is one of the library's works, and they are not all the same one
			int Titled = 0, Held = 0;
			std::set<std::string> Different;
			for (const FPerson& P : W.People)
			{
				if (P.Things[Book])
				{
					Held++;
					const std::string Key = W.ThingTitle(P.Id, "book");
					Titled += Key.rfind("book.title.", 0) == 0 && Key.size() > 11 ? 1 : 0;
					Different.insert(Key);
				}
			}
			CHECK(Held > 40 && Titled == Held && (int)Different.size() * 2 > Held, "every book held has a title (%d of %d, %d different)", Titled, Held, (int)Different.size());
		}
		CHECK(Paper >= 0 && HadAtStart[Paper] > 30 && Got[(size_t)Paper] > 10 && Minutes["read_paper"] > 300.0 && PaperNone == 0,
			"the morning paper: some take it by post, the others buy it at a kiosk, and nobody reads the air (%d had it, %d bought, %.0f person-minutes read, %d without)",
			Paper >= 0 ? HadAtStart[Paper] : 0, Paper >= 0 ? Got[(size_t)Paper] : 0, Minutes["read_paper"], PaperNone);
		CHECK(ReturnNotDue == 0 && GetWithFill == 0, "no book goes back before it is due, nobody borrows a second (%d, %d)", ReturnNotDue, GetWithFill);
		CHECK(ReadWithBook > 1000.0 && Minutes["read_bench"] > 500.0, "library books are read on benches and at home (%.0f person-minutes with a book; the benches %.0f)", ReadWithBook, Minutes["read_bench"]);
		CHECK(NumDays < 5 || (FlowersBought > 0 && FlowerVisits * 2 >= FlowersBought), "a birthday's guests buy flowers and carry them to the visit (%d; %d)", FlowersBought, FlowerVisits);
		CHECK(NumDays < 6 || (Got[(size_t)Catch] > 0 && Used[(size_t)Catch] > 0), "the anglers catch something, and it is eaten or goes to the cats (%d, %d)", Got[(size_t)Catch], Used[(size_t)Catch]);
		CHECK(NumDays < 7 || ((int)Meetings.size() >= 8 && MeetOk * 4 >= (int)Meetings.size() * 3 && CirclesAlive == (int)W.Circles.size()),
			"the circles meet: at least half of the members at three meetings in four, every circle at one or more (%d of %d; %d of %d circles)", MeetOk, (int)Meetings.size(), CirclesAlive, (int)W.Circles.size());
		CHECK(NumDays < 7 || (RingSeen >= 6 && RingOk == RingSeen), "the guitar's circle stands in a ring round the fire, everybody turned to it (%d of %d)", RingOk, RingSeen);
		CHECK(OverMax == 0 && Stale == 0, "nobody holds more of a thing than its most, nor keeps it past its days (%d, %d person-minutes)", OverMax, Stale);
		CHECK(FeedStints > 20 && FeedStintsUsed == FeedStints, "every feeding of the birds uses the bread up (%d of %d)", FeedStintsUsed, FeedStints);
		CHECK(ErrandNearAppt == 0 && ClashErrand == 0 && ClashWant <= 60,
			"a want's errand is not begun within 1.5 h of a date, a plan, the outing or a circle, nor done (or the want) while one is on (%d; %d, %d person-minutes)",
			ErrandNearAppt, ClashErrand, ClashWant);
		CHECK(WatchNotIdle == 0, "only the idle stop to watch: out walking at something free, not bound for an errand or anything fixed (%d not)", WatchNotIdle);
		CHECK(NumDays < 3 || (RitualLacking > 20 && RitualKept * 10 >= RitualLacking * 3 && RitualKept * RitualHad * 10 >= RitualHadKept * RitualLacking * 9),
			"a ritual that needs a thing is kept without it in hand 1.5 h before about as often as with it (%d of %d; with it %d of %d)", RitualKept, RitualLacking,
			RitualHadKept, RitualHad);
		CHECK(OverdueAtEnd == 0 && (ReturnLags.empty() || ReturnLags.back() < 8.0), "a library book goes back within a week of being due (at most %.1f days; %d a week past due)",
			ReturnLags.empty() ? 0.0 : ReturnLags.back(), OverdueAtEnd);
		CHECK(LongWays == 0, "nobody is on the way for more than an hour and a half (%d; %s)", LongWays, LongestWho.c_str());
		CHECK(W.Watches > 30 && WatchCrowdMax <= 4 && WatchLong == 0, "passers-by stop to watch, a few at a time and not for long (%d stops, %d at most, %d over three minutes)", W.Watches, WatchCrowdMax, WatchLong);
	}
	else
	{
		CHECK(W.Gots == 0 && W.Watches == 0 && W.Wants == 0 && MeetOk == 0, "off: no things, no errands for a want, no onlookers, no circle gathers (%d, %d, %d, %d)", W.Gots, W.Wants, W.Watches, MeetOk);
	}
	std::printf("  a step of %.0f s costs %.3f ms (%ld steps, %d people)\n", Dt, Ms / std::max(1L, Steps), Steps, N);
	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}
