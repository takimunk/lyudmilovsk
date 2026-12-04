// The player bird's flight, in plain C++ (no Unreal types) so it is built and tested outside the
// engine too (unreal/scripts/test_bird_flight.sh). docs/bird_flight.md has the idea; in short: a point
// mass with an airspeed vector that chases the gaze, a glide polar for drag, lift limited by speed,
// wings that change their span by themselves (folded in for a dive, flexed back in a fast glide, spread
// wide to pull up and to soar), and wingbeats as bursts of thrust and lift. Metres, seconds, radians. Axes as Unreal's: X forward at
// yaw 0, Y right (positive yaw turns right), Z up.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BirdFlight
{
	struct V3
	{
		double X = 0, Y = 0, Z = 0;
		V3() = default;
		V3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
		V3 operator+(const V3& B) const { return { X + B.X, Y + B.Y, Z + B.Z }; }
		V3 operator-(const V3& B) const { return { X - B.X, Y - B.Y, Z - B.Z }; }
		V3 operator*(double S) const { return { X * S, Y * S, Z * S }; }
		V3& operator+=(const V3& B) { X += B.X; Y += B.Y; Z += B.Z; return *this; }
		double Dot(const V3& B) const { return X * B.X + Y * B.Y + Z * B.Z; }
		double Size() const { return std::sqrt(X * X + Y * Y + Z * Z); }
		double Size2D() const { return std::sqrt(X * X + Y * Y); }
	};

	/** The species table's flight styles (Content/BirdsData/species.json, FlightStyle). */
	enum class EStyle : uint8_t { Flapping, Bounding, Undulating, Clapping, Soaring, Flicker };

	struct FParams
	{
		EStyle Style = EStyle::Undulating;
		double Mass = 0.075;          // kg
		double Span = 0.38;           // m
		double BeatHz = 12.0;         // the species' wingbeat rate
		double Cruise = 15.0;         // m/s, steady flapping flight
		double BestGlide = 12.0;      // m/s, the speed of the flattest glide
		double Stall = 6.0;           // m/s; below it the wings can't hold the bird up
		double MaxSpeed = 30.0;       // m/s, a steep dive with the wings in
		double GlideRatio = 8.0;      // metres forward per metre down at BestGlide
		double TurnRate = 2.0;        // rad/s, the fastest the course follows the gaze
		double MaxLoad = 3.5;         // g, the hardest pull the wings can make
		/** One click (a burst of BeatsPerClick real wingbeats): speed added along the path and
		 *  lift added upward at standstill, m/s. */
		double ClickThrust = 1.0;
		double ClickLift = 1.0;
		int BeatsPerClick = 2;
		/** How long one click's burst takes, s (BeatsPerClick / BeatHz). */
		double ClickTime() const { return BeatsPerClick / BeatHz; }
		/** A one-wing click turns the course by this much, rad (rowing with one oar). */
		double OarKick = 0.35;
		/** Seconds for the body to catch up with the gaze (the head-to-body lag). */
		double Follow = 0.25;
		bool Hops = true;             // on the ground: hops (sparrow) or walks (pigeon)
		/** Seconds of steady flapping from rested to spent (BirdBio); gliding and soaring rest the wings. */
		double Stamina = 150.0;
		/** The fastest level flight at full power (BirdBio), m/s: clicking as fast as the wings go. */
		double Sprint = 20.0;
		/** The steepest climb at full power (BirdBio), m/s up. */
		double Climb = 2.5;
		/** Share of full power the species' easy travelling rhythm (Space) puts into each beat: it holds Cruise. */
		double CruisePower = 1.0;
		/** The rhythm's glides between bursts, x the flight style's (shorter for a bird that must work to cruise). */
		double GapScale = 1.0;
		/** Climb rate (m/s) past which the beats only hold the bird up; fitted so the steady climb is Climb. */
		double ClimbCap = 2.5;
		/** 0..1 how far the species folds its wings by itself when the gaze goes down (BirdBio): a peregrine
		 *  closes to a teardrop and falls like a stone, a swan keeps its wings out and only sinks faster. */
		double DiveTuck = 0.75;
		/** m/s: the fastest the air lets the wings stay fully spread; past it they are pressed back (and a bird
		 *  that holds them out anyway is braked hard). MaxSpeed is the same limit for the wings folded in. */
		double SpreadLimit = 20.0;
		/** How fast the body rolls into a turn, 1/s (a swallow snaps over, a swan leans in slowly). */
		double BankRate = 8.0;
		double Gravity = 9.81;
		/** The fastest the bird can go with its wings this far spread (0.1 folded in .. 1 spread), m/s. */
		double SpeedLimit(double Spread) const
		{
			const double T = std::min(1.0, std::max(0.0, (Spread - 0.1) / 0.9));
			return MaxSpeed + (SpreadLimit - MaxSpeed) * T;
		}
	};

	/** Flight parameters from the species table's numbers. */
	FParams MakeParams(EStyle Style, double MassG, double SpanCm, double BeatHz, double CruiseMs);
	/** The same, then the species' biology (BirdBio: stamina, dive speed, agility, cruise) on top. */
	FParams MakeSpeciesParams(const char* Id, EStyle Style, double MassG, double SpanCm, double BeatHz, double CruiseMs);

	struct FInput
	{
		double AimYaw = 0, AimPitch = 0;    // the gaze, world, rad
		bool ClickL = false, ClickR = false; // a wing's click started this step (both = a full beat)
		double TuckL = 0, TuckR = 0;         // 0..1, wing pulled in
		double Flare = 0;                    // 0..1, tail fanned, wings forward, feet down
		double Roll = 0;                     // -1..1 tail trim (A / D)
		/** 0..1 how hard a click started this step beats: 1 the player's own clicks (full power),
		 *  P.CruisePower the species' rhythm on Space. */
		double Power = 1;
		/** 0..1 how much the bird trims its own wings (FParams::DiveTuck, the flex at speed, the spread to pull
		 *  up): 1 in free flight, 0 where something else flies it in (the landing magnet, a take-off). */
		double Reflex = 1;
	};

	/** The air at the bird: wind (horizontal, m/s) and rising air (m/s up). */
	struct FAir
	{
		V3 Wind;
		double Updraft = 0;
		/** Gustiness of the air here, m/s rms: random gusts on top of Wind and Updraft that toss the bird. */
		double Turbulence = 0;
	};

	struct FState
	{
		V3 Pos;                    // m
		V3 Vel;                    // airspeed vector, m/s
		V3 Ground;                 // velocity over the ground (Vel + wind + updraft), m/s, after Step
		double Bank = 0;           // rad, + right wing down
		double Load = 1;           // g the wings pull
		double SpreadL = 1, SpreadR = 1;     // 0 in .. 1 spread, smoothed
		/** Time left of the current click's burst per wing, s; 0 = not beating. */
		double BurstL = 0, BurstR = 0;
		/** A click that came during the second half of a burst waits for it. */
		bool QueuedL = false, QueuedR = false;
		/** Wing stroke phase 0..1 per wing (0..0.5 down, 0.5..1 up); for the animation. */
		double PhaseL = 0, PhaseR = 0;
		double YawKick = 0;        // rad of oar turn still to apply
		/** 1 rested .. 0 spent: a spent bird's beats barely lift it, it must glide down and rest. */
		double Energy = 1;
		/** The power of each wing's current burst (FInput::Power when it started). */
		double PowerL = 1, PowerR = 1;
		/** The air last step (wind + turbulence, updraft as Z): a gust changes the airspeed, not the ground speed,
		 *  so the bird is carried by it only as fast as its own drag lets the air take it. bAir: AirWas is set. */
		V3 AirWas;
		bool bAir = false;
		/** The random part of the air (FAir::Turbulence), m/s, and its generator. */
		V3 Turb;
		uint32_t Rng = 0x9e3779b9u;
		/** 1 .. 0: the take-off's burst of power, charged while (nearly) standing, spent over its first beats. */
		double Burst = 0;
		/** The beats' power over the last second, W/kg (what the flight muscles' limit is held against). */
		double PowerUse = 0;
		/** 0.1 in .. 1 spread: how far the bird itself holds its wings out between beats (the gaze down folds
		 *  them, speed presses them back, a pull-up and slow flight spread them), smoothed. */
		double Trim = 1;
		/** How fast each wing's current burst beats, x the species' wingbeat rate (a take-off and a full-power
		 *  click beat faster than the easy rhythm). */
		double RateL = 1, RateR = 1;
		/** 0 gliding .. 1 the deepest stroke: how far the wings swing (the easy rhythm's strokes are shallower
		 *  than a sprint's or a take-off's), smoothed; for the animation. */
		double Amp = 0;
	};

	void Step(const FParams& P, const FInput& In, const FAir& Air, FState& S, double Dt);

	/** Steady level speed clicking both wings as fast as they go at this power, m/s (the sprint at 1). */
	double TopSpeed(const FParams& P, double Power = 1.0);
	/** Steady climb rate at full power, the best of a few climb angles, m/s up. */
	double ClimbRate(const FParams& P);

	/** How fast a burst started at this power beats, x the species' wingbeat rate: 1 at the easy rhythm's power,
	 *  faster flat out, and faster still on the take-off's first beats (Launch 0..1). */
	double BeatRate(const FParams& P, double Power, double Launch = 0.0);
	/** Seconds between clicks when clicking as fast as the wings go at full power. */
	inline double FastClick(const FParams& P) { return P.ClickTime() / BeatRate(P, 1.0); }
	/** 0..1 how much the gaze this far below the horizon (rad) asks for a dive. */
	double DiveIntent(double AimPitch);
	/** The species' rhythm (Space) rests: in a dive (the gaze well down, faster than the cruise) and when already
	 *  going faster than beating wings could push it, a bird does not flap. */
	bool Coasts(const FParams& P, double V, double AimPitch);
	/** The power of the species' easy rhythm (Space) here: P.CruisePower level at cruise, harder when the bird is slow
	 *  (a take-off, coming out of a landing) or looks up to climb, as a bird beats harder and faster then. */
	double RhythmPower(const FParams& P, double V, double AimPitch);
	/** How far the bird would hold its wings out by itself (0.1 .. 1) at airspeed V on a path at Gamma with the
	 *  gaze at AimPitch, pulling LoadG g: FState::Trim eases toward it. */
	double WingTrim(const FParams& P, double V, double Gamma, double AimPitch, double LoadG, double Flare);

	/** Airspeed. */
	inline double Speed(const FState& S) { return S.Vel.Size(); }

	/** Sink rate of the glide polar at speed V with the wings spread, m/s (positive down). */
	double GlideSink(const FParams& P, double V);

	/**
	 * What holding Space does: the species' natural flapping pattern. Call every step with the time
	 * Space has been held; returns whether to click both wings now, and sets Tuck for the bounding
	 * finches' closed-wing phase. State is the generator's memory (start at 0).
	 */
	bool AutoFlap(const FParams& P, double Dt, double& Clock, double& Tuck);

	inline double Wrap(double A)
	{
		const double TwoPi = 6.283185307179586;
		A = std::fmod(A + 3.141592653589793, TwoPi);
		if (A < 0) A += TwoPi;
		return A - 3.141592653589793;
	}
}
