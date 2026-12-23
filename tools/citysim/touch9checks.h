// Round 9 (2026-12-22, docs/audits/interior_touch_r9a_1222.md): the school classroom's nature corner and desk lamp, the
// department store's sports pieces, on the real data: each has its act and words, the fish are fed once a day and remember
// the hand, the lamp switches only itself, the table is a rally played alone, the tent is lain in, the bicycle's order book
// line comes once the stamp is there, the two sets complete and the stamps and once-lines are kept in the save.
// Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void Touch9Checks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("round 9: the school's nature corner and lamp, the store's sports pieces (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FAsk Ask;
	Ask.Money = 100;
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	// a Tuesday at 11 (the school and the store open), day 1000; the next day
	const FWhen Tue = AtDate(1, 11.f, 1000, 1015, 30), Wed = AtDate(2, 11.f, 1001, 1016, 31);

	const int Fish = M.FindThing("P-SCHOOL/class_aquarium"), Stand = M.FindThing("P-SCHOOL/class_plants"),
		Lamp = M.FindThing("P-SCHOOL/class_lamp"), Hamster = M.FindThing("P-SCHOOL/bio_hamster"), Bio = M.FindThing("P-SCHOOL/bio_plants");
	const int Table = M.FindThing("P-STORE/f1_pingpong"), Bike = M.FindThing("P-STORE/f1_show_bike"), Tent = M.FindThing("P-STORE/f1_tent");
	CHECK(Fish >= 0 && Stand >= 0 && Lamp >= 0 && Hamster >= 0 && Bio >= 0 && Table >= 0 && Bike >= 0 && Tent >= 0,
		"the six new things and the corner's old two are in the data");
	if (Fish < 0 || Stand < 0 || Lamp < 0 || Hamster < 0 || Bio < 0 || Table < 0 || Bike < 0 || Tent < 0)
	{
		return;
	}

	// the fish: the duty note first, once a day, the stamp; the next day the striped guppy knows the hand
	const FOutcome F1 = M.Run(Fish, Tue, Ask);
	CHECK(F1.Verdict == EVerdict::Ok && F1.Line == "city.sch.fish.first" && F1.Sound == "swim_bubbles" && M.HasStamp("school_nature/fish"),
		"the fish are fed: the duty pupil's note, the bubbles, the stamp (%s, %s)", F1.Line.c_str(), F1.Sound.c_str());
	CHECK(M.Check(Fish, Tue, Ask) == EVerdict::DailyDone, "one pinch a day");
	bool bKnown = false, bFirstAgain = false;
	for (long long K = 0; K < 8; ++K)
	{
		const FOutcome F = M.Run(Fish, AtDate((int)((2 + K) % 5), 11.f, 1001 + K, 1016, 31 + K), Ask);
		bKnown |= F.Line == "city.sch.fish.known";
		bFirstAgain |= F.Line == "city.sch.fish.first";
	}
	CHECK(bKnown && !bFirstAgain, "on later days the guppy waits at the ring, the duty note is not read twice");

	// the flower stand and the hamster count toward the same set, which completes and is paid once
	const FOutcome S1 = M.Run(Stand, Tue, Ask);
	CHECK(S1.Verdict == EVerdict::Ok && Has(S1.Line) && M.HasStamp("school_nature/plants") && M.Check(Stand, Tue, Ask) == EVerdict::DailyDone,
		"the class stand is watered once a day and gives the plants' stamp (%s)", S1.Line.c_str());
	M.Run(Hamster, Wed, Ask);
	CHECK(M.HasStamp("school_nature/hamster") && M.CountStamps("school_nature") == 3, "the hamster's visit completes the nature corner (%d of 3)",
		M.CountStamps("school_nature"));

	// the lamp: a light switch of 1 m (only the desk lamp, not the ceiling's globes) with the desk's words
	CHECK(FModel::SwitchRadiusCm(M.Things[(size_t)Lamp]) == 100.0, "the teacher's lamp switches only within 1 m");
	const FOutcome L1 = M.Run(Lamp, Tue, Ask), L2 = M.Run(Lamp, Tue, Ask);
	CHECK(L1.Verdict == EVerdict::Ok && L1.Line == "city.sch.lamp.note" && Has(L2.Line) && L2.Line != L1.Line,
		"the lamp: the caretaker's note once, then the exercise books under it (%s, %s)", L1.Line.c_str(), L2.Line.c_str());

	// the table-tennis table: a rally played alone, six in a row, the sports stamp on a win
	const FGameDef* G = M.GameOfThing(Table);
	CHECK(G && G->Type == EGameType::Rally && G->Vs.empty() && G->Need == 6 && G->Collect == "store_sports/pingpong" && G->SoundHit == "pingpong_ball",
		"the store's table is a rally alone (the seller serves), six in a row, its stamp on a win");

	// the bicycle: the bell and the grips; the order book's line once the stamp is there
	const FOutcome B1 = M.Run(Bike, Tue, Ask);
	CHECK(B1.Verdict == EVerdict::Ok && B1.Line == "city.ps.sbike.first" && B1.Sound == "lift_ding" && M.HasStamp("store_sports/bicycle"),
		"the bicycle: the bell, the first grip, the stamp (%s, %s)", B1.Line.c_str(), B1.Sound.c_str());
	bool bListed = false;
	for (int K = 0; K < 8; ++K)
	{
		bListed |= M.Run(Bike, Wed, Ask).Line == "city.ps.sbike.listed";
	}
	CHECK(bListed, "the seller finds the hero in his order book");

	// the tent: lain in for five minutes with the climb in
	const FOutcome T1 = M.Run(Tent, Tue, Ask);
	CHECK(T1.Verdict == EVerdict::Ok && T1.Pose == "lie" && T1.Minutes == 5 && T1.Line == "city.ps.tent.first" && M.HasStamp("store_sports/tent")
		&& FModel::SeatHeight(M.Things[(size_t)Tent], true) < 0.2f,
		"the tent: he lies on the sleeping bag, low (%s, %s, %d min)", T1.Pose.c_str(), T1.Line.c_str(), T1.Minutes);
	const FOutcome Night = M.Run(Tent, AtDate(1, 22.f, 1000, 1015, 30), Ask);
	CHECK(Night.Verdict != EVerdict::Ok || Night.bClosed, "not after the store shuts");

	// the save keeps the stamps and the once-lines
	std::map<std::string, std::string> Saved;
	M.SaveState(Saved);
	FModel M2;
	M2.Load(Text, Error);
	M2.LoadState(Saved);
	CHECK(M2.HasStamp("school_nature/fish") && M2.HasStamp("store_sports/tent") && M2.Run(Lamp, Wed, Ask).Line != "city.sch.lamp.note"
		&& M2.Run(Fish, AtDate(3, 11.f, 1020, 1020, 50), Ask).Line != "city.sch.fish.first",
		"after a load the stamps stay and the once-lines are not read again");
}
