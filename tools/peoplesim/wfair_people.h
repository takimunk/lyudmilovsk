// The weekend fair on the promenade, the townsfolk's side (docs/weekend_fair.md): the places and activities of
// tools/town/weekend_fair.py, switched by the conditions ULyudStreetLife works out (StreetLifeModel.h: wfair_setup, wfair_out,
// wfair_open, wfair_eve, fair_rides). Included by peoplesim.cpp: run.sh wfair, run.sh wfair_edges.
//
// The conditions are those of LyudStreet::Conditions (the game's own rule) for a week of September 2027 (Friday the 17th), the
// sky as each scene asks. The rides are watched as the game turns them: a ride's go is decided while it stands, by its
// condition (ALyudFunfair, ALyudFairRides: R.bGo), so a go begun is finished though the hour strikes and a ride shut while it
// stands does not go again. Every second each rider is looked at: nobody sits on a seat of a ride that is turning without a go
// of its own (a ride at rest while the town thinks it turns), nobody gets off a ride while it turns, nobody walks onto a seat
// in mid-run.
//
// run.sh wfair, on the real town:
//   a Friday evening (wfair_setup 17-20): the crew puts the fair up;
//   a Saturday 8:30-23:30 (open 10-22, the evening from 16:30 by the sim's sun): the tents' people at their counters all day, the
//     lane walked, queues at the tents and the cash booth, riders on the chain swing and the boats, more people under the bulbs
//     in the evening than at noon, everybody gone after closing (the chain swing stands at 22:00 with half a minute of its stand
//     left: its riders get off and do not sit through a go that never comes);
//   a Wednesday: nobody at any of the fair's activities;
//   no slot of the fair's places overbooked.
// run.sh wfair_edges:
//   a Sunday 9:30-23:00 (open 10-21, standing till 22:30): the crew on post, closing at nine, nobody left by half past;
//   a Saturday afternoon with a shower 14:50-15:40 (wfair_open off while it lasts): the rides stop after the go they are in,
//     nobody rides in the shower, the riders come back after it;
//   a Monday: nobody.

#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/StreetLifeModel.h"

namespace WfairTest
{
	const char* const ActNames[] = { "wfair_set_up", "wfair_vend", "wfair_stroll", "wfair_eve_stroll", "wfair_buy", "wfair_ticket", "wfair_snack",
		"wfair_watch", "wfair_ride_chain", "wfair_ride_boats", "wfair_game", "wfair_listen", "fair_ride_carousel", "fair_ride_wheel" };
	enum { SetUp, Vend, Stroll, EveStroll, Buy, Ticket, Snack, Watch, RideChain, RideBoats, Game, Listen, RideCarousel, RideWheel, NumActs };
	const char* const Conds[] = { "fair_rides", "wfair_setup", "wfair_out", "wfair_open", "wfair_eve" };
	const LyudStreet::ECond CondBits[] = { LyudStreet::FairRides, LyudStreet::WfairSetup, LyudStreet::WfairOut, LyudStreet::WfairOpen, LyudStreet::WfairEve };
	inline bool IsRide(int A) { return A == RideChain || A == RideBoats || A == RideCarousel || A == RideWheel; }

	/** Who is at each of the fair's activities now, and how the riders sit. */
	struct FCount { int N[NumActs] = {}; int Seated = 0, Waiting = 0, All = 0; };

	/** The real town with the fair's activities and places looked up, a clock in the week of Monday 13 September 2027, the
	 *  conditions by LyudStreet::Conditions and the rides' goes as the game decides them. */
	struct FFair
	{
		FWorld W;
		FClock C;
		int Act[NumActs] = {};
		std::map<int, int> Which;
		std::vector<int> FairPlaces;
		bool bOk = false;
		int Overbooked = 0;
		// the rides as the game turns them: the go of the run now (latched while they stand)
		bool Go[NumActs] = {};
		uint32_t Bits = 0;
		// the riders: seated a second ago, and on which ride
		std::map<int, int> WasOn;
		int SeatedNoGo = 0, OffMidGo = 0, OnMidRun = 0;
		std::string FirstBad;
		// the sky of the scene: rain (mm/h) from RainFrom to RainTo, hours
		float RainFrom = -1.f, RainTo = -1.f;
		LyudStreet::FDayPlan Plan;
		int PlanDay = -1;

