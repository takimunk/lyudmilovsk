// The station halls' walkers outside the engine (Private/Transport/HallWalk.cpp; docs/audits/people-spacing/station_hall.md).
// tools/hallwalk/run.sh [test|layout|bench] [trials]
//   layout: each hall's floor: the furniture found, the grid, every place reachable, the places' spacing, the platform's
//           waiting spots against the hall
//   test:   (the default) the hall's life as ALyudStationHall runs it: seated and standing passengers, the staff, the
//           counter's line stepping up, the front served and off to a table, newcomers joining the line, and others
//           crossing the hall; at 60 Hz, every frame every walker's distance to everyone else. Fails if any walker
//           comes within 40 cm of anybody (24 cm of a seated person's knees), goes into the stairwell or out of the
//           room, or a walk never ends; and if Step or Plan allocates.
//   bench:  the cost per frame and per route.
#include "Transport/HallWalk.h"
#include "People/MiniJson.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <new>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace LyudHallWalk;

// --- counting allocations (only while a flag is up: the nav's calls) -----------------------------------------------
static std::atomic<bool> GHwCount{ false };
static std::atomic<long> GHwAllocs{ 0 };
void* operator new(size_t N)
{
	if (GHwCount.load())
	{
		GHwAllocs++;
	}
	void* P = std::malloc(N ? N : 1);
	if (!P)
	{
		throw std::bad_alloc();
	}
	return P;
}
void operator delete(void* P) noexcept { std::free(P); }
void operator delete(void* P, size_t) noexcept { std::free(P); }

