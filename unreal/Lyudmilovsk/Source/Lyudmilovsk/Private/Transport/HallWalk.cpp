// The station halls' walkers in plain C++ (HallWalk.h; docs/audits/people-spacing/station_hall.md).
#include "HallWalk.h"
#include "../People/MiniJson.h"

#include <algorithm>
#include <cmath>

namespace LyudHallWalk
{
	namespace
	{
		constexpr float HallWalkPi = 3.14159265358979f;
		constexpr float HallWalkRail = 12.f;          // the railing round the stairwell (halls.py RAIL)
		constexpr float HallWalkComfort = 34.f;       // furniture nearer than this makes a cell dearer
		constexpr float HallWalkGoalZone = 46.f;      // the last steps to the place: past furniture as near as it takes
		constexpr float HallWalkFromZone = 30.f;

		inline FV2 HwAdd(FV2 A, FV2 B) { return FV2(A.X + B.X, A.Y + B.Y); }
		inline FV2 HwSub(FV2 A, FV2 B) { return FV2(A.X - B.X, A.Y - B.Y); }
		inline FV2 HwMul(FV2 A, float S) { return FV2(A.X * S, A.Y * S); }
		inline float HwDot(FV2 A, FV2 B) { return A.X * B.X + A.Y * B.Y; }
		inline float HwLen(FV2 A) { return std::sqrt(A.X * A.X + A.Y * A.Y); }
		inline float HwDist(FV2 A, FV2 B) { return HwLen(HwSub(A, B)); }
		inline FV2 HwNorm(FV2 A)
		{
			const float L = HwLen(A);
			return L > 1e-4f ? FV2(A.X / L, A.Y / L) : FV2(0.f, 0.f);
		}
		inline FV2 HwFwd(float YawDeg)
		{
			const float R = YawDeg * HallWalkPi / 180.f;
			return FV2(std::cos(R), std::sin(R));
		}
		// UE's right of a heading (yaw + 90: X forward, Y right)
		inline FV2 HwRight(FV2 D) { return FV2(-D.Y, D.X); }
		inline FV2 HwRot(FV2 V, float Deg)
		{
			const float R = Deg * HallWalkPi / 180.f, C = std::cos(R), S = std::sin(R);
			return FV2(V.X * C - V.Y * S, V.X * S + V.Y * C);
		}

		FV2 HwJsonXY(const LyudJson::FValue& A)
		{
			return FV2(A[(size_t)0].F(), A[(size_t)1].F());
		}

		bool HwInside(const FObstacle& O, FV2 P, float Grow)
		{
			const FV2 D = HwSub(P, O.At);
			if (!O.bBox)
			{
				return HwLen(D) <= O.HalfX + Grow;
			}
			const FV2 F = HwFwd(O.Yaw);
			const float U = HwDot(D, F), V = HwDot(D, HwRight(F));
			return std::fabs(U) <= O.HalfX + Grow && std::fabs(V) <= O.HalfY + Grow;
		}

		void HwDisc(FLayout& L, FV2 At, float R, const char* Why)
		{
			FObstacle O;
			O.At = At;
			O.HalfX = R;
			O.Why = Why;
			L.Obstacles.push_back(O);
		}

		void HwBox(FLayout& L, FV2 At, float Yaw, float HalfAlong, float HalfAcross, const char* Why)
		{
			FObstacle O;
			O.bBox = true;
			O.At = At;
			O.Yaw = Yaw;
			O.HalfX = HalfAlong;
			O.HalfY = HalfAcross;
			O.Why = Why;
			L.Obstacles.push_back(O);
		}

		// the hall's own furniture from its places (the sizes of blender/city/interior_kit.py as halls.py makes them)
		void HwFurniture(FLayout& L)
		{
			std::vector<FV2> Tables, HighTables;
			for (const FSpot& S : L.Seats)
			{
				const FV2 F = HwFwd(S.Yaw);
				// the moulded seat or the tube chair: 0.44..0.48 wide, its back 0.2..0.3 behind the seat's point
				HwDisc(L, HwSub(S.At, HwMul(F, 6.f)), 23.f, S.bTable ? "chair" : "seat");
				if (S.bTable)
				{
					// the round table (r 0.32) 0.55 m in front of its chairs
					const FV2 T = HwAdd(S.At, HwMul(F, 55.f));
					bool bHave = false;
					for (const FV2& O : Tables)
					{
						bHave = bHave || HwDist(O, T) < 25.f;
					}
					if (!bHave)
					{
						Tables.push_back(T);
						HwDisc(L, T, 34.f, "table");
					}
				}
			}
			for (const FSpot& S : L.Stands)
			{
				const FV2 F = HwFwd(S.Yaw);
				if (S.Kind == "table")
				{
					// the standing table (r 0.35): its spots 0.7 m round it, facing it
					const FV2 T = HwAdd(S.At, HwMul(F, 70.f));
					bool bHave = false;
					for (const FV2& O : HighTables)
					{
						bHave = bHave || HwDist(O, T) < 25.f;
					}
					if (!bHave)
					{
						HighTables.push_back(T);
						HwDisc(L, T, 37.f, "standing table");
					}
				}
				else if (S.Kind == "read")
				{
					// the magazine rack on the wall 0.68 m ahead, 0.35 deep, 0.8 wide
					HwBox(L, HwAdd(S.At, HwMul(F, 50.f)), S.Yaw, 19.f, 41.f, "rack");
				}
			}
			if (L.bCounter && L.bBarista)
			{
				// the buffet's counter (kit.bar_counter: the staff 0.45 behind its back, the customer 0.5 before its front;
				// 2.0 m long when 0.6 deep, else 1.6), or the lobby's coffee bar (2.3 m)
				const FV2 Across = HwSub(L.Customer, L.Barista);
				const float Yaw = std::atan2(Across.Y, Across.X) * 180.f / HallWalkPi;
				const float Gap = HwLen(Across);
				const bool bLobby = Gap > 0.f && std::fabs(Gap - 137.f) < 4.f && HwDist(L.Counter, HwAdd(L.Barista, HwMul(HwNorm(Across), 62.f))) < 6.f;
				const float D = bLobby ? 60.f : std::min(80.f, std::max(40.f, Gap - 95.f));
				const float W = bLobby ? 230.f : (D >= 56.f ? 200.f : 160.f);
				HwBox(L, L.Counter, Yaw, D * 0.5f + 4.f, W * 0.5f + 2.f, "counter");
			}
			if (L.bAttendant)
			{
				// the reception desk (1.3 x 0.62), the attendant 0.76 m behind its middle
				const FV2 F = HwFwd(L.AttendantYaw);
				HwBox(L, HwAdd(L.Attendant, HwMul(F, 76.f)), L.AttendantYaw, 31.f + 2.f, 65.f + 2.f, "desk");
			}
		}
	}

