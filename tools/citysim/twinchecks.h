// The twin-cylinder houses' second pass (P-T1H3, P-T3H1; tools/city/content/x_twin_cylinder.json) on the real data:
// Valentina's sun on the easel follows the days of the week (primed on Monday, the sea, a pale sun, the red one at the
// weekend: the same days as the dressing sets studio_sun_*), the potter's kiln keeps its firing week, the practice board
// and the potter's wheel play their scenes to the end, the hexagons' light has a line for every hour, the living drums'
// photos turn over, their notes change daily, their kettles give a tea once a day. Included by citytest.cpp (its CHECK,
// ReadFile, AtDate) after sodachecks.h (SodaChecks::Play).

inline void TwinCylinderChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the twin cylinders' studio and living drum (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	auto Day = [](int Weekday, float Hour) {
		FWhen W = AtDate(Weekday, Hour, 1000 + Weekday, 1015, 20 + Weekday);
		W.Weather = WeatherClear;
		return W;
	};
	// the sun on the easel, day by day
	const int Sun = M.FindThing("P-T1H3/studio_easel_blank");
	const char* Want[7] = { "city.twin.sun.mon.", "city.twin.sun.tue.", "city.twin.sun.tue.", "city.twin.sun.thu.", "city.twin.sun.thu.",
		"city.twin.sun.sat.", "city.twin.sun.sat." };
	int Right = 0;
	for (int D = 0; D < 7 && Sun >= 0; ++D)
	{
		const std::string L = M.NextLine(Sun, Day(D, 11.f));
		Right += Has(L) && (L.rfind(Want[D], 0) == 0 || (D == 0 && L == "city.home.tadesse.blank.3"));
	}
	CHECK(Sun >= 0 && Right == 7, "Valentina's easel says the sun's stage of each weekday (%d of 7)", Right);
	// the kiln's week: opened on Monday, cold till Friday, loaded and fired on Saturday, cooling on Sunday
	const int Kiln = M.FindThing("P-T3H1/studio_kiln");
	CHECK(Kiln >= 0 && M.NextLine(Kiln, Day(0, 12.f)) == "city.twin.kiln.mon" && M.NextLine(Kiln, Day(5, 8.f)) == "city.twin.kiln.sat.load" &&
			M.NextLine(Kiln, Day(5, 15.f)) == "city.twin.kiln.sat.fire" && M.NextLine(Kiln, Day(6, 15.f)) == "city.twin.kiln.sun" &&
			M.NextLine(Kiln, Day(2, 15.f)).rfind("city.twin.kiln.week.", 0) == 0,
		"the kiln opens on Monday, fires on Saturday, cools on Sunday");
	// the hexagons' light: a line for every hour, the night's at 23
	const int Light = M.FindThing("P-T3H1/studio_hex_light");
	int Hours = 0;
	for (int H = 0; H < 24 && Light >= 0; ++H)
	{
		Hours += Has(M.NextLine(Light, Day(2, (float)H + 0.5f)));
	}
	CHECK(Light >= 0 && M.FindThing("P-T1H3/studio_hex_light") >= 0 && Hours == 24 && M.NextLine(Light, Day(2, 23.f)) == "city.twin.light.night",
		"the hexagons' light in both studios, a line for every hour (%d)", Hours);
	// the practice board and the potter's wheel: scenes that end with their words
	FAsk Ask;
	Ask.Money = 100;
	for (const char* Id : { "P-T1H3/studio_brushes", "P-T3H1/studio_wheel_try" })
	{
		const int T = M.FindThing(Id);
		const bool bScene = T >= 0 && M.ProcNow(T, Day(3, 12.f), Ask) >= 0;
		const SodaChecks::FPlayed Good = bScene ? SodaChecks::Play(M, T, Day(3, 12.f), Ask, 2, SodaChecks::EHand::Good) : SodaChecks::FPlayed();
		const SodaChecks::FPlayed Bad = bScene ? SodaChecks::Play(M, T, Day(3, 13.f), Ask, 0, SodaChecks::EHand::Clumsy) : SodaChecks::FPlayed();
		CHECK(bScene && Good.bOver && Bad.bOver && Good.End.Result == 0 && Bad.End.Result > 0 && Has(Good.End.Line) && Has(Bad.End.Line),
			"%s: a careful hand gets the good words (%s), a clumsy one the others (%s)", Id, Good.End.Line.c_str(), Bad.End.Line.c_str());
	}
	// the living drums: photos turn over, notes change daily, the kettles give a tea once a day
	FWhen W = Day(2, 14.f);
	for (const char* Home : { "P-T1H3/living", "P-T3H1/living" })
	{
		const int Photo = M.FindThing(std::string(Home) + "_photo"), Note = M.FindThing(std::string(Home) + "_note");
		const int Kettle = M.FindThing(std::string(Home) + "_kettle");
		const std::string Front = Photo >= 0 ? M.NextLine(Photo, W) : "", Back = Photo >= 0 ? M.NextLine(Photo, W) : "";
		std::set<std::string> Week;
		for (int K = 0; K < 5 && Note >= 0; ++K)
		{
			FWhen D = W;
			D.Day = W.Day + 1 + K;
			D.Since = W.Since + 1 + K;
			D.Weekday = (W.Weekday + 1 + K) % 7;
			Week.insert(M.NextLine(Note, D));
		}
		const FAct* KA = Kettle >= 0 ? M.ActOf(Kettle) : nullptr;
		CHECK(Has(Front) && Has(Back) && Front != Back && Week.size() == 5 && KA && KA->Daily == 1 && KA->Give.size() == 1 &&
				KA->Give[0].first == "tea" && Has(M.NextLine(Kettle, W)) && M.FindThing(std::string(Home) + "_wardrobe") >= 0 &&
				M.FindThing(std::string(Home) + "_bed") >= 0,
			"%s: the photo's front and back (%s, %s), a note a day (%d in 5), a kettle with a tea once a day", Home, Front.c_str(),
			Back.c_str(), (int)Week.size());
	}
	// the Sunday sun: the Tadesses' wardrobe hides the suns, the kettle is Hamish's
	const int Ward = M.FindThing("P-T1H3/living_wardrobe");
	CHECK(Ward >= 0 && M.NextLine(Ward, W).rfind("city.twin.wardrobe.t.", 0) == 0, "the Tadesses' wardrobe hides the saved suns");
}
