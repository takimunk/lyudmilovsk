// tools/peoplesim/run.sh soak [part] [look_s] [hours]: a long soak of the town's bodies (docs/people_spacing.md, "The soak").
// The town is loaded as the game loads it (SettleBatch 24, the manners, the railway) and played for a week of each season,
// the festival days of festivals.json and a storm with its amber morning, with each day's weather (temperature, rain or
// snow, wind, cloud) and the conditions the game sends then: the street's (LyudStreet::Conditions: the weekend fair Friday
// to Sunday, the promenade's evenings and dances, the hall's dances, the barrel on a hot day, ...), the winter's (the rink,
// the walrus hour, the banya, as ULyudWinterPlay's defaults have them) and the festivals' gatherings (as
// ULyudFestivalSubsystem sends them: a venue to the highest priority, the day off). Played at 1 s steps; every 15 s of the
// game (after a second at 10 Hz, as the game steps it) everybody drawn is looked at:
//   overlap    two drawn bodies nearer than 0.42 m on one floor (as run.sh spacing), per look; still: both standing or sitting
//   furniture  a standing or walking body within 0.25 m of a seat, bench, bed or table point (a slot with a seat height) that
//              is not theirs (their slot, the one they hold, the one they last sat on): a body inside a bench or a sofa (the
//              seat clips' standing point is 0.3 m in front of the seat; the sim knows no other furniture's footprint)
//   seat2      two sitting on one seat: a capacity-1 seat with two seated at it, or two seated bodies nearer than 0.4 m
//   release    a crowd let out (10+ ending what they did at one place within two minutes: a film, the dances, a class; a
//              holiday's gathering counted over the places of its kind; 6+ off one train or cable car): the most pairs in
//              each other with one of them in it over the next 5 minutes
// Each part ends with "SOAK <part> <metric> <value>" rows (python3 tools/peoplesim/soak_table.py <dir> [<dir>]: a table).
// Parts (a few minutes each, to be run one by one or side by side): winter1/2, spring1/2, summer1/2, autumn1/2 (a week each
// in two halves: January, April, July, October 2027), fest1..fest4 (the festivals' days of 2027), storm; "all" every part.
// SOAK_SPAN=2027-01-15,18,5 run.sh soak span: a span of one's own. SOAK_DATE: only that date's span of a part. SOAK_PLACE:
// every pair at that place, with where each stands against their spot. SOAK_PAIRS: run.sh spacing's verbose lines.
// Included by peoplesim.cpp.

#include "People/CircleFestivals.h"
#include "People/StreetLifeModel.h"

namespace SoakPeople
{
	struct FSoakSpan
	{
		int Y, M, D;            // the date it starts on
		float From, Hours;      // the hour it starts at, how long it goes on
	};

	struct FSoakPart
	{
		const char* Name;
		std::vector<FSoakSpan> Spans;   // each a jump (the life resettled) then played on
		bool bStorm = false;
	};

	struct FSoakCounts
	{
		long Looks = 0, Drawn = 0;
		long Pairs = 0, Still = 0, MaxPairs = 0;
		long FurnStand = 0, FurnWalk = 0;
		long SeatTwin = 0, SeatClose = 0;
		long Releases = 0, ReleaseMax = 0, ReleaseSum = 0;
		std::map<std::string, long> PairPlace, PairKind, FurnPlace, FurnKind, SeatPlace;
		std::vector<std::string> ReleaseLines, FurnSeen, SeatSeen;
	};

	/** The days' weather: a dry or wet day, its warmest and coldest, the wind, by the season (0 winter .. 3 autumn); the same
	 *  for the same date. */
	struct FSoakWeather
	{
		int Season = 1;
		bool bStorm = false;
		static uint32_t Hash(uint32_t X)
		{
			X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
			return X;
		}
		static float Roll(int Key, int Salt) { return (Hash((uint32_t)Key * 2654435761U + (uint32_t)Salt * 97U) & 0xFFFF) / 65535.f; }
		LyudStreet::FSky At(int Key, float H) const
		{
			LyudStreet::FSky S;
			static const float Lo[4] = { -13.f, 3.f, 18.f, 3.f }, Hi[4] = { -4.f, 14.f, 31.f, 12.f };
			const float Warm = Lo[Season] + (Hi[Season] - Lo[Season]) * (0.4f + 0.6f * Roll(Key, 1));
			const float Cold = Warm - (Season == 2 ? 9.f : 6.f) - 3.f * Roll(Key, 2);
			// the warmest at 15:00, the coldest at 05:00
			const float T = 0.5f - 0.5f * std::cos((H - 5.f) / 10.f * 3.14159f);
			S.TempC = H >= 5.f && H <= 15.f ? Cold + (Warm - Cold) * T : Cold + (Warm - Cold) * (0.5f + 0.5f * std::cos((std::fmod(H + 9.f, 24.f)) / 14.f * 3.14159f));
			S.Wind = 2.f + 8.f * Roll(Key, 3) + (Season == 3 || Season == 0 ? 3.f : 0.f);
			S.Cloud = 0.2f + 0.7f * Roll(Key, 4);
			// rain (snow in the winter): about a day in three, one spell of two to five hours; a summer one an afternoon shower
			const float Wet = Roll(Key, 5);
			const float Odds = Season == 2 ? 0.3f : 0.4f;
			if (Wet < Odds)
			{
				const float Start = Season == 2 ? 13.f + 4.f * Roll(Key, 6) : 6.f + 14.f * Roll(Key, 6);
				const float Len = Season == 2 ? 0.7f + 1.5f * Roll(Key, 7) : 2.f + 3.f * Roll(Key, 7);
				if (H >= Start && H < Start + Len)
				{
					S.Rain = Season == 2 ? 4.f + 8.f * Roll(Key, 8) : 0.4f + 2.5f * Roll(Key, 8);
					S.Cloud = 0.95f;
				}
			}
			if (Season == 0)
			{
				S.Snow = 1.f;
			}
			if (bStorm)
			{
				// the storm: from the morning to the night, pouring and a gale, then clearing
				if (H >= 7.f && H < 22.f)
				{
					S.Rain = 6.f + 10.f * (0.5f + 0.5f * std::sin(H * 1.7f));
					S.Wind = 16.f + 6.f * (0.5f + 0.5f * std::sin(H * 0.9f));
					S.Cloud = 1.f;
					S.TempC = std::min(S.TempC, 9.f);
				}
			}
			return S;
		}
	};

