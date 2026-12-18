// Things to open and pick up in the homes (docs/city_interiors.md "Things to open and pick up") on the real data: wardrobes
// and cupboards say what is inside, the kettle gives tea once a day, each home's photo is picked up and then turned over
// (its back is the second line), the note on the kitchen table is the same all day and another the next day. Included by
// citytest.cpp (its CHECK, ReadFile).

inline void HomeTouchChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("things to open and pick up in the homes (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	int Wardrobes = 0, Cupboards = 0, Photos = 0, Notes = 0, Silent = 0;
	for (int I = 0; I < (int)M.Things.size(); ++I)
	{
		const std::string What = M.Things[(size_t)I].Prop("what");
		const FAct* A = M.ActOf(I);
		if (What == "wardrobe" || What == "cupboard" || What == "photo" || What == "note")
		{
			Wardrobes += What == "wardrobe";
			Cupboards += What == "cupboard";
			Photos += What == "photo";
			Notes += What == "note";
			Silent += A && !A->Lines.empty() ? 0 : 1;
		}
	}
	CHECK(Wardrobes >= 3 && Cupboards >= 4 && Photos >= 4 && Notes >= 4 && Silent == 0,
		"%d wardrobes, %d cupboards, %d photos, %d notes in the homes, each with its lines (%d without)", Wardrobes, Cupboards, Photos, Notes, Silent);
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 14.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	for (const char* Home : { "P-T1H2/flat", "P-T4H1/flat", "P-SERPENTINE/bauer", "P-UNITE/tul", "P-T3H2/sol", "P-SERPENTINE/pem" })
	{
		const int Photo = M.FindThing(std::string(Home) + "_photo");
		const int Note = M.FindThing(std::string(Home) + "_note");
		if (Photo < 0 || Note < 0)
		{
			CHECK(false, "%s has a photo and a note", Home);
			continue;
		}
		// the photo: picked up (the front), turned over (the back), then the front again
		const std::string Front = M.NextLine(Photo, W), Back = M.NextLine(Photo, W), Again = M.NextLine(Photo, W);
		CHECK(Has(Front) && Has(Back) && Front != Back && Again == Front && Back.find(".2") == Back.size() - 2,
			"%s: the photo's front, then its back, then the front again (%s, %s)", Home, Front.c_str(), Back.c_str());
		// the note: one all day, another tomorrow, five different ones in five days
		const std::string Today = M.NextLine(Note, W), Still = M.NextLine(Note, W);
		std::set<std::string> Week;
		FWhen D = W;
		for (int K = 0; K < 5; ++K)
		{
			D.Day = W.Day + 1 + K;
			D.Since = W.Since + 1 + K;
			D.Weekday = (W.Weekday + 1 + K) % 7;
			Week.insert(M.NextLine(Note, D));
		}
		CHECK(Has(Today) && Today == Still && Week.size() == 5, "%s: the note is the same all day (%s) and another each day (%d in 5 days)", Home,
			Today.c_str(), (int)Week.size());
	}
	// the kettle where there was none: tea, once a day
	const int Kettle = M.FindThing("P-T4H1/flat_kettle");
	const FAct* KA = Kettle >= 0 ? M.ActOf(Kettle) : nullptr;
	CHECK(KA && KA->Daily == 1 && KA->Give.size() == 1 && KA->Give[0].first == "tea", "Lev Markovich's kettle gives a tea once a day");
	// the wardrobe's words follow the weather: a cold day finds the winter coat at the front
	const int Wardrobe = M.FindThing("P-SERPENTINE/bauer_wardrobe");
	FWhen Cold = W;
	Cold.Weather = WeatherCold;
	CHECK(Wardrobe >= 0 && M.NextLine(Wardrobe, Cold) == "city.wardrobe.cold.1", "on a cold day the wardrobe opens on the winter coat");
	// the Pembertons' tank (P-SERPENTINE 1-19): fed once a day, other words at night, the kettle's tea, Bosun's quest act
	const int Feed = M.FindThing("P-SERPENTINE/pem_feed");
	const FAct* FA = Feed >= 0 ? M.ActOf(Feed) : nullptr;
	FWhen Night = W;
	Night.Hour = 20.f;
	const std::string FeedDay = Feed >= 0 ? M.NextLine(Feed, W) : "", FeedNight = Feed >= 0 ? M.NextLine(Feed, Night) : "";
	CHECK(FA && FA->Daily == 1 && Has(FeedDay) && FeedNight == "city.sp.p.feed.night" && FeedDay != FeedNight,
		"the Pembertons' fish are fed once a day, and not in the evening (%s / %s)", FeedDay.c_str(), FeedNight.c_str());
	const int PemKettle = M.FindThing("P-SERPENTINE/pem_kettle");
	const FAct* PK = PemKettle >= 0 ? M.ActOf(PemKettle) : nullptr;
	CHECK(PK && PK->Daily == 1 && PK->Give.size() == 1 && PK->Give[0].first == "tea" && M.NextLine(PemKettle, W).find("city.sp.p.tea.") == 0,
		"Zhanar's kettle gives a tea once a day, with her own words");
	const int Bosun = M.FindThing("P-SERPENTINE/pem_bosun"), Tin = M.FindThing("P-SERPENTINE/pem_tin");
	CHECK(Bosun >= 0 && Tin >= 0 && Has(M.NextLine(Bosun, W)) && Has(M.NextLine(Tin, W)), "Bosun's cave and the empty tin have their words");
}

