#pragma once

// The North's wolf pack as plain C++ (no Unreal types): where each wolf is, what it does, and when it howls. The game
// side (ULyudWolvesSubsystem, LyudWolves.cpp) feeds it the clock, the sky and the player, draws the bodies and plays the
// voices; tools/wolfsim runs it outside the engine. docs/wolves.md.
//
// Frame: map metres with the engine's axes (x = UE X, y = UE Y - the portal's offset), yaw in radians from +x toward +y.
// Time: real seconds of play (the calendar runs at 1 game second a second); the game clock only says day or night.

#include <cstdint>
#include <string>
#include <vector>

namespace LyudWolves
{
	struct V2
	{
		float X = 0.f, Y = 0.f;
		V2() = default;
		V2(float InX, float InY) : X(InX), Y(InY) {}
		V2 operator+(const V2& O) const { return V2(X + O.X, Y + O.Y); }
		V2 operator-(const V2& O) const { return V2(X - O.X, Y - O.Y); }
		V2 operator*(float S) const { return V2(X * S, Y * S); }
		float Len() const;
	};

	/** What a wolf's body shows (the game maps it onto EAnimalActivity). */
	enum class EPose : uint8_t { Sleep, Rest, Sit, Stand, Watch, Sniff, Groom, Walk, Trot, Howl, HowlStand };
	enum class EVoice : uint8_t { Low, High, Yip };
	enum class EPhase : uint8_t { Den, Travel, Settle, Howl, Rest, Wary };

	struct FWolfSpec
	{
		std::string Id;
		std::string Role;          // alpha_male, alpha_female, yearling, pup
		int Coat = 0;
		float Size = 1.f;
		EVoice Voice = EVoice::Low;
		float Pitch = 1.f;
	};

	struct FRock
	{
		std::string Id;
		V2 At;
		float Z = 0.f;             // the macro land's height there (the game traces the real ground)
	};

	struct FRoute
	{
		std::string From, To;
		std::vector<V2> Points;
		float Length = 0.f;
	};

	struct FWolf
	{
		V2 Pos;
		float Yaw = 0.f;
		float Speed = 0.f;         // m/s, what the gait follows
		EPose Pose = EPose::Rest;
		/** Where it is going inside the phase (its place at the den or on the rock). */
		V2 Goal;
		float GoalYaw = 0.f;
		bool bAtGoal = true;
		/** Its own little clock for idle changes. */
		float IdleTimer = 0.f;
		// howling
		bool bHowling = false;
		float HowlLeft = 0.f;      // s of the current howl still to sound
		float NextHowlIn = -1.f;   // s to its next howl in this session (< 0: none planned)
		int HowlsDone = 0;
		bool bLook = false;
		V2 LookAt;
	};

	/** One howl just begun: the game plays the voice and answers with its length (SetHowlLength). */
	struct FHowlEvent
	{
		int Wolf = 0;
		EVoice Voice = EVoice::Low;
		float Pitch = 1.f;
		int Variant = 0;           // a stable pick for the game's pool (hash of the night, the wolf and the howl)
		bool bLeader = false;      // the first howl of a session
	};

	struct FInput
	{
		float Dt = 0.f;
		bool bNight = false;       // the sun under -6 degrees
		/** The moon: altitude, degrees; its direction on the ground (unit, map frame); lit fraction; cloud 0..1. */
		float MoonAltDeg = -10.f;
		V2 MoonDir = V2(1.f, 0.f);
		float MoonLit = 0.f;
		float Cloud = 0.f;
		/** Which night it is (days since the game's start): seeds the night's own timing. */
		int NightIndex = 0;
		bool bPlayer = false;
		V2 Player;
		float PlayerSpeed = 0.f;   // m/s
		bool bShy = true;          // wolves keep away from the player (off for the trailer's shot)
	};

	struct FOptions
	{
		float TrotSpeed = 2.4f;    // m/s on the way
		float WalkSpeed = 1.1f;
		float FileGap = 5.0f;      // m between wolves walking in file
		float SpotGap = 3.0f;      // m between wolves on a rock
		float SessionMin = 38.f, SessionMax = 75.f;     // s a howling session goes on starting new howls
		float RestMin = 110.f, RestMax = 320.f;         // s between sessions on a rock
		int SessionsPerRock = 2;
		float WaryDist = 32.f, FleeDist = 18.f;         // m: they watch the player, then move off
		float DefaultHowl = 6.f;   // s a howl lasts when the game gives no length
	};

