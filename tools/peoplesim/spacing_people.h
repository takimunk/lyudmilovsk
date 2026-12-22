// tools/peoplesim/run.sh spacing [minutes] [verbose]: nobody stands, walks or sits inside anybody else (docs/people_spacing.md).
// The town is loaded as the game loads it (bench_people.h) and played at the hours a camera sees most people at once:
// a weekday's noon and evening, Friday's bonfire, Saturday's fair morning and promenade evening, a Sunday afternoon.
// Every 2 s everybody drawn (not hidden, not inside a shell or at a back slot, not riding, not away) is checked against
// everybody else drawn near them: two bodies whose middles are nearer than a body's width (0.42 m on the ground, on the
// same floor) stand in each other. Sitters count too, against sitters and standers alike: a chair is one body's.
// Counted per pair once per sample; printed by the kind of place and the two states, and the worst places by name.
// Fails when the overlaps per sample are over the bar (a handful: a walker brushing past a stander on a narrow stair
// is a moment, a crowd standing on one point is a bug). Included by peoplesim.cpp.

struct FSpacingStats
{
	long Samples = 0;
	long Drawn = 0;
	long Pairs = 0;          // pairs nearer than Close
	long Still = 0;          // of them both standing or sitting still (Doing / Settling / Waiting): what a camera holds on
	long Same = 0;           // nearer than 0.05 m: the very same point
	std::map<std::string, long> ByKind, ByPlace;
};

static bool SpacingDrawn(const FWorld& W, const FPerson& P)
{
	if (P.Pose == EPose::Hidden || P.State == EState::Away || P.State == EState::Riding)
	{
		return false;
	}
	if (W.InsideShell(P))
	{
		return false;
	}
	return true;
}

static bool SpacingStill(const FPerson& P)
{
	// (a walk's step between two of its spots is Doing too, but walking: a moment, as any walker's)
	return (P.State == EState::Doing || P.State == EState::Settling || P.State == EState::Waiting) && P.Pose != EPose::Walk;
}

/** One look at everybody drawn: the pairs standing in each other. Bucketed by 1 m cells so a sample stays cheap. */
static void SpacingSample(const FWorld& W, FSpacingStats& S, float Close, bool bVerbose)
{
	std::unordered_map<int64_t, std::vector<int>> Cells;
	auto Key = [](int X, int Y) { return ((int64_t)X << 32) ^ (int64_t)(uint32_t)Y; };
	int Drawn = 0;
	for (const FPerson& P : W.People)
	{
		if (!SpacingDrawn(W, P))
		{
			continue;
		}
		Drawn++;
		Cells[Key((int)std::floor(P.Pos.X), (int)std::floor(P.Pos.Y))].push_back(P.Id);
	}
	S.Samples++;
	S.Drawn += Drawn;
	for (const FPerson& P : W.People)
	{
		if (!SpacingDrawn(W, P))
		{
			continue;
		}
		const int CX = (int)std::floor(P.Pos.X), CY = (int)std::floor(P.Pos.Y);
		for (int DX = -1; DX <= 1; DX++)
		{
			for (int DY = -1; DY <= 1; DY++)
			{
				const auto It = Cells.find(Key(CX + DX, CY + DY));
				if (It == Cells.end())
				{
					continue;
				}
				for (const int J : It->second)
				{
					if (J <= P.Id)
					{
						continue;
					}
					const FPerson& Q = W.People[(size_t)J];
					if (std::fabs(Q.Pos.Z - P.Pos.Z) > 1.2f)
					{
						continue;
					}
					const float D = (Q.Pos - P.Pos).Len2D();
					if (D >= Close)
					{
						continue;
					}
					S.Pairs++;
					S.Same += D < 0.05f ? 1 : 0;
					const bool bStill = SpacingStill(P) && SpacingStill(Q);
					S.Still += bStill ? 1 : 0;
					const std::string A = StateName(P.State), B = StateName(Q.State);
					const std::string K = (A < B ? A + "+" + B : B + "+" + A);
					const int Pl = P.Place >= 0 ? P.Place : Q.Place;
					const std::string PK = Pl >= 0 ? W.Places[(size_t)Pl].Kind : std::string("-");
					S.ByKind[PK + " " + K]++;
					if (Pl >= 0)
					{
						S.ByPlace[W.Places[(size_t)Pl].Id]++;
					}
					if (bVerbose && bStill)
					{
						std::printf("  %02d:%02d %-14s %-14s %.2f m at %s (%s/%s, %s/%s; slots %d/%d held %d/%d spots %d/%d)\n", (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f),
							P.Key.c_str(), Q.Key.c_str(), D, Pl >= 0 ? W.Places[(size_t)Pl].Id.c_str() : "-",
							P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "-",
							Q.Activity >= 0 ? W.Activities[(size_t)Q.Activity].Id.c_str() : "-", PoseName(P.Pose), PoseName(Q.Pose),
							P.Slot, Q.Slot, P.Reserved, Q.Reserved, (int)P.StandI, (int)Q.StandI);
						for (const FPerson* R : { &P, &Q })
						{
							if (R->Pose == EPose::Walk)
							{
								std::printf("      %s: speed %.2f side %.2f pace %.2f path %d/%d kind %d tether %d walkwith %d\n", R->Key.c_str(), R->Speed,
									R->SepSide, R->SepPace, R->PathI, (int)R->Path.size(),
									R->PathI < (int)R->Path.size() ? (int)R->Path[(size_t)R->PathI].Kind : -1, (int)R->bTether, R->WalkWith);
							}
						}
					}
				}
			}
		}
	}
}