// The same things in the club rooms and the sanatorium (tools/city/content/x_room_touch.json): the radio amateurs' and
// the model makers' kettles give a tea once a day, the dance, glider and guest photos turn over, the radio club's, the
// reading room's and the sanatorium guest's notes change each day.
inline void RoomTouchChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("things to pick up in the club rooms and the sanatorium (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 14.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	for (const char* Id : { "P-CLUB2/dance_photo", "P-CLUB3/workshop_photo", "P-SANATORIUM/guest_photo" })
	{
		const int Photo = M.FindThing(Id);
		if (Photo < 0)
		{
			CHECK(false, "%s is there", Id);
			continue;
		}
		const std::string Front = M.NextLine(Photo, W), Back = M.NextLine(Photo, W), Again = M.NextLine(Photo, W);
		CHECK(Has(Front) && Has(Back) && Front != Back && Again == Front && Front.find("city.room_photo.") == 0,
			"%s: the front, then the back, then the front again (%s, %s)", Id, Front.c_str(), Back.c_str());
	}
	for (const char* Id : { "P-CLUB2/radio_note", "P-CLUB3/cart_note", "P-SANATORIUM/guest_note" })
	{
		const int Note = M.FindThing(Id);
		if (Note < 0)
		{
			CHECK(false, "%s is there", Id);
			continue;
		}
		const std::string Today = M.NextLine(Note, W), Still = M.NextLine(Note, W);
		std::set<std::string> Week;
		FWhen D = W;
		for (int K = 0; K < 5; ++K)
		{
			D.Day = W.Day + 1 + K;
			D.Since = W.Since + 1 + K;
			D.Weekday = (W.Weekday + 1 + K) % 7;
			Week.insert(M.NextLine(Note, D));
		}
		CHECK(Has(Today) && Today == Still && Week.size() == 5 && Today.find("city.room_note.") == 0,
			"%s: one note all day (%s), another each day (%d in 5 days)", Id, Today.c_str(), (int)Week.size());
	}
	for (const char* Id : { "P-CLUB2/radio_kettle", "P-CLUB3/workshop_kettle" })
	{
		const int Kettle = M.FindThing(Id);
		const FAct* A = Kettle >= 0 ? M.ActOf(Kettle) : nullptr;
		CHECK(A && A->Daily == 1 && A->Give.size() == 1 && A->Give[0].first == "tea" && Has(Kettle >= 0 ? M.NextLine(Kettle, W) : ""),
			"%s gives a tea once a day, with its own words", Id);
	}
	// the radio club's kettle at night: someone was on the air until midnight
	FWhen Night = W;
	Night.Hour = 23.5f;
	const int RK = M.FindThing("P-CLUB2/radio_kettle");
	CHECK(RK >= 0 && M.NextLine(RK, Night) == "city.room_kettle.radio.night.1", "at night the radio club's kettle is still warm");
}

