// The public buildings' rooms lived in (docs/town_rooms.md): tools/town/town_rooms.py makes the library, the café
// «Тарелка», the department store, both clubs, the sports block, the clinic, the hall, the sanatorium, the school, the
// bridge house's lobby and the two commune canteens walked interiors
// with posts, seats, back slots and chores; PeopleShift.cpp moves the staff about. Included by peoplesim.cpp: run.sh rooms.
//
// Checked over a Wednesday (9:00 to 21:00): every room is a walked place with staff posts; its staff are seen at their
// posts; visitors sit on the real seats and stand at the real spots; whoever is at a back slot is out of sight; everybody
// walking inside keeps to the room's ways (nobody through a wall); the staff do chores of their own role, a while each,
// and come back to a post; a counter nobody stands behind gets somebody within a minute of the hero's standing there; no
// slot is overbooked; with FOptions::Chores 0 nobody leaves a post.
//
// Visitors browse (PeopleBrowse.cpp): whoever stands at a plain visit spot (the store's shoppers, the library's visitors)
// moves on to another free one now and then, by the ways, never sooner than a minute and a half after the last move, never
// in the visit's last minute, at most four times, never to or from a counter's line or the back room, never while
// talking to somebody; with FOptions::Browse 0 nobody moves.

static const char* RoomIds[] = { "P-LIBRARY", "P-CAFE", "P-STORE", "P-CLUB2", "P-CLUB3", "P-T3SPORT", "P-CLINIC", "P-HALL", "P-SANATORIUM",
	"P-BRIDGEHOUSE", "P-SCHOOL", "P-T2H2", "P-T3H3" };
// the first rooms of the list are those the townsfolk visit (the school's pupils are its own, a commune canteen has only
// its cook so far)
static const int RoomsWithVisitors = 10;
static const int RoomBridge = 9, RoomSchool = 10, RoomCanteen = 11;

static float RoomSegDist(const V3& P, const V3& A, const V3& B)
{
	const V3 D = B - A;
	const float L2 = D.X * D.X + D.Y * D.Y + D.Z * D.Z;
	float T = L2 > 1e-6f ? ((P.X - A.X) * D.X + (P.Y - A.Y) * D.Y + (P.Z - A.Z) * D.Z) / L2 : 0.f;
	T = std::max(0.f, std::min(1.f, T));
	return (P - (A + D * T)).Len();
}

