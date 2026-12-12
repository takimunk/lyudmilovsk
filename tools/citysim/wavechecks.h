// The Wave Tower's house (P-WAVE, docs/city_interiors.md "A tower's landings by the lift") on the real data: the middle
// core's lift stops at the lobby, three landings and the roof, every stop a chooser of the other four; each neighbour's
// door reads its plate first and then the sound of the hour; Malgorzata's heating pipe answers by the hour (Ruta at school
// in the morning, coming down in the afternoon, not at night). Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void WaveHouseChecks(const std::string& Path)
{
	std::string Text, Error;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the wave tower's landings, doors and the pipe telegraph (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	int Lifts = 0, Choosers = 0;
	for (const char* Id : { "lift_g", "lift_5", "lift_7", "lift_8", "lift_9", "lift_roof" })
	{
		const int L = M.FindThing(std::string("P-WAVE/") + Id);
		Lifts += L >= 0 && M.IsLift(L) ? 1 : 0;
		Choosers += L >= 0 && M.Things[(size_t)L].Floors.size() == 5 ? 1 : 0;
	}
	CHECK(Lifts == 6 && Choosers == 6, "six lift stops, each a chooser of the other five (%d, %d)", Lifts, Choosers);
	auto Day = [](int Since, float Hour) { return AtDate((int)(Since - 10) % 7, Hour, 3000 + Since, 0, Since); };
	int Doors = 0, Good = 0;
	for (const char* Fid : { "5_04", "5_05", "7_04", "9_05", "9_06" })
	{
		const int D = M.FindThing(std::string("P-WAVE/door_") + Fid);
		if (D < 0)
		{
			continue;
		}
		++Doors;
		const FWhen W = Day(13, 20.5f);
		const std::string Plate = M.NextLine(D, W), Hour = M.NextLine(D, W);
		Good += Plate.size() > 2 && Plate.compare(Plate.size() - 2, 2, ".1") == 0 && Hour != Plate && !Hour.empty() ? 1 : 0;
	}
	CHECK(Doors == 5 && Good == 5, "five neighbours' doors, each reads its plate and then the hour (%d of %d)", Good, Doors);
	const int Pipe = M.FindThing("P-WAVE/mv_pipe"), Net = M.FindThing("P-WAVE/mv_net");
	if (Pipe < 0 || Net < 0)
	{
		CHECK(false, "Malgorzata's pipe and net are there");
		return;
	}
	FAsk Ask;
	Ask.Money = 0;
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	const FOutcome School = M.Run(Pipe, Day(12, 10.f), Ask), After = M.Run(Pipe, Day(12, 15.f), Ask);
	const FOutcome Night = M.Run(Pipe, Day(12, 23.f), Ask), Sat = M.Run(Pipe, Day(15, 11.f), Ask);
	CHECK(School.bClosed && School.Line == "city.wave.mv.pipe.s" && !After.bClosed && After.Line == "city.wave.mv.pipe.a"
		&& Night.bClosed && Night.Line == "city.wave.mv.pipe.n" && Sat.bClosed && Sat.Line == "city.wave.mv.pipe.w",
		"the pipe answers only after two; words of their own while Ruta is at school, asleep at weekends and at night (%s, %s, %s, %s)",
		School.Line.c_str(), After.Line.c_str(), Night.Line.c_str(), Sat.Line.c_str());
	CHECK(!M.NextLine(Net, Day(12, 10.f)).empty(), "the net on the frame has words");
	// flat 8-04 above: the same riser answers by day and keeps quiet at night; the oilskins are wet after a sea day
	// and dry on Sunday; the smoker only in the evening
	const int Up = M.FindThing("P-WAVE/rh_pipe"), Oil = M.FindThing("P-WAVE/rh_oilskins"), Smoke = M.FindThing("P-WAVE/rh_smoker");
	if (Up < 0 || Oil < 0 || Smoke < 0)
	{
		CHECK(false, "Rohan's pipe, oilskins and smoker are there");
		return;
	}
	const FOutcome UpDay = M.Run(Up, Day(12, 15.f), Ask), UpNight = M.Run(Up, Day(12, 23.f), Ask);
	CHECK(!UpDay.bClosed && UpDay.Line.rfind("city.wave.rh.pipe.", 0) == 0 && UpDay.Line != "city.wave.rh.pipe.m" && UpNight.bClosed && UpNight.Line == "city.wave.rh.pipe.n",
		"the riser in 8-04 answers three knocks by day, silence at night (%s, %s)", UpDay.Line.c_str(), UpNight.Line.c_str());
	const FOutcome Wet = M.Run(Oil, Day(12, 17.f), Ask), Dry = M.Run(Oil, Day(16, 17.f), Ask);
	CHECK(Wet.Line == "city.wave.rh.oil.wet" && Dry.Line == "city.wave.rh.oil.sun",
		"the oilskins are wet after a sea day and dry on Sunday (%s, %s)", Wet.Line.c_str(), Dry.Line.c_str());
	const FOutcome Noon = M.Run(Smoke, Day(12, 11.f), Ask), Eve = M.Run(Smoke, Day(12, 18.f), Ask);
	CHECK(Noon.bClosed && !Eve.bClosed, "the smoker is lit only in the evening (%s, %s)", Noon.Line.c_str(), Eve.Line.c_str());
}