// The Duboviks' deep cube (P-T2H1, cube_houses DEEP: x_p_t2h1.json): the steep stair in the pillar links the street room
// and the hatch in the living floor both ways; the kettle gives a tea once a day (its whistle off at night); the note on the
// worktop changes each day; the photo turns over; the snail and the telescope answer the weather and the hour.
inline void CubeHomeChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the deep cube house (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 14.f;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	const int Up = M.FindThing("P-T2H1/stair_g"), Down = M.FindThing("P-T2H1/stair_living");
	CHECK(M.IsLift(Up) && M.IsLift(Down) && M.Things[(size_t)Up].Floors[0].To == Down && M.Things[(size_t)Down].Floors[0].To == Up
		&& M.LiftReturns(Up, Down) && M.LiftReturns(Down, Up), "the steep stair: up from the street room to the hatch and back down");
	int Deep = 0;
	for (int I = 0; I < (int)M.Things.size(); ++I)
	{
		const FThing& T = M.Things[(size_t)I];
		Deep += T.Id.rfind("P-T2H1/cu_", 0) == 0 && M.ActOf(I) != nullptr;
	}
	CHECK(Deep >= 40, "the cube's own things each have an act (%d)", Deep);
	const int Kettle = M.FindThing("P-T2H1/cu_d_kettle");
	const FAct* KA = Kettle >= 0 ? M.ActOf(Kettle) : nullptr;
	FWhen Night = W;
	Night.Hour = 23.5f;
	const std::string AtNight = M.NextLine(Kettle, Night);
	CHECK(KA && KA->Daily == 1 && KA->Give.size() == 1 && KA->Give[0].first == "tea" && AtNight == "city.t2.tea.night"
		&& Has(M.NextLine(Kettle, W)), "the whistling kettle: a tea once a day, its whistle off at night (%s)", AtNight.c_str());
	const int Note = M.FindThing("P-T2H1/cu_d_note");
	std::set<std::string> Week;
	FWhen D = W;
	for (int K = 0; K < 7; ++K)
	{
		D.Day = W.Day + K;
		D.Since = W.Since + K;
		D.Weekday = (W.Weekday + K) % 7;
		Week.insert(M.NextLine(Note, D));
	}
	CHECK(Note >= 0 && M.NextLine(Note, W) == M.NextLine(Note, W) && Week.size() >= 5, "the note on the worktop: one all day, another each day (%d in 7 days)",
		(int)Week.size());
	const int Photo = M.FindThing("P-T2H1/cu_d_photo");
	const std::string Front = M.NextLine(Photo, W), Back = M.NextLine(Photo, W);
	CHECK(Photo >= 0 && Has(Front) && Has(Back) && Front != Back, "the photo on the bedside table turns over (%s, %s)", Front.c_str(), Back.c_str());
	FWhen Rain = W;
	Rain.Weather = WeatherRain;
	const int Snail = M.FindThing("P-T2H1/cu_d_snail"), Scope = M.FindThing("P-T2H1/cu_d_scope");
	CHECK(Snail >= 0 && M.NextLine(Snail, Rain) == "city.t2.snail.rain", "Lift the snail comes alive in the rain");
	CHECK(Scope >= 0 && M.NextLine(Scope, W) == "city.t2.scope.day", "by day Ananya's telescope has its cap on");
}