	static float SoakSun(int Doy, bool bSet)
	{
		const float C = std::cos((Doy - 172) / 365.f * 6.2832f);
		return bSet ? 18.9f + 2.4f * C : 6.4f - 2.f * C;
	}

	/** Pairs nearer than Close among the drawn, on one floor; with a set of the released, only pairs with one of them. */
	static long OverlapPairs(const FWorld& W, const std::vector<uint8_t>* Only, float Close)
	{
		std::unordered_map<int64_t, std::vector<int>> Cells;
		auto Key = [](int X, int Y) { return ((int64_t)X << 32) ^ (int64_t)(uint32_t)Y; };
		for (const FPerson& P : W.People)
		{
			if (SpacingDrawn(W, P))
			{
				Cells[Key((int)std::floor(P.Pos.X), (int)std::floor(P.Pos.Y))].push_back(P.Id);
			}
		}
		long N = 0;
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
						const FPerson& Q = W.People[(size_t)J];
						if (J <= P.Id || std::fabs(Q.Pos.Z - P.Pos.Z) > 1.2f || (Q.Pos - P.Pos).Len2D() >= Close)
						{
							continue;
						}
						if (Only && !(*Only)[(size_t)P.Id] && !(*Only)[(size_t)J])
						{
							continue;
						}
						N++;
					}
				}
			}
		}
		return N;
	}

	class FSoak
	{
	public:
		FWorld W;
		LyudPeople::FManners Manners;
		LyudFest::FCalendar Cal;
		FSoakWeather Wx;
		FSoakCounts S;
		double Seconds = 0.0;           // since 2001-01-01 00:00 (a Monday: FWorld::Week, DayIndex)
		std::vector<int> FurnSlots;
		std::unordered_map<int64_t, std::vector<int>> FurnCells;
		std::set<std::string> GatherOn;
		std::vector<uint8_t> WasDoing;  // at the last look: doing something out of home (1), riding (2)
		std::vector<int> WasPlace, WasAct, LastSeat;
		// a body on its feet nearer a seat's point than this is in it (the seat clips stand 0.3 m in front: SeatApproach)
		const float FurnNear = 0.25f;
		struct FRelease { std::string Key; double At; std::vector<int> Who; long Max = 0; long Sum = 0; int Looks = 0; };
		std::map<std::string, std::vector<std::pair<double, int>>> Leaving;   // key -> (time, person) in the last two minutes
		std::vector<FRelease> Open;
		std::map<std::string, double> LastRelease;
		int PlanKey = -1;
		LyudStreet::FDayPlan Plan;
		int CircleDay = INT_MIN;
		bool bCounting = false;
		int CrossSeats = 0;
		bool bPairsVerbose = std::getenv("SOAK_PAIRS") != nullptr;

		static int64_t CellKey(int X, int Y) { return ((int64_t)X << 32) ^ (int64_t)(uint32_t)Y; }

		bool Load()
		{
			W.Opt.SettleBatch = 24;
			if (!W.Load(DataDir, AnimalsDir))
			{
				std::printf("load failed: %s\n", W.LastError.c_str());
				return false;
			}
			W.AssignHomes();
			AttachRail(W);
			if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
			{
				Manners.Bind(W);
				Manners.ApplyLikes(W);
			}
			Cal.Load(ReadFile(std::string(DataDir) + "/festivals.json"));
			for (int I = 0; I < (int)W.Slots.size(); I++)
			{
				const FSlot& Sl = W.Slots[(size_t)I];
				if (Sl.Place < 0 || Sl.bBack || W.Places[(size_t)Sl.Place].bShell || Sl.Seat >= 0)
				{
					continue;
				}
				if (Sl.Height > 0.f || Sl.Kind == "bench" || Sl.Kind == "table" || Sl.Kind == "counter")
				{
					FurnSlots.push_back(I);
					FurnCells[CellKey((int)std::floor(Sl.Pos.X), (int)std::floor(Sl.Pos.Y))].push_back(I);
				}
			}
			// seats of two places on one spot (MergeTwinSeats closes twins within a place only)
			for (size_t A = 0; A < FurnSlots.size(); A++)
			{
				const FSlot& SA = W.Slots[(size_t)FurnSlots[A]];
				for (size_t B = A + 1; B < FurnSlots.size(); B++)
				{
					const FSlot& SB = W.Slots[(size_t)FurnSlots[B]];
					if (SA.Place == SB.Place || SA.Capacity <= 0 || SB.Capacity <= 0 || std::fabs(SA.Pos.X - SB.Pos.X) > 0.8f || std::fabs(SA.Pos.Y - SB.Pos.Y) > 0.8f
						|| std::fabs(SA.Pos.Z - SB.Pos.Z) > 0.6f || (SA.Pos - SB.Pos).Len2D() >= (SA.Capacity > 1 || SB.Capacity > 1 ? 0.8f : 0.42f))
					{
						continue;
					}
					if (CrossSeats++ < 12 || std::getenv("SOAK_VERBOSE"))
					{
						std::printf("    seats of two places on one spot: %s %s (cap %d) and %s %s (cap %d) %.2f m apart\n", W.Places[(size_t)SA.Place].Id.c_str(), SA.Kind.c_str(),
							SA.Capacity, W.Places[(size_t)SB.Place].Id.c_str(), SB.Kind.c_str(), SB.Capacity, (SA.Pos - SB.Pos).Len2D());
					}
				}
			}
			std::printf("  seats of two places on one spot: %d\n", CrossSeats);
			if (std::getenv("SOAK_SEATS"))
			{
				// (the outdoor seats with no approach of their own: what is in front of and behind them)
				std::map<std::string, int> Kinds;
				for (const int Si : FurnSlots)
				{
					const FSlot& Sl = W.Slots[(size_t)Si];
					const FPlace& Pl = W.Places[(size_t)Sl.Place];
					if (Pl.bIndoor || (Sl.Approach - Sl.Pos).Len2D() > 0.01f)
					{
						continue;
					}
					const float A = Sl.Yaw / 57.29578f;
					const V3 F = Sl.Pos + V3(std::cos(A) * 0.3f, std::sin(A) * 0.3f, 0.f), B = Sl.Pos - V3(std::cos(A) * 0.3f, std::sin(A) * 0.3f, 0.f);
					char K[200];
					std::snprintf(K, sizeof K, "%s/%s front %s back %s", Pl.Kind.c_str(), Sl.Kind.c_str(), W.Ground.Walkable(F.X, F.Y) ? "walk" : "-", W.Ground.Walkable(B.X, B.Y) ? "walk" : "-");
					Kinds[K]++;
				}
				for (const auto& KV : Kinds) std::printf("    %4d %s\n", KV.second, KV.first.c_str());
			}
			WasDoing.assign(W.People.size(), 0);
			WasPlace.assign(W.People.size(), -1);
			WasAct.assign(W.People.size(), -1);
			LastSeat.assign(W.People.size(), -1);
			return true;
		}

		int DayIndex() const { return (int)std::floor(Seconds / 86400.0); }
		LyudFest::FDate Date() const
		{
			LyudFest::FDate E;
			E.Y = 2001;
			return LyudFest::CivilFromDays(LyudFest::DaysFromCivil(E) + DayIndex());
		}
		float HourNow() const { return (float)std::fmod(Seconds / 3600.0, 24.0); }
		int DateKey() const { const LyudFest::FDate D = Date(); return D.Y * 10000 + D.M * 100 + D.D; }

		void SetClock()
		{
			const LyudFest::FDate D = Date();
			W.Hour = HourNow();
			W.Weekday = DayIndex() % 7;
			W.Week = DayIndex() / 7;
			LyudFest::FDate Jan1 = D;
			Jan1.M = 1;
			Jan1.D = 1;
			const int Doy = LyudFest::DaysFromCivil(D) - LyudFest::DaysFromCivil(Jan1);
			W.Sunrise = SoakSun(Doy, false);
			W.Sunset = SoakSun(Doy, true);
			W.bSunUp = W.Hour > W.Sunrise && W.Hour < W.Sunset;
			W.SunYaw = W.Hour < 12.f ? 0.f : 30.f;
		}

		/** The weather, the street's and the winter's conditions, the festivals' gatherings and the day off: as the game sends them. */
		void SetWorld()
		{
			const LyudFest::FDate D = Date();
			const float H = HourNow();
			const int Key = DateKey();
			const LyudStreet::FSky Sky = Wx.At(Key, H);
			W.Rain = Sky.Rain;
			W.bRain = Sky.Rain > 0.25f;
			W.TempC = Sky.TempC;
			W.Wind = Sky.Wind;
			W.Gloom = std::clamp(0.6f * Sky.Cloud + 0.35f * std::min(1.f, Sky.Rain / 4.f), 0.f, 1.f);
			if (Key != PlanKey)
			{
				PlanKey = Key;
				Plan = LyudStreet::PlanDay(D.Y, D.M, D.D, W.Weekday, [&](float Hr) { return Wx.At(Key, Hr); });
			}
			// the festivals: the phases running now, each venue to the highest priority's (At gives them so)
			const std::vector<LyudFest::FActive> On = Cal.At(D, H);
			std::set<std::string> Want, Claimed;
			bool bFest = false;
			for (const LyudFest::FActive& A : On)
			{
				const LyudFest::FFestival& F = Cal.Festivals[(size_t)A.Festival];
				bFest |= F.Rule != "weekly";
				for (const int Pi : A.Phases)
				{
					const LyudFest::FPhase& Ph = F.Phases[(size_t)Pi];
					if (!Claimed.insert(Ph.Venue).second)
					{
						continue;
					}
					const std::string Id = F.Id + "." + Ph.Id;
					Want.insert(Id);
					if (!GatherOn.count(Id))
					{
						const EGatherMode Mode = Ph.Mode == "watch" ? EGatherMode::Watch : Ph.Mode == "sit" ? EGatherMode::Sit
							: Ph.Mode == "fair" ? EGatherMode::Fair : EGatherMode::Mingle;
						const std::string Where = Ph.Face == "stage" && Ph.Venue == "square" && W.FindPlace("S-SQUARE-AUDIENCE") >= 0 ? std::string("S-SQUARE-AUDIENCE") : Ph.Venue;
						W.SetGathering(Id, Where, std::fmod(Ph.From + 48.f, 24.f), std::fmod(Ph.To + 48.f, 24.f), Ph.Pull, Mode, false, V3());
						GatherOn.insert(Id);
					}
				}
			}
			for (auto It = GatherOn.begin(); It != GatherOn.end();)
			{
				if (!Want.count(*It))
				{
					W.ClearGathering(*It);
					It = GatherOn.erase(It);
				}
				else
				{
					++It;
				}
			}
			W.bDayOff = Cal.IsDayOff(D);
			if (W.DayIndex() != CircleDay)
			{
				CircleDay = W.DayIndex();
				std::vector<int> Days;
				LyudPeople::CircleFestivalDays(Cal, CircleDay, Days);
				W.SetFestivalDays(Days);
			}
			LyudStreet::FNow N;
			N.Year = D.Y;
			N.Month = D.M;
			N.Day = D.D;
			N.Weekday = W.Weekday;
			N.Hour = H;
			N.Sky = Sky;
			N.Sunset = W.Sunset;
			N.bFestival = bFest;
			const uint32_t Bits = LyudStreet::Conditions(N, Plan);
			for (int I = 0; I < LyudStreet::NumConds; I++)
			{
				W.SetCondition(LyudStreet::CondName(I), (Bits & (1u << I)) != 0);
			}
			// the winter (WinterPlayModel's FParams defaults): the pond's ice from 15 December to 15 March, open when frozen
			// hard (a cold spell: here the winter's week); busy at the holidays' weekends and days off; the walruses' Sunday
			// morning in December to March; the banya Wednesday, Friday to Sunday 14-22
			const int MD = D.M * 100 + D.D;
			const bool bIce = (MD >= 1215 || MD < 315) && W.TempC < 5.f;
			W.SetCondition("rink", bIce && Wx.Season == 0);
			W.SetCondition("rink_busy", bIce && Wx.Season == 0 && (W.bDayOff || ((MD >= 1229 || MD <= 110) && W.Weekday >= 5)));
			W.SetCondition("walrus", (D.M == 12 || D.M <= 3) && W.Weekday == 6 && H >= 8.5f && H < 11.f);
			W.SetCondition("banya", (W.Weekday == 2 || W.Weekday >= 4) && H >= 14.f && H < 22.f);
		}

		void Step(float Dt)
		{
			const double Was = W.Time;
			Seconds += Dt;
			SetClock();
			W.Time = Was;
			W.Step(Dt);
			W.Events.clear();
		}

		void Jump(const FSoakSpan& Sp)
		{
			LyudFest::FDate E;
			E.Y = 2001;
			LyudFest::FDate D;
			D.Y = Sp.Y;
			D.M = Sp.M;
			D.D = Sp.D;
			Seconds = (LyudFest::DaysFromCivil(D) - LyudFest::DaysFromCivil(E)) * 86400.0 + Sp.From * 3600.0;
			SetClock();
			W.Time += 1.0;
			SetWorld();
			W.Resettle();
			for (auto& KV : Leaving) KV.second.clear();
			Open.clear();
		}

		/** One look: the four counts, and the crowds let out. */
		void Look()
		{
			const float Close = 0.42f;
			S.Looks++;
			const long Before = S.Pairs;
			FSpacingStats Sp;
			SpacingSample(W, Sp, Close, bPairsVerbose && S.Looks % 12 == 0);
			S.Drawn += Sp.Drawn;
			S.Pairs += Sp.Pairs;
			S.Still += Sp.Still;
			S.MaxPairs = std::max(S.MaxPairs, S.Pairs - Before);
			for (const auto& KV : Sp.ByPlace) S.PairPlace[KV.first] += KV.second;
			for (const auto& KV : Sp.ByKind) S.PairKind[KV.first] += KV.second;
			// furniture: a body on its feet on a seat's, a bench's, a bed's point that is not theirs
			for (const FPerson& P : W.People)
			{
				if (!SpacingDrawn(W, P) || IsSeated(P.Pose) || P.Pose == EPose::Sleep)
				{
					continue;
				}
				const int CX = (int)std::floor(P.Pos.X), CY = (int)std::floor(P.Pos.Y);
				int Hit = -1;
				for (int DX = -1; DX <= 1 && Hit < 0; DX++)
				{
					for (int DY = -1; DY <= 1 && Hit < 0; DY++)
					{
						const auto It = FurnCells.find(CellKey(CX + DX, CY + DY));
						if (It == FurnCells.end())
						{
							continue;
						}
						for (const int Si : It->second)
						{
							const FSlot& Sl = W.Slots[(size_t)Si];
							if (Si == P.Slot || Si == P.Reserved || Si == LastSeat[(size_t)P.Id] || std::fabs(Sl.Pos.Z - P.Pos.Z) > 0.8f
								|| (Sl.Pos - P.Pos).Len2D() >= FurnNear)
							{
								continue;
							}
							Hit = Si;
							break;
						}
					}
				}
				if (Hit < 0)
				{
					continue;
				}
				const FSlot& Sl = W.Slots[(size_t)Hit];
				const bool bWalk = P.Pose == EPose::Walk && P.Speed > 0.05f;
				(bWalk ? S.FurnWalk : S.FurnStand)++;
				const std::string Pl = W.Places[(size_t)Sl.Place].Id;
				S.FurnPlace[Pl]++;
				S.FurnKind[Sl.Kind + (bWalk ? " walking" : " standing") + " (" + StateName(P.State) + ")"]++;
				if (!bWalk && (S.FurnStand % 97) == 1 && S.FurnSeen.size() < 16)
				{
					char B[300];
					std::snprintf(B, sizeof B, "%s %02d:%02d %s (%s %s, %s) on %s %d at %s (%.2f m)", Date2().c_str(), (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f),
						P.Key.c_str(), StateName(P.State), P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "-", PoseName(P.Pose),
						Sl.Kind.c_str(), Hit, Pl.c_str(), (Sl.Pos - P.Pos).Len2D());
					S.FurnSeen.push_back(B);
				}
			}
			for (const FPerson& P : W.People)
			{
				if (P.Slot >= 0 && (IsSeated(P.Pose) || P.Pose == EPose::Sleep))
				{
					LastSeat[(size_t)P.Id] = P.Slot;     // (getting up from it and away: not in another's)
				}
			}
			// two in one seat: a seat for one with two seated at it; two seated bodies nearer than 0.4 m
			std::unordered_map<int, int> SeatedAt;
			std::vector<int> Seated;
			for (const FPerson& P : W.People)
			{
				if (!SpacingDrawn(W, P) || !IsSeated(P.Pose))
				{
					continue;
				}
				Seated.push_back(P.Id);
				if (P.Slot >= 0 && W.Slots[(size_t)P.Slot].Capacity <= 1 && W.Slots[(size_t)P.Slot].Spots.empty() && ++SeatedAt[P.Slot] == 2)
				{
					S.SeatTwin++;
					S.SeatPlace["(one seat) " + W.Places[(size_t)W.Slots[(size_t)P.Slot].Place].Id]++;
				}
			}
			for (size_t A = 0; A < Seated.size(); A++)
			{
				const FPerson& P = W.People[(size_t)Seated[A]];
				for (size_t B = A + 1; B < Seated.size(); B++)
				{
					const FPerson& Q = W.People[(size_t)Seated[B]];
					if (std::fabs(Q.Pos.X - P.Pos.X) >= 0.4f || std::fabs(Q.Pos.Y - P.Pos.Y) >= 0.4f || std::fabs(Q.Pos.Z - P.Pos.Z) > 0.8f
						|| (Q.Pos - P.Pos).Len2D() >= 0.4f)
					{
						continue;
					}
					S.SeatClose++;
					const int Pl = P.Place >= 0 ? P.Place : Q.Place;
					S.SeatPlace[Pl >= 0 ? W.Places[(size_t)Pl].Id : std::string("-")]++;
					if (S.SeatClose % 13 == 1 && S.SeatSeen.size() < 12)
					{
						char Bf[360];
						std::snprintf(Bf, sizeof Bf, "%s %02d:%02d %s (%s slot %d %s) and %s (%s slot %d %s) %.2f m at %s", Date2().c_str(), (int)W.Hour,
							(int)(std::fmod(W.Hour, 1.f) * 60.f), P.Key.c_str(), P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "-", P.Slot,
							P.Slot >= 0 ? W.Slots[(size_t)P.Slot].Kind.c_str() : "-", Q.Key.c_str(), Q.Activity >= 0 ? W.Activities[(size_t)Q.Activity].Id.c_str() : "-",
							Q.Slot, Q.Slot >= 0 ? W.Slots[(size_t)Q.Slot].Kind.c_str() : "-", (Q.Pos - P.Pos).Len2D(), Pl >= 0 ? W.Places[(size_t)Pl].Id.c_str() : "-");
						S.SeatSeen.push_back(Bf);
					}
				}
			}
			Releases();
			if (const char* Dump = std::getenv("SOAK_PLACE"))
			{
				// (a look at one place's pairs: where each stands against where their slot would have them)
				const int Pl = W.FindPlace(Dump);
				for (const FPerson& P : W.People)
				{
					for (const FPerson& Q : W.People)
					{
						if (Pl < 0 || Q.Id <= P.Id || P.Place != Pl || !SpacingDrawn(W, P) || !SpacingDrawn(W, Q) || (Q.Pos - P.Pos).Len2D() >= 0.42f || S.Looks % 24)
						{
							continue;
						}
						for (const FPerson* R : { &P, &Q })
						{
							const FSlot* Rs = R->Reserved >= 0 ? &W.Slots[(size_t)R->Reserved] : nullptr;
							const V3 At = !Rs ? R->Pos : R->StandI > 0 && R->StandI <= (int)Rs->Stands.size() ? Rs->Stands[(size_t)R->StandI - 1] : Rs->Approach;
							std::printf("   %02d:%02d %-16s %s/%s %s slot %d res %d stand %d off its spot %.2f huddle %d partner %d meet %d walkwith %d why %s since %.0f rail %d-%d\n", (int)W.Hour,
								(int)(std::fmod(W.Hour, 1.f) * 60.f), R->Key.c_str(), StateName(R->State), PoseName(R->Pose),
								R->Activity >= 0 ? W.Activities[(size_t)R->Activity].Id.c_str() : "-", R->Slot, R->Reserved, (int)R->StandI, (R->Pos - At).Len2D(),
								R->Huddle, R->Partner, R->MeetWith, R->WalkWith, R->Why.substr(0, 40).c_str(), W.Time - R->StateStart, R->RailFrom, R->RailTo);
						}
						std::printf("     %.2f m apart\n", (Q.Pos - P.Pos).Len2D());
					}
				}
			}
		}

		std::string Date2() const
		{
			const LyudFest::FDate D = Date();
			char B[32];
			std::snprintf(B, sizeof B, "%04d-%02d-%02d", D.Y, D.M, D.D);
			return B;
		}

		/** The crowds let out: those who were doing something away from home (or riding) at the last look and are on their way
		 *  now, by the place they left (a gathering's by its places' kind, or the halt they got off at); 10 of one (6 off a train) within two
		 *  minutes open a release, watched for 5 minutes: the pairs in each other with one of its people in them. */
		void Releases()
		{
			const double T = W.Time;
			for (FPerson& P : W.People)
			{
				const size_t I = (size_t)P.Id;
				const bool bRiding = P.State == EState::Riding;
				const bool bDoing = P.State == EState::Doing && P.Place >= 0 && P.Place != P.Home && P.Pose != EPose::Walk;
				if (WasDoing[I] == 2 && !bRiding)
				{
					const int At = P.RailTo >= 0 ? P.RailTo : P.Place;
					Leaving[std::string(P.RailTo >= 0 ? "train off at " : "ride off at ") + (At >= 0 ? W.Places[(size_t)At].Id : std::string("?"))].push_back({ T, P.Id });
				}
				else if (WasDoing[I] == 1 && !bDoing && !bRiding && WasPlace[I] >= 0 && P.State != EState::Doing)
				{
					// a holiday's crowd over the places of a kind (the square's, the fair's) by the kind; else by the place
					const FPlace& Pl = W.Places[(size_t)WasPlace[I]];
					const bool bGather = WasAct[I] >= 0 && W.Activities[(size_t)WasAct[I]].Id.rfind("gather_", 0) == 0;
					Leaving[bGather ? "gathering at the " + Pl.Kind : Pl.Id].push_back({ T, P.Id });
				}
				WasDoing[I] = bRiding ? 2 : bDoing ? 1 : 0;
				WasPlace[I] = bDoing ? P.Place : -1;
				WasAct[I] = bDoing ? P.Activity : -1;
			}
			for (auto& KV : Leaving)
			{
				auto& V = KV.second;
				V.erase(std::remove_if(V.begin(), V.end(), [&](const std::pair<double, int>& E) { return E.first < T - 120.0; }), V.end());
				const bool bTrain = KV.first.rfind("train", 0) == 0 || KV.first.rfind("ride", 0) == 0;
				if ((int)V.size() < (bTrain ? 6 : 10))
				{
					continue;
				}
				auto Last = LastRelease.find(KV.first);
				if (Last != LastRelease.end() && T - Last->second < 600.0)
				{
					continue;
				}
				LastRelease[KV.first] = T;
				FRelease R;
				R.Key = KV.first;
				R.At = T;
				for (const auto& E : V) R.Who.push_back(E.second);
				Open.push_back(R);
				V.clear();
			}
			std::vector<uint8_t> Mask(W.People.size(), 0);
			for (auto It = Open.begin(); It != Open.end();)
			{
				std::fill(Mask.begin(), Mask.end(), 0);
				for (const int Wh : It->Who) Mask[(size_t)Wh] = 1;
				const long N = OverlapPairs(W, &Mask, 0.42f);
				It->Max = std::max(It->Max, N);
				It->Sum += N;
				It->Looks++;
				if (T - It->At >= 300.0)
				{
					if (bCounting)
					{
						S.Releases++;
						S.ReleaseMax = std::max(S.ReleaseMax, It->Max);
						S.ReleaseSum += It->Max;
						char B[260];
						std::snprintf(B, sizeof B, "%s %02d:%02d %-34s %3zu let out: most pairs in each other %ld (%.1f a look)", Date2().c_str(),
							(int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f), It->Key.c_str(), It->Who.size(), It->Max, It->Looks ? (double)It->Sum / It->Looks : 0.0);
						S.ReleaseLines.push_back(B);
					}
					It = Open.erase(It);
				}
				else
				{
					++It;
				}
			}
		}

		/** The span: jumped to, an hour to settle (not counted), then played at 1 s steps, a look every LookS s. */
		void Play(const FSoakSpan& Sp, float LookS)
		{
			FSoakSpan Pre = Sp;
			Pre.From -= 1.f;
			if (Pre.From < 0.f)
			{
				Pre.From += 24.f;
				LyudFest::FDate D;
				D.Y = Sp.Y;
				D.M = Sp.M;
				D.D = Sp.D;
				D = LyudFest::AddDays(D, -1);
				Pre.Y = D.Y;
				Pre.M = D.M;
				Pre.D = D.D;
			}
			Jump(Pre);
			bCounting = false;
			for (int I = 0; I < 3600; I++)
			{
				if (I % 2 == 0) SetWorld();
				Step(1.f);
				if (I % (int)LookS == 0) Releases();
			}
			bCounting = true;
			// at 1 s steps (a week in a few minutes), and before each look 2 s at 10 Hz as the game steps it (walkers step
			// round each other at its rate: run.sh spacing looks so too)
			const int Steps = (int)(Sp.Hours * 3600.f);
			const int Every = std::max(3, (int)LookS);
			for (int I = 0; I < Steps; I++)
			{
				if (I % 2 == 0) SetWorld();
				if (I % Every == Every - 1)
				{
					for (int K = 0; K < 10; K++) Step(0.1f);
					Look();
				}
				else
				{
					Step(1.f);
				}
			}
		}
	};

	static std::vector<FSoakPart> SoakParts()
	{
		std::vector<FSoakPart> V;
		// a week each: January (Old New Year on the 13th, the rink), April (Book Day, the subbotnik on Saturday the 17th... the
		// 24th), July (Tanabata, the Fisherman's Day Sunday), October (the Sea Festival on Saturday the 23rd)
		V.push_back({ "winter1", { { 2027, 1, 11, 0.f, 84.f } } });
		V.push_back({ "winter2", { { 2027, 1, 14, 12.f, 84.f } } });
		V.push_back({ "spring1", { { 2027, 4, 12, 0.f, 84.f } } });
		V.push_back({ "spring2", { { 2027, 4, 15, 12.f, 84.f } } });
		V.push_back({ "summer1", { { 2027, 7, 5, 0.f, 84.f } } });
		V.push_back({ "summer2", { { 2027, 7, 8, 12.f, 84.f } } });
		V.push_back({ "autumn1", { { 2027, 10, 18, 0.f, 84.f } } });
		V.push_back({ "autumn2", { { 2027, 10, 21, 12.f, 84.f } } });
		// the storm: a November day of rain and gale, then the amber morning on the beach (the trigger fired for the next day)
		FSoakPart Storm{ "storm", { { 2027, 11, 9, 6.f, 31.f } } };
		Storm.bStorm = true;
		V.push_back(Storm);
		return V;
	}

	static int Season(int M) { return M == 12 || M <= 2 ? 0 : M <= 5 ? 1 : M <= 8 ? 2 : 3; }
}