	float SegDist(FV2 P, FV2 A, FV2 B)
	{
		const FV2 AB = HwSub(B, A);
		const float L2 = HwDot(AB, AB);
		const float T = L2 > 1e-4f ? std::min(1.f, std::max(0.f, HwDot(HwSub(P, A), AB) / L2)) : 0.f;
		return HwDist(P, HwAdd(A, HwMul(AB, T)));
	}

	void AddFurniture(FLayout& L)
	{
		HwFurniture(L);
	}

	float WallAt(const FLayout& L, FV2 P)
	{
		const float A = std::atan2(P.Y - L.Centre.Y, P.X - L.Centre.X) * 180.f / HallWalkPi;
		const float F = (A < 0.f ? A + 360.f : A) / 5.f;
		const int B0 = ((int)std::floor(F)) % 72, B1 = (B0 + 1) % 72;
		const float T = F - std::floor(F);
		return L.Wall[B0] * (1.f - T) + L.Wall[B1] * T;
	}

	void FitWalls(FLayout& L)
	{
		// the room's own numbers: its circle (round rooms) inside its box
		for (int B = 0; B < 72; B++)
		{
			const FV2 D = HwFwd((float)B * 5.f);
			float T = 1e9f;
			if (std::fabs(D.X) > 1e-4f) T = std::min(T, ((D.X > 0.f ? L.BoxMax.X : L.BoxMin.X) - L.Centre.X) / D.X);
			if (std::fabs(D.Y) > 1e-4f) T = std::min(T, ((D.Y > 0.f ? L.BoxMax.Y : L.BoxMin.Y) - L.Centre.Y) / D.Y);
			L.Wall[B] = L.Radius > 0.f ? std::min(L.Radius, T) : T;
		}
		// pushed out behind what stands against the wall (the seats' backs, the planters, the staff, the kept pieces)
		std::vector<std::pair<FV2, float>> Things;
		for (const FSpot& S : L.Seats) Things.push_back({ S.At, 36.f });
		for (const FSpot& S : L.Stands) Things.push_back({ S.At, 26.f });
		if (L.bBarista) Things.push_back({ L.Barista, 26.f });
		if (L.bAttendant) Things.push_back({ L.Attendant, 26.f });
		for (const FObstacle& O : L.Obstacles)
		{
			Things.push_back({ O.At, (O.bBox ? std::max(O.HalfX, O.HalfY) : O.HalfX) + 4.f });
		}
		for (const auto& Th : Things)
		{
			const float R = HwDist(Th.first, L.Centre) + Th.second;
			const float Half = std::atan2(Th.second, std::max(50.f, R)) * 180.f / HallWalkPi + 2.5f;
			const float A = std::atan2(Th.first.Y - L.Centre.Y, Th.first.X - L.Centre.X) * 180.f / HallWalkPi;
			for (int K = (int)std::floor((A - Half) / 5.f); K <= (int)std::ceil((A + Half) / 5.f); K++)
			{
				float& W = L.Wall[((K % 72) + 72) % 72];
				W = std::max(W, R);
			}
		}
		// the stairwell's opening kept off the places by 22 cm (a place by the railing stands at it, not over the hole)
		if (L.bHole)
		{
			for (const auto& Th : Things)
			{
				const FV2 P = Th.first;
				const float G = 22.f;
				if (P.X < L.HoleMin.X - G || P.X > L.HoleMax.X + G || P.Y < L.HoleMin.Y - G || P.Y > L.HoleMax.Y + G)
				{
					continue;
				}
				// the side it is nearest: moved in past it
				const float In[4] = { P.X - (L.HoleMin.X - G), (L.HoleMax.X + G) - P.X, P.Y - (L.HoleMin.Y - G), (L.HoleMax.Y + G) - P.Y };
				int Side = 0;
				for (int K = 1; K < 4; K++)
				{
					Side = In[K] < In[Side] ? K : Side;
				}
				if (Side == 0) L.HoleMin.X = P.X + G;
				else if (Side == 1) L.HoleMax.X = P.X - G;
				else if (Side == 2) L.HoleMin.Y = P.Y + G;
				else L.HoleMax.Y = P.Y - G;
			}
			L.bHole = L.HoleMin.X < L.HoleMax.X && L.HoleMin.Y < L.HoleMax.Y;
		}
	}