static std::string ReadText(const std::string& Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

static const char* GStyles[] = { "arches", "dome", "folded", "lantern", "saucer", "star", "wing" };
static const char* GStation[] = { "Amber", "Academ", "Horizon", "Mayak", "Zenit", "Polar", "Aton" };

static float D2(FV2 A, FV2 B) { return std::sqrt((A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y)); }
static FV2 Fwd(float Yaw) { return FV2(std::cos(Yaw * 3.14159265f / 180.f), std::sin(Yaw * 3.14159265f / 180.f)); }

// the hall's slots as ALyudStationHall::Setup and BuildLine make them
struct FTSlot
{
	FV2 At;
	float Yaw = 0.f;
	float SeatHeight = 0.f;
	int Kind = 0;   // 0 seat, 1 table seat, 2 counter, 3 rail, 4 window, 5 diagram, 6 read, 7 stand table, 8 line
	int Who = -1;
};

static void MakeSlots(const FNav& Nav, std::vector<FTSlot>& Slots, std::vector<int>& Line)
{
	const FLayout& L = Nav.Layout();
	Slots.clear();
	Line.clear();
	for (const FSpot& S : L.Seats)
	{
		FTSlot T;
		T.At = S.At;
		T.Yaw = S.Yaw;
		T.SeatHeight = S.SeatHeight;
		T.Kind = S.bTable ? 1 : 0;
		Slots.push_back(T);
	}
	for (const FSpot& S : L.Stands)
	{
		// (ALyudStationHall::Setup: a standing place nearer than HallPlaceGap to one before it is left out: two people on them
		// stood in each other)
		bool bNear = false;
		for (const FTSlot& O : Slots)
		{
			bNear = bNear || D2(O.At, S.At) < 50.f;
		}
		// (and one in the furniture: Zenit's railing spot stood in the attendant's desk)
		if (bNear || (S.Kind != "counter" && Nav.Clearance(S.At) < 10.f))
		{
			continue;
		}
		FTSlot T;
		T.At = S.At;
		T.Yaw = S.Yaw;
		T.Kind = S.Kind == "counter" ? 2 : S.Kind == "rail" ? 3 : S.Kind == "window" ? 4 : S.Kind == "diagram" ? 5 : S.Kind == "read" ? 6 : 7;
		Slots.push_back(T);
	}
	int Front = -1;
	for (int I = 0; I < (int)Slots.size() && Front < 0; I++)
	{
		Front = Slots[I].Kind == 2 ? I : -1;
	}
	if (Front < 0)
	{
		return;
	}
	Line.push_back(Front);
	const FV2 Cu = Slots[Front].At;
	FV2 Away(Cu.X - L.Counter.X, Cu.Y - L.Counter.Y);
	const float AL = std::sqrt(Away.X * Away.X + Away.Y * Away.Y);
	Away = AL > 10.f ? FV2(Away.X / AL, Away.Y / AL) : FV2(-Fwd(Slots[Front].Yaw).X, -Fwd(Slots[Front].Yaw).Y);
	const FV2 Side = Fwd(Slots[Front].Yaw + 90.f);
	auto N2 = [](FV2 V) { const float Q = std::sqrt(V.X * V.X + V.Y * V.Y); return FV2(V.X / Q, V.Y / Q); };
	const FV2 Ways[] = { Away, Side, FV2(-Side.X, -Side.Y), N2(FV2(Away.X + Side.X, Away.Y + Side.Y)), N2(FV2(Away.X - Side.X, Away.Y - Side.Y)) };
	int BestWay = -1, BestCount = 0;
	for (int W = 0; W < 5; W++)
	{
		int N = 0;
		while (N < 4)
		{
			const FV2 P(Cu.X + Ways[W].X * 85.f * (N + 1), Cu.Y + Ways[W].Y * 85.f * (N + 1));
			bool bFar = true;
			for (int I = 0; I < (int)Slots.size(); I++)
			{
				bFar = bFar && (I == Front || D2(Slots[I].At, P) >= 60.f);
			}
			bFar = bFar && (!L.bBarista || D2(L.Barista, P) >= 70.f) && (!L.bAttendant || D2(L.Attendant, P) >= 70.f);
			// (the engine's Clear(P, 28): a 28 cm capsule against the hall's cores, and now the walkers' floor as well)
			if (!bFar || Nav.Clearance(P) < 28.f)
			{
				break;
			}
			N++;
		}
		if (N > BestCount)
		{
			BestCount = N;
			BestWay = W;
		}
	}
	for (int N = 0; N < BestCount; N++)
	{
		FTSlot T;
		T.At = FV2(Cu.X + Ways[BestWay].X * 85.f * (N + 1), Cu.Y + Ways[BestWay].Y * 85.f * (N + 1));
		T.Yaw = std::atan2(-Ways[BestWay].Y, -Ways[BestWay].X) * 180.f / 3.14159265f;
		T.Kind = 8;
		Line.push_back((int)Slots.size());
		Slots.push_back(T);
	}
}

// where a walk to slot K ends (TickWalks: a seat's sit-down point 30 cm in front of it)
static FV2 EndOf(const FTSlot& S)
{
	return S.SeatHeight > 0.f ? FV2(S.At.X + Fwd(S.Yaw).X * 30.f, S.At.Y + Fwd(S.Yaw).Y * 30.f) : S.At;
}

static bool LoadNav(const std::string& Root, const char* Style, FNav& Nav)
{
	static const std::string Halls = ReadText(Root + "/unreal/Lyudmilovsk/Content/Transport/halls.json");
	static const std::string Vest = ReadText(Root + "/unreal/Lyudmilovsk/Content/Transport/vestibules.json");
	FLayout L;
	std::string Err;
	if (!LoadLayout(Halls, Vest, Style, L, Err))
	{
		std::printf("%s: %s\n", Style, Err.c_str());
		return false;
	}
	Nav.Build(L);
	return true;
}

// --- layout ---------------------------------------------------------------------------------------------------------
static int Layout(const std::string& Root)
{
	int Bad = 0;
	const std::string Vest = ReadText(Root + "/unreal/Lyudmilovsk/Content/Transport/vestibules.json");
	for (int SI = 0; SI < 7; SI++)
	{
		FNav Nav;
		if (!LoadNav(Root, GStyles[SI], Nav))
		{
			return 2;
		}
		std::vector<FTSlot> Slots;
		std::vector<int> Line;
		MakeSlots(Nav, Slots, Line);
		const FLayout& L = Nav.Layout();
		int Counts[8] = {};
		for (const FObstacle& O : L.Obstacles)
		{
			const std::string& W = O.Why;
			Counts[W == "seat" ? 0 : W == "chair" ? 1 : W == "table" ? 2 : W == "standing table" ? 3 : W == "counter" || W == "desk" ? 4 : W == "planter" ? 5 : W == "diagram" || W == "rack" ? 6 : 7]++;
		}
		std::printf("%-8s (%s): %zu seats, %zu stands, %zu in the line; furniture: %d seats, %d chairs, %d tables, %d standing tables, %d counter+desk, %d planters, %d diagram+rack, %d kept\n",
			GStyles[SI], GStation[SI], L.Seats.size(), L.Stands.size(), Line.size() > 0 ? Line.size() - 1 : 0, Counts[0], Counts[1], Counts[2], Counts[3], Counts[4], Counts[5], Counts[6], Counts[7]);
		// every place reachable from the counter's place and from the line's back, nothing in the way
		const FV2 From = Line.empty() ? Slots[0].At : Slots[Line.back()].At;
		int Unreach = 0;
		float WorstClear = 1e9f;
		for (int I = 0; I < (int)Slots.size(); I++)
		{
			FV2 Out[MaxPath];
			const int N = Nav.Plan(From, EndOf(Slots[I]), nullptr, 0, -1, -1, Out, MaxPath);
			if (N == 0 && D2(From, EndOf(Slots[I])) > 1.f)
			{
				Unreach++;
				std::printf("   unreachable: slot %d kind %d at (%.0f, %.0f) clearance %.0f\n", I, Slots[I].Kind, Slots[I].At.X, Slots[I].At.Y, Nav.Clearance(EndOf(Slots[I])));
			}
			if (!Nav.InRoom(Slots[I].At))
			{
				std::printf("   out of the room: slot %d kind %d at (%.0f, %.0f)\n", I, Slots[I].Kind, Slots[I].At.X, Slots[I].At.Y);
				Bad++;
			}
			WorstClear = std::min(WorstClear, Slots[I].SeatHeight > 0.f ? 1e9f : Nav.Clearance(Slots[I].At));
			if (Slots[I].SeatHeight <= 0.f && Nav.Clearance(Slots[I].At) < 10.f)
			{
				std::printf("   a standing place in the furniture: slot %d kind %d at (%.0f, %.0f), clearance %.0f\n", I, Slots[I].Kind, Slots[I].At.X, Slots[I].At.Y, Nav.Clearance(Slots[I].At));
			}
		}
		Bad += Unreach;
		// the places' own spacing (people standing on them: one each)
		float MinPair = 1e9f;
		std::vector<FV2> Pts;
		for (const FTSlot& S : Slots)
		{
			Pts.push_back(S.At);
		}
		if (L.bBarista) Pts.push_back(L.Barista);
		if (L.bAttendant) Pts.push_back(L.Attendant);
		for (size_t I = 0; I < Pts.size(); I++)
		{
			for (size_t J = I + 1; J < Pts.size(); J++)
			{
				MinPair = std::min(MinPair, D2(Pts[I], Pts[J]));
			}
		}
		// the platform's waiting spots (ALyudCableway::WaitSpot on deck 0: X stop_x +- 90 / 160, Y +-(edge - 110), edge =
		// track_gap / 2 - 105, tools/transport.py) against the hall: in its room? near its places?
		LyudJson::FValue VJ;
		std::string Err;
		LyudJson::FParser(Vest).Parse(VJ, Err);
		const float Gap = VJ[GStyles[SI]]["track_gap"].F();
		const float StopX = VJ[GStyles[SI]]["stop_x"].F();
		const float Edge = Gap * 0.5f - 105.f;
		float WaitNear = 1e9f, WaitPair = 1e9f;
		int WaitIn = 0;
		FV2 Wait[8];
		for (int K = 0; K < 8; K++)
		{
			const float Sd = (K % 2) ? 1.f : -1.f;
			const float X = StopX + ((K / 2) % 2 ? -1.f : 1.f) * (90.f + 70.f * (K / 4));
			Wait[K] = FV2(X, Sd * (Edge - 110.f));
			WaitIn += Nav.InRoom(Wait[K]) || D2(Wait[K], L.Centre) < std::max(L.Radius, D2(L.BoxMin, L.BoxMax) * 0.5f) ? 1 : 0;
			for (const FV2& P : Pts)
			{
				WaitNear = std::min(WaitNear, D2(P, Wait[K]));
			}
			for (int J = 0; J < K; J++)
			{
				WaitPair = std::min(WaitPair, D2(Wait[J], Wait[K]));
			}
		}
		Bad += WaitIn > 0 || WaitPair < 40.f ? 1 : 0;
		std::printf("   grid %.0f x %.0f m; unreachable places %d; the places' nearest pair %.0f cm; the standing places' least clearance %.0f cm\n",
			(L.BoxMax.X - L.BoxMin.X) / 100.f, (L.BoxMax.Y - L.BoxMin.Y) / 100.f, Unreach, MinPair, WorstClear);
		std::printf("   platform waiting spots: edge %.0f cm, %d inside the hall's room, their nearest pair %.0f cm, nearest to a hall place %.0f cm\n",
			Edge, WaitIn, WaitPair, WaitNear);
	}
	std::printf(Bad ? "layout: FAIL (%d)\n" : "layout: ok\n", Bad);
	return Bad ? 1 : 0;
}

// --- the hall's life ------------------------------------------------------------------------------------------------
struct FTPerson
{
	FV2 At;
	float Yaw = 0.f;
	int Slot = -1;
	bool bSeated = false;
	bool bStaff = false;
	int Walk = -1;
	double FrontSince = -1.0;
	bool bServed = false;
	bool bGone = false;
	float WalkStarted = 0.f;
	FV2 WalkFrom;
	bool bOwnLine = false;       // a line walk (stepping up)
	double Since = 0.0;          // came, or last arrived
};

struct FStats
{
	float MinPerson = 1e9f, MinKnee = 1e9f, MinFurniture = 1e9f;
	int Violations = 0, KneeViolations = 0, IntoHole = 0, Stuck = 0, Walks = 0, Done = 0;
	float LongestWalk = 0.f;
	double StepNs = 0.0;
	long Steps = 0;
	double PlanNs = 0.0;
	long PlanCalls = 0;
	long Allocs = 0;
	int StraightBad = 0;       // the old straight line: through somebody, the furniture or the stairwell
	int Asides = 0, Retargets = 0, Left = 0, FurnitureNotes = 0;
	uint32_t Plans = 0, PlansFailed = 0;
};

static int PersonAt(const std::vector<FTPerson>& People, int Slot)
{
	for (int I = 0; I < (int)People.size(); I++)
	{
		if (!People[I].bGone && People[I].Slot == Slot)
		{
			return I;
		}
	}
	return -1;
}

static void Trial(const std::string& Root, int SI, uint32_t Seed, float Seconds, FStats& St, bool bVerbose)
{
	FNav Nav;
	LoadNav(Root, GStyles[SI], Nav);
	std::vector<FTSlot> Slots;
	std::vector<int> Line;
	MakeSlots(Nav, Slots, Line);
	const FLayout& L = Nav.Layout();
	std::mt19937 R(Seed);
	auto Rand = [&]() { return std::uniform_real_distribution<float>(0.f, 1.f)(R); };
	std::vector<FTPerson> People;
	People.reserve(256);
	if (L.bBarista)
	{
		FTPerson P;
		P.At = L.Barista;
		P.bStaff = true;
		People.push_back(P);
	}
	if (L.bAttendant)
	{
		FTPerson P;
		P.At = L.Attendant;
		P.bStaff = true;
		People.push_back(P);
	}
	// a busy hour: most places taken, the line full
	const float Fill = 0.45f + 0.45f * Rand();
	for (int K = 0; K < (int)Slots.size(); K++)
	{
		const bool bLine = Slots[K].Kind == 8 || Slots[K].Kind == 2;
		if ((bLine && Rand() < 0.9f) || (!bLine && Rand() < Fill))
		{
			FTPerson P;
			P.At = Slots[K].At;
			P.Yaw = Slots[K].Yaw;
			P.Slot = K;
			P.bSeated = Slots[K].SeatHeight > 0.f;
			Slots[K].Who = (int)People.size();
			People.push_back(P);
		}
	}
	std::vector<FBody>& Bodies = Nav.Scratch;
	std::vector<int> BodyOf(256, -1);
	auto MakeBodies = [&]()
	{
		Bodies.clear();
		for (int I = 0; I < (int)People.size(); I++)
		{
			FTPerson& P = People[I];
			BodyOf[(size_t)I] = -1;
			if (P.bGone || (int)Bodies.size() >= MaxBodies - 1)
			{
				continue;
			}
			FBody B;
			const FWalker* W = Nav.Walker(P.Walk);
			B.At = W ? W->Pos : P.At;
			B.Vel = W ? W->Vel : FV2();
			B.Walker = W ? P.Walk : -1;
			BodyOf[(size_t)I] = (int)Bodies.size();
			Bodies.push_back(B);
			if (P.bSeated && !W)
			{
				FBody K;
				K.At = FV2(P.At.X + Fwd(P.Yaw).X * 30.f, P.At.Y + Fwd(P.Yaw).Y * 30.f);
				K.Sep = KneeSep;
				K.bKnee = true;
				Bodies.push_back(K);
			}
		}
	};
	auto StartWalk = [&](int I, int ToSlot)
	{
		FTPerson& P = People[(size_t)I];
		if (P.Slot >= 0 && Slots[(size_t)P.Slot].Who == I)
		{
			Slots[(size_t)P.Slot].Who = -1;
		}
		P.Slot = ToSlot;
		Slots[(size_t)ToSlot].Who = I;
		const FV2 To = EndOf(Slots[(size_t)ToSlot]);
		MakeBodies();
		// the old way: a straight line from here to there; through somebody, the furniture or the stairwell?
		bool bBad = false;
		const FV2 Here = Nav.Walker(P.Walk) ? Nav.Walker(P.Walk)->Pos : P.At;
		for (int S = 0; S <= 40 && !bBad; S++)
		{
			const FV2 Q(Here.X + (To.X - Here.X) * S / 40.f, Here.Y + (To.Y - Here.Y) * S / 40.f);
			bBad = !Nav.InRoom(Q);
			for (const FBody& B : Bodies)
			{
				bBad = bBad || (D2(B.At, Here) > 1.f && D2(Q, B.At) < 30.f);
			}
		}
		St.StraightBad += bBad ? 1 : 0;
		GHwCount = true;
		const auto T0 = std::chrono::steady_clock::now();
		const FTSlot& TS = Slots[(size_t)ToSlot];
		if (Nav.Walker(P.Walk))
		{
			// on the way already (one more step up the line): on from where they are (StartWalk in the engine likewise)
			Nav.Walker(P.Walk)->Self = BodyOf[(size_t)I];
			Nav.Retarget(P.Walk, To, Bodies.data(), (int)Bodies.size(), TS.SeatHeight > 0.f, TS.At, TS.Yaw);
		}
		else
		{
			P.Walk = Nav.StartWalk(P.At, To, BodyOf[(size_t)I], Bodies.data(), (int)Bodies.size(), TS.SeatHeight > 0.f, TS.At, TS.Yaw);
		}
		St.PlanNs += (double)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - T0).count();
		St.PlanCalls++;
		GHwCount = false;
		P.bSeated = false;
		P.WalkFrom = P.At;
		St.Walks++;
	};
	// can person I get to slot K now (ALyudStationHall: a place is only chosen when a way to it is found)
	auto Reach = [&](int I, int K)
	{
		MakeBodies();
		GHwCount = true;
		const auto T0 = std::chrono::steady_clock::now();
		const FWalker* W = Nav.Walker(People[(size_t)I].Walk);
		const bool bOk = Nav.CanReach(W ? W->Pos : People[(size_t)I].At, EndOf(Slots[(size_t)K]), Bodies.data(), (int)Bodies.size(), BodyOf[(size_t)I]);
		St.PlanNs += (double)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - T0).count();
		St.PlanCalls++;
		GHwCount = false;
		return bOk;
	};
	const float Dt = 1.f / 60.f;
	float LineClock = 0.f, CrossClock = 3.f, JoinClock = 5.f;
	double Now = 0.0;
	std::vector<int> Order;
	Order.reserve(64);
	for (int Frame = 0; Frame < (int)(Seconds / Dt); Frame++)
	{
		Now += Dt;
		// the counter's line (StepLine, every 0.5 s): one step up; the front served after a while, off to a table
		LineClock -= Dt;
		if (LineClock <= 0.f && !Line.empty())
		{
			LineClock = 0.5f;
			for (int K = 1; K < (int)Line.size(); K++)
			{
				const int W = PersonAt(People, Line[(size_t)K]);
				if (W >= 0 && PersonAt(People, Line[(size_t)K - 1]) < 0)
				{
					People[(size_t)W].bOwnLine = true;
					StartWalk(W, Line[(size_t)K - 1]);
					break;
				}
			}
			const int F = PersonAt(People, Line[0]);
			if (F >= 0 && People[(size_t)F].Walk < 0 && !People[(size_t)F].bServed)
			{
				if (People[(size_t)F].FrontSince < 0.0)
				{
					People[(size_t)F].FrontSince = Now;
				}
				else if (Now - People[(size_t)F].FrontSince > 3.0 + 5.0 * Rand())
				{
					int Best = -1;
					for (int Tries = 0; Tries < 3; Tries++)
					{
						float BestD = 2000.f;
						int Cand = -1;
						for (int K = 0; K < (int)Slots.size(); K++)
						{
							const FTSlot& S = Slots[(size_t)K];
							if (S.Who >= 0 || S.Kind == 2 || S.Kind == 8 || S.Kind == 5 || S.Kind == 6 || S.Who == -2)
							{
								continue;
							}
							// (the engine takes the nearest, a table first; here any of the near ones, to cross the hall more)
							const float D = D2(S.At, People[(size_t)F].At) * (S.Kind == 1 || S.Kind == 7 ? 0.6f : 1.f) * (0.5f + Rand());
							if (D < BestD)
							{
								BestD = D;
								Cand = K;
							}
						}
						if (Cand < 0)
						{
							break;
						}
						if (Reach(F, Cand))
						{
							Best = Cand;
							break;
						}
						Slots[(size_t)Cand].Who = -2;     // (not this time)
					}
					for (FTSlot& S : Slots)
					{
						S.Who = S.Who == -2 ? -1 : S.Who;
					}
					if (Best >= 0)
					{
						People[(size_t)F].bServed = true;
						StartWalk(F, Best);
					}
					else
					{
						People[(size_t)F].bGone = true;
						Slots[(size_t)Line[0]].Who = -1;
					}
				}
			}
		}
		// a newcomer joins the line's back (the station life, unseen: never where a walker is near)
		JoinClock -= Dt;
		if (JoinClock <= 0.f && Line.size() > 1)
		{
			JoinClock = 4.f + 6.f * Rand();
			for (int K = 0; K < (int)Line.size(); K++)
			{
				if (Slots[(size_t)Line[(size_t)K]].Who < 0)
				{
					bool bNear = false;
					for (const FTPerson& P : People)
					{
						const FWalker* W = Nav.Walker(P.Walk);
						bNear = bNear || (W && D2(W->Pos, Slots[(size_t)Line[(size_t)K]].At) < 90.f);
					}
					if (!bNear && People.size() < 250)
					{
						FTPerson P;
						P.At = Slots[(size_t)Line[(size_t)K]].At;
						P.Slot = Line[(size_t)K];
						P.Since = Now;
						Slots[(size_t)P.Slot].Who = (int)People.size();
						People.push_back(P);
					}
					break;
				}
			}
		}
		// others crossing the hall: a standing passenger to another free standing place or a seat
		CrossClock -= Dt;
		if (CrossClock <= 0.f)
		{
			CrossClock = 1.5f + 3.f * Rand();
			for (int Tries = 0; Tries < 10; Tries++)
			{
				const int I = (int)(Rand() * People.size()) % (int)People.size();
				FTPerson& P = People[(size_t)I];
				if (P.bGone || P.bStaff || P.Walk >= 0 || P.bSeated || P.Slot < 0 || Slots[(size_t)P.Slot].Kind == 8 || Slots[(size_t)P.Slot].Kind == 2)
				{
					continue;
				}
				const int K = (int)(Rand() * Slots.size()) % (int)Slots.size();
				if (Slots[(size_t)K].Who >= 0 || Slots[(size_t)K].Kind == 8 || Slots[(size_t)K].Kind == 2 || !Reach(I, K))
				{
					continue;
				}
				StartWalk(I, K);
				break;
			}
		}
		// a seated or standing one leaves now and then (unseen, the churn): a free place for the walkers
		if (Rand() < Dt / 6.f)
		{
			const int I = (int)(Rand() * People.size()) % (int)People.size();
			FTPerson& P = People[(size_t)I];
			if (!P.bGone && !P.bStaff && P.Walk < 0 && P.Slot >= 0 && Slots[(size_t)P.Slot].Kind != 8 && Slots[(size_t)P.Slot].Kind != 2)
			{
				P.bGone = true;
				Slots[(size_t)P.Slot].Who = -1;
			}
		}
		// the walkers (TickWalks)
		MakeBodies();
		Nav.BeginMarks();
		for (const FTPerson& P : People)
		{
			if (!P.bGone && P.Walk >= 0)
			{
				Nav.Mark(P.Walk);
			}
		}
		Nav.EndMarks();
		for (int I = 0; I < (int)People.size(); I++)
		{
			FTPerson& P = People[(size_t)I];
			FWalker* W = Nav.Walker(P.Walk);
			if (P.bGone || !W)
			{
				continue;
			}
			W->Self = BodyOf[(size_t)I];
			GHwCount = true;
			const auto T0 = std::chrono::steady_clock::now();
			const bool bDone = Nav.Step(P.Walk, Bodies.data(), (int)Bodies.size(), Dt);
			St.StepNs += (double)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - T0).count();
			St.Steps++;
			GHwCount = false;
			// every other person (and the seated ones' knees) from this walker
			for (int J = 0; J < (int)Bodies.size(); J++)
			{
				if (J == W->Self)
				{
					continue;
				}
				const float D = D2(W->Pos, Bodies[(size_t)J].At);
				if (Bodies[(size_t)J].bKnee)
				{
					St.MinKnee = std::min(St.MinKnee, D);
					St.KneeViolations += D < 24.f ? 1 : 0;
				}
				else
				{
					St.MinPerson = std::min(St.MinPerson, D);
					if (D < 40.f)
					{
						St.Violations++;
						if (bVerbose && St.Violations < 8)
						{
							int Who = -1;
							for (int Q = 0; Q < (int)People.size(); Q++)
							{
								Who = BodyOf[(size_t)Q] == J ? Q : Who;
							}
							const FTPerson& O = People[(size_t)std::max(0, Who)];
							std::printf("   %s t %.2f: walker %d (person %d, slot %d kind %d, state %d) at (%.0f, %.0f) %.1f cm from body %d (person %d slot %d kind %d staff %d since %.2f)\n", GStyles[SI], Now, P.Walk, I, P.Slot, Slots[(size_t)P.Slot].Kind, (int)W->State, W->Pos.X, W->Pos.Y, D, J, Who, O.Slot, O.Slot >= 0 ? Slots[(size_t)O.Slot].Kind : -1, (int)O.bStaff, O.Since);
						}
					}
				}
			}
			if (!Nav.InRoom(W->Pos))
			{
				St.IntoHole++;
			}
			// off the furniture, but for the first and last steps
			if (D2(W->Pos, W->Goal) > 50.f && D2(W->Pos, P.WalkFrom) > 35.f && W->State != EWalkState::Aside)
			{
				St.MinFurniture = std::min(St.MinFurniture, Nav.Clearance(W->Pos));
				if (bVerbose && Nav.Clearance(W->Pos) < 12.f && St.FurnitureNotes++ < 3)
				{
					std::printf("   %s t %.2f: walker %d at (%.0f, %.0f) %.0f cm from the furniture, from (%.0f, %.0f) to (%.0f, %.0f), state %d, blocked %.1f\n", GStyles[SI], Now, P.Walk, W->Pos.X, W->Pos.Y, Nav.Clearance(W->Pos), P.WalkFrom.X, P.WalkFrom.Y, W->Goal.X, W->Goal.Y, (int)W->State, W->BlockedFor);
				}
			}
			if (!bDone && W->BlockedFor > FNav::StuckSeconds)
			{
				// held up for good: another free place they can get to (ALyudStationHall::TickWalks does the same)
				bool bOther = false;
				for (int K = 0; K < (int)Slots.size(); K++)
				{
					const FTSlot& S = Slots[(size_t)K];
					if (S.Who < 0 && S.Kind != 8 && S.Kind != 2 && Reach(I, K))
					{
						Slots[(size_t)P.Slot].Who = -1;
						P.Slot = K;
						Slots[(size_t)K].Who = I;
						MakeBodies();
						St.Retargets++;
						Nav.Retarget(P.Walk, EndOf(S), Bodies.data(), (int)Bodies.size(), S.SeatHeight > 0.f, S.At, S.Yaw);
						P.WalkFrom = W->Pos;
						bOther = true;
						break;
					}
				}
				if (!bOther && W->BlockedFor > FNav::StuckSeconds * 2.f)
				{
					// nowhere else to go: out to the platform (the engine: once unseen, as the hall's churn does)
					Slots[(size_t)P.Slot].Who = -1;
					Nav.EndWalk(P.Walk);
					P.Walk = -1;
					P.bGone = true;
					St.Left++;
					MakeBodies();
					continue;
				}
				W = Nav.Walker(P.Walk);
			}
			if (bDone)
			{
				P.At = W->Pos;
				P.Since = Now;
				P.Yaw = Slots[(size_t)P.Slot].Yaw;
				P.bSeated = Slots[(size_t)P.Slot].SeatHeight > 0.f;
				if (P.bSeated)
				{
					P.At = Slots[(size_t)P.Slot].At;
				}
				St.LongestWalk = std::max(St.LongestWalk, W->Travelled);
				Nav.EndWalk(P.Walk);
				P.Walk = -1;
				St.Done++;
				MakeBodies();   // (the knees of one sat down)
			}
		}
	}
	for (const FTPerson& P : People)
	{
		if (!P.bGone && P.Walk >= 0)
		{
			const FWalker* W = Nav.Walker(P.Walk);
			if (W && W->BlockedFor > FNav::StuckSeconds * 2.f)
			{
				St.Stuck++;
				if (bVerbose)
				{
					std::printf("   %s: stuck walker %d at (%.0f, %.0f) -> (%.0f, %.0f), blocked %.1f s, state %d, clearance %.0f, path %d/%d next (%.0f, %.0f)\n", GStyles[SI], P.Walk, W->Pos.X, W->Pos.Y, W->Goal.X, W->Goal.Y, W->BlockedFor, (int)W->State, Nav.Clearance(W->Pos), W->Next, W->NumPath, W->Path[W->Next].X, W->Path[W->Next].Y);
					for (const FBody& B : Bodies)
					{
						if (D2(B.At, W->Pos) < 150.f)
						{
							std::printf("      near: (%.0f, %.0f) %.0f cm, sep %.0f, walker %d knee %d\n", B.At.X, B.At.Y, D2(B.At, W->Pos), B.Sep, B.Walker, (int)B.bKnee);
						}
					}
				}
			}
		}
	}
	St.Asides += (int)Nav.Asides;
	St.Plans += Nav.PlansMade;
	St.PlansFailed += Nav.PlansFailed;
	St.Allocs += GHwAllocs.exchange(0);
}

