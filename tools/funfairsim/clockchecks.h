// The rides' one clock and the fair's calendar (docs/weekend_fair.md), included by funfairtest.cpp.
//
// run.sh clock: the four rides of Content/City/funfair.json (read from stdin, one per line, as run.sh prints them) turned by
//   FunfairModel.h over whole cycles at three clocks (the game's first second, eight days on, ten years on), 10 ms a step:
//   every angle, speed and seat a number; a seat never jumps (the ride's angle and the seats' points move no faster than the
//   ride can, across the wrap from one cycle to the next too); the speed never jumps; at every stand each seat is back on its
//   own spot, and a ride with whole turns is at rest on the same spot it left; the boats hang still at both ends of a go;
//   odd numbers (no stand, no ramp, a ramp longer than the run, a clock before the game, a clock a million years on) give
//   numbers, not NaN.
// run.sh calendar: StreetLifeModel.h's conditions for the fair over every five minutes from the game's first day (20 October
//   2026) to the end of 2028, a fine climate: wfair_out exactly from Friday 17:00 to Sunday 22:30 every weekend (across the
//   New Year too: Friday 31 December 2027), wfair_setup Friday 17-20, wfair_open Saturday 10-22 and Sunday 10-21, wfair_eve only
//   while open and from 45 minutes before the sunset, nothing on Monday to Thursday; a hard frost, a day of pouring rain and
//   a shower each shut it as they should.

#include <cmath>
#include <iostream>

namespace FunfairClock
{
	struct FRideSpec
	{
		std::string Id, Kind;
		double Run = 0.0, Stand = 0.0, Offset = 0.0, Turns = 1.0, Ramp = 1.0;
		double Arm = 0.0, Chain = 0.0, Top = 0.0, Lift = 0.0, Hang = 0.0, Swing = 0.0;
		int Seats = 1, Boats = 0;
	};

	struct FP { double X = 0.0, Y = 0.0, Z = 0.0; };
	inline double Dist(const FP& A, const FP& B) { return std::sqrt((A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y) + (A.Z - B.Z) * (A.Z - B.Z)); }
	inline bool Finite(const FP& P) { return std::isfinite(P.X) && std::isfinite(P.Y) && std::isfinite(P.Z); }

	/** The chain swing's seat K at game second T, metres from the hub's foot, as ALyudFunfair::SeatOf puts it. */
	inline FP ChainSeat(const FRideSpec& R, const LyudFunfair::FTurning& T, double Sec, int K)
	{
		const double V = LyudFunfair::SpeedDeg(T, Sec);
		const double U = std::min(1.0, std::max(0.0, V / std::max(1e-3, LyudFunfair::CruiseDeg(T))));
		const double Up01 = U * U * (3.0 - 2.0 * U);
		const double Psi = (std::fmod(LyudFunfair::AngleDeg(T, Sec), 360.0) + 360.0 * K / R.Seats) * LyudFunfair::Pi / 180.0;
		const double Fly = LyudFunfair::FlyOutRad(V, R.Arm, R.Chain);
		// the chain from the hanging point, tilted out by Fly
		const double Out = R.Arm + R.Chain * std::sin(Fly);
		FP P;
		P.X = std::cos(Psi) * Out;
		P.Y = std::sin(Psi) * Out;
		P.Z = R.Top + R.Lift * Up01 - R.Chain * std::cos(Fly);
		return P;
	}

	/** A turning ride's seat on a circle of radius 1 (the carousel's deck, the wheel's rim). */
	inline FP RimSeat(const LyudFunfair::FTurning& T, double Sec, int K, int Seats)
	{
		const double A = (std::fmod(LyudFunfair::AngleDeg(T, Sec), 360.0) + 360.0 * K / std::max(1, Seats)) * LyudFunfair::Pi / 180.0;
		FP P;
		P.X = std::cos(A);
		P.Y = std::sin(A);
		return P;
	}

	inline double Wrap180(double D)
	{
		D = std::fmod(D + 180.0, 360.0);
		return D < 0.0 ? D + 180.0 : D - 180.0;
	}
}

