// The curved slab on V-pilotis (P-T4H1, docs/city_interiors.md "Shut doors of real neighbours" and "Small jobs") on the
// real data: the caretaker's repair round pays once a day in the morning and is words only after one, the rain pays more;
// the repair book turns a page a day; Okada's easel shows the canvas of the weekday; each neighbour's door reads its plate
// first and then the sound of the hour. Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void PilotisChecks(const std::string& Path)
{
	std::string Text, Error;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the curved slab's caretaker, doors and easel (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	const int Tools = M.FindThing("P-T4H1/caretaker_tools"), Log = M.FindThing("P-T4H1/caretaker_logbook");
	const int Easel = M.FindThing("P-T4H1/flat_easel");
	if (Tools < 0 || Log < 0 || Easel < 0)
	{
		CHECK(false, "the caretaker's tool wall, repair book and Okada's easel are there");
		return;
	}
	FAsk Ask;
	Ask.Money = 0;
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	// Monday (weekday 0) is day 10 since the game began; weather bits: rain 1, wet 64, clear 32, dry 128
	auto Day = [](int Since, float Hour, int Wx) { FWhen W = AtDate((int)(Since - 10) % 7, Hour, 3000 + Since, 0, Since); W.Weather = (uint8_t)Wx; return W; };
	const int Dry = 128 | 32, Rain = 1 | 64;
	const FOutcome R1 = M.Run(Tools, Day(10, 10.f, Dry), Ask);
	CHECK(R1.Verdict == EVerdict::Ok && !R1.bClosed && R1.Pay == 15 && R1.Line == "city.t4h1.round.mon",
		"Monday morning: the round with Toivo pays 15 (%d, %s)", R1.Pay, R1.Line.c_str());
	const FOutcome R2 = M.Run(Tools, Day(10, 11.f, Dry), Ask);
	CHECK(R2.Pay == 0, "once a day: the second round that morning pays nothing (%d)", R2.Pay);
	const FOutcome R3 = M.Run(Tools, Day(11, 15.f, Dry), Ask);
	CHECK(R3.bClosed && R3.Pay == 0 && R3.Line.rfind("city.t4h1.round.closed.", 0) == 0, "after one: the tool wall's words, unpaid (%s)", R3.Line.c_str());
	const FOutcome R4 = M.Run(Tools, Day(12, 9.5f, Rain), Ask);
	CHECK(R4.Pay == 20 && R4.Line == "city.t4h1.round.rain", "in the rain the buckets pay 20 (%d, %s)", R4.Pay, R4.Line.c_str());
	CHECK(M.Run(Tools, Day(16, 10.f, Dry), Ask).bClosed, "not on Sundays (Toivo's day off)");
	CHECK(M.NextLine(Log, Day(10, 12.f, Dry)) == "city.t4h1.log.mon" && M.NextLine(Log, Day(11, 12.f, Dry)) == "city.t4h1.log.tue",
		"the repair book shows Monday's page on Monday and Tuesday's on Tuesday");
	CHECK(M.NextLine(Easel, Day(17, 12.f, Dry)) == "city.t4h1.canvas.mon" && M.NextLine(Easel, Day(23, 12.f, Dry)) == "city.t4h1.canvas.sun",
		"Okada's easel: a blank canvas on Monday, the finished night sea on Sunday");
	int Doors = 0, Good = 0;
	for (const char* Fid : { "1_02", "1_03", "2_05", "3_02", "4_01" })
	{
		const int D = M.FindThing(std::string("P-T4H1/door_") + Fid);
		if (D < 0)
		{
			continue;
		}
		++Doors;
		const FWhen W = Day(13, 21.5f, Dry);
		const std::string Plate = M.NextLine(D, W), Hour = M.NextLine(D, W);
		Good += Plate.size() > 2 && Plate.compare(Plate.size() - 2, 2, ".1") == 0 && Hour != Plate && !Hour.empty() ? 1 : 0;
	}
	CHECK(Doors == 5 && Good == 5, "five neighbours' doors, each reads its plate and then the hour (%d of %d)", Good, Doors);
}