		bool Load()
		{
			if (!W.Load(DataDir, AnimalsDir))
			{
				std::printf("load failed: %s\n", W.LastError.c_str());
				return false;
			}
			W.AssignHomes();
			AttachRail(W);
			bool bAll = true;
			for (int I = 0; I < NumActs; I++)
			{
				Act[I] = W.FindActivity(ActNames[I]);
				bAll = bAll && Act[I] >= 0;
				Which[Act[I]] = I;
			}
			CHECK(bAll, "the fair's fourteen activities are in the town");
			for (int Pi = 0; Pi < (int)W.Places.size(); Pi++)
			{
				const std::string& Id = W.Places[(size_t)Pi].Id;
				if (Id.rfind("P-WFAIR", 0) == 0 || Id == "P-RIDE-CAROUSEL" || Id == "P-RIDE-WHEEL")
				{
					FairPlaces.push_back(Pi);
				}
			}
			CHECK(FairPlaces.size() == 14, "the fair's fourteen places are in the town (%zu)", FairPlaces.size());
			bOk = bAll && FairPlaces.size() == 14;
			return bOk;
		}

		LyudStreet::FSky SkyAt(float Hour) const
		{
			LyudStreet::FSky S;
			S.TempC = 17.f;
			S.Cloud = 0.4f;
			S.Rain = Hour >= RainFrom && Hour < RainTo ? 1.2f : 0.f;
			return S;
		}

		/** The game's conditions now (17-19 September 2027 are a Friday, a Saturday, a Sunday). */
		void SetConditions()
		{
			const int Day = 13 + W.Weekday;
			if (PlanDay != Day)
			{
				PlanDay = Day;
				Plan = LyudStreet::PlanDay(2027, 9, Day, W.Weekday, [this](float H) { return SkyAt(H); });
			}
			LyudStreet::FNow N;
			N.Year = 2027; N.Month = 9; N.Day = Day; N.Weekday = W.Weekday; N.Hour = W.Hour;
			N.Sky = SkyAt(W.Hour);
			N.Sunset = W.Sunset;
			Bits = LyudStreet::Conditions(N, Plan);
			for (int I = 0; I < 5; I++)
			{
				W.SetCondition(Conds[I], (Bits & CondBits[I]) != 0);
			}
		}

		void Begin(int Weekday, float Hour)
		{
			for (const char* K : Conds) W.SetCondition(K, false);
			W.TempC = 18.f;
			C = FClock::At(Weekday, Hour);
			C.Set(W);
			SetConditions();
			W.Resettle();
			WasOn.clear();
			for (int A = 0; A < NumActs; A++) Go[A] = false;
		}

		/** A ride's place in its cycle: seconds into it, and does it stand. */
		bool Stands(int A, double* Into = nullptr) const
		{
			const FActivity& R = W.Activities[(size_t)Act[A]];
			double X = std::fmod(W.Time - R.CycleOffset, R.CycleRun + R.CycleStand);
			X += X < 0.0 ? R.CycleRun + R.CycleStand : 0.0;
			if (Into) *Into = X;
			return X >= R.CycleRun;
		}

		void Step(float Dt)
		{
			C.Seconds += Dt;
			C.Set(W);
			SetConditions();
			W.Step(Dt);
			W.Events.clear();
			for (const int Pl : FairPlaces)
			{
				for (const int S : W.Places[(size_t)Pl].Slots)
				{
					Overbooked += (int)W.Slots[(size_t)S].Users.size() > W.Slots[(size_t)S].Capacity ? 1 : 0;
				}
			}
			// the game's rides: a go is decided while it stands
			for (int A = 0; A < NumActs; A++)
			{
				if (IsRide(A) && Stands(A))
				{
					Go[A] = W.ConditionOk(W.Activities[(size_t)Act[A]]);
				}
			}
			WatchRiders();
		}