static void ClockChecks()
{
	using namespace FunfairClock;
	std::printf("the rides' one clock (FunfairModel.h, Content/City/funfair.json):\n");
	std::vector<FRideSpec> Rides;
	std::string Line;
	while (std::getline(std::cin, Line))
	{
		FRideSpec R;
		char Id[64] = {}, Kind[64] = {};
		if (std::sscanf(Line.c_str(), "%63s %63s %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %d %d", Id, Kind, &R.Run, &R.Stand, &R.Offset, &R.Turns, &R.Ramp,
				&R.Arm, &R.Chain, &R.Top, &R.Lift, &R.Hang, &R.Swing, &R.Seats, &R.Boats) == 15)
		{
			R.Id = Id;
			R.Kind = Kind;
			Rides.push_back(R);
		}
	}
	CHECK(Rides.size() == 4, "four rides read from funfair.json (%zu)", Rides.size());
	const double Dt = 0.01;
	const double Clocks[] = { 0.0, 8.0 * 86400.0 + 3.0, 3650.0 * 86400.0 + 17.0 };
	for (const FRideSpec& R : Rides)
	{
		const LyudFunfair::FCycle Cy{ R.Run, R.Stand, R.Offset };
		const double Period = LyudFunfair::Period(Cy);
		if (R.Kind == "boats")
		{
			bool bFinite = true, bStill = true, bSmooth = true;
			double Peak = 0.0, MaxStep = 0.0;
			const double Tp = LyudFunfair::BoatPeriod(R.Hang);
			for (const double T0 : Clocks)
			{
				for (int B = 1; B < R.Boats; B++)
				{
					double Was = LyudFunfair::BoatSwingDeg(LyudFunfair::Phase(Cy, T0), R.Run, R.Hang, R.Swing, B);
					for (double T = T0 + Dt; T < T0 + 2.0 * Period; T += Dt)
					{
						const double P = LyudFunfair::Phase(Cy, T);
						const double A = LyudFunfair::BoatSwingDeg(P, R.Run, R.Hang, R.Swing, B);
						bFinite &= std::isfinite(A);
						bStill &= !LyudFunfair::Stands(Cy, T) || A == 0.0;
						// a swing of Swing degrees at its own period: no faster than 2 pi Swing / Tp (and the envelope's own rise)
						const double Step = std::fabs(A - Was);
						MaxStep = std::max(MaxStep, Step);
						bSmooth &= Step <= (2.0 * LyudFunfair::Pi * R.Swing / (Tp * 0.95) + R.Swing / 10.0) * Dt * 1.05;
						Peak = std::max(Peak, std::fabs(A));
						Was = A;
					}
				}
			}
			CHECK(bFinite && bStill && bSmooth && Peak <= R.Swing + 1e-9 && Peak > R.Swing * 0.9,
				"%s: the town's boats rock to %.1f degrees, hang still while it stands, never jump (%.3f degrees in 10 ms at most) at the start, 8 days and 10 years on",
				R.Id.c_str(), Peak, MaxStep);
			continue;
		}
		LyudFunfair::FTurning T;
		T.Cycle = Cy;
		T.Turns = R.Turns;
		T.Ramp = R.Ramp;
		const double Cruise = LyudFunfair::CruiseDeg(T);
		const double Accel = Cruise / std::min(R.Ramp, R.Run * 0.5);
		bool bFinite = true, bAngle = true, bSpeed = true, bRest = true, bSeat = true;
		double MaxAngleStep = 0.0, MaxSeatStep = 0.0, MaxSpeedStep = 0.0, WorstRest = 0.0;
		const int Seats = R.Kind == "chain" ? R.Seats : (R.Kind == "carousel" ? 8 : std::max(1, R.Seats));
		// a seat moves no faster than the rim's speed at full speed plus the chain's rise and swing out
		const double SeatBound = (R.Kind == "chain" ? (R.Arm + R.Chain) * Cruise * LyudFunfair::Pi / 180.0 * 1.05 + 2.0 : Cruise * LyudFunfair::Pi / 180.0 * 1.05) * Dt;
		for (const double T0 : Clocks)
		{
			double WasA = LyudFunfair::AngleDeg(T, T0), WasV = LyudFunfair::SpeedDeg(T, T0);
			std::vector<FP> WasSeat;
			for (int K = 0; K < Seats; K++) WasSeat.push_back(R.Kind == "chain" ? ChainSeat(R, T, T0, K) : RimSeat(T, T0, K, Seats));
			for (double Sec = T0 + Dt; Sec < T0 + 2.0 * Period + Dt; Sec += Dt)
			{
				const double A = LyudFunfair::AngleDeg(T, Sec), V = LyudFunfair::SpeedDeg(T, Sec);
				bFinite &= std::isfinite(A) && std::isfinite(V);
				const double DA = std::fabs(Wrap180(A - WasA));
				MaxAngleStep = std::max(MaxAngleStep, DA);
				bAngle &= DA <= Cruise * Dt * 1.0001 + 1e-9;
				MaxSpeedStep = std::max(MaxSpeedStep, std::fabs(V - WasV));
				bSpeed &= std::fabs(V - WasV) <= Accel * Dt * 1.01 + 1e-9;
				if (LyudFunfair::Stands(T.Cycle, Sec))
				{
					// at rest on its own spot: a whole number of turns
					const double Off = std::fabs(Wrap180(A));
					WorstRest = std::max(WorstRest, Off);
					bRest &= Off < 1e-6 && V == 0.0;
				}
				for (int K = 0; K < Seats; K++)
				{
					const FP S = R.Kind == "chain" ? ChainSeat(R, T, Sec, K) : RimSeat(T, Sec, K, Seats);
					bFinite &= Finite(S);
					const double D = Dist(S, WasSeat[(size_t)K]);
					MaxSeatStep = std::max(MaxSeatStep, D);
					bSeat &= D <= SeatBound;
					WasSeat[(size_t)K] = S;
				}
				WasA = A;
				WasV = V;
			}
		}
		CHECK(bFinite, "%s: every angle, speed and seat a number over two cycles at the start, 8 days and 10 years on", R.Id.c_str());
		CHECK(bAngle && bSpeed, "%s: the angle never jumps, across the cycle's wrap too (%.4f degrees in 10 ms at most, %.4f at full speed), nor the speed (%.4f deg/s)",
			R.Id.c_str(), MaxAngleStep, Cruise * Dt, MaxSpeedStep);
		CHECK(bSeat, "%s: the %d seats never jump (%.4f %s in 10 ms at most)", R.Id.c_str(), Seats, MaxSeatStep, R.Kind == "chain" ? "m" : "of the radius");
		CHECK(bRest, "%s: at every stand each seat is back on its own spot (%.2g degrees off at worst)", R.Id.c_str(), WorstRest);
	}
	// odd numbers: no NaN
	{
		bool bFinite = true;
		const LyudFunfair::FCycle Odd[] = { { 0.0, 0.0, 0.0 }, { 100.0, 0.0, 0.0 }, { 0.0, 50.0, 7.0 }, { 10.0, 5.0, -1e6 } };
		const double Ramps[] = { 0.0, 1e-9, 5.0, 1e3 };
		const double Times[] = { -1e9, -1.0, 0.0, 0.5, 9.999, 1e7, 3.15e13 };
		for (const LyudFunfair::FCycle& Cy : Odd)
		{
			for (const double Ramp : Ramps)
			{
				LyudFunfair::FTurning T;
				T.Cycle = Cy;
				T.Turns = 3.0;
				T.Ramp = Ramp;
				for (const double Sec : Times)
				{
					bFinite &= std::isfinite(LyudFunfair::AngleDeg(T, Sec)) && std::isfinite(LyudFunfair::SpeedDeg(T, Sec)) && std::isfinite(LyudFunfair::Phase(Cy, Sec))
						&& std::isfinite(LyudFunfair::GateWait(Cy, Sec)) && std::isfinite(LyudFunfair::BoatSwingDeg(LyudFunfair::Phase(Cy, Sec), Cy.Run, 3.0, 30.0, 1, Ramp));
				}
			}
		}
		bFinite &= std::isfinite(LyudFunfair::FlyOutRad(1e4, 3.0, 3.3)) && LyudFunfair::FlyOutRad(1e4, 3.0, 3.3) < LyudFunfair::Pi / 2.0;
		CHECK(bFinite, "odd cycles (no run, no stand, no ramp, a ramp longer than the run, a clock before the game or a million years on): numbers, not NaN");
	}
}

