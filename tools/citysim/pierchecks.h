// The pier's lighthouse tower, pass 4 (P-PIER; tools/city/content/x_p_pier.json) on the real data: the new things of the
// keeper's room, the spiral and the pier head each have their words, the mooring log reads the weather, the wall speaker
// gives the shipping forecast by the hour, the flags and the knots are scenes with a choice, and the pier lantern is a
// scene whose lines pay (more in fog) once a day. Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void PierChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the pier's lighthouse tower: the working room, the spiral, the pier head (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W = AtDate(2, 14.f, 1000, 1015, 3);
	W.Weather = WeatherClear;

	int Found = 0, Own = 0;
	for (const char* Id : { "keeper_moorlog", "keeper_speaker", "keeper_binoculars", "keeper_rope", "keeper_flags", "pier_lantern",
			 "pier_bollard", "pier_lifebuoy", "pier_crabs", "pier_bench", "stair_nest", "stair_plate", "stair_names", "tower_stair" })
	{
		const int T = M.FindThing(std::string("P-PIER/") + Id);
		Found += T >= 0;
		const bool bOwn = T >= 0 && Has(M.NextLine(T, W));
		Own += bOwn;
		if (!bOwn)
		{
			std::printf("  no words: %s\n", Id);
		}
	}
	CHECK(Found == 14 && Own == 14, "14 new things of the tower and the pier head (%d), each with its words (%d)", Found, Own);

	// the mooring log by the weather, the forecast by the hour
	const int Log = M.FindThing("P-PIER/keeper_moorlog"), Speaker = M.FindThing("P-PIER/keeper_speaker");
	FWhen Fog = W;
	Fog.Weather = WeatherFog;
	CHECK(Log >= 0 && M.NextLine(Log, Fog) == "city.px.moor.fog" && M.NextLine(Log, W) == "city.px.moor.clear",
		"the mooring log reads the weather (fog, clear)");
	std::set<std::string> Hours;
	for (const float H : { 3.f, 8.f, 12.f, 16.f, 20.f, 23.f })
	{
		FWhen T = W;
		T.Hour = H;
		Hours.insert(M.NextLine(Speaker, T));
	}
	CHECK(Hours.size() == 6, "the wall speaker gives another forecast every four hours (%d of 6)", (int)Hours.size());

	// the flags and the knots: scenes with a choice; the pier lantern: a scene that pays once a day, more in fog
	FAsk Ask;
	Ask.Money = 100;
	const int Flags = M.FindThing("P-PIER/keeper_flags"), Rope = M.FindThing("P-PIER/keeper_rope"), Lantern = M.FindThing("P-PIER/pier_lantern");
	CHECK(Flags >= 0 && Rope >= 0 && M.ActOf(Flags)->Proc >= 0 && M.ActOf(Rope)->Proc >= 0, "the flag hoist and the knots are scenes");
	const FAct* LA = Lantern >= 0 ? M.ActOf(Lantern) : nullptr;
	bool bPays = LA && LA->Lines.size() == 3;
	for (size_t I = 0; bPays && I < LA->Lines.size(); ++I)
	{
		bPays = LA->Lines[I].Pay >= 20;
	}
	CHECK(LA && LA->Proc >= 0 && LA->Daily == 1 && bPays && LA->Lines[0].Pay == 25,
		"the pier lantern is a scene whose lines pay 20 roubles (25 in fog), once a day");
}
