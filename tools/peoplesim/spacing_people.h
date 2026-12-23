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
					if (bVerbose && (bStill || (std::getenv("SPACING_PLACE") && Pl >= 0 && W.Places[(size_t)Pl].Id == std::getenv("SPACING_PLACE"))))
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

// Group quality at the promenade and the fair (docs/people_spacing.md, 4): how natural the people standing together look.
// Over everybody standing still (not seated) at a place of the promenade's or a fair's kinds: whether their two nearest
// neighbours make a ruled row with them (opposite each other, the same distance to the cm, the same facing to the degree),
// how varied the nearest neighbour's distance is, how alike the neighbours' facing, how near the company stands to the
// one it came with (couples, a child and theirs, friends), the gatherings' rings, and walkers cutting through a group.
struct FGroupStats
{
	long Looks = 0, Standers = 0, Clustered = 0, Rowed = 0, Tight = 0;
	double NnSum = 0, NnSq = 0;
	long NnN = 0;
	long PairN = 0, SameYaw = 0;
	double DYawSum = 0;
	double CoupleSum = 0, KidSum = 0, MateSum = 0, HuddleSum = 0;
	long CoupleN = 0, KidN = 0, MateN = 0, HuddleN = 0, CoupleIn = 0;
	long TalkN = 0;
	double TalkOff = 0;
	long Through = 0, Walkers = 0;
	long NnBin[80] = {};                // nearest neighbours' distances by the cm (0 .. 1.3 m in 2 cm steps): how ruled
	long Lined = 0;                     // of the clustered, between two at the same distance across from each other (any facing)
	std::map<std::string, long> What;   // clustered standers by activity and place (GROUPS_VERBOSE)
};

static bool GroupArea(const FWorld& W, int Place)
{
	if (Place < 0)
	{
		return false;
	}
	const std::string& K = W.Places[(size_t)Place].Kind;
	return K.find("promenade") != std::string::npos || K.find("fair") != std::string::npos;
}

static float GroupYawDiff(float A, float B)
{
	float D = std::fmod(std::fabs(A - B), 360.f);
	return D > 180.f ? 360.f - D : D;
}

