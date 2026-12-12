// The fair's rides as plain C++ (docs/weekend_fair.md): no engine (tools/funfairsim tests it).
//
// Every ride goes by the game's clock alone: a cycle of a run and a stand for boarding, counted from the game's first second
// (the people's simulation counts the same seconds: activities.json "cycle", PeopleSim), so the riders the town seats and the
// ride the game turns agree without telling each other anything, a ride comes to rest with every seat on its own spot, and a
// clock set by hand leaves nothing out of step. The carousel, the Ferris wheel and the chain swing turn a whole number of
// times in a run (a trapezoid of speed: a ramp up, a cruise, a ramp down); the swing boats rock under an envelope that is
// nothing at both ends; the hero's own boat is a real pendulum he pumps.
#pragma once

#include <algorithm>
#include <cmath>

namespace LyudFunfair
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double Gravity = 9.81;

	/** A ride's cycle, game seconds: Run turning, Stand at rest for boarding, Offset shifts it (the rides do not all stop at once). */
	struct FCycle
	{
		double Run = 150.0;
		double Stand = 90.0;
		double Offset = 0.0;
	};

	inline double Period(const FCycle& C) { return C.Run + C.Stand; }

	/** Seconds into the cycle at game second T: [0, Run) running, [Run, Run + Stand) standing. */
	inline double Phase(const FCycle& C, double T)
	{
		const double P = Period(C);
		if (!(P > 0.0))
		{
			return 0.0;
		}
		double X = std::fmod(T - C.Offset, P);
		if (X < 0.0)
		{
			X += P;
		}
		return X;
	}

	inline bool Stands(const FCycle& C, double T) { return !(C.Run > 0.0) || Phase(C, T) >= C.Run; }
	/** Seconds until it next stands still (0 while it stands). */
	inline double UntilStand(const FCycle& C, double T) { return Stands(C, T) ? 0.0 : C.Run - Phase(C, T); }
	/** Seconds until its next run begins (0 while it runs). */
	inline double UntilRun(const FCycle& C, double T) { return Stands(C, T) ? Period(C) - Phase(C, T) : 0.0; }
	/** Seconds of standing left (0 while it runs). */
	inline double StandLeft(const FCycle& C, double T) { return UntilRun(C, T); }

	/** The speed's trapezoid: 0..1 of the cruise speed P seconds into a run of Run seconds with ramps of Ramp. */
	inline double Speed01(double P, double Run, double Ramp)
	{
		if (P <= 0.0 || P >= Run)
		{
			return 0.0;
		}
		Ramp = std::max(1e-3, std::min(Ramp, Run * 0.5));
		return std::min(1.0, std::min(P / Ramp, (Run - P) / Ramp));
	}

	/** How much of a run's way is done P seconds into it, 0..1 (the trapezoid's integral over its whole area Run - Ramp). */
	inline double Travel01(double P, double Run, double Ramp)
	{
		if (P <= 0.0)
		{
			return 0.0;
		}
		if (P >= Run)
		{
			return 1.0;
		}
		Ramp = std::max(1e-3, std::min(Ramp, Run * 0.5));
		const double Whole = Run - Ramp;
		double Done;
		if (P < Ramp)
		{
			Done = P * P / (2.0 * Ramp);
		}
		else if (P <= Run - Ramp)
		{
			Done = Ramp * 0.5 + (P - Ramp);
		}
		else
		{
			const double Left = Run - P;
			Done = Whole - Left * Left / (2.0 * Ramp);
		}
		return Done / Whole;
	}

	/** A turning ride: whole Turns in a run, so every seat is back on its own spot at each stop. */
	struct FTurning
	{
		FCycle Cycle;
		double Turns = 10.0;
		double Ramp = 8.0;
	};

	/** Its cruise speed, degrees a second. */
	inline double CruiseDeg(const FTurning& R) { return 360.0 * R.Turns / std::max(1e-3, R.Cycle.Run - std::min(R.Ramp, R.Cycle.Run * 0.5)); }

	/** Its angle at game second T, degrees within the run (0 at rest; 360 * Turns is rest again). */
	inline double AngleDeg(const FTurning& R, double T)
	{
		const double P = Phase(R.Cycle, T);
		return P >= R.Cycle.Run ? 0.0 : 360.0 * R.Turns * Travel01(P, R.Cycle.Run, R.Ramp);
	}

	/** Its speed at T, degrees a second. */
	inline double SpeedDeg(const FTurning& R, double T)
	{
		return CruiseDeg(R) * Speed01(Phase(R.Cycle, T), R.Cycle.Run, R.Ramp);
	}

	// --- the chain swing: seats on chains fly out as it turns ---------------------------------------------------------

	/** The chains' angle from the plumb line (radians) at a turning speed: tan(a) = w^2 (Arm + Chain sin(a)) / g, found by a
	 *  few steps from the small-angle guess. Arm: the hanging point's radius, Chain: its length, metres. */
	inline double FlyOutRad(double SpeedDegPerS, double Arm, double Chain)
	{
		const double W = SpeedDegPerS * Pi / 180.0;
		double A = 0.0;
		for (int I = 0; I < 24; I++)
		{
			A = std::atan(W * W * (Arm + Chain * std::sin(A)) / Gravity);
		}
		return A;
	}

	/** A damped pendulum's answer to a unit step of its rest angle at t = 0 (0 before it; overshoots, rings and settles on
	 *  1). W0: its own angular frequency (sqrt(g / L)), Zeta: its damping ratio (0 < Zeta < 1). */
	inline double PendulumStep(double T, double W0, double Zeta)
	{
		if (T <= 0.0)
		{
			return 0.0;
		}
		const double Wd = W0 * std::sqrt(1.0 - Zeta * Zeta);
		return 1.0 - std::exp(-Zeta * W0 * T) * (std::cos(Wd * T) + Zeta / std::sqrt(1.0 - Zeta * Zeta) * std::sin(Wd * T));
	}

	/** Seconds after a run's end in which what is left of the chairs' trailing swing dies away (it is nothing again before
	 *  anybody needs the seat still). */
	constexpr double ChainSettle = 4.0;
	/** The chains' damping ratio: a swing or two and it has settled. */
	constexpr double ChainZeta = 0.22;

	/** ChainTrailRad's radius, metres: the chair's at half the cruise (a ride's constant; whoever poses many chairs a frame
	 *  works it out once and asks ChainTrailRadAt). */
	inline double ChainTrailRadius(const FTurning& R, double Arm, double Chain)
	{
		return Arm + Chain * std::sin(FlyOutRad(CruiseDeg(R) * 0.5, Arm, Chain));
	}

	/** ChainTrailRad with its radius given (ChainTrailRadius). */
	inline double ChainTrailRadAt(const FTurning& R, double T, double Radius, double Chain, int Chair, double SwayDeg = 1.2)
	{
		const double Run = R.Cycle.Run;
		const double P = Phase(R.Cycle, T);
		if (!(Run > 0.0) || P >= Run + ChainSettle)
		{
			return 0.0;
		}
		const double Ramp = std::max(1e-3, std::min(R.Ramp, Run * 0.5));
		const double W = CruiseDeg(R) * Pi / 180.0;
		// the tangential acceleration at the radius it has half way up the ramp (Radius)
		const double Lean = std::atan(W / Ramp * Radius / Gravity);
		const double W0 = std::sqrt(Gravity / std::max(0.1, Chain));
		double A = Lean * (PendulumStep(P, W0, ChainZeta) - PendulumStep(P - Ramp, W0, ChainZeta)
			- PendulumStep(P - (Run - Ramp), W0, ChainZeta) + PendulumStep(P - Run, W0, ChainZeta));
		if (P < Run)
		{
			const double Own = 2.0 * Pi / W0 * (1.0 + 0.03 * ((Chair * 7) % 5));
			A += SwayDeg * Pi / 180.0 * Speed01(P, Run, Ramp) * std::sin(2.0 * Pi * P / Own + 2.1 * Chair);
		}
		else
		{
			double E = (P - Run) / ChainSettle;
			E = E * E * (3.0 - 2.0 * E);
			A *= 1.0 - E;
		}
		return A;
	}

	/** How far a chain swing's chair Chair hangs back from its flown-out line at game second T, radians: + trails behind the
	 *  turning (as it speeds up), - swings ahead (as it slows down). A chair pulled round by its chain leans back by
	 *  atan(a_t / g) while the crown speeds up (a_t: the tangential acceleration at the chair's radius) and forward while it
	 *  slows down; it gets there as a pendulum would (each of the trapezoid's four corners is a damped pendulum's step), and
	 *  what swing is left at the run's end dies within ChainSettle. At cruise each chair also sways a little (SwayDeg) at
	 *  about its own period, out of step with its neighbours. A pure function of the second (the meshes and the residents
	 *  in the chairs agree). Arm, Chain: metres. */
	inline double ChainTrailRad(const FTurning& R, double T, double Arm, double Chain, int Chair, double SwayDeg = 1.2)
	{
		return ChainTrailRadAt(R, T, ChainTrailRadius(R, Arm, Chain), Chain, Chair, SwayDeg);
	}

	// --- the swing boats ---------------------------------------------------------------------------------------------

	/** A pendulum boat's own period, seconds (small swings), for a hanger of Length metres. */
	inline double BoatPeriod(double Length) { return 2.0 * Pi * std::sqrt(std::max(0.1, Length) / Gravity); }

	/** The swing of a boat the town's riders sit in, degrees, P seconds into a run: a sine at the boat's own period under an
	 *  envelope that grows over Grow seconds, holds, and dies over the last Grow (so the boat hangs still at both ends).
	 *  Boat: which boat (each a little out of step with its neighbour). */
	inline double BoatSwingDeg(double P, double Run, double Length, double MaxDeg, int Boat, double Grow = 22.0)
	{
		if (P <= 0.0 || P >= Run)
		{
			return 0.0;
		}
		Grow = std::max(1.0, std::min(Grow, Run * 0.5));
		double E = std::min(1.0, std::min(P / Grow, (Run - P) / Grow));
		E = E * E * (3.0 - 2.0 * E);
		const double Tp = BoatPeriod(Length) * (1.0 + 0.04 * (Boat % 3));
		return MaxDeg * E * std::sin(2.0 * Pi * P / Tp + 1.7 * Boat);
	}

	/** Which go of its cycle game second T falls in (counted from the offset; negative before it). */
	inline long long GoIndex(const FCycle& C, double T)
	{
		const double P = Period(C);
		return P > 0.0 ? (long long)std::floor((T - C.Offset) / P) : 0;
	}

	/** 0..1 from a go and a boat, the same every time (a small integer hash). */
	inline double GoDice(long long Go, int Boat)
	{
		unsigned long long X = (unsigned long long)Go * 0x9E3779B97F4A7C15ull + (unsigned long long)(Boat + 1) * 0xBF58476D1CE4E5B9ull;
		X ^= X >> 31;
		X *= 0x94D049BB133111EBull;
		X ^= X >> 29;
		return double(X >> 11) * (1.0 / 9007199254740992.0);
	}

	/** The share of MaxDeg a boat swings to in the go that game second T falls in: every go its riders pump a little
	 *  differently (0.62..1, drawn from the go's number and the boat, so every machine and every load agrees). */
	inline double BoatGoShare(const FCycle& C, double T, int Boat) { return 0.62 + 0.38 * GoDice(GoIndex(C, T), Boat); }

	/** BoatSwingDeg for the go game second T falls in, its height that go's (BoatGoShare). */
	inline double BoatGoSwingDeg(const FCycle& C, double T, double Length, double MaxDeg, int Boat)
	{
		return BoatSwingDeg(Phase(C, T), C.Run, Length, MaxDeg * BoatGoShare(C, T, Boat), Boat);
	}

	/** The hero's boat: a pendulum he pumps (W leans forward, S back). */
	struct FBoat
	{
		double AngleRad = 0.0;      // from the plumb line, + forward
		double SpeedRad = 0.0;      // rad/s
		double PeakRad = 0.0;       // the highest it has swung this go
		bool bBell = false;         // it reached the bell this go
		int Swings = 0;             // times through the bottom
	};

	/** The bell hangs where the boat's prow comes at this angle. */
	constexpr double BellDeg = 58.0;
	/** Where the frame stops it (the cross-bar). */
	constexpr double StopDeg = 72.0;
	/** A pump's push, rad/s^2, and the air's and the pivot's drag, 1/s. */
	constexpr double PumpPush = 0.18;
	constexpr double BoatDrag = 0.06;

	/** A step of the hero's boat: Input -1..1 (S..W), Brake 0..1 (the keeper's board under the keel at the go's end).
	 *  A push in the direction it is moving adds to the swing, against it takes away, as on any swing. Small steps keep it true:
	 *  the caller's Dt is cut into steps of 1/120 s at most. */
	inline void StepBoat(FBoat& B, double Dt, double Input, double Length, double Brake = 0.0)
	{
		Dt = std::max(0.0, std::min(Dt, 0.25));
		int N = (int)std::ceil(Dt * 120.0);
		N = std::max(1, N);
		const double H = Dt / N;
		const double Stop = StopDeg * Pi / 180.0;
		Input = std::max(-1.0, std::min(1.0, Input));
		for (int I = 0; I < N; I++)
		{
			const double Was = B.AngleRad;
			double Acc = -(Gravity / std::max(0.1, Length)) * std::sin(B.AngleRad) - BoatDrag * B.SpeedRad + PumpPush * Input;
			Acc -= Brake * (2.5 * B.SpeedRad + 1.5 * B.AngleRad);
			B.SpeedRad += Acc * H;
			B.AngleRad += B.SpeedRad * H;
			if (B.AngleRad > Stop)
			{
				B.AngleRad = Stop;
				B.SpeedRad = std::min(0.0, B.SpeedRad) * 0.3;
			}
			else if (B.AngleRad < -Stop)
			{
				B.AngleRad = -Stop;
				B.SpeedRad = std::max(0.0, B.SpeedRad) * 0.3;
			}
			if ((Was < 0.0) != (B.AngleRad < 0.0))
			{
				B.Swings++;
			}
			B.PeakRad = std::max(B.PeakRad, std::fabs(B.AngleRad));
			if (std::fabs(B.AngleRad) >= BellDeg * Pi / 180.0)
			{
				B.bBell = true;
			}
		}
	}

	// --- the hero's go on a ride -----------------------------------------------------------------------------------------

	/** What the gate says when the hero asks for a go at game second T. */
	enum class EGate { Board, Wait, Closed };

	/** A go is boarded only while the ride stands with at least MinLeft seconds of the stand left (time to sit down). */
	inline EGate GateNow(const FCycle& C, double T, bool bOpen, double MinLeft = 4.0)
	{
		if (!bOpen)
		{
			return EGate::Closed;
		}
		return Stands(C, T) && StandLeft(C, T) >= MinLeft ? EGate::Board : EGate::Wait;
	}

	/** Seconds the hero waits at the gate for the next boarding (0 when he can board now). */
	inline double GateWait(const FCycle& C, double T, double MinLeft = 4.0)
	{
		if (Stands(C, T))
		{
			return StandLeft(C, T) >= MinLeft ? 0.0 : StandLeft(C, T) + C.Run;
		}
		return UntilStand(C, T);
	}
}
