// tools/peoplesim/run.sh pursuits_rules: the pursuits' rules one at a time on the real town (docs/town_pursuits.md),
// short runs and set-ups rather than a week: a thing's most; what everybody holds when the world begins is the same for
// the same day and seed, however the calendar got there; two runs of the same morning hold the same; no bread to be had
// anywhere (the shops shut) and the wants are dropped, nobody feeds the birds from an empty hand or stands about; and the
// game's side of the birds' crumbs (a resident's pile tames nobody for the player). The week's run with the rules of
// "What keeps out of whose way" watched all the time is `pursuits [days]` (town_pursuits.h).
// Included by peoplesim.cpp.

namespace PursuitsRulesDetail
{
	static bool LoadTown(FWorld& W, LyudPeople::FManners& Manners)
	{
		if (!W.Load(DataDir, AnimalsDir))
		{
			std::printf("load failed: %s\n", W.LastError.c_str());
			return false;
		}
		W.AssignHomes();
		AttachRail(W);
		if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
		{
			Manners.Bind(W);
			Manners.ApplyLikes(W);
		}
		return true;
	}

	// Seconds of the clock from Monday 00:00 of week 0
	static void Begin(FWorld& W, FClock& C, double Seconds)
	{
		C.Seconds = Seconds;
		C.Set(W);
		W.TempC = 14.f;
		W.Resettle();
	}

	static void Run(FWorld& W, FClock& C, double Seconds, const std::function<void()>& EachStep = nullptr)
	{
		for (double T = 0.0; T < Seconds; T += 2.0)
		{
			C.Seconds += 2.0;
			C.Set(W);
			W.TempC = 14.f;
			W.Step(2.f);
			if (EachStep)
			{
				EachStep();
			}
			W.Events.clear();
		}
	}

	// how many people hold something other than the other world's people (count, tag and day of every thing)
	static int ThingsDiffer(const FWorld& A, const FWorld& B, std::string* First = nullptr)
	{
		int Differ = 0;
		for (size_t I = 0; I < A.People.size() && I < B.People.size(); I++)
		{
			const FPerson& P = A.People[I];
			const FPerson& Q = B.People[I];
			bool bSame = true;
			for (int K = 0; K < FPerson::MaxThings; K++)
			{
				bSame &= P.Things[K] == Q.Things[K] && (!P.Things[K] || (P.ThingTag[K] == Q.ThingTag[K] && P.ThingDay[K] == Q.ThingDay[K] && P.ThingUse[K] == Q.ThingUse[K]));
			}
			if (!bSame && First && First->empty())
			{
				*First = P.Key + ": " + A.DescribeThings(P.Id) + " | " + B.DescribeThings(Q.Id);
			}
			Differ += bSame ? 0 : 1;
		}
		return Differ;
	}

	static int Holders(const FWorld& W, int Thing)
	{
		int N = 0;
		for (const FPerson& P : W.People)
		{
			N += Thing >= 0 && P.Things[Thing] ? 1 : 0;
		}
		return N;
	}
}