	bool LoadLayout(const std::string& HallsJson, const std::string& VestibulesJson, const std::string& Style, FLayout& Out, std::string& Error)
	{
		LyudJson::FValue Halls, Vest;
		if (!LyudJson::FParser(HallsJson).Parse(Halls, Error) || !LyudJson::FParser(VestibulesJson).Parse(Vest, Error))
		{
			return false;
		}
		const LyudJson::FValue& H = Halls[Style];
		const LyudJson::FValue& V = Vest[Style];
		if (H.Type != LyudJson::FValue::Object || V.Type != LyudJson::FValue::Object)
		{
			Error = "no hall or vestibule " + Style;
			return false;
		}
		Out = FLayout();
		const LyudJson::FValue& Room = V["room"];
		Out.Centre = HwJsonXY(Room["centre"]);
		Out.Radius = Style == "wing" ? 0.f : Room["radius"].F();     // halls.py: the wing's room is a box, the rest round
		const LyudJson::FValue& Box = Room["box"];
		if (Box.Size() == 2)
		{
			const FV2 A = HwJsonXY(Box[(size_t)0]), B = HwJsonXY(Box[(size_t)1]);
			Out.BoxMin = FV2(std::min(A.X, B.X), std::min(A.Y, B.Y));
			Out.BoxMax = FV2(std::max(A.X, B.X), std::max(A.Y, B.Y));
		}
		else
		{
			Out.BoxMin = HwSub(Out.Centre, FV2(Out.Radius, Out.Radius));
			Out.BoxMax = HwAdd(Out.Centre, FV2(Out.Radius, Out.Radius));
		}
		const LyudJson::FValue& Fh = V["floor_hole"];
		if (Fh.Size() == 4)
		{
			// [x0, y0, x1, y1] (UE cm), the railing round it
			Out.bHole = true;
			Out.HoleMin = FV2(std::min(Fh[(size_t)0].F(), Fh[(size_t)2].F()) - HallWalkRail, std::min(Fh[(size_t)1].F(), Fh[(size_t)3].F()) - HallWalkRail);
			Out.HoleMax = FV2(std::max(Fh[(size_t)0].F(), Fh[(size_t)2].F()) + HallWalkRail, std::max(Fh[(size_t)1].F(), Fh[(size_t)3].F()) + HallWalkRail);
		}
		for (const LyudJson::FValue& S : H["seats"].Items)
		{
			FSpot P;
			P.At = HwJsonXY(S["at"]);
			P.Yaw = S["yaw"].F();
			P.SeatHeight = S["height"].F(45.f);
			P.bTable = S.Find("table") != nullptr;
			Out.Seats.push_back(P);
		}
		for (const LyudJson::FValue& S : H["stands"].Items)
		{
			FSpot P;
			P.At = HwJsonXY(S["at"]);
			P.Yaw = S["yaw"].F();
			P.Kind = S["kind"].S();
			Out.Stands.push_back(P);
		}
		for (const LyudJson::FValue& S : H["staff"].Items)
		{
			if (S["role"].S() == "barista")
			{
				Out.bBarista = true;
				Out.Barista = HwJsonXY(S["at"]);
				Out.BaristaYaw = S["yaw"].F();
			}
			else if (S["role"].S() == "attendant")
			{
				Out.bAttendant = true;
				Out.Attendant = HwJsonXY(S["at"]);
				Out.AttendantYaw = S["yaw"].F();
			}
		}
		const LyudJson::FValue& C = H["counter"];
		if (C.Type == LyudJson::FValue::Object)
		{
			Out.bCounter = true;
			Out.Counter = HwJsonXY(C["at"]);
			Out.Customer = HwJsonXY(C["customer"]);
		}
		HwFurniture(Out);
		for (const LyudJson::FValue& P : H["planters"].Items)
		{
			HwDisc(Out, HwJsonXY(P["at"]), 27.f, "planter");
		}
		// the vestibule's kept pieces (halls.py KEEP; the coffee bar is the counter above)
		for (const LyudJson::FValue& F : V["furniture"].Items)
		{
			const std::string Item = F["item"].S();
			const float R = Item == "Vending" ? 50.f : Item == "AmberCase" ? 55.f : Item == "Stove" ? 55.f : Item == "Aquarium" ? 62.f : 0.f;
			if (R > 0.f)
			{
				HwDisc(Out, HwJsonXY(F["at"]), R, "kept");
			}
		}
		// the route diagram's free-standing stele (LyudStationBuild.cpp: 16 x 270 cm, 10 cm behind its spot)
		const LyudJson::FValue& Dg = V["spots"]["diagram"];
		if (Dg.Type == LyudJson::FValue::Object)
		{
			const float Yaw = Dg["yaw"].F();
			HwBox(Out, HwSub(HwJsonXY(Dg["at"]), HwMul(HwFwd(Yaw), 10.f)), Yaw, 8.f + 3.f, 135.f + 3.f, "diagram");
		}
		FitWalls(Out);
		return true;
	}

	// --- the grid --------------------------------------------------------------------------------------------------

	bool FNav::InRoom(FV2 P) const
	{
		if (HwDist(P, Lay.Centre) > WallAt(Lay, P))
		{
			return false;
		}
		return !(Lay.bHole && P.X >= Lay.HoleMin.X && P.X <= Lay.HoleMax.X && P.Y >= Lay.HoleMin.Y && P.Y <= Lay.HoleMax.Y);
	}