		/** Every second: the riders against the rides as the game turns them. */
		void WatchRiders()
		{
			std::map<int, int> On;
			for (const FPerson& P : W.People)
			{
				const auto It = Which.find(P.Activity);
				if (It == Which.end() || !IsRide(It->second) || (P.State != EState::Doing && P.State != EState::Settling) || P.bCycleWait)
				{
					continue;
				}
				On[P.Id] = It->second;
			}
			auto Bad = [&](int& Count, const FPerson* P, const char* What)
			{
				Count++;
				if (FirstBad.empty() && P)
				{
					char B[160];
					std::snprintf(B, sizeof B, "%s %s at %02d:%02d:%02d", P->Key.c_str(), What, (int)W.Hour, (int)(W.Hour * 60.f) % 60, (int)(W.Hour * 3600.f) % 60);
					FirstBad = B;
				}
			};
			for (const FPerson& P : W.People)
			{
				const auto Now = On.find(P.Id);
				const auto Was = WasOn.find(P.Id);
				if (Now != On.end())
				{
					double Into = 0.0;
					const bool bStands = Stands(Now->second, &Into);
					// on a seat of a ride that turns this run without a go (3 s to get off, as the town's step lets them)
					if (!bStands && !Go[Now->second] && Into > 4.0)
					{
						Bad(SeatedNoGo, &P, "sits on a ride that stays at rest");
					}
					// sat down since a second ago while it turns (the stand's last second counts as the stand)
					if (Was == WasOn.end() && !bStands && Into > 2.0)
					{
						Bad(OnMidRun, &P, "takes a seat in mid-run");
					}
				}
				else if (Was != WasOn.end())
				{
					double Into = 0.0;
					const bool bStands = Stands(Was->second, &Into);
					const FActivity& R = W.Activities[(size_t)Act[Was->second]];
					if (!bStands && Go[Was->second] && Into > 2.0 && Into < R.CycleRun - 1.0)
					{
						Bad(OffMidGo, &P, "gets off while it turns");
					}
				}
			}
			WasOn.swap(On);
		}

		FCount Count() const
		{
			FCount K;
			for (const FPerson& P : W.People)
			{
				const auto It = Which.find(P.Activity);
				if (It == Which.end() || P.State != EState::Doing)
				{
					continue;
				}
				K.N[It->second]++;
				K.All++;
				if (IsRide(It->second))
				{
					K.Seated += P.bCycleWait ? 0 : 1;
					K.Waiting += P.bCycleWait ? 1 : 0;
				}
			}
			return K;
		}

		void ReportRiders(const char* When)
		{
			CHECK(SeatedNoGo == 0 && OffMidGo == 0 && OnMidRun == 0,
				"%s: the riders go with the rides as the game turns them: nobody on a ride that stays at rest (%d rider-seconds), nobody off one "
				"that turns (%d), nobody on in mid-run (%d)%s%s", When, SeatedNoGo, OffMidGo, OnMidRun, FirstBad.empty() ? "" : "; first: ", FirstBad.c_str());
			SeatedNoGo = OffMidGo = OnMidRun = 0;
			FirstBad.clear();
		}
	};
}