static int PursuitsRules()
{
	using namespace PursuitsRulesDetail;
	const double Day = 86400.0;
	FWorld W;
	LyudPeople::FManners Manners;
	if (!LoadTown(W, Manners))
	{
		return 1;
	}
	FClock C;
	const int Bread = W.ThingId("bread"), Book = W.ThingId("book");
	const int Feed = W.FindActivity("feed_birds");
	CHECK(Bread >= 0 && Book >= 0 && Feed >= 0, "bread, the book and feed_birds are known (%d, %d, %d)", Bread, Book, Feed);
	if (Bread < 0 || Book < 0 || Feed < 0)
	{
		std::printf("%d FAILED\n", Failures);
		return 1;
	}

	// --- a thing's most: given more, they hold the most; taken more than they have, none (not 255) ---
	{
		Begin(W, C, 1 * Day + 9.0 * 3600.0);
		Run(W, C, 4.0);
		FPerson& P = W.People[(size_t)W.FindPerson(W.People[0].Key)];
		uint8_t Was[FPerson::MaxThings];
		std::memcpy(Was, P.Things, sizeof Was);
		P.Things[Bread] = 0;
		W.GiveThing(P, Bread, 5);
		const int Given = P.Things[Bread];
		W.GiveThing(P, Bread, 1);
		const int Again = P.Things[Bread];
		W.TakeThing(P, Bread, 3);
		const int Taken = P.Things[Bread];
		W.TakeThing(P, Bread, 1);
		CHECK(Given == W.Things[(size_t)Bread].Max && Again == Given && Taken == 0 && P.Things[Bread] == 0,
			"a thing's most: five loaves given are %d, one more %d, three taken leave %d, one more %d (most %d)", Given, Again, Taken, (int)P.Things[Bread],
			W.Things[(size_t)Bread].Max);
		std::memcpy(P.Things, Was, sizeof Was);
		W.Events.clear();
	}

	// --- what everybody holds when the world begins: the same for the same day and seed, however the calendar got there ---
	{
		FWorld A;
		LyudPeople::FManners MA;
		FWorld B;
		LyudPeople::FManners MB;
		if (!LoadTown(A, MA) || !LoadTown(B, MB))
		{
			return 1;
		}
		FClock CA, CB;
		// both begin on a Wednesday at ten
		Begin(A, CA, 2 * Day + 10.0 * 3600.0);
		Begin(B, CB, 2 * Day + 10.0 * 3600.0);
		Run(A, CA, 2.0);
		Run(B, CB, 2.0);
		std::string First;
		const int Same = ThingsDiffer(A, B, &First);
		CHECK(Same == 0 && Holders(A, Book) > 40 && Holders(A, Bread) > 5, "two worlds begun on the same day hold the same (%d differ; %d books, %d with bread) %s", Same,
			Holders(A, Book), Holders(A, Bread), First.c_str());
		// over midnight: nothing is rolled again (the same books, kept their tags), only what went stale goes
		Begin(A, CA, 2 * Day + 23.9 * 3600.0);
		Run(A, CA, 2.0);
		std::vector<uint16_t> Tags;
		for (const FPerson& P : A.People)
		{
			Tags.push_back(P.Things[Book] ? P.ThingTag[Book] : (uint16_t)0);
		}
		Run(A, CA, 0.2 * 3600.0);
		int Kept = 0, Had = 0;
		for (const FPerson& P : A.People)
		{
			Had += Tags[(size_t)P.Id] ? 1 : 0;
			Kept += Tags[(size_t)P.Id] && P.Things[Book] && P.ThingTag[Book] == Tags[(size_t)P.Id] ? 1 : 0;
		}
		CHECK(A.Weekday == 3 && Had > 40 && Kept * 10 >= Had * 9, "over midnight everybody keeps their library book (%d of %d)", Kept, Had);
		// the calendar set a week on, and back: what they hold is what a world begun on that day holds (also whoever the
		// world does not begin with things: one of the story's people with a library book and bread, a guest on a stay)
		int Others = 0;
		for (FPerson& P : A.People)
		{
			if ((!P.bTown || P.StayCycle > 0 || P.Home < 0) && Others < 3)
			{
				A.GiveThing(P, Book, 1);
				A.GiveThing(P, Bread, 1);
				Others++;
			}
		}
		A.Events.clear();
		Begin(A, CA, 9 * Day + 10.0 * 3600.0);
		Run(A, CA, 2.0);
		FWorld D;
		LyudPeople::FManners MD;
		if (!LoadTown(D, MD))
		{
			return 1;
		}
		FClock CD;
		Begin(D, CD, 9 * Day + 10.0 * 3600.0);
		Run(D, CD, 2.0);
		First.clear();
		const int Week = ThingsDiffer(A, D, &First);
		CHECK(Week == 0, "the calendar set a week on: what they hold is what a world begun then holds (%d differ) %s", Week, First.c_str());
		Begin(A, CA, 2 * Day + 10.0 * 3600.0);
		Run(A, CA, 2.0);
		First.clear();
		const int Back = ThingsDiffer(A, B, &First);
		CHECK(Back == 0, "... and set back to the Wednesday: what it held then (%d differ) %s", Back, First.c_str());
	}
	// two worlds run over the same Saturday morning: the same things got and used, the same stops to watch
	{
		FWorld A;
		LyudPeople::FManners MA;
		FWorld D;
		LyudPeople::FManners MD;
		if (!LoadTown(A, MA) || !LoadTown(D, MD))
		{
			return 1;
		}
		FClock CA, CD;
		std::string First;
		Begin(A, CA, 5 * Day + 7.0 * 3600.0);
		Begin(D, CD, 5 * Day + 7.0 * 3600.0);
		const int G0 = A.Gots, U0 = A.Useds, W0 = A.Wants, S0 = A.Watches;
		const int G1 = D.Gots, U1 = D.Useds, W1 = D.Wants, S1 = D.Watches;
		Run(A, CA, 2.5 * 3600.0);
		Run(D, CD, 2.5 * 3600.0);
		const int Morning = ThingsDiffer(A, D, &First);
		CHECK(Morning == 0 && A.Gots - G0 == D.Gots - G1 && A.Useds - U0 == D.Useds - U1 && A.Wants - W0 == D.Wants - W1 && A.Watches - S0 == D.Watches - S1
				&& A.Wants - W0 > 0,
			"two runs of the same Saturday morning come out the same (%d differ; got %d/%d, used %d/%d, wants %d/%d, watches %d/%d) %s", Morning, A.Gots - G0,
			D.Gots - G1, A.Useds - U0, D.Useds - U1, A.Wants - W0, D.Wants - W1, A.Watches - S0, D.Watches - S1, First.c_str());
	}

	// --- no bread to be had anywhere (every shop and the market shut for it): the wants are dropped, nobody feeds the
	// birds without bread, nobody is left on the way; whoever kept a crust still feeds them ---
	{
		for (int Shut = 0; Shut < 2; Shut++)
		{
			FWorld S;
			LyudPeople::FManners MS;
			if (!LoadTown(S, MS))
			{
				return 1;
			}
			std::vector<int> Errands;
			for (int I = 0; I < (int)S.Activities.size(); I++)
			{
				if (S.Activities[(size_t)I].bGet && S.Activities[(size_t)I].GivesThing == Bread)
				{
					Errands.push_back(I);
					S.Activities[(size_t)I].Days = Shut ? 0 : S.Activities[(size_t)I].Days;
				}
			}
			FClock CS;
			Begin(S, CS, 1 * Day + 6.0 * 3600.0);       // Tuesday, before the shops open
			// (bread's wants only: the morning paper's errand, a want of its own, goes on at the kiosk)
			int BreadWants = 0;
			std::vector<int> IntentWas(S.People.size(), -1);
			int FedWithout = 0, AtErrand = 0, LongWay = 0;
			double FedMinutes = 0.0;
			std::vector<double> GoingSince(S.People.size(), -1.0);
			double T = 0.0;
			Run(S, CS, 8.0 * 3600.0, [&]()
			{
				T += 2.0;
				for (const FPerson& P : S.People)
				{
					const bool bDoing = P.State == EState::Doing;
					if (P.IntentAct != IntentWas[(size_t)P.Id])
					{
						IntentWas[(size_t)P.Id] = P.IntentAct;
						BreadWants += P.IntentAct >= 0 && S.Activities[(size_t)P.IntentAct].NeedsThing == Bread ? 1 : 0;
					}
					FedWithout += P.Activity == Feed && bDoing && !P.Things[Bread] ? 1 : 0;
					FedMinutes += P.Activity == Feed && bDoing ? 2.0 / 60.0 : 0.0;
					AtErrand += Shut && std::find(Errands.begin(), Errands.end(), P.Activity) != Errands.end() ? 1 : 0;
					if (P.State == EState::Going && !P.bTrain)
					{
						GoingSince[(size_t)P.Id] = GoingSince[(size_t)P.Id] < 0.0 ? T : GoingSince[(size_t)P.Id];
						LongWay += T - GoingSince[(size_t)P.Id] > 5400.0 ? 1 : 0;
						GoingSince[(size_t)P.Id] = T - GoingSince[(size_t)P.Id] > 5400.0 ? 1e18 : GoingSince[(size_t)P.Id];
					}
					else
					{
						GoingSince[(size_t)P.Id] = -1.0;
					}
				}
			});
			std::printf("bread %s: %d errands for a want, %d person-steps at a bread errand, birds fed %.0f person-minutes (%d steps without bread), %d on the way "
				"over 1.5 h\n", Shut ? "nowhere" : "in the shops", BreadWants, AtErrand, FedMinutes, FedWithout, LongWay);
			if (Shut)
			{
				CHECK(BreadWants == 0 && AtErrand == 0 && FedWithout == 0 && LongWay == 0 && FedMinutes > 30.0,
					"no bread to be had: no errand for it (%d), nobody feeds the birds without (%d), nobody stuck on the way (%d), the crusts kept are fed (%.0f min)",
					BreadWants, FedWithout, LongWay, FedMinutes);
			}
			else
			{
				CHECK(BreadWants > 10 && FedWithout == 0, "the same morning with the shops open: the errands for bread go (%d)", BreadWants);
			}
		}
	}

	// --- the game's side of the crumbs (engine code, read as text here): a resident's pinch is thrown as somebody
	// else's, and the birds' model adds the player's trust only at a pile of the player's own (tools/birdsim checks the
	// model itself: "somebody else's crumbs") ---
	{
		const std::string Src = "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/";
		const std::string Life = ReadFile(Src + "People/PeopleLife.cpp");
		const std::string Birds = ReadFile(Src + "Birds/BirdSim.cpp");
		int Calls = 0, Theirs = 0;
		for (size_t At = Life.find("AddFeedPile("); At != std::string::npos; At = Life.find("AddFeedPile(", At + 1))
		{
			const size_t End = Life.find(';', At);
			const std::string Call = Life.substr(At, End == std::string::npos ? 0 : End - At);
			Calls++;
			Theirs += Call.size() > 6 && Call.compare(Call.size() - 6, 6, " true)") == 0 ? 1 : 0;
		}
		const size_t Peck = Birds.find("if (!P.bOther && Player.bPresent");
		CHECK(Calls >= 1 && Theirs == Calls && Peck != std::string::npos,
			"the residents' crumbs (PeopleLife.cpp) are somebody else's: %d of %d piles; the pecking earns trust only at the player's own pile (BirdSim.cpp: %s)",
			Theirs, Calls, Peck != std::string::npos ? "yes" : "no");
	}

	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}
