// tools/peoplesim/run.sh alive [quick]: whether the townsfolk look alive to somebody who stops and watches
// (docs/audits/people-alive/sim_days.md). The town as the game loads it (homes, the railway, the manners with their likes),
// a Wednesday and a Saturday from 06:00 to 22:00 in steps of a second, watched from the busiest open places (a spot: the
// middle of the outdoor slots of one of the places with the most of them; whoever is drawn within 50 m of it is "in view",
// the manners updated for them every step as the game does for its drawn bodies, the player standing at the first spot).
// Then a shower on a Wednesday afternoon: a drizzle and a downpour.
//   - together: the most people leaving their homes in one minute (the whole town set off for work on the same minute),
//     and the most people in view of one spot starting something new in the same minute (a companion follows, a train lets its people out: not counted)
//   - the same again: the most starts of one out-of-door activity by one person in a day (the shop twenty times), and how
//     many starts are the same thing at the same place straight after the last (up from the bench, down on it again)
//   - standing for nothing: the longest a person in view stands at a talk activity with nobody to talk to; the longest
//     anybody in view stands still at what they do with no manner and nothing looked at (the manners' share)
//   - the rain: of those at something out of doors as it starts, how many leave it or put up an umbrella within five
//     minutes; of those walking in it, how many run (the young and the fidgety in a downpour, few in a drizzle, never the old)
//   - the others: friends' words and nods on the way, what people notice of the player, per hour in view (reported)
// "quick": the Wednesday only, 10:00 to 16:00. Included by peoplesim.cpp.

struct FAliveSpot
{
	int Place = -1;
	V3 At;
};

struct FAliveStats
{
	int HomeExodus = 0;             // the most people out of their homes in one minute
	std::string HomeExodusAt;
	int SpotTogether = 0;           // the most starts in one minute in view of one spot
	float SpotShare = 0.f;          // and the most as a share of those in view (8 or more in view)
	std::string SpotAt;
	int MaxRepeat = 0;              // the most starts of one out-of-door activity by one person
	std::string MaxRepeatWho;
	long Starts = 0, SameAgain = 0; // starts out of the house; of them the same activity at the same place as the last
	std::map<std::string, long> SameAgainBy;
	float LoneTalk = 0.f;           // the longest stand at a talk activity with nobody, s
	std::string LoneTalkWho;
	float Blank = 0.f;              // the longest still stand with no manner and nothing looked at, s
	std::string BlankWho;
	long Meets = 0, Nods = 0, Notices = 0;
	double ViewHours = 0.0;         // person-hours in view
	double Hours = 0.0;
};

static void AliveLoad(FWorld& W, LyudPeople::FManners& Manners)
{
	W.Opt.SettleBatch = 24;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		std::exit(1);
	}
	W.AssignHomes();
	AttachRail(W);
	if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
	{
		Manners.Bind(W);
		Manners.ApplyLikes(W);
	}
}

static std::vector<FAliveSpot> AliveSpots(const FWorld& W, int Count)
{
	// the open places with the most slots, each 80 m or more from the others
	std::vector<std::pair<int, int>> BySlots;
	std::vector<int> N(W.Places.size(), 0);
	std::vector<V3> Sum(W.Places.size());
	for (const FSlot& Sl : W.Slots)
	{
		if (Sl.Place >= 0 && !W.Places[(size_t)Sl.Place].bIndoor && W.Places[(size_t)Sl.Place].Island == 0)
		{
			N[(size_t)Sl.Place]++;
			Sum[(size_t)Sl.Place] = Sum[(size_t)Sl.Place] + Sl.Pos;
		}
	}
	for (int I = 0; I < (int)W.Places.size(); I++)
	{
		if (N[(size_t)I] >= 6)
		{
			BySlots.push_back({ N[(size_t)I], I });
		}
	}
	std::sort(BySlots.rbegin(), BySlots.rend());
	std::vector<FAliveSpot> Out;
	for (const auto& B : BySlots)
	{
		const V3 At = Sum[(size_t)B.second] * (1.f / (float)B.first);
		bool bFar = true;
		for (const FAliveSpot& S : Out)
		{
			bFar = bFar && (S.At - At).Len2D() > 80.f;
		}
		if (bFar)
		{
			Out.push_back({ B.second, At });
		}
		if ((int)Out.size() >= Count)
		{
			break;
		}
	}
	return Out;
}