static int WeekendFair()
{
	using namespace WfairTest;
	const int Fails0 = Failures;
	std::printf("the weekend fair (docs/weekend_fair.md):\n");
	FFair F;
	if (!F.Load())
	{
		return 1;
	}
	FWorld& W = F.W;

	// ---- Friday evening: the crew puts it up
	{
		F.Begin(4, 16.f);
		int Peak = 0, SetupWrong = 0;
		for (int I = 0; I < (int)(4.5f * 3600.f); I++)
		{
			F.Step(1.f);
			const bool bSetup = (F.Bits & LyudStreet::WfairSetup) != 0;
			SetupWrong += bSetup != (W.Hour >= 17.f && W.Hour < 20.f) ? 1 : 0;
			if (I % 30 == 0)
			{
				Peak = std::max(Peak, F.Count().N[SetUp]);
			}
		}
		CHECK(SetupWrong == 0, "Friday: wfair_setup from five to eight (%d seconds off)", SetupWrong);
		CHECK(Peak >= 6, "Friday evening: the crew puts the fair up, at most %d at it at once (at least 6 of 11)", Peak);
		std::printf("    Friday: up to %d putting it up\n", Peak);
	}

	// ---- Saturday
	{
		F.Begin(5, 8.5f);
		FCount Noon, Eve, Late, Before;
		int MinVend = 99, PeakSeated = 0, PeakWait = 0, EveWrong = 0;
		double Mins[NumActs] = {};
		for (int I = 0; I < (int)(15.f * 3600.f); I++)
		{
			F.Step(1.f);
			const float Hour = W.Hour;
			// the evening as the game's rule: open and from three quarters of an hour before the sunset
			EveWrong += ((F.Bits & LyudStreet::WfairEve) != 0) != (Hour >= 10.f && Hour < 22.f && Hour >= W.Sunset - 0.75f) ? 1 : 0;
			if (I % 5 != 0)
			{
				continue;
			}
			const FCount K = F.Count();
			for (int A = 0; A < NumActs; A++)
			{
				Mins[A] += K.N[A] * 5.0 / 60.0;
			}
			auto Max = [&](FCount& Into) { for (int A = 0; A < NumActs; A++) Into.N[A] = std::max(Into.N[A], K.N[A]); Into.All = std::max(Into.All, K.All); };
			if (Hour < 9.5f) Max(Before);
			if (Hour >= 11.5f && Hour < 13.5f) Max(Noon);
			if (Hour >= 18.f && Hour < 21.f) Max(Eve);
			if (Hour >= 22.6f) Max(Late);
			if (Hour >= 10.5f && Hour < 21.5f)
			{
				MinVend = std::min(MinVend, K.N[Vend]);
				PeakSeated = std::max(PeakSeated, K.Seated);
				PeakWait = std::max(PeakWait, K.Waiting);
			}
		}
		std::printf("    Saturday person-minutes:");
		for (int A = 0; A < NumActs; A++) std::printf(" %s %.0f", ActNames[A] + (A < 12 ? 6 : 0), Mins[A]);
		std::printf("\n    at once: noon %d, evening %d (eve strollers %d), after closing %d; vendors never under %d; riders seated up to %d, waiting up to %d\n",
			Noon.All, Eve.All, Eve.N[EveStroll], Late.All, MinVend, PeakSeated, PeakWait);
		CHECK(EveWrong == 0, "Saturday: wfair_eve from %.2f (45 minutes before the sunset) to closing (%d seconds off)", W.Sunset - 0.75f, EveWrong);
		CHECK(Before.All - Before.N[Vend] == 0, "Saturday: nobody but the crew at the fair before it opens (%d)", Before.All - Before.N[Vend]);
		CHECK(MinVend >= 9, "Saturday: the tents' and rides' people at their places all day, never under %d of 11 (at least 9)", MinVend);
		CHECK(Noon.All - Noon.N[Vend] >= 12, "Saturday noon: the town at the fair, up to %d besides the crew (at least 12)", Noon.All - Noon.N[Vend]);
		CHECK(Eve.All - Eve.N[Vend] >= 20, "Saturday evening: the lane under the bulbs, up to %d besides the crew (at least 20)", Eve.All - Eve.N[Vend]);
		CHECK(Eve.N[EveStroll] >= 6, "Saturday evening: the evening stroll, up to %d at once (at least 6)", Eve.N[EveStroll]);
		CHECK(Mins[Buy] >= 60 && Mins[Ticket] >= 20 && Mins[Snack] >= 60, "Saturday: buying, tickets, snacks (%.0f, %.0f, %.0f person-minutes)", Mins[Buy], Mins[Ticket], Mins[Snack]);
		CHECK(Mins[RideChain] >= 60 && Mins[RideBoats] >= 30, "Saturday: the chain swing and the boats are ridden (%.0f, %.0f person-minutes)", Mins[RideChain], Mins[RideBoats]);
		CHECK(Mins[Game] >= 20 && Mins[Listen] >= 20 && Mins[Watch] >= 30, "Saturday: games, the organ, watchers by the fences (%.0f, %.0f, %.0f person-minutes)", Mins[Game], Mins[Listen], Mins[Watch]);
		CHECK(PeakSeated >= 4, "Saturday: riders in the seats, up to %d at once (at least 4)", PeakSeated);
		F.ReportRiders("Saturday");
		CHECK(Late.All == 0, "Saturday: half an hour after closing nobody is left (%d)", Late.All);
	}

	// ---- a Wednesday: nothing
	{
		F.Begin(2, 11.f);
		int Any = 0;
		for (int I = 0; I < 3 * 3600; I++)
		{
			F.Step(1.f);
			if (I % 60 == 0)
			{
				const FCount K = F.Count();
				Any = std::max(Any, K.All - K.N[RideCarousel] - K.N[RideWheel]);
			}
		}
		CHECK(Any == 0 && (F.Bits & (LyudStreet::WfairOut | LyudStreet::FairRides)) == 0, "a Wednesday: nobody at the fair's activities (%d)", Any);
	}
	CHECK(F.Overbooked == 0, "no slot of the fair's places overbooked (%d slot-seconds)", F.Overbooked);
	return Failures - Fails0;
}

