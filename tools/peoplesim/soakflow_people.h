// A long soak of the town's FLOW (tools/peoplesim/run.sh soakflow [part]): a full week in each season, played second by
// second as the game feeds the life (the clock and the sun of a real date, the weather of each day: the air, the rain or
// snow, the wind and the gloom; the street's conditions by the game's own rule, LyudStreet::Conditions; winter play's
// rink, banya and walruses; the book club; the festivals of festivals.json as ULyudFestivalSubsystem sends them:
// gatherings, days off, late nights), and watched for what makes a town look broken to somebody who stops and looks:
//   stuck     Going with no progress (moved < 1 m over 2 min, not standing for a reason: a word, a door, a breath, a
//             bicycle, a ride's gate), Doing long past the activity's planned end, Idle for more than ten minutes;
//   circles   a walker whose way over 5 min comes back within 2 m of one point three times or more; somebody setting out
//             for the same slot three times within the hour without getting there;
//   empty     the public places that should have people in their hours (cafes, shops, the library, the square, the beach
//             on a summer day, the rink on a winter one, the fair in its hours, the cinema at show time) with nobody at
//             all on a day; and visitors at a place at an hour nothing that is done there could have started (closed);
//   home      at 04:00 every resident not on a night shift, not away (a stay, the ship, a town duty) at home or in a bed;
//   releases  crowds let go at once (a show, a dance, the fair, a festival's end, the train's doors): how many of them
//             get stuck or go round in circles in the half hour after.
// Parts (each under ~8 min): winter_a, winter_b, spring_a, spring_b, summer_a, summer_b, autumn_a, autumn_b (a: Monday to
// Wednesday, b: Thursday to Sunday; each starts from a fresh life resettled the evening before, as a load would).
// Winter: 11-17 January 2027, frost, two snowfalls (the paths' snow to clear), the rink and the banya. Spring: 12-18 April,
// showers, a wet Thursday, the subbotnik on Saturday. Summer: 7-13 June, the heat (33 C on Wednesday), a thunder shower,
// the Big Sun's day on Saturday, the weekend fair, the dances on the square. Autumn: 18-24 October, the storm on
// Wednesday (heavy rain, 18 m/s), the amber morning after it, the sea festival on Saturday, the leaves.
// Reports counts; fails nothing (a soak, not a gate): `SOAK <part> <metric>=<n> ...` lines for the tables.

#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/StreetLifeModel.h"
#include "Festival/FestivalCalendar.h"
#include "People/CircleFestivals.h"

namespace SoakFlow
{
	/** One day's weather: the air's low (at 05:00) and high (at 15:00), up to two spells of rain (mm/h; snow in the frost),
	 *  the mean wind, the cloud. */
	struct FDayWx
	{
		float TMin = 8.f, TMax = 15.f;
		float R0From = -1.f, R0To = -1.f, R0 = 0.f;
		float R1From = -1.f, R1To = -1.f, R1 = 0.f;
		float Wind = 4.f, Cloud = 0.4f;
	};

	struct FSeason
	{
		const char* Name;
		int Y, M, D;                // the Monday
		float Sunrise, Sunset;
		bool bWinter;
		FDayWx Days[7];
		const char* Trigger;        // a festival's trigger fired (after_storm) on day TriggerDay
		int TriggerDay;
	};

	static const FSeason Seasons[4] = {
		{ "winter", 2027, 1, 11, 8.6f, 16.9f, true, {
			{ -6.f, -1.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 3.f, 0.6f },
			{ -9.f, -4.f, 5.f, 13.f, 1.2f, -1.f, -1.f, 0.f, 6.f, 0.95f },        // a snowfall in the morning
			{ -13.f, -7.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 2.f, 0.1f },       // a clear hard frost
			{ -8.f, -3.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 4.f, 0.5f },
			{ -4.f, 0.f, 17.f, 23.5f, 0.8f, -1.f, -1.f, 0.f, 7.f, 0.9f },      // snow in the evening
			{ -7.f, -2.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 3.f, 0.2f },
			{ -10.f, -5.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 2.f, 0.3f } }, nullptr, -1 },
		{ "spring", 2027, 4, 12, 6.4f, 19.6f, false, {
			{ 6.f, 14.f, 14.f, 15.5f, 2.f, -1.f, -1.f, 0.f, 5.f, 0.6f },       // a shower after lunch
			{ 8.f, 16.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 4.f, 0.4f },
			{ 9.f, 18.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 3.f, 0.2f },
			{ 7.f, 11.f, 6.f, 20.f, 1.5f, -1.f, -1.f, 0.f, 8.f, 1.f },         // wet all day
			{ 8.f, 15.f, 7.f, 8.5f, 0.6f, -1.f, -1.f, 0.f, 5.f, 0.6f },
			{ 9.f, 17.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 3.f, 0.3f },          // the subbotnik
			{ 10.f, 19.f, 17.5f, 18.5f, 1.f, -1.f, -1.f, 0.f, 4.f, 0.5f } }, nullptr, -1 },
		{ "summer", 2027, 6, 7, 4.9f, 20.8f, false, {
			{ 18.f, 27.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 4.f, 0.2f },
			{ 20.f, 30.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 3.f, 0.1f },
			{ 23.f, 33.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 2.f, 0.05f },        // the heat
			{ 22.f, 31.f, 16.f, 17.2f, 6.f, -1.f, -1.f, 0.f, 11.f, 0.8f },      // a thunder shower
			{ 19.f, 27.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 4.f, 0.3f },
			{ 20.f, 29.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 3.f, 0.1f },         // the Big Sun's day
			{ 19.f, 28.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 5.f, 0.3f } }, nullptr, -1 },
		{ "autumn", 2027, 10, 18, 7.3f, 18.1f, false, {
			{ 7.f, 14.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 4.f, 0.5f },
			{ 8.f, 13.f, 9.f, 12.f, 0.7f, 18.f, 20.f, 0.5f, 7.f, 0.8f },
			{ 9.f, 12.f, 10.f, 22.f, 4.5f, -1.f, -1.f, 0.f, 18.f, 1.f },        // the storm
			{ 6.f, 13.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 6.f, 0.3f },          // the amber morning after it
			{ 5.f, 12.f, 15.f, 16.f, 0.8f, -1.f, -1.f, 0.f, 5.f, 0.6f },
			{ 6.f, 14.f, -1.f, -1.f, 0.f, -1.f, -1.f, 0.f, 4.f, 0.3f },          // the sea festival
			{ 4.f, 11.f, 6.f, 9.f, 0.6f, -1.f, -1.f, 0.f, 5.f, 0.7f } }, "after_storm", 3 },
	};

