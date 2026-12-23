// Round 10 (2026-12-23, docs/audits/interior_touch_r10_1222.md): the school hall's honour boards, bust and photo screen, the
// canteen's kompot, the store café's torte of the day, Rassvet's honour board and photo circle screen, the clinic's two desk
// lamps, on the real data: each has its act and words, the once-lines come once, the daily ones give once a day, the cakes
// want the seller and the money and give a stamp a weekday, the hero's own lines come with his stamps, the sets complete
// and pay once, the lamps switch only themselves, nothing answers while its building is shut, and a save keeps it all.
// Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void Touch10Checks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("round 10: the school hall, the canteen's kompot, the store's tortes, Rassvet's foyer, the clinic's lamps (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FAsk Ask;
	Ask.Money = 200;
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	// weekdays count from Monday = 0; day 2000 is the Monday the checks begin on
	const FWhen Mon = AtDate(0, 11.f, 2000, 1012, 40), Tue = AtDate(1, 11.f, 2001, 1013, 41);

	const int HonE = M.FindThing("P-SCHOOL/hall_honours_e"), HonW = M.FindThing("P-SCHOOL/hall_honours_w"),
		Bust = M.FindThing("P-SCHOOL/hall_bust"), Photos = M.FindThing("P-SCHOOL/hall_photos"), Kompot = M.FindThing("P-SCHOOL/canteen_kompot");
	const int Cakes = M.FindThing("P-STORE/f1_cakes"), ClubHon = M.FindThing("P-CLUB2/foyer_honours"), ClubPh = M.FindThing("P-CLUB2/photo_screen");
	const int EyeLamp = M.FindThing("P-CLINIC/eye_lamp"), TherLamp = M.FindThing("P-CLINIC/therapist_lamp");
	CHECK(HonE >= 0 && HonW >= 0 && Bust >= 0 && Photos >= 0 && Kompot >= 0 && Cakes >= 0 && ClubHon >= 0 && ClubPh >= 0 && EyeLamp >= 0
		&& TherLamp >= 0, "the ten new things are in the data");
	if (HonE < 0 || HonW < 0 || Bust < 0 || Photos < 0 || Kompot < 0 || Cakes < 0 || ClubHon < 0 || ClubPh < 0 || EyeLamp < 0 || TherLamp < 0)
	{
		return;
	}

	// the bust: the first rub's words once, chalk on plaster, the stamp, once a day; later days it knows the hand
	const FOutcome B1 = M.Run(Bust, Mon, Ask);
	CHECK(B1.Verdict == EVerdict::Ok && B1.Line == "city.sch.bust.first" && B1.Sound == "chalk" && M.HasStamp("school_hall/bust"),
		"the bust's nose: the first look, the rub's sound, the stamp (%s, %s)", B1.Line.c_str(), B1.Sound.c_str());
	CHECK(M.Check(Bust, Mon, Ask) == EVerdict::DailyDone, "luck once a day");
	bool bAgain = false, bFirstAgain = false, bMonday = false;
	for (long long K = 1; K < 15; ++K)
	{
		const FOutcome B = M.Run(Bust, AtDate((int)(K % 5), 11.f, 2000 + K, 1012, 40 + K), Ask);
		CHECK(B.Verdict == EVerdict::Ok && Has(B.Line), "the bust answers on school day %lld (%s)", K, B.Line.c_str());
		bAgain |= B.Line == "city.sch.bust.again";
		bFirstAgain |= B.Line == "city.sch.bust.first";
		bMonday |= B.Line == "city.sch.bust.mon";
	}
	CHECK(bAgain && bMonday && !bFirstAgain, "the nose remembers him, Monday's queue comes, the first look is not read twice");

	// the honour boards: a board a day, the first look once, the stamp; his own pencilled card once he has earned it
	const FOutcome H1 = M.Run(HonE, Mon, Ask);
	CHECK(H1.Verdict == EVerdict::Ok && H1.Line == "city.sch.hon.first" && H1.Sound == "diary_page" && M.HasStamp("school_hall/honours"),
		"the east honour board: the first look, the paper's sound, the stamp (%s)", H1.Line.c_str());
	const FOutcome HW = M.Run(HonW, Mon, Ask);
	CHECK(HW.Verdict == EVerdict::Ok && HW.Line == "city.sch.hon.w.first", "the west board has its own first look (%s)", HW.Line.c_str());
	CHECK(M.Run(HonE, Mon, Ask).Line == M.Run(HonE, Mon, Ask).Line, "a board's line is the day's: read twice, the same");
	bool bNature = false;
	M.GiveStamp("school_nature/fish");
	M.GiveStamp("school_nature/plants");
	M.GiveStamp("school_nature/hamster");
	for (long long K = 1; K < 20 && !bNature; ++K)
	{
		bNature |= M.Run(HonE, AtDate((int)(K % 5), 11.f, 2000 + K, 1012, 40 + K), Ask).Line == "city.sch.hon.nature";
	}
	CHECK(bNature, "the young naturalist's card appears on the board once the nature corner is his");

	// the photo screen: the stamp completes the hall; the set pays once
	const FOutcome P1 = M.Run(Photos, Mon, Ask);
	CHECK(P1.Verdict == EVerdict::Ok && P1.Line == "city.sch.ph.first" && P1.Sound == "diary_pages" && M.CountStamps("school_hall") == 3,
		"the photo screen: the first look, the stamp, the hall's set whole (%d of 3)", M.CountStamps("school_hall"));
	int PaidHall = 0;
	for (const FCollection* C : M.TakeRewards(2000))
	{
		PaidHall += C->Id == "school_hall";
	}
	for (const FCollection* C : M.TakeRewards(2001))
	{
		PaidHall += C->Id == "school_hall";
	}
	CHECK(PaidHall == 1, "the school hall's set is paid once (%d)", PaidHall);

	// the kompot: a glass a day from the jug, poured; not at night nor on Sunday (the school is shut)
	const FOutcome K1 = M.Run(Kompot, AtDate(0, 12.f, 2000, 1012, 40), Ask);
	CHECK(K1.Verdict == EVerdict::Ok && K1.Sound == "rest_pour" && K1.Give.size() == 1 && K1.Give[0].first == "diner_kompot"
		&& K1.Line == "city.sch.kompot.first", "a glass of kompot poured (%s, %s)", K1.Line.c_str(), K1.Sound.c_str());
	CHECK(M.Check(Kompot, AtDate(0, 13.f, 2000, 1012, 40), Ask) == EVerdict::DailyDone, "one glass a day");
	const FOutcome KN = M.Run(Kompot, AtDate(1, 22.f, 2001, 1013, 41), Ask), KS = M.Run(Kompot, AtDate(6, 12.f, 2006, 1018, 46), Ask);
	CHECK((KN.Verdict != EVerdict::Ok || KN.bClosed) && KN.Give.empty() && (KS.Verdict != EVerdict::Ok || KS.bClosed) && KS.Give.empty(),
		"no kompot at night or on Sunday");
	const FOutcome KL = M.Run(Kompot, AtDate(1, 12.f, 2001, 1013, 41), Ask);
	CHECK(KL.Verdict == EVerdict::Ok && (KL.Line == "city.sch.kompot.noon" || KL.Line == "city.sch.kompot.noon2"),
		"at lunch the long break's words (%s)", KL.Line.c_str());

	// the tortes: 22 roubles, a pastry, the seller must be there; one a day; each weekday its own torte and stamp
	FAsk NoSeller = Ask;
	NoSeller.StaffOnShift = [](const std::string&, const std::string&) { return false; };
	CHECK(M.Check(Cakes, Mon, NoSeller) == EVerdict::NoStaff, "no slice while the seller is away");
	FAsk Poor = Ask;
	Poor.Money = 10;
	CHECK(M.Check(Cakes, Mon, Poor) == EVerdict::NoMoney, "no slice without 22 roubles");
	const FOutcome C1 = M.Run(Cakes, Mon, Ask);
	CHECK(C1.Verdict == EVerdict::Ok && C1.Price == 22 && C1.Give.size() == 1 && C1.Give[0].first == "pastry" && C1.Line == "city.ps.cakes.mon"
		&& C1.Sound == "rest_plate" && M.HasStamp("store_tortes/napoleon"), "Monday's Napoleon by the slice (%s, %d roubles)", C1.Line.c_str(), C1.Price);
	CHECK(M.Check(Cakes, Mon, Ask) == EVerdict::DailyDone, "one slice a day");
	const FOutcome CSun = M.Run(Cakes, AtDate(6, 12.f, 2006, 1018, 46), Ask), CNight = M.Run(Cakes, AtDate(1, 21.f, 2001, 1013, 41), Ask);
	CHECK(CSun.Give.empty() && CNight.Give.empty() && (CNight.bClosed || CNight.Verdict != EVerdict::Ok), "no tortes on Sunday or after closing");
	for (int Wd = 1; Wd < 6; ++Wd)
	{
		const FOutcome C = M.Run(Cakes, AtDate(Wd, 12.f, 2000 + Wd, 1012 + Wd, 40 + Wd), Ask);
		CHECK(C.Verdict == EVerdict::Ok && Has(C.Line) && C.Line.find(".cakes.") != std::string::npos, "weekday %d's torte (%s)", Wd, C.Line.c_str());
	}
	CHECK(M.CountStamps("store_tortes") == 6 && M.IsComplete("store_tortes"), "a week of tortes completes the set (%d of 6)", M.CountStamps("store_tortes"));

	// Rassvet's foyer: the honour board's first look once, a line a day, the hero's chess card once he has won three
	const FWhen Eve = AtDate(2, 18.f, 2002, 1014, 42);
	const FOutcome R1 = M.Run(ClubHon, Eve, Ask);
	CHECK(R1.Verdict == EVerdict::Ok && R1.Line == "city.rassvet.hon.first" && R1.Sound == "diary_page", "Rassvet's honour board: the first look (%s)", R1.Line.c_str());
	M.GiveStamp("chess_wins/lars");
	M.GiveStamp("chess_wins/noam");
	M.GiveStamp("chess_wins/anahit");
	bool bChess = false;
	for (long long K = 1; K < 20 && !bChess; ++K)
	{
		bChess |= M.Run(ClubHon, AtDate((int)((2 + K) % 7), 18.f, 2002 + K, 1014, 42 + K), Ask).Line == "city.rassvet.hon.chess";
	}
	CHECK(bChess, "his name climbs the chess ladder under the board");
	const FOutcome RP = M.Run(ClubPh, Eve, Ask);
	CHECK(RP.Verdict == EVerdict::Ok && RP.Line == "city.rassvet.ph.first" && RP.Sound == "diary_pages", "the photo circle's screen: the first look (%s)", RP.Line.c_str());
	const FOutcome RShut = M.Run(ClubHon, AtDate(2, 9.f, 2002, 1014, 42), Ask);
	CHECK(RShut.bClosed && RShut.Line != "city.rassvet.hon.first" && Has(RShut.Line), "in the morning the club is shut: the closed words (%s)", RShut.Line.c_str());

	// the clinic's desk lamps: a switch of 1 m each (only the lamp, not the room's globe), the doctor's words, the first once
	CHECK(FModel::SwitchRadiusCm(M.Things[(size_t)EyeLamp]) == 100.0 && FModel::SwitchRadiusCm(M.Things[(size_t)TherLamp]) == 100.0,
		"the two desk lamps switch only within 1 m");
	const FOutcome E1 = M.Run(EyeLamp, Tue, Ask), E2 = M.Run(EyeLamp, Tue, Ask), T1 = M.Run(TherLamp, Tue, Ask);
	CHECK(E1.Verdict == EVerdict::Ok && E1.Line == "city.clinic.dlamp.e.first" && E1.Sound == "mouse_clicks" && Has(E2.Line) && E2.Line != E1.Line
		&& T1.Line == "city.clinic.dlamp.t.first", "the lamps: each doctor's first words once, then the light's (%s, %s, %s)",
		E1.Line.c_str(), E2.Line.c_str(), T1.Line.c_str());

	// the save keeps the stamps, the once-lines and today's counts
	std::map<std::string, std::string> Saved;
	M.SaveState(Saved);
	FModel M2;
	M2.Load(Text, Error);
	M2.LoadState(Saved);
	CHECK(M2.HasStamp("school_hall/bust") && M2.HasStamp("store_tortes/skazka") && M2.Run(Bust, AtDate(0, 11.f, 2030, 1105, 70), Ask).Line != "city.sch.bust.first"
		&& M2.Run(EyeLamp, Tue, Ask).Line != "city.clinic.dlamp.e.first" && M2.Run(ClubPh, AtDate(3, 18.f, 2031, 1106, 71), Ask).Line != "city.rassvet.ph.first",
		"after a load the stamps stay and the once-lines are not read again");
	const FWhen NextMon = AtDate(0, 12.f, 2035, 1110, 75);
	CHECK(M2.Run(Cakes, NextMon, Ask).Verdict == EVerdict::Ok, "the next Monday's slice");
	std::map<std::string, std::string> Saved2;
	M2.SaveState(Saved2);
	FModel M3;
	M3.Load(Text, Error);
	M3.LoadState(Saved2);
	CHECK(M3.Check(Cakes, NextMon, Ask) == EVerdict::DailyDone, "saved and loaded the same day, today's slice is still eaten");
}