static int Soak(int Argc, char** Argv)
{
	using namespace SoakPeople;
	const std::string Want = Argc > 0 ? Argv[0] : "winter1";
	const float LookS = Argc > 1 && std::atof(Argv[1]) > 0 ? (float)std::atof(Argv[1]) : 15.f;
	const float CapHours = Argc > 2 ? (float)std::atof(Argv[2]) : 0.f;     // (a shorter try: each span at most this long)
	std::vector<FSoakPart> Parts = SoakParts();
	// the festivals' days of 2027 (the weekly market and the triggered ones aside: the weeks and the storm have them), each from an
	// hour before its program to its end, in four parts
	{
		LyudFest::FCalendar Cal;
		Cal.Load(ReadFile(std::string(DataDir) + "/festivals.json"));
		LyudFest::FDate From;
		From.Y = 2027;
		std::vector<FSoakSpan> Days;
		for (const std::pair<LyudFest::FDate, int>& U : Cal.Upcoming(From, 365))
		{
			const LyudFest::FFestival& F = Cal.Festivals[(size_t)U.second];
			if (F.Rule == "weekly" || F.Rule == "trigger" || F.Phases.empty())
			{
				continue;
			}
			float Lo = 99.f, Hi = -99.f;
			for (const LyudFest::FPhase& Ph : F.Phases)
			{
				if (Ph.Day <= 0)
				{
					Lo = std::min(Lo, Ph.From);
					Hi = std::max(Hi, Ph.To);
				}
			}
			// (a sunrise before the day: midsummer's at 03:36 the next morning; the Big Sun's dawn the evening before)
			Lo = std::max(Lo, 0.f);
			Hi = std::min(Hi, 26.f);
			Days.push_back({ U.first.Y, U.first.M, U.first.D, Lo, std::max(1.f, Hi - Lo) + 0.5f });
		}
		const char* Names[4] = { "fest1", "fest2", "fest3", "fest4" };
		for (int K = 0; K < 4; K++)
		{
			FSoakPart P{ Names[K], {} };
			for (size_t I = (size_t)K; I < Days.size(); I += 4)
			{
				P.Spans.push_back(Days[I]);
			}
			Parts.push_back(P);
		}
	}
	if (const char* Span = std::getenv("SOAK_SPAN"))
	{
		// (one span of one's own: SOAK_SPAN=2027-01-15,18,5 run.sh soak span)
		FSoakSpan Sp{ 2027, 1, 1, 12.f, 1.f };
		std::sscanf(Span, "%d-%d-%d,%f,%f", &Sp.Y, &Sp.M, &Sp.D, &Sp.From, &Sp.Hours);
		Parts.push_back({ "span", { Sp } });
	}
	int Ran = 0;
	for (const FSoakPart& Part : Parts)
	{
		if (Want != "all" && Want != Part.Name)
		{
			continue;
		}
		Ran++;
		const auto T0 = std::chrono::steady_clock::now();
		FSoak K;
		if (!K.Load())
		{
			return 1;
		}
		K.Wx.bStorm = Part.bStorm;
		float Hours = 0.f;
		for (const FSoakSpan& Sp : Part.Spans)
		{
			char DateS[16];
			std::snprintf(DateS, sizeof DateS, "%04d-%02d-%02d", Sp.Y, Sp.M, Sp.D);
			if (std::getenv("SOAK_DATE") && std::string(std::getenv("SOAK_DATE")) != DateS)
			{
				continue;
			}
			K.Wx.Season = Season(Sp.M);
			if (Part.bStorm)
			{
				LyudFest::FDate D;
				D.Y = Sp.Y;
				D.M = Sp.M;
				D.D = Sp.D;
				K.Cal.Fire("after_storm", LyudFest::AddDays(D, 1));
			}
			if (K.Wx.Season == 0)
			{
				LyudFest::FDate D;
				D.Y = Sp.Y;
				D.M = Sp.M;
				D.D = Sp.D;
				K.Cal.Fire("first_snow", D);
			}
			std::printf("  %s: %04d-%02d-%02d %05.2f for %.1f h\n", Part.Name, Sp.Y, Sp.M, Sp.D, Sp.From, Sp.Hours);
			std::fflush(stdout);
			FSoakSpan Run = Sp;
			Run.Hours = CapHours > 0.f ? std::min(Run.Hours, CapHours) : Run.Hours;
			K.Play(Run, LookS);
			Hours += CapHours > 0.f ? std::min(Sp.Hours, CapHours) : Sp.Hours;
		}
		const FSoakCounts& S = K.S;
		const double L = std::max(1L, S.Looks);
		const double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		std::printf("soak %s: %.0f h played, %ld looks, %.0f drawn a look (%.0f s)\n", Part.Name, Hours, S.Looks, S.Drawn / L, Secs);
		std::printf("  in each other: %.2f pairs a look (%.2f still), at most %ld in one look\n", S.Pairs / L, S.Still / L, S.MaxPairs);
		auto Top = [&](const char* What, const std::map<std::string, long>& M, int N)
		{
			std::vector<std::pair<long, std::string>> V;
			for (const auto& KV : M) V.push_back({ KV.second, KV.first });
			std::sort(V.rbegin(), V.rend());
			std::string Line;
			for (size_t I = 0; I < V.size() && (int)I < N; I++)
			{
				char B[160];
				std::snprintf(B, sizeof B, "%s%s %.2f", I ? ", " : "", V[I].second.c_str(), V[I].first / L);
				Line += B;
			}
			if (!Line.empty()) std::printf("    %s: %s\n", What, Line.c_str());
		};
		Top("worst places", S.PairPlace, 8);
		Top("worst kinds", S.PairKind, 6);
		std::printf("  in furniture: %.2f standing a look, %.2f walking\n", S.FurnStand / L, S.FurnWalk / L);
		Top("worst places", S.FurnPlace, 8);
		Top("worst kinds", S.FurnKind, 6);
		for (const std::string& Ln : S.FurnSeen) std::printf("      %s\n", Ln.c_str());
		std::printf("  two in one seat: %.3f a look (one seat, two on it %.3f; two seated nearer than 0.4 m %.3f)\n", (S.SeatTwin + S.SeatClose) / L,
			S.SeatTwin / L, S.SeatClose / L);
		Top("worst places", S.SeatPlace, 8);
		for (const std::string& Ln : S.SeatSeen) std::printf("      %s\n", Ln.c_str());
		std::printf("  crowds let out: %ld, most pairs in each other in 5 min after one %ld (%.1f on average)\n", S.Releases, S.ReleaseMax,
			S.Releases ? (double)S.ReleaseSum / S.Releases : 0.0);
		for (size_t I = 0; I < S.ReleaseLines.size(); I++)
		{
			if (I < 30 || std::getenv("SOAK_VERBOSE")) std::printf("      %s\n", S.ReleaseLines[I].c_str());
		}
		std::printf("SOAK %s overlap %.3f\nSOAK %s overlap_still %.3f\nSOAK %s overlap_max %ld\nSOAK %s furniture_stand %.3f\nSOAK %s furniture_walk %.3f\n"
			"SOAK %s seat_twin %.4f\nSOAK %s seat_close %.4f\nSOAK %s releases %ld\nSOAK %s release_max %ld\nSOAK %s release_mean %.2f\n",
			Part.Name, S.Pairs / L, Part.Name, S.Still / L, Part.Name, S.MaxPairs, Part.Name, S.FurnStand / L, Part.Name, S.FurnWalk / L,
			Part.Name, S.SeatTwin / L, Part.Name, S.SeatClose / L, Part.Name, S.Releases, Part.Name, S.ReleaseMax, Part.Name,
			S.Releases ? (double)S.ReleaseSum / S.Releases : 0.0);
		std::fflush(stdout);
	}
	if (!Ran)
	{
		std::printf("soak: no part %s (winter1/2, spring1/2, summer1/2, autumn1/2, storm, fest1..4, all)\n", Want.c_str());
		return 1;
	}
	return 0;
}