static const char* AliveDayName(int D)
{
	static const char* Names[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
	return Names[((D % 7) + 7) % 7];
}

static void AliveDay(int Weekday, float From, float Hours, FAliveStats& St)
{
	FWorld W;
	LyudPeople::FManners Manners;
	AliveLoad(W, Manners);
	FClock C = FClock::At(Weekday, From - 0.5f);
	C.Set(W);
	W.TempC = 14.f;
	W.Resettle();
	auto StepBy = [&](float Dt)
	{
		const double Was = W.Time;
		C.Seconds += Dt;
		C.Set(W);
		W.Time = Was;
		W.Step(Dt);
	};
	for (int I = 0; I < 1800; I++)
	{
		StepBy(1.f);
		W.Events.clear();
	}
	const std::vector<FAliveSpot> Spots = AliveSpots(W, 8);
	const size_t NP = W.People.size();
	std::vector<int> WasPlace(NP), LastAct(NP, -1), LastPlace(NP, -1), SpotOf(NP, -1);
	std::vector<std::vector<uint16_t>> Count(NP);
	std::vector<float> LoneFor(NP, 0.f), BlankFor(NP, 0.f);
	std::vector<uint8_t> Shown(NP, 0);
	for (size_t I = 0; I < NP; I++)
	{
		WasPlace[I] = W.People[I].Place;
	}
	LyudPeople::FHeroNow Hero;
	Hero.bThere = !Spots.empty();
	Hero.Pos = Spots.empty() ? V3() : Spots[0].At;
	std::vector<int> InView(Spots.size(), 0), StartsNow(Spots.size(), 0);
	int HomeNow = 0;
	int Minute = -1;
	float Clock = 0.f;
	const int Steps = (int)(Hours * 3600.f);
	for (int K = 0; K < Steps; K++)
	{
		StepBy(1.f);
		Clock += 1.f;
		const int MinNow = (int)(W.Time / 60.0);
		if (MinNow != Minute)
		{
			// the minute that ended
			if (HomeNow > St.HomeExodus)
			{
				St.HomeExodus = HomeNow;
				char B[48];
				std::snprintf(B, sizeof B, "%s %02d:%02d", AliveDayName(W.Weekday), (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f));
				St.HomeExodusAt = B;
			}
			for (size_t S = 0; S < Spots.size(); S++)
			{
				const float Share = InView[S] >= 12 * 60 ? (float)StartsNow[S] / ((float)InView[S] / 60.f) : 0.f;
				if (StartsNow[S] > St.SpotTogether || Share > St.SpotShare)
				{
					char B[96];
					std::snprintf(B, sizeof B, "%s %02d:%02d at %s (%d of %.0f)", AliveDayName(W.Weekday), (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f),
						W.Places[(size_t)Spots[S].Place].Id.c_str(), StartsNow[S], InView[S] / 60.f);
					if (Share > St.SpotShare)
					{
						St.SpotShare = Share;
						St.SpotAt = B;
					}
					St.SpotTogether = std::max(St.SpotTogether, StartsNow[S]);
				}
				InView[S] = 0;
				StartsNow[S] = 0;
			}
			HomeNow = 0;
			Minute = MinNow;
		}
		// who is in view of which spot
		for (size_t I = 0; I < NP; I++)
		{
			const FPerson& P = W.People[I];
			int Near = -1;
			if (SpacingDrawn(W, P) && !P.bIndoors)
			{
				for (size_t S = 0; S < Spots.size() && Near < 0; S++)
				{
					const V3 D = P.Pos - Spots[S].At;
					if (std::fabs(D.X) < 50.f && std::fabs(D.Y) < 50.f && D.Len2D() < 50.f)
					{
						Near = (int)S;
					}
				}
			}
			SpotOf[I] = Near;
			if (Near >= 0)
			{
				InView[(size_t)Near]++;
				St.ViewHours += 1.0 / 3600.0;
			}
		}
		for (const FEvent& E : W.Events)
		{
			if (E.Person < 0 || E.Person >= (int)NP)
			{
				continue;
			}
			const FPerson& P = W.People[(size_t)E.Person];
			if (E.Kind == EEvent::Start)
			{
				if (WasPlace[(size_t)E.Person] == P.Home && P.Home >= 0 && P.Place != P.Home && P.State != EState::Away)
				{
					HomeNow++;
				}
				const bool bFollow = P.WalkWith >= 0 || P.CompanyCall >= 0 || P.Huddle >= 0;
				// (and those just off a train or back from town: a train lets out all its people on one minute, and each goes
				// their own way from the halt)
				const bool bOffTrain = P.PrevActivity >= 0 && W.Activities[(size_t)P.PrevActivity].bAway && W.Time - P.PrevActivityEnd < 120.0;
				if (SpotOf[(size_t)E.Person] >= 0 && !bFollow && !bOffTrain)
				{
					StartsNow[(size_t)SpotOf[(size_t)E.Person]]++;
				}
				const FActivity& A = W.Activities[(size_t)P.Activity];
				if (A.bFree && !A.bGather && !A.bHuddle && P.Place >= 0 && P.Place != P.Home && !A.bAway)
				{
					St.Starts++;
					if (LastAct[(size_t)E.Person] == P.Activity && LastPlace[(size_t)E.Person] == P.Place)
					{
						St.SameAgain++;
						St.SameAgainBy[A.Id]++;
					}
					std::vector<uint16_t>& Cn = Count[(size_t)E.Person];
					if (Cn.size() < W.Activities.size())
					{
						Cn.assign(W.Activities.size(), 0);
					}
					const int Now = ++Cn[(size_t)P.Activity];
					if (Now > St.MaxRepeat)
					{
						St.MaxRepeat = Now;
						St.MaxRepeatWho = P.Key + " " + A.Id + " (" + AliveDayName(W.Weekday) + ")";
					}
				}
				LastAct[(size_t)E.Person] = P.Activity;
				LastPlace[(size_t)E.Person] = P.Place;
			}
			else if (SpotOf[(size_t)E.Person] >= 0 && E.Kind == EEvent::StreetMeet)
			{
				St.Meets++;
			}
			else if (SpotOf[(size_t)E.Person] >= 0 && E.Kind == EEvent::StreetNod)
			{
				St.Nods++;
			}
		}
		for (size_t I = 0; I < NP; I++)
		{
			WasPlace[I] = W.People[I].Place;
		}
		W.Events.clear();
		// the manners for whoever is in view, as the game has them for its drawn bodies
		LyudPeople::FMannerNow MNow;
		MNow.Clock = Clock;
		MNow.Rain = W.Rain;
		MNow.TempC = W.TempC;
		MNow.SunAlt = W.bSunUp ? 30.f : -10.f;
		std::vector<int> Ids;
		for (size_t I = 0; I < NP; I++)
		{
			const bool bNow = SpotOf[I] >= 0;
			if (!bNow && Shown[I])
			{
				Manners.Release((int)I, Clock);
			}
			Shown[I] = bNow ? 1 : 0;
			if (!bNow)
			{
				LoneFor[I] = BlankFor[I] = 0.f;
				continue;
			}
			Ids.push_back((int)I);
			if (Manners.Bound())
			{
				Manners.Update(W, (int)I, MNow);
				Manners.Notice(W, (int)I, MNow, Hero);
				if (Manners.TakeEvent((int)I) != LyudPeople::ENoticeEvent::None)
				{
					St.Notices++;
				}
			}
			const FPerson& P = W.People[I];
			const bool bStill = P.State == EState::Doing && (P.Pose == EPose::Stand || P.Pose == EPose::Look) && P.Partner < 0 && P.Path.empty() && P.Activity >= 0;
			const bool bLone = bStill && W.Activities[(size_t)P.Activity].bTalk && P.Huddle < 0;
			LoneFor[I] = bLone ? LoneFor[I] + 1.f : 0.f;
			if (LoneFor[I] > St.LoneTalk)
			{
				St.LoneTalk = LoneFor[I];
				St.LoneTalkWho = P.Key + " " + W.Activities[(size_t)P.Activity].Id;
			}
			const LyudPeople::FMannerState* MS = Manners.StateOf((int)I);
			const bool bBlank = bStill && (!MS || (MS->Cur == LyudPeople::EManner::None && MS->LookAt == -2));
			BlankFor[I] = bBlank ? BlankFor[I] + 1.f : 0.f;
			if (BlankFor[I] > St.Blank)
			{
				St.Blank = BlankFor[I];
				St.BlankWho = P.Key + " " + W.Activities[(size_t)P.Activity].Id;
			}
		}
		if (Manners.Bound() && !Ids.empty() && (K & 1) == 0)
		{
			Manners.Passing(W, Ids.data(), (int)Ids.size(), MNow);
		}
	}
	St.Hours += Hours;
}

struct FAliveRain
{
	int Out = 0, Reacted = 0;       // at something out of doors as it began; of them left it or under an umbrella in 5 min
	long Walkers = 0, Runners = 0, OldRunners = 0;
};

static void AliveRain(float Rain, FAliveRain& R)
{
	FWorld W;
	LyudPeople::FManners Manners;
	AliveLoad(W, Manners);
	FClock C = FClock::At(2, 14.5f);
	C.Set(W);
	W.TempC = 14.f;
	W.Resettle();
	float Clock = 0.f;
	auto StepBy = [&](float Dt)
	{
		const double Was = W.Time;
		C.Seconds += Dt;
		C.Set(W);
		W.Time = Was;
		W.Step(Dt);
		W.Events.clear();
		Clock += Dt;
	};
	for (int I = 0; I < 1800; I++)
	{
		StepBy(1.f);
	}
	std::vector<int> Was(W.People.size(), -1);
	for (const FPerson& P : W.People)
	{
		if (P.State == EState::Doing && P.Activity >= 0 && !P.bIndoors && P.Place >= 0 && !W.Roofed(P.Place) && SpacingDrawn(W, P))
		{
			const FActivity& A = W.Activities[(size_t)P.Activity];
			if (A.bFree && !A.bRainOk && !A.bGather)
			{
				Was[(size_t)P.Id] = P.Activity;
				R.Out++;
			}
		}
	}
	W.bRain = true;
	W.Rain = Rain;
	std::vector<uint8_t> Done(W.People.size(), 0);
	LyudPeople::FMannerNow MNow;
	for (int I = 0; I < 15 * 60; I++)
	{
		StepBy(1.f);
		MNow.Clock = Clock;
		MNow.Rain = Rain;
		MNow.TempC = W.TempC;
		for (const FPerson& P : W.People)
		{
			if (Was[(size_t)P.Id] >= 0 && !Done[(size_t)P.Id] && I < 300)
			{
				bool bUmbrella = false;
				if (Manners.Bound())
				{
					Manners.Update(W, P.Id, MNow);
					const LyudPeople::FMannerState* MS = Manners.StateOf(P.Id);
					bUmbrella = MS && MS->Cur == LyudPeople::EManner::Umbrella;
				}
				if (P.Activity != Was[(size_t)P.Id] || P.State != EState::Doing || bUmbrella)
				{
					Done[(size_t)P.Id] = 1;
					R.Reacted++;
				}
			}
			// walkers in it (from the second minute: whoever set off in it), a look every ten seconds
			if (I >= 60 && I % 10 == 0 && P.State == EState::Going && !P.bIndoors && P.Pose == EPose::Walk && P.Bike < 0 && !P.bHurry
				&& P.Speed > 0.2f && SpacingDrawn(W, P))
			{
				R.Walkers++;
				if (P.Speed > 2.0f)
				{
					R.Runners++;
					R.OldRunners += P.Age >= 65 ? 1 : 0;
				}
			}
		}
	}
}

static int Alive(int Argc, char** Argv)
{
	const bool bQuick = Argc > 0 && std::string(Argv[0]) == "quick";
	FAliveStats St;
	if (bQuick)
	{
		AliveDay(2, 10.f, 6.f, St);
	}
	else
	{
		AliveDay(2, 6.f, 16.f, St);
		AliveDay(5, 6.f, 16.f, St);
	}
	const double PerViewH = St.ViewHours > 0.0 ? 1.0 / St.ViewHours : 0.0;
	std::printf("alive: %.0f h of the town, %.0f person-hours in view of the spots\n", St.Hours, St.ViewHours);
	std::printf("  together: %d out of their homes in one minute (%s); %d starting at once in view of a spot, at most %.0f%% of those in view (%s)\n",
		St.HomeExodus, St.HomeExodusAt.c_str(), St.SpotTogether, St.SpotShare * 100.f, St.SpotAt.c_str());
	std::printf("  the same again: %d starts of one thing by one person in a day (%s); %ld of %ld starts out of the house (%.1f%%) the same thing at the same place straight after the last\n",
		St.MaxRepeat, St.MaxRepeatWho.c_str(), St.SameAgain, St.Starts, St.Starts ? 100.0 * St.SameAgain / St.Starts : 0.0);
	{
		std::vector<std::pair<long, std::string>> By;
		for (const auto& KV : St.SameAgainBy)
		{
			By.push_back({ KV.second, KV.first });
		}
		std::sort(By.rbegin(), By.rend());
		std::string Line;
		for (size_t I = 0; I < By.size() && I < 6; I++)
		{
			Line += (I ? ", " : "") + By[I].second + " " + std::to_string(By[I].first);
		}
		std::printf("    the same again most: %s\n", Line.c_str());
	}
	std::printf("  standing for nothing: %.1f min alone at a talk activity (%s); %.1f min still with no manner and nothing looked at (%s)\n",
		St.LoneTalk / 60.f, St.LoneTalkWho.c_str(), St.Blank / 60.f, St.BlankWho.c_str());
	std::printf("  the others, an hour in view: %.2f words on the way, %.2f nods, %.2f things noticed of the player\n",
		St.Meets * PerViewH, St.Nods * PerViewH, St.Notices * PerViewH);
	FAliveRain Drizzle, Pour;
	if (!bQuick)
	{
		AliveRain(0.3f, Drizzle);
	}
	AliveRain(0.85f, Pour);
	auto Share = [](long A, long B) { return B > 0 ? (float)A / (float)B : 0.f; };
	if (!bQuick)
	{
		std::printf("  a drizzle: %d of %d out of doors left what they did or put up an umbrella in 5 min; %.0f%% of %ld walkers ran (%ld of them 65 or older)\n",
			Drizzle.Reacted, Drizzle.Out, Share(Drizzle.Runners, Drizzle.Walkers) * 100.f, Drizzle.Walkers, Drizzle.OldRunners);
	}
	std::printf("  a downpour: %d of %d out of doors left what they did or put up an umbrella in 5 min; %.0f%% of %ld walkers ran (%ld of them 65 or older)\n",
		Pour.Reacted, Pour.Out, Share(Pour.Runners, Pour.Walkers) * 100.f, Pour.Walkers, Pour.OldRunners);
	CHECK(St.HomeExodus <= 45, "nobody's town sets off on one minute: %d out of their homes in one minute (<= 45)", St.HomeExodus);
	CHECK(St.SpotShare <= 0.5f, "in view of a spot (12 or more in view), no more than half start something in the same minute (%.0f%%)", St.SpotShare * 100.f);
	CHECK(St.MaxRepeat <= 15, "nobody does one thing out of the house more than 15 times a day (%d: %s)", St.MaxRepeat, St.MaxRepeatWho.c_str());
	CHECK(St.Starts > 0 && St.SameAgain * 100 <= St.Starts * 2, "the same thing at the same place straight after the last: 2%% of starts at most (%.1f%%)",
		St.Starts ? 100.0 * St.SameAgain / St.Starts : 0.0);
	CHECK(St.LoneTalk <= 15.f * 60.f, "nobody stands alone at a talk activity for more than 15 min (%.1f)", St.LoneTalk / 60.f);
	CHECK(St.Meets + St.Nods > 0, "people who know each other greet on the way in view (%ld words, %ld nods)", St.Meets, St.Nods);
	CHECK(Pour.Out == 0 || Share(Pour.Reacted, Pour.Out) >= 0.6f, "a downpour: 60%% or more of those out of doors react in 5 min (%d of %d)", Pour.Reacted, Pour.Out);
	CHECK(Pour.OldRunners == 0, "the old don't run in the rain (%ld looks)", Pour.OldRunners);
	CHECK(Pour.Walkers == 0 || Share(Pour.Runners, Pour.Walkers) >= 0.15f, "a downpour: some of the walkers run (15%%+: %.0f%%)", Share(Pour.Runners, Pour.Walkers) * 100.f);
	if (!bQuick)
	{
		CHECK(Drizzle.Walkers == 0 || Share(Drizzle.Runners, Drizzle.Walkers) <= 0.6f, "a drizzle: most walkers don't run (%.0f%% ran)", Share(Drizzle.Runners, Drizzle.Walkers) * 100.f);
	}
	return Failures ? 1 : 0;
}