static void CalendarChecks()
{
	using namespace LyudStreet;
	std::printf("the fair's calendar (StreetLifeModel.h, 20 October 2026 to 31 December 2028, every five minutes):\n");
	static const int MonthDays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	auto DaysIn = [](int Y, int M) { return M == 2 && ((Y % 4 == 0 && Y % 100 != 0) || Y % 400 == 0) ? 29 : MonthDays[M - 1]; };
	auto Fine = [](float H) { FSky S; S.TempC = 10.f + 5.f * std::cos((H - 15.f) * 3.14159f / 12.f); S.Rain = 0.f; S.Cloud = 0.3f; return S; };
	int Y = 2026, M = 10, D = 20;
	int Weekends = 0, OutStarts = 0, OutEnds = 0, Wrong = 0, OpenSlots = 0, EveSlots = 0, Weekday = WeekdayOf(Y, M, D);
	bool bWasOut = false, bNewYear = false;
	std::string FirstWrong;
	while (Y < 2029)
	{
		const int Wd = WeekdayOf(Y, M, D);
		Wrong += Wd != Weekday ? 1 : 0;      // the calendar's weekday runs on unbroken (over month and year ends)
		const FDayPlan Plan = PlanDay(Y, M, D, Wd, Fine);
		// a sunset by the season: 16:00 in December, 21:30 in June
		const float Sunset = 18.75f + 2.75f * std::cos(((M - 1) * 30.5f + D - 172.f) * 2.f * 3.14159f / 365.f);
		Weekends += Wd == 5 ? 1 : 0;
		for (int Min = 0; Min < 24 * 60; Min += 5)
		{
			FNow N;
			N.Year = Y; N.Month = M; N.Day = D; N.Weekday = Wd; N.Hour = Min / 60.f;
			N.Sky = Fine(N.Hour);
			N.Sunset = Sunset;
			const uint32_t B = Conditions(N, Plan);
			const float H = N.Hour;
			const bool bOut = (B & WfairOut) != 0, bOpen = (B & WfairOpen) != 0, bEve = (B & WfairEve) != 0, bSetup = (B & WfairSetup) != 0;
			const bool bWantOut = (Wd == 4 && H >= 17.f) || Wd == 5 || (Wd == 6 && H < 22.5f);
			const bool bWantOpen = (Wd == 5 && H >= 10.f && H < 22.f) || (Wd == 6 && H >= 10.f && H < 21.f);
			const bool bWantSetup = Wd == 4 && H >= 17.f && H < 20.f;
			const bool bWantEve = bWantOpen && H >= Sunset - 0.75f;
			if (bOut != bWantOut || bOpen != bWantOpen || bSetup != bWantSetup || bEve != bWantEve || (bOpen && !bOut) || (bSetup && !bOut))
			{
				if (FirstWrong.empty())
				{
					char S[128];
					std::snprintf(S, sizeof S, "%04d-%02d-%02d %02d:%02d out %d open %d setup %d eve %d", Y, M, D, Min / 60, Min % 60, bOut, bOpen, bSetup, bEve);
					FirstWrong = S;
				}
				Wrong++;
			}
			OutStarts += bOut && !bWasOut ? 1 : 0;
			OutEnds += !bOut && bWasOut ? 1 : 0;
			bWasOut = bOut;
			OpenSlots += bOpen ? 1 : 0;
			EveSlots += bEve ? 1 : 0;
			if (Y == 2028 && M == 1 && D == 1 && H == 12.f)
			{
				bNewYear = bOpen;      // Saturday 1 January 2028: the fair put up on New Year's Eve is open
			}
		}
		Weekday = (Wd + 1) % 7;
		if (++D > DaysIn(Y, M))
		{
			D = 1;
			if (++M > 12)
			{
				M = 1;
				Y++;
			}
		}
	}
	CHECK(Wrong == 0, "the conditions are the fair's hours at every five minutes of %d weekends (%d wrong%s%s)", Weekends, Wrong, FirstWrong.empty() ? "" : ", first ", FirstWrong.c_str());
	CHECK(OutStarts == Weekends && OutEnds == Weekends, "the fair comes once and goes once a weekend, never gaps at midnight (%d comings, %d goings, %d weekends)", OutStarts, OutEnds, Weekends);
	CHECK(OpenSlots == Weekends * 23 * 12, "open 23 hours a weekend (%.1f hours on average)", OpenSlots / 12.0 / std::max(1, Weekends));
	CHECK(EveSlots > 0 && EveSlots < OpenSlots, "the evening under the bulbs is a part of the open hours (%.1f hours a weekend)", EveSlots / 12.0 / std::max(1, Weekends));
	CHECK(bNewYear, "over the New Year: put up on Friday 31 December 2027, open on Saturday 1 January 2028");
	// the weather: a hard frost, a day of pouring rain, a shower
	{
		const int Sat = 18;     // Saturday 18 September 2027
		auto At = [&](const std::function<FSky(float)>& Sky, float H)
		{
			const FDayPlan P = PlanDay(2027, 9, Sat, WeekdayOf(2027, 9, Sat), Sky);
			FNow N;
			N.Year = 2027; N.Month = 9; N.Day = Sat; N.Weekday = WeekdayOf(2027, 9, Sat); N.Hour = H; N.Sky = Sky(H);
			return Conditions(N, P);
		};
		auto Frost = [](float) { FSky S; S.TempC = -12.f; S.Snow = 1.f; return S; };
		auto Pour = [](float) { FSky S; S.TempC = 9.f; S.Rain = 3.f; return S; };
		auto Shower = [](float H) { FSky S; S.TempC = 15.f; S.Rain = H >= 14.f && H < 15.f ? 1.5f : 0.f; return S; };
		const uint32_t F = At(Frost, 13.f), P = At(Pour, 13.f), S1 = At(Shower, 14.5f), S2 = At(Shower, 15.5f);
		CHECK(WeekdayOf(2027, 9, Sat) == 5 && (F & WfairOut) && !(F & WfairOpen), "a hard frost: the fair stands shut");
		CHECK((P & WfairOut) && !(P & WfairOpen) && !(P & WfairEve), "a day of pouring rain: it stands shut, no bulbs");
		CHECK((S1 & WfairOut) && !(S1 & WfairOpen) && (S2 & WfairOpen), "a shower: shut while it lasts, open again after it");
	}
}