	struct FPart
	{
		const char* Name;
		int Season;
		int FirstDay, Days;         // the first day watched (0 Monday) and how many; the life starts at 21:00 the evening before
	};
	static const FPart Parts[] = {
		{ "winter_a", 0, 0, 3 }, { "winter_b", 0, 3, 4 },
		{ "spring_a", 1, 0, 3 }, { "spring_b", 1, 3, 4 },
		{ "summer_a", 2, 0, 3 }, { "summer_b", 2, 3, 4 },
		{ "autumn_a", 3, 0, 3 }, { "autumn_b", 3, 3, 4 },
	};

	/** The weather at an hour of a day (the low at 05:00, the high at 15:00, a cosine between). */
	inline LyudStreet::FSky SkyOf(const FSeason& S, int Day, float H)
	{
		const FDayWx& X = S.Days[((Day % 7) + 7) % 7];
		LyudStreet::FSky K;
		const float Up = H >= 5.f && H < 15.f ? (H - 5.f) / 10.f : (H >= 15.f ? 1.f - (H - 15.f) / 14.f : 1.f - (H + 9.f) / 14.f);
		K.TempC = X.TMin + (X.TMax - X.TMin) * (0.5f - 0.5f * std::cos(3.14159265f * std::max(0.f, std::min(1.f, Up))));
		K.Rain = (H >= X.R0From && H < X.R0To ? X.R0 : 0.f) + (H >= X.R1From && H < X.R1To ? X.R1 : 0.f);
		K.Cloud = K.Rain > 0.f ? std::max(X.Cloud, 0.9f) : X.Cloud;
		K.Snow = K.TempC < 0.5f ? 1.f : 0.f;
		K.Wind = X.Wind * (K.Rain > 0.f ? 1.2f : 1.f) * (H >= 11.f && H < 18.f ? 1.15f : 0.85f);
		return K;
	}

	/** What the soak keeps of each person between looks. */
	struct FTrack
	{
		static constexpr int Ring = 31;     // a look every 10 s: 5 minutes
		V3 Pos[Ring];
		uint8_t Go[Ring] = {};              // Going (not held) at that look
		double Leg[Ring] = {};              // their StateStart then (one way, not the next)
		int N = 0, I = 0;
		EState Last = EState::Idle;
		int LastSlot = -1;
		double IdleSince = -1.0;
		double StuckFor = 0.0;
		bool bStuck = false, bIdleSeen = false;
		double OverFor = -1e18;             // the StateStart of the Doing already counted as overrun
		double CircleAgain = -1e18;
		std::vector<std::pair<int, double>> Sets;   // set out for slot, when (the last hour)
		double ReleasedAt = -1e18;          // in a crowd let go then
		int Release = -1;
	};

	struct FTally
	{
		const char* What;
		long N = 0;
		std::vector<std::string> Seen;
		std::map<std::string, int> By;      // a key (the activity, the place kind) -> count
		void Add(const std::string& Key, const std::string& Line, size_t Keep = 6)
		{
			N++;
			By[Key]++;
			if (Seen.size() < Keep)
			{
				Seen.push_back(Line);
			}
		}
		void Print() const
		{
			std::printf("  %-58s %6ld\n", What, N);
			std::vector<std::pair<int, std::string>> Top;
			for (const auto& K : By) Top.push_back({ -K.second, K.first });
			std::sort(Top.begin(), Top.end());
			std::string Line;
			for (size_t I = 0; I < Top.size() && I < 8; I++)
			{
				char B[160];
				std::snprintf(B, sizeof B, "%s%s %d", I ? ", " : "", Top[I].second.c_str(), -Top[I].first);
				Line += B;
			}
			if (!Line.empty()) std::printf("      by: %s\n", Line.c_str());
			for (const std::string& S : Seen) std::printf("      %s\n", S.c_str());
		}
	};

	struct FRelease
	{
		std::string Where;
		double At = 0.0;
		int Day = 0;
		float Hour = 0.f;
		std::vector<int> Who;
		int Stuck = 0, Circled = 0, Arrived = 0;
		bool bDone = false;
	};

