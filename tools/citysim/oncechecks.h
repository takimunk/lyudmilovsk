// A reward is had once, for the work (docs/audits/unconnected_k_1222.md, round 13): on the real data, for every act that
// gives something (an item, pay, a stamp) and has a daily limit: E pressed again past the day's count gives nothing, a save
// and load the same day does not give the day back, its stamp is new only the first time, a job's pay comes with minutes
// of work, and a game's stamps wait for the game to be played out (E and Esc before the first move gave the try back and
// kept the stamp). A free act whose minutes its run passes (a job's shift, a kettle on) is held till they have passed
// (FModel::HoldRun, docs/audits/reward_after_work_1222.md): saved in the middle and loaded, its day is not spent and its
// stamps are not had; saved after, both are; a save with no held run (one from before "j:"/"x:") loads as it was.
// Included by citytest.cpp (its CHECK, ReadFile, Play).

namespace OnceTest
{
	/** FModel::IsLineStamp (private there): "set/{line}", a stamp per line shown, given by the lines. */
	inline bool LineStamp(const std::string& Collect)
	{
		return Collect.size() > 7 && Collect.compare(Collect.size() - 7, 7, "/{line}") == 0;
	}
	inline bool Rewards(const FModel& M, int Thing, const FAct& A)
	{
		bool bPay = false;
		for (const FLine& L : A.Lines)
		{
			bPay |= L.Pay > 0;
		}
		const std::string& Own = M.Things[(size_t)Thing].Collect;
		return !A.Give.empty() || bPay || (!A.Collect.empty() && !LineStamp(A.Collect)) || !Own.empty();
	}
	inline bool Has(const std::vector<std::string>& V, const std::string& S)
	{
		return !S.empty() && std::find(V.begin(), V.end(), S) != V.end();
	}
	/** LyudCityThings.cpp Run's bHoldTillDone: a free act whose minutes the run passes itself (no game, shop, screen, book,
	 *  bed's chooser or lift), or a job's pay. */
	inline bool HeldTillDone(const FModel& M, int Thing, const FOutcome& O)
	{
		return O.Price <= 0 && (O.Pay > 0 || (O.Minutes > 0 && !O.bClosed && !O.bSleep && O.Game < 0 && O.Shop.empty()
			&& O.Open.empty() && O.Screen.empty() && O.Text < 0 && !M.IsLift(Thing)));
	}
}