static int Test(const std::string& Root, int Trials, bool bBench)
{
	int Fails = 0;
	FStats All;
	for (int SI = 0; SI < 7; SI++)
	{
		FStats St;
		for (int T = 0; T < Trials; T++)
		{
			Trial(Root, SI, 1000u + (uint32_t)SI * 7919u + (uint32_t)T * 104729u, 120.f, St, true);
		}
		const bool bFail = St.Violations || St.KneeViolations || St.IntoHole || St.Stuck || St.Allocs;
		Fails += bFail ? 1 : 0;
		std::printf("%-8s %3d walks (%3d done), nearest person %5.1f cm, knees %5.1f cm, furniture %4.1f cm; <40 cm: %d, in the stairwell/out: %d, stuck: %d, aside: %d, other place: %d, gave up: %d, routes %u (%u none); straight line through somebody/something: %d of %d; allocations %ld; step %.2f us, route %.0f us  %s\n",
			GStyles[SI], St.Walks, St.Done, St.MinPerson, St.MinKnee, St.MinFurniture, St.Violations, St.IntoHole, St.Stuck, St.Asides, St.Retargets, St.Left, St.Plans, St.PlansFailed, St.StraightBad, St.Walks, St.Allocs,
			St.Steps ? St.StepNs / St.Steps / 1000.0 : 0.0, St.PlanCalls ? St.PlanNs / St.PlanCalls / 1000.0 : 0.0, bFail ? "FAIL" : "ok");
		All.Walks += St.Walks;
		All.Steps += St.Steps;
		All.StepNs += St.StepNs;
		All.PlanCalls += St.PlanCalls;
		All.PlanNs += St.PlanNs;
		All.MinPerson = std::min(All.MinPerson, St.MinPerson);
	}
	if (bBench)
	{
		std::printf("bench: %ld walker-steps, %.2f us each; %ld routes, %.0f us each\n", All.Steps, All.StepNs / std::max(1L, All.Steps) / 1000.0, All.PlanCalls, All.PlanNs / std::max(1L, All.PlanCalls) / 1000.0);
	}
	std::printf(Fails ? "test: FAIL (%d halls)\n" : "test: ok (%d walks, nobody within 40 cm of a walker: nearest %.1f cm)\n", Fails ? Fails : All.Walks, All.MinPerson);
	return Fails ? 1 : 0;
}

int main(int Argc, char** Argv)
{
	const std::string Root = Argc > 2 && std::string(Argv[1]) == "--root" ? Argv[2] : ".";
	const int A = Argc > 2 && std::string(Argv[1]) == "--root" ? 3 : 1;
	const std::string Cmd = Argc > A ? Argv[A] : "test";
	const int Trials = Argc > A + 1 ? std::atoi(Argv[A + 1]) : 6;
	if (Cmd == "layout")
	{
		return Layout(Root);
	}
	if (Cmd == "bench")
	{
		return Test(Root, Trials, true);
	}
	const int L = Layout(Root);
	return Test(Root, Trials, false) | L;
}