static int RoomsDay(float ChoresOpt, float BrowseOpt, bool bPrint)
{
	FWorld W;
	W.Opt.Chores = ChoresOpt;
	W.Opt.Browse = BrowseOpt;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	const int N = (int)(sizeof RoomIds / sizeof RoomIds[0]);
	std::vector<int> Room;
	int Walked = 0, WithPosts = 0, WithChores = 0;
	for (int I = 0; I < N; I++)
	{
		const int Pl = W.FindPlace(RoomIds[I]);
		Room.push_back(Pl);
		if (Pl < 0)
		{
			continue;
		}
		const FPlace& P = W.Places[(size_t)Pl];
		bool bPost = false, bInside = true;
		for (const int S : P.Slots)
		{
			bPost |= W.Slots[(size_t)S].bPost && !W.Slots[(size_t)S].bBack;
			bInside &= W.Slots[(size_t)S].Inside.size() >= 2;
		}
		Walked += !P.bShell && P.bIndoor && bInside ? 1 : 0;
		WithPosts += bPost ? 1 : 0;
		WithChores += P.bChores ? 1 : 0;
	}
	if (bPrint)
	{
		CHECK(Walked == N, "the rooms are walked interiors, every slot with its way in (%d of %d)", Walked, N);
		CHECK(WithPosts == N && WithChores == N, "each has staff posts in sight and chores (%d, %d of %d)", WithPosts, WithChores, N);
	}
	if (Walked != N)
	{
		return 1;
	}
	auto RoomOf = [&](int Place)
	{
		for (int I = 0; I < N; I++)
		{
			if (Room[(size_t)I] == Place)
			{
				return I;
			}
		}
		return -1;
	};
	FClock C = FClock::At(2, 9.f);
	C.Set(W);
	W.Resettle();
	struct FRoom
	{
		double StaffSeen = 0, StaffBack = 0, Seated = 0, Standing = 0, Back = 0, ChoreMin = 0, PupilsSat = 0, PupilsBack = 0;
		int Chores = 0, WrongRole = 0, Short = 0, Returned = 0, PeakSeen = 0;
		int Visits = 0, VisitsMoved = 0, Moves = 0;     // standing visits at a plain spot, how many of them moved on, the moves
		std::set<std::string> Kinds;
	};
	std::vector<FRoom> R((size_t)N);
	// (a visitor's visit: the StateStart it began at, the slot they were at a step ago, when they last changed it, the moves)
	struct FAt { int Slot = -1; double Since = 0; uint8_t Was = 0; double Visit = -1e18; int Last = -1; double MovedAt = 0; int Moves = 0; bool bWalk = false; };
	std::vector<FAt> At(W.People.size());
	int Overbooked = 0, OffWay = 0, BackSeen = 0, SatOnAir = 0, WalkChecks = 0;
	float WorstOff = 0.f;
	std::string WorstWho, ShortWho;
	int BrowseSoon = 0, BrowseLate = 0, BrowseLine = 0, BrowseBack = 0, BrowseTalk = 0, BrowseMost = 0, BrowseLooks = 0, BrowseOff = 0, BrowseEnds = 0, BrowseEndOff = 0;
	int FrontLeft = 0;
	long FrontLooks = 0;
	float BrowseWorst = 0.f;
	int HeroTries = 0, HeroServed = 0;
	double HeroSince = -1;
	V3 HeroPos;
	int HeroRoom = -1;
	const int Steps = 12 * 3600;
	for (int I = 0; I < Steps; I++)
	{
		C.Seconds += 1.0;
		C.Set(W);
		W.Step(1.f);
		W.Events.clear();
		// the hero at a counter nobody stands behind, in the store and the café, every half hour from eleven
		if (ChoresOpt > 0.f && I % 1800 == 0 && W.Hour > 11.f && W.Hour < 18.f && HeroSince < 0)
		{
			const int Pl = Room[(size_t)((I / 1800) % 2 ? 1 : 2)];
			for (const int S : W.Places[(size_t)Pl].Slots)
			{
				const FSlot& Sl = W.Slots[(size_t)S];
				if (Sl.QueueN != 0 || !Sl.Users.empty())
				{
					continue;
				}
				bool bManned = false, bPost = false;
				for (const int T : W.Places[(size_t)Pl].Slots)
				{
					const FSlot& St = W.Slots[(size_t)T];
					if (St.bPost && !St.bBack && (St.Pos - Sl.Pos).Len2D() < 3.f && std::fabs(St.Pos.Z - Sl.Pos.Z) < 1.2f)
					{
						bPost = true;
						bManned |= !St.Users.empty();
					}
				}
				std::vector<int> On;
				W.StaffOnShift(W.Places[(size_t)Pl].Id, "", On);
				if (bPost && !bManned && !On.empty())
				{
					HeroPos = Sl.Pos;
					HeroSince = C.Seconds;
					HeroRoom = Pl;
					HeroTries++;
					W.SetHeroAt(HeroPos, true);
					break;
				}
			}
		}
		if (HeroSince >= 0)
		{
			bool bServed = false;
			for (const FPerson& P : W.People)
			{
				if (P.Place == HeroRoom && P.Slot >= 0 && P.State == EState::Doing && P.Path.empty() && W.Slots[(size_t)P.Slot].bPost
					&& !W.Slots[(size_t)P.Slot].bBack && (P.Pos - HeroPos).Len2D() < 3.2f && P.Activity >= 0 && W.Activities[(size_t)P.Activity].bStaff)
				{
					bServed = true;
				}
			}
			if (bServed || C.Seconds - HeroSince > 150.0)
			{
				HeroServed += bServed ? 1 : 0;
				HeroSince = -1;
				W.SetHeroAt(V3(), false);
			}
		}
		for (const FPerson& P : W.People)
		{
			const int Ri = P.Place >= 0 ? RoomOf(P.Place) : -1;
			FAt& A = At[(size_t)P.Id];
			if (Ri < 0 || P.Slot < 0 || P.Activity < 0)
			{
				A = FAt();
				continue;
			}
			FRoom& Rm = R[(size_t)Ri];
			const FSlot& Sl = W.Slots[(size_t)P.Slot];
			const FActivity& Act = W.Activities[(size_t)P.Activity];
			const bool bDoing = P.State == EState::Doing || P.State == EState::Settling;
			// a visitor's spots through one visit: every change of slot that is not a step up a counter's line is a move
			if (!Act.bStaff && P.State == EState::Doing)
			{
				if (A.Visit != P.StateStart)
				{
					A.Visit = P.StateStart;
					A.Last = P.Slot;
					A.MovedAt = P.StateStart;
					A.Moves = 0;
					A.bWalk = false;
					Rm.Visits += Sl.Kind == "visit" && !Sl.bBack && Sl.Queue < 0 && Sl.Height <= 0.05f && Act.Pose == EPose::Stand ? 1 : 0;
				}
				else if (A.Last != P.Slot)
				{
					const FSlot& Old = W.Slots[(size_t)A.Last];
					const bool bStepUp = Old.Queue >= 0 && Old.Queue == Sl.Queue;
					// the one being served left the counter for another spot: never
					FrontLeft += Old.Queue >= 0 && Old.QueueN == 0 && !bStepUp ? 1 : 0;
					if (!bStepUp)
					{
						Rm.Moves++;
						Rm.VisitsMoved += A.Moves == 0 ? 1 : 0;
						A.Moves++;
						BrowseMost = std::max(BrowseMost, A.Moves);
						BrowseSoon += C.Seconds - A.MovedAt < 89.0 ? 1 : 0;
						BrowseLate += P.Until - W.Time < 60.0 ? 1 : 0;
						BrowseLine += Old.Queue >= 0 || Sl.Queue >= 0 ? 1 : 0;
						BrowseBack += Old.bBack || Sl.bBack || Sl.Height > 0.05f || Sl.Kind != "visit" ? 1 : 0;
						BrowseTalk += P.Partner >= 0 ? 1 : 0;
						A.MovedAt = C.Seconds;
					}
					A.Last = P.Slot;
				}
				FrontLooks += Sl.Queue >= 0 && Sl.QueueN == 0 && P.Path.empty() ? 1 : 0;
				// between two spots: on the room's ways at every step; at the end of it: on the spot
				const bool bWalk = W.Browsing(P);
				if (bWalk)
				{
					float Best = 1e9f;
					for (const int S : W.Places[(size_t)P.Place].Slots)
					{
						const FSlot& Q = W.Slots[(size_t)S];
						for (size_t K = 0; K + 1 < Q.Inside.size() && Best > 0.05f; K++)
						{
							Best = std::min(Best, RoomSegDist(P.Pos, Q.Inside[K], Q.Inside[K + 1]));
						}
					}
					BrowseLooks++;
					BrowseOff += Best > 0.25f ? 1 : 0;
					BrowseWorst = std::max(BrowseWorst, Best);
				}
				else if (A.bWalk && P.Path.empty())
				{
					BrowseEnds++;
					BrowseEndOff += (P.Pos - Sl.Pos).Len() > 0.05f || IsSeated(P.Pose) || P.Pose == EPose::Walk ? 1 : 0;
				}
				A.bWalk = bWalk;
			}
			// on a way inside: by one of the room's ways (a slot's way in, or its last step to the seat)
			if ((P.State == EState::Going || (P.State == EState::Doing && !P.Path.empty())) && P.bIndoors && I % 3 == 0
				&& (P.Pos - W.Places[(size_t)P.Place].Portal).Len2D() < 80.f && std::fabs(P.Pos.Z - Sl.Pos.Z) < 30.f && P.PathI < (int)P.Path.size()
				&& P.Path[(size_t)P.PathI].Kind == 1)
			{
				// (a leg of this room's ways: not the way out of another building on the way here)
				const V3& Next = P.Path[(size_t)P.PathI].P;
				bool bOurs = false;
				for (const int S : W.Places[(size_t)P.Place].Slots)
				{
					const FSlot& Q = W.Slots[(size_t)S];
					for (size_t K = 0; K < Q.Inside.size() && !bOurs; K++)
					{
						bOurs = (Q.Inside[K] - Next).Len() < 0.05f;
					}
				}
				if (!bOurs)
				{
					continue;
				}
				float Best = 1e9f;
				for (const int S : W.Places[(size_t)P.Place].Slots)
				{
					const FSlot& Q = W.Slots[(size_t)S];
					for (size_t K = 0; K + 1 < Q.Inside.size() && Best > 0.05f; K++)
					{
						Best = std::min(Best, RoomSegDist(P.Pos, Q.Inside[K], Q.Inside[K + 1]));
					}
					Best = std::min(Best, RoomSegDist(P.Pos, Q.Approach, Q.Pos));
				}
				WalkChecks++;
				if (Best > 0.25f)
				{
					OffWay++;
					if (Best > WorstOff)
					{
						WorstOff = Best;
						WorstWho = P.Key + " in " + W.Places[(size_t)P.Place].Id;
					}
				}
			}
			if (!bDoing)
			{
				continue;
			}
			if (Act.bStaff)
			{
				if (P.Chore == 2 && Sl.bChore && P.Path.empty())
				{
					Rm.ChoreMin += 1.0 / 60.0;
					Rm.Kinds.insert(Sl.Chore);
					Rm.WrongRole += !Sl.Tag.empty() && ("," + Sl.Tag + ",").find("," + W.RoleNow(P) + ",") == std::string::npos ? 1 : 0;
					BackSeen += W.InsideShell(P) ? 1 : 0;
				}
				else if (Sl.bPost && P.Path.empty() && Sl.Tag == "pupil")
				{
					// the pupils: at a desk or a bench in sight, or in the classes out of sight
					(Sl.bBack ? Rm.PupilsBack : Rm.PupilsSat) += 1.0 / 60.0;
					SatOnAir += !Sl.bBack && IsSeated(P.Pose) && Sl.Height <= 0.05f ? 1 : 0;
					BackSeen += Sl.bBack != W.InsideShell(P) ? 1 : 0;
				}
				else if (Sl.bPost && P.Path.empty())
				{
					(Sl.bBack ? Rm.StaffBack : Rm.StaffSeen) += 1.0 / 60.0;
				}
				// a chore's visit: begun, ended, how long
				// (FPerson::Chore is of the stretch ChoreFor: on the first step of a new one it is still the last stretch's; and
				// at a chore only at a chore's slot)
				const uint8_t Chore = P.ChoreFor == P.StateStart ? P.Chore : (uint8_t)0;
				const uint8_t Now = Chore == 2 && Sl.bChore && P.Path.empty() ? 2 : (Chore == 0 && P.Path.empty() ? 0 : 1);
				if (Now == 2 && A.Was != 2)
				{
					A.Since = C.Seconds;
					Rm.Chores++;
				}
				if (A.Was == 2 && Now != 2)
				{
					if (C.Seconds - A.Since < 25.0 && W.WantedPost(P) < 0 && P.State == EState::Doing)
					{
						Rm.Short++;
						char Buf[256];
						std::snprintf(Buf, sizeof Buf, "; %s (%s) in %s at %.2f after %.0f s, chore state %d, slot %s", P.Key.c_str(), W.RoleNow(P).c_str(), RoomIds[Ri], W.Hour,
							C.Seconds - A.Since, (int)P.Chore, Sl.bChore ? Sl.Chore.c_str() : (Sl.bBack ? "back" : "post"));
						ShortWho = Buf;
					}
				}
				if (Now == 0 && A.Was == 1 && Sl.bPost)
				{
					Rm.Returned++;
				}
				A.Was = Now;
			}
			else if (Sl.bBack)
			{
				Rm.Back += 1.0 / 60.0;
				BackSeen += W.InsideShell(P) ? 0 : 1;
			}
			else if (IsSeated(P.Pose))
			{
				Rm.Seated += 1.0 / 60.0;
				SatOnAir += Sl.Height > 0.05f ? 0 : 1;
			}
			else
			{
				Rm.Standing += 1.0 / 60.0;
			}
		}
		if (bPrint && I == 5 * 3600)
		{
			// two o'clock: who of each room's staff is where
			for (int K = 0; K < N; K++)
			{
				int Duty = 0, AtWork = 0, OnWay = 0, Else = 0;
				std::string What;
				for (const FPerson& P : W.People)
				{
					bool bHere = false;
					for (const FDuty& D : P.Duties)
					{
						bHere |= D.Place == Room[(size_t)K] && (D.Days >> W.Weekday & 1) && (D.From <= D.To ? W.Hour >= D.From && W.Hour < D.To : W.Hour >= D.From || W.Hour < D.To);
					}
					if (!bHere)
					{
						continue;
					}
					Duty++;
					const bool bAt = P.Place == Room[(size_t)K] && P.Activity >= 0 && W.Activities[(size_t)P.Activity].bStaff;
					AtWork += bAt && P.State != EState::Going ? 1 : 0;
					OnWay += bAt && P.State == EState::Going ? 1 : 0;
					if (!bAt)
					{
						Else++;
						What += " " + (P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id : std::string("idle"));
					}
				}
				std::printf("  %-13s 14:00: %d on duty, %d at work, %d on the way, %d elsewhere:%s\n", RoomIds[K], Duty, AtWork, OnWay, Else, What.c_str());
			}
		}
		if (I % 60 == 0)
		{
			std::vector<int> Seen((size_t)N, 0);
			for (const FPerson& P : W.People)
			{
				const int Ri = P.Place >= 0 && P.Slot >= 0 ? RoomOf(P.Place) : -1;
				if (Ri >= 0 && (P.State == EState::Doing || P.State == EState::Settling) && !W.InsideShell(P))
				{
					Seen[(size_t)Ri]++;
				}
			}
			for (int K = 0; K < N; K++)
			{
				R[(size_t)K].PeakSeen = std::max(R[(size_t)K].PeakSeen, Seen[(size_t)K]);
				for (const int S : W.Places[(size_t)Room[(size_t)K]].Slots)
				{
					Overbooked += (int)W.Slots[(size_t)S].Users.size() > W.Slots[(size_t)S].Capacity ? 1 : 0;
				}
			}
		}
	}
	int Chores = 0, WrongRole = 0, Short = 0, Returned = 0, RoomsStaffSeen = 0, RoomsChores = 0, RoomsVisited = 0, Moves = 0;
	std::set<std::string> Kinds;
	for (int K = 0; K < N; K++)
	{
		const FRoom& Rm = R[(size_t)K];
		if (bPrint)
		{
			std::printf("  %-13s staff at posts %5.0f min (back %4.0f), chores %3d (%4.0f min, %zu kinds), visitors seated %5.0f standing %5.0f back %5.0f min, at most %d in sight; %d standing visits, %d of them moved on, %d moves\n",
				RoomIds[K], Rm.StaffSeen, Rm.StaffBack, Rm.Chores, Rm.ChoreMin, Rm.Kinds.size(), Rm.Seated, Rm.Standing, Rm.Back, Rm.PeakSeen, Rm.Visits, Rm.VisitsMoved, Rm.Moves);
			if (Rm.PupilsSat + Rm.PupilsBack > 0.0)
			{
				std::printf("  %-13s pupils in sight %5.0f min, in the classes beyond %6.0f min\n", RoomIds[K], Rm.PupilsSat, Rm.PupilsBack);
			}
		}
		Chores += Rm.Chores;
		Moves += Rm.Moves;
		WrongRole += Rm.WrongRole;
		Short += Rm.Short;
		Returned += Rm.Returned;
		RoomsStaffSeen += Rm.StaffSeen > 120.0 ? 1 : 0;
		RoomsChores += Rm.Chores >= 3 ? 1 : 0;
		RoomsVisited += K < RoomsWithVisitors && Rm.Seated + Rm.Standing + Rm.Back > 30.0 ? 1 : 0;
		Kinds.insert(Rm.Kinds.begin(), Rm.Kinds.end());
	}
	if (!bPrint)
	{
		CHECK(Chores == 0, "with the chores off nobody leaves a post (%d chores)", Chores);
		CHECK(Moves == 0 && BrowseLooks == 0, "with the browsing off no visitor changes spot (%d moves, %d steps of browsing)", Moves, BrowseLooks);
		return 0;
	}
	CHECK(RoomsStaffSeen == N, "in every room the staff are seen at their posts for hours of the day (%d of %d rooms)", RoomsStaffSeen, N);
	CHECK(RoomsVisited >= RoomsWithVisitors - 1, "visitors come to the rooms (%d of %d with more than half an hour of them)", RoomsVisited, RoomsWithVisitors);
	CHECK(R[1].Seated > 300.0, "the café's guests sit at its tables (%.0f person-minutes)", R[1].Seated);
	CHECK(R[0].Seated > 120.0, "the library's readers sit on its seats (%.0f person-minutes)", R[0].Seated);
	CHECK(R[2].Standing > 60.0, "the store's shoppers stand at its counters (%.0f person-minutes)", R[2].Standing);
	CHECK(R[RoomSchool].PupilsSat > 600.0 && R[RoomSchool].PupilsBack > R[RoomSchool].PupilsSat,
		"the school's pupils sit at the desks and benches in sight, the rest in the classes beyond (%.0f and %.0f person-minutes)", R[RoomSchool].PupilsSat, R[RoomSchool].PupilsBack);
	CHECK(R[RoomSchool].Kinds.count("board") && R[RoomSchool].Kinds.count("look"), "a teacher wipes the board, a pupil goes to look at something (%zu kinds of chores at school)",
		R[RoomSchool].Kinds.size());
	CHECK(R[RoomBridge].StaffSeen > 300.0, "the bridge house's desk has a clerk by day, the guard in the evening (%.0f person-minutes)", R[RoomBridge].StaffSeen);
	CHECK(R[RoomCanteen].Kinds.count("wipe") && R[RoomCanteen + 1].Kinds.count("wipe"), "the commune canteens' cooks wipe the tables (%d and %d chores)",
		R[RoomCanteen].Chores, R[RoomCanteen + 1].Chores);
	CHECK(SatOnAir == 0, "nobody sits where there is no seat (%d)", SatOnAir);
	CHECK(BackSeen == 0, "whoever is at a back slot is out of sight, whoever is at a chore in sight (%d wrong)", BackSeen);
	CHECK(WalkChecks > 2000 && OffWay == 0, "everybody walking inside keeps to the rooms' ways (%d off of %d looks; worst %.2f m%s%s)", OffWay, WalkChecks, WorstOff,
		WorstWho.empty() ? "" : ", ", WorstWho.c_str());
	CHECK(RoomsChores >= N - 1 && Chores >= 60, "the staff do chores through the day (%d in all; %d of %d rooms with three or more; %zu kinds)", Chores, RoomsChores, N, Kinds.size());
	CHECK(WrongRole == 0, "... each a chore of their own role (%d not)", WrongRole);
	CHECK(Short == 0, "... staying at it a while unless a customer calls (%d left within 25 s uncalled%s)", Short, ShortWho.c_str());
	CHECK(Returned >= Chores * 8 / 10, "... and coming back to a post (%d of %d)", Returned, Chores);
	CHECK(HeroTries >= 4 && HeroServed >= HeroTries - 1, "the hero at a counter nobody stands behind: somebody comes within two and a half minutes (%d of %d)", HeroServed, HeroTries);
	CHECK(Overbooked == 0, "no slot of a room overbooked (%d)", Overbooked);
	CHECK(R[2].Moves >= 10 && R[2].VisitsMoved >= 8, "the store's shoppers change spot during a visit (%d moves; %d of %d standing visits had one)", R[2].Moves, R[2].VisitsMoved, R[2].Visits);
	CHECK(R[0].Moves >= 10 && R[0].VisitsMoved >= 8, "the library's visitors go from shelf to shelf (%d moves; %d of %d standing visits had one)", R[0].Moves, R[0].VisitsMoved, R[0].Visits);
	CHECK(BrowseSoon == 0 && BrowseLate == 0 && BrowseMost <= 4, "... each after a minute and a half or more at a spot, not in the last minute, four times at most (%d sooner, %d late, at most %d a visit; %d moves in all)",
		BrowseSoon, BrowseLate, BrowseMost, Moves);
	CHECK(BrowseLine == 0 && BrowseBack == 0 && BrowseTalk == 0, "... never to or from a counter's line, the back room or a seat, never while talking (%d, %d, %d)", BrowseLine, BrowseBack, BrowseTalk);
	CHECK(BrowseLooks > 200 && BrowseOff == 0 && BrowseEnds > 0 && BrowseEndOff == 0, "nobody browsing is off the ways, and each ends on the spot (%d off of %d looks, worst %.2f m; %d of %d ends off)",
		BrowseOff, BrowseLooks, BrowseWorst, BrowseEndOff, BrowseEnds);
	CHECK(FrontLooks > 600 && FrontLeft == 0, "nobody at the front of a line leaves it to browse (%d left; %ld person-seconds at a front)", FrontLeft, FrontLooks);
	return 0;
}

static int Rooms()
{
	std::printf("the public buildings' rooms (a Wednesday, 9:00 to 21:00):\n");
	if (RoomsDay(1.f, 1.f, true))
	{
		Failures++;
		return 1;
	}
	RoomsDay(0.f, 0.f, false);
	return Failures ? 1 : 0;
}
