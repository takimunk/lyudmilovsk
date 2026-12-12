// The Santos home (P-T1H5, tools/city/content/x_p_t1h5.json, docs/city_interiors.md "The Santos home") on the real data:
// the evening express runs only 18-21 and says why not otherwise, the hopscotch is a game against Santiago three times a
// day and rests at night, the drawing on the children's wall follows the dressing's weekly round, the table, the bags
// and the neighbours' plates follow the clock, the railway log knows the hero drove the express, the kettle gives tea
// once a day. Included by citytest.cpp (its CHECK, ReadFile).

inline void SantosChecks(const std::string& Path)
{
	std::string Text, Error;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the Santos home (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	const int Signal = M.FindThing("P-T1H5/loft_signal"), Chalk = M.FindThing("P-T1H5/garden_chalk");
	const int Drawing = M.FindThing("P-T1H5/kids_drawing"), Table = M.FindThing("P-T1H5/kitchen_table");
	const int Bags = M.FindThing("P-T1H5/hall_bags"), Log = M.FindThing("P-T1H5/loft_trainlog");
	const int Kettle = M.FindThing("P-T1H5/kitchen_kettle"), Plate = M.FindThing("P-T1H5/plate_4");
	if (Signal < 0 || Chalk < 0 || Drawing < 0 || Table < 0 || Bags < 0 || Log < 0 || Kettle < 0 || Plate < 0)
	{
		CHECK(false, "the Santos things are there");
		return;
	}
	FWhen W;
	W.Day = 2000;
	W.Since = 5;
	W.Hour = 15.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	FAsk Ask;
	// the evening express: shut at three with Timo's words, runs at seven and reports its target
	const FOutcome Early = M.Run(Signal, W, Ask);
	FWhen Eve = W;
	Eve.Hour = 19.f;
	CHECK(Early.bClosed && Early.Line.find("city.t1h5.express.closed.") == 0, "the express is not running at 15:00 (%s)", Early.Line.c_str());
	CHECK(!M.HasDone("t1h5_express"), "the log does not know of a run yet");
	std::set<std::string> Before;
	for (int K = 0; K < 3; ++K)
	{
		Before.insert(M.NextLine(Log, Eve));
	}
	const FOutcome Run = M.Run(Signal, Eve, Ask);
	CHECK(Run.Verdict == EVerdict::Ok && !Run.bClosed && Run.Target == "t1h5_express" && Run.Line.find("city.t1h5.express.") == 0,
		"at 19:00 the express runs (%s)", Run.Line.c_str());
	std::set<std::string> After;
	for (int K = 0; K < 3; ++K)
	{
		After.insert(M.NextLine(Log, Eve));
	}
	CHECK(!Before.count("city.t1h5.log.mine") && After.count("city.t1h5.log.mine"), "the railway log has the hero's entry only after the run");
	// the hopscotch: a game with Santiago three times a day, then the chalk's own words; shut at night with words
	int Games = 0;
	for (int K = 0; K < 4; ++K)
	{
		Games += M.Run(Chalk, W, Ask).Game >= 0 ? 1 : 0;
	}
	FWhen Night = W;
	Night.Hour = 22.f;
	const FOutcome Dark = M.Run(Chalk, Night, Ask);
	CHECK(Games == 3 && Dark.bClosed && Dark.Line == "city.t1h5.chalk.closed.1", "hopscotch: %d games of 4 tries, words at 22:00 (%s)", Games,
		Dark.Line.c_str());
	const FAct* CA = M.ActOf(Chalk);
	bool bSantiago = false;
	for (const FRegular& R : M.Regulars)
	{
		bSantiago = bSantiago || (R.Id == "santiago" && std::find(R.Plays.begin(), R.Plays.end(), "hopscotch") != R.Plays.end());
	}
	bSantiago = bSantiago && CA && CA->Game >= 0;
	CHECK(bSantiago, "Santiago Hakobyan plays hopscotch at the Santos'");
	// the drawing of the week: the dressing's phase (28, 7k, 7k+7) shows kids_<2, 3, 0, 1>
	const char* Week[4] = { "city.t1h5.drawing.2", "city.t1h5.drawing.3", "city.t1h5.drawing.0", "city.t1h5.drawing.1" };
	int Right = 0;
	for (int S = 0; S < 56; ++S)
	{
		FWhen D = W;
		D.Since = S;
		D.Day = W.Day + S;
		Right += M.NextLine(Drawing, D) == Week[(S % 28) / 7] ? 1 : 0;
	}
	CHECK(Right == 56, "the drawing's words follow the drawing on the wall (%d of 56 days)", Right);
	// the table: laid for dinner only in the evening; the bags: by the door after school, gone during it
	bool bDinnerEve = false, bDinnerNight = false;
	FWhen Late = W;
	Late.Hour = 3.f;
	for (int K = 0; K < 4; ++K)
	{
		bDinnerEve = bDinnerEve || M.NextLine(Table, Eve) == "city.t1h5.table.d";
		bDinnerNight = bDinnerNight || M.NextLine(Table, Late) == "city.t1h5.table.d";
	}
	CHECK(bDinnerEve && !bDinnerNight, "the table is laid for five at 19:00 and not at 3:00");
	FWhen School = W, Sat = W;
	School.Hour = 10.f;
	Sat.Hour = 10.f;
	Sat.Weekday = 5;
	CHECK(M.NextLine(Bags, School) == "city.t1h5.bags.school" && M.NextLine(Bags, Sat) == "city.t1h5.bags.weekend",
		"the school bags are gone at 10:00: to school on Wednesday, to the sea on Saturday");
	// the Hakobyans' door: the keys at work time on a Wednesday, the day off on a Monday
	std::set<std::string> Wed, Mon;
	FWhen Monday = School;
	Monday.Weekday = 0;
	for (int K = 0; K < 3; ++K)
	{
		Wed.insert(M.NextLine(Plate, School));
	}
	for (int K = 0; K < 3; ++K)
	{
		Mon.insert(M.NextLine(Plate, Monday));
	}
	CHECK(Wed.count("city.t1h5.plate.hakobyan.d") && !Wed.count("city.t1h5.plate.hakobyan.off") && Mon.count("city.t1h5.plate.hakobyan.off"),
		"behind the Hakobyans' door: Chinedu at the hire shop Wednesday, at home Monday");
	const FAct* KA = M.ActOf(Kettle);
	CHECK(KA && KA->Daily == 1 && KA->Give.size() == 1 && KA->Give[0].first == "tea", "the Santos kettle gives a tea once a day");
}
