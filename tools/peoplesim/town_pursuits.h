#include <set>
// tools/peoplesim/run.sh pursuits [days] [off]: the town over several days, looked at for what people set out to do by
// themselves (docs/town_pursuits.md, Private/People/PeoplePursuits.cpp): the things they carry (bread for the birds, a
// library book, flowers, a catch), the errands they run for them, the circles' weekly meetings and whoever stops to
// watch, and the weekend fair (its conditions switched as StreetLifeModel.h does: put up on Friday evening, open on
// Saturday 10-22 and Sunday 10-21): sweets bought at its tents while it is open and eaten after on a promenade bench,
// children there only with a grown-up of their home, households' afternoons and evenings, friends met there, onlookers
// by the rides. "off" runs the same town without the pursuits (FWorld::bPursuits false): what it was before.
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
	// the weekend fair's side (docs/town_pursuits.md "At the fair")
	const int Sweet = W.ThingId("sweet");
	const int WfSweet = W.FindActivity("wfair_sweet"), EatSweet = W.FindActivity("eat_sweet"), FamDay = W.FindActivity("wfair_family_day"),
		FamEve = W.FindActivity("wfair_family_eve"), FairFriends = W.FindActivity("wfair_friends"), WfBuy = W.FindActivity("wfair_buy");
	const std::set<std::string> SweetTents = { "P-WFAIR-APPLE", "P-WFAIR-COTTON", "P-WFAIR-SWEETS" };
	std::set<int> RideActs;
	for (const char* Id : { "wfair_ride_chain", "wfair_ride_boats", "fair_ride_carousel", "fair_ride_wheel", "wfair_game" })
	{
		RideActs.insert(W.FindActivity(Id));
	}
	int SweetGot = 0, SweetGotClosed = 0, SweetGotElsewhere = 0, SweetEaten = 0, SweetUsedElsewhere = 0, SweetWants = 0, SweetWantsKept = 0, KidSweets = 0, KidSweetsAlone = 0;
	int KidsWithStarts = 0, KidsAlone = 0, FriendsStarts = 0, FriendsJoined = 0, RideWatches = 0, KeysOnFair = 0;
	double EatNoSweet = 0.0, FamMinutes = 0.0, FamKidMinutes = 0.0, FamKidAlone = 0.0;
	std::set<std::string> FamiliesTogether;
	std::vector<double> SweetWantAt((size_t)N, -1e18);
	bool bFairOpen = false;
	int CondTick = 0;
	for (const char* Id : { "wfair_ride_chain", "wfair_ride_boats", "fair_ride_carousel", "fair_ride_wheel", "wfair_game", "wfair_buy" })
	{
		const int Ai = W.FindActivity(Id);
		KeysOnFair += Ai >= 0 && W.Activities[(size_t)Ai].bKidsWith ? 1 : 0;
	}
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
	// company (docs/town_pursuits.md "Company"): every step, how far each follower is from the one they walk with while both
	// walk; gatherings: per minute, the chats on (their size, how long each lasts); the birds' other feeders
	const int Seeds = W.ThingId("seeds"), Lard = W.ThingId("lard");
	const int FeedPigeons = W.FindActivity("feed_pigeons"), SeedsBench = W.FindActivity("seeds_bench"), FeedSwans = W.FindActivity("feed_swans"),
		TossScraps = W.FindActivity("toss_scraps"), BuySeeds = W.FindActivity("buy_seeds");
	long WalkSteps = 0, WalkNear = 0, WalkFar = 0;
	double WalkMaxApart = 0.0, CompanyMinutes = 0.0;
	int FedNoSeeds = 0, ScrapsNoCatch = 0, SwanMinutes = 0, SwanWithKin = 0, SeedWants = 0;
	std::vector<double> HuddleSince((size_t)N, -1.0);
	std::vector<int> Level((size_t)N, 0);     // (beside whom they were last level: their leader's id + 1)
	std::vector<double> HuddleLives;
	int HuddleBiggest = 0, HuddleMembersMax = 0;
	std::map<std::string, int> HuddleWhere, CompanyWhat;     // (where the chats gathered, what was walked together)
	std::vector<int> WalkWas((size_t)N, -1);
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
		if (CondTick-- <= 0)
		{
			// the weekend fair's conditions, as ULyudStreetLife works them out (a dry week: every weekend day fit for it)
			CondTick = 15;
			const int Wd = W.Weekday;
			const float H = W.Hour;
			bFairOpen = (Wd == 5 && H >= 10.f && H < 22.f) || (Wd == 6 && H >= 10.f && H < 21.f);
			W.SetCondition("wfair_setup", Wd == 4 && H >= 17.f && H < 20.f);
			W.SetCondition("wfair_out", (Wd == 4 && H >= 17.f) || Wd == 5 || (Wd == 6 && H < 22.5f));
			W.SetCondition("wfair_open", bFairOpen);
			W.SetCondition("wfair_eve", bFairOpen && H >= W.Sunset - 0.75f);
			W.SetCondition("fair_rides", Wd >= 5 && H >= 10.f && H < 19.f);
		}
		const float HourBefore = W.PrevHour;
		const auto T0 = std::chrono::high_resolution_clock::now();
		W.Step(Dt);
		Ms += std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - T0).count();
		Steps++;
		for (const int F : W.Walkers)
		{
			const FPerson& P = W.People[(size_t)F];
			const FPerson& L = W.People[(size_t)P.WalkWith];
			if (WalkWas[(size_t)F] != P.WalkWith && P.Activity >= 0)
			{
				CompanyWhat[W.Activities[(size_t)P.Activity].Id]++;
			}
			WalkWas[(size_t)F] = P.WalkWith;
			const double Apart = (L.Pos - P.Pos).Len2D();
			// (once they are level: coming up to them, after joining or after waiting at a spot, is not counted in the most)
			if (!P.bTether)
			{
				Level[(size_t)F] = 0;
			}
			else if (Apart < 2.0)
			{
				Level[(size_t)F] = P.WalkWith + 1;
			}
			if (P.bTether && L.Speed > 0.05f && L.Pose == EPose::Walk && P.State == EState::Doing)
			{
				WalkSteps++;
				WalkNear += Apart < 2.f ? 1 : 0;
				WalkFar += Apart > 5.f ? 1 : 0;
				if (Level[(size_t)F] == P.WalkWith + 1)
				{
					WalkMaxApart = std::max(WalkMaxApart, Apart);
				}
			}
		}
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
				if (E.Other == Sweet)
				{
					SweetGot++;
					SweetGotClosed += bFairOpen ? 0 : 1;
					if (P.Age >= 14 && (P.Activity == WfSweet || P.Activity == WfBuy))
					{
						// a sweet of their own (not a child's treat): at a tent that sells them, not the tea tent nor the balloons'
						const int Pl = P.Slot >= 0 ? W.Slots[(size_t)P.Slot].Place : P.Place;
						SweetGotElsewhere += Pl >= 0 && SweetTents.count(W.Places[(size_t)Pl].Id) ? 0 : 1;
					}
					if (P.Age < 14)
					{
						KidSweets++;
						KidSweetsAlone += W.GrownUpBy(P, 45.f) ? 0 : 1;
						if (!W.GrownUpBy(P, 45.f))
						{
							std::printf("  (a child's sweet alone: %s %d at %s, %s)\n", P.Key.c_str(), P.Age, P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "?", P.Why.c_str());
						}
					}
				}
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
				if (E.Other == Sweet)
				{
					SweetEaten++;
					SweetUsedElsewhere += P.Activity == EatSweet ? 0 : 1;
					SweetWantsKept += P.Activity == EatSweet && T - SweetWantAt[(size_t)P.Id] < 4.0 * 3600.0 ? 1 : 0;
					SweetWantAt[(size_t)P.Id] = -1e18;
				}
			}
			else if (E.Kind == LyudPeople::EEvent::Watch)
			{
				RideWatches += RideActs.count(W.People[(size_t)E.Other].Activity) ? 1 : 0;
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
				if (P.Activity == Return && Book >= 0 && !W.ThingDue(P, Book))
				{
					ReturnNotDue++;
				}
				if (P.Activity == Borrow && Book >= 0 && P.Things[Book])
				{
					GetWithFill++;
				}
				if (P.Activity >= 0 && P.Activity == WfSweet && P.Why.compare(0, 4, "for ") == 0)
				{
					SweetWants++;
					SweetWantAt[(size_t)P.Id] = T;
				}
				if (P.Activity >= 0 && P.Age < 14 && W.Activities[(size_t)P.Activity].bKidsWith)
				{
					KidsWithStarts++;
					KidsAlone += W.GrownUpBy(P, 45.f) ? 0 : 1;
				}
				if (P.Activity >= 0 && P.Activity == FairFriends)
				{
					FriendsStarts++;
					bool bJoined = false;
					for (const int F : P.FriendIds)
					{
						const FPerson& Q = W.People[(size_t)F];
						bJoined |= Q.Activity == FairFriends && (Q.State == EState::Doing || Q.State == EState::Settling);
					}
					FriendsJoined += bJoined ? 1 : 0;
				}
				SeedWants += P.Activity == BuySeeds && P.Why.compare(0, 4, "for ") == 0 ? 1 : 0;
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
			CompanyMinutes += P.WalkWith >= 0 && P.bTether ? 1.0 : 0.0;
			if ((P.Activity == FeedPigeons || P.Activity == SeedsBench || P.Activity == FeedSwans) && P.WalkWith < 0 && P.Why != "company" && Seeds >= 0 && !P.Things[Seeds])
			{
				FedNoSeeds++;
			}
			if (P.Activity == TossScraps && Catch >= 0 && !P.Things[Catch])
			{
				ScrapsNoCatch++;
			}
			if (P.Activity == FeedSwans && P.Age < 12)
			{
				// a child at the swans: a grown-up of theirs by
				SwanMinutes++;
				for (const FPerson& Q : W.People)
				{
					if (Q.Age >= 18 && Q.Household == P.Household && (Q.Pos - P.Pos).Len2D() < 4.f)
					{
						SwanWithKin++;
						break;
					}
				}
			}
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
			if (P.Activity == EatSweet && Sweet >= 0 && !P.Things[Sweet])
			{
				EatNoSweet += 1.0;
			}
			if (P.Activity >= 0 && (P.Activity == FamDay || P.Activity == FamEve))
			{
				FamMinutes += 1.0;
				// a child at it: with a grown-up of theirs at it too (a household with both there counts as a family's outing)
				bool bGrownUp = false;
				for (const int R : W.Places[(size_t)P.Home].Residents)
				{
					const FPerson& Q = W.People[(size_t)R];
					bGrownUp |= R != P.Id && Q.Household == P.Household && Q.Age >= 18 && (Q.Activity == FamDay || Q.Activity == FamEve)
						&& (Q.State == EState::Doing || Q.State == EState::Settling || Q.State == EState::Going);
				}
				if (P.Age < 14)
				{
					FamKidMinutes += 1.0;
					FamKidAlone += bGrownUp ? 0.0 : 1.0;
					if (bGrownUp)
					{
						FamiliesTogether.insert(P.Household);
					}
				}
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
		// the gatherings' chats: who they gathered round, how many, since when
		for (const FPerson& P : W.People)
		{
			const bool bRound = P.Huddle == P.Id;
			double& Since = HuddleSince[(size_t)P.Id];
			if (bRound && Since < 0.0)
			{
				Since = T;
				HuddleWhere[P.Place >= 0 ? W.Places[(size_t)P.Place].Kind : std::string("?")]++;
			}
			else if (!bRound && Since >= 0.0)
			{
				HuddleLives.push_back((T - Since) / 60.0);
				Since = -1.0;
			}
			if (bRound)
			{
				HuddleBiggest = std::max(HuddleBiggest, 1 + (int)P.HuddleN);
				int Members = 1;
				for (const FPerson& Q : W.People)
				{
					Members += Q.Huddle == P.Id && Q.Id != P.Id ? 1 : 0;
				}
				HuddleMembersMax = std::max(HuddleMembersMax, Members);
			}
		}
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
	std::printf("onlookers: %d stops to watch, %d at one show at most (%d by the fair's rides and games)\n", W.Watches, WatchCrowdMax, RideWatches);
	std::printf("the weekend fair: sweets %d got (%d while it was shut, %d not at a sweet tent; %d by children, %d of them without a grown-up of theirs by; %d treats), %d eaten (%d not on a bench);\n"
		"  errands for a sweet %d, eaten within four hours %d; children starting a ride, a game or a tent's line %d (%d alone);\n"
		"  households' afternoons and evenings %.0f person-minutes, children %.0f (%.0f without a grown-up of theirs at it), %d households with children there together;\n"
		"  friends met there %d times, %d joining a friend\n",
		SweetGot, SweetGotClosed, SweetGotElsewhere, KidSweets, KidSweetsAlone, W.Treats, SweetEaten, SweetUsedElsewhere, SweetWants, SweetWantsKept, KidsWithStarts, KidsAlone,
		FamMinutes, FamKidMinutes, FamKidAlone, (int)FamiliesTogether.size(), FriendsStarts, FriendsJoined);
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
	double HuddleMean = 0.0, HuddleLongest = 0.0;
	for (const double Life : HuddleLives)
	{
		HuddleMean += Life / std::max<size_t>(1, HuddleLives.size());
		HuddleLongest = std::max(HuddleLongest, Life);
	}
	int HuddlesOn = 0;
	for (const FPerson& P : W.People)
	{
		HuddlesOn += P.Huddle == P.Id ? 1 : 0;
	}
	std::printf("company: %d walks set out with theirs, %d fell in with a walker; %.0f person-minutes beside somebody; walking beside: of %ld steps %.1f%% within 2 m, %.2f%% over 5 m, %.1f m at most once level\n",
		W.Companies, W.WalkJoins, CompanyMinutes, WalkSteps, 100.0 * WalkNear / std::max(1L, WalkSteps), 100.0 * WalkFar / std::max(1L, WalkSteps), WalkMaxApart);
	std::printf("gatherings: %d chats, %d came up to one; %d over (%.1f minutes on average, %.0f the longest), %d on at the end; %d together at most\n",
		W.Huddles, W.HuddleJoins, (int)HuddleLives.size(), HuddleMean, HuddleLongest, HuddlesOn, HuddleMembersMax);
	std::printf("  walked together:");
	for (const auto& It : CompanyWhat)
	{
		std::printf(" %s %d", It.first.c_str(), It.second);
	}
	std::printf("\n  the chats gathered at:");
	for (const auto& It : HuddleWhere)
	{
		if (It.second >= 20)
		{
			std::printf(" %s %d", It.first.c_str(), It.second);
		}
	}
	std::printf("\n");
	std::printf("the birds' other feeders: seeds had %d times (%d errands for a want), used %d times; a child at the swans %d minutes, %d of them with a grown-up of theirs by\n",
		Seeds >= 0 ? Got[(size_t)Seeds] : -1, SeedWants, Seeds >= 0 ? Used[(size_t)Seeds] : -1, SwanMinutes, SwanWithKin);
	std::printf("\nminutes:");
	for (const char* Id : { "feed_birds", "buy_bread", "buy_paper", "read_paper", "library_borrow", "library_return", "buy_flowers", "treat_cats", "read_bench", "read_home", "fish_shore",
		"circle_anglers", "circle_knit", "circle_paint", "circle_naturalists", "circle_guitar", "circle_choir", "buy_seeds", "feed_pigeons", "seeds_bench",
		"feed_swans", "toss_scraps", "huddle_chat", "huddle_sit", "stroll", "walk", "buy_lard", "hang_feeder",
		"wfair_sweet", "eat_sweet", "wfair_family_day", "wfair_family_eve", "wfair_friends", "wfair_buy" })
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
		if (NumDays >= 7)
		{
			CHECK(Sweet >= 0 && WfSweet >= 0 && EatSweet >= 0 && FamDay >= 0 && FamEve >= 0 && FairFriends >= 0 && KeysOnFair == 6,
				"the fair's errands, households, friends and keys on its rows are in the town (%d of 6 keyed)", KeysOnFair);
			CHECK(SweetGot > 20 && SweetGotClosed == 0 && SweetGotElsewhere == 0, "sweets are bought at the fair's sweet tents, and only while it is open (%d; %d while shut, %d at another tent)",
				SweetGot, SweetGotClosed, SweetGotElsewhere);
			CHECK(SweetWants > 5 && SweetWantsKept * 2 >= SweetWants, "whoever wants a sweet buys one at a tent first, and eats it after (%d of %d)", SweetWantsKept, SweetWants);
			CHECK(SweetEaten > 10 && SweetUsedElsewhere == 0 && EatNoSweet == 0.0, "sweets are eaten on a promenade bench, never without one in hand (%d; %d elsewhere, %.0f minutes without)",
				SweetEaten, SweetUsedElsewhere, EatNoSweet);
			CHECK(KidSweets > 0 && KidSweetsAlone == 0 && KidsWithStarts > 0 && KidsAlone == 0,
				"children get sweets, ride and play at the fair only with a grown-up of their home by (%d sweets, %d starts; %d and %d alone)", KidSweets, KidsWithStarts, KidSweetsAlone, KidsAlone);
			CHECK((int)FamiliesTogether.size() >= 5 && FamKidAlone * 10.0 <= FamKidMinutes,
				"households bring their children to the fair together (%d households; children %.0f of %.0f minutes with a grown-up of theirs)", (int)FamiliesTogether.size(),
				FamKidMinutes - FamKidAlone, FamKidMinutes);
			CHECK(FriendsStarts > 5 && FriendsJoined > 0, "friends meet at the fair (%d, %d joining a friend there)", FriendsStarts, FriendsJoined);
			CHECK(RideWatches > 0, "passers-by stop to watch the fair's rides and games (%d)", RideWatches);
		}
		CHECK(W.Watches > 30 && WatchCrowdMax <= 4 && WatchLong == 0, "passers-by stop to watch, a few at a time and not for long (%d stops, %d at most, %d over three minutes)", W.Watches, WatchCrowdMax, WatchLong);
		// company: walks set out on together and joined on the way, and those beside somebody keep beside them
		CHECK(W.Companies > 20 && W.WalkJoins > 5 && CompanyMinutes > 1000.0, "walks are walked in company (%d set out together, %d joined, %.0f person-minutes)", W.Companies, W.WalkJoins, CompanyMinutes);
		CHECK(WalkSteps > 1000 && WalkNear >= WalkSteps * 9 / 10 && WalkFar * 100 <= WalkSteps && WalkMaxApart < 8.0,
			"walking together they keep within a step or two (%.1f%% within 2 m, %.2f%% over 5 m, %.1f m at most once level)", 100.0 * WalkNear / std::max(1L, WalkSteps),
			100.0 * WalkFar / std::max(1L, WalkSteps), WalkMaxApart);
		// gatherings: chats form, a few at a time, and break up again
		CHECK(W.Huddles > 30 && W.HuddleJoins > W.Huddles && HuddleMembersMax <= 4 && HuddleBiggest <= 4, "people who know each other stop together for a chat, four at most (%d chats, %d came up, %d at most)",
			W.Huddles, W.HuddleJoins, HuddleMembersMax);
		CHECK(HuddleLives.size() * 10 >= (size_t)W.Huddles * 9 && HuddleLongest < 60.0 && HuddleMean > 3.0 && HuddleMean < 25.0,
			"and the chats break up again (%d of %d over, %.1f minutes on average, %.0f the longest)", (int)HuddleLives.size(), W.Huddles, HuddleMean, HuddleLongest);
		// the birds' other feeders: each happens, and only with what it needs bought first
		CHECK(Minutes["feed_pigeons"] > 60.0 && Minutes["seeds_bench"] > 60.0 && Minutes["feed_swans"] > 30.0 && Minutes["toss_scraps"] > 20.0,
			"the pigeons on the square, the old ones' seeds on a bench, the children's swans, the anglers' gulls (%.0f, %.0f, %.0f, %.0f person-minutes)",
			Minutes["feed_pigeons"], Minutes["seeds_bench"], Minutes["feed_swans"], Minutes["toss_scraps"]);
		CHECK(FedNoSeeds == 0 && ScrapsNoCatch == 0 && Seeds >= 0 && Got[(size_t)Seeds] > 10 && SeedWants > 5, "seeds are bought before they are thrown, scraps only from a catch (%d, %d without; %d bought, %d for a want)",
			FedNoSeeds, ScrapsNoCatch, Seeds >= 0 ? Got[(size_t)Seeds] : -1, SeedWants);
		CHECK(SwanMinutes > 30 && SwanWithKin * 2 >= SwanMinutes, "a child feeds the swans with a grown-up of theirs by (%d of %d minutes)", SwanWithKin, SwanMinutes);
	}
	else
	{
		CHECK(W.Gots == 0 && W.Watches == 0 && W.Wants == 0 && MeetOk == 0, "off: no things, no errands for a want, no onlookers, no circle gathers (%d, %d, %d, %d)", W.Gots, W.Wants, W.Watches, MeetOk);
	}
	std::printf("  a step of %.0f s costs %.3f ms (%ld steps, %d people)\n", Dt, Ms / std::max(1L, Steps), Steps, N);
	if (!bOff && NumDays >= 7)
	{
		// a frost (two days from a Monday at -5 C): the yards' feeders hung with lard, bought first
		FWorld Cold;
		Cold.Load(DataDir, AnimalsDir);
		Cold.AssignHomes();
		AttachRail(Cold);
		if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
		{
			Manners.Bind(Cold);
			Manners.ApplyLikes(Cold);
		}
		FClock CC = FClock::At(0, 4.f);
		CC.Set(Cold);
		Cold.TempC = -5.f;
		Cold.Resettle();
		const int Hang = Cold.FindActivity("hang_feeder"), LardT = Cold.ThingId("lard");
		int Hung = 0, HungNoLard = 0, LardBought = 0;
		std::vector<int> Was(Cold.People.size(), -1);
		for (double T = 0.0; T < 2 * 86400.0; T += Dt)
		{
			CC.Seconds += Dt;
			CC.Set(Cold);
			Cold.TempC = -5.f;
			Cold.Step(Dt);
			for (const LyudPeople::FEvent& E : Cold.Events)
			{
				LardBought += E.Kind == LyudPeople::EEvent::Got && E.Other == LardT ? 1 : 0;
			}
			Cold.Events.clear();
			for (const FPerson& P : Cold.People)
			{
				if (P.Activity != Was[(size_t)P.Id])
				{
					Was[(size_t)P.Id] = P.Activity;
					if (P.Activity == Hang)
					{
						Hung++;
						HungNoLard += LardT >= 0 && !P.Things[LardT] ? 1 : 0;
					}
				}
			}
		}
		std::printf("a frost: lard bought %d times, the yards' feeders hung %d times (%d without lard)\n", LardBought, Hung, HungNoLard);
		CHECK(Lard >= 0 && LardBought > 0 && Hung > 0 && HungNoLard == 0, "in a frost lard is bought and hung on the yards' feeders, never without (%d, %d, %d)", LardBought, Hung, HungNoLard);
	}
	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}