// The unite block's third pass (P-UNITE, docs/city_backlog.md P2): the lap on the roof tells the clock, the paddling pool is
// shut out of its season with its own winter words, the loungers lie, the laundry's folding gives a sweet once a day, the post
// window sells stamps and is shut on Sundays, Priya's desk shows her parcel notice first and her letters after, and the quest's
// three steps (desk, post window, the red napkin) are each made by a thing of the block.
inline void UniteChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the unite block's laundry, post window, duplex and roof (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.Hour = 8.f;
	W.Weekday = 2;
	W.MonthDay = 715;
	W.Weather = WeatherClear;
	// the lap: in the morning the clock's lap is among the lines, at night the night lap; every one is a string
	const int Track = M.FindThing("P-UNITE/roof_track");
	const std::string L1 = M.NextLine(Track, W), L2 = M.NextLine(Track, W);
	FWhen Night = W;
	Night.Hour = 23.f;
	const std::string N1 = M.NextLine(Track, Night), N2 = M.NextLine(Track, Night);
	CHECK(Track >= 0 && Has(L1) && Has(L2) && (L1 == "city.un.lap.1" || L2 == "city.un.lap.1") && (N1 == "city.un.lap.4" || N2 == "city.un.lap.4"),
		"the roof lap tells the time by the clock, morning and night (%s, %s / %s, %s)", L1.c_str(), L2.c_str(), N1.c_str(), N2.c_str());
	// the paddling pool: open in July, out of season in January with the winter words
	const int Pool = M.FindThing("P-UNITE/roof_pool");
	FWhen Jan = W;
	Jan.Hour = 12.f;
	Jan.MonthDay = 115;
	FWhen Jul = Jan;
	Jul.MonthDay = 715;
	CHECK(Pool >= 0 && !M.IsShut(Pool, Jul, false) && M.IsShut(Pool, Jan, false) && M.NextLine(Pool, Jan) == "city.un.pool.winter",
		"the paddling pool splashes in July and is drained in January with its own words");
	// the loungers lie down, the folding gives a sweet once a day, the post window sells stamps and is shut on Sunday
	const int Lounger = M.FindThing("P-UNITE/roof_lounger_2");
	const FAct* LA = Lounger >= 0 ? M.ActOf(Lounger) : nullptr;
	const int Fold = M.FindThing("P-UNITE/laundry_fold");
	const FAct* FA = Fold >= 0 ? M.ActOf(Fold) : nullptr;
	CHECK(LA && LA->Pose == "lie" && FA && FA->Daily == 1 && FA->Give.size() == 1 && FA->Give[0].first == "candy",
		"the sun deck's loungers lie down, the laundry's folding gives a sweet once a day");
	const int Post = M.FindThing("P-UNITE/post_parcels");
	const int Window = M.FindThing("P-UNITE/post_window");
	const FAct* WA = Window >= 0 ? M.ActOf(Window) : nullptr;
	FWhen Sun = Jan;
	Sun.Weekday = 6;
	CHECK(WA && WA->Shop == "un_post" && Post >= 0 && !M.IsShut(Post, Jan, false) && M.IsShut(Post, Sun, false)
		&& M.NextLine(Post, Sun) == "city.un.closed.post", "the post window sells, its parcel shelf is shut on Sunday with its sign");
	// Priya's desk: the parcel notice first (once), then her letters; the napkin where the parcel goes has its words
	const int Desk = M.FindThing("P-UNITE/tul_desk");
	FWhen Day = Jan;
	Day.Hour = 11.f;
	const std::string D1 = M.NextLine(Desk, Day), D2 = M.NextLine(Desk, Day);
	const int Napkin = M.FindThing("P-UNITE/tul_parcel");
	CHECK(Desk >= 0 && D1 == "city.un.desk.1" && D2 == "city.un.desk.2" && Napkin >= 0 && Has(M.NextLine(Napkin, Day)),
		"Priya's desk shows the parcel notice first, then her letters (%s, %s); the red napkin has its words", D1.c_str(), D2.c_str());
}