	void FNav::Build(const FLayout& L)
	{
		Lay = L;
		float Far = 0.f;
		for (const float W : L.Wall)
		{
			Far = std::max(Far, W);
		}
		const FV2 Lo(L.Centre.X - Far, L.Centre.Y - Far), Hi(L.Centre.X + Far, L.Centre.Y + Far);
		Origin = FV2(Lo.X - CellCm, Lo.Y - CellCm);
		Nx = std::max(1, (int)std::ceil((Hi.X - Lo.X) / CellCm) + 2);
		Ny = std::max(1, (int)std::ceil((Hi.Y - Lo.Y) / CellCm) + 2);
		const int N = Nx * Ny;
		Clear.assign(N, 0);
		Hard.assign(N, 0);
		std::vector<float> D(N, 1e9f);
		for (int C = 0; C < N; C++)
		{
			const FV2 P = CentreOf(C);
			bool bBlocked = !InRoom(P);
			Hard[C] = bBlocked ? 1 : 0;
			for (size_t I = 0; I < L.Obstacles.size() && !bBlocked; I++)
			{
				bBlocked = HwInside(L.Obstacles[I], P, 0.f);
			}
			D[C] = bBlocked ? 0.f : 1e9f;
		}
		// the distance to the nearest blocked cell (two chamfer passes, 10 / 14.1 cm steps)
		const float Dg = CellCm * 1.41421356f;
		for (int Y = 0; Y < Ny; Y++)
		{
			for (int X = 0; X < Nx; X++)
			{
				float& V = D[Y * Nx + X];
				if (X > 0) V = std::min(V, D[Y * Nx + X - 1] + CellCm);
				if (Y > 0) V = std::min(V, D[(Y - 1) * Nx + X] + CellCm);
				if (X > 0 && Y > 0) V = std::min(V, D[(Y - 1) * Nx + X - 1] + Dg);
				if (X + 1 < Nx && Y > 0) V = std::min(V, D[(Y - 1) * Nx + X + 1] + Dg);
			}
		}
		for (int Y = Ny - 1; Y >= 0; Y--)
		{
			for (int X = Nx - 1; X >= 0; X--)
			{
				float& V = D[Y * Nx + X];
				if (X + 1 < Nx) V = std::min(V, D[Y * Nx + X + 1] + CellCm);
				if (Y + 1 < Ny) V = std::min(V, D[(Y + 1) * Nx + X] + CellCm);
				if (X + 1 < Nx && Y + 1 < Ny) V = std::min(V, D[(Y + 1) * Nx + X + 1] + Dg);
				if (X > 0 && Y + 1 < Ny) V = std::min(V, D[(Y + 1) * Nx + X - 1] + Dg);
			}
		}
		for (int C = 0; C < N; C++)
		{
			// (from the blocked cell's centre to its edge: half a cell)
			Clear[C] = (uint16_t)std::min(60000.f, std::max(0.f, D[C] - CellCm * 0.5f));
		}
		G.assign(N, 0.f);
		Parent.assign(N, -1);
		Seen.assign(N, 0u);
		PeopleCost.assign(N, 0);
		Touched.clear();
		Touched.reserve(N);
		Heap.clear();
		Heap.reserve((size_t)N * 2);
		CellPath.clear();
		CellPath.reserve(N);
		Scratch.clear();
		Scratch.reserve(MaxBodies);
		Gen = 0;
	}

	void FNav::AddObstacle(const FObstacle& O)
	{
		FLayout L = Lay;
		L.Obstacles.push_back(O);
		Build(L);
	}

	int FNav::CellOf(FV2 P) const
	{
		const int X = (int)std::floor((P.X - Origin.X) / CellCm), Y = (int)std::floor((P.Y - Origin.Y) / CellCm);
		return X >= 0 && Y >= 0 && X < Nx && Y < Ny ? Y * Nx + X : -1;
	}

	FV2 FNav::CentreOf(int C) const
	{
		return FV2(Origin.X + ((float)(C % Nx) + 0.5f) * CellCm, Origin.Y + ((float)(C / Nx) + 0.5f) * CellCm);
	}

	float FNav::Clearance(FV2 P) const
	{
		const int C = CellOf(P);
		return C < 0 || Hard[C] ? 0.f : (float)Clear[C];
	}

	// --- routes ----------------------------------------------------------------------------------------------------

	void FNav::StampPeople(const FBody* Bodies, int NumBodies, int Skip, int AlsoBlock, FV2 From, FV2 To)
	{
		for (int I = 0; I < NumBodies; I++)
		{
			const FBody& B = Bodies[I];
			if (I == Skip || (B.Walker >= 0 && I != AlsoBlock))
			{
				continue;   // the walker itself; the others walking are met on the way (Step), not routed round
			}
			const float Block = B.Sep + 2.f, Soft = B.Sep + 30.f;
			const int R = (int)std::ceil(Soft / CellCm) + 1;
			const int C0 = CellOf(B.At);
			if (C0 < 0)
			{
				continue;
			}
			const int X0 = C0 % Nx, Y0 = C0 / Nx;
			const float Soft2 = Soft * Soft, Block2 = Block * Block;
			for (int Y = std::max(0, Y0 - R); Y <= std::min(Ny - 1, Y0 + R); Y++)
			{
				const float Py = Origin.Y + ((float)Y + 0.5f) * CellCm, Dy = Py - B.At.Y;
				for (int X = std::max(0, X0 - R); X <= std::min(Nx - 1, X0 + R); X++)
				{
					const float Px = Origin.X + ((float)X + 0.5f) * CellCm, Dx = Px - B.At.X;
					const float D2 = Dx * Dx + Dy * Dy;
					if (D2 > Soft2)
					{
						continue;
					}
					const int C = Y * Nx + X;
					uint8_t V;
					if (D2 <= Block2)
					{
						// the start and the end stay open (somebody may stand near the place: the steps there are checked live)
						const FV2 P(Px, Py);
						V = HwDist(P, To) < 20.f || HwDist(P, From) < 20.f ? (uint8_t)200 : (uint8_t)255;
					}
					else
					{
						V = (uint8_t)std::min(200.f, 120.f * (Soft - std::sqrt(D2)) / (Soft - Block + 1.f));
					}
					if (PeopleCost[C] == 0 && V > 0)
					{
						Touched.push_back(C);
					}
					PeopleCost[C] = std::max(PeopleCost[C], V);
				}
			}
		}
	}

