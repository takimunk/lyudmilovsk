// The station halls' walkers (ALyudStationHall's passengers stepping up the counter's line, or off to a table with the
// cup), in plain C++ so the game and tools/hallwalk (run.sh) run the same rules (docs/audits/people-spacing/station_hall.md).
//
// The hall is a ring round the stairwell's railed opening (blender/transport/halls.py): a straight line from the counter
// to the cafe went through the stairwell, the seated people, the tables and the queue. Here:
//   - FLayout: the hall's floor from its own data, in the station frame (cm): the room's wall (vestibules.json "room"),
//     the stairwell's opening and its railing ("floor_hole"), the furniture as discs and boxes (halls.json: the seats,
//     the cafe's tables found from their chairs, the standing tables from their spots, the counter from the barista's
//     and the customer's places, the attendant's desk, the planters, the magazine rack; vestibules.json: the kept
//     pieces and the route diagram's stele);
//   - FNav: a 10 cm grid of the floor with each cell's clearance (cm to the nearest furniture or wall), built once
//     (Build: the only allocation), and a route on it (Plan, A*): round the furniture, round the people standing and
//     sitting, the cells near furniture dearer than the open floor, then pulled straight where the floor is clear;
//   - Step: a walker along its route among the hall's bodies, every frame: slows behind someone going its way, steps
//     to the right for somebody coming the other way, never comes nearer than MinSep to anyone (a seated person's
//     knees: KneeSep), stops if it must and finds another way (or steps aside into a free spot to let the other pass).
// No allocation after Build; the cost per frame is walkers x bodies (a handful x a few dozen).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace LyudHallWalk
{
	struct FV2
	{
		float X = 0.f, Y = 0.f;
		FV2() = default;
		FV2(float InX, float InY) : X(InX), Y(InY) {}
	};

	// cm
	constexpr float CellCm = 10.f;
	constexpr float WalkSpeed = 110.f;      // cm/s (LyudHallFront::WalkSpeed)
	constexpr float MinSep = 44.f;          // a walker's centre from anyone else's: never nearer (the test: 40)
	constexpr float KneeSep = 30.f;         // from a seated person's knees (their seat's point 30 cm forward)
	constexpr float BodyClear = 18.f;       // from the furniture on the way (the last steps to a seat or a spot excepted)
	constexpr int MaxPath = 32;
	constexpr int MaxWalkers = 16;
	constexpr int MaxBodies = 96;
	constexpr int ReplansPerFrame = 2;       // the held-up walkers' new routes in one hall in one frame (BeginMarks: a frame)

	/** A piece of furniture: a disc (HalfX its radius) or a box (HalfX along its yaw, HalfY across), station frame. */
	struct FObstacle
	{
		bool bBox = false;
		FV2 At;
		float HalfX = 0.f, HalfY = 0.f;
		float Yaw = 0.f;            // degrees
		std::string Why;            // for the report
	};

	/** A place of halls.json (seats and stands), as the hall's slots are made of it. */
	struct FSpot
	{
		FV2 At;
		float Yaw = 0.f;
		float SeatHeight = 0.f;     // cm, 0 standing
		bool bTable = false;        // a cafe table's chair
		std::string Kind;           // stands: counter, rail, window, diagram, read, table
	};

	struct FLayout
	{
		FV2 Centre;                 // the room's
		float Radius = 0.f;         // round rooms (0: the box only)
		FV2 BoxMin, BoxMax;
		/** The wall's distance from Centre every 5 degrees (FitWalls): the room's circle or box, pushed out to whatever
		 *  the hall stands against it (the halls' walls come from the vestibule model, not always the room's numbers). */
		float Wall[72] = {};
		FV2 HoleMin, HoleMax;       // the stairwell's opening with its railing
		bool bHole = false;
		std::vector<FObstacle> Obstacles;
		std::vector<FSpot> Seats, Stands;
		FV2 Barista, Attendant;     // staff places (bBarista / bAttendant: the hall has them)
		float BaristaYaw = 0.f, AttendantYaw = 0.f;
		bool bBarista = false, bAttendant = false;
		FV2 Counter, Customer;
		bool bCounter = false;
	};

	/** The wall's profile and the stairwell's opening fitted to the hall's own places (none inside them; LoadLayout). */
	void FitWalls(FLayout& L);
	/** cm from L's centre to its wall at the angle of P. */
	float WallAt(const FLayout& L, FV2 P);

	/** The hall Style's layout from the texts of halls.json and vestibules.json (station frame, cm). */
	bool LoadLayout(const std::string& HallsJson, const std::string& VestibulesJson, const std::string& Style, FLayout& Out, std::string& Error);
	/** The furniture of a layout's own places and staff (the seats and their tables, the standing tables, the rack, the
	 *  counter, the desk; LoadLayout calls it). */
	void AddFurniture(FLayout& L);

	/** Somebody in the hall, as the walkers see them (Step's list). */
	struct FBody
	{
		FV2 At;
		FV2 Vel;                    // cm/s (walkers)
		float Sep = MinSep;         // how near a walker may come (centres)
		int Walker = -1;            // their walker (FNav's pool), -1 not walking
		bool bKnee = false;         // the knees of somebody seated (not a person of its own)
	};

	enum class EWalkState : uint8_t { Idle, Walking, Blocked, Aside, Done };

	struct FWalker
	{
		EWalkState State = EWalkState::Idle;
		FV2 Pos, Vel, Goal;
		FV2 Settle, Knee;           // a seat: where they sit (the sit-down clip takes them there) and their knees then
		bool bSeat = false;
		FV2 Path[MaxPath];
		int NumPath = 0, Next = 0;
		float Speed = WalkSpeed;
		float BlockedFor = 0.f;     // s standing for somebody in the way
		float ReplanIn = 0.f;       // s till a route may be looked for again
		float AsideFor = 0.f;       // s left waiting in a spot aside
		float Travelled = 0.f, Total = 0.f;   // cm along the route (the height between the two floors' points)
		float Yaw = 0.f;            // degrees, the way they face walking (smoothed)
		int Self = -1;              // their index in the bodies list this frame (set by the caller before Step)
		uint32_t Plans = 0;         // routes looked for (stats)
		bool bInUse = false;
	};

	class FNav
	{
	public:
		/** The grid of the layout's floor (allocates; again after AddObstacle). */
		void Build(const FLayout& L);
		bool IsBuilt() const { return Nx > 0; }
		/** One more piece of furniture placed by the game (Aton's lost and found shelf): the grid is built again. */
		void AddObstacle(const FObstacle& O);
		const FLayout& Layout() const { return Lay; }

		/** cm from P to the nearest furniture, wall or the stairwell (0 inside them, outside the room). */
		float Clearance(FV2 P) const;
		bool InRoom(FV2 P) const;

		/** A new walker from From to To (the bodies as they stand now: a route round them), its pool index, -1 none free.
		 *  To a seat (bSeat): Settle is the seat's point, SeatYaw its facing: they arrive only when nobody is in the way of
		 *  sitting down there (MinSep from the seat, KneeSep from the knees). */
		int StartWalk(FV2 From, FV2 To, int Self, const FBody* Bodies, int NumBodies, bool bSeat = false, FV2 Settle = FV2(), float SeatYaw = 0.f);
		/** Walker W on to another place (its old one is somebody else's now, or can't be got to). */
		void Retarget(int W, FV2 To, const FBody* Bodies, int NumBodies, bool bSeat = false, FV2 Settle = FV2(), float SeatYaw = 0.f);
		/** Is there a way from From to To round the furniture and the bodies (but Skip) now? (A route looked for.) */
		bool CanReach(FV2 From, FV2 To, const FBody* Bodies, int NumBodies, int Skip);
		/** Held up so long (StuckSeconds) that the caller should find them another place. */
		static constexpr float StuckSeconds = 8.f;
		void EndWalk(int W);
		FWalker* Walker(int W) { return W >= 0 && W < MaxWalkers && Pool[W].bInUse ? &Pool[W] : nullptr; }
		const FWalker* Walker(int W) const { return W >= 0 && W < MaxWalkers && Pool[W].bInUse ? &Pool[W] : nullptr; }
		/** Walkers in use that their owner no longer marks (Mark true this frame) are let go. */
		void BeginMarks();
		void Mark(int W);
		void EndMarks();

		/** One frame of walker W among the bodies (Bodies[W.Self] is the walker itself: its At is moved here, so the next
		 *  walker stepped sees where it went). True when it has arrived. */
		bool Step(int W, FBody* Bodies, int NumBodies, float Dt);

		/** A route from From to To round the furniture and the bodies (but Skip), into Out (at most MaxOut points,
		 *  From not included, To last); 0: none. */
		int Plan(FV2 From, FV2 To, const FBody* Bodies, int NumBodies, int Skip, int AlsoBlock, FV2* Out, int MaxOut);

		/** The body list scratch, kept here so the caller allocates nothing per frame (capacity MaxBodies). */
		std::vector<FBody> Scratch;

		// stats for the report and the test
		uint32_t PlansMade = 0, PlansFailed = 0, Asides = 0;

	private:
		FLayout Lay;
		int Nx = 0, Ny = 0;
		FV2 Origin;
		std::vector<uint16_t> Clear;       // cm, per cell
		std::vector<uint8_t> Hard;         // outside the room or in the stairwell: never walked
		// A* scratch (sized in Build)
		std::vector<float> G;
		std::vector<int32_t> Parent;
		std::vector<uint32_t> Seen;
		std::vector<uint8_t> PeopleCost;   // per plan: 255 blocked by somebody, else a penalty
		std::vector<int32_t> Touched;
		std::vector<std::pair<float, int32_t>> Heap;
		std::vector<int32_t> CellPath;
		uint32_t Gen = 0;
		int ReplansLeft = ReplansPerFrame;
		FWalker Pool[MaxWalkers];
		bool Marked[MaxWalkers] = {};

		int CellOf(FV2 P) const;
		FV2 CentreOf(int C) const;
		bool Los(FV2 A, FV2 B, float NeedClear, FV2 ZoneA, FV2 ZoneB) const;
		void StampPeople(const FBody* Bodies, int NumBodies, int Skip, int AlsoBlock, FV2 From, FV2 To);
		void ClearPeople();
		bool FindAside(const FWalker& W, const FBody& Other, const FWalker* OtherW, FV2& Out) const;
		bool Replan(FWalker& W, const FBody* Bodies, int NumBodies, int AlsoBlock);
	};

	/** The distance from P to a segment AB. */
	float SegDist(FV2 P, FV2 A, FV2 B);
}
