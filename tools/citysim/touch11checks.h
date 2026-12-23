// Round 11 (2026-12-23, docs/audits/interior_touch_r11_1222.md): the promenade units' window cake (café), samovar (pasty
// house), string of bubliki (bakery), matryoshka (souvenirs) and hood dryer (barber); the library's rolling ladder, island of
// new books and newspapers on poles; Agata's seed cabinet in 3-03 (P-T3H2) and Markych's still life (P-T4H1), on the real
// data: each has its act and words, the paid ones want their staff and the money and give once (the samovar twice) a day at their counters' prices,
// the first look comes once, the matryoshka opens doll by doll, the shut hours say the unit's closed words, the seeds follow
// the season, both sets complete and pay once, and a save keeps the stamps, the once-lines and today's counts.
// Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void Touch11Checks(const std::string& Path)
{
	std::string Text, Error, Ru, En, Ja;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("round 11: the promenade's windows, the library's ladder, new books and papers, Agata's seeds, Markych's still life (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_en.json", En);
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ja.json", Ja);
	auto Has = [&Ru, &En, &Ja](const std::string& Key)
	{
		const std::string Q = "\"" + Key + "\"";
		return !Key.empty() && Ru.find(Q) != std::string::npos && En.find(Q) != std::string::npos && Ja.find(Q) != std::string::npos;
	};
	FAsk Ask;
	Ask.Money = 200;
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	FAsk NoStaff = Ask;
	NoStaff.StaffOnShift = [](const std::string&, const std::string&) { return false; };
	FAsk Poor = Ask;
	Poor.Money = 10;
	// weekdays count from Monday = 0; day 3000 is a Tuesday in October (the barber is shut on Mondays)
	const FWhen Tue = AtDate(1, 11.f, 3000, 1013, 80);

	const int Cake = M.FindThing("W1-U01/cafe_window_cake"), Samovar = M.FindThing("W1-U12/pasty_samovar"),
		Bubliki = M.FindThing("W1-U07/bakery_bubliki"), Doll = M.FindThing("W1-U06/souvenir_matryoshka"), Dryer = M.FindThing("W1-U09/barber_dryer");
	const int Ladder = M.FindThing("P-LIBRARY/stack_ladder"), NewBooks = M.FindThing("P-LIBRARY/new_books"), Papers = M.FindThing("P-LIBRARY/news_poles");
	const int Seeds = M.FindThing("P-T3H2/ag_seed_cabinet"), Still = M.FindThing("P-T4H1/flat_still_life");
	CHECK(Cake >= 0 && Samovar >= 0 && Bubliki >= 0 && Doll >= 0 && Dryer >= 0 && Ladder >= 0 && NewBooks >= 0 && Papers >= 0 && Seeds >= 0
		&& Still >= 0, "the ten new things are in the data");
	if (Cake < 0 || Samovar < 0 || Bubliki < 0 || Doll < 0 || Dryer < 0 || Ladder < 0 || NewBooks < 0 || Papers < 0 || Seeds < 0 || Still < 0)
	{
		return;
	}
	// every unit of a trade has its piece (the rules name the type)
	CHECK(M.FindThing("W1-U13/cafe_window_cake") >= 0 && M.FindThing("W1-U24/pasty_samovar") >= 0 && M.FindThing("W1-U31/bakery_bubliki") >= 0
		&& M.FindThing("W1-U30/souvenir_matryoshka") >= 0 && M.FindThing("W1-U21/barber_dryer") >= 0, "every unit of the trade has it");
	for (const int T : {Cake, Samovar, Bubliki, Doll, Dryer, Ladder, NewBooks, Papers, Seeds, Still})
	{
		const FAct* A = M.ActOf(T);
		CHECK(A && Has(A->Prompt) && !A->Sound.empty(), "%s: a prompt in three languages and a sound", M.Things[(size_t)T].Id.c_str());
	}

	// the café's window cake: 22 roubles (the bar's price), a pastry, the barista must be in, once a day; Sunday's anthill
	CHECK(M.Check(Cake, Tue, NoStaff) == EVerdict::NoStaff, "no slice while the barista is away");
	CHECK(M.Check(Cake, Tue, Poor) == EVerdict::NoMoney, "no slice without 22 roubles");
	const FOutcome C1 = M.Run(Cake, Tue, Ask);
	CHECK(C1.Verdict == EVerdict::Ok && C1.Price == 22 && C1.Give.size() == 1 && C1.Give[0].first == "pastry" && C1.Line == "city.r11.cake.first"
		&& C1.Sound == "rest_plate" && M.HasStamp("prom_touch/cake"), "the window cake by the slice (%s, %d roubles)", C1.Line.c_str(), C1.Price);
	CHECK(M.Check(Cake, Tue, Ask) == EVerdict::DailyDone, "one slice a day");
	const FOutcome CSun = M.Run(Cake, AtDate(6, 15.f, 3005, 1018, 85), Ask);
	CHECK(CSun.Verdict == EVerdict::Ok && CSun.Line == "city.r11.cake.sun", "Sunday's anthill (%s)", CSun.Line.c_str());
	const FOutcome CPm = M.Run(Cake, AtDate(2, 17.f, 3008, 1021, 88), Ask);
	CHECK(CPm.Line == "city.r11.cake.pm", "in the afternoon the cake is half gone (%s)", CPm.Line.c_str());
	const FOutcome CNight = M.Run(Cake, AtDate(2, 22.f, 3009, 1022, 89), Ask);
	CHECK(CNight.bClosed && CNight.Give.empty() && Has(CNight.Line), "after closing the café's shut words, no cake (%s)", CNight.Line.c_str());

	// the samovar: 12 roubles a glass (the counter's price) of tea, two a day, poured; the seller must be in
	CHECK(M.Check(Samovar, Tue, NoStaff) == EVerdict::NoStaff, "no tea while the seller is away");
	CHECK(M.Check(Samovar, Tue, Poor) == EVerdict::NoMoney, "no tea without 12 roubles");
	const FOutcome S1 = M.Run(Samovar, Tue, Ask), S2 = M.Run(Samovar, Tue, Ask);
	CHECK(S1.Verdict == EVerdict::Ok && S1.Price == 12 && S1.Give.size() == 1 && S1.Give[0].first == "tea" && S1.Sound == "rest_pour"
		&& S1.Line == "city.r11.samovar.first" && S2.Verdict == EVerdict::Ok && S2.Line != S1.Line && M.HasStamp("prom_touch/samovar"),
		"two glasses from the samovar (%s, %s)", S1.Line.c_str(), S2.Line.c_str());
	CHECK(M.Check(Samovar, Tue, Ask) == EVerdict::DailyDone, "two glasses a day");

	// the bubliki: 15 roubles (the counter's price), untied off the string, once a day; morning and evening words; shut after 19
	const FOutcome B1 = M.Run(Bubliki, AtDate(1, 9.f, 3000, 1013, 80), Ask);
	CHECK(B1.Verdict == EVerdict::Ok && B1.Price == 15 && B1.Give.size() == 1 && B1.Give[0].first == "bubliki" && B1.Sound == "food_wrap"
		&& B1.Line == "city.r11.bubliki.first" && M.HasStamp("prom_touch/bubliki"), "bubliki off the string (%s)", B1.Line.c_str());
	CHECK(M.Check(Bubliki, AtDate(1, 10.f, 3000, 1013, 80), Ask) == EVerdict::DailyDone, "one string's worth a day");
	CHECK(M.Run(Bubliki, AtDate(2, 9.f, 3001, 1014, 81), Ask).Line == "city.r11.bubliki.am"
		&& M.Run(Bubliki, AtDate(3, 16.f, 3002, 1015, 82), Ask).Line == "city.r11.bubliki.pm", "warm in the morning, a bow by the evening");
	const FOutcome BShut = M.Run(Bubliki, AtDate(4, 20.f, 3003, 1016, 83), Ask);
	CHECK(BShut.bClosed && BShut.Give.empty(), "after 19 the bakery is shut: no bubliki");

	// the matryoshka: opened doll by doll, the first words once, then round again without them
	std::vector<std::string> Dolls;
	for (int K = 0; K < 6; ++K)
	{
		Dolls.push_back(M.Run(Doll, Tue, Ask).Line);
	}
	CHECK(Dolls[0] == "city.r11.mat.first" && Dolls[1] == "city.r11.mat.1" && Dolls[2] == "city.r11.mat.2" && Dolls[3] == "city.r11.mat.3"
		&& Dolls[4] == "city.r11.mat.4" && Dolls[5] == "city.r11.mat.1", "the dolls open in turn, the seller's nod once (%s .. %s)",
		Dolls[0].c_str(), Dolls[5].c_str());
	CHECK(M.HasStamp("prom_touch/matryoshka"), "the matryoshka's stamp");

	// the hood dryer: shut on Monday; Tuesday's first click once; Thursday's perm and its lady
	const FOutcome DMon = M.Run(Dryer, AtDate(0, 11.f, 3006, 1019, 86), Ask);
	CHECK(DMon.bClosed && Has(DMon.Line), "the barber's is shut on Monday (%s)", DMon.Line.c_str());
	const FOutcome D1 = M.Run(Dryer, Tue, Ask);
	CHECK(D1.Verdict == EVerdict::Ok && D1.Line == "city.r11.dryer.first" && D1.Sound == "mouse_clicks" && M.HasStamp("prom_touch/dryer"),
		"the dryer clicks on (%s)", D1.Line.c_str());
	bool bThu = false;
	for (int K = 0; K < 6 && !bThu; ++K)
	{
		bThu |= M.Run(Dryer, AtDate(3, 11.f, 3002, 1015, 82), Ask).Line == "city.r11.dryer.thu";
	}
	CHECK(bThu, "Thursday's perm under the hood");
	CHECK(M.IsComplete("prom_touch"), "the promenade's five pieces make the set (%d of 5)", M.CountStamps("prom_touch"));
	int PaidProm = 0;
	for (int K = 0; K < 2; ++K)
	{
		for (const FCollection* C : M.TakeRewards(3000 + K))
		{
			PaidProm += C->Id == "prom_touch";
		}
	}
	CHECK(PaidProm == 1, "the promenade's set pays once (%d)", PaidProm);

	// the library: the ladder's rungs in turn, the new books a line a day, the paper of the day; shut on Monday
	const FOutcome L1 = M.Run(Ladder, Tue, Ask), L2 = M.Run(Ladder, Tue, Ask);
	CHECK(L1.Verdict == EVerdict::Ok && L1.Line == "city.r11.ladder.first" && L2.Line == "city.r11.ladder.1" && L1.Sound == "sail_bump_wood"
		&& M.HasStamp("lib_corners/ladder"), "up the ladder: the librarian's warning, then the top shelf (%s, %s)", L1.Line.c_str(), L2.Line.c_str());
	const FOutcome N1 = M.Run(NewBooks, Tue, Ask);
	CHECK(N1.Verdict == EVerdict::Ok && N1.Line == "city.r11.new.first" && N1.Sound == "diary_page", "the new books' first look (%s)", N1.Line.c_str());
	const FWhen Wed = AtDate(2, 12.f, 3001, 1014, 81);
	CHECK(M.Run(NewBooks, Wed, Ask).Line == M.Run(NewBooks, Wed, Ask).Line, "the island's line is the day's: looked at twice, the same");
	bool bThuBooks = false;
	for (long long K = 0; K < 8 && !bThuBooks; ++K)
	{
		bThuBooks |= M.Run(NewBooks, AtDate(3, 12.f, 3002 + 7 * K, 1015, 82 + 7 * K), Ask).Line == "city.r11.new.thu";
	}
	CHECK(bThuBooks, "on a Thursday the brown paper parcels are unwrapped");
	const FOutcome P1 = M.Run(Papers, Tue, Ask);
	CHECK(P1.Verdict == EVerdict::Ok && P1.Line == "city.r11.papers.first" && P1.Sound == "diary_pages" && M.IsComplete("lib_corners"),
		"the paper on its pole, and the library's corners whole (%s, %d of 3)", P1.Line.c_str(), M.CountStamps("lib_corners"));
	const FOutcome PMon = M.Run(Papers, AtDate(0, 12.f, 3006, 1019, 86), Ask);
	CHECK(PMon.bClosed || PMon.Verdict != EVerdict::Ok, "the library is shut on Monday");
	int PaidLib = 0;
	for (int K = 0; K < 2; ++K)
	{
		for (const FCollection* C : M.TakeRewards(3010 + K))
		{
			PaidLib += C->Id == "lib_corners";
		}
	}
	CHECK(PaidLib == 1, "the library's set pays once (%d)", PaidLib);

	// Agata's seed drawers: open at any hour, a packet of dill a day, the note once, then the season's drawer
	const FOutcome Sd1 = M.Run(Seeds, AtDate(1, 23.f, 3000, 1013, 80), Ask);
	CHECK(Sd1.Verdict == EVerdict::Ok && Sd1.Line == "city.r11.seeds.first" && Sd1.Give.size() == 1 && Sd1.Give[0].first == "seeds_dill",
		"the seed drawers at night: Agata's note and a packet (%s)", Sd1.Line.c_str());
	CHECK(M.Check(Seeds, AtDate(1, 23.5f, 3000, 1013, 80), Ask) == EVerdict::DailyDone, "a packet a day");
	CHECK(M.Run(Seeds, AtDate(2, 12.f, 3001, 1014, 81), Ask).Line == "city.r11.seeds.autumn"
		&& M.Run(Seeds, AtDate(3, 12.f, 3002, 115, 82), Ask).Line == "city.r11.seeds.winter"
		&& M.Run(Seeds, AtDate(4, 12.f, 3003, 410, 83), Ask).Line == "city.r11.seeds.spring"
		&& M.Run(Seeds, AtDate(5, 12.f, 3004, 705, 84), Ask).Line == "city.r11.seeds.summer"
		&& M.Run(Seeds, AtDate(6, 12.f, 3005, 229, 85), Ask).Line == "city.r11.seeds.winter", "each season its drawer (the 29th of February too)");

	// Markych's still life: the nudged apple once, then a line a day; the work lamp's evening
	const FOutcome St1 = M.Run(Still, Tue, Ask);
	CHECK(St1.Verdict == EVerdict::Ok && St1.Line == "city.r11.still.first" && St1.Sound == "rest_clink", "the apple nudged and put back (%s)", St1.Line.c_str());
	CHECK(M.Run(Still, AtDate(2, 20.f, 3001, 1014, 81), Ask).Line == "city.r11.still.eve" || M.Run(Still, AtDate(3, 21.f, 3002, 1015, 82), Ask).Line == "city.r11.still.eve",
		"in the evening the work lamp's shadows");
	for (int H = 0; H < 24; ++H)
	{
		const FOutcome O = M.Run(Still, AtDate(4, (float)H + 0.5f, 3100 + H, 1016, 180 + H), Ask);
		CHECK(O.Verdict == EVerdict::Ok && Has(O.Line), "the still life has words at %d:30 (%s)", H, O.Line.c_str());
	}

	// the save keeps the stamps, the once-lines and today's counts
	std::map<std::string, std::string> Saved;
	M.SaveState(Saved);
	FModel M2;
	M2.Load(Text, Error);
	M2.LoadState(Saved);
	CHECK(M2.HasStamp("prom_touch/dryer") && M2.HasStamp("lib_corners/papers") && M2.IsComplete("prom_touch")
		&& M2.Run(Doll, Tue, Ask).Line != "city.r11.mat.first" && M2.Run(Seeds, AtDate(2, 12.f, 3200, 1014, 281), Ask).Line != "city.r11.seeds.first",
		"after a load the stamps stay and the first words are not read again");
	const FWhen Day = AtDate(1, 12.f, 3300, 1013, 381);
	CHECK(M2.Run(Samovar, Day, Ask).Verdict == EVerdict::Ok, "a glass on a new day");
	std::map<std::string, std::string> Saved2;
	M2.SaveState(Saved2);
	FModel M3;
	M3.Load(Text, Error);
	M3.LoadState(Saved2);
	CHECK(M3.Run(Samovar, Day, Ask).Verdict == EVerdict::Ok && M3.Check(Samovar, Day, Ask) == EVerdict::DailyDone,
		"saved and loaded the same day, one glass is left of today's two");
}