	void FNav::ClearPeople()
	{
		for (const int32_t C : Touched)
		{
			PeopleCost[C] = 0;
		}
		Touched.clear();
	}

	bool FNav::Los(FV2 A, FV2 B, float NeedClear, FV2 ZoneA, FV2 ZoneB) const
	{
		const float L = HwDist(A, B);
		const int N = std::max(1, (int)std::ceil(L / 5.f));
		for (int I = 0; I <= N; I++)
		{
			const FV2 P = HwAdd(A, HwMul(HwSub(B, A), (float)I / (float)N));
			const int C = CellOf(P);
			if (C < 0 || Hard[C])
			{
				return false;
			}
			const bool bZone = HwDist(P, ZoneB) < HallWalkGoalZone || HwDist(P, ZoneA) < HallWalkFromZone;
			if (PeopleCost[C] == 255 || (!bZone && (float)Clear[C] < NeedClear))
			{
				return false;
			}
		}
		return true;
	}

	int FNav::Plan(FV2 From, FV2 To, const FBody* Bodies, int NumBodies, int Skip, int AlsoBlock, FV2* Out, int MaxOut)
	{
		if (Nx <= 0 || MaxOut <= 0)
		{
			return 0;
		}
		PlansMade++;
		const int S = CellOf(From), T = CellOf(To);
		if (S < 0 || T < 0)
		{
			PlansFailed++;
			return 0;
		}
		StampPeople(Bodies, NumBodies, Skip, AlsoBlock, From, To);
		auto Passable = [&](int C)
		{
			if (Hard[C])
			{
				return false;
			}
			if (Clear[C] >= BodyClear && PeopleCost[C] != 255)
			{
				return true;    // (most of the floor: no distances to work out)
			}
			const FV2 P = CentreOf(C);
			const float DT = HwDist(P, To), DF = HwDist(P, From);
			if (DT < 22.f || DF < 22.f)
			{
				return true;
			}
			if (PeopleCost[C] == 255)
			{
				return false;
			}
			const float Cl = (float)Clear[C];
			return Cl >= BodyClear || (DT < HallWalkGoalZone && Cl >= 3.f) || (DF < HallWalkFromZone && Cl >= 3.f);
		};
		auto Cost = [&](int C)
		{
			const float Cl = (float)Clear[C];
			return 1.f + 3.f * std::max(0.f, (HallWalkComfort - Cl) / HallWalkComfort) + (float)PeopleCost[C] / 40.f;
		};
		const int TX = T % Nx, TY = T / Nx;
		auto Heur = [&](int C)
		{
			const float Dx = CellCm * (float)std::abs(C % Nx - TX), Dy = CellCm * (float)std::abs(C / Nx - TY);
			// (weighted a little: the open floor's cells cost 1, so the route found is within a few % of the shortest and
			// far fewer cells are looked at)
			return 1.25f * (std::max(Dx, Dy) + 0.41421356f * std::min(Dx, Dy));
		};
		if (++Gen == 0)
		{
			std::fill(Seen.begin(), Seen.end(), 0u);
			Gen = 1;
		}
		// Seen: Gen*2 open, Gen*2+1 closed (the generation counts up, nothing cleared per plan)
		const uint32_t Open = Gen * 2u, Closed = Gen * 2u + 1u;
		Heap.clear();
		G[S] = 0.f;
		Parent[S] = -1;
		Seen[S] = Open;
		Heap.push_back({ -Heur(S), S });
		auto Cmp = [](const std::pair<float, int32_t>& A, const std::pair<float, int32_t>& B) { return A.first < B.first; };
		bool bFound = false;
		static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
		static const int DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
		while (!Heap.empty())
		{
			std::pop_heap(Heap.begin(), Heap.end(), Cmp);
			const int C = Heap.back().second;
			Heap.pop_back();
			if (Seen[C] == Closed)
			{
				continue;
			}
			Seen[C] = Closed;
			if (C == T)
			{
				bFound = true;
				break;
			}
			const int X = C % Nx, Y = C / Nx;
			for (int K = 0; K < 8; K++)
			{
				const int X2 = X + DX[K], Y2 = Y + DY[K];
				if (X2 < 0 || Y2 < 0 || X2 >= Nx || Y2 >= Ny)
				{
					continue;
				}
				const int C2 = Y2 * Nx + X2;
				if (Seen[C2] == Closed || !Passable(C2))
				{
					continue;
				}
				if (K >= 4 && (!Passable(Y * Nx + X2) || !Passable(Y2 * Nx + X)))
				{
					continue;   // no cutting a corner
				}
				const float StepCost = (K >= 4 ? 1.41421356f : 1.f) * CellCm * Cost(C2);
				const float NG = G[C] + StepCost;
				if (Seen[C2] == Open && NG >= G[C2])
				{
					continue;
				}
				if (Heap.size() + 1 > Heap.capacity())
				{
					continue;   // (never in a hall: the scratch holds two pushes a cell)
				}
				G[C2] = NG;
				Parent[C2] = C;
				Seen[C2] = Open;
				Heap.push_back({ -(NG + Heur(C2)), C2 });
				std::push_heap(Heap.begin(), Heap.end(), Cmp);
			}
		}
		int Count = 0;
		if (bFound)
		{
			CellPath.clear();
			for (int C = T; C >= 0 && CellPath.size() < CellPath.capacity(); C = Parent[C])
			{
				CellPath.push_back(C);
			}
			std::reverse(CellPath.begin(), CellPath.end());
			// pulled straight: from each corner the farthest cell of the route in clear sight (as clear of the furniture
			// as the route itself was there, at most HallWalkComfort)
			const int N = (int)CellPath.size();
			auto PointAt = [&](int I) { return I >= N - 1 ? To : I <= 0 ? From : CentreOf(CellPath[I]); };
			FV2 Anchor = From;
			int I = 0;
			while (I < N - 1 && Count < MaxOut)
			{
				int Best = I + 1;
				float RouteMin = 1e9f;
				// (every third cell tried, the first one out of sight ends it: the route's cells are a few dozen)
				for (int J = I + 1; J < N && J <= I + 90; J += (J + 3 < N ? 3 : 1))
				{
					for (int Q = std::max(I + 1, J - 2); Q <= J; Q++)
					{
						RouteMin = std::min(RouteMin, (float)Clear[CellPath[Q]]);
					}
					if (!Los(Anchor, PointAt(J), std::min(HallWalkComfort, RouteMin), From, To))
					{
						break;
					}
					Best = J;
				}
				Anchor = PointAt(Best);
				Out[Count++] = Anchor;
				I = Best;
			}
		}
		else
		{
			PlansFailed++;
		}
		ClearPeople();
		return Count;
	}

