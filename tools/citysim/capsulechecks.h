// Capsule towers round 3 (tools/city/content/x_capsule_r3.json) on the real data: every new thing of both capsules has
// its own act with lines, the neighbours' shut doors read the plate and have a sound for every hour of every weekday,
// Nora's lecture notes are one page a weekday, the round windows answer at every hour. Included by citytest.cpp.

inline void CapsuleChecks(const std::string& Path)
{
	std::string Text, Error;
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
}
