// The fair's rides (Private/City/FunfairModel.h, docs/weekend_fair.md) outside the engine.
#include "FunfairModel.h"
#include "../People/StreetLifeModel.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace LyudFunfair;

static int Failures = 0;
#define CHECK(Cond, ...) do { if (!(Cond)) { Failures++; std::printf("FAIL: "); } else std::printf("  ok: "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static int ModelChecks()
{
	std::printf("the fair's rides (FunfairModel.h):\n");
	// the cycle
	FCycle C;
	C.Run = 150.0; C.Stand = 90.0; C.Offset = 30.0;
	CHECK(Period(C) == 240.0 && !Stands(C, 30.0) && !Stands(C, 179.9) && Stands(C, 180.0) && Stands(C, 269.9) && !Stands(C, 270.0),
		"a cycle: 150 s running, 90 s standing, from its offset");
	CHECK(Stands(C, 0.0) && std::fabs(Phase(C, 0.0) - 210.0) < 1e-9 && std::fabs(Phase(C, -1000.0) - Phase(C, -1000.0 + 240.0 * 7)) < 1e-9,
		"before its offset and before the game began it keeps the same step");
	CHECK(std::fabs(UntilStand(C, 100.0) - 80.0) < 1e-9 && UntilStand(C, 200.0) == 0.0 && std::fabs(UntilRun(C, 200.0) - 70.0) < 1e-9 && UntilRun(C, 100.0) == 0.0,
		"seconds to the next stop and to the next run");
	FCycle None;
	None.Run = 0.0;
	CHECK(Stands(None, 12.0), "a ride with no run always stands");
	// the trapezoid
	CHECK(Travel01(0.0, 150.0, 8.0) == 0.0 && Travel01(150.0, 150.0, 8.0) == 1.0 && std::fabs(Travel01(75.0, 150.0, 8.0) - 0.5) < 1e-9,
		"the way done: nothing at the start, half at the middle, all at the end");
	{
		bool bMono = true, bSpeed = true;
		double Last = 0.0;
		for (double P = 0.0; P <= 150.0; P += 0.05)
		{
			const double X = Travel01(P, 150.0, 8.0);
			bMono &= X >= Last - 1e-12;
			// the speed is the way's slope
			const double Slope = (Travel01(P + 1e-4, 150.0, 8.0) - Travel01(P - 1e-4, 150.0, 8.0)) / 2e-4 * (150.0 - 8.0);
			if (P > 0.01 && P < 149.99) bSpeed &= std::fabs(Slope - Speed01(P, 150.0, 8.0)) < 2e-3;
			Last = X;
		}
		CHECK(bMono && bSpeed, "it never runs back, and its speed is the slope of its way");
	}
	// the turning rides
	FTurning Carousel;
	Carousel.Cycle = FCycle{ 150.0, 90.0, 0.0 };
	Carousel.Turns = 10.0; Carousel.Ramp = 8.0;
	CHECK(AngleDeg(Carousel, 0.0) == 0.0 && AngleDeg(Carousel, 150.0) == 0.0 && AngleDeg(Carousel, 200.0) == 0.0
		&& std::fabs(AngleDeg(Carousel, 149.9999) - 3600.0) < 1e-3, "the carousel: ten whole turns in a run, at rest on its own spots");
	CHECK(std::fabs(CruiseDeg(Carousel) - 3600.0 / 142.0) < 1e-9 && std::fabs(SpeedDeg(Carousel, 75.0) - CruiseDeg(Carousel)) < 1e-9
		&& SpeedDeg(Carousel, 151.0) == 0.0 && SpeedDeg(Carousel, 4.0) < CruiseDeg(Carousel) * 0.51,
		"a turn in %.1f s at full speed, half speed half way up the ramp", 360.0 / CruiseDeg(Carousel));
	FTurning Wheel;
	Wheel.Cycle = FCycle{ 150.0, 90.0, 120.0 };
	Wheel.Turns = 1.0; Wheel.Ramp = 10.0;
	CHECK(std::fabs(AngleDeg(Wheel, 120.0 + 75.0) - 180.0) < 1e-6 && AngleDeg(Wheel, 120.0 + 150.0) == 0.0 && Stands(Wheel.Cycle, 100.0),
		"the wheel: one turn a run, the top at half time, the same gondola back at the platform");
	// (a clock set by hand: the angle is a function of the second alone)
	CHECK(AngleDeg(Carousel, 1e7 + 33.0) == AngleDeg(Carousel, std::fmod(1e7 + 33.0, 240.0)), "a clock jumped a hundred days on: the same step");
	// the chain swing
	FTurning Chain;
	Chain.Cycle = FCycle{ 110.0, 70.0, 30.0 };
	Chain.Turns = 16.0; Chain.Ramp = 15.0;
	const double Fly = FlyOutRad(CruiseDeg(Chain), 3.0, 3.2);
	const double Radius = 3.0 + 3.2 * std::sin(Fly);
	CHECK(FlyOutRad(0.0, 3.0, 3.2) == 0.0 && Fly > 18.0 * Pi / 180.0 && Fly < 32.0 * Pi / 180.0 && Radius < 4.9,
		"the chains hang plumb at rest and fly out %.1f degrees at full speed (riders at %.2f m)", Fly * 180.0 / Pi, Radius);
	{
		// the balance holds: tan(a) = w^2 r / g
		const double W = CruiseDeg(Chain) * Pi / 180.0;
		CHECK(std::fabs(std::tan(Fly) - W * W * Radius / Gravity) < 1e-6, "the fly-out balances the turning and the weight");
		bool bGrows = true;
		double Last = 0.0;
		for (double S = 0.0; S <= 90.0; S += 1.0)
		{
			const double A = FlyOutRad(S, 3.0, 3.2);
			bGrows &= A >= Last;
			Last = A;
		}
		CHECK(bGrows && Last < 60.0 * Pi / 180.0, "faster is further out, and never flat");
	}
	// the chain swing's chairs trail back as it speeds up, swing ahead as it slows, sway a little at cruise
	{
		const double Off = Chain.Cycle.Offset, Run = Chain.Cycle.Run, Ramp = Chain.Ramp;
		const double W = CruiseDeg(Chain) * Pi / 180.0;
		const double R2 = 3.0 + 3.3 * std::sin(FlyOutRad(CruiseDeg(Chain) * 0.5, 3.0, 3.3));
		const double Lean = std::atan(W / Ramp * R2 / Gravity);
		CHECK(PendulumStep(0.0, 1.7, ChainZeta) == 0.0 && std::fabs(PendulumStep(60.0, 1.7, ChainZeta) - 1.0) < 1e-6
			&& PendulumStep(2.0, 1.7, ChainZeta) > 1.0, "a pendulum's step: nothing at first, overshoots, settles on the new rest");
		// late in the ramp up, the swing rung out: back by atan(a_t / g); late in the ramp down: ahead by as much
		const double Up = ChainTrailRad(Chain, Off + Ramp - 0.5, 3.0, 3.3, 0, 0.0);
		const double Down = ChainTrailRad(Chain, Off + Run - 0.5, 3.0, 3.3, 0, 0.0);
		CHECK(Lean > 0.5 * Pi / 180.0 && Lean < 6.0 * Pi / 180.0 && std::fabs(Up - Lean) < 0.25 * Lean && std::fabs(Down + Lean) < 0.25 * Lean,
			"speeding up the chairs hang %.2f degrees back (atan(a_t / g) = %.2f), slowing down %.2f ahead",
			Up * 180.0 / Pi, Lean * 180.0 / Pi, -Down * 180.0 / Pi);
		// smooth: no jump anywhere in a whole cycle, at rest when it starts and by the time anybody boards
		bool bSmooth = true, bBounded = true;
		double Last = ChainTrailRad(Chain, Off, 3.0, 3.3, 5), Cruise = 0.0;
		for (double P = 0.01; P < Run + Chain.Cycle.Stand; P += 0.01)
		{
			const double A = ChainTrailRad(Chain, Off + P, 3.0, 3.3, 5);
			bSmooth &= std::fabs(A - Last) < 0.2 * Pi / 180.0;
			bBounded &= std::fabs(A) < Lean * 2.0 + 1.3 * Pi / 180.0;
			if (P > Ramp + 10.0 && P < Run - Ramp) Cruise = std::max(Cruise, std::fabs(A));
			Last = A;
		}
		CHECK(bSmooth && bBounded && ChainTrailRad(Chain, Off, 3.0, 3.3, 5) == 0.0 && ChainTrailRad(Chain, Off + Run + ChainSettle, 3.0, 3.3, 5) == 0.0
			&& ChainTrailRad(Chain, Off + Run + 60.0, 3.0, 3.3, 5) == 0.0,
			"no jump in a whole go (a hundredth of a second at a time), nothing at the start, still %.0f s into the stand", ChainSettle);
		CHECK(Cruise > 0.6 * Pi / 180.0 && Cruise < 1.3 * Pi / 180.0
			&& ChainTrailRad(Chain, Off + 50.0, 3.0, 3.3, 1) != ChainTrailRad(Chain, Off + 50.0, 3.0, 3.3, 2),
			"at cruise each chair sways up to %.1f degrees, out of step with its neighbour", Cruise * 180.0 / Pi);
		CHECK(std::fabs(ChainTrailRad(Chain, Off + 33.3 + 180.0 * 1000.0, 3.0, 3.3, 4) - ChainTrailRad(Chain, Off + 33.3, 3.0, 3.3, 4)) < 1e-6,
			"a function of the second alone: a thousand goes on, the same lean");
	}
	// the boats the town rides
	{
		const double L = 3.0;
		bool bRest = BoatSwingDeg(0.0, 100.0, L, 34.0, 1) == 0.0 && BoatSwingDeg(100.0, 100.0, L, 34.0, 1) == 0.0;
		double Peak = 0.0, EndPeak = 0.0;
		for (double P = 0.0; P < 100.0; P += 0.02)
		{
			const double A = std::fabs(BoatSwingDeg(P, 100.0, L, 34.0, 1));
			Peak = std::max(Peak, A);
			if (P > 99.0) EndPeak = std::max(EndPeak, A);
		}
		CHECK(bRest && Peak > 33.0 && Peak <= 34.0 + 1e-9 && EndPeak < 0.5, "a boat swings to %.1f degrees and hangs still at both ends", Peak);
		CHECK(std::fabs(BoatPeriod(L) - 3.474) < 0.01 && BoatSwingDeg(50.0, 100.0, L, 34.0, 0) != BoatSwingDeg(50.0, 100.0, L, 34.0, 1),
			"its own period %.2f s; the boats are out of step with each other", BoatPeriod(L));
	}
	// every go of the town's boats swings a little differently, the same on every machine
	{
		const FCycle Bc{ 100.0, 50.0, 60.0 };
		double Lo = 1.0, Hi = 0.0;
		bool bSameGo = true, bDiffers = false;
		for (int Go = -3; Go < 200; Go++)
		{
			const double T0 = Bc.Offset + Go * Period(Bc);
			const double Sh = BoatGoShare(Bc, T0 + 1.0, 1);
			Lo = std::min(Lo, Sh);
			Hi = std::max(Hi, Sh);
			bSameGo &= GoIndex(Bc, T0 + 1.0) == Go && GoIndex(Bc, T0 + 149.0) == Go && BoatGoShare(Bc, T0 + 99.0, 1) == Sh;
			bDiffers |= std::fabs(BoatGoShare(Bc, T0 + 1.0 + Period(Bc), 1) - Sh) > 0.05;
		}
		CHECK(bSameGo && bDiffers && Lo >= 0.62 && Hi <= 1.0 && Hi - Lo > 0.3,
			"a boat's swing differs from go to go (%.0f%% to %.0f%% of its height), the same all through one go", Lo * 100.0, Hi * 100.0);
		double Peak = 0.0;
		for (double P = 0.0; P < 100.0; P += 0.02) Peak = std::max(Peak, std::fabs(BoatGoSwingDeg(Bc, Bc.Offset + 7 * 150.0 + P, 3.15, 34.0, 2)));
		CHECK(std::fabs(Peak - 34.0 * BoatGoShare(Bc, Bc.Offset + 7 * 150.0, 2)) < 0.3 && BoatGoSwingDeg(Bc, Bc.Offset + 7 * 150.0 + 120.0, 3.15, 34.0, 2) == 0.0,
			"its go swings to %.1f degrees and stands still between goes", Peak);
	}
	// the hero's boat
	{
		const double L = 3.0, Dt = 1.0 / 60.0;
		// pumping with the swing: push the way it goes
		FBoat Good;
		Good.SpeedRad = 0.15;      // the keeper's first shove
		double BellAt = -1.0;
		for (double T = 0.0; T < 90.0; T += Dt)
		{
			StepBoat(Good, Dt, Good.SpeedRad >= 0.0 ? 1.0 : -1.0, L);
			if (Good.bBell && BellAt < 0.0) BellAt = T;
		}
		CHECK(Good.bBell && BellAt > 8.0 && BellAt < 60.0, "pumped in time the boat rings the bell after %.0f s", BellAt);
		// no pumping: the first shove dies away
		FBoat Idle;
		Idle.SpeedRad = 0.15;
		for (double T = 0.0; T < 90.0; T += Dt) StepBoat(Idle, Dt, 0.0, L);
		CHECK(!Idle.bBell && Idle.PeakRad < 8.0 * Pi / 180.0 && std::fabs(Idle.AngleRad) < 1.0 * Pi / 180.0, "left alone it dies away");
		// a key held down: it only hangs a little to one side
		FBoat Held;
		for (double T = 0.0; T < 90.0; T += Dt) StepBoat(Held, Dt, 1.0, L);
		CHECK(!Held.bBell && Held.PeakRad < 12.0 * Pi / 180.0, "a key held down never gets it there (%.0f degrees)", Held.PeakRad * 180.0 / Pi);
		// pumping against the swing brakes it
		FBoat Wrong = Good;
		Wrong.bBell = false;
		for (double T = 0.0; T < 20.0; T += Dt) StepBoat(Wrong, Dt, Wrong.SpeedRad >= 0.0 ? -1.0 : 1.0, L);
		CHECK(std::fabs(Wrong.AngleRad) < 6.0 * Pi / 180.0 && std::fabs(Wrong.SpeedRad) < 0.3, "pumped against the swing it stops");
		// never over the cross-bar, whatever the frame rate
		FBoat Wild;
		Wild.SpeedRad = 6.0;
		bool bIn = true;
		for (double T = 0.0; T < 30.0; T += 0.2)
		{
			StepBoat(Wild, 0.2, Wild.SpeedRad >= 0.0 ? 1.0 : -1.0, L);
			bIn &= std::fabs(Wild.AngleRad) <= StopDeg * Pi / 180.0 + 1e-9;
		}
		CHECK(bIn, "the cross-bar stops it at %.0f degrees even at five frames a second", StopDeg);
		// the keeper's brake at the go's end
		FBoat Braked = Good;
		for (double T = 0.0; T < 8.0; T += Dt) StepBoat(Braked, Dt, 0.0, L, 1.0);
		CHECK(std::fabs(Braked.AngleRad) < 1.5 * Pi / 180.0 && std::fabs(Braked.SpeedRad) < 0.05, "the keeper's board brings it to rest in eight seconds");
		// the same go at 30 and 120 frames a second
		FBoat A, B;
		A.SpeedRad = B.SpeedRad = 0.15;
		for (int I = 0; I < 30 * 20; I++) StepBoat(A, 1.0 / 30.0, A.SpeedRad >= 0.0 ? 1.0 : -1.0, L);
		for (int I = 0; I < 120 * 20; I++) StepBoat(B, 1.0 / 120.0, B.SpeedRad >= 0.0 ? 1.0 : -1.0, L);
		CHECK(std::fabs(A.PeakRad - B.PeakRad) < 3.0 * Pi / 180.0, "the frame rate hardly matters (%.1f against %.1f degrees after 20 s)",
			A.PeakRad * 180.0 / Pi, B.PeakRad * 180.0 / Pi);
	}
	// the gate
	{
		FCycle G{ 110.0, 70.0, 0.0 };
		CHECK(GateNow(G, 50.0, true) == EGate::Wait && GateNow(G, 120.0, true) == EGate::Board && GateNow(G, 178.0, true) == EGate::Wait
			&& GateNow(G, 120.0, false) == EGate::Closed, "the gate: wait while it turns, board while it stands, not in its last seconds, shut when closed");
		CHECK(std::fabs(GateWait(G, 50.0) - 60.0) < 1e-9 && GateWait(G, 120.0) == 0.0 && std::fabs(GateWait(G, 178.0) - 112.0) < 1e-9,
			"how long the wait is");
	}
	return Failures;
}

#include "clockchecks.h"

int main(int Argc, char** Argv)
{
	const std::string Mode = Argc > 1 ? Argv[1] : "model";
	if (Mode == "model")
	{
		ModelChecks();
	}
	else if (Mode == "clock")
	{
		ClockChecks();
	}
	else if (Mode == "calendar")
	{
		CalendarChecks();
	}
	else
	{
		std::printf("unknown mode %s (model, clock, calendar)\n", Mode.c_str());
		return 2;
	}
	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}
