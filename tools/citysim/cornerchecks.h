// The ribbon block (P-T4H2, blender/city/buildings/ribbon_corner_block.py round 6, tools/city/content/x_p_t4h2.json) on the
// real data: the shut doors of the four named neighbours sound by the hour (the dog before its walk, quiet while it is out),
// the open flat 3-01 of Ilze and Soren Mansour answers every touch, its kettle gives tea once a day, and the draft of
// "The Lighthouse on the Stair" grows a page with each landing the hero looks at and is finished at the typewriter (quest
// home_mansour). Included by citytest.cpp (its CHECK, ReadFile).

inline void RibbonCornerChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the ribbon block: the neighbours' doors, the Mansours' flat, the landings (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 6.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	// every named door: its plate and a sound of the hour, all with words
	int Doors = 0;
	for (const char* Id : { "P-T4H2/door_2_01", "P-T4H2/door_3_02", "P-T4H2/door_3_08", "P-T4H2/door_3_10" })
	{
		const int T = M.FindThing(Id);
		const FAct* A = T >= 0 ? M.ActOf(T) : nullptr;
		if (!A)
		{
			CHECK(false, "%s is there with an act", Id);
			continue;
		}
		std::set<std::string> Seen;
		for (const float H : { 1.f, 4.5f, 6.f, 7.5f, 11.f, 13.f, 16.f, 19.5f, 21.f, 23.f })
		{
			FWhen At = W;
			At.Hour = H;
			for (int K = 0; K < 2; ++K)
			{
				Seen.insert(M.NextLine(T, At));
			}
		}
		bool bAll = Seen.size() >= 5;
		for (const std::string& L : Seen)
		{
			bAll = bAll && Has(L);
		}
		Doors += bAll ? 1 : 0;
	}
	CHECK(Doors == 4, "four shut doors read their plate and sound different by the hour (%d)", Doors);
	// the dog's door: the claws at the door before seven, the empty flat during the walk
	const int Dog = M.FindThing("P-T4H2/door_3_10");
	std::set<std::string> Early, Walk;
	FWhen At = W;
	At.Hour = 7.5f;
	for (int K = 0; K < 2 && Dog >= 0; ++K)
	{
		Early.insert(M.NextLine(Dog, W));
		Walk.insert(M.NextLine(Dog, At));
	}
	CHECK(Early.count("city.rcb.d310.m") && !Early.count("city.rcb.d310.w1") && Walk.count("city.rcb.d310.w1") && !Walk.count("city.rcb.d310.m"),
		"Alejandro's door: the dog waits at six, the flat is empty at half past seven");
	// the open flat: every thing answers with words
	int Silent = 0, Things = 0;
	for (const char* Id : { "flat_door", "flat_window_seat", "flat_window", "flat_typewriter", "flat_draft", "flat_terminal", "flat_printout",
		     "flat_kettle", "flat_cupboard", "flat_tap", "flat_wardrobe", "flat_photo", "flat_note", "flat_sofa", "flat_books", "flat_pages",
		     "flat_tea_chair" })
	{
		const int T = M.FindThing(std::string("P-T4H2/") + Id);
		const FAct* A = T >= 0 ? M.ActOf(T) : nullptr;
		Things += A ? 1 : 0;
		Silent += A && (!A->Lines.empty() || !A->Texts.empty()) ? 0 : 1;
	}
	const int Switch = M.FindThing("P-T4H2/flat_switch");
	CHECK(Things == 17 && Silent == 0 && Switch >= 0 && M.ActOf(Switch) && M.ActOf(Switch)->Id == "light_switch",
		"the Mansours' flat: 17 things with words and the light switch (%d, %d silent)", Things, Silent);
	const int Kettle = M.FindThing("P-T4H2/flat_kettle");
	const FAct* KA = Kettle >= 0 ? M.ActOf(Kettle) : nullptr;
	CHECK(KA && KA->Daily == 1 && KA->Give.size() == 1 && KA->Give[0].first == "tea", "their kettle gives a tea once a day");
	// the red mitten's slip (quest rcb_mitten) has its words
	const int Slip = M.FindThing("P-T4H2/landing_2_slip");
	CHECK(Slip >= 0 && Has(M.NextLine(Slip, W)), "the slip under the red mitten asks whose it is");
	// the draft grows a page with each landing looked at, and the last at the typewriter
	const int Draft = M.FindThing("P-T4H2/flat_draft");
	const FAct* DA = Draft >= 0 ? M.ActOf(Draft) : nullptr;
	if (!DA || DA->Texts.empty())
	{
		CHECK(false, "the draft opens a text");
		return;
	}
	std::vector<std::string> Pages;
	M.TextPages(DA->Texts[0], W, Pages);
	const size_t Before = Pages.size();
	FAsk Ask;
	Ask.Money = 100;
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	FWhen Day = W;
	Day.Hour = 14.f;
	for (const char* Id : { "P-T4H2/landing_1_pram", "P-T4H2/landing_2_mittens", "P-T4H2/landing_4_plants" })
	{
		const int T = M.FindThing(Id);
		CHECK(T >= 0 && M.Run(T, Day, Ask).Verdict == EVerdict::Ok, "%s can be looked at", Id);
	}
	M.TextPages(DA->Texts[0], Day, Pages);
	const size_t Seen = Pages.size();
	const int Type = M.FindThing("P-T4H2/flat_typewriter");
	const FOutcome Typed = Type >= 0 ? M.Run(Type, Day, Ask) : FOutcome();
	M.TextPages(DA->Texts[0], Day, Pages);
	CHECK(Before == 2 && Seen == 5 && Pages.size() == 6 && Typed.Target == "rcb_m_type",
		"the draft: 2 pages, 5 after the three landings, 6 once typed (%d, %d, %d)", (int)Before, (int)Seen, (int)Pages.size());
}
