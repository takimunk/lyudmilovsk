// tools/peoplesim/run.sh watch [weekday|date [from hours]] (a date, 2027-01-15: that day's weather and conditions, as the soak): what somebody who stands about where the player is most sees the townsfolk
// do (docs/audits/people-alive/varied.md). The town as the game loads it (alive_people.h's AliveLoad), one day (Wednesday 07:00
// for 15 h unless the arguments say: weekday 0 Monday), the manners updated for whoever is in view as the game does for its
// drawn bodies. Four views: Sun Square (S-SQUARE, its audience), the promenade, the streets (the shop fronts, the kiosks and
// stalls, the kerbs), the stations and halts. Within 30 m of one of a view's places is in it. Every 10 s, of those in view:
//   - what they do: the activities of those at something, the share of the commonest, and how many different ones
//   - standing for nothing: at something, still, no manner, nothing looked at, nobody with them (the share, by activity;
//     a kite flown is not: the kites' own system draws it in the hands; nor the sun watched within an hour of its setting or rising)
//   - all at one thing: the most of those at something in one view at one activity in one sample (10 or more at something)
//   - the same again: starts of one activity in one view by one person in the day (3 or more)
//   - the manners seen (the share of each)
// Reported only, no checks (the alive suite has the bars). Included by peoplesim.cpp.

struct FWatchView
{
	const char* Name;
	std::vector<V3> At;             // the places' middles
	double Samples = 0.0, Doing = 0.0, Going = 0.0, Blank = 0.0;
	std::map<std::string, double> Acts, BlankBy, Manner;
	std::map<std::pair<int, int>, int> Starts;      // (person, activity) -> starts in view
	int MostOne = 0, MostOf = 0;
	std::string MostOneAt;
	double Crowded = 0.0, CrowdedOne = 0.0;         // samples with 10+ at something; of those the commonest's share summed
};

static int WatchViewOf(const std::vector<FWatchView>& Views, const V3& P)
{
	for (size_t V = 0; V < Views.size(); V++)
	{
		for (const V3& A : Views[V].At)
		{
			if (std::fabs(P.X - A.X) < 30.f && std::fabs(P.Y - A.Y) < 30.f && (P - A).Len2D() < 30.f)
			{
				return (int)V;
			}
		}
	}
	return -1;
}