	struct FSoak
	{
		FWorld W;
		LyudPeople::FManners Manners;
		LyudFest::FCalendar Cal;
		const FSeason* S = nullptr;
		LyudFest::FDate Monday;
		int Day = 0;                // day of the week (0 Monday; -1 the Sunday before)
		float Hour = 0.f;
		double Abs = 0.0;           // seconds since the season's Monday 00:00
		LyudStreet::FDayPlan Plan;
		int PlanDay = -100;
		std::vector<std::string> Sent;      // the gatherings set now
		float StayUp = 0.f;
		bool bStayUpSent = false;
		int FestDaysFor = -100;
		std::vector<FTrack> T;
		FTally Stuck{ "stuck: going, no progress over 2 min (episodes)" };
		FTally Over{ "stuck: doing 30+ min past the planned end" };
		FTally Idle{ "stuck: idle 10+ min" };
		FTally Circle{ "circles: back within 2 m of one point 3+ times in 5 min" };
		FTally Replan{ "circles: set out for the same slot 3+ times in an hour" };
		FTally Empty{ "empty: a public place with nobody in its hours (place-days)" };
		FTally Closed{ "closed: visitors at a place nothing there could have started" };
		FTally NotHome{ "home: residents not at home or in a bed at 04:00, asleep by their day" };
		FTally Awake{ "home: out at 04:00 awake by their own day (night people, larks)" };
		double StuckMinutes = 0.0;
		std::vector<FRelease> Releases;
		// leaves per place in the last minutes (for the releases): (time, person)
		std::map<int, std::vector<std::pair<double, int>>> Leaves;
		std::map<int, std::vector<std::pair<double, int>>> Alights;     // the train's doors at a halt
		std::map<int, double> ReleaseAgain;
		// the places watched for being empty: per place, the visitors seen in today's window
		struct FWatchKind { const char* Kind; float From, To; int Days; int Seasons; const char* Cond; const char* What; };
		std::vector<std::pair<int, const FWatchKind*>> Watched;
		std::vector<int> SeenToday;
		std::vector<uint8_t> WatchToday;
		// the snow on the paths (winter): stretches by the benches, the squares, the promenade
		struct FJob { V3 A, B; int Owner = -1; float Done = 1.f; };
		std::vector<FJob> Jobs;
		int SnowCleared = 0;
		V3 Centre;
		// what each place's free activities allow: per place, the activities (indices) that can be done there
		std::vector<std::vector<int>> PlaceActs;
		int Looks = 0;
		int TraceWho = -1;          // SOAK_TRACE=<key> [SOAK_FROM, SOAK_TO hours from the season's Monday 00:00]: their looks
		double TraceFrom = 0.0, TraceTo = 1e18;
		long Born = 0;              // when the watching starts (seconds of Abs)

		bool Boot(int Season)
		{
			S = &Seasons[Season];
			Monday = { S->Y, S->M, S->D };
			W.Opt.SettleBatch = 120;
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
			if (!Cal.Load(ReadFile(std::string(DataDir) + "/festivals.json")))
			{
				std::printf("festivals.json: %s\n", Cal.LastError.c_str());
			}
			if (S->Trigger)
			{
				Cal.Fire(S->Trigger, LyudFest::AddDays(Monday, S->TriggerDay));
			}
			T.assign(W.People.size(), FTrack());
			if (const char* Tr = std::getenv("SOAK_TRACE"))
			{
				TraceWho = W.FindPerson(Tr);
				TraceFrom = std::getenv("SOAK_FROM") ? std::atof(std::getenv("SOAK_FROM")) * 3600.0 : 0.0;
				TraceTo = std::getenv("SOAK_TO") ? std::atof(std::getenv("SOAK_TO")) * 3600.0 : 1e18;
			}
			PlaceActs.assign(W.Places.size(), {});
			for (int A = 0; A < (int)W.Activities.size(); A++)
			{
				for (const int Pl : W.Activities[(size_t)A].PlaceIdx)
				{
					PlaceActs[(size_t)Pl].push_back(A);
				}
			}
			static const FWatchKind Kinds[] = {
				// kind, hours, weekdays (bit 0 Monday), seasons (bit 0 winter .. 3 autumn), condition, what
				{ "cafe", 10.f, 19.f, 0x7F, 0xF, nullptr, "a cafe" },
				{ "shop", 10.f, 18.f, 0x3F, 0xF, nullptr, "a shop" },
				{ "library", 11.f, 18.f, 0x3F, 0xF, nullptr, "the library" },
				{ "square", 10.f, 20.f, 0x7F, 0xE, nullptr, "a square (not in winter)" },
				{ "beach", 11.f, 18.f, 0x7F, 0x4, nullptr, "the beach in summer" },
				{ "rink", 11.f, 20.f, 0x7F, 0x1, "rink", "the rink in winter" },
				{ "fair", 11.f, 18.f, 0x60, 0xF, "fair_rides", "the fair in its hours" },
				{ "wfair", 11.f, 20.f, 0x60, 0xF, "wfair_open", "the weekend fair open" },
				{ "cinema_hall", 15.f, 16.3f, 0x7F, 0xF, nullptr, "the cinema at the day show" },
				{ "cinema_hall", 19.f, 20.3f, 0x7F, 0xF, nullptr, "the cinema at the evening show" },
			};
			for (int Pl = 0; Pl < (int)W.Places.size(); Pl++)
			{
				for (const FWatchKind& K : Kinds)
				{
					if (W.Places[(size_t)Pl].Kind == K.Kind && (K.Seasons >> Season & 1))
					{
						Watched.push_back({ Pl, &K });
					}
				}
			}
			SeenToday.assign(Watched.size(), 0);
			WatchToday.assign(Watched.size(), 0);
			// the snow's stretches
			for (const FPlace& P : W.Places)
			{
				if (P.Kind == "square" && Centre.X == 0.f) Centre = P.Portal;
				if (S->bWinter && !P.bIndoor && P.Island == 0 && (P.Kind == "bench" || P.Kind == "square" || P.Kind == "promenade") && Jobs.size() < 40)
				{
					FJob J;
					J.A = P.Portal;
					J.B = P.Portal + V3(9.f, 0.f, 0.f);
					Jobs.push_back(J);
				}
			}
			if (S->bWinter)
			{
				W.SnowJobs = [this](const V3&, int Max, std::vector<FWorld::FSnowJob>& Out)
				{
					for (int I = 0; I < (int)Jobs.size() && (int)Out.size() < Max; I++)
					{
						if (Jobs[(size_t)I].Owner < 0 && Jobs[(size_t)I].Done < 1.f)
						{
							FWorld::FSnowJob J;
							J.Job = I;
							J.From = Jobs[(size_t)I].A;
							J.To = Jobs[(size_t)I].B;
							J.Cm = 8.f;
							Out.push_back(J);
						}
					}
				};
				W.SnowProgress = [this](int Person, int Job, float Progress) -> bool
				{
					FJob& J = Jobs[(size_t)Job];
					if (Progress == 0.f)
					{
						if (J.Owner >= 0 && J.Owner != Person) return false;
						J.Owner = Person;
						return true;
					}
					if (Progress < 0.f) { J.Owner = -1; return true; }
					J.Done = std::max(J.Done, Progress);
					if (Progress >= 1.f) { J.Owner = -1; SnowCleared++; }
					return true;
				};
			}
			return true;
		}