static int WeekendFairEdges()
{
	using namespace WfairTest;
	const int Fails0 = Failures;
	std::printf("the weekend fair's edges: Sunday's closing, a shower, a Monday (docs/weekend_fair.md):\n");
	FFair F;
	if (!F.Load())
	{
		return 1;
	}
	FWorld& W = F.W;

	// ---- Sunday: open 10-21, standing till 22:30
	{
		F.Begin(6, 9.5f);
		int MinVend = 99, AfterClose = 0, Gone = 0, OpenWrong = 0, Seated = 0;
		double Visit = 0.0;
		for (int I = 0; I < (int)(13.5f * 3600.f); I++)
		{
			F.Step(1.f);
			const float Hour = W.Hour;
			OpenWrong += ((F.Bits & LyudStreet::WfairOpen) != 0) != (Hour >= 10.f && Hour < 21.f) ? 1 : 0;
			OpenWrong += ((F.Bits & LyudStreet::WfairOut) != 0) != (Hour < 22.5f) ? 1 : 0;
			if (I % 5 != 0)
			{
				continue;
			}
			const FCount K = F.Count();
			if (Hour >= 10.5f && Hour < 20.5f)
			{
				MinVend = std::min(MinVend, K.N[Vend]);
				Visit += (K.All - K.N[Vend]) * 5.0 / 60.0;
				Seated = std::max(Seated, K.Seated);
			}
			// the old fair's rides keep their own hours (10-19 at the weekend out of summer): only the weekend fair's people
			if (Hour >= 21.5f) AfterClose = std::max(AfterClose, K.All - K.N[RideCarousel] - K.N[RideWheel]);
			if (Hour >= 22.6f) Gone = std::max(Gone, K.All);
		}
		std::printf("    Sunday: vendors never under %d, %.0f person-minutes of visitors, riders seated up to %d\n", MinVend, Visit, Seated);
		CHECK(OpenWrong == 0, "Sunday: open from ten to nine, standing till half past ten (%d seconds off)", OpenWrong);
		CHECK(MinVend >= 9, "Sunday: the crew at their places all day, never under %d of 11 (at least 9)", MinVend);
		CHECK(Visit >= 600.0 && Seated >= 4, "Sunday: the town comes (%.0f person-minutes besides the crew, riders up to %d at once)", Visit, Seated);
		CHECK(AfterClose == 0, "Sunday: half an hour after the nine o'clock closing nobody at the fair (%d)", AfterClose);
		CHECK(Gone == 0, "Sunday: nobody at any of it once it is gone (%d)", Gone);
		F.ReportRiders("Sunday");
	}

	// ---- a Saturday afternoon with a shower: wfair_open (and fair_rides) off while it lasts
	{
		F.RainFrom = 14.85f;
		F.RainTo = 15.65f;
		F.Begin(5, 12.5f);
		int InShower = 0, RidersAfter = 0, VendShower = 99;
		bool bShut = false;
		for (int I = 0; I < 5 * 3600; I++)
		{
			F.Step(1.f);
			const float Hour = W.Hour;
			bShut |= Hour >= 15.f && Hour < 15.6f && (F.Bits & LyudStreet::WfairOpen) == 0;
			if (I % 5 != 0)
			{
				continue;
			}
			const FCount K = F.Count();
			// three minutes in: the go they were in is over (the chain swing's is 110 s, the boats' 100 s)
			if (Hour >= 14.85f + 3.f / 60.f && Hour < 15.65f)
			{
				InShower = std::max(InShower, K.N[RideChain] + K.N[RideBoats] + K.N[RideCarousel] + K.N[RideWheel]);
				VendShower = std::min(VendShower, K.N[Vend]);
			}
			if (Hour >= 16.f)
			{
				RidersAfter = std::max(RidersAfter, K.Seated);
			}
		}
		std::printf("    a shower: riders at most %d while it lasts, the crew %d at their places at least, riders after it up to %d\n", InShower, VendShower, RidersAfter);
		CHECK(bShut, "a shower shuts the fair while it lasts (StreetLifeModel)");
		CHECK(InShower == 0, "a shower: nobody rides once the go they were in is over (%d)", InShower);
		CHECK(RidersAfter >= 3, "after the shower the rides are ridden again (up to %d seated)", RidersAfter);
		F.ReportRiders("a Saturday with a shower");
		F.RainFrom = F.RainTo = -1.f;
	}

	// ---- a Monday: nothing at all
	{
		F.Begin(0, 10.f);
		int Any = 0;
		for (int I = 0; I < 2 * 3600; I++)
		{
			F.Step(1.f);
			if (I % 60 == 0)
			{
				Any = std::max(Any, F.Count().All);
			}
		}
		CHECK(Any == 0 && (F.Bits & (LyudStreet::WfairOut | LyudStreet::WfairOpen | LyudStreet::FairRides)) == 0,
			"a Monday in September: no fair, no rides, nobody at any of it (%d)", Any);
	}
	CHECK(F.Overbooked == 0, "no slot of the fair's places overbooked (%d slot-seconds)", F.Overbooked);
	return Failures - Fails0;
}