static int Spacing(int Argc, char** Argv)
{
	const float Minutes = Argc > 0 ? (float)std::atof(Argv[0]) : 20.f;
	const bool bVerbose = Argc > 1 && std::string(Argv[1]) == "verbose";
	const float Close = 0.42f;
	struct FWhen { const char* Name; int Weekday; float Hour; };
	const FWhen Whens[] = {
		{ "Wednesday noon", 2, 12.f }, { "Wednesday evening", 2, 18.5f }, { "Friday bonfire", 4, 20.5f },
		{ "Saturday fair", 5, 11.f }, { "Saturday promenade", 5, 19.5f }, { "Sunday afternoon", 6, 14.f },
	};
	FSpacingStats All;
	int Bad = 0;
	const char* Only = std::getenv("SPACING_ONLY");
	for (const FWhen& Wh : Whens)
	{
		if (Only && *Only && std::string(Wh.Name).find(Only) == std::string::npos)
		{
			continue;
		}
		FWorld W;
		W.Opt.SettleBatch = 24;
		if (!W.Load(DataDir, AnimalsDir))
		{
			std::printf("load failed: %s\n", W.LastError.c_str());
			return 1;
		}
		W.AssignHomes();
		AttachRail(W);
		LyudPeople::FManners Manners;
		if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
		{
			Manners.Bind(W);
			Manners.ApplyLikes(W);
		}
		FClock C = FClock::At(Wh.Weekday, Wh.Hour - 0.75f);
		C.Set(W);
		W.TempC = 16.f;
		W.Resettle();
		auto StepBy = [&](float Dt)
		{
			const double Was = W.Time;
			C.Seconds += Dt;
			C.Set(W);
			W.Time = Was;
			W.Step(Dt);
			W.Events.clear();
		};
		// settle for 45 minutes in steps of half a second, then look every 2 s, stepped at 10 Hz
		for (int I = 0; I < 45 * 60 * 2; I++)
		{
			StepBy(0.5f);
		}
		FSpacingStats S;
		const int Looks = (int)(Minutes * 30.f);
		for (int L = 0; L < Looks; L++)
		{
			for (int K = 0; K < 20; K++)
			{
				StepBy(0.1f);
			}
			SpacingSample(W, S, Close, bVerbose);
		}
		const double PerLook = S.Samples ? (double)S.Pairs / S.Samples : 0.0;
		const double StillPerLook = S.Samples ? (double)S.Still / S.Samples : 0.0;
		std::printf("%-20s %5.0f drawn, %6.2f pairs in each other a look (%6.2f still, %ld on the very same point)\n", Wh.Name,
			S.Samples ? (double)S.Drawn / S.Samples : 0.0, PerLook, StillPerLook, S.Same);
		std::vector<std::pair<long, std::string>> Kinds, Places;
		for (const auto& KV : S.ByKind)
		{
			Kinds.push_back({ KV.second, KV.first });
			All.ByKind[KV.first] += KV.second;
		}
		for (const auto& KV : S.ByPlace)
		{
			Places.push_back({ KV.second, KV.first });
			All.ByPlace[KV.first] += KV.second;
		}
		std::sort(Kinds.rbegin(), Kinds.rend());
		std::sort(Places.rbegin(), Places.rend());
		for (size_t I = 0; I < Kinds.size() && I < 6; I++)
		{
			std::printf("    %7.2f  %s\n", (double)Kinds[I].first / S.Samples, Kinds[I].second.c_str());
		}
		std::string Worst;
		for (size_t I = 0; I < Places.size() && I < 6; I++)
		{
			char B[96];
			std::snprintf(B, sizeof B, "%s%s %.1f", I ? ", " : "", Places[I].second.c_str(), (double)Places[I].first / S.Samples);
			Worst += B;
		}
		if (!Worst.empty())
		{
			std::printf("    worst: %s\n", Worst.c_str());
		}
		// the bar: still pairs are what a camera holds on (at most one a look in the whole town), walkers brushing
		// past a moment (at most a few)
		const bool bOk = StillPerLook <= 1.0 && PerLook <= 4.0;
		Bad += bOk ? 0 : 1;
		CHECK(bOk, "%s: nobody stands in anybody (still <= 1, all <= 4 a look)", Wh.Name);
		All.Samples += S.Samples;
		All.Pairs += S.Pairs;
		All.Still += S.Still;
	}
	std::printf("spacing: %.2f pairs a look over %ld looks (%.2f still)\n", All.Samples ? (double)All.Pairs / All.Samples : 0.0,
		All.Samples, All.Samples ? (double)All.Still / All.Samples : 0.0);
	return Bad ? 1 : 0;
}
