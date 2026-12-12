// Capsule towers round 3 (tools/city/content/x_capsule_r3.json) on the real data: every new thing of both capsules has
// its own act with lines, the neighbours' shut doors read the plate and have a sound for every hour of every weekday,
// Nora's lecture notes are one page a weekday, the round windows answer at every hour. Included by citytest.cpp.

inline void CapsuleChecks(const std::string& Path)
{
	std::string Text, Error;
// The capsule cluster P-T1H4 (round 3, tools/city/content/x_p_t1h4.json): Gunnar's second set plays another station at
// each hour, the rotator's far stations answer only after 22, four shut doors of real neighbours read their plate and then
// a sound of the hour, the bridge's cat and washing answer a touch, the photo turns over. Included by citytest.cpp.

inline void CapsuleClusterChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("capsule towers: the capsules and the neighbours' doors (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	int Missing = 0;
	for (const char* Id : { "P-CAPSULE/capsule_porthole", "P-CAPSULE/capsule_rack", "P-CAPSULE/capsule_drawer", "P-CAPSULE/capsule_photo",
			 "P-CAPSULE/capsule_note", "P-CAPSULE/capsule_qsl", "P-CAPSULE/capsule_kettle", "P-CAPSULE/lobby_radio_log",
			 "P-T5H1/capsule_porthole", "P-T5H1/capsule_rack", "P-T5H1/capsule_drawer", "P-T5H1/capsule_photo", "P-T5H1/capsule_note",
			 "P-T5H1/capsule_lecture", "P-T5H1/capsule_kettle", "P-T5H1/lobby_radio_log" })
	{
		const FAct* A = M.ActOf(M.FindThing(Id));
		if (!A || A->Lines.empty())
		{
			++Missing;
			std::printf("    missing or silent: %s\n", Id);
		}
	}
	CHECK(Missing == 0, "the capsules' new things all answer (%d missing or silent)", Missing);
	FWhen W;
	W.Day = 1000;
	W.Since = 3;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	for (const char* Door : { "P-CAPSULE/s7_door", "P-CAPSULE/top_door", "P-T5H1/s7_door", "P-T5H1/top_door" })
	{
		const FAct* A = M.ActOf(M.FindThing(Door));
		int Bare = 0;
		for (int D = 0; A && D < 7; ++D)
		{
			for (int H = 0; H < 24; ++H)
			{
				FWhen T = W;
				T.Weekday = D;
				T.Hour = H + 0.5f;
				Bare += FModel::CountHolding(*A, T) >= 2 ? 0 : 1;
			}
		}
		CHECK(A && Bare == 0, "%s: the plate and a sound of the hour at every hour of the week (%d hours bare)", Door, Bare);
	}
	const FAct* L = M.ActOf(M.FindThing("P-T5H1/capsule_lecture"));
	int Wrong = 0;
	for (int D = 0; L && D < 7; ++D)
	{
		FWhen T = W;
		T.Weekday = D;
		T.Hour = 15.f;
		Wrong += FModel::CountHolding(*L, T) == 1 ? 0 : 1;
	}
	CHECK(L && Wrong == 0, "Nora's lecture notes: one page each weekday (%d days wrong)", Wrong);
	for (const char* Win : { "P-CAPSULE/capsule_porthole", "P-T5H1/capsule_porthole" })
	{
		const FAct* A = M.ActOf(M.FindThing(Win));
		int Bare = 0;
		for (int H = 0; A && H < 24; ++H)
		{
			FWhen T = W;
			T.Hour = H + 0.5f;
			Bare += FModel::CountHolding(*A, T) >= 1 ? 0 : 1;
		}
		CHECK(A && Bare == 0, "%s: the round window has a view at every hour (%d bare)", Win, Bare);
	}
	std::printf("capsule cluster: the radio amateur's studio, the bridges and the neighbours' doors (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	FWhen W;
	W.Day = 2000;
	W.Since = 5;
	W.Weekday = 2;
	W.MonthDay = 1015;
	W.Weather = WeatherClear;
	auto At = [&W](float Hour) { FWhen H = W; H.Hour = Hour; return H; };
	// the second set: dawn forecast, a night of numbers
	const int Dial = M.FindThing("P-T1H4/studio_dial");
	const std::string Dawn = Dial >= 0 ? M.NextLine(Dial, At(6.f)) : "", Night = Dial >= 0 ? M.NextLine(Dial, At(2.f)) : "";
	CHECK(Dawn == "city.t1h4.dial.dawn" && Night == "city.t1h4.dial.night", "the second set plays the forecast at dawn and numbers at night (%s, %s)",
		Dawn.c_str(), Night.c_str());
	// the rotator: only a hiss by day, a far station after 22
	const int Dx = M.FindThing("P-T1H4/studio_rotator");
	const std::string Day = Dx >= 0 ? M.NextLine(Dx, At(14.f)) : "", Late = Dx >= 0 ? M.NextLine(Dx, At(23.f)) : "";
	CHECK(Has(Day) && Day.find(".dx.day") != std::string::npos && Has(Late) && Late.find(".dx.n") != std::string::npos,
		"the far stations answer only at night (%s by day, %s at 23)", Day.c_str(), Late.c_str());
	// the shut doors: the plate, then what is heard behind the door at that hour
	int Doors = 0;
	for (const char* Door : { "door_1_03", "door_2_03", "door_3_05", "door_4_03" })
	{
		const int T = M.FindThing(std::string("P-T1H4/") + Door);
		if (T < 0)
		{
			continue;
		}
		std::set<std::string> Heard;
		for (int K = 0; K < 3; ++K)
		{
			Heard.insert(M.NextLine(T, At(2.f)));
		}
		bool Ok = Heard.size() == 2;
		for (const std::string& L : Heard)
		{
			Ok = Ok && Has(L) && (L.back() == '1' || L.substr(L.size() - 2) == ".n");
		}
		Doors += Ok;
	}
	CHECK(Doors == 4, "four neighbours' doors read their plate and the night behind them (%d)", Doors);
	// the bridges and the photo
	const int Cat = M.FindThing("P-T1H4/br_ab1_cat"), Line = M.FindThing("P-T1H4/br_bc1_line"), Photo = M.FindThing("P-T1H4/studio_photo");
	CHECK(Cat >= 0 && Has(M.NextLine(Cat, At(12.f))) && Line >= 0 && Has(M.NextLine(Line, At(12.f))),
		"the cat by the lantern and the washing on the rail answer a touch");
	const std::string Front = Photo >= 0 ? M.NextLine(Photo, W) : "", Back = Photo >= 0 ? M.NextLine(Photo, W) : "";
	CHECK(Front == "city.home_photo.okafor.1" && Back == "city.home_photo.okafor.2", "Gunnar's photo turns over to its back");
}