static void GroupSample(const FWorld& W, FGroupStats& G)
{
	std::vector<int> St, Wk;
	for (const FPerson& P : W.People)
	{
		if (!SpacingDrawn(W, P) || !GroupArea(W, P.Place) || P.bIndoors)
		{
			continue;
		}
		if (SpacingStill(P) && !IsSeated(P.Pose) && P.Pose != EPose::Sleep && P.Speed < 0.05f)
		{
			St.push_back(P.Id);
		}
		else if (P.Pose == EPose::Walk && P.Speed > 0.05f)
		{
			Wk.push_back(P.Id);
		}
	}
	G.Looks++;
	G.Standers += (long)St.size();
	G.Walkers += (long)Wk.size();
	for (const int I : St)
	{
		const FPerson& P = W.People[(size_t)I];
		int A = -1, B = -1;
		float DA = 1e9f, DB = 1e9f;
		for (const int J : St)
		{
			if (J == I)
			{
				continue;
			}
			const FPerson& Q = W.People[(size_t)J];
			if (std::fabs(Q.Pos.Z - P.Pos.Z) > 1.2f)
			{
				continue;
			}
			const float D = (Q.Pos - P.Pos).Len2D();
			if (D < DA)
			{
				B = A; DB = DA; A = J; DA = D;
			}
			else if (D < DB)
			{
				B = J; DB = D;
			}
			if (J > I && D < 1.3f)
			{
				G.PairN++;
				const float DY = GroupYawDiff(P.Yaw, Q.Yaw);
				G.DYawSum += DY;
				G.SameYaw += DY < 1.f ? 1 : 0;
				G.Tight += D < 0.55f ? 1 : 0;
			}
		}
		if (A < 0 || DA >= 1.3f)
		{
			continue;
		}
		G.Clustered++;
		G.What[(P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id : std::string("-")) + " @ " + W.Places[(size_t)P.Place].Id
			+ (P.WalkWith >= 0 ? " (follower)" : "") + (P.Huddle >= 0 ? " (huddle)" : "")]++;
		G.NnSum += DA;
		G.NnSq += (double)DA * DA;
		G.NnN++;
		G.NnBin[std::min(79, (int)(DA / 0.02f))]++;
		if (B >= 0 && DB < 1.3f)
		{
			const FPerson& QA = W.People[(size_t)A];
			const FPerson& QB = W.People[(size_t)B];
			const V3 U = (QA.Pos - P.Pos).Flat() * (1.f / std::max(0.01f, DA)), V = (QB.Pos - P.Pos).Flat() * (1.f / std::max(0.01f, DB));
			const bool bOpposite = U.X * V.X + U.Y * V.Y < -0.95f;
			const bool bEven = std::fabs(DA - DB) < 0.1f;
			const bool bFacing = GroupYawDiff(P.Yaw, QA.Yaw) < 3.f && GroupYawDiff(P.Yaw, QB.Yaw) < 3.f;
			G.Rowed += bOpposite && bEven && bFacing ? 1 : 0;
			G.Lined += U.X * V.X + U.Y * V.Y < -0.97f && std::fabs(DA - DB) < 0.04f ? 1 : 0;
		}
		// company: a follower stood beside the one they came with
		if (P.WalkWith >= 0)
		{
			const FPerson& L = W.People[(size_t)P.WalkWith];
			const float D = (L.Pos - P.Pos).Len2D();
			const bool bHouse = !P.Household.empty() && P.Household == L.Household;
			if (bHouse && P.Age >= 18 && L.Age >= 18)
			{
				G.CoupleSum += D;
				G.CoupleN++;
				G.CoupleIn += D < 0.42f ? 1 : 0;
			}
			else if (bHouse && (P.Age < 14 || L.Age < 14))
			{
				G.KidSum += D;
				G.KidN++;
			}
			else
			{
				G.MateSum += D;
				G.MateN++;
			}
		}
		if (P.Huddle >= 0 && P.Huddle != P.Id)
		{
			G.HuddleSum += (W.People[(size_t)P.Huddle].Pos - P.Pos).Len2D();
			G.HuddleN++;
		}
		if (P.Pose == EPose::Talk && P.Partner >= 0)
		{
			const FPerson& Q = W.People[(size_t)P.Partner];
			if ((Q.Pos - P.Pos).Len2D() > 0.2f)
			{
				G.TalkOff += GroupYawDiff(P.Yaw, std::atan2(Q.Pos.Y - P.Pos.Y, Q.Pos.X - P.Pos.X) * 57.29578f);
				G.TalkN++;
			}
		}
	}
	// a walker cutting between two of a group (two standing within 1.5 m of each other, the walker on the line between them)
	for (const int I : Wk)
	{
		const FPerson& P = W.People[(size_t)I];
		bool bThrough = false;
		for (size_t X = 0; X < St.size() && !bThrough; X++)
		{
			const FPerson& A = W.People[(size_t)St[X]];
			if ((A.Pos - P.Pos).Len2D() > 1.5f)
			{
				continue;
			}
			for (size_t Y = X + 1; Y < St.size() && !bThrough; Y++)
			{
				const FPerson& B = W.People[(size_t)St[Y]];
				const V3 AB = (B.Pos - A.Pos).Flat();
				const float L = AB.Len2D();
				if (L > 1.5f || L < 0.3f)
				{
					continue;
				}
				const V3 AP = (P.Pos - A.Pos).Flat();
				const float T = (AP.X * AB.X + AP.Y * AB.Y) / (L * L);
				const float Lat = std::fabs(AP.X * AB.Y - AP.Y * AB.X) / L;
				bThrough = T > 0.2f && T < 0.8f && Lat < 0.3f;
			}
		}
		G.Through += bThrough ? 1 : 0;
	}
}

/** GROUPS_DUMP=<file>: the area's slots (their spots) and everybody drawn there now, one line each, for a look by eye
 *  (python3 tools/peoplesim/groups_png.py <file> draws them). */
static void GroupDump(const FWorld& W, const char* Path, const char* Scene)
{
	FILE* F = std::fopen(Path, "a");
	if (!F)
	{
		return;
	}
	std::fprintf(F, "scene %s\n", Scene);
	for (const FSlot& Sl : W.Slots)
	{
		if (!GroupArea(W, Sl.Place))
		{
			continue;
		}
		std::fprintf(F, "slot %.2f %.2f %.1f %d %s", Sl.Pos.X, Sl.Pos.Y, Sl.Yaw, (int)Sl.Users.size(), W.Places[(size_t)Sl.Place].Id.c_str());
		for (const V3& St : Sl.Stands)
		{
			std::fprintf(F, " %.2f,%.2f", St.X, St.Y);
		}
		std::fprintf(F, "\n");
	}
	for (const FPerson& P : W.People)
	{
		if (!SpacingDrawn(W, P) || !GroupArea(W, P.Place) || P.bIndoors)
		{
			continue;
		}
		std::fprintf(F, "person %.2f %.2f %.1f %s %s %s %d %d %d %d %d %.2f\n", P.Pos.X, P.Pos.Y, P.Yaw, PoseName(P.Pose), StateName(P.State),
			P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "-", P.Id, P.WalkWith, P.Huddle, P.Partner, P.Age, P.Speed);
	}
	std::fclose(F);
}

