// The Berzins sisters' deep cube on P-T1H1 (cube_houses DEEP2, things cz_*) on the real data: the steep stair links both
// ways, its things each have an act, the kettle gives tea once a day and keeps quiet late, the note rotates daily, Marketa
// only practises by day and the keyboard goes to headphones at night. Included by citytest.cpp (its CHECK, ReadFile).

inline void BerzinsCubeChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the Berzins sisters' cube (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 14.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	const int Up = M.FindThing("P-T1H1/cz_stair_g"), Down = M.FindThing("P-T1H1/cz_stair_living");
	CHECK(M.IsLift(Up) && M.IsLift(Down) && M.Things[(size_t)Up].Floors[0].To == Down && M.Things[(size_t)Down].Floors[0].To == Up
		&& M.LiftReturns(Up, Down) && M.LiftReturns(Down, Up), "the steep stair: up from the street room to the hatch and back down");
	int Deep = 0;
	for (int I = 0; I < (int)M.Things.size(); ++I)
	{
		const FThing& T = M.Things[(size_t)I];
		Deep += T.Id.rfind("P-T1H1/cz_", 0) == 0 && M.ActOf(I) != nullptr;
	}
	CHECK(Deep >= 40, "the cube's own things each have an act (%d)", Deep);
	const int Kettle = M.FindThing("P-T1H1/cz_d_kettle");
	const FAct* KA = Kettle >= 0 ? M.ActOf(Kettle) : nullptr;
	FWhen Late = W;
	Late.Hour = 22.5f;
	const std::string AtLate = M.NextLine(Kettle, Late);
	CHECK(KA && KA->Daily == 1 && KA->Give.size() == 1 && KA->Give[0].first == "tea" && AtLate == "city.t1b.tea.eve"
		&& Has(M.NextLine(Kettle, W)), "the kettle that whistles an A: a tea once a day, lifted off before the A late (%s)", AtLate.c_str());
	const int Note = M.FindThing("P-T1H1/cz_d_note");
	std::set<std::string> Week;
	FWhen D = W;
	for (int K = 0; K < 7; ++K)
	{
		D.Day = W.Day + K;
		D.Since = W.Since + K;
		D.Weekday = (W.Weekday + K) % 7;
		Week.insert(M.NextLine(Note, D));
	}
	CHECK(Note >= 0 && Week.size() >= 4, "the sisters' note on the worktop changes day by day (%d in 7 days)", (int)Week.size());
	FWhen Night = W;
	Night.Hour = 23.5f;
	const int Glock = M.FindThing("P-T1H1/cz_b_glock"), Keys = M.FindThing("P-T1H1/cz_b_keys");
	CHECK(Glock >= 0 && M.NextLine(Glock, Night) == "city.t1b.glock.night" && M.NextLine(Glock, W) != "city.t1b.glock.night",
		"Marketa's glockenspiel sleeps under a scarf at night and rings by day");
	CHECK(Keys >= 0 && M.NextLine(Keys, Night) == "city.t1b.keys.night", "the keyboard is on headphones at night");
}