	// --- walkers ---------------------------------------------------------------------------------------------------

	int FNav::StartWalk(FV2 From, FV2 To, int Self, const FBody* Bodies, int NumBodies, bool bSeat, FV2 Settle, float SeatYaw)
	{
		int W = -1;
		for (int I = 0; I < MaxWalkers && W < 0; I++)
		{
			W = Pool[I].bInUse ? -1 : I;
		}
		if (W < 0)
		{
			return -1;
		}
		FWalker& K = Pool[W];
		K = FWalker();
		K.bInUse = true;
		K.Pos = From;
		K.Self = Self;
		const FV2 D = HwSub(To, From);
		K.Yaw = std::atan2(D.Y, D.X) * 180.f / HallWalkPi;
		Retarget(W, To, Bodies, NumBodies, bSeat, Settle, SeatYaw);
		return W;
	}

	void FNav::Retarget(int WI, FV2 To, const FBody* Bodies, int NumBodies, bool bSeat, FV2 Settle, float SeatYaw)
	{
		FWalker* WP = Walker(WI);
		if (!WP)
		{
			return;
		}
		FWalker& K = *WP;
		K.State = EWalkState::Walking;
		K.Goal = To;
		K.bSeat = bSeat;
		K.Settle = bSeat ? Settle : To;
		K.Knee = bSeat ? HwAdd(Settle, HwMul(HwFwd(SeatYaw), 30.f)) : To;
		K.BlockedFor = 0.f;
		K.ReplanIn = 0.f;
		K.Next = 0;
		K.NumPath = Plan(K.Pos, To, Bodies, NumBodies, K.Self, -1, K.Path, MaxPath);
		K.Plans++;
		if (K.NumPath == 0)
		{
			K.Path[0] = To;     // no route: straight on, the steps checked against everyone (stops rather than goes through)
			K.NumPath = 1;
		}
		K.Travelled = 0.f;
		K.Total = 0.f;
		FV2 Prev = K.Pos;
		for (int I = 0; I < K.NumPath; I++)
		{
			K.Total += HwDist(Prev, K.Path[I]);
			Prev = K.Path[I];
		}
	}

	bool FNav::CanReach(FV2 From, FV2 To, const FBody* Bodies, int NumBodies, int Skip)
	{
		FV2 Tmp[MaxPath];
		return Plan(From, To, Bodies, NumBodies, Skip, -1, Tmp, MaxPath) > 0 || HwDist(From, To) < 1.f;
	}

	void FNav::EndWalk(int W)
	{
		if (W >= 0 && W < MaxWalkers)
		{
			Pool[W].bInUse = false;
		}
	}

	void FNav::BeginMarks()
	{
		ReplansLeft = ReplansPerFrame;
		for (bool& B : Marked)
		{
			B = false;
		}
	}

	void FNav::Mark(int W)
	{
		if (W >= 0 && W < MaxWalkers)
		{
			Marked[W] = true;
		}
	}

	void FNav::EndMarks()
	{
		for (int I = 0; I < MaxWalkers; I++)
		{
			Pool[I].bInUse = Pool[I].bInUse && Marked[I];
		}
	}

	bool FNav::Replan(FWalker& W, const FBody* Bodies, int NumBodies, int AlsoBlock)
	{
		if (ReplansLeft <= 0)
		{
			return false;     // (this frame's routes are spent: the next frame then)
		}
		ReplansLeft--;
		FV2 Tmp[MaxPath];
		const int N = Plan(W.Pos, W.Goal, Bodies, NumBodies, W.Self, AlsoBlock, Tmp, MaxPath);
		W.Plans++;
		W.ReplanIn = 1.f;
		if (N == 0)
		{
			return false;
		}
		for (int I = 0; I < N; I++)
		{
			W.Path[I] = Tmp[I];
		}
		W.NumPath = N;
		W.Next = 0;
		return true;
	}