	class FPack
	{
	public:
		FOptions Opt;
		std::vector<FWolfSpec> Specs;
		std::vector<FWolf> Wolves;
		std::vector<FRock> Rocks;
		std::vector<FRoute> Routes;
		V2 Den;
		float DenR = 9.f;

		EPhase Phase = EPhase::Den;
		int Rock = 0;              // the rock it is on or going to
		int SessionsHere = 0;
		float PhaseTime = 0.f;     // s in the phase
		float PhaseLength = 0.f;   // s the phase is meant to last (Settle, Rest, Den's start delay)
		float SessionStop = 0.f;   // s into a session after which nobody starts a new howl
		int Sessions = 0;          // sessions since the start (stats)
		int QuietSpells = 0;       // rests that ended without a session (the no-moon pick changes with each)
		int HowlsTotal = 0;
		bool bShot = false;        // the trailer's shot: sessions back to back on the rock, no shyness
		std::string LastWhy;

		/** Sets up from the data (Content/AnimalsData/wolves.json, read by the game or the tool). */
		void Init();
		/** Puts the pack where the clock says it would be: at the den by day, on the first rock at night. */
		void Reset(const FInput& In);
		/** One step; howls begun in it go to Out. */
		void Step(const FInput& In, std::vector<FHowlEvent>& Out);
		/** The voice of Wolf's current howl lasts Seconds (the sound's length over its pitch). */
		void SetHowlLength(int Wolf, float Seconds);
		/** A session now on the nearest rock (dev, the shot); bShotMode: keep howling back to back. */
		void ForceHowl(const FInput& In, int RockIndex, bool bShotMode);
		/** Where the wolves stand on a rock facing Dir (a shallow arc across it), and the yaw each faces. */
		void RockSpots(int RockIndex, const V2& Dir, std::vector<V2>& OutPos, std::vector<float>& OutYaw) const;
		/** The middle of the pack now. */
		V2 Centre() const;
		int Howling() const;
		bool CanHowl(const FInput& In) const;
		bool MoonUp(const FInput& In) const { return In.MoonAltDeg > 2.f && In.Cloud < 0.8f; }
		int FindRock(const std::string& Id) const;
		static const char* PhaseName(EPhase P);
		static const char* PoseName(EPose P);

	private:
		/** The way being walked: its points (reversed if the data has it the other way), the leader's distance along it. */
		std::vector<V2> Way;
		float WayS = 0.f;
		float WayLen = 0.f;
		int WayTo = -1;            // the rock it leads to, -1 the den
		EPhase BeforeWary = EPhase::Den;
		float WaryCalm = 0.f;
		uint32_t Rng = 1;
		V2 FacingDir = V2(1.f, 0.f);
		/** ForceHowl: start a session on the next step (its first howl goes out through Step). */
		bool PendingStart = false;

		float Rand01();
		float Range(float A, float B) { return A + (B - A) * Rand01(); }
		void SeedNight(const FInput& In);
		bool BuildWay(int FromRock, int ToRock);   // -1 = the den
		V2 WayPoint(float S, V2* OutDir) const;
		void StartTravel(int ToRock, const FInput& In);
		void ArriveRock(const FInput& In);
		void StartSession(const FInput& In, std::vector<FHowlEvent>& Out);
		void PlaceAtDen(bool bInstant);
		void PlaceOnRock(const FInput& In, bool bInstant);
		void StepWalkers(float Dt, float SpeedGoal);
		void StepIdle(FWolf& W, float Dt, bool bDen);
		void StepSession(const FInput& In, std::vector<FHowlEvent>& Out);
		void BeginHowl(int I, bool bLeader, std::vector<FHowlEvent>& Out);
		V2 FaceDir(const FInput& In) const;
	};

	float YawOf(const V2& D);
	float AngleDiff(float A, float B);
}
