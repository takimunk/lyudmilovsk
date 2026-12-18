// A holiday's crowd on the real town (docs/festivals.md "How it works in the game", People), the gatherings set as
// ULyudFestivalSubsystem sets them for its running phases. Included by peoplesim.cpp: run.sh festcrowd.
//
// Checked on two holidays' main hours, each reached two ways, with the townsfolk placed as the game places them after a
// load or a jump (Opt.SettleBatch 24 a step) and the festival's phases sent the step after the people's Resettle (the
// festival updates at once when the calendar jumped: ULyudFestivalSubsystem::Tick):
//   the Big Sun's zenith (sun_day, Saturday 12-14.5 on the square, watch, pull 1.8): played from 9:00 through the fair, and
//     jumped to 12:00; the square has a crowd within seven game minutes of the jump and is full within the half hour;
//   City Day's concert (city_day, Saturday 17.5-21.6 in the square's audience, watch, pull 1.3): the same at 17:30.
// Before the festival updated at once the townsfolk were all placed before the zenith's gathering came, and the square had
// about twenty people seven minutes after a jump to noon and some thirty after fifteen.

static int FestCrowd()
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
	W.Opt.SettleBatch = 24;     // as the game (PeopleLife.cpp NewSimWorld)
	const int GW = W.FindActivity("gather_watch");
	const int Audience = W.FindPlace("S-SQUARE-AUDIENCE");
	CHECK(GW >= 0, "gather_watch is an activity");
	if (GW < 0)
	{
		return 1;
	}
	std::printf("a holiday's crowd (docs/festivals.md):\n");
	struct FPhaseIn
	{
		const char* Id;
		const char* Where;
		float From, To, Pull;
		EGatherMode Mode;
	};
	FClock C;
	auto Send = [&](const std::vector<FPhaseIn>& Phases, float H)
	{
		for (const FPhaseIn& Ph : Phases)
		{
			if (H >= Ph.From && H < Ph.To)
			{
				if (std::none_of(W.Gatherings.begin(), W.Gatherings.end(), [&](const FWorld::FGathering& G) { return G.Id == Ph.Id; }))
				{
					W.SetGathering(Ph.Id, Ph.Where, Ph.From, Ph.To, Ph.Pull, Ph.Mode, false, V3());
				}
			}
			else
			{
				W.ClearGathering(Ph.Id);
			}
		}
	};
	// people watching the gathering at its places (doing it there) after 7, 15 and 30 game minutes from its start
	auto Run = [&](const char* Name, const std::vector<FPhaseIn>& Phases, const char* Main, float Start, float MainFrom, int (&Seen)[3])
	{
		W.Gatherings.clear();
		W.bDayOff = true;
		C = FClock::At(5, Start);
		C.Set(W);
		W.Resettle();
		std::set<int> Places;
		const int Marks[3] = { 7, 15, 30 };
		for (int I = 0; I < (int)((MainFrom - Start) * 3600.f) + 30 * 60 + 1; I++)
		{
			const float H = Start + I / 3600.f;
			if (I % 2 == 1)
			{
				Send(Phases, H);     // the step after the Resettle, then every two seconds
			}
			if (Places.empty())
			{
				for (const FWorld::FGathering& G : W.Gatherings)
				{
					if (G.Id == Main) Places.insert(G.Places.begin(), G.Places.end());
				}
			}
			C.Seconds += 1.0;
			C.Set(W);
			W.Step(1.f);
			W.Events.clear();
			for (int K = 0; K < 3; K++)
			{
				if (I == (int)std::lround((MainFrom - Start) * 3600.f) + Marks[K] * 60)
				{
					Seen[K] = 0;
					for (const FPerson& P : W.People)
					{
						Seen[K] += P.Activity == GW && P.State == EState::Doing && Places.count(P.Place) ? 1 : 0;
					}
				}
			}
		}
		std::printf("  %-44s +7 min %4d, +15 %4d, +30 %4d watching\n", Name, Seen[0], Seen[1], Seen[2]);
	};
	const std::vector<FPhaseIn> SunDay = { { "sun_day.fair", "fair", 9.5f, 12.f, 0.9f, EGatherMode::Fair },
		{ "sun_day.zenith", "square", 12.f, 14.5f, 1.8f, EGatherMode::Watch } };
	int Played[3] = {}, Jumped[3] = {};
	Run("the Big Sun's zenith, played from 9:00", SunDay, "sun_day.zenith", 9.f, 12.f, Played);
	Run("the Big Sun's zenith, a jump to 12:00", SunDay, "sun_day.zenith", 12.f, 12.f, Jumped);
	CHECK(Played[0] >= 100 && Played[2] >= 300, "the zenith played through: the square fills (%d at 12:07, %d at 12:30)", Played[0], Played[2]);
	CHECK(Jumped[0] >= 100 && Jumped[2] >= 300, "a jump to the Big Sun's noon: a crowd on the square at once (%d at 12:07, %d at 12:30)", Jumped[0], Jumped[2]);
	const char* Concert = Audience >= 0 ? "S-SQUARE-AUDIENCE" : "square";
	const std::vector<FPhaseIn> CityDay = { { "city_day.fair", "fair", 10.f, 16.f, 1.f, EGatherMode::Fair },
		{ "city_day.parade", "promenade", 16.f, 17.5f, 1.3f, EGatherMode::Mingle },
		{ "city_day.concert", Concert, 17.5f, 21.6f, 1.3f, EGatherMode::Watch } };
	int CPlayed[3] = {}, CJumped[3] = {};
	Run("City Day's concert, played from 15:30", CityDay, "city_day.concert", 15.5f, 17.5f, CPlayed);
	Run("City Day's concert, a jump to 17:30", CityDay, "city_day.concert", 17.5f, 17.5f, CJumped);
	CHECK(CPlayed[2] >= 150, "City Day's concert played through: an audience (%d at 18:00)", CPlayed[2]);
	CHECK(CJumped[0] >= 60 && CJumped[2] >= 150, "a jump to City Day's concert: an audience at once (%d at 17:37, %d at 18:00)", CJumped[0], CJumped[2]);
	return Failures == Fails0 ? 0 : 1;
}