		LyudFest::FDate Date() const { return LyudFest::AddDays(Monday, Day); }

		/** The game's clock at Abs: the hour, the weekday, the calendar week, the life's seconds since the start date. */
		void SetClock()
		{
			Day = (int)std::floor(Abs / 86400.0);
			Hour = (float)(Abs / 3600.0 - Day * 24.0);
			const LyudFest::FDate D = Date();
			const int Civil = LyudFest::DaysFromCivil(D);
			W.Hour = Hour;
			W.Weekday = LyudFest::Weekday(D);
			W.Week = (int)std::floor((Civil - LyudFest::DaysFromCivil({ 2001, 1, 1 })) / 7.0);
			W.Time = (Civil - LyudFest::DaysFromCivil({ 2026, 10, 20 })) * 86400.0 + (Hour - 16.0) * 3600.0;
			W.Sunrise = S->Sunrise;
			W.Sunset = S->Sunset;
			W.bSunUp = W.Hour > W.Sunrise && W.Hour < W.Sunset;
			W.SunYaw = W.Hour < 12.f ? 0.f : 30.f;
		}

		/** The weather, the street's conditions, winter play's, the book club's, the festivals' (as the game sends them). */
		void Feed(bool bAll)
		{
			const LyudStreet::FSky K = SkyOf(*S, Day, Hour);
			W.Rain = K.Rain;
			W.bRain = K.Rain > 0.25f;
			W.TempC = K.TempC;
			W.Wind = K.Wind;
			W.Gloom = std::min(1.f, std::max(0.f, 0.6f * K.Cloud + 0.35f * std::min(1.f, K.Rain / 4.f)));
			const LyudFest::FDate D = Date();
			if (PlanDay != Day)
			{
				PlanDay = Day;
				const int Dd = Day;
				Plan = LyudStreet::PlanDay(D.Y, D.M, D.D, LyudFest::Weekday(D), [this, Dd](float H) { return SkyOf(*S, Dd, H); });
			}
			if (FestDaysFor != W.DayIndex() && !W.Circles.empty())
			{
				FestDaysFor = W.DayIndex();
				std::vector<int> FestDays;
				LyudPeople::CircleFestivalDays(Cal, W.DayIndex(), FestDays);
				W.SetFestivalDays(FestDays);
			}
			if (!bAll && ((long)Abs % 2) != 0)
			{
				return;     // the conditions every two seconds, as the game's subsystems tick them
			}
			LyudStreet::FNow N;
			N.Year = D.Y; N.Month = D.M; N.Day = D.D; N.Weekday = LyudFest::Weekday(D); N.Hour = Hour;
			N.Sky = K;
			N.Sunset = W.Sunset;
			const std::vector<LyudFest::FActive> Fest = Cal.At(D, Hour);
			N.bFestival = false;
			for (const LyudFest::FActive& A : Fest)
			{
				N.bFestival |= A.Rel >= 0.f && A.Rel < 24.f * Cal.Festivals[(size_t)A.Festival].Days;
			}
			const uint32_t Bits = LyudStreet::Conditions(N, Plan);
			for (int I = 0; I < LyudStreet::NumConds; I++)
			{
				const char* C = LyudStreet::CondName(I);
				if (C && *C)
				{
					W.SetCondition(C, (Bits >> I & 1) != 0);
				}
			}
			// winter play (ULyudWinterPlay::SendConditions): the rink while the pond holds (10-22, January), busy on a day off
			// or a weekend of the school's winter break; the walruses on Sunday mornings; the banya Tuesday to Sunday 10-22
			const bool bRink = S->bWinter && Hour >= 10.f && Hour < 22.f;
			std::string OffId;
			const bool bOff = Cal.IsDayOff(D, &OffId);
			W.SetCondition("rink", bRink);
			W.SetCondition("rink_busy", bRink && (bOff || N.Weekday >= 5));
			W.SetCondition("walrus", S->bWinter && N.Weekday == 6 && Hour >= 8.f && Hour < 10.5f);
			W.SetCondition("banya", N.Weekday != 0 && Hour >= 10.f && Hour < 22.f);
			// the book club: Thursday evenings (LyudReading), not on a holiday
			W.SetCondition("book_club", N.Weekday == 3 && Hour >= 18.1f && Hour < 20.f && !bOff);
			// the public holiday
			if (W.bDayOff != bOff || bAll)
			{
				W.bDayOff = bOff;
			}
			// the festivals' gatherings (ULyudFestivalSubsystem: a venue claimed by the first festival that wants it)
			std::vector<std::string> Want;
			std::set<std::string> Claimed;
			float WantStayUp = 0.f;
			for (const LyudFest::FActive& A : Fest)
			{
				const LyudFest::FFestival& F = Cal.Festivals[(size_t)A.Festival];
				for (const int Pi : A.Phases)
				{
					const LyudFest::FPhase& P = F.Phases[(size_t)Pi];
					if (Claimed.count(P.Venue))
					{
						continue;
					}
					Claimed.insert(P.Venue);
					const std::string Key = F.Id + "." + P.Id;
					Want.push_back(Key);
					if (std::find(Sent.begin(), Sent.end(), Key) == Sent.end())
					{
						const bool bStage = P.Face == "stage" && P.Venue == "square" && W.FindPlace("S-SQUARE-AUDIENCE") >= 0;
						const int Mode = P.Mode == "watch" ? 1 : (P.Mode == "sit" ? 2 : (P.Mode == "fair" ? 3 : 0));
						W.SetGathering(Key, bStage ? "S-SQUARE-AUDIENCE" : P.Venue, std::fmod(P.From + 48.f, 24.f), std::fmod(P.To + 48.f, 24.f), P.Pull,
							(EGatherMode)Mode, false, V3());
						Sent.push_back(Key);
					}
				}
				if (F.Late > 0.f && A.Rel >= 0.f && A.Rel < F.Late)
				{
					WantStayUp = std::max(WantStayUp, F.Late - std::floor(A.Rel / 24.f) * 24.f);
				}
			}
			for (size_t I = 0; I < Sent.size();)
			{
				if (std::find(Want.begin(), Want.end(), Sent[I]) == Want.end())
				{
					W.ClearGathering(Sent[I]);
					Sent.erase(Sent.begin() + (long)I);
				}
				else
				{
					I++;
				}
			}
			if (std::fabs(WantStayUp - StayUp) > 1e-3f || !bStayUpSent)
			{
				StayUp = WantStayUp;
				W.SetStayUp(StayUp);
				bStayUpSent = true;
			}
			// the snow: a snowfall lays it on the stretches again; the winter hands them out every few seconds
			if (S->bWinter)
			{
				if (K.Rain > 0.f && K.Snow > 0.5f)
				{
					for (FJob& J : Jobs) J.Done = std::min(J.Done, 0.f);
				}
				if (((long)Abs % 6) == 0) W.UpdateSnowSlots(Centre);
			}
		}