static int Watch(int Argc, char** Argv)
{
	// a date (2027-01-15) instead of a weekday: that day's weather, the street's, the winter's and the festivals' conditions
	// as run.sh soak plays them (SoakPeople::FSoak), the first snow fired in the winter
	const bool bDate = Argc > 0 && std::strchr(Argv[0], '-') != nullptr;
	const int Weekday = Argc > 0 && !bDate ? std::atoi(Argv[0]) : 2;
	const float From = Argc > 1 ? (float)std::atof(Argv[1]) : 7.f;
	const float Hours = Argc > 2 ? (float)std::atof(Argv[2]) : 15.f;
	std::unique_ptr<SoakPeople::FSoak> Soak;
	std::unique_ptr<FWorld> OwnW;
	std::unique_ptr<LyudPeople::FManners> OwnM;
	FClock C = FClock::At(Weekday, From - 0.5f);
	if (bDate)
	{
		Soak = std::make_unique<SoakPeople::FSoak>();
		if (!Soak->Load())
		{
			return 1;
		}
		SoakPeople::FSoakSpan Sp{ 2027, 1, 15, From - 0.5f, Hours };
		std::sscanf(Argv[0], "%d-%d-%d", &Sp.Y, &Sp.M, &Sp.D);
		Soak->Wx.Season = SoakPeople::Season(Sp.M);
		if (Soak->Wx.Season == 0)
		{
			LyudFest::FDate D;
			D.Y = Sp.Y;
			D.M = Sp.M;
			D.D = Sp.D;
			Soak->Cal.Fire("first_snow", D);
		}
		Soak->Jump(Sp);
	}
	else
	{
		OwnW = std::make_unique<FWorld>();
		OwnM = std::make_unique<LyudPeople::FManners>();
		AliveLoad(*OwnW, *OwnM);
		C.Set(*OwnW);
		OwnW->TempC = 16.f;
		OwnW->Resettle();
	}
	FWorld& W = bDate ? Soak->W : *OwnW;
	LyudPeople::FManners& Manners = bDate ? Soak->Manners : *OwnM;
	int Ticks = 0;
	auto StepBy = [&](float Dt)
	{
		if (bDate)
		{
			if (Ticks++ % 2 == 0)
			{
				Soak->SetWorld();
			}
			const double Was = W.Time;
			Soak->Seconds += Dt;
			Soak->SetClock();
			W.Time = Was;
			W.Step(Dt);
			return;
		}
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
	std::vector<FWatchView> Views = { { "Sun Square", {} }, { "promenade", {} }, { "streets", {} }, { "stations", {} } };
	std::vector<V3> Sum(W.Places.size());
	std::vector<int> N(W.Places.size(), 0);
	for (const FSlot& Sl : W.Slots)
	{
		if (Sl.Place >= 0)
		{
			Sum[(size_t)Sl.Place] = Sum[(size_t)Sl.Place] + Sl.Pos;
			N[(size_t)Sl.Place]++;
		}
	}
	for (size_t I = 0; I < W.Places.size(); I++)
	{
		const FPlace& Pl = W.Places[I];
		if (!N[I] || Pl.bIndoor || Pl.Island != 0)
		{
			continue;
		}
		const V3 At = Sum[I] * (1.f / (float)N[I]);
		const std::string& Id = Pl.Id;
		const std::string& K = Pl.Kind;
		const auto Has = [](const std::string& S, const char* T) { return S.find(T) != std::string::npos; };
		int V = -1;
		if (Id == "S-SQUARE" || Id == "S-SQUARE-AUDIENCE")
		{
			V = 0;
		}
		else if (K == "promenade")
		{
			V = 1;
		}
		else if (K == "shop_front" || K == "kiosk" || K == "kvass_stall" || K == "icecream_stall" || Has(Id, "KERB"))
		{
			V = 2;
		}
		else if (Has(K, "station") || Has(K, "halt") || Has(K, "platform") || Has(Id, "STATION") || Has(Id, "HALT"))
		{
			V = 3;
		}
		if (V >= 0)
		{
			Views[(size_t)V].At.push_back(At);
		}
	}
	const size_t NP = W.People.size();
	std::vector<int> ViewOf(NP, -1);
	std::vector<uint8_t> Shown(NP, 0);
	LyudPeople::FHeroNow Hero;
	Hero.bThere = !Views[0].At.empty();
	Hero.Pos = Hero.bThere ? Views[0].At[0] : V3();
	float Clock = 0.f;
	const int Steps = (int)(Hours * 3600.f);
	for (int K = 0; K < Steps; K++)
	{
		StepBy(1.f);
		Clock += 1.f;
		for (size_t I = 0; I < NP; I++)
		{
			const FPerson& P = W.People[I];
			ViewOf[I] = P.State == EState::Away || P.bIndoors || P.Island != 0 ? -1 : WatchViewOf(Views, P.Pos);
		}
		for (const FEvent& E : W.Events)
		{
			if (E.Kind == EEvent::Start && E.Person >= 0 && E.Person < (int)NP && ViewOf[(size_t)E.Person] >= 0 && W.People[(size_t)E.Person].Activity >= 0)
			{
				Views[(size_t)ViewOf[(size_t)E.Person]].Starts[{ E.Person, W.People[(size_t)E.Person].Activity }]++;
			}
		}
		W.Events.clear();
		LyudPeople::FMannerNow MNow;
		MNow.Clock = Clock;
		MNow.Rain = W.Rain;
		MNow.TempC = W.TempC;
		MNow.SunAlt = W.bSunUp ? 30.f : -10.f;
		std::vector<int> Ids;
		for (size_t I = 0; I < NP; I++)
		{
			const bool bNow = ViewOf[I] >= 0;
			if (!bNow && Shown[I])
			{
				Manners.Release((int)I, Clock);
			}
			Shown[I] = bNow ? 1 : 0;
			if (bNow)
			{
				Ids.push_back((int)I);
				if (Manners.Bound())
				{
					Manners.Update(W, (int)I, MNow);
					Manners.Notice(W, (int)I, MNow, Hero);
					Manners.TakeEvent((int)I);
				}
			}
		}
		if (Manners.Bound() && !Ids.empty() && (K & 1) == 0)
		{
			Manners.Passing(W, Ids.data(), (int)Ids.size(), MNow);
		}
		if (K % 10 != 0)
		{
			continue;
		}
		std::vector<std::map<int, int>> Now(Views.size());
		std::vector<int> DoingNow(Views.size(), 0);
		for (const int I : Ids)
		{
			const FPerson& P = W.People[(size_t)I];
			FWatchView& V = Views[(size_t)ViewOf[(size_t)I]];
			V.Samples++;
			if (P.State != EState::Doing || P.Activity < 0)
			{
				V.Going++;
				continue;
			}
			V.Doing++;
			DoingNow[(size_t)ViewOf[(size_t)I]]++;
			Now[(size_t)ViewOf[(size_t)I]][P.Activity]++;
			const std::string& A = W.Activities[(size_t)P.Activity].Id;
			V.Acts[A]++;
			const LyudPeople::FMannerState* MS = Manners.StateOf(I);
			V.Manner[MS ? LyudPeople::MannerName(MS->Cur) : "-"]++;
			// (a kite flown is drawn in the hands by the kites' own system, ULyudKiteFlying: never standing for nothing)
			const bool bStill = (P.Pose == EPose::Stand || P.Pose == EPose::Look || IsSeated(P.Pose)) && P.Partner < 0 && P.Huddle < 0 && P.Path.empty()
				&& A.compare(0, 8, "fly_kite") != 0
				// (and whoever came out for the sun going down or coming up looks at it while it is low)
				&& !((A == "sun_watch" || A == "watch_sunrise" || A == "prom_sunset_bench") && (std::fabs(W.Hour - W.Sunset) < 1.f || std::fabs(W.Hour - W.Sunrise) < 1.f));
			if (bStill && (!MS || (MS->Cur == LyudPeople::EManner::None && MS->LookAt == -2)))
			{
				V.Blank++;
				V.BlankBy[A]++;
			}
		}
		for (size_t V = 0; V < Views.size(); V++)
		{
			if (DoingNow[V] < 10)
			{
				continue;
			}
			int Best = 0, BestA = -1;
			for (const auto& KV : Now[V])
			{
				if (KV.second > Best)
				{
					Best = KV.second;
					BestA = KV.first;
				}
			}
			Views[V].Crowded++;
			Views[V].CrowdedOne += (double)Best / DoingNow[V];
			if (Best * Views[V].MostOf > Views[V].MostOne * DoingNow[V] || Views[V].MostOf == 0)
			{
				Views[V].MostOne = Best;
				Views[V].MostOf = DoingNow[V];
				char B[96];
				std::snprintf(B, sizeof B, "%02d:%02d %s", (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f), W.Activities[(size_t)BestA].Id.c_str());
				Views[V].MostOneAt = B;
			}
		}
	}
	const auto Top = [](const std::map<std::string, double>& M, double Of, int Count)
	{
		std::vector<std::pair<double, std::string>> V;
		for (const auto& KV : M)
		{
			V.push_back({ KV.second, KV.first });
		}
		std::sort(V.rbegin(), V.rend());
		std::string S;
		for (int I = 0; I < (int)V.size() && I < Count; I++)
		{
			char B[96];
			std::snprintf(B, sizeof B, "%s%s %.0f%%", I ? ", " : "", V[(size_t)I].second.c_str(), 100.0 * V[(size_t)I].first / std::max(1.0, Of));
			S += B;
		}
		return S;
	};
	static const char* Days[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
	if (bDate)
	{
		std::printf("watch %s (%s) %05.2f for %.0f h, %.0f C at the end%s\n", Argv[0], Days[W.Weekday % 7], From, Hours, W.TempC, W.bRain ? ", rain" : "");
	}
	else
	{
		std::printf("watch %s %05.2f for %.0f h\n", Days[Weekday % 7], From, Hours);
	}
	std::printf("  looks at what goes on in front (people-watching): %d\n", Manners.Watched);
	for (const FWatchView& V : Views)
	{
		std::vector<std::pair<int, std::string>> Rep;
		for (const auto& KV : V.Starts)
		{
			if (KV.second >= 3)
			{
				Rep.push_back({ KV.second, W.People[(size_t)KV.first.first].Key + " " + W.Activities[(size_t)KV.first.second].Id });
			}
		}
		std::sort(Rep.rbegin(), Rep.rend());
		std::printf("  %s (%zu places): %.1f person-hours in view, %.0f%% at something, %zu activities\n", V.Name, V.At.size(), V.Samples * 10.0 / 3600.0,
			100.0 * V.Doing / std::max(1.0, V.Samples), V.Acts.size());
		std::printf("    doing: %s\n", Top(V.Acts, V.Doing, 10).c_str());
		std::printf("    standing for nothing: %.0f%% of those at something; by %s\n", 100.0 * V.Blank / std::max(1.0, V.Doing), Top(V.BlankBy, V.Blank, 6).c_str());
		std::printf("    all at one thing: on average %.0f%% at the commonest (%.0f samples of 10+); most %d of %d (%s)\n",
			100.0 * V.CrowdedOne / std::max(1.0, V.Crowded), V.Crowded, V.MostOne, V.MostOf, V.MostOneAt.c_str());
		std::printf("    manners: %s\n", Top(V.Manner, V.Doing, 12).c_str());
		std::printf("    the same again (3+ starts): %zu", Rep.size());
		for (size_t I = 0; I < Rep.size() && I < 6; I++)
		{
			std::printf("%s%s x%d", I ? ", " : ": ", Rep[I].second.c_str(), Rep[I].first);
		}
		std::printf("\n");
	}
	return 0;
}
