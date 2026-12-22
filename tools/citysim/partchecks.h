// Doors, drawers and sashes that move (docs/city_interiors.md "Doors, drawers and sashes that move"): a thing's "parts" are
// read (a part without a type, a motion or a sane amount is left out), every part on the real data belongs to a thing that
// can be open (a window that opens, or an act with lines: its page is up while it is open), its pivot and grip are by the
// thing, a wardrobe's two leaves swing opposite ways, and a window's open state comes and goes as ULyudCityParts reads it
// (FModel::IsWindowOpen, ShutWindows). Included by citytest.cpp (its CHECK, ReadFile).

inline void PartChecks(const std::string& Path)
{
	std::printf("doors, drawers and sashes that move\n");
	{
		// the reader: one good part of each motion, one without a motion, one too far, one without a type
		const std::string Text = R"({"acts": {"look": {"lines": ["a"]}}, "things": [
			{"id": "P/w", "plot": "P", "kind": "board", "ue": [0, 0, 0], "act": "look", "parts": [
				{"type": "leaf", "ue": [1, 2, 3], "yaw": 90, "swing": -100, "grip": [4, 5, 6]},
				{"type": "vent", "ue": [1, 2, 3], "yaw": 0, "tilt": 16},
				{"type": "drawer", "ue": [1, 2, 3], "yaw": 0, "slide": 32},
				{"type": "none", "ue": [1, 2, 3], "yaw": 0},
				{"type": "far", "ue": [1, 2, 3], "yaw": 0, "swing": 400},
				{"ue": [1, 2, 3], "yaw": 0, "swing": 10}]}]})";
		FModel M;
		std::string Error;
		CHECK(M.Load(Text, Error), "a thing with parts loads (%s)", Error.c_str());
		const int T = M.FindThing("P/w");
		const std::vector<FPart>& Ps = T >= 0 ? M.Things[(size_t)T].Parts : std::vector<FPart>();
		CHECK(Ps.size() == 3 && Ps[0].Motion == FPart::Swing && Ps[0].Amount == -100.f && Ps[1].Motion == FPart::Tilt
			&& Ps[2].Motion == FPart::Slide && Ps[2].Amount == 32.f && Ps[0].Yaw == 90.f,
			"three good parts read (swing, tilt, slide), the bad three left out (%d)", (int)Ps.size());
		FVec G;
		CHECK(M.PartGrip(T, G) && G.X == 4.0 && G.Z == 6.0 && !M.PartGrip(-1, G), "the hand takes the first part's grip");
	}
	std::string Text, Error;
	if (!ReadFile(Path, Text))
	{
		return;
	}
	FModel M;
	CHECK(M.Load(Text, Error), "the real data loads (%s)", Error.c_str());
	int Things = 0, Parts = 0, Mute = 0, Far = 0, Leaves = 0, BadPair = 0, Windows = 0;
	for (int I = 0; I < (int)M.Things.size(); ++I)
	{
		const FThing& T = M.Things[(size_t)I];
		if (T.Parts.empty())
		{
			continue;
		}
		++Things;
		Parts += (int)T.Parts.size();
		const FAct* A = M.ActOf(I);
		const bool bWindow = M.WindowShare(I) > 0.f;
		Windows += bWindow ? 1 : 0;
		if (!bWindow && !(A && !A->Lines.empty()))
		{
			++Mute;
			std::printf("       %s: its parts would never open (no window, no lines)\n", T.Id.c_str());
		}
		for (const FPart& P : T.Parts)
		{
			const double D = std::sqrt((P.At.X - T.At.X) * (P.At.X - T.At.X) + (P.At.Y - T.At.Y) * (P.At.Y - T.At.Y)
				+ (P.At.Z - T.At.Z) * (P.At.Z - T.At.Z));
			const double DG = !P.bGrip ? 0.0 : std::sqrt((P.Grip.X - T.At.X) * (P.Grip.X - T.At.X)
				+ (P.Grip.Y - T.At.Y) * (P.Grip.Y - T.At.Y) + (P.Grip.Z - T.At.Z) * (P.Grip.Z - T.At.Z));
			if (D > 250.0 || DG > 120.0 || !P.bGrip)
			{
				++Far;
				std::printf("       %s: part %s %.0f cm from it, grip %.0f cm\n", T.Id.c_str(), P.Type.c_str(), D, DG);
			}
		}
		if (T.Prop("what") == "wardrobe" && T.Parts.size() == 2)
		{
			++Leaves;
			BadPair += (T.Parts[0].Amount * T.Parts[1].Amount < 0.f) ? 0 : 1;
		}
	}
	CHECK(Things >= 40 && Parts >= Things && Windows >= 8, "%d things with %d moving parts (%d windows)", Things, Parts, Windows);
	CHECK(Mute == 0, "every part's thing can be open: a window or an act with a page (%d cannot)", Mute);
	CHECK(Far == 0, "every pivot within 2.5 m of its thing, every grip within an arm (%d not)", Far);
	CHECK(Leaves >= 10 && BadPair == 0, "%d wardrobes with two leaves swinging opposite ways (%d not)", Leaves, BadPair);
	// a window's sash follows the window: open, shut again, shut behind him as he leaves
	int Win = -1;
	for (int I = 0; I < (int)M.Things.size() && Win < 0; ++I)
	{
		Win = !M.Things[(size_t)I].Parts.empty() && M.WindowShare(I) > 0.f ? I : -1;
	}
	if (Win >= 0)
	{
		const bool bOpened = M.ToggleWindow(Win) && M.IsWindowOpen(Win);
		const bool bShut = !M.ToggleWindow(Win) && !M.IsWindowOpen(Win);
		M.ToggleWindow(Win);
		M.ShutWindows();
		CHECK(bOpened && bShut && !M.IsWindowOpen(Win), "%s: its sash opens, shuts, and is shut when he leaves the plot",
			M.Things[(size_t)Win].Id.c_str());
	}
}
