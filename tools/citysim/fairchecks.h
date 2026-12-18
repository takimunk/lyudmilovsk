// The weekend fair's city things on the real data (docs/weekend_fair.md, tools/city/content/x_wfair.json): what the hero gets at
// each of them on a Saturday with the crew there and without, on a Wednesday, with no ticket and no money; candy apples at the
// apple tent, the collection's pieces where they are given; and a line for every quarter of an hour of the week in every
// weather at every one of them. Included by citytest.cpp (its CHECK, ReadFile, At). run.sh fair: these only.

namespace FairCheck
{
	// the weather words the game sends (FWhen::Weather): dry and warm, rain, snow and cold, fog, and none known
	const uint8_t Skies[] = { WeatherClear | WeatherDry | WeatherWarm, WeatherRain | WeatherWet, WeatherSnow | WeatherCold, WeatherFog | WeatherWet | WeatherCold, 0 };
}

static void FairChecks(const std::string& Path)
{
	using namespace FairCheck;
	std::string Text, Error;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the weekend fair's things (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	std::vector<int> Fair;
	for (int I = 0; I < (int)M.Things.size(); ++I)
	{
		const std::string& Id = M.Things[(size_t)I].Id;
		if (Id.rfind("P-WFAIR-", 0) == 0 || Id.rfind("P-RIDE-", 0) == 0)
		{
			Fair.push_back(I);
		}
	}
	CHECK(Fair.size() == 20, "twenty things of the fair, the photo board among them (%zu)", Fair.size());
	int Tickets = 1;
	FAsk Ask;
	Ask.Money = 100;
	Ask.ItemCount = [&](const std::string& Item) { return Item == "fair_ticket" ? Tickets : 0; };
	bool bCrew = true;
	Ask.StaffOnShift = [&](const std::string&, const std::string&) { return bCrew; };
	auto Act = [&](int Thing) -> const FAct& { return M.Acts[(size_t)M.Things[(size_t)Thing].Act]; };

	// Saturday noon, the crew at their places: everything works
	{
		int Bad = 0, Shops = 0, Rides = 0, Games = 0;
		std::string First;
		for (const int T : Fair)
		{
			const FOutcome O = M.Run(T, At(5, 12.f, 200), Ask);
			const FAct& A = Act(T);
			const std::string Shop = M.Things[(size_t)T].Prop("shop");
			bool bOk = O.Verdict == EVerdict::Ok && !O.bClosed;
			bOk = bOk && (Shop.empty() || O.Shop == Shop);
			bOk = bOk && (A.Open != "ride" || O.Open == "ride");
			bOk = bOk && (A.Game < 0 || O.Game >= 0);
			Shops += !Shop.empty() && O.Shop == Shop ? 1 : 0;
			Rides += O.Open == "ride" ? 1 : 0;
			Games += O.Game >= 0 ? 1 : 0;
			if (!bOk)
			{
				Bad++;
				First = First.empty() ? M.Things[(size_t)T].Id + " (" + VerdictName(O.Verdict) + ")" : First;
			}
		}
		CHECK(Bad == 0 && Shops == 6 && Rides == 3 && Games == 3,
			"Saturday noon with the crew: every thing works (%d shops open, %d rides' gates, %d games; %d not%s%s)", Shops, Rides, Games, Bad, First.empty() ? "" : ", first ", First.c_str());
	}
	// no crew: the tents, the games, the organ and the rides with a keeper say nobody is there
	{
		bCrew = false;
		int Want = 0, Got = 0;
		for (const int T : Fair)
		{
			if (!Act(T).NeedsStaff.empty())
			{
				Want++;
				Got += M.Check(T, At(5, 12.f, 201), Ask) == EVerdict::NoStaff ? 1 : 0;
			}
		}
		bCrew = true;
		CHECK(Want >= 11 && Got == Want, "Saturday without the crew: nobody at the %d things that need one (%d say so)", Want, Got);
	}
	// a Wednesday: shut, but the poster, the look-out and the old fair's wheel (its own hours: the ride says)
	{
		int Shut = 0, Open = 0, Weekday = 0;
		for (const int T : Fair)
		{
			const FThing& Th = M.Things[(size_t)T];
			const EVerdict V = M.Check(T, At(2, 12.f, 202), Ask);
			const bool bAllWeek = Th.Days == 0x7F;
			Weekday += bAllWeek ? 1 : 0;
			Shut += !bAllWeek && V == EVerdict::Closed ? 1 : 0;
			Open += bAllWeek && V == EVerdict::Ok ? 1 : 0;
		}
		CHECK(Weekday == 3 && Shut == (int)Fair.size() - 3 && Open == 3, "a Wednesday: %d of the fair's things shut, the poster, the look-out and the wheel's gate answer (%d)", Shut, Open);
	}
	// the rides' tickets, the games' coins
	{
		const int Chain = M.FindThing("P-WFAIR-CHAIN/chain_gate"), Boats = M.FindThing("P-WFAIR-BOATS/boats_gate"), Cans = M.FindThing("P-WFAIR-CANS/cans_shelf");
		Tickets = 0;
		const bool bNoTicket = Chain >= 0 && Boats >= 0 && M.Check(Chain, At(6, 15.f, 203), Ask) == EVerdict::NeedsItem && M.Check(Boats, At(6, 15.f, 203), Ask) == EVerdict::NeedsItem;
		Tickets = 1;
		const bool bTicket = Chain >= 0 && M.Check(Chain, At(6, 15.f, 203), Ask) == EVerdict::Ok;
		CHECK(bNoTicket && bTicket, "the chain swing and the boats want a ticket (none: no go; one: the gate opens)");
		FAsk Poor = Ask;
		Poor.Money = 1;
		CHECK(Cans >= 0 && M.Check(Cans, At(6, 15.f, 203), Poor) == EVerdict::NoMoney && M.Check(Cans, At(6, 15.f, 203), Ask) == EVerdict::Ok,
			"tin can alley wants its %d roubles", Cans >= 0 ? Act(Cans).Price : -1);
	}
	// the goods: candy apples at the apple tent, the ticket at the cash booth
	{
		const std::vector<FGood>* Apples = M.FindShop("wfair_apple");
		const std::vector<FGood>* Cash = M.FindShop("wfair_tickets");
		bool bApple = false, bTicket = false;
		for (const FGood& G : Apples ? *Apples : std::vector<FGood>())
		{
			bApple |= G.Item == "candy_apple" && G.Price > 0 && G.Count > 0;
		}
		for (const FGood& G : Cash ? *Cash : std::vector<FGood>())
		{
			bTicket |= G.Item == "fair_ticket" && G.Price > 0 && G.Count > 0;
		}
		CHECK(bApple && bTicket, "candy apples are sold at the apple tent, tickets at the cash booth");
	}
	// the collection: a stamp where each piece is given
	{
		FModel S;
		S.Load(Text, Error);
		std::set<std::string> Got;
		const char* Where[] = { "P-WFAIR-APPLE/apple_counter", "P-WFAIR-COTTON/cotton_counter", "P-WFAIR-TEA/tea_counter", "P-WFAIR-SWEETS/sweets_counter",
			"P-WFAIR-BALLOON/balloon_counter", "P-WFAIR-ORGAN/organ_box" };
		for (const char* Id : Where)
		{
			const int T = S.FindThing(Id);
			if (T >= 0)
			{
				for (const std::string& St : S.Run(T, At(5, 13.f, 210), Ask).NewStamps) Got.insert(St);
			}
		}
		// the lights: the look-out on a fine Saturday evening
		const int Look = S.FindThing("P-WFAIR-LOOK/wfair_view");
		FWhen Eve = At(5, 20.5f, 210);
		Eve.Weather = WeatherClear | WeatherDry;
		for (int K = 0; Look >= 0 && K < 4 && !Got.count("wfair/lights"); ++K)
		{
			for (const std::string& St : S.Run(Look, Eve, Ask).NewStamps) Got.insert(St);
		}
		const bool bAll = Got.count("wfair/apple") && Got.count("wfair/cotton") && Got.count("wfair/tea") && Got.count("wfair/sweets") && Got.count("wfair/balloon")
			&& Got.count("wfair/organ") && Got.count("wfair/lights");
		CHECK(bAll, "the tents, the organ and the lights seen from the look-out give their pieces of wfair (%zu stamps)", Got.size());
	}
	// a line at every quarter of an hour of the week in every weather, wherever the thing answers
	{
		int Gaps = 0, Looked = 0;
		std::string First;
		for (const int T : Fair)
		{
			for (int Day = 0; Day < 7; ++Day)
			{
				for (int Q = 0; Q < 96; ++Q)
				{
					for (const uint8_t Sky : Skies)
					{
						FWhen W = At(Day, Q * 0.25f + 0.01f, 300 + Day);
						W.Weather = Sky;
						const int Index = M.ActIndexNow(T, W, false);
						if (Index < 0 || M.Check(T, W, Ask) == EVerdict::Closed)
						{
							continue;
						}
						const FAct& A = M.Acts[(size_t)Index];
						bool bFlags = false;
						for (const FLine& L : A.Lines) bFlags = bFlags || !L.Flags.empty();
						if (A.Lines.empty() || bFlags || A.Game >= 0)
						{
							continue;
						}
						Looked++;
						if (FModel::CountHolding(A, W) == 0)
						{
							Gaps++;
							if (First.empty())
							{
								char B[160];
								std::snprintf(B, sizeof B, "%s day %d %05.2f weather %d", M.Things[(size_t)T].Id.c_str(), Day, W.Hour, (int)Sky);
								First = B;
							}
						}
					}
				}
			}
		}
		CHECK(Looked > 1000 && Gaps == 0, "a line at every quarter of an hour of the week in every weather (%d looks, %d gaps%s%s)", Looked, Gaps, First.empty() ? "" : ", first ", First.c_str());
	}
}