	bool FNav::FindAside(const FWalker& W, const FBody& Other, const FWalker* OtherW, FV2& Out) const
	{
		// a free spot near by, off the other's way: clear of the furniture, of everyone, of the other's route
		const int C0 = CellOf(W.Pos);
		if (C0 < 0)
		{
			return false;
		}
		const int X0 = C0 % Nx, Y0 = C0 / Nx, R = (int)(220.f / CellCm);
		float Best = 1e9f;
		for (int Y = std::max(0, Y0 - R); Y <= std::min(Ny - 1, Y0 + R); Y++)
		{
			for (int X = std::max(0, X0 - R); X <= std::min(Nx - 1, X0 + R); X++)
			{
				const int C = Y * Nx + X;
				if (Hard[C] || Clear[C] < 26)
				{
					continue;
				}
				const FV2 P = CentreOf(C);
				const float D = HwDist(P, W.Pos);
				if (D > 220.f || D < 40.f || D >= Best)
				{
					continue;
				}
				if (HwDist(P, Other.At) < MinSep + 30.f)
				{
					continue;
				}
				bool bOff = true;
				if (OtherW)
				{
					FV2 Prev = OtherW->Pos;
					for (int I = OtherW->Next; I < OtherW->NumPath && bOff; I++)
					{
						bOff = SegDist(P, Prev, OtherW->Path[I]) > MinSep + 16.f;
						Prev = OtherW->Path[I];
					}
				}
				if (bOff)
				{
					Best = D;
					Out = P;
				}
			}
		}
		return Best < 1e8f;
	}