		std::string When() const
		{
			char B[64];
			std::snprintf(B, sizeof B, "%s %02d:%02d", DayName(Day), (int)Hour, (int)(std::fmod(Hour, 1.f) * 60.f));
			return B;
		}
		static const char* DayName(int D)
		{
			static const char* const N[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
			return D < 0 ? "Sun-" : N[D % 7];
		}
		std::string ActName(int A) const { return A >= 0 ? W.Activities[(size_t)A].Id : std::string("-"); }
		std::string PlaceName(int Pl) const { return Pl >= 0 ? W.Places[(size_t)Pl].Id : std::string("-"); }
		std::string Who(const FPerson& P) const
		{
			char B[512];
			const FPerson::FWay* Way = P.PathI >= 0 && P.PathI < (int)P.Path.size() ? &P.Path[(size_t)P.PathI] : nullptr;
			std::snprintf(B, sizeof B, "%s %s: %s %s at %s (%.1f %.1f %.1f) path %d/%zu%s%s why '%s'", When().c_str(), P.Key.c_str(), StateName(P.State),
				ActName(P.Activity).c_str(), PlaceName(P.Place).c_str(), P.Pos.X, P.Pos.Y, P.Pos.Z, P.PathI, P.Path.size(),
				Way ? (Way->Kind == 1 ? " indoors" : Way->Kind == 4 ? " line" : Way->Kind == 2 ? " cable" : Way->Kind == 3 ? " train" : "") : "",
				P.WalkWith >= 0 ? " (following)" : "", P.Why.substr(0, 50).c_str());
			return B;
		}

		/** Standing on the way for a reason of its own. */
		bool Held(const FPerson& P) const
		{
			return P.HoldFor > 0.f || P.MeetFor > 0.f || P.WatchFor > 0.f || P.DoorFor > 0.f || P.BreathFor > 0.f || P.StayFor > 0.f
				|| P.bCycleWait || P.BikeActUntil > W.Time || P.State != EState::Going;
		}

		/** A step's looks: every second the cheap ones (set out for a slot again, the crowds let go), every ten the rest. */
		void Look(bool bTen)
		{
			const bool bWatch = Abs >= (double)Born;
			for (const FEvent& E : W.Events)
			{
				if (E.Kind == EEvent::Leave && E.Place >= 0 && bWatch)
				{
					Leaves[E.Place].push_back({ Abs, E.Person });
				}
			}
			for (size_t Pi = 0; Pi < W.People.size(); Pi++)
			{
				const FPerson& P = W.People[Pi];
				FTrack& K = T[Pi];
				// the train's doors: out of the train at a halt
				if (K.Last == EState::Riding && P.State != EState::Riding && P.bTrain == false && P.RailTo >= 0 && bWatch)
				{
					Alights[P.RailTo].push_back({ Abs, (int)Pi });
				}
				// (the train's platform and the ride are on the same way: off the train they go on, not set out again)
				const bool bOnWay = K.Last == EState::Going || K.Last == EState::Waiting || K.Last == EState::Riding;
				if (P.State == EState::Going && P.Slot >= 0 && (!bOnWay || P.Slot != K.LastSlot) && bWatch)
				{
					auto& L = K.Sets;
					L.erase(std::remove_if(L.begin(), L.end(), [&](const std::pair<int, double>& X) { return X.second < Abs - 3600.0; }), L.end());
					L.push_back({ P.Slot, Abs });
					int Same = 0;
					for (const auto& X : L) Same += X.first == P.Slot ? 1 : 0;
					if (Same >= 3)
					{
						Replan.Add(ActName(P.Activity), Who(P) + " slot " + std::to_string(P.Slot));
						L.clear();
					}
				}
				if ((P.State == EState::Doing || P.State == EState::Settling) && !K.Sets.empty())
				{
					K.Sets.erase(std::remove_if(K.Sets.begin(), K.Sets.end(), [&](const std::pair<int, double>& X) { return X.first == P.Slot; }), K.Sets.end());
				}
				K.Last = P.State;
				K.LastSlot = P.Slot;
			}
			ReleaseCrowds();
			if (!bTen)
			{
				return;
			}
			Looks++;
			if (TraceWho >= 0 && Abs >= TraceFrom && Abs < TraceTo)
			{
				const FPerson& P = W.People[(size_t)TraceWho];
				std::printf("    trace %s speed %.2f sep %.2f/%.2f tether %d with %d huddle %d hold %.0f meet %.0f watch %.0f door %.0f breath %.0f\n", Who(P).c_str(), P.Speed,
					P.SepSide, P.SepPace, P.bTether ? 1 : 0, P.WalkWith, P.Huddle, P.HoldFor, P.MeetFor, P.WatchFor, P.DoorFor, P.BreathFor);
				if (P.PathI < (int)P.Path.size())
				{
					const V3 Nx = P.Path[(size_t)P.PathI].P;
					std::printf("          next (%.1f %.1f %.1f) kind %d, %.1f m\n", Nx.X, Nx.Y, Nx.Z, P.Path[(size_t)P.PathI].Kind, (Nx - P.Pos).Len());
				}
			}
			for (size_t Pi = 0; Pi < W.People.size(); Pi++)
			{
				const FPerson& P = W.People[Pi];
				FTrack& K = T[Pi];
				K.I = (K.I + 1) % FTrack::Ring;
				K.N = std::min(K.N + 1, FTrack::Ring);
				K.Pos[K.I] = P.Pos;
				K.Go[K.I] = !Held(P) && !P.bTether ? 1 : 0;
				K.Leg[K.I] = P.StateStart;
				if (!bWatch)
				{
					continue;
				}
				auto At = [&](int Back) { return (K.I - Back + FTrack::Ring * 2) % FTrack::Ring; };
				// stuck on the way: twelve looks back (2 min) all on the same way, not held, and never a metre from where it began
				bool bStuckNow = false;
				if (K.N >= 13)
				{
					bool bAll = true;
					float Far = 0.f;
					const V3 From = K.Pos[At(12)];
					for (int B = 0; B <= 12 && bAll; B++)
					{
						bAll = K.Go[At(B)] && K.Leg[At(B)] == P.StateStart;
						Far = std::max(Far, (K.Pos[At(B)] - From).Len());
					}
					bStuckNow = bAll && Far < 1.f;
				}
				if (bStuckNow && !K.bStuck)
				{
					Stuck.Add(ActName(P.Activity), Who(P));
					if (K.ReleasedAt > Abs - 1800.0 && K.Release >= 0) Releases[(size_t)K.Release].Stuck++;
				}
				StuckMinutes += bStuckNow ? 10.0 / 60.0 : 0.0;
				K.bStuck = bStuckNow;
				// round in circles: five minutes of the same way, 20 m walked at least, and back near the point they stand at now
				// three times (each time from 4 m away or more)
				if (K.N >= FTrack::Ring && K.CircleAgain < Abs)
				{
					bool bAll = true;
					float Walked = 0.f;
					for (int B = 0; B < FTrack::Ring && bAll; B++)
					{
						bAll = K.Go[At(B)] && K.Leg[At(B)] == P.StateStart;
						if (B > 0) Walked += (K.Pos[At(B)] - K.Pos[At(B - 1)]).Len2D();
					}
					const bool bLoop = P.Activity >= 0 && (W.Activities[(size_t)P.Activity].bWander || W.Activities[(size_t)P.Activity].LoopMax > 0.f);
					if (bAll && Walked > 20.f && !bLoop)
					{
						const V3 Here = K.Pos[K.I];
						int Visits = 0;
						bool bAway = true;
						for (int B = FTrack::Ring - 1; B >= 0; B--)
						{
							const float D = (K.Pos[At(B)] - Here).Len();     // (3D: a stair's flights pass over each other)
							if (D < 2.f && bAway) { Visits++; bAway = false; }
							else if (D > 4.f) bAway = true;
						}
						if (Visits >= 3)
						{
							Circle.Add(ActName(P.Activity), Who(P));
							K.CircleAgain = Abs + 1800.0;
							if (K.ReleasedAt > Abs - 1800.0 && K.Release >= 0) Releases[(size_t)K.Release].Circled++;
						}
					}
				}
				// idle for long
				if (P.State == EState::Idle)
				{
					if (K.IdleSince < 0.0) K.IdleSince = Abs;
					if (!K.bIdleSeen && Abs - K.IdleSince > 600.0 && !W.Gone(P))
					{
						K.bIdleSeen = true;
						Idle.Add(ActName(P.Activity), Who(P));
					}
				}
				else
				{
					K.IdleSince = -1.0;
					K.bIdleSeen = false;
				}
				// doing long past the planned end (the end a duty or the minutes set: Until; DutyEnd when they set out for one)
				if (P.State == EState::Doing && K.OverFor != P.StateStart && P.Activity >= 0 && P.Activity != W.SleepAct && P.Activity != W.GoneAct && !P.bStayHeld)
				{
					const double End = std::max(P.Until, P.DutyEnd);
					const double Len = std::max(60.0, End - P.StateStart);
					if (W.Time > End + std::max(1800.0, 0.5 * Len))
					{
						K.OverFor = P.StateStart;
						Over.Add(ActName(P.Activity), Who(P) + " planned end " + std::to_string((int)((W.Time - End) / 60.0)) + " min ago");
					}
				}
			}
			// the watched places: visitors (not the staff at work) doing something there now
			for (size_t I = 0; I < Watched.size(); I++)
			{
				const FWatchKind& K = *Watched[I].second;
				const int Wd = LyudFest::Weekday(Date());
				if ((K.Days >> Wd & 1) && Hour >= K.From && Hour < K.To && (!K.Cond || W.IsCondition(K.Cond)))
				{
					WatchToday[I] = 1;
				}
			}
			if (Looks % 6 == 0)
			{
				// every minute: who is where (visitors), for the empty places and the closed ones
				std::vector<int> AtPlace(W.Places.size(), 0);
				for (const FPerson& P : W.People)
				{
					if ((P.State == EState::Doing || P.State == EState::Settling) && P.Place >= 0 && P.Activity >= 0 && !W.Activities[(size_t)P.Activity].bStaff)
					{
						AtPlace[(size_t)P.Place]++;
						const FActivity& A = W.Activities[(size_t)P.Activity];
						const FPlace& Pl = W.Places[(size_t)P.Place];
						// closed: a public place (not a home, not a gathering's) at an hour none of its free activities could have
						// begun in for their longest stay and an hour more
						if (Pl.Kind != "flat" && A.bFree && !A.bGather && !A.bVisit && !A.bHome && W.GatheringAt(P.Place) == nullptr
							&& Looks % 30 == 0 && bWatch && Pl.bIndoor)
						{
							bool bOpen = false;
							for (const int Ai : PlaceActs[(size_t)P.Place])
							{
								const FActivity& B = W.Activities[(size_t)Ai];
								if (!B.bFree || !(B.Days >> W.Weekday & 1)) continue;
								const bool bWk = W.Weekday >= 5 && B.WkFrom >= 0.f;
								const float F0 = bWk ? B.WkFrom : B.From, F1 = bWk ? B.WkTo : B.To;
								bOpen = bOpen || TownWeek::InH(F0, F1 + B.MaxMinutes / 60.f + 1.f, Hour);
							}
							if (!bOpen)
							{
								Closed.Add(Pl.Kind + "/" + A.Id, When() + " " + Pl.Id + ": " + P.Key + " " + A.Id);
							}
						}
					}
				}
				for (size_t I = 0; I < Watched.size(); I++)
				{
					const FWatchKind& K = *Watched[I].second;
					const int Wd = LyudFest::Weekday(Date());
					if ((K.Days >> Wd & 1) && Hour >= K.From && Hour < K.To && (!K.Cond || W.IsCondition(K.Cond)))
					{
						SeenToday[I] += AtPlace[(size_t)Watched[I].first];
					}
				}
			}
		}

		/** The day is over: the watched places that had nobody in their hours. */
		void EndDay()
		{
			if (Abs >= (double)Born + 3600.0)
			{
				for (size_t I = 0; I < Watched.size(); I++)
				{
					if (WatchToday[I] && SeenToday[I] == 0)
					{
						const FWatchKind& K = *Watched[I].second;
						Empty.Add(K.What, std::string(DayName(Day - 1)) + " " + W.Places[(size_t)Watched[I].first].Id + " (" + K.What + ")");
					}
				}
			}
			std::fill(SeenToday.begin(), SeenToday.end(), 0);
			std::fill(WatchToday.begin(), WatchToday.end(), 0);
		}

		/** 04:00: every resident at home or in a bed, but for whoever is away, on a night shift, or on the ship. */
		void AtFour()
		{
			int Out = 0, Of = 0;
			for (const FPerson& P : W.People)
			{
				if (P.Home < 0 || W.Gone(P) || P.State == EState::Away || P.bExternal)
				{
					continue;
				}
				bool bShift = false;
				for (const FDuty& D : P.Duties)
				{
					const int A = W.ActOf(D);
					if (A >= 0 && A == W.SleepAct) continue;
					bShift = bShift || TownWeek::InShift(W, D, W.Weekday, W.Hour, 1.5f, 1.f, W.bDayOff);
				}
				if (bShift)
				{
					continue;
				}
				Of++;
				const bool bBed = P.Slot >= 0 && W.Slots[(size_t)P.Slot].Kind == "bed";
				if (P.Place == P.Home || bBed)
				{
					continue;
				}
				const std::string Kind = P.Place >= 0 ? W.Places[(size_t)P.Place].Kind : std::string("-");
				if (!TownWeek::InH(W.BedOf(P), W.WakeOf(P), W.Hour))
				{
					Awake.Add(Kind + "/" + ActName(P.Activity), Who(P), 3);
					continue;
				}
				Out++;
				NotHome.Add(Kind + "/" + ActName(P.Activity), Who(P), 10);
			}
			std::printf("    %s 04:00: %d of %d residents asleep by their day not at home or in a bed\n", DayName(Day), Out, Of);
		}

		/** Crowds let go at once: 12 or more leave one place within 3 minutes, or 6 or more get off the train at a halt. */
		void ReleaseCrowds()
		{
			auto Scan = [&](std::map<int, std::vector<std::pair<double, int>>>& M, size_t Least, const char* What)
			{
				for (auto& KV : M)
				{
					auto& L = KV.second;
					L.erase(std::remove_if(L.begin(), L.end(), [&](const std::pair<double, int>& X) { return X.first < Abs - 180.0; }), L.end());
					auto Again = ReleaseAgain.find(KV.first);
					if (L.size() >= Least && (Again == ReleaseAgain.end() || Again->second < Abs))
					{
						FRelease R;
						R.Where = std::string(What) + PlaceName(KV.first);
						R.At = Abs;
						R.Day = Day;
						R.Hour = Hour;
						for (const auto& X : L)
						{
							R.Who.push_back(X.second);
							T[(size_t)X.second].ReleasedAt = Abs;
							T[(size_t)X.second].Release = (int)Releases.size();
						}
						Releases.push_back(R);
						ReleaseAgain[KV.first] = Abs + 1800.0;
						L.clear();
					}
				}
			};
			Scan(Leaves, 20, "");
			Scan(Alights, 6, "train at ");
			for (FRelease& R : Releases)
			{
				if (!R.bDone && Abs > R.At + 1800.0)
				{
					R.bDone = true;
					for (const int Pi : R.Who)
					{
						const FPerson& P = W.People[(size_t)Pi];
						R.Arrived += P.State != EState::Going && P.State != EState::Idle ? 1 : 0;
					}
				}
			}
		}

		void Run(const FPart& Pt)
		{
			Abs = (Pt.FirstDay - 1) * 86400.0 + 21.0 * 3600.0;
			Born = (long)(Pt.FirstDay * 86400.0 + 1.5 * 3600.0);       // the first night's 01:30: the resettled have found their way
			SetClock();
			Feed(true);
			W.Resettle();
			const double End = (Pt.FirstDay + Pt.Days) * 86400.0 + 4.5 * 3600.0;
			int LastDay = Day;
			bool bFourDone = false;
			const auto T0 = std::chrono::steady_clock::now();
			long Steps = 0;
			while (Abs < End)
			{
				Abs += 1.0;
				SetClock();
				if (Day != LastDay)
				{
					EndDay();
					LastDay = Day;
					bFourDone = false;
				}
				Feed(false);
				const double Was = W.Time;
				W.Time -= 1.0;      // Step adds it
				W.Step(1.f);
				W.Time = Was;
				Look(((long)Abs % 10) == 0);
				W.Events.clear();
				Steps++;
				if (!bFourDone && Hour >= 4.f && Abs >= (double)Born)
				{
					bFourDone = true;
					AtFour();
				}
			}
			const double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
			std::printf("  (%ld steps of 1 s, %.0f s; snow stretches cleared %d)\n", Steps, Secs, SnowCleared);
		}

		void Report(const FPart& Pt)
		{
			std::printf("soakflow %s:\n", Pt.Name);
			for (const FTally* X : { &Stuck, &Over, &Idle, &Circle, &Replan, &Empty, &Closed, &NotHome, &Awake })
			{
				X->Print();
			}
			std::printf("  stuck person-minutes: %.0f\n", StuckMinutes);
			int RelPeople = 0, RelStuck = 0, RelCircled = 0, RelArrived = 0;
			std::printf("  crowds let go: %zu\n", Releases.size());
			for (const FRelease& R : Releases)
			{
				RelPeople += (int)R.Who.size();
				RelStuck += R.Stuck;
				RelCircled += R.Circled;
				RelArrived += R.Arrived;
				if (R.Who.size() < 40 && R.Stuck == 0 && R.Circled == 0) continue;
				std::printf("      %s %02d:%02d %-36s %3zu people: %d stuck, %d circled, %d at something after 30 min\n", DayName(R.Day), (int)R.Hour,
					(int)(std::fmod(R.Hour, 1.f) * 60.f), R.Where.c_str(), R.Who.size(), R.Stuck, R.Circled, R.Arrived);
			}
			std::printf("SOAK %s stuck=%ld stuck_min=%.0f over=%ld idle=%ld circles=%ld replans=%ld empty=%ld closed=%ld nothome=%ld awake=%ld releases=%zu rel_people=%d rel_stuck=%d rel_circled=%d rel_arrived=%d\n",
				Pt.Name, Stuck.N, StuckMinutes, Over.N, Idle.N, Circle.N, Replan.N, Empty.N, Closed.N, NotHome.N, Awake.N, Releases.size(), RelPeople, RelStuck, RelCircled, RelArrived);
		}
	};
}

static int SoakFlowRun(int Argc, char** Argv)
{
	using namespace SoakFlow;
	std::vector<const FPart*> Todo;
	for (const FPart& P : Parts)
	{
		if (Argc < 1 || std::strcmp(Argv[0], P.Name) == 0 || std::strcmp(Argv[0], "all") == 0)
		{
			Todo.push_back(&P);
		}
	}
	if (Todo.empty())
	{
		std::printf("soakflow: no part %s (winter_a, winter_b, spring_a, spring_b, summer_a, summer_b, autumn_a, autumn_b, all)\n", Argv[0]);
		return 1;
	}
	for (const FPart* Pt : Todo)
	{
		auto X = std::make_unique<FSoak>();
		if (!X->Boot(Pt->Season))
		{
			return 1;
		}
		const FSeason& S = Seasons[Pt->Season];
		std::printf("soakflow %s: %s, %04d-%02d-%02d + days %d..%d (%zu people, %zu watched places)\n", Pt->Name, S.Name, S.Y, S.M, S.D, Pt->FirstDay,
			Pt->FirstDay + Pt->Days - 1, X->W.People.size(), X->Watched.size());
		for (int D = Pt->FirstDay; D < Pt->FirstDay + Pt->Days; D++)
		{
			const LyudFest::FDate Dt = LyudFest::AddDays(X->Monday, D);
			std::string Fs;
			for (const LyudFest::FActive& A : X->Cal.At(Dt, 12.f))
			{
				if (A.Rel >= 0.f) Fs += " " + X->Cal.Festivals[(size_t)A.Festival].Id;
			}
			const LyudStreet::FSky K = SkyOf(S, D, 15.f);
			std::printf("    %s %02d-%02d: %.0f..%.0f C, wind %.0f m/s%s%s%s\n", FSoak::DayName(D), Dt.M, Dt.D, S.Days[D].TMin, S.Days[D].TMax, S.Days[D].Wind,
				S.Days[D].R0 > 0.f ? (K.Snow > 0.5f ? ", snow" : ", rain") : "", X->Cal.IsDayOff(Dt) ? ", a day off" : "", Fs.c_str());
		}
		std::fflush(stdout);
		X->Run(*Pt);
		X->Report(*Pt);
		std::fflush(stdout);
	}
	return 0;
}
