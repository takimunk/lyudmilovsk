// The cobogo house's third pass on the real data (tools/city/content/x_p_t1h2.json): Holm's chronometer is wound once a
// day and its log follows the weather, the bird bath needs water from the tap, the ship's bell rings eight bells at noon and
// is only touched at night, the shade under the pilotis moves with the hour, five neighbours' doors have their words.
// Included by citytest.cpp (its CHECK, ReadFile).

inline void CobogoChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the cobogo house: chronometer, bird bath, bell, shade, doors (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 10.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	auto Lines = [&M](int Thing, const FWhen& When, int N) {
		std::set<std::string> S;
		for (int K = 0; K < N; ++K)
		{
			S.insert(M.NextLine(Thing, When));
		}
		return S;
	};
	// the chronometer: once a day, the log line of the day's weather
	const int Chrono = M.FindThing("P-T1H2/flat_chronometer");
	const FAct* CA = Chrono >= 0 ? M.ActOf(Chrono) : nullptr;
	CHECK(CA && CA->Daily == 1 && CA->Lines.size() >= 7, "Holm's chronometer is wound once a day");
	FWhen Rain = W;
	Rain.Weather = WeatherRain;
	const std::set<std::string> RainLog = Chrono >= 0 ? Lines(Chrono, Rain, 4) : std::set<std::string>();
	const std::set<std::string> ClearLog = Chrono >= 0 ? Lines(Chrono, W, 6) : std::set<std::string>();
	CHECK(RainLog.count("city.t1h2.chrono.rain") && !RainLog.count("city.t1h2.chrono.clear") && ClearLog.count("city.t1h2.chrono.clear")
			&& !ClearLog.count("city.t1h2.chrono.rain") && Has("city.t1h2.chrono.rain"),
		"the watch log follows the weather (rain on a rainy day, clear on a clear one)");
	// the bird bath: no water, no bath
	const int Bath = M.FindThing("P-T1H2/garden_birdbath");
	int Water = 0;
	FAsk Ask;
	Ask.Money = 100;
	Ask.ItemCount = [&Water](const std::string& Item) { return Item == "water" ? Water : 0; };
	const EVerdict Dry = Bath >= 0 ? M.Check(Bath, W, Ask) : EVerdict::Ok;
	Water = 1;
	const EVerdict Wet = Bath >= 0 ? M.Check(Bath, W, Ask) : EVerdict::NeedsItem;
	CHECK(Bath >= 0 && Dry == EVerdict::NeedsItem && Wet == EVerdict::Ok, "the bird bath needs water from the tap");
	const int Tap = M.FindThing("P-T1H2/garden_tap");
	const FAct* TA = Tap >= 0 ? M.ActOf(Tap) : nullptr;
	CHECK(TA && TA->Give.size() == 1 && TA->Give[0].first == "water", "and the garden's tap gives it");
	// the bell: eight bells at noon, only a finger on the clapper at night
	const int Bell = M.FindThing("P-T1H2/stair_bell");
	FWhen Noon = W, Night = W;
	Noon.Hour = 12.5f;
	Night.Hour = 23.f;
	const std::set<std::string> AtNoon = Bell >= 0 ? Lines(Bell, Noon, 3) : std::set<std::string>();
	const std::set<std::string> AtNight = Bell >= 0 ? Lines(Bell, Night, 3) : std::set<std::string>();
	CHECK(AtNoon.count("city.t1h2.bell.noon") && AtNight.size() == 1 && AtNight.count("city.t1h2.bell.n"), "the bell: eight bells at noon, silent at night");
	// the shade moves with the hour
	const int Shade = M.FindThing("P-T1H2/garden_shade");
	FWhen Morning = W, After = W;
	Morning.Hour = 7.f;
	After.Hour = 15.f;
	CHECK(Shade >= 0 && M.NextLine(Shade, Morning) == "city.t1h2.shade.m" && M.NextLine(Shade, After) == "city.t1h2.shade.a",
		"the screen's shadow: long in the morning, on the pilotis in the afternoon");
	// the neighbours' doors
	int Doors = 0;
	for (const char* Id : { "P-T1H2/door_0_03", "P-T1H2/door_1_02", "P-T1H2/door_2_01", "P-T1H2/door_2_04", "P-T1H2/door_3_02" })
	{
		const int D = M.FindThing(Id);
		const FAct* A = D >= 0 ? M.ActOf(D) : nullptr;
		Doors += A && A->Lines.size() == 4 && Has(M.NextLine(D, W)) ? 1 : 0;
	}
	CHECK(Doors == 5, "five neighbours' doors on the gallery, each with a plate and three times of day (%d)", Doors);
}