static void GroupPrint(const char* Name, const FGroupStats& G)
{
	const double L = std::max(1L, G.Looks);
	const double Mean = G.NnN ? G.NnSum / G.NnN : 0.0;
	const double Sd = G.NnN ? std::sqrt(std::max(0.0, G.NnSq / G.NnN - Mean * Mean)) : 0.0;
	std::printf("  groups %-20s %5.1f standing (%4.1f with somebody within 1.3 m): ruled rows %4.1f%%, nearest %.2f m sd %.2f, "
		"pairs %.1f%% nearer 0.55 m, facing apart %4.1f deg (%4.1f%% the very same)\n", Name, G.Standers / L, G.Clustered / L,
		G.Clustered ? 100.0 * G.Rowed / G.Clustered : 0.0, Mean, Sd, G.PairN ? 100.0 * G.Tight / G.PairN : 0.0,
		G.PairN ? G.DYawSum / G.PairN : 0.0, G.PairN ? 100.0 * G.SameYaw / G.PairN : 0.0);
	// (the busiest 4 cm of nearest distances: a ruled layout puts most of them there)
	long Peak = 0;
	int PeakAt = 0;
	for (int I = 0; I + 1 < 80; I++)
	{
		if (G.NnBin[I] + G.NnBin[I + 1] > Peak)
		{
			Peak = G.NnBin[I] + G.NnBin[I + 1];
			PeakAt = I;
		}
	}
	std::printf("         ruled: %4.1f%% between two at one distance across, %4.1f%% of the nearest distances within 4 cm of %.2f m\n",
		G.Clustered ? 100.0 * G.Lined / G.Clustered : 0.0, G.NnN ? 100.0 * Peak / G.NnN : 0.0, PeakAt * 0.02 + 0.02);
	std::printf("         company: couples %.2f m (%ld, %ld inside), children %.2f m (%ld), friends %.2f m (%ld); rings %.2f m (%ld); "
		"talk %.1f deg off the partner; walkers through a group %.2f%% (%.1f walking)\n",
		G.CoupleN ? G.CoupleSum / G.CoupleN : 0.0, G.CoupleN, G.CoupleIn, G.KidN ? G.KidSum / G.KidN : 0.0, G.KidN,
		G.MateN ? G.MateSum / G.MateN : 0.0, G.MateN, G.HuddleN ? G.HuddleSum / G.HuddleN : 0.0, G.HuddleN,
		G.TalkN ? G.TalkOff / G.TalkN : 0.0, G.Walkers ? 100.0 * G.Through / G.Walkers : 0.0, G.Walkers / L);
	if (std::getenv("GROUPS_VERBOSE"))
	{
		std::vector<std::pair<long, std::string>> V;
		for (const auto& KV : G.What)
		{
			V.push_back({ KV.second, KV.first });
		}
		std::sort(V.rbegin(), V.rend());
		for (size_t I = 0; I < V.size() && I < 25; I++)
		{
			std::printf("           %6.2f  %s\n", V[I].first / L, V[I].second.c_str());
		}
	}
}

/** spacing: the six hours above. groups (bGroups: run.sh groups [minutes] [verbose]): the promenade and the weekend fair
 *  with the street's conditions the game sets then (the fair open, the evening walk, the dances), for the group quality
 *  lines (GroupPrint); the same bar on bodies in each other. */
static int Spacing(int Argc, char** Argv, bool bGroups = false)
{
	const float Minutes = Argc > 0 ? (float)std::atof(Argv[0]) : (bGroups ? 10.f : 20.f);
	const bool bVerbose = Argc > 1 && std::string(Argv[1]) == "verbose";
	const float Close = 0.42f;
	struct FWhen { const char* Name; int Weekday; float Hour; std::vector<const char*> On; };
	const std::vector<FWhen> Whens = bGroups ? std::vector<FWhen>{
		{ "Saturday fair noon", 5, 12.f, { "wfair_out", "wfair_open", "fair_rides" } },
		{ "Saturday fair evening", 5, 19.75f, { "wfair_out", "wfair_open", "wfair_eve", "fair_rides", "prom_evening", "prom_dances" } },
		{ "Sunday sea front", 6, 13.f, { "wfair_out", "wfair_open", "fair_rides" } },
	} : std::vector<FWhen>{
		{ "Wednesday noon", 2, 12.f, {} }, { "Wednesday evening", 2, 18.5f, {} }, { "Friday bonfire", 4, 20.5f, {} },
		{ "Saturday fair", 5, 11.f, {} }, { "Saturday promenade", 5, 19.5f, {} }, { "Sunday afternoon", 6, 14.f, {} },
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
		for (const char* K : Wh.On)
		{
			W.SetCondition(K, true);
		}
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
		FGroupStats G;
		const int Looks = (int)(Minutes * 30.f);
		for (int L = 0; L < Looks; L++)
		{
			for (int K = 0; K < 20; K++)
			{
				StepBy(0.1f);
			}
			SpacingSample(W, S, Close, bVerbose);
			GroupSample(W, G);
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
		GroupPrint(Wh.Name, G);
		if (const char* DumpTo = std::getenv("GROUPS_DUMP"))
		{
			GroupDump(W, DumpTo, Wh.Name);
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