inline void OnceChecks(const std::string& Path)
{
	using namespace OnceTest;
	std::string Text, Error;
	if (!ReadFile(Path, Text))
	{
		std::printf("once: %s is not built (tools/city/interiors.py), skipped\n", Path.c_str());
		return;
	}
	std::printf("a reward is had once, for the work (%s)\n", Path.c_str());
	FModel M, Loaded, Fresh;
	CHECK(M.Load(Text, Error) && Loaded.Load(Text, Error) && Fresh.Load(Text, Error), "the interiors load (%s)", Error.c_str());
	FAsk Ask;
	Ask.Money = 1000000;
	Ask.bOpenAll = true;     // (open hours, days and staff are not what is checked here)
	Ask.ItemCount = [](const std::string&) { return 99; };
	Ask.StaffOnShift = [](const std::string&, const std::string&) { return true; };
	std::set<int> Seen;
	int Checked = 0, Again = 0, Reloaded = 0, Restamped = 0, PayNoWork = 0, GameEarly = 0, GameNever = 0, Games = 0;
	int Held = 0, HeldJobs = 0, MidSpent = 0, MidStamped = 0, AfterFree = 0, AfterUnstamped = 0, OldChanged = 0, PayNotHeld = 0;
	std::string FirstAgain, FirstReloaded, FirstRestamped, FirstPay, FirstEarly, FirstNever;
	std::string FirstMidSpent, FirstMidStamped, FirstAfterFree, FirstAfterUnstamped, FirstOld, FirstPayNotHeld;
	auto Note = [](std::string& First, int& N, const std::string& What) { ++N; if (First.empty()) First = What; };
	for (int Th = 0; Th < (int)M.Things.size(); ++Th)
	{
		const int ActIndex = M.Things[(size_t)Th].Act;
		const FAct* A = M.ActOf(Th);
		if (!A || ActIndex < 0 || !Seen.insert(ActIndex).second || !Rewards(M, Th, *A))
		{
			continue;
		}
		// a job pays for its time: a line's pay on an act of no minutes and no game is money for a press of E
		bool bPay = false;
		for (const FLine& L : A->Lines)
		{
			bPay |= L.Pay > 0;
		}
		if (bPay && A->Minutes <= 0 && A->Until < 0 && A->Game < 0)
		{
			Note(FirstPay, PayNoWork, A->Id);
		}
		if (A->Daily <= 0 && A->Game < 0)
		{
			continue;     // (no limit: it is bought each time, its price is checked by tools/check_data.py)
		}
		// the first moment of the week it runs (a stay, a flag or the season may hold it back: then it is not this check's)
		FWhen W;
		FOutcome First;
		bool bRan = false;
		for (int D = 0; D < 7 && !bRan; ++D)
		{
			for (const float H : { 12.f, 10.f, 16.f, 20.f, 23.f, 2.f })
			{
				W = At(D, H, 300 + D);
				W.Since = 300 + D;
				First = M.Run(Th, W, Ask);
				if (First.Verdict == EVerdict::Ok)
				{
					bRan = true;
					break;
				}
			}
		}
		// (another act answered: a flag's or a stay's other act, the closed words)
		if (!bRan || First.Act != ActIndex)
		{
			continue;
		}
		++Checked;
		const std::string ActStamp = LineStamp(A->Collect) ? std::string() : A->Collect;
		const std::string& ThingStamp = M.Things[(size_t)Th].Collect;
		if (First.Game >= 0)
		{
			++Games;
			// the stamps wait for the game: none at E
			if (Has(First.NewStamps, ActStamp) || Has(First.NewStamps, ThingStamp))
			{
				Note(FirstEarly, GameEarly, A->Id);
			}
			// played out (any result), the act's stamp comes
			FGameState G;
			if (M.StartGameSeeded(Th, 4242, G, First.Act) && Play(M, G, true))
			{
				const FGameEnd End = M.FinishGame(G, W);
				if ((!ActStamp.empty() && M.IsPiece(ActStamp) && !Has(End.NewStamps, ActStamp))
					|| (!ThingStamp.empty() && M.IsPiece(ThingStamp) && !Has(End.NewStamps, ThingStamp)))
				{
					Note(FirstNever, GameNever, A->Id);
				}
			}
		}
		if (A->Daily <= 0)
		{
			continue;
		}
		// saved in the middle of its minutes, loaded: the day's use is back and its stamps are not had (the pay, items and
		// quest event were never given: LyudCityThings gives them when the minutes have passed); saved after: both are
		Fresh.ResetState();
		const FOutcome Shift = Fresh.Run(Th, W, Ask);
		if (Shift.Verdict == EVerdict::Ok && Shift.Pay > 0 && !HeldTillDone(Fresh, Th, Shift))
		{
			Note(FirstPayNotHeld, PayNotHeld, A->Id);
		}
		if (Shift.Verdict == EVerdict::Ok && HeldTillDone(Fresh, Th, Shift))
		{
			++Held;
			HeldJobs += Shift.Pay > 0 ? 1 : 0;
			for (int I = 1; I < A->Daily; ++I)
			{
				Fresh.Run(Th, W, Ask);     // (the day's other uses, done and had)
			}
			Fresh.HoldRun(Shift.Act, W.Day, Shift.NewStamps);
			std::map<std::string, std::string> Mid;
			Fresh.SaveState(Mid);
			Loaded.LoadState(Mid);
			bool bStampKept = false;
			for (const std::string& S : Shift.NewStamps)
			{
				bStampKept |= Loaded.HasStamp(S);
			}
			if (bStampKept)
			{
				Note(FirstMidStamped, MidStamped, A->Id);
			}
			if (Loaded.Run(Th, W, Ask).Verdict != EVerdict::Ok)
			{
				Note(FirstMidSpent, MidSpent, A->Id);
			}
			Fresh.RunsDone();
			std::map<std::string, std::string> After;
			Fresh.SaveState(After);
			Loaded.LoadState(After);
			bool bStampLost = false;
			for (const std::string& S : Shift.NewStamps)
			{
				bStampLost |= !Loaded.HasStamp(S);
			}
			if (bStampLost)
			{
				Note(FirstAfterUnstamped, AfterUnstamped, A->Id);
			}
			// (a save of no held run: what one from before the held runs holds; its stamps and counts load as they were. The
			// "w:" are left out: a load adds what the uses stand for, FModel::LoadState's legacy rule)
			std::map<std::string, std::string> Resaved;
			Loaded.SaveState(Resaved);
			auto Kept = [](const std::map<std::string, std::string>& In)
			{
				std::map<std::string, std::string> Out;
				for (const auto& KV : In)
				{
					if (KV.first.compare(0, 2, "w:") != 0)
					{
						Out.insert(KV);
					}
				}
				return Out;
			};
			if (Kept(Resaved) != Kept(After))
			{
				Note(FirstOld, OldChanged, A->Id);
			}
			if (Loaded.Run(Th, W, Ask).Verdict == EVerdict::Ok)
			{
				Note(FirstAfterFree, AfterFree, A->Id);
			}
		}
		for (int I = 1; I < A->Daily; ++I)
		{
			M.Run(Th, W, Ask);
		}
		// E once more the same day: nothing
		const FOutcome Over = M.Run(Th, W, Ask);
		if (Over.Verdict == EVerdict::Ok)
		{
			Note(FirstAgain, Again, A->Id);
		}
		// saved and loaded the same day: still nothing
		std::map<std::string, std::string> Saved;
		M.SaveState(Saved);
		Loaded.ResetState();
		Loaded.LoadState(Saved);
		if (Loaded.Run(Th, W, Ask).Verdict == EVerdict::Ok)
		{
			Note(FirstReloaded, Reloaded, A->Id);
		}
		// tomorrow it runs again, its stamps are not new again
		FWhen Next = W;
		Next.Day += 1;
		Next.Since += 1;
		Next.Weekday = (W.Weekday + 1) % 7;
		const FOutcome Tomorrow = M.Run(Th, Next, Ask);
		if (Tomorrow.Verdict == EVerdict::Ok && (Has(Tomorrow.NewStamps, ActStamp) || Has(Tomorrow.NewStamps, ThingStamp)))
		{
			Note(FirstRestamped, Restamped, A->Id);
		}
	}
	CHECK(Checked > 50, "acts with a reward and a daily limit run here: %d (%d of them games)", Checked, Games);
	CHECK(Again == 0, "E past the day's count gives nothing: %d acts give again (first %s)", Again, FirstAgain.c_str());
	CHECK(Reloaded == 0, "a save and load the same day does not give the day back: %d acts (first %s)", Reloaded, FirstReloaded.c_str());
	CHECK(Restamped == 0, "a stamp is new only once: %d acts stamp again (first %s)", Restamped, FirstRestamped.c_str());
	CHECK(PayNoWork == 0, "a job's pay comes with minutes of work or a game: %d acts pay for a press of E (first %s)", PayNoWork, FirstPay.c_str());
	CHECK(GameEarly == 0, "a game's stamps wait for the game (none at E): %d acts stamp at once (first %s)", GameEarly, FirstEarly.c_str());
	CHECK(GameNever == 0, "a game played out gives the act's and the thing's stamps: %d acts never do (first %s)", GameNever, FirstNever.c_str());
	// a held run of an act the data no longer has, a stamp of no set, a broken record: nothing taken, nothing left held
	std::map<std::string, std::string> Odd = { { "day", "5" }, { "j:0", "5 no_such_act" }, { "j:1", "garbled" }, { "x:no_such/piece", "1" } };
	Fresh.LoadState(Odd);
	CHECK(!Fresh.HasHeldRuns() && Fresh.GetStamps().empty(), "a held run of an act or a set the data no longer has loads as nothing");
	CHECK(Held > 40 && HeldJobs >= 5, "free acts with minutes held till they have passed: %d (%d small jobs)", Held, HeldJobs);
	CHECK(PayNotHeld == 0, "a job's pay waits for its shift (held): %d acts pay at E (first %s)", PayNotHeld, FirstPayNotHeld.c_str());
	CHECK(MidSpent == 0, "saved mid-shift then loaded: the day's use is still there: %d acts lose it (first %s)", MidSpent, FirstMidSpent.c_str());
	CHECK(MidStamped == 0, "saved mid-shift then loaded: its stamps are not had: %d acts keep them (first %s)", MidStamped, FirstMidStamped.c_str());
	CHECK(AfterUnstamped == 0, "saved after the shift: its stamps are had: %d acts lose them (first %s)", AfterUnstamped, FirstAfterUnstamped.c_str());
	CHECK(AfterFree == 0, "saved after the shift: no second one the same day: %d acts run again (first %s)", AfterFree, FirstAfterFree.c_str());
	CHECK(OldChanged == 0, "a save with no held run loads as it was (stamps, counts): %d acts change (first %s)", OldChanged, FirstOld.c_str());
}