	bool FNav::Step(int WI, FBody* Bodies, int NumBodies, float Dt)
	{
		FWalker* WP = Walker(WI);
		if (!WP || Dt <= 0.f)
		{
			return WP && WP->State == EWalkState::Done;
		}
		FWalker& W = *WP;
		if (W.State == EWalkState::Done)
		{
			return true;
		}
		const int Self = W.Self;
		W.ReplanIn -= Dt;
		// the route: the next corner once near it
		while (W.Next < W.NumPath - 1 && HwDist(W.Pos, W.Path[W.Next]) < 14.f)
		{
			W.Next++;
		}
		const FV2 Corner = W.Path[std::min(W.Next, W.NumPath - 1)];
		const bool bLast = W.Next >= W.NumPath - 1;
		const float ToCorner = HwDist(W.Pos, Corner);
		if (bLast && ToCorner < 2.5f)
		{
			if (W.State == EWalkState::Aside)
			{
				// in the spot aside: wait for the other to go by, then on to the place
				W.Vel = FV2();
				W.AsideFor -= Dt;
				if (W.AsideFor <= 0.f && W.ReplanIn <= 0.f)
				{
					if (Replan(W, Bodies, NumBodies, -1))
					{
						W.State = EWalkState::Walking;
					}
				}
				return false;
			}
			if (HwDist(Corner, W.Goal) > 1.f)
			{
				// the route was longer than the points kept: the rest of it
				if (W.ReplanIn <= 0.f && !Replan(W, Bodies, NumBodies, -1))
				{
					W.Path[0] = W.Goal;
					W.NumPath = 1;
					W.Next = 0;
				}
				W.Vel = FV2();
				return false;
			}
			// there: once nobody is in the way of standing (or sitting down) on the place
			for (int I = 0; I < NumBodies; I++)
			{
				const FBody& B = Bodies[I];
				if (I != Self && (HwDist(B.At, W.Goal) < B.Sep || HwDist(B.At, W.Settle) < B.Sep
					|| (W.bSeat && !B.bKnee && HwDist(B.At, W.Knee) < KneeSep + 2.f)))
				{
					W.Vel = FV2();
					W.BlockedFor += Dt;
					return false;
				}
			}
			W.Pos = W.Goal;
			W.Vel = FV2();
			W.State = EWalkState::Done;
			if (Self >= 0 && Self < NumBodies)
			{
				Bodies[Self].At = W.Pos;
				Bodies[Self].Vel = FV2();
			}
			return true;
		}
		const FV2 Dir = HwNorm(HwSub(Corner, W.Pos));
		const FV2 Right = HwRight(Dir);
		// the last steps slow (no stopping dead on the spot)
		float Speed = W.Speed * (bLast ? std::min(1.f, 0.35f + ToCorner / 60.f) : 1.f);
		float Side = 0.f;
		int Blocker = -1;
		float BlockerD = 1e9f;
		for (int I = 0; I < NumBodies; I++)
		{
			if (I == Self)
			{
				continue;
			}
			const FBody& B = Bodies[I];
			const FV2 Rel = HwSub(B.At, W.Pos);
			const float D = HwLen(Rel);
			if (D > 280.f)
			{
				continue;
			}
			const float Ahead = HwDot(Rel, Dir), Lat = HwDot(Rel, Right);
			if (Ahead > 0.f && D < BlockerD && std::fabs(Lat) < B.Sep + 20.f)
			{
				BlockerD = D;
				Blocker = I;
			}
			if (Ahead <= 0.f)
			{
				continue;
			}
			if (B.Walker >= 0)
			{
				const float Along = HwDot(B.Vel, Dir);
				if (Along > 15.f && std::fabs(Lat) < 55.f && Ahead < 160.f)
				{
					// going our way ahead of us: behind them at their pace, ~0.75 m back
					Speed = std::min(Speed, std::max(0.f, Along + (Ahead - 75.f) * 1.5f));
				}
				else if (Along < -15.f && std::fabs(Lat) < 75.f && Ahead < 280.f)
				{
					// coming the other way: keep to the right (or away from the side they are already on)
					const float S = std::fabs(Lat) < 18.f ? 1.f : (Lat > 0.f ? -1.f : 1.f);
					Side += S * (0.3f + 0.6f * (1.f - Ahead / 280.f));
				}
				else if (std::fabs(Along) <= 15.f && Ahead < 110.f && std::fabs(Lat) < 60.f && B.Walker < WI)
				{
					// across our way, and theirs first: wait for them
					Speed = std::min(Speed, std::max(0.f, (Ahead - 60.f) * 1.5f));
				}
			}
			else if (Ahead < 120.f && std::fabs(Lat) < B.Sep + 8.f)
			{
				// somebody standing or sitting in the way (the route went round them when it was made; a newcomer since)
				Side += (Lat > 0.f ? -1.f : 1.f) * 0.8f * (1.f - Ahead / 120.f);
			}
		}
		Side = std::max(-0.9f, std::min(0.9f, Side));
		const FV2 Want = HwNorm(HwAdd(Dir, HwMul(Right, Side)));
		const float ClearNow = Clearance(W.Pos);
		auto Fine = [&](FV2 Np)
		{
			const int C = CellOf(Np);
			if (C < 0 || Hard[C])
			{
				return false;
			}
			const float Cl = (float)Clear[C];
			const bool bZone = HwDist(Np, W.Goal) < HallWalkGoalZone || HwDist(Np, W.Path[W.NumPath - 1]) < HallWalkGoalZone;
			if (!bZone && Cl < BodyClear - 4.f && Cl < ClearNow)
			{
				return false;
			}
			for (int I = 0; I < NumBodies; I++)
			{
				if (I == Self)
				{
					continue;
				}
				const FBody& B = Bodies[I];
				const float DN = HwDist(Np, B.At);
				if (DN < B.Sep && DN < HwDist(W.Pos, B.At) + 0.01f)
				{
					return false;
				}
			}
			return true;
		};
		FV2 Moved = W.Pos;
		FV2 Vel;
		bool bMoved = false;
		if (Speed > 1.f)
		{
			static const float Turns[] = { 0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f };
			for (int Pass = 0; Pass < 2 && !bMoved; Pass++)
			{
				const float S = Pass == 0 ? Speed : Speed * 0.4f;
				for (const float T : Turns)
				{
					const FV2 V = HwMul(HwRot(Want, T), S);
					// (not past the corner: the last one is the place itself)
					const float StepLen = std::min(S * Dt, bLast && T == 0.f ? ToCorner : 1e9f);
					const FV2 Np = HwAdd(W.Pos, HwMul(HwNorm(V), StepLen));
					if (Fine(Np))
					{
						Moved = Np;
						Vel = V;
						bMoved = true;
						break;
					}
				}
			}
		}
		if (!bMoved && W.BlockedFor > 1.5f && Blocker >= 0 && Bodies[Blocker].Walker >= 0 && Bodies[Blocker].Walker < WI)
		{
			// held up face to face by one who walked first: a step back out of their way
			const FV2 Away = HwNorm(HwSub(W.Pos, Bodies[Blocker].At));
			static const float Backs[] = { 0.f, 45.f, -45.f, 80.f, -80.f };
			for (const float T : Backs)
			{
				const FV2 V = HwMul(HwRot(Away, T), W.Speed * 0.35f);
				const FV2 Np = HwAdd(W.Pos, HwMul(V, Dt));
				if (Fine(Np))
				{
					Moved = Np;
					Vel = V;
					bMoved = true;
					break;
				}
			}
		}
		const float Went = HwDist(Moved, W.Pos);
		W.Travelled += Went;
		W.Vel = bMoved ? HwMul(HwSub(Moved, W.Pos), 1.f / Dt) : FV2();
		W.Pos = Moved;
		if (Went > 0.3f)
		{
			// facing the way they go (turned over ~0.15 s, not snapped)
			const float Face = std::atan2(W.Vel.Y, W.Vel.X) * 180.f / HallWalkPi;
			float Dd = std::fmod(Face - W.Yaw + 540.f, 360.f) - 180.f;
			W.Yaw += Dd * std::min(1.f, Dt * 7.f);
		}
		if (Self >= 0 && Self < NumBodies)
		{
			Bodies[Self].At = W.Pos;
			Bodies[Self].Vel = W.Vel;
		}
		// held up: another way round whoever stands in it; still held up, the later walker steps aside for the other
		if (Went < 15.f * Dt)
		{
			W.BlockedFor += Dt;
		}
		else
		{
			W.BlockedFor = std::max(0.f, W.BlockedFor - Dt);
		}
		if (W.BlockedFor > 0.8f && W.ReplanIn <= 0.f && W.State != EWalkState::Aside)
		{
			Replan(W, Bodies, NumBodies, Blocker);
		}
		if (W.BlockedFor > 3.f && W.State == EWalkState::Aside && W.ReplanIn <= 0.f)
		{
			// the spot aside can't be got to either: on to the place again
			W.State = EWalkState::Walking;
			W.BlockedFor = 0.f;
			if (!Replan(W, Bodies, NumBodies, -1))
			{
				W.Path[0] = W.Goal;
				W.NumPath = 1;
				W.Next = 0;
			}
		}
		if (W.BlockedFor > 2.5f && W.State == EWalkState::Walking && Blocker >= 0 && Blocker < NumBodies)
		{
			const FBody& Other = Bodies[Blocker];
			const FWalker* OtherW = Other.Walker >= 0 ? Walker(Other.Walker) : nullptr;
			// the one who started later gives way (a standing person never moves: only the walker can)
			if (!OtherW || Other.Walker > WI || W.BlockedFor > 6.f)
			{
				FV2 Spot;
				if (FindAside(W, Other, OtherW, Spot))
				{
					FV2 Tmp[MaxPath];
					const int N = Plan(W.Pos, Spot, Bodies, NumBodies, Self, Blocker, Tmp, MaxPath);
					if (N > 0)
					{
						for (int I = 0; I < N; I++)
						{
							W.Path[I] = Tmp[I];
						}
						W.NumPath = N;
						W.Next = 0;
						W.State = EWalkState::Aside;
						W.AsideFor = 2.f;
						W.BlockedFor = 0.f;
						W.ReplanIn = 0.5f;
						Asides++;
					}
				}
			}
		}
		return false;
	}
}
