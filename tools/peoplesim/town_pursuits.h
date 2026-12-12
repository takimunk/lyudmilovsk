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
			}
			else if (E.Kind == LyudPeople::EEvent::Watch)
			{
				std::snprintf(Buf, sizeof Buf, " %s %02d:%02d watches %s", DayNames[W.Weekday], (int)W.Hour, (int)((W.Hour - (int)W.Hour) * 60.f),
					W.People[(size_t)E.Other].Activity >= 0 ? W.Activities[(size_t)W.People[(size_t)E.Other].Activity].Id.c_str() : "?");
				Story[(size_t)P.Id] += Buf;
			}
		}
		W.Events.clear();
		for (const FPerson& P : W.People)
		{
			// a new activity begun: the errands' checks
			if (P.Activity != LastAct[(size_t)P.Id])
			{
				LastAct[(size_t)P.Id] = P.Activity;
				if (P.Activity == BuyBread && P.Why.compare(0, 4, "for ") == 0)
				{
					WantsMade++;
					WantAt[(size_t)P.Id] = T;
				}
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
		CHECK(W.Watches > 30 && WatchCrowdMax <= 4 && WatchLong == 0, "passers-by stop to watch, a few at a time and not for long (%d stops, %d at most, %d over three minutes)", W.Watches, WatchCrowdMax, WatchLong);
	}
	else
	{
		CHECK(W.Gots == 0 && W.Watches == 0 && W.Wants == 0 && MeetOk == 0, "off: no things, no errands for a want, no onlookers, no circle gathers (%d, %d, %d, %d)", W.Gots, W.Wants, W.Watches, MeetOk);
	}
	std::printf("  a step of %.0f s costs %.3f ms (%ld steps, %d people)\n", Dt, Ms / std::max(1L, Steps), Steps, N);
	std::printf(Failures ? "%d FAILED\n" : "ok\n", Failures);
	return Failures ? 1 : 0;
}
