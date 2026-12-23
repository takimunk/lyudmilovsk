// The hero on any seat of the game and the town's people (run.sh test, run.sh heroseats): beyond the public benches
// (hero_bench_people.h) the life has seats laid where the game's own are: the diner's booths (Diner/layout.json, two hero
// seats a bench side round one life seat in its middle), a friend's sofa and kitchen seat (the tea), the kiosks' shelter
// benches, the sanatorium's lobby benches, the doctors' chairs... The seat he sits on is found by where it is
// (FWorld::SeatSlotNear, from AHeroCharacter::SitOn's frame: UPeopleLifeSubsystem::SyncHeroSeat) and held (HoldHeroSlot):
// nobody of the life is sent or wanders to it, nor sits down by theirs into it, nor is a friend asked to sit beside him
// given it.

static int HeroSeats()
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
	struct FCase
	{
		const char* What;
		const char* Place;
		const char* Kind;       // the slot's kind
		float Fwd, Side;        // the hero's seat frame from the life's seat (m: the way it faces, to its right)
	};
	// (a city thing's seat frame is 0.20 m ahead of its middle: LyudCityThings SitOn; a diner booth's two seats a side are the
	// bench's ends, 0.23 m toward the table and 0.20 m to either side of the life's one in its middle: Diner/layout.json
	// hero_seats against tools/people_map.py booth_benches)
	const FCase Cases[] = {
		{ "diner booth", "diner", "booth_seat", 0.23f, 0.20f },
		{ "diner booth (its other end)", "diner", "booth_seat", 0.23f, -0.20f },
		{ "a friend's sofa (tea)", "W2-D025", "sofa", 0.2f, 0.f },
		{ "kiosk shelter bench", "P-KIOSK1", "", 0.04f, 0.f },
		{ "sanatorium lobby bench", "P-SANATORIUM-BENCHES", "", 0.2f, 0.f },
		{ "the Wave's bench", "P-WAVE-BENCHES", "", 0.2f, 0.f },
		{ "a doctor's chair", "P-CLINIC", "", 0.2f, 0.f },
	};
	for (const FCase& K : Cases)
	{
		const int Pl = W.FindPlace(K.Place);
		int Seat = -1;
		if (Pl >= 0)
		{
			for (const int S : W.Places[(size_t)Pl].Slots)
			{
				const FSlot& Sl = W.Slots[(size_t)S];
				if (Seat < 0 && Sl.Height > 0.f && Sl.Thing.empty() && Sl.Queue < 0 && (!*K.Kind || Sl.Kind == K.Kind))
				{
					Seat = S;
				}
			}
		}
		CHECK(Seat >= 0, "%s: a life seat at %s", K.What, K.Place);
		if (Seat < 0)
		{
			continue;
		}
		const FSlot& Sl = W.Slots[(size_t)Seat];
		const float Yaw = Sl.Yaw * 3.14159265f / 180.f;
		const V3 Fw(std::cos(Yaw), std::sin(Yaw), 0.f), Rt(-std::sin(Yaw), std::cos(Yaw), 0.f);
		const V3 Front(Sl.Pos.X + Fw.X * K.Fwd + Rt.X * K.Side, Sl.Pos.Y + Fw.Y * K.Fwd + Rt.Y * K.Side, Sl.Pos.Z);
		// where a friend is asked to sit by: 45 cm under his capsule's middle (ULyudFriends::TickBench), his hips over the cushion
		const V3 HeroAt(Front.X - Fw.X * 0.2f, Front.Y - Fw.Y * 0.2f, Sl.Pos.Z + 0.96f - 0.45f);
		const int Found = W.SeatSlotNear(Front);
		CHECK(Found == Seat, "%s: the seat under him found by where it is (slot %d, his %d)", K.What, Found, Seat);
		// as it was (nothing held): who is sent to sit beside him is given the seat he sits on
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
		// nothing of the life is sent to it now: anybody ordered to anything at the place, nearest his seat first (FWorld::Order
		// takes the fitting slot nearest the point: PickSlot's and SlotFits' test), on a copy of the town; as it was (nothing
		// held) the first of them was given his seat
		auto Probe = [&](int& OutTried)
		{
			FWorld Pr = W;
			int Sent = 0;
			OutTried = 0;
			// (every third of the town, and all who live there: a flat's sofa is only ever ordered to its own people, and with
			// only every third tried the one of them in the sample being out in town left nobody tried at all, "0 of 0")
			for (int Id = 0; Id < (int)Pr.People.size(); Id++)
			{
				const FPerson& P = Pr.People[(size_t)Id];
				if (Id % 3 != 0 && P.Home != Pl)
				{
					continue;
				}
				if (P.State == EState::Away || P.State == EState::Riding || P.Slot == Seat)
				{
					continue;
				}
				for (const FActivity& A : Pr.Activities)
				{
					if (!A.bAway && Pr.Order(Id, A.Id, K.Place, &Front))
					{
						OutTried++;
						Sent += Pr.People[(size_t)Id].Slot == Seat ? 1 : 0;
						break;
					}
				}
			}
			return Sent;
		};
		int Tried = 0;
		const int SentWas = Probe(Tried);
		std::printf("        (nothing held, as before: of %d ordered to %s, %d given his seat)\n", Tried, K.Place, SentWas);
		W.HoldHeroSlot(Found);
		const int Sent = Probe(Tried);
		CHECK(Tried > 0 && Sent == 0, "%s: held, nobody ordered to the place is given his seat (%d of %d)", K.What, Sent, Tried);
		int Friend = -1;
		for (int Id = 0; Id < (int)W.People.size() && Friend < 0; Id++)
		{
			const FPerson& P = W.People[(size_t)Id];
			if (P.State != EState::Away && P.State != EState::Riding && P.Pose != EPose::Sleep && P.Slot != Seat && W.OrderBeside(Id, HeroAt, 2.6f, 15.0))
			{
				Friend = Id;
			}
		}
		if (Friend >= 0)
		{
			CHECK(W.People[(size_t)Friend].Slot != Seat, "%s: the friend sent to sit beside him takes another seat (slot %d, his %d)", K.What,
				W.People[(size_t)Friend].Slot, Seat);
		}
		else
		{
			std::printf("        (%s: no seat free beside him for a friend)\n", K.What);
		}
		// an hour there: nobody new on his seat (one already sitting there when he sat down was sat in by him: none at the start)
		std::vector<int> Before = Sl.Users;
		int SatInHim = 0;
		FClock T = C;
		for (int I = 0; I < 3600; I++)
		{
			T.Seconds += 1.0;
			T.Set(W);
			W.Step(1.f);
			for (const int U : Sl.Users)
			{
				const bool bOld = std::find(Before.begin(), Before.end(), U) != Before.end();
				SatInHim += !bOld && W.People[(size_t)U].Slot == Seat ? 1 : 0;
			}
		}
		CHECK(SatInHim == 0, "%s: an hour there, nobody new sent to his seat (%d person-seconds)", K.What, SatInHim);
		W.HoldHeroSlot(-1);
		CHECK(!Sl.bHeld, "%s: up again, the seat is the town's", K.What);
	}
	// a seat the life has none of: nothing held (a train's, a cabin's, the restaurant's hero tables: 2.6 m and more from its seats)
	CHECK(W.SeatSlotNear(V3(0.f, 0.f, 5000.f)) < 0, "a seat with no life seat under it holds nothing");
	// a fair ride's seat is carried round (Seat >= 0): the rides keep the hero's seat 0 apart; never found by where it is
	int Ride = -1;
	for (int S = 0; S < (int)W.Slots.size() && Ride < 0; S++)
	{
		Ride = W.Slots[(size_t)S].Seat >= 0 && W.Slots[(size_t)S].Height > 0.f ? S : -1;
	}
	if (Ride >= 0)
	{
		CHECK(W.SeatSlotNear(W.Slots[(size_t)Ride].Pos) != Ride, "a ride's seat is not held by where it is");
	}
	return Failures > Fails0 ? 1 : 0;
}
