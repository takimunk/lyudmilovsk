// The terrace riser houses (P-RISER1, P-RISER2; tools/city/content/x_p_riser.json) on the real data: the gardens' things on
// every step have their acts and words in both houses, the samovar gives a tea once a day, the cleaning rota names one flat a
// day in turn, the Girmas' and Rimma's photos turn over and their notes change each day, the dress on Rimma's form and Tomo's
// drawing follow the day of the 7-day round (the dress sets rimma_dress_0..3 show on the same days), the button tin finds the
// sun button first and gives a stamp a button, and the seam on the Chaika is a scene that pays 15 roubles once a day.
// Included by citytest.cpp (its CHECK, ReadFile, AtDate).

inline void RiserChecks(const std::string& Path)
{
	std::string Text, Error, Ru;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	std::printf("the terrace riser houses: gardens, stair, the maisonette (real data)\n");
	FModel M;
	CHECK(M.Load(Text, Error), "it loads (%s)", Error.c_str());
	ReadFile("unreal/Lyudmilovsk/Content/Localization/city/strings_ru.json", Ru);
	auto Has = [&Ru](const std::string& Key) { return !Key.empty() && Ru.find("\"" + Key + "\"") != std::string::npos; };
	const FWhen W = AtDate(2, 14.f, 1000, 1015, 3);

	// the gardens' and the stair's things in both houses, each with its own words
	int Found = 0, Own = 0;
	for (const char* Plot : { "P-RISER1/", "P-RISER2/" })
	{
		for (const char* Id : { "garden_bed_t0e", "garden_bed_t0w", "garden_bed_t1e", "garden_bed_t1w", "garden_bed_t2e", "garden_bed_t2w",
				 "garden_line_t0e", "garden_view_t2e", "garden_samovar", "garden_samovar_stool0", "garden_mangal", "garden_chimes",
				 "garden_cat", "stair_bench_24", "stair_bench_70", "stair_view_top", "stair_rota", "home_photo", "home_note",
				 "home_mirror", "home_kettle", "home_cupboard", "home_wardrobe" })
		{
			const int T = M.FindThing(std::string(Plot) + Id);
			Found += T >= 0;
			Own += T >= 0 && Has(M.NextLine(T, W));
		}
	}
	CHECK(Found == 46 && Own == 46, "23 things of the gardens, the stair and the flat in each house (%d), each with its words (%d)", Found, Own);

	// the samovar: a tea once a day
	const int Samovar = M.FindThing("P-RISER2/garden_samovar");
	const FAct* SA = Samovar >= 0 ? M.ActOf(Samovar) : nullptr;
	CHECK(SA && SA->Daily == 1 && SA->Give.size() == 1 && SA->Give[0].first == "tea", "the samovar on the top step gives a tea once a day");

	// the rota: one flat all day, the next one the next day, five in turn
	for (int House = 1; House <= 2; ++House)
	{
		const int Rota = M.FindThing("P-RISER" + std::to_string(House) + "/stair_rota");
		bool bOk = Rota >= 0;
		for (long long S = 0; bOk && S < 10; ++S)
		{
			const FWhen D = AtDate((int)(S % 7), 10.f, 1000 + S, 1015, S);
			const std::string A = M.NextLine(Rota, D), B = M.NextLine(Rota, D);
			bOk = A == B && A == "city.riser.rota" + std::to_string(House) + "." + std::to_string(S % 5);
		}
		CHECK(bOk, "house %d: the cleaning rota names one flat a day, five in turn", House);
	}

	// the photos turn over, the notes change each day (a fresh model: the words check above has turned them once)
	FModel M2;
	M2.Load(Text, Error);
	for (const char* Home : { "P-RISER1/home", "P-RISER2/home" })
	{
		const int Photo = M2.FindThing(std::string(Home) + "_photo"), Note = M2.FindThing(std::string(Home) + "_note");
		if (Photo < 0 || Note < 0)
		{
			CHECK(false, "%s has a photo and a note", Home);
			continue;
		}
		const std::string Front = M2.NextLine(Photo, W), Back = M2.NextLine(Photo, W), Again = M2.NextLine(Photo, W);
		CHECK(Has(Front) && Has(Back) && Front != Back && Again == Front && Back.find(".2") == Back.size() - 2,
			"%s: the photo's front, then its back (%s, %s)", Home, Front.c_str(), Back.c_str());
		std::set<std::string> Week;
		for (long long K = 0; K < 5; ++K)
		{
			Week.insert(M2.NextLine(Note, AtDate((int)((2 + K) % 7), 14.f, 1001 + K, 1015, 4 + K)));
		}
		CHECK(Week.size() == 5, "%s: another note each day (%d in 5 days)", Home, (int)Week.size());
	}

	// the dress on the form and Tomo's drawing follow the day of the 7-day round
	for (const char* Id : { "P-RISER2/home_dress_form", "P-RISER1/home_tomo_table" })
	{
		const int T = M.FindThing(Id);
		const std::string Prefix = std::string(Id).find("dress") != std::string::npos ? "city.riser.form." : "city.riser.drawings.";
		bool bOk = T >= 0;
		for (long long S = 0; bOk && S < 14; ++S)
		{
			const FWhen D = AtDate((int)(S % 7), 12.f, 2000 + S, 1015, S);
			const std::string A = M.NextLine(T, D), B = M.NextLine(T, D);
			const std::string Day = Prefix + std::to_string(S % 7), Always = Prefix + "c";
			bOk = (A == Day && B == Always) || (A == Always && B == Day);
		}
		CHECK(bOk, "%s: the day's own line of the 7-day round, and the one that always holds", Id);
	}

	// the button tin: the sun button first, then a stamp a button, six in all
	const int Tin = M.FindThing("P-RISER2/home_button_tin");
	std::set<std::string> Stamps;
	std::string First;
	for (int K = 0; Tin >= 0 && K < 6; ++K)
	{
		std::vector<std::string> New;
		const std::string L = M.NextLine(Tin, W, &New);
		First = K == 0 ? L : First;
		Stamps.insert(New.begin(), New.end());
	}
	CHECK(First == "city.riser.btn.sun" && Stamps.size() == 6 && Stamps.count("aoki_buttons/sun") == 1,
		"the button tin finds the sun button first (%s), then a stamp a button (%d of 6)", First.c_str(), (int)Stamps.size());

	// the seam on the Chaika: a scene, its lines pay 15 roubles, once a day
	const int Sew = M.FindThing("P-RISER2/home_sewing_try");
	const FAct* SW = Sew >= 0 ? M.ActOf(Sew) : nullptr;
	FAsk Ask;
	Ask.Money = 100;
	bool bPays = SW && !SW->Lines.empty();
	for (size_t I = 0; bPays && I < SW->Lines.size(); ++I)
	{
		bPays = SW->Lines[I].Pay == 15;
	}
	CHECK(SW && SW->Proc >= 0 && M.ProcNow(Sew, W, Ask) >= 0 && SW->Daily == 1 && bPays,
		"the seam on the Chaika is a scene whose lines pay 15 roubles, once a day");
	// the old quest's things keep their acts
	const int Machine = M.FindThing("P-RISER2/home_sewing_machine"), Shelf = M.FindThing("P-RISER1/home_shelf_main");
	CHECK(Machine >= 0 && Shelf >= 0 && M.NextLine(Machine, W).rfind("city.home.aoki.machine.", 0) == 0
			&& M.NextLine(Shelf, W).rfind("city.home.girma.shelf.", 0) == 0,
		"home_aoki's sewing machine and home_girma's star charts keep their stories");
}
