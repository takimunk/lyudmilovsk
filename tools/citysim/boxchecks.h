// The stacked boxes (P-T3H2, blender/city/buildings/stacked_boxes.py round 3, tools/city/content/x_p_t3h2.json) on the real
// data: the shut doors of the neighbours sound by the hour (Akosua's kettle at dawn, her quiet at night), the roof garden's
// beds give what they ripen once a day, the deck chair looks at the sunrise, the children's chalk gives its stamp, and the
// tomato for the neighbour is knocked at the right door. Included by citytest.cpp (its CHECK, ReadFile).

inline void StackedBoxesChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the stacked boxes: doors, the roof garden, the chalk (real data)\n");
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
	// every named door answers with its plate and a sound of the hour, all with words
	int Doors = 0;
	for (const char* Id : { "P-T3H2/door_3_04", "P-T3H2/door_2_05", "P-T3H2/door_3_06", "P-T3H2/door_1_17", "P-T3H2/door_4_10" })
	{
		const int T = M.FindThing(Id);
		const FAct* A = T >= 0 ? M.ActOf(T) : nullptr;
		if (!A)
		{
			CHECK(false, "%s is there with an act", Id);
			continue;
		}
		std::set<std::string> Seen;
		for (const float H : { 6.f, 11.f, 16.f, 20.f, 23.f })
		{
			FWhen At = W;
			At.Hour = H;
			for (int K = 0; K < 2; ++K)
			{
				Seen.insert(M.NextLine(T, At));
			}
		}
		bool bAll = Seen.size() >= 4;
		for (const std::string& L : Seen)
		{
			bAll = bAll && Has(L);
		}
		Doors += bAll ? 1 : 0;
	}
	CHECK(Doors == 5, "five shut doors read their plate and sound different by the hour (%d)", Doors);
	// Akosua next door: her kettle at dawn, quiet at night
	const int Ak = M.FindThing("P-T3H2/door_3_04");
	std::set<std::string> Dawn, Night;
	FWhen N = W;
	N.Hour = 23.f;
	for (int K = 0; K < 2 && Ak >= 0; ++K)
	{
		Dawn.insert(M.NextLine(Ak, W));
		Night.insert(M.NextLine(Ak, N));
	}
	CHECK(Dawn.count("city.t3.d304.m") && !Dawn.count("city.t3.d304.n") && Night.count("city.t3.d304.n") && !Night.count("city.t3.d304.m"),
		"Akosua's door: the kettle at dawn, quiet at night");
	// the beds give what they ripen, once a day
	const int Tom = M.FindThing("P-T3H2/rg_tomatoes"), Sun = M.FindThing("P-T3H2/rg_sunflowers");
	const FAct* TA = Tom >= 0 ? M.ActOf(Tom) : nullptr;
	const FAct* SA = Sun >= 0 ? M.ActOf(Sun) : nullptr;
	CHECK(TA && TA->Daily == 1 && TA->Give.size() == 1 && TA->Give[0].first == "tomatoes" && TA->Target == "t3_tomatoes",
		"watering the tomatoes gives a tomato once a day (and still counts for the quests)");
	CHECK(SA && SA->Daily == 1 && SA->Give.size() == 1 && SA->Give[0].first == "seeds_sunflower", "the sunflowers give their seeds once a day");
	// the deck chair faces the sunrise
	const int Dc = M.FindThing("P-T3H2/rg_deckchair");
	CHECK(Dc >= 0 && M.NextLine(Dc, W) == "city.t3.dchair.sun", "at six the deck chair looks at the sunrise");
	// the chalk gives its stamp of the stair-streets
	const int Ch = M.FindThing("P-T3H2/c2_chalk");
	const FAct* CA = Ch >= 0 ? M.ActOf(Ch) : nullptr;
	CHECK(CA && CA->Collect == "t3_canyon/chalk" && Has(M.NextLine(Ch, W)), "the children's chalk gives the stamp t3_canyon/chalk");
	// the garden tap is the quest's first step
	const int Tap = M.FindThing("P-T3H2/rg_tap");
	const FAct* GA = Tap >= 0 ? M.ActOf(Tap) : nullptr;
	CHECK(GA && GA->Target == "t3_gtap" && Has(M.NextLine(Tap, W)), "the roof garden's tap fills the can (do t3_gtap)");
}
