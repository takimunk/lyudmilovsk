// The hero on a public bench (ULyudBenchSit) and the town's people on the same bench (run.sh test, run.sh herobench).
// The benches of City/public_spaces.json are the life's places of the same id, slot for slot: the seat he sits on is held
// for the life (FWorld::HoldHeroSlot) so nobody is sent to sit down in him, a friend coming to sit beside him
// (UPeopleLifeSubsystem::SitBeside, as ULyudFriends::TickBench asks it) takes the next seat, and a seat somebody sits on or
// is on the way to is not his (FWorld::SlotTaken).

static int HeroBench()
{
	const int Fails0 = Failures;
	FWorld W;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	FClock C = FClock::At(2, 15.f);
	C.Set(W);
	W.Step(0.1f);
	// a public bench (S-BENCH-*: City/public_spaces.json's, the life's place of the same id) with two seats free: he sits on
	// the first of them, a seat nobody sits on or is on the way to (ULyudBenchSit offers no other)
	int Bench = -1, Seat = -1;
	for (int I = 0; I < (int)W.Places.size() && Bench < 0; I++)
	{
		const FPlace& Pl = W.Places[(size_t)I];
		if (Pl.Id.rfind("S-BENCH-", 0) != 0)
		{
			continue;
		}
		int Free = 0, First = -1;
		for (const int S : Pl.Slots)
		{
			if (!W.SlotTaken(S) && W.Slots[(size_t)S].Capacity == 1)
			{
				Free++;
				First = First < 0 ? S : First;
			}
		}
		if (Free >= 2)
		{
			Bench = I;
			Seat = First;
		}
	}
	CHECK(Seat >= 0, "a public bench with two free seats, he sits on one (%s)", Bench >= 0 ? W.Places[(size_t)Bench].Id.c_str() : "-");
	if (Seat < 0)
	{
		return 1;
	}
	const FSlot& Sl = W.Slots[(size_t)Seat];
	// where ULyudBenchSit puts him: his capsule's middle 96 cm over the floor, 18 cm in front of the cushion's edge; the friend
	// is asked to sit by a point 45 cm under it (ULyudFriends::TickBench)
	const float Yaw = Sl.Yaw * 3.14159265f / 180.f;
	const V3 HeroAt(Sl.Pos.X + 0.18f * std::cos(Yaw), Sl.Pos.Y + 0.18f * std::sin(Yaw), Sl.Pos.Z + 0.96f - 0.45f);
	// as it was (nothing held): who is asked to sit beside him is given his own seat, the nearest to the point asked
	{
		FWorld Was;
		if (Was.Load(DataDir, AnimalsDir))
		{
			Was.AssignHomes();
			AttachRail(Was);
			C.Set(Was);
			Was.Step(0.1f);
			for (int Id = 0; Id < (int)Was.People.size(); Id++)
			{
				const FPerson& P = Was.People[(size_t)Id];
				if (P.State != EState::Away && P.State != EState::Riding && P.Pose != EPose::Sleep && Was.OrderBeside(Id, HeroAt, 2.6f, 15.0))
				{
					std::printf("        (nothing held, as before: %s sent to sit beside him is given slot %d, his %d)\n", P.Key.c_str(),
						Was.People[(size_t)Id].Slot, Seat);
					break;
				}
			}
		}
	}
	W.HoldHeroSlot(Seat);
	CHECK(Sl.bHeld, "the seat he sits on is held for the life");
	// a friend comes to sit beside him: anybody the life can seat there
	int Friend = -1;
	for (int Id = 0; Id < (int)W.People.size() && Friend < 0; Id++)
	{
		const FPerson& P = W.People[(size_t)Id];
		if (P.State == EState::Away || P.State == EState::Riding || P.Pose == EPose::Sleep)
		{
			continue;
		}
		if (W.OrderBeside(Id, HeroAt, 2.6f, 15.0))
		{
			Friend = Id;
		}
	}
	CHECK(Friend >= 0, "somebody can be sent to sit beside him");
	if (Friend >= 0)
	{
		const int Got = W.People[(size_t)Friend].Slot;
		CHECK(Got != Seat, "the friend sent to sit beside him takes another seat, not his (%s slot %d, his %d)",
			Got >= 0 ? W.Places[(size_t)W.Slots[(size_t)Got].Place].Id.c_str() : "-", Got, Seat);
		CHECK(Got >= 0 && W.SlotTaken(Got), "the seat the friend is on the way to is not offered to him");
	}
	// nobody of the town picks his seat while he sits there (an hour of the afternoon, the benches in use)
	int SatInHim = 0;
	for (int I = 0; I < 3600; I++)
	{
		C.Seconds += 1.0;
		C.Set(W);
		W.HoldHeroSlot(Seat);
		W.Step(1.f);
		for (const int U : W.Slots[(size_t)Seat].Users)
		{
			SatInHim += W.People[(size_t)U].Slot == Seat ? 1 : 0;
		}
	}
	CHECK(SatInHim == 0, "an hour on the bench: nobody sits down in him (%d person-seconds on his seat)", SatInHim);
	W.HoldHeroSlot(-1);
	CHECK(!Sl.bHeld, "up from the bench: the seat is the town's again");
	return Failures > Fails0 ? 1 : 0;
}
